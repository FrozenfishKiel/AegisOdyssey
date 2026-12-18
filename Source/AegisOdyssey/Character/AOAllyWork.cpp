#include "AOAllyWork.h"
#include "AOCharacter.h"
#include "AOHeroComponent.h"
#include "AegisOdyssey/AOGameplayTags.h"
#include "AegisOdyssey/AbilitySystem/Abilities/Attack/Locomotion/GA_NavigationMove.h"
#include "AegisOdyssey/Equipment/AOQuickBarComponent.h"
#include "AegisOdyssey/Equipment/AOWeaponManagerComponent.h"
#include "AegisOdyssey/Harvest/Abilities/GA_Harvest.h"
#include "AegisOdyssey/Harvest/Core/AOHarvestableComponent.h"
#include "AegisOdyssey/Harvest/Definition/AOHarvestToolDefinition.h"
#include "AegisOdyssey/Harvest/Definition/AOHarvestToolProfile.h"
#include "AegisOdyssey/Harvest/Items/AOHarvestToolInstance.h"
#include "AegisOdyssey/Harvest/Nodes/Rock/AOHarvestableRock.h"
#include "AegisOdyssey/Harvest/Nodes/Tree/AOHarvestableTree.h"
#include "AegisOdyssey/Interaction/AOInteractionComponent.h"
#include "AegisOdyssey/Inventory/AOBackPackComponent.h"
#include "AegisOdyssey/Inventory/AOInventoryItemInstance.h"
#include "AegisOdyssey/Items/AOItem.h"
#include "AegisOdyssey/Player/AOMapMarkerComponent.h"
#include "AegisOdyssey/Player/AAOAIPlayerBotController.h"
#include "EngineUtils.h"
#include "StateTreeExecutionContext.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AOAllyWork)

void UAOAllyWork::Initialize(UAOTeamComponent* OwnerTeam, int32 Id, UStateTree* Tree)
{
	// 挂到角色前关闭自动启动，保证角色尚未收到安排时不会自己找活。
	Team = OwnerTeam;
	Member = Id;
	SetStartLogicAutomatically(false);
	SetStateTree(Tree);
	RegisterComponent();
}

void UAOAllyWork::StopLogic(const FString& Reason)
{
	// 先让任务退出并松开工具、撤回导航。树内请求停止时，引擎会在当前更新末尾才完成退出。
	Super::StopLogic(Reason);
	if (InstanceData.GetExecutionState()->CurrentPhase != EStateTreeUpdatePhase::Unset) return;
	InstanceData.Reset();
	bIsPaused = false;
	Target.Reset();
	RequiredTool.Reset();
	bToolHeld = false;
	RejectedRewards.Reset();
	Failed.Reset();
	Center = FVector::ZeroVector;
	ResumeAt = 0;
	// 待命期间也可能看见新目标或受到攻击，真正离队时一并清掉这些记录。空队列的普通刷新无需中断。
	if (!Current && (Team.IsValid() || Member == INDEX_NONE)) return;
	// 先撤销命中许可，取消能力时产生的回调不能再扣旧节点进度。
	Current = 0;
	auto* Pawn = Cast<APawn>(GetOwner());
	if (auto* Bot = Pawn ? Cast<AAOAIPlayerBotController>(Pawn->GetController()) : nullptr)
		Bot->ClearBehaviorActions();
}

void UAOAllyWork::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* Tick)
{
	// UE 的任务成功或失败不一定经过组件 StopLogic。等待整棵树离开运行态，普通子状态完成仍按队列推进。
	Super::TickComponent(DeltaTime, TickType, Tick);
	if (GetStateTreeRunStatus() != EStateTreeRunStatus::Running) StopLogic(TEXT("Work finished"));
}

void UAOAllyWork::EndPlay(EEndPlayReason::Type Reason)
{
	// 先断开旧标点和上报入口，父类停树后才通知菜单撤行，重复退出不再影响其他队员。
	auto PreviousTeam = Team;
	Team.Reset();
	Super::EndPlay(Reason);
	if (PreviousTeam.IsValid()) PreviousTeam->RemoveMember(Member);
	Member = INDEX_NONE;
}

void UAOAllyWork::Refresh()
{
	// 追加顺序与编号顺序一致。当前项被删时从后继继续，到尾才回第一项。
	const auto* Ally = Team.IsValid() ? Team->FindMember(Member) : nullptr;
	if (!Ally || Ally->Pawn != GetOwner()) return;
	const auto& Orders = Ally->Orders;
	// 撤销非当前项不会停树，也要释放该项的容量检查记录。
	for (auto It = RejectedRewards.CreateIterator(); It; ++It)
		if (!Orders.ContainsByPredicate([Id = It.Key()](const auto& O){ return O.Id == Id; })) It.RemoveCurrent();
	const auto* Next = Orders.FindByPredicate([this](const auto& O){ return O.Id >= Current; });
	if (!Next && !Orders.IsEmpty()) Next = &Orders[0];
	FAOMapMarker Point;
	if (Next && !Team->GetOwner()->FindComponentByClass<UAOMapMarkerComponent>()->TryGetMarker(Next->MarkerId, Point)) Next = nullptr;
	if (Next && Current == Next->Id && Center == Point.Location && IsRunning()) return;

	// 在释放旧目标之前退出状态，确保移动请求和按住的工具成对结束。
	const int32 NextId = Next ? Next->Id : 0;
	StopLogic(TEXT("Order changed"));
	if (!NextId || !Team.IsValid()) return;
	Current = NextId;
	Center = Point.Location;
	StartLogic();
	if (!IsRunning()) StopLogic(TEXT("Work did not start"));
}

void UAOAllyWork::Advance(EAOJobStatus Result, float RetrySeconds)
{
	// 按原编号定位刚结束的工作，换项时重置尝试记录，下一轮再检查本项。
	const auto* Ally = Team.IsValid() ? Team->FindMember(Member) : nullptr;
	if (!Ally) return;
	const auto& Orders = Ally->Orders;
	const int32 Index = Orders.IndexOfByPredicate([this](const auto& O){ return O.Id == Current; });
	if (Index == INDEX_NONE) return;
	const int32 Finished = Current;
	const int32 Next = (Index + 1) % Orders.Num();
	Current = Orders[Next].Id;
	FAOMapMarker Point;
	Team->GetOwner()->FindComponentByClass<UAOMapMarkerComponent>()->TryGetMarker(Orders[Next].MarkerId, Point);
	Center = Point.Location;
	Target.Reset();
	RequiredTool.Reset();
	Failed.Reset();
	if (!Next) ResumeAt = GetWorld()->GetTimeSeconds() + FMath::Max(.1f, RetrySeconds);
	// 最后再通知菜单，广播期间名单和安排都有可能发生变化。
	Team->Report(Member, Finished, Result);
}

bool UAOAllyWork::AllowsHit(const AActor* Hit) const
{
	// 连挥可能早于工作树的下一次更新。立即排除已耗尽、装不下和被撤销的目标，再按当前安排复核水平半径。
	const auto* Ally = Team.IsValid() ? Team->FindMember(Member) : nullptr;
	if (!IsRunning() || !Ally || Target.Get() != Hit || !Hit || RejectedRewards.Contains(Current)) return false;
	if (const auto* Node = Hit->FindComponentByClass<UAOHarvestableComponent>(); Node && !Node->CanAcceptHarvestRequest()) return false;
	const auto* Order = Ally->Orders.FindByPredicate([this](const auto& O){ return O.Id == Current; });
	return Order && FVector::DistSquared2D(Center, Hit->GetActorLocation()) <= FMath::Square(Order->Radius*100.);
}

// 优先沿用合适工具，否则向角色的快捷栏或背包请求切换。请求发出后仍需以实际装备与节点进度判断结果。
static bool EquipWorkTool(APawn* Pawn, const UAOHarvestToolProfile* Profile)
{
	auto* Weapons = Pawn->FindComponentByClass<UAOWeaponManagerComponent>();
	if (!Profile || !Weapons) return false;
	auto* Held = Cast<UAOHarvestToolInstance>(Weapons->GetCurrentWeaponInstance());
	if (Held && Held->GetHarvestToolProfile() == Profile) return true;
	auto* Bar = Pawn->FindComponentByClass<UAOQuickBarComponent>();
	UAOInventoryComponent* Sources[] = {Bar, Pawn->FindComponentByClass<UAOBackPackComponent>()};
	for (auto* Source : Sources)
	{
		if (!Source) continue;
		for (int32 Slot = 0; Slot < Source->GetInventorySlotCount(); ++Slot)
		{
			const auto* Entry = Source->GetInventoryEntryAtSlot(Slot);
			if (!Entry || !Entry->Instance) continue;
			auto* Def = Cast<UAOHarvestToolDefinition>(Entry->Instance->GetItemCDO());
			if (!Def || Def->GetHarvestToolProfile() != Profile) continue;
			if (Source == Bar) Bar->SetActivateIndex(Slot);
			else if (!Source->TryUseItemAtSlot(Slot, Pawn)) continue;
			return true;
		}
	}
	return false;
}

EStateTreeRunStatus FSTT_ApproachWork::Tick(FStateTreeExecutionContext& Context, float DeltaTime) const
{
	// 异步导航持有自己的结束回调。没有到下一轮或正在移动时不重新查找资源。
	auto& Data = Context.GetInstanceData(*this);
	auto* Pawn = CastChecked<APawn>(Context.GetOwner());
	auto* Work = Pawn->FindComponentByClass<UAOAllyWork>();
	if (Data.Move.MoveId.IsValid() || !Work->Team.IsValid() || Pawn->GetWorld()->GetTimeSeconds() < Work->ResumeAt)
		return EStateTreeRunStatus::Running;
	// 最后一击结算时收斧动作还控制着位移，等它交还移动权后才按此刻的倒木位置规划起步。
	if (CastChecked<AAOCharacter>(Pawn)->IsPlayingRootMotion()) return EStateTreeRunStatus::Running;
	const auto* Ally = Work->Team->FindMember(Work->Member);
	if (!Ally) return EStateTreeRunStatus::Failed;
	const auto& Orders = Ally->Orders;
	const auto* Order = Orders.FindByPredicate([Work](const auto& O){ return O.Id == Work->Current; });
	if (!Order) return EStateTreeRunStatus::Running;

	// 半径按米换成厘米，包含水平边界。圈内优先取离队员直线距离最近的资源，能否到达交给导航。
	Work->Target.Reset();
	double Best = TNumericLimits<double>::Max();
	UClass* Class = Order->Job == EAOJob::Logging ? AAOHarvestableTree::StaticClass() :
		Order->Job == EAOJob::Mining ? AAOHarvestableRock::StaticClass() : AAOItem::StaticClass();
	for (TActorIterator<AActor> It(Pawn->GetWorld(), Class); It; ++It)
	{
		AActor* Candidate = *It;
		if (Work->Failed.Contains(Candidate) || FVector::DistSquared2D(Work->Center, Candidate->GetActorLocation()) > FMath::Square(Order->Radius*100.)) continue;
		if (auto* Item = Cast<AAOItem>(Candidate))
		{
			if (!Item->bForageable || Item->GetAttachParentActor()) continue;
		}
		else
		{
			auto* Node = Candidate->FindComponentByClass<UAOHarvestableComponent>();
			if (!Node || !Node->CanAcceptHarvestRequest()) continue;
		}
		const double Distance = FVector::DistSquared(Pawn->GetActorLocation(), Candidate->GetActorLocation());
		if (Distance < Best)
		{
			Work->Target = Candidate;
			Best = Distance;
		}
	}

	// 圈内资源可能已被别人采完，这时不再因之前装不下的产物阻塞。
	if (!Work->Target.IsValid())
	{
		Work->RejectedRewards.Remove(Order->Id);
		Work->Advance(Work->Failed.IsEmpty() ? EAOJobStatus::Cleared : EAOJobStatus::Blocked, Data.RetrySeconds);
		return EStateTreeRunStatus::Running;
	}
	// 再次搜索时复查上次装不下的整批产物，仍装不下才让出当前项。能接收后恢复正常作业，不补发旧产物。
	if (const auto* Batch = Work->RejectedRewards.Find(Order->Id))
	{
		bool bOverweight = false;
		if (!UAOInventoryStatics::CanActorFullyAcceptInventoryBatch(Pawn, *Batch, &bOverweight))
		{
			Work->Advance(bOverweight ? EAOJobStatus::Overweight : EAOJobStatus::NoSpace, Data.RetrySeconds);
			return EStateTreeRunStatus::Running;
		}
		Work->RejectedRewards.Remove(Order->Id);
	}
	Work->RequiredTool = Order->Job == EAOJob::Logging ? Data.LoggingTool.Get() :
		Order->Job == EAOJob::Mining ? Data.MiningTool.Get() : nullptr;
	if (Order->Job != EAOJob::Foraging && !EquipWorkTool(Pawn, Work->RequiredTool.Get()))
	{
		Work->Advance(EAOJobStatus::MissingTool, Data.RetrySeconds);
		return EStateTreeRunStatus::Running;
	}

	// 尝试前先记住本目标，成功后再移除。否则路径失败会一直选中同一棵树。
	Work->Failed.Add(Work->Target);
	Work->Team->Report(Work->Member, Order->Id, EAOJobStatus::Working);
	auto* Controller = Cast<AAIController>(Pawn->GetController());
	if (!Controller) return EStateTreeRunStatus::Failed;
	const FVector Location = Work->Target->GetActorLocation();
	const FVector Direction = (Pawn->GetActorLocation()-Location).GetSafeNormal2D();
	FAONavigationMoveRequest Request;
	// 各类工作都按实际可走的站位验收。到点后仍须通过工具命中或拾取检查才能产出。
	Request.Path.SetGoalLocation(Location + Direction * 105.);
	Request.Path.SetAcceptanceRadius(12.f);
	Request.Path.SetReachTestIncludesAgentRadius(false);
	Request.Path.SetAllowPartialPath(false);
	Request.Path.SetProjectGoalLocation(true);
	Request.Path.SetUsePathfinding(true);
	UE_LOG(LogTemp, Log, TEXT("Team order %d approaching %s at %s"), Order->Id, *GetNameSafe(Work->Target.Get()), *Location.ToCompactString());
	return Data.Move.Start(Context, *Controller, Request);
}

void FSTT_ApproachWork::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	// 成功到点、失败重选和玩家撤单都会释放本次移动的唯一编号。
	Context.GetInstanceData(*this).Move.Stop();
}

EStateTreeRunStatus FSTT_PerformWork::Tick(FStateTreeExecutionContext& Context, float DeltaTime) const
{
	auto& Data = Context.GetInstanceData(*this);
	auto* Pawn = CastChecked<APawn>(Context.GetOwner());
	auto* Work = Pawn->FindComponentByClass<UAOAllyWork>();
	auto* AI = Cast<AAIController>(Pawn->GetController());
	AActor* Target = Work->Target.Get();
	// 目标已耗尽、离开范围或奖励被拒收时立刻松手。容量受阻交回搜索状态处理，不算作目标不可达。
	if (!Target || !Work->AllowsHit(Target))
	{
		Work->Failed.Remove(Work->Target);
		return EStateTreeRunStatus::Succeeded;
	}
	Data.Elapsed += DeltaTime;
	if (!AI || Data.Elapsed > Data.Timeout) return EStateTreeRunStatus::Failed;
	// 进入导航容差时角色可能还在刹车。让移动组件自然收步再转身作业，避免工具动作截断最后一步。
	if (!Pawn->GetVelocity().IsNearlyZero()) return EStateTreeRunStatus::Running;
	FVector Aim = Target->GetActorLocation();
	Aim.Z = Pawn->GetActorLocation().Z;
	AI->SetFocalPoint(Aim);
	// 绕行后角色仍朝向最后一段路。起手会锁住朝向，等转向误差收敛到两度内，避免斧刃从细树干旁擦过。
	if (FVector::DotProduct(Pawn->GetActorForwardVector(), (Aim-Pawn->GetActorLocation()).GetSafeNormal2D()) < FMath::Cos(FMath::DegreesToRadians(2.0)))
		return EStateTreeRunStatus::Running;

	// 植物沿用玩家可用的拾取选项。交互层决定距离、遮挡、背包容量和真实转移。
	if (Target->IsA<AAOItem>())
	{
		if (auto* Interaction = Pawn->FindComponentByClass<UAOInteractionComponent>())
			for (const auto& Option : Interaction->QueryOptions(Target))
				if (Option.DisabledReason.IsEmpty() && Interaction->RequestInteraction(Target, Option.ActionTag))
				{
					Work->Failed.Remove(Work->Target);
					return EStateTreeRunStatus::Succeeded;
				}
		return EStateTreeRunStatus::Failed;
	}

	// 工具命中和产出由原能力结算。只要进度持续变化就留在当前节点。
	auto* Node = Target->FindComponentByClass<UAOHarvestableComponent>();
	auto* Hero = UAOHeroComponent::FindHeroComponent(Pawn);
	if (!Node || !Hero) return EStateTreeRunStatus::Failed;
	if (Data.Progress != Node->GetCurrentHarvestProgress())
	{
		Data.Progress = Node->GetCurrentHarvestProgress();
		Data.Elapsed = 0;
	}
	// 手持工具不匹配时暂缓输入。持续无进度超时后跳过该目标，其他候选也不可用时才报告工作受阻。
	auto* Weapons = Pawn->FindComponentByClass<UAOWeaponManagerComponent>();
	auto* Held = Weapons ? Cast<UAOHarvestToolInstance>(Weapons->GetCurrentWeaponInstance()) : nullptr;
	if (!Held || Held->GetHarvestToolProfile() != Work->RequiredTool.Get()) return EStateTreeRunStatus::Running;
	// 同一挥动期间工具树已经接管动作。等能力真正结束才触发下一次，避免按渲染帧重复申请激活。
	const auto* ASC = CastChecked<AAOCharacter>(Pawn)->GetAbilitySystemComponent();
	if (!ASC || ASC->GetActivatableAbilities().ContainsByPredicate([](const FGameplayAbilitySpec& Spec){
		return Spec.IsActive() && Spec.Ability && Spec.Ability->IsA<UGA_Harvest>();
	})) return EStateTreeRunStatus::Running;
	// 输入可能同步触发能力检查。先授予本次起手许可，输入被拒绝时立即收回。
	if (!Work->bToolHeld)
	{
		Work->bToolHeld = true;
		if (!Hero->InjectAbilityInputCommand(AOGameplayTags::Input_Hold, EInputType::Start)) Work->bToolHeld = false;
	}
	if (Work->bToolHeld) Hero->InjectAbilityInputCommand(AOGameplayTags::Input_Hold, EInputType::Trigger);
	return EStateTreeRunStatus::Running;
}

void FSTT_PerformWork::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	// 先撤销目标和起手许可再发松手，工具树处理松手时不能把旧输入续到下一段路上。
	auto* Pawn = CastChecked<APawn>(Context.GetOwner());
	if (auto* Work = Pawn->FindComponentByClass<UAOAllyWork>())
	{
		Work->Target.Reset();
		if (Work->bToolHeld)
		{
			Work->bToolHeld = false;
			if (auto* Hero = UAOHeroComponent::FindHeroComponent(Pawn))
				Hero->InjectAbilityInputCommand(AOGameplayTags::Input_Hold, EInputType::Release);
		}
	}
	if (auto* AI = Cast<AAIController>(Pawn->GetController())) AI->ClearFocus(EAIFocusPriority::Gameplay);
}
