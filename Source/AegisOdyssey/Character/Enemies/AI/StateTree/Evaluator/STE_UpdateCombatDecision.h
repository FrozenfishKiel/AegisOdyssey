#pragma once

#include "CoreMinimal.h"
#include "AegisOdyssey/Character/Enemies/AI/Decision/AOAIDecisionTypes.h"
#include "GameplayTagContainer.h"
#include "StateTreeEvaluatorBase.h"
#include "STE_UpdateCombatDecision.generated.h"

class AActor;

USTRUCT()
struct FUpdateCombatDecisionInstanceData
{
	GENERATED_BODY()

	// 环境评估器送来的当帧武器观测。没有近战感知的角色可以省略绑定，默认没有可响应的来势。
	UPROPERTY(EditAnywhere, Category="Input", meta=(Optional))
	FAOObservedMeleeThreat WeaponThreat;

	// 主动弹反最多提前多少秒发起。防御动作自己的窗口及实际命中最终决定结果。
	UPROPERTY(EditAnywhere, Category = "Config", meta=(ClampMin="0"))
	float ParryLeadSeconds = 0.15f;

	// 挡住一击后愿意继续提防同一对手的最长时间（秒）。仅在对手仍位于可见攻击范围内时生效。
	UPROPERTY(EditAnywhere, Category="Config", meta=(ClampMin="0", Units="s"))
	float GuardFollowupSeconds = 0.32f;

	// 真实连中或重创给翻滚带来的额外分数；它使成功脱离追击比留在原位继续举挡更有价值。
	UPROPERTY(EditAnywhere, Category="Config", meta=(ClampMin="0"))
	int32 ImpactEscapeBonus = 26;
	// 实际出弹反所需的最低时机把握；准备欲望仍能反映观测到的微弱迹象。
	UPROPERTY(EditAnywhere, Category="Config", meta=(ClampMin="0", ClampMax="1"))
	float MinimumParryConfidence = 0.55f;

	// 可及时脱离来势又能保留出手位置的短步收益。只在环境已核对落点、时间和通道时加给走位。
	UPROPERTY(EditAnywhere, Category="Config", meta=(ClampMin="0"))
	int32 ClearStepBonus = 20;

	// 当前决策评估所观察到的目标。
	UPROPERTY(EditAnywhere, Category = "Input")
	TObjectPtr<AActor> CurrentTarget = nullptr;

	// 当前目标与自身的距离，供决策组件计算距离相关因子。
	UPROPERTY(EditAnywhere, Category = "Input")
	float DistanceToTarget = 0.0f;

	// 当前目标是否已经进入自身攻击距离。
	UPROPERTY(EditAnywhere, Category = "Input")
	bool bIsInAttackRange = false;

	// 当前是否存在有效目标。
	UPROPERTY(EditAnywhere, Category = "Input")
	bool bHasTarget = false;

	// 可选的观测意图标签；未配置时默认回落到本帧选中的主意图。
	UPROPERTY(EditAnywhere, Category = "Config")
	FGameplayTag ObservedIntentTag;

	// 本帧评估出的主战斗意图，属于旧接口兼容输出，同时仍可用于调试观察。
	UPROPERTY(EditAnywhere, Category = "Output")
	FGameplayTag SelectedIntentTag;

	// 选中主意图的整数欲望，供行为树绑定和调试读取。
	UPROPERTY(EditAnywhere, Category = "Output")
	int32 SelectedIntentDesire = 0;

	// 选中主意图的整数选优分数。
	UPROPERTY(EditAnywhere, Category = "Output")
	int32 SelectedIntentScore = 0;

	// 实际被拿来查询指标的意图标签。
	UPROPERTY(EditAnywhere, Category = "Output")
	FGameplayTag ResolvedObservedIntentTag;

	// 被观测意图的整数欲望，用于调试对照。
	UPROPERTY(EditAnywhere, Category = "Output")
	int32 ObservedIntentDesire = 0;

	// 被观测意图本轮的整数选优分数。
	UPROPERTY(EditAnywhere, Category = "Output")
	int32 ObservedIntentScore = 0;

	// 当前是否成功拿到了观测意图的运行时指标。
	UPROPERTY(EditAnywhere, Category = "Output")
	bool bHasObservedIntentMetrics = false;

	// 上一次正式进入执行链的主意图标签。
	UPROPERTY(EditAnywhere, Category = "Output")
	FGameplayTag LastExecutedIntentTag;

	// 当前连续重复执行同一主意图的次数。
	UPROPERTY(EditAnywhere, Category = "Output")
	int32 RepeatedIntentCount = 0;

	UPROPERTY(EditAnywhere, Category = "Output")
	FAOAIDecisionTacticalState TacticalState;

};

USTRUCT(DisplayName = "Update Combat Decision", Category = "AegisOdyssey|AI")
struct AEGISODYSSEY_API FSTE_UpdateCombatDecision : public FStateTreeEvaluatorCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FUpdateCombatDecisionInstanceData;

	FSTE_UpdateCombatDecision() = default;

	// StateTree 用这个类型分配每只角色独立的事实输入和意图输出。
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }

	// 每轮收集战斗事实，把近期交手计入普攻欲望，并把评分和候选更新给行为层。
	virtual void Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
};
