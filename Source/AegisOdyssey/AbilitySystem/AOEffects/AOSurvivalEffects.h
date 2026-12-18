#pragma once

#include "GameplayEffect.h"
#include "NativeGameplayTags.h"
#include "GameplayEffectExecutionCalculation.h"
#include "GameplayEffectCustomApplicationRequirement.h"
#include "AOSurvivalEffects.generated.h"

AEGISODYSSEY_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_State_Carry_AtLimit);

/** 授予角色初始容量和两项生存资源。 */
UCLASS()
class AEGISODYSSEY_API UAOSurvivalInitialEffect : public UGameplayEffect
{
	GENERATED_BODY()
public:
	// 把容量和起始储备暴露为初始化 GE 的修饰量。
	UAOSurvivalInitialEffect();
};

/** 玩家控制角色且存活期间，按 GE 的周期消耗两项储备。 */
UCLASS()
class AEGISODYSSEY_API UAOSurvivalDecayEffect : public UGameplayEffect
{
	GENERATED_BODY()
public:
	// 配置两项周期减量，首个周期从效果应用后开始计时。
	UAOSurvivalDecayEffect();
};

/** 达到负重上限时生效，向移速结算和冲刺能力提供各自需要的状态。 */
UCLASS()
class AEGISODYSSEY_API UAOSurvivalCarryLimitEffect : public UGameplayEffect
{
	GENERATED_BODY()
public:
	// 满载状态用同一个效果管理速度和冲刺，进入与解除时两项限制必须同步变化。
	UAOSurvivalCarryLimitEffect();
};

/** 饱食或水分归零时降低自然体力恢复。 */
UCLASS()
class AEGISODYSSEY_API UAOSurvivalVigorPenaltyEffect : public UGameplayEffect
{
	GENERATED_BODY()
public:
	// 配置耗尽期间的恢复倍率，供自然 Vigor 结算读取。
	UAOSurvivalVigorPenaltyEffect();
};

/** 用当前生命和最大生命计算一次可扣生命，使耗尽伤害保留至少一点生命。 */
UCLASS()
class AEGISODYSSEY_API UAOSurvivalHealthLossCalculation : public UGameplayEffectExecutionCalculation
{
	GENERATED_BODY()
public:
	// 读取目标当下生命，将本次非致死扣减交给现有 Health 属性结算。
	virtual void Execute_Implementation(const FGameplayEffectCustomExecutionParameters& Parameters,
		FGameplayEffectCustomExecutionOutput& Output) const override;
};

/** 饥渴耗尽期间的周期生命扣减，周期和扣减比例由该效果配置。 */
UCLASS()
class AEGISODYSSEY_API UAOSurvivalHealthLossEffect : public UGameplayEffect
{
	GENERATED_BODY()
public:
	// 注册非致死执行计算，并在应用后的第一个周期结算。
	UAOSurvivalHealthLossEffect();

	// 单次最多扣除的最大生命比例。执行计算结合当前生命限制最后一跳。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Survival", meta = (ClampMin = "0", ClampMax = "1"))
	float MaxHealthLossFraction = 0.02f;
};

/** 根据当前属性拒绝不会产生恢复的吃喝请求，使库存保留该份物品。 */
UCLASS()
class AEGISODYSSEY_API UAOSurvivalRecoveryRequirement : public UGameplayEffectCustomApplicationRequirement
{
	GENERATED_BODY()
public:
	// 存活且实际缺少配置的资源时允许应用物品效果。
	virtual bool CanApplyGameplayEffect_Implementation(const UGameplayEffect* Effect,
		const FGameplayEffectSpec& Spec, UAbilitySystemComponent* ASC) const override;
};

/** 根据物品效果配置恢复饱食或水分。 */
UCLASS()
class AEGISODYSSEY_API UAOSurvivalRecoveryCalculation : public UGameplayEffectExecutionCalculation
{
	GENERATED_BODY()
public:
	// 读取本物品效果选择的属性和回复量，将变化交给 GAS。
	virtual void Execute_Implementation(const FGameplayEffectCustomExecutionParameters& Parameters,
		FGameplayEffectCustomExecutionOutput& Output) const override;
};

/** 配在现有消耗品 Fragment 里的瞬时恢复效果。 */
UCLASS()
class AEGISODYSSEY_API UAOSurvivalItemRecoveryEffect : public UGameplayEffect
{
	GENERATED_BODY()
public:
	// 接入恢复结算和应用条件，让只读数值变化与真实物品消耗一致。
	UAOSurvivalItemRecoveryEffect();

	// 物品补充的资源。设计在效果资产中选择饱食或水分，需求检查和结算读取同一个属性。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Survival")
	FGameplayAttribute RecoveryAttribute;

	// 一份物品恢复的数值。由效果资产配置并应用到选中的资源，最终值由属性集限制在 100。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Survival", meta = (DisplayName = "回复量", ClampMin = "0"))
	float RecoveryAmount = 25.f;
};