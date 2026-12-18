#pragma once

#include "CoreMinimal.h"
#include "StateTreePropertyRef.h"
#include "StateTreeTaskBase.h"
#include "STT_SelectCombatPosition.generated.h"

class AActor;

USTRUCT()
struct FSTT_SelectCombatPositionInstanceData
{
	GENERATED_BODY()

	// 正在交战的对象。交战评估器写入，选点时用它判定绕行方向和间距。
	UPROPERTY(EditAnywhere, Category = "Input")
	TObjectPtr<AActor> TargetActor = nullptr;

	// 无有效出手区间时希望与对手保留的胶囊表面间距，单位厘米。行为资产配置，供装备未就绪时选点。
	UPROPERTY(EditAnywhere, Category = "Config", meta = (ClampMin = "0.0", Units = "cm"))
	float UnarmedClearance = 70.0f;

	// 一步值得启动的最小水平位移，单位厘米。选点时用来过滤原地完成的请求，也给空手站位留出误差。
	UPROPERTY(EditAnywhere, Category = "Config", meta = (ClampMin = "0.0", Units = "cm"))
	float MinStepDistance = 12.0f;

	// 接近对手正面所付出的额外路程代价，以期望间距为单位。行为选点用它权衡尽快到位和接近侧面。
	UPROPERTY(EditAnywhere, Category = "Config", meta = (ClampMin = "0.0"))
	float FrontExposureCost = 0.0f;

	// 选出的移动目标，写入共享参数，后续 Move To Location 节点消费。
	UPROPERTY(EditAnywhere, Category = "Output", meta = (RefType = "/Script/CoreUObject.Vector"))
	FStateTreePropertyRef Result;
};

// 选择能保持、恢复交战间距的可达位置，使用既有移动能力执行结果。
USTRUCT(DisplayName = "Select Combat Position", Category = "AegisOdyssey|AI")
struct AEGISODYSSEY_API FSTT_SelectCombatPosition : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()
	using FInstanceDataType = FSTT_SelectCombatPositionInstanceData;

	// 为每次激活提供独立的目标、配置和结果引用。
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }

	// 从当前位置验证目标周围的落点和路径。成功时写入落点，无合适路径时交给行为树另选。
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};
