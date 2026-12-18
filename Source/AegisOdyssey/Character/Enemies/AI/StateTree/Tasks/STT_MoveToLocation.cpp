#include "STT_MoveToLocation.h"

#include "AegisOdyssey/AbilitySystem/Abilities/Attack/Locomotion/GA_NavigationMove.h"
#include "AegisOdyssey/Character/Enemies/AI/Decision/AOAIDecisionComponent.h"
#include "GameFramework/Pawn.h"
#include "Engine/World.h"
#include "StateTreeAsyncExecutionContext.h"
#include "StateTreeExecutionContext.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(STT_MoveToLocation)

// 树可以挂在控制器或 Pawn 上。都沿现有占有关系解析，找不到则由入口报告失败。
AAIController* FAOStateTreeNavigationMove::ResolveController(const FStateTreeExecutionContext& Context)
{
	if (AAIController* Controller = Cast<AAIController>(Context.GetOwner()))
	{
		return Controller;
	}
	const APawn* Pawn = Cast<APawn>(Context.GetOwner());
	return Pawn ? Cast<AAIController>(Pawn->GetController()) : nullptr;
}

// 异步回调持弱执行上下文，旧状态离开后回调不会完成新状态。
// 立即到点或激活失败直接返回，让 StateTree 走同一套成功与失败条件。
EStateTreeRunStatus FAOStateTreeNavigationMove::Start(FStateTreeExecutionContext& Context, AAIController& Controller,
	const FAONavigationMoveRequest& Request)
{
	const EAONavigationMoveResult Result = UGA_NavigationMove::StartMove(Controller.GetPawn(), Request,
		[WeakContext = Context.MakeWeakExecutionContext()](EAONavigationMoveResult Finished)
		{
			WeakContext.FinishTask(UGA_NavigationMove::IsSuccessfulMove(Finished)
				? EStateTreeFinishTaskType::Succeeded : EStateTreeFinishTaskType::Failed);
		}, Ability, MoveId);
	if (Result == EAONavigationMoveResult::InProgress)
	{
		return EStateTreeRunStatus::Running;
	}
	return UGA_NavigationMove::IsSuccessfulMove(Result) ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Failed;
}

// 先放弃当前行为的标识，再把停止请求交给 GA，避免完成回调重入时仍持有旧移动。
void FAOStateTreeNavigationMove::Stop()
{
	UGA_NavigationMove* ActiveAbility = Ability.Get();
	const FGuid EndingId = MoveId;
	Ability.Reset();
	MoveId.Invalidate();
	if (ActiveAbility)
	{
		ActiveAbility->RequestStop(EndingId);
	}
}

// 进入时只读一次目的地；逐帧只观察提交意图，不重复发导航请求或改变已经选好的路线。
FSTT_MoveToLocation::FSTT_MoveToLocation()
{
	bShouldCallTick = true;
	bShouldCopyBoundPropertiesOnTick = false;
	bShouldCopyBoundPropertiesOnExitState = false;
}

// 读取资产的目标、意图、步态和寻路参数，控制器或位置无效时失败；其余交给同一个 GA。
// 只有能力真的开始或已经成功到点时才记一次执行，未能激活不冒充已经走过一步。
EStateTreeRunStatus FSTT_MoveToLocation::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	AAIController* Controller = FAOStateTreeNavigationMove::ResolveController(Context);
	if (!Controller || !FAISystem::IsValidLocation(Data.GoalLocation))
	{
		return EStateTreeRunStatus::Failed;
	}

	FAONavigationMoveRequest Request;
	Request.IntentTag = Data.DecisionIntentTag;
	Request.Path.SetGoalLocation(Data.GoalLocation);
	Request.Path.SetNavigationFilter(Data.FilterClass ? Data.FilterClass : Controller->GetDefaultNavigationFilterClass());
	Request.Path.SetAcceptanceRadius(Data.AcceptableRadius);
	Request.Path.SetAllowPartialPath(Data.bAllowPartialPath);
	Request.Path.SetCanStrafe(Data.bAllowStrafe);
	Request.Path.SetReachTestIncludesAgentRadius(Data.bReachTestIncludesAgentRadius);
	Request.Path.SetReachTestIncludesGoalRadius(Data.bReachTestIncludesGoalRadius);
	Request.Path.SetRequireNavigableEndLocation(Data.bRequireNavigableEndLocation);
	Request.Path.SetProjectGoalLocation(Data.bProjectGoalLocation);
	Request.Path.SetUsePathfinding(true);
	Request.bFinishAfterStep = Data.bFinishAfterStep;
	Request.bUseWalkingGait = Data.bUseWalkingGait;
	Request.bAllowBehaviorCancel = Data.bAllowBehaviorCancel;
	const EStateTreeRunStatus Status = Data.Move.Start(Context, *Controller, Request);
	if (Status != EStateTreeRunStatus::Failed && Data.DecisionIntentTag.IsValid())
	{
		if (UAOAIDecisionComponent* Decision = UAOAIDecisionComponent::FindAIDecisionComponent(Controller))
		{
			Decision->CommitExecutedIntent(Data.DecisionIntentTag, Controller->GetWorld()->GetTimeSeconds());
		}
	}
	return Status;
}

// 仅在节点开启意图重选且允许主动取消时检查提交结果。新意图让任务退出，由 ExitState 撤销对应请求。
// 关闭意图重选的节点等待 GA 完成；状态树的显式转换和角色系统的打断仍各自生效。
EStateTreeRunStatus FSTT_MoveToLocation::Tick(FStateTreeExecutionContext& Context, float DeltaTime) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (Data.bReplanOnIntentChange && Data.bAllowBehaviorCancel && Data.DecisionIntentTag.IsValid())
	{
		const UAOAIDecisionComponent* Decision = UAOAIDecisionComponent::FindAIDecisionComponent(Cast<AActor>(Context.GetOwner()));
		if (Decision && !Decision->MatchesCurrentDecisionTag(Data.DecisionIntentTag))
		{
			return EStateTreeRunStatus::Failed;
		}
	}
	return EStateTreeRunStatus::Running;
}

// 结束此节点对移动的所有权。受保护的导航仍可按能力自己的条件自然结束。
void FSTT_MoveToLocation::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	Context.GetInstanceData(*this).Move.Stop();
}
