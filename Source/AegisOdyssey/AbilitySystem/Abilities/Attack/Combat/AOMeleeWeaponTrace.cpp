#include "AOMeleeWeaponTrace.h"
#include "AegisOdyssey/Character/AOCharacterCombatManagerComponent.h"

#include "Abilities/GameplayAbility.h"
#include "AegisOdyssey/AOLogChannels.h"
#include "AegisOdyssey/Animation/NotifyState/AOAttackEffectWindow.h"
#include "AegisOdyssey/Equipment/AOWeaponManagerComponent.h"
#include "AegisOdyssey/Equipment/Weapons/AOWeaponDefinition.h"
#include "AegisOdyssey/Equipment/Weapons/AOWeaponInstance.h"
#include "Animation/ActiveMontageInstanceScope.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/MeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameplayTask.h"
#include "Kismet/KismetSystemLibrary.h"

namespace
{
	// 现有武器资源为轻击和重击共用的起点插槽。采样时用它界定武器段的一端。
	const FName StartSocket(TEXT("LightAttackStart"));
	// 同一武器段的末端插槽，与起点一起决定扫掠长度和采样密度。
	const FName EndSocket(TEXT("LightAttackEnd"));

}

// 两端在同一个姿势更新后读取，保留世界坐标供扫掠或相对运动估算。
FAOMeleeWeaponTrace::FSegment FAOMeleeWeaponTrace::ReadSegment(const UMeshComponent& Mesh)
{
	return {Mesh.GetSocketLocation(StartSocket), Mesh.GetSocketLocation(EndSocket)};
}

FVector2D FAOMeleeWeaponTrace::GetAttackDistanceBand(const AActor& Attacker, const AActor& Target)
{
	// 装备就绪后才有实际普攻距离。把资产里量出的表面间距转换成当前双方的中心距离。
	const UAOWeaponInstance* Weapon = UAOWeaponManagerComponent::FindEquippedWeapon(&Attacker);
	const UAOWeaponDefinition* Definition = Weapon ? Cast<UAOWeaponDefinition>(Weapon->GetItemCDO()) : nullptr;
	if (!Definition)
	{
		return FVector2D::ZeroVector;
	}
	const double CapsuleSpacing = Attacker.GetSimpleCollisionRadius() + Target.GetSimpleCollisionRadius();
	const FVector2D Configured = Definition->GetLightAttackSpacing();
	if (Configured.X >= 0.0 && Configured.Y > Configured.X)
	{
		return Configured + FVector2D(CapsuleSpacing, CapsuleSpacing);
	}

	// 老装备尚未校准时，以现有判定段及扫掠半径估算可接战空间。缺少判定插槽的武器没有可用范围。
	FAOMeleeWeaponTrace Trace;
	Trace.Initialize(*Weapon);
	double LongestSegment = 0.0;
	for (const TWeakObjectPtr<UMeshComponent>& Entry : Trace.TraceMeshes)
	{
		if (const UMeshComponent* Mesh = Entry.Get())
		{
			LongestSegment = FMath::Max(LongestSegment, FVector::Dist(Mesh->GetSocketLocation(StartSocket), Mesh->GetSocketLocation(EndSocket)));
		}
	}
	return LongestSegment > 0.0
		? FVector2D(CapsuleSpacing, CapsuleSpacing + LongestSegment + TraceRadius) : FVector2D::ZeroVector;
}

bool FAOMeleeWeaponTrace::IsInAttackDistance(const AActor& Attacker, const AActor& Target)
{
	// 以同一对角色的三维中心距离比较有效区间。空区间表示缺少可接战武器。
	const FVector2D Band = GetAttackDistanceBand(Attacker, Target);
	const double DistanceSquared = FVector::DistSquared(Attacker.GetActorLocation(), Target.GetActorLocation());
	return Band.Y > 0.0 && DistanceSquared >= FMath::Square(Band.X) && DistanceSquared <= FMath::Square(Band.Y);
}

void FAOMeleeWeaponTrace::Initialize(const UAOWeaponInstance& Weapon)
{
	// 静态和骨骼网格都从装备实例里找。缺少插槽时引擎会返回网格原点，不能拿它当武器判定点。
	TraceMeshes.Reset();
	ActiveWindows.Reset();
	for (const AActor* Actor : Weapon.GetSpawnedActors())
	{
		if (!IsValid(Actor))
		{
			continue;
		}

		TInlineComponentArray<UMeshComponent*> Meshes(Actor);
		for (UMeshComponent* Mesh : Meshes)
		{
			if (Mesh->DoesSocketExist(StartSocket) && Mesh->DoesSocketExist(EndSocket))
			{
				TraceMeshes.Add(Mesh);
			}
		}
	}
}

void FAOMeleeWeaponTrace::BindAfterActorTick(UGameplayTask& Task, FSimpleDelegate Sample)
{
	// 能力任务常规 Tick 可能读到前一帧的骨姿。等角色和武器都完成更新，再读取真实装备的世界插槽。
	// 引擎按世界广播；弱绑定随任务失效，暂停的任务及其他 PIE 世界均不执行本次采样。
	FWorldDelegates::OnWorldPostActorTick.AddWeakLambda(&Task,
		[&Task, Sample = MoveTemp(Sample)](UWorld* World, ELevelTick, float)
		{
			if (Task.IsActive() && World == Task.GetWorld())
			{
				Sample.ExecuteIfBound();
			}
		});
}

void FAOMeleeWeaponTrace::StopSampling(UGameplayTask& Task)
{
	// 停止本任务的帧末回调后再释放网格和窗口，保证重新装备或下一段攻击从自己的首帧起算。
	FWorldDelegates::OnWorldPostActorTick.RemoveAll(&Task);
	ActiveWindows.Reset();
	TraceMeshes.Reset();
}

bool FAOMeleeWeaponTrace::UpdateWindow(const UGameplayAbility& Ability, const FAOMeleeWindowNotify& Notification)
{
	const TObjectKey<UAOAttackEffectWindow> Source(&Notification.Window);
	const int32 NotifyInstanceID = Notification.Reference.GetNotifyInstanceID();
	const int32 ExistingIndex = ActiveWindows.IndexOfByPredicate(
		[Source, NotifyInstanceID](const TSharedPtr<FHitWindow>& Window)
		{
			return Window->Source == Source && Window->NotifyInstanceID == NotifyInstanceID;
		});

	// 结束通知有时在蒙太奇停止后才到达。按原通知移除已知窗口，无需再次读取当前播放。
	if (!Notification.bOpening)
	{
		if (ExistingIndex == INDEX_NONE)
		{
			return false;
		}
		ActiveWindows.RemoveAt(ExistingIndex, 1, EAllowShrinking::No);
		return true;
	}

	// 武器切换或连招切段可能留下旧动画的通知。开窗前检查当前能力的网格和正在播放的动画。
	const FGameplayAbilityActorInfo* ActorInfo = Ability.GetCurrentActorInfo();
	const UAnimInstance* AnimInstance = Notification.Mesh.GetAnimInstance();
	const UAnimMontage* Montage = Ability.GetCurrentMontage();
	if (ExistingIndex != INDEX_NONE || !ActorInfo || !AnimInstance || AnimInstance != ActorInfo->GetAnimInstance() || !Montage)
	{
		return false;
	}

	const FAnimMontageInstance* Playing = AnimInstance->GetActiveInstanceForMontage(Montage);
	const auto* Context = Notification.Reference.GetContextData<UE::Anim::FAnimNotifyMontageInstanceContext>();
	// 普通通知可核对播放实例。分支点通知没有该上下文，校验其所属动画和当前活动播放。
	if (!Playing || (Context ? Context->MontageInstanceID != Playing->GetInstanceID() : &Notification.Animation != Montage))
	{
		return false;
	}

	// 每个通知从空的采样和去重记录开始。另一段尚未关窗时仍保留原记录。
	TSharedPtr<FHitWindow> Window = MakeShared<FHitWindow>();
	Window->Source = Source;
	Window->NotifyInstanceID = NotifyInstanceID;
	Window->PreviousSegments.SetNum(TraceMeshes.Num());
	ActiveWindows.Add(MoveTemp(Window));
	return true;
}

FAOMeleeWeaponTrace::FSweeps FAOMeleeWeaponTrace::BuildSweeps(const FSegment& Current,
	const TOptional<FSegment>& Previous, float Radius)
{
	// 先保留当前两个插槽之间的判定段。首帧没有窗口内的历史位置，工具静止时也无需补扫。
	FSweeps Sweeps;
	Sweeps.Add(Current);
	if (!Previous || (Previous->Start.Equals(Current.Start) && Previous->End.Equals(Current.End)))
	{
		return Sweeps;
	}

	// 取前后两帧中较长的判定段，按球半径等距分段，连接相同位置比例的采样点。零半径只连两端。
	// 补扫沿直线跨帧，快速旋转的真实弧线仍需足够密的姿势采样。
	const double Length = FMath::Max(FVector::Dist(Previous->Start, Previous->End), FVector::Dist(Current.Start, Current.End));
	const int32 Intervals = Radius > 0.f ? FMath::Max(1, FMath::CeilToInt32(Length / Radius)) : 1;
	for (int32 Index = 0; Index <= Intervals; ++Index)
	{
		const double Alpha = static_cast<double>(Index) / Intervals;
		const FVector Start = FMath::Lerp(Previous->Start, Previous->End, Alpha);
		const FVector End = FMath::Lerp(Current.Start, Current.End, Alpha);
		if (!Start.Equals(End))
		{
			Sweeps.Add({Start, End});
		}
	}
	return Sweeps;
}

int32 FAOMeleeWeaponTrace::CollectCombatHits(const UObject& WorldContext, AActor& Attacker,
	TConstArrayView<FSegment> Sweeps, float Radius, TArray<FHitResult>& OutHits, bool bDrawCurrent)
{
	// 只查角色和翻滚原点，排除挥击者。第一段为当前姿势，单独计数用于区分直接接触和帧间补扫。
	const TArray<TEnumAsByte<EObjectTypeQuery>> ObjectTypes{ UEngineTypes::ConvertToObjectType(ECC_Pawn),
		UEngineTypes::ConvertToObjectType(UAOCharacterCombatManagerComponent::PerfectDodgeOriginChannel) };
	const TArray<AActor*> IgnoreActors{ &Attacker };
	TArray<FHitResult> QueryHits;
	int32 DirectHits = 0;
	for (int32 Index = 0; Index < Sweeps.Num(); ++Index)
	{
		const FSegment& Segment = Sweeps[Index];
		const auto DebugDraw = bDrawCurrent && Index == 0 ? EDrawDebugTrace::ForOneFrame : EDrawDebugTrace::None;
		// 引擎每次查询都会清空输出。先拿当次结果，再追加到整帧批次，避免后一次扫掠覆盖前一次。
		QueryHits.Reset();
		UKismetSystemLibrary::SphereTraceMultiForObjects(&WorldContext, Segment.Start, Segment.End, Radius,
			ObjectTypes, false, IgnoreActors, DebugDraw, QueryHits, true, FLinearColor::Red, FLinearColor::Green, 0.03f);
		// 翻滚留下的原点只供敌方触发完美闪避。真实身体仍交给战斗组件判断敌我。
		QueryHits.RemoveAll([&Attacker](const FHitResult& Hit)
		{
			const UPrimitiveComponent* Component = Hit.GetComponent();
			return Component && Component->GetCollisionObjectType() == UAOCharacterCombatManagerComponent::PerfectDodgeOriginChannel
				&& !UAOCharacterCombatManagerComponent::IsCombatMagnetOpponent(&Attacker, Hit.GetActor());
		});
		if (Index == 0)
		{
			DirectHits = QueryHits.Num();
		}
		OutHits.Append(QueryHits);
	}
	return DirectHits;
}

void FAOMeleeWeaponTrace::CollectHits(const UObject& WorldContext, AActor& Attacker, const TCHAR* AttackType,
	FHitWindow& Window, TArray<FHitResult>& OutHits)
{
	// 每个武器网格独立记录窗口历史。合并同帧碰撞后仍由轻、重击任务按各自的窗口去重。
	for (int32 MeshIndex = 0; MeshIndex < TraceMeshes.Num(); ++MeshIndex)
	{
		const UMeshComponent* Mesh = TraceMeshes[MeshIndex].Get();
		if (!Mesh)
		{
			continue;
		}

		const FSegment Current = ReadSegment(*Mesh);
		TOptional<FSegment>& Previous = Window.PreviousSegments[MeshIndex];
		const FSweeps Sweeps = BuildSweeps(Current, Previous, TraceRadius);
		Previous = Current;
		const int32 First = OutHits.Num();
		const int32 DirectHits = CollectCombatHits(WorldContext, Attacker, Sweeps, TraceRadius, OutHits, true);
		const int32 BridgeHits = OutHits.Num() - First - DirectHits;
		UE_LOG(LogAegisOdysseyCombatTrace, Warning,
			TEXT("[CombatTrace][%s] Trace Component=%s Start=%s End=%s DirectHits=%d BridgeTraces=%d BridgeHits=%d TotalHits=%d Window=%d"),
			AttackType, *Mesh->GetName(), *Current.Start.ToCompactString(), *Current.End.ToCompactString(),
			DirectHits, Sweeps.Num() - 1, BridgeHits, DirectHits + BridgeHits, Window.NotifyInstanceID);
	}
}
