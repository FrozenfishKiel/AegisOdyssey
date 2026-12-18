#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "GameplayTagContainer.h"
#include "NavFilters/NavigationQueryFilter.h"
#include "StateTreeTaskBase.h"
#include "STT_MoveToLocation.generated.h"

class UGA_NavigationMove;
struct FAONavigationMoveRequest;

// 行为树只持有当前请求的标识。真实移动由服务端 GA 和它的 GT 持有。
struct FAOStateTreeNavigationMove
{
	// 从当前行为的 Pawn 或 Controller 找出服务端导航控制器。
	static AAIController* ResolveController(const FStateTreeExecutionContext& Context);

	// 激活角色的导航能力，并把同步或异步结束结果交给本次 StateTree 激活。
	EStateTreeRunStatus Start(FStateTreeExecutionContext& Context, AAIController& Controller, const FAONavigationMoveRequest& Request);

	// 释放本行为的移动标识。如果 GA 接受主动取消，它会收尾实际导航。
	void Stop();

	// 角色持有的 GA 实例。弱引用避免树的退出阶段延长能力生命周期。
	TWeakObjectPtr<UGA_NavigationMove> Ability;

	// 只用于本次移动的唯一标识。旧任务不能用它取消下一次移动。
	FGuid MoveId;
};

USTRUCT()
struct FSTT_MoveToLocationInstanceData
{
	GENERATED_BODY()

	// 本次移动执行的决策意图；有值时记录真实启动，允许行为取消时可为新的提交结果停止此请求。巡逻留空。
	UPROPERTY(EditAnywhere, Category = "Config")
	FGameplayTag DecisionIntentTag;

	// 要前往的目标点。建议绑定到父状态共享参数里的 PatrolLocation 之类的变量。
	UPROPERTY(EditAnywhere, Category = "Input")
	FVector GoalLocation = FVector::ZeroVector;

	// 目的地的允许误差，单位厘米。导航使用它判断是否到点。
	UPROPERTY(EditAnywhere, Category = "Config", meta = (ClampMin = "0.0", UIMin = "0.0"))
	float AcceptableRadius = 100.0f;

	// 本段路径允许经过的导航区域。空值使用控制器的默认过滤规则。
	UPROPERTY(EditAnywhere, Category = "Config")
	TSubclassOf<UNavigationQueryFilter> FilterClass;

	// 是否可以保持当前朝向移动。横移时通常启用。
	UPROPERTY(EditAnywhere, Category = "Config")
	bool bAllowStrafe = false;

	// 是否可先走一段可达的路径。路径终点仍须满足本次到点或短步条件才算成功。
	UPROPERTY(EditAnywhere, Category = "Config")
	bool bAllowPartialPath = true;

	// 是否要求路径终点可导航，避免把无法站立的位置当成目的地。
	UPROPERTY(EditAnywhere, Category = "Config")
	bool bRequireNavigableEndLocation = true;

	// 寻路前是否把目的地映射到邻近的导航面。适用于场景摆放点有少量偏差的情况。
	UPROPERTY(EditAnywhere, Category = "Config")
	bool bProjectGoalLocation = true;

	// 是否将自身胶囊半径计入到点容差。短距离侧移可以关闭以免原地判定到点。
	UPROPERTY(EditAnywhere, Category = "Config")
	bool bReachTestIncludesAgentRadius = true;

	// 是否在引擎到点判定中计入目标半径。位置目标通常没有可计入的半径。
	UPROPERTY(EditAnywhere, Category = "Config")
	bool bReachTestIncludesGoalRadius = true;

	// 是否允许按角色 GA 的短步时间收步。普通定点移动使用到点结果。
	UPROPERTY(EditAnywhere, Category = "Config")
	bool bFinishAfterStep = false;

	// 这段定点移动是否使用共用的走路步态。行为资产可按巡逻、追击或贴身走位分别选择。
	UPROPERTY(EditAnywhere, Category = "Config")
	bool bUseWalkingGait = false;

	// 行为切换时能否主动停止这一段移动。仍可被角色的强制状态打断。
	UPROPERTY(EditAnywhere, Category = "Config")
	bool bAllowBehaviorCancel = true;

	// 意图变化能否触发本节点提前退出。短步可关闭此项，让行为树的显式转换仍能主动打断。
	UPROPERTY(EditAnywhere, Category = "Config", meta = (EditCondition = "bAllowBehaviorCancel"))
	bool bReplanOnIntentChange = true;

	// 本次状态所拥有的移动请求。角色 GA 异步结束时通过它通知状态树。
	FAOStateTreeNavigationMove Move;
};

USTRUCT(DisplayName = "Move To Location", Category = "AegisOdyssey|AI")
struct AEGISODYSSEY_API FSTT_MoveToLocation : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FSTT_MoveToLocationInstanceData;

	// 路径完成由能力回调推进；Tick 只处理决策是否已经要求换动作。
	FSTT_MoveToLocation();

	// 为不同角色和不同状态提供独立的导航请求数据。
	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	// 将状态树绑定的走位点或巡逻点交给角色的移动能力。
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	// 节点允许随意图重选时读取提交结果，并让退出流程撤销当前请求。
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, float DeltaTime) const override;
	// 状态被抢占时，仅向对应的能力激活请求停止。
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};
