// Fill out your copyright notice in the Description page of Project Settings.

#include "AOAILogicStateTreeComponentBase.h"
#include "Algo/Count.h"
#include "AegisOdyssey/SkillSystem/Core/AOSkillInstance.h"

#include "AegisOdyssey/AOGameplayTags.h"
#include "AegisOdyssey/Character/AOAllyWork.h"
#include "AegisOdyssey/Player/AAOAIPlayerBotController.h"
#include "AegisOdyssey/Character/Enemies/AI/Decision/AOAIDecisionComponent.h"
#include "StateTreeEvents.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AOAILogicStateTreeComponentBase)

UAOAILogicStateTreeComponentBase::UAOAILogicStateTreeComponentBase()
{
	PrimaryComponentTick.bCanEverTick = true;
	bWantsInitializeComponent = true;
}

void UAOAILogicStateTreeComponentBase::ApplyDefaultStateTreeIfNeeded()
{
	if (GetStateTreeAsset() != nullptr || DefaultStateTree == nullptr)
	{
		return;
	}

	SetStateTree(DefaultStateTree);
}

void UAOAILogicStateTreeComponentBase::InitializeComponent()
{
	// 这里只准备配置。队员仍持有敌人行为组件，只有实际启动时才能接收库存提交。
	ApplyDefaultStateTreeIfNeeded();
	Super::InitializeComponent();
}

// 组件卸载时解除决策通知，并走正常停树流程撤销持有的技能请求。
void UAOAILogicStateTreeComponentBase::UninitializeComponent()
{
	StopLogic(TEXT("AI component uninitialized"));
	Super::UninitializeComponent();
}

// 清掉指向已卸下或已销毁技能的请求，再接收本次提交。技能仅换槽时仍可继续执行。
bool UAOAILogicStateTreeComponentBase::ReceiveSkillRequest(const FAOAISkillRequest& Request)
{
	// 启动时评估器也能提交请求，停树后到达的旧请求不得占下一轮名额。
	if (!IsRunning() && InstanceData.GetExecutionState()->CurrentPhase == EStateTreeUpdatePhase::Unset) return false;
	SkillRequests.RemoveAll([](const FAOAISkillRequest& Pending)
	{
		const UAOSkillInstance* Skill = Pending.SkillInstance.Get();
		return Skill == nullptr || !Skill->IsEquipped();
	});
	SkillRequests.Add(Request);
	return true;
}

// 从已有请求计算共存数，技能身份仍然有效且一致的项才占用该技能的名额。
int32 UAOAILogicStateTreeComponentBase::CountSkillRequests(FGameplayTag IntentTag, const UAOSkillInstance& Skill) const
{
	return Algo::CountIf(SkillRequests, [IntentTag, &Skill](const FAOAISkillRequest& Request)
	{
		return Request.IntentTag == IntentTag && Request.SkillInstance.Get() == &Skill;
	});
}

// 即使技能已经卸下，仍让负责处理这个请求的分支取走它，避免无效项留在行为侧。
bool UAOAILogicStateTreeComponentBase::HasSkillRequest(FGameplayTag IntentTag) const
{
	return SkillRequests.ContainsByPredicate([IntentTag](const FAOAISkillRequest& Request)
	{
		return Request.IntentTag == IntentTag;
	});
}

// 按分支标签找到最早的请求，并在行为开始处理时把数据交给调用方。
bool UAOAILogicStateTreeComponentBase::TakeSkillRequest(FGameplayTag IntentTag, FAOAISkillRequest& OutRequest)
{
	const int32 Index = SkillRequests.IndexOfByPredicate([IntentTag](const FAOAISkillRequest& Request)
	{
		return Request.IntentTag == IntentTag;
	});
	if (Index == INDEX_NONE)
	{
		return false;
	}

	OutRequest = MoveTemp(SkillRequests[Index]);
	SkillRequests.RemoveAt(Index);
	return true;
}

// 清空行为当前持有的所有技能请求，同时释放其共存名额。
void UAOAILogicStateTreeComponentBase::ClearSkillRequests()
{
	SkillRequests.Reset();
}

void UAOAILogicStateTreeComponentBase::StartLogic()
{
	// 角色换控制器、全局调试开关和普通重启都从这里复核身份，避免工作与敌对两棵树同时发出指令。
	if (IsRunning()) StopLogic(TEXT("AI behavior restarting"));
	const auto* Pawn = Cast<APawn>(GetOwner());
	if (!Pawn || !Pawn->HasAuthority() || !Cast<AAIController>(Pawn->GetController()) ||
		Pawn->FindComponentByClass<UAOAllyWork>() || !GetStateTreeAsset()) return;
	BindInventoryDecisionEvents();
	Super::StartLogic();
	if (!IsRunning()) StopLogic(TEXT("AI behavior ended on entry"));
}

void UAOAILogicStateTreeComponentBase::StopLogic(const FString& Reason)
{
	// 先断开提交入口，再让引擎退出任务，保留 ExitState 所需的上下文直到引擎真正返回。
	const bool bActive = IsRunning() || GetStateTreeRunStatus() != EStateTreeRunStatus::Unset;
	UnbindInventoryDecisionEvents();
	Super::StopLogic(Reason);
	if (InstanceData.GetExecutionState()->CurrentPhase != EStateTreeUpdatePhase::Unset) return;
	ClearSkillRequests();
	bHasPendingSubmittedInventoryDecisionEvent = false;
	PendingSubmittedInventoryDecisionEvent = {};
	InstanceData.Reset();
	bIsPaused = false;
	// 父类 EndPlay 和卸载都可能请求停树。已经停止的组件不能取消后来由工作树启动的动作。
	if (!bActive) return;
	auto* Pawn = Cast<APawn>(GetOwner());
	if (auto* Bot = Pawn ? Cast<AAOAIPlayerBotController>(Pawn->GetController()) : nullptr)
		Bot->ClearBehaviorActions();
}

// 角色切换控制器和全局调试开关都会请求重启，统一从启动入口清旧树、确认身份后再执行。
void UAOAILogicStateTreeComponentBase::RestartLogic()
{
	StartLogic();
}

void UAOAILogicStateTreeComponentBase::BindInventoryDecisionEvents()
{
	AActor* OwnerActor = GetOwner();
	if (OwnerActor == nullptr)
	{
		return;
	}

	UAOAIDecisionComponent* DecisionComponent = UAOAIDecisionComponent::FindAIDecisionComponent(OwnerActor);
	if (CachedDecisionComponent == DecisionComponent && SubmittedInventoryDecisionChangedHandle.IsValid())
	{
		return;
	}

	UnbindInventoryDecisionEvents();

	CachedDecisionComponent = DecisionComponent;
	if (CachedDecisionComponent == nullptr)
	{
		return;
	}

	SubmittedInventoryDecisionChangedHandle = CachedDecisionComponent->OnSubmittedInventoryDecisionChanged().AddUObject(
		this,
		&ThisClass::HandleSubmittedInventoryDecisionChanged);
}

void UAOAILogicStateTreeComponentBase::UnbindInventoryDecisionEvents()
{
	if (CachedDecisionComponent != nullptr && SubmittedInventoryDecisionChangedHandle.IsValid())
	{
		CachedDecisionComponent->OnSubmittedInventoryDecisionChanged().Remove(SubmittedInventoryDecisionChangedHandle);
	}

	SubmittedInventoryDecisionChangedHandle.Reset();
	CachedDecisionComponent = nullptr;
}

void UAOAILogicStateTreeComponentBase::HandleSubmittedInventoryDecisionChanged(
	const FAOAIInventoryDecisionResult& SubmittedInventoryDecision)
{
	if (!TryDispatchSubmittedInventoryDecisionEvent(SubmittedInventoryDecision))
	{
		bHasPendingSubmittedInventoryDecisionEvent = true;
		PendingSubmittedInventoryDecisionEvent = SubmittedInventoryDecision;
	}
}

bool UAOAILogicStateTreeComponentBase::TryDispatchSubmittedInventoryDecisionEvent(
	const FAOAIInventoryDecisionResult& SubmittedInventoryDecision)
{
	if (!IsRunning())
	{
		return false;
	}

	FStateTreeEvent Event;
	Event.Tag = SubmittedInventoryDecision.bHasAction
		? AOGameplayTags::AI_Event_InventoryDecision_Updated
		: AOGameplayTags::AI_Event_InventoryDecision_Cleared;

	FInstancedStruct Payload;
	Payload.InitializeAs<FAOAIInventoryDecisionResult>(SubmittedInventoryDecision);
	Event.Payload = FConstStructView(Payload);

	SendStateTreeEvent(Event);
	return true;
}

void UAOAILogicStateTreeComponentBase::TickComponent(
	float DeltaTime,
	ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	// 自然完成时引擎已执行各节点退出，组件仍可能保留 Running 标志，不能等下一次启动才清理。
	if (GetStateTreeRunStatus() != EStateTreeRunStatus::Running)
	{
		StopLogic(TEXT("AI behavior finished"));
		return;
	}
	if (bHasPendingSubmittedInventoryDecisionEvent
		&& TryDispatchSubmittedInventoryDecisionEvent(PendingSubmittedInventoryDecisionEvent))
	{
		bHasPendingSubmittedInventoryDecisionEvent = false;
		PendingSubmittedInventoryDecisionEvent = FAOAIInventoryDecisionResult();
	}
}
