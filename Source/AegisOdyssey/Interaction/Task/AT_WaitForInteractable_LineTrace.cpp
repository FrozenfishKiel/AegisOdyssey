#include "AT_WaitForInteractable_LineTrace.h"

#include "AegisOdyssey/Interaction/AOInteractionComponent.h"
#include "Components/PrimitiveComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AT_WaitForInteractable_LineTrace)

UAT_WaitForInteractable_LineTrace* UAT_WaitForInteractable_LineTrace::WaitForInteractableTarget_SingleLineTrace(
	UGameplayAbility* OwingAbility, FCollisionProfileName TraceProfile,
	FGameplayAbilityTargetingLocationInfo StartLocation, float InteractionScanRange, float InteractionScanRate,
	bool bShowDebug)
{
	UAT_WaitForInteractable_LineTrace* MyObj = NewAbilityTask<UAT_WaitForInteractable_LineTrace>(OwingAbility);
	// 保存起点描述而非创建任务这一帧的位置。蓝图不能把玩家的交互距离放宽到服务端上限之外。
	MyObj->StartLocation = StartLocation;
	MyObj->bShowDebug = bShowDebug;
	MyObj->InteractionScanRange = FMath::Clamp(InteractionScanRange, 1.f, UAOInteractionComponent::MaxRange);
	MyObj->InteractionScanRate = FMath::Max(0.03f, InteractionScanRate);
	MyObj->TraceProfile = TraceProfile;
	return MyObj;
}

void UAT_WaitForInteractable_LineTrace::Activate()
{
	// 远端服务器没有玩家镜头。专服的请求只经角色组件处理，AI 自行发现目标。
	SetWaitingOnAvatar();
	// OnSpawn 可能早于首次 Possess。不能只在此刻读取缓存的 PlayerController，否则接管后没有列表。
	if (GetWorld()->GetNetMode() != NM_DedicatedServer)
		GetWorld()->GetTimerManager().SetTimer(TimerHandle, this, &ThisClass::PerformTrace, InteractionScanRate, true);
}

void UAT_WaitForInteractable_LineTrace::OnDestroy(bool bInOwnerFinished)
{
	// 先撤销定时器再释放扫描缓存。能力结束后不能继续向复用的 HUD 广播。
	if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(TimerHandle);
	if (const AActor* Avatar = GetAvatarActor())
	{
		// 新任务可能已经接管同一角色，只解除本次任务留下的绑定。
		auto* Interaction = Avatar->FindComponentByClass<UAOInteractionComponent>();
		if (Interaction && Interaction->FindLocalTargets.IsBoundToObject(this)) Interaction->FindLocalTargets.Unbind();
	}
	CurrentOptions.Reset();
	Super::OnDestroy(bInOwnerFinished);
}

void UAT_WaitForInteractable_LineTrace::PerformTrace()
{
	// 接管角色可能晚于能力启动。首次本地扫描时才接入按键复查，远端和 AI 不依赖这条绑定。
	const APawn* Pawn = Cast<APawn>(GetAvatarActor());
	if (!Pawn || !Pawn->IsLocallyControlled() || !Pawn->IsPlayerControlled()) return;
	if (auto* Interaction = Pawn->FindComponentByClass<UAOInteractionComponent>())
	{
		if (!Interaction->FindLocalTargets.IsBoundToObject(this))
			Interaction->FindLocalTargets.BindUObject(this, &ThisClass::FindAimedTargets);
		UpdateInteractableOptions(FindAimedTargets());
	}
}

TArray<UObject*> UAT_WaitForInteractable_LineTrace::FindAimedTargets() const
{
	TArray<UObject*> Targets;
	const APawn* Pawn = Cast<APawn>(GetAvatarActor());
	const auto* PC = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	if (!PC || !PC->IsLocalController() || PC->ShouldShowMouseCursor()) return Targets;

	// 第三人称镜头有肩部偏移。求准心射线离开角色可达球的交点，不能直接把镜头距离加到射程上。
	FVector Eye;
	FRotator View;
	PC->GetPlayerViewPoint(Eye, View);
	const FVector Direction = View.Vector();
	const FVector Origin = StartLocation.GetTargetingTransform().GetLocation();
	const FVector ToPawn = Origin - Eye;
	const double Depth = FVector::DotProduct(ToPawn, Direction);
	const double HalfChordSq = FMath::Square(double(InteractionScanRange)) - (ToPawn - Depth * Direction).SizeSquared();
	if (HalfChordSq < 0.) return Targets;
	const double EndDepth = Depth + FMath::Sqrt(HalfChordSq);

	// 从角色所在的竖直平面开始找交互体，跳过镜头与角色之间的路人。镜头到地面、墙面的遮挡仍要完整检测。
	const FVector Forward = Direction.GetSafeNormal2D();
	const double Horizontal = FVector::DotProduct(Direction, Forward);
	// 视线接近竖直时没有可用的水平交点，直接从镜头起算，避免除以零。
	const double StartDepth = Horizontal > UE_SMALL_NUMBER ? FMath::Max(0., FVector::DotProduct(ToPawn, Forward) / Horizontal) : 0.;
	if (StartDepth >= EndDepth) return Targets;
	UWorld* World = GetWorld();
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(AOInteractionAim), false, Pawn);
	FHitResult Surface;
	FVector Focus = Eye + EndDepth * Direction;
	if (World->LineTraceSingleByChannel(Surface, Eye, Focus, ECC_Visibility, Params))
	{
		if (Surface.Distance < StartDepth) return Targets;
		Focus = Surface.ImpactPoint;
	}
	FHitResult Hit;
	if (World->LineTraceSingleByProfile(Hit, Eye + StartDepth * Direction, Focus, TraceProfile.Name, Params))
		Focus = Hit.ImpactPoint;

	// 只在落点周围收集，落空也不回到角色脚下。按碰撞表面而非模型中心判断，工作台边缘也能选中。
	constexpr float FocusRadius = 60.f;
	TArray<FOverlapResult> Nearby;
	World->OverlapMultiByObjectType(Nearby, Focus, FQuat::Identity,
		FCollisionObjectQueryParams(ECC_GameTraceChannel1), FCollisionShape::MakeSphere(FocusRadius), Params);
#if ENABLE_DRAW_DEBUG
	if (bShowDebug)
	{
		DrawDebugLine(World, Eye, Focus, FColor::Cyan, false, InteractionScanRate);
		DrawDebugSphere(World, Focus, FocusRadius, 16, FColor::Cyan, false, InteractionScanRate);
	}
#endif

	// 准心直指的交互体优先。每个邻近对象也必须从角色起点和镜头两侧都看得见，不能借另一个对象穿墙。
	TMap<UObject*, double> Distances;
	const UPrimitiveComponent* Direct = Hit.bBlockingHit ? Hit.GetComponent() : Surface.GetComponent();
	for (const FOverlapResult& Overlap : Nearby)
	{
		UPrimitiveComponent* Shape = Overlap.GetComponent();
		if (!Shape) continue;
		FVector Point = Focus;
		const float Distance = Shape->GetClosestPointOnCollision(Focus, Point);
		if (Distance < 0.f) Point = Shape->Bounds.GetBox().GetClosestPointTo(Focus);
		else if (Distance == 0.f) Point = Focus;
		if (FVector::DistSquared(Origin, Point) > FMath::Square(InteractionScanRange)) continue;

		FCollisionQueryParams Sight = Params;
		Sight.AddIgnoredActor(Overlap.GetActor());
		const bool bBlocked = World->LineTraceTestByChannel(Origin, Point, ECC_Visibility, Sight)
			|| (Shape != Direct && World->LineTraceTestByChannel(Eye, Point, ECC_Visibility, Sight));
#if ENABLE_DRAW_DEBUG
		if (bShowDebug) DrawDebugLine(World, Origin, Point, bBlocked ? FColor::Red : FColor::Green, false, InteractionScanRate);
#endif
		if (bBlocked) continue;
		const double Score = Shape == Direct ? -1. : FVector::DistSquared(Focus, Point);
		for (UObject* Target : {static_cast<UObject*>(Overlap.GetActor()), static_cast<UObject*>(Shape)})
		{
			if (!IsValid(Target) || !Cast<IInteractableTarget>(Target)) continue;
			double& Best = Distances.FindOrAdd(Target, Score);
			Best = FMath::Min(Best, Score);
		}
	}
	Distances.GetKeys(Targets);
	// 同距时按本局实例排序，碰撞系统的返回顺序变化不能来回抢走默认焦点。
	Targets.Sort([&Distances](UObject& A, UObject& B) {
		const double First = Distances.FindChecked(&A);
		const double Second = Distances.FindChecked(&B);
		return First == Second ? A.GetUniqueID() < B.GetUniqueID() : First < Second;
	});
	return Targets;
}
