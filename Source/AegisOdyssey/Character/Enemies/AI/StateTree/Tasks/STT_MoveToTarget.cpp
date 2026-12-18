#include "STT_MoveToTarget.h"

#include "AegisOdyssey/AbilitySystem/Abilities/Attack/Locomotion/GA_NavigationMove.h"
#include "AegisOdyssey/Player/AAOAIPlayerBotController.h"
#include "StateTreeExecutionContext.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(STT_MoveToTarget)

// Tick 读取事件发生后的目标绑定。导航完成由 GA 推送，节点不会重复发移动命令。
FSTT_MoveToTarget::FSTT_MoveToTarget()
{
	bShouldCallTick = true;
	bShouldCopyBoundPropertiesOnTick = true;
	bShouldCopyBoundPropertiesOnExitState = false;
}

// 进入状态时解析目标，目标失效则把失败交回状态树。
// 目标有效时按节点配置发出跟随请求，由移动能力寻路并报告结束原因。
EStateTreeRunStatus FSTT_MoveToTarget::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	AAIController* Controller = FAOStateTreeNavigationMove::ResolveController(Context);
	AActor* Target = Controller ? ResolveTargetActor(Data, *Controller) : nullptr;
	if (!IsValid(Target))
	{
		return EStateTreeRunStatus::Failed;
	}

	Data.StartedTarget = Target;
	FAONavigationMoveRequest Request;
	Request.Path.SetGoalActor(Target);
	Request.Path.SetNavigationFilter(Data.FilterClass ? Data.FilterClass : Controller->GetDefaultNavigationFilterClass());
	Request.Path.SetAllowPartialPath(Data.bAllowPartialPath);
	Request.Path.SetAcceptanceRadius(Data.AcceptableRadius);
	Request.Path.SetCanStrafe(Data.bAllowStrafe);
	Request.Path.SetReachTestIncludesAgentRadius(Data.bReachTestIncludesAgentRadius);
	Request.Path.SetReachTestIncludesGoalRadius(Data.bReachTestIncludesGoalRadius);
	Request.Path.SetRequireNavigableEndLocation(Data.bRequireNavigableEndLocation);
	Request.Path.SetProjectGoalLocation(Data.bProjectGoalLocation);
	Request.Path.SetUsePathfinding(true);
	Request.bKeepFollowing = Data.bTrackMovingGoal;
	Request.bAllowBehaviorCancel = Data.bAllowBehaviorCancel;
	return Data.Move.Start(Context, *Controller, Request);
}

// 换人时让旧能力按当前规则收尾。持续追同一个目标的位置变化由导航系统处理。
EStateTreeRunStatus FSTT_MoveToTarget::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	AAIController* Controller = FAOStateTreeNavigationMove::ResolveController(Context);
	if (Data.bTrackTargetActorChanges && Data.bAllowBehaviorCancel && Controller
		&& ResolveTargetActor(Data, *Controller) != Data.StartedTarget.Get())
	{
		Data.Move.Stop();
	}
	return EStateTreeRunStatus::Running;
}

// 释放状态对请求的引用及目标。能力接受取消时，负责取消 GT 和触发结束回调。
void FSTT_MoveToTarget::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.StartedTarget.Reset();
	Data.Move.Stop();
}

// 显式绑定抢占控制器感知目标。缺少绑定和控制器感知接口时返回空，交给入口处理。
AActor* FSTT_MoveToTarget::ResolveTargetActor(const FInstanceDataType& Data, AAIController& Controller)
{
	if (Data.TargetActor)
	{
		return Data.TargetActor;
	}
	const AAOAIPlayerBotController* BotController = Cast<AAOAIPlayerBotController>(&Controller);
	return BotController ? BotController->GetCurrentTarget() : nullptr;
}
