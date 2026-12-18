#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "NavFilters/NavigationQueryFilter.h"
#include "StateTreeTaskBase.h"
#include "STT_MoveToLocation.h"
#include "STT_MoveToTarget.generated.h"

class AActor;

USTRUCT()
struct FSTT_MoveToTargetInstanceData
{
	GENERATED_BODY()

	// 可选的外部目标绑定。
	// 如果 StateTree 没有显式绑定这个值，就回退到 AAOAIPlayerBotController::CurrentTarget。
	UPROPERTY(EditAnywhere, Category = "Input")
	TObjectPtr<AActor> TargetActor = nullptr;

	// 到点容差，单位厘米。节点配置传给寻路系统，决定离目标多远时算到达。
	UPROPERTY(EditAnywhere, Category = "Config", meta = (ClampMin = "0.0", UIMin = "0.0"))
	float AcceptableRadius = 100.0f;

	// 可选的导航过滤器。
	// 不填时使用 AIController 默认的导航过滤器。
	UPROPERTY(EditAnywhere, Category = "Config")
	TSubclassOf<UNavigationQueryFilter> FilterClass;

	// 是否允许横移。
	// 开启后，移动朝向和面朝方向可以不完全一致。
	UPROPERTY(EditAnywhere, Category = "Config")
	bool bAllowStrafe = false;

	// 是否接受部分路径。
	// 开启后，即使当前只能寻到一条“不完整但可走”的路径，也会先执行移动。
	UPROPERTY(EditAnywhere, Category = "Config")
	bool bAllowPartialPath = true;

	// 持续跟随开关。启用后，即使到过目标附近，也可随同一个目标继续移动。
	UPROPERTY(EditAnywhere, Category = "Config")
	bool bTrackMovingGoal = true;

	// 目标换人时允许本次追击结束，由行为对新目标重新发出请求。
	UPROPERTY(EditAnywhere, Category = "Config")
	bool bTrackTargetActorChanges = true;

	// 终点如果不能落在可导航区域上，是否直接判定为无效请求。
	UPROPERTY(EditAnywhere, Category = "Config")
	bool bRequireNavigableEndLocation = true;

	// 是否先把目标位置投影到 NavMesh 上再寻路。
	UPROPERTY(EditAnywhere, Category = "Config")
	bool bProjectGoalLocation = true;

	// 自身胶囊是否计入到点距离。由节点配置决定引擎何时报告到达。
	UPROPERTY(EditAnywhere, Category = "Config")
	bool bReachTestIncludesAgentRadius = true;

	// 目标胶囊是否计入到点距离。开启时，不同体型可采用相同的表面容差。
	UPROPERTY(EditAnywhere, Category = "Config")
	bool bReachTestIncludesGoalRadius = true;

	// 请求是否随主动离开状态而停止。导航失败、强制状态与对象消失仍能结束移动。
	UPROPERTY(EditAnywhere, Category = "Config")
	bool bAllowBehaviorCancel = true;

	// 当前行为拥有的导航能力标识。只有这一段移动的回调能完成本节点。
	FAOStateTreeNavigationMove Move;

	// 激活时解析出的追击目标，用弱引用识别后续换人或丢失。
	TWeakObjectPtr<AActor> StartedTarget;
};

USTRUCT(DisplayName="Move To Target", Category="AegisOdyssey|AI")
struct AEGISODYSSEY_API FSTT_MoveToTarget : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FSTT_MoveToTargetInstanceData;

	// 目标可能由绑定更新，节点会观察换人。路径进展仍由 GT 回调。
	FSTT_MoveToTarget();

	// 为当前角色的追击节点分配独立的目标绑定和移动标识。
	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	// 根据目标和配置建立追击，交给角色导航能力执行。
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	// 发现换目标时按当前取消规则释放旧追击，完成后由状态树重选。
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
	// 退出时放弃本节点对当前导航的控制。
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;

private:
	// 优先读取状态树的显式目标，缺少绑定时使用原有控制器的当前目标。
	static AActor* ResolveTargetActor(const FInstanceDataType& Data, AAIController& Controller);
};
