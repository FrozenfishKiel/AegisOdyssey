#include "AOSurvivalEffects.h"

#include "AbilitySystemComponent.h"
#include "AegisOdyssey/AbilitySystem/Attributes/Core/AOHealthAttributeSet.h"
#include "AegisOdyssey/AbilitySystem/Attributes/Core/AOSurvivalAttributeSet.h"
#include "GameplayEffectComponents/CustomCanApplyGameplayEffectComponent.h"
#include "GameplayEffectComponents/TargetTagsGameplayEffectComponent.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AOSurvivalEffects)

UE_DEFINE_GAMEPLAY_TAG(TAG_State_Carry_AtLimit, "State.Carry.AtLimit");

namespace
{
	// 以标准 GE Modifier 表达默认值，资产编辑器可直接修改周期和每项幅度。
	void AddModifier(TArray<FGameplayModifierInfo>& Modifiers, const FGameplayAttribute& Attribute,
		EGameplayModOp::Type Operation, float Amount)
	{
		FGameplayModifierInfo& Modifier = Modifiers.AddDefaulted_GetRef();
		Modifier.Attribute = Attribute;
		Modifier.ModifierOp = Operation;
		Modifier.ModifierMagnitude = FScalableFloat(Amount);
	}
}

UAOSurvivalInitialEffect::UAOSurvivalInitialEffect()
{
	// 初始效果只执行一次。容量作为基值，以便后续装备效果可按普通 GAS 规则修改。
	DurationPolicy = EGameplayEffectDurationType::Instant;
	AddModifier(Modifiers, UAOSurvivalAttributeSet::GetMaxCarryWeightAttribute(), EGameplayModOp::Override, 30000.f);
	AddModifier(Modifiers, UAOSurvivalAttributeSet::GetSatietyAttribute(), EGameplayModOp::Override, 100.f);
	AddModifier(Modifiers, UAOSurvivalAttributeSet::GetHydrationAttribute(), EGameplayModOp::Override, 100.f);
}

UAOSurvivalDecayEffect::UAOSurvivalDecayEffect()
{
	// 两种资源共享一次周期执行，属性集负责截断各自的消耗结果。
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	Period = FScalableFloat(5.f);
	bExecutePeriodicEffectOnApplication = false;
	AddModifier(Modifiers, UAOSurvivalAttributeSet::GetSatietyAttribute(), EGameplayModOp::Additive, -0.5f);
	AddModifier(Modifiers, UAOSurvivalAttributeSet::GetHydrationAttribute(), EGameplayModOp::Additive, -1.f);
}

UAOSurvivalCarryLimitEffect::UAOSurvivalCarryLimitEffect()
{
	// 用一个持续 GE 把倍率和冲刺限制绑定到同一段满载生命周期。
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	AddModifier(Modifiers, UAOSurvivalAttributeSet::GetCarrySpeedMultiplierAttribute(), EGameplayModOp::Override, 0.7f);

	// 原生效果在 CDO 构造时创建具名子对象，蓝图子类加载时可以稳定继承该组件。
	UTargetTagsGameplayEffectComponent* TargetTags = CreateDefaultSubobject<UTargetTagsGameplayEffectComponent>(TEXT("CarryLimitTags"));
	GEComponents.Add(TargetTags);
	FInheritedTagContainer Tags;
	Tags.Added.AddTag(TAG_State_Carry_AtLimit);
	TargetTags->SetAndApplyTargetTagChanges(Tags);
}

UAOSurvivalVigorPenaltyEffect::UAOSurvivalVigorPenaltyEffect()
{
	// 倍率作为持续修饰量，与周期扣血效果分别交给 GAS 管理。
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	AddModifier(Modifiers, UAOSurvivalAttributeSet::GetNaturalVigorRecoveryMultiplierAttribute(), EGameplayModOp::Override, 0.5f);
}

UAOSurvivalHealthLossEffect::UAOSurvivalHealthLossEffect()
{
	// 从耗尽后经过完整一周期才扣血。恢复时移除该 GE 即取消后续周期。
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	Period = FScalableFloat(5.f);
	bExecutePeriodicEffectOnApplication = false;
	Executions.AddDefaulted_GetRef().CalculationClass = UAOSurvivalHealthLossCalculation::StaticClass();
}

void UAOSurvivalHealthLossCalculation::Execute_Implementation(
	const FGameplayEffectCustomExecutionParameters& Parameters, FGameplayEffectCustomExecutionOutput& Output) const
{
	const UAbilitySystemComponent* ASC = Parameters.GetTargetAbilitySystemComponent();
	const UAOSurvivalHealthLossEffect* Effect = Cast<UAOSurvivalHealthLossEffect>(Parameters.GetOwningSpec().Def);
	if (ASC == nullptr || Effect == nullptr)
	{
		return;
	}

	// 读取本周期的实时生命。战斗已将生命降到一点以下时，此效果保持当前值。
	const FGameplayAttribute HealthAttribute = UAOHealthAttributeSet::GetHealthAttribute();
	const float AvailableHealth = FMath::Max(0.f, ASC->GetNumericAttribute(HealthAttribute) - 1.f);
	const float RequestedLoss = ASC->GetNumericAttribute(UAOHealthAttributeSet::GetMaxHealthAttribute()) *
		FMath::Clamp(Effect->MaxHealthLossFraction, 0.f, 1.f);
	const float Loss = FMath::Min(AvailableHealth, RequestedLoss);
	if (Loss > 0.f)
	{
		Output.AddOutputModifier(FGameplayModifierEvaluatedData(HealthAttribute, EGameplayModOp::Additive, -Loss));
	}
}

UAOSurvivalItemRecoveryEffect::UAOSurvivalItemRecoveryEffect()
{
	// 物品效果沿用瞬时执行。应用条件会在提交通知之前拒绝满值或无资源的目标。
	DurationPolicy = EGameplayEffectDurationType::Instant;
	RecoveryAttribute = UAOSurvivalAttributeSet::GetSatietyAttribute();
	Executions.AddDefaulted_GetRef().CalculationClass = UAOSurvivalRecoveryCalculation::StaticClass();
	UCustomCanApplyGameplayEffectComponent* Requirement =
		CreateDefaultSubobject<UCustomCanApplyGameplayEffectComponent>(TEXT("RecoveryRequirement"));
	Requirement->ApplicationRequirements.Add(UAOSurvivalRecoveryRequirement::StaticClass());
	GEComponents.Add(Requirement);
}

bool UAOSurvivalRecoveryRequirement::CanApplyGameplayEffect_Implementation(
	const UGameplayEffect* Effect, const FGameplayEffectSpec& Spec, UAbilitySystemComponent* ASC) const
{
	// 只接受物品恢复效果配置的两种资源，并验证目标仍活着且确实需要补充。
	const UAOSurvivalItemRecoveryEffect* Recovery = Cast<UAOSurvivalItemRecoveryEffect>(Effect);
	return Recovery != nullptr && ASC != nullptr && Recovery->RecoveryAmount > 0.f &&
		(Recovery->RecoveryAttribute == UAOSurvivalAttributeSet::GetSatietyAttribute() ||
			Recovery->RecoveryAttribute == UAOSurvivalAttributeSet::GetHydrationAttribute()) &&
		ASC->HasAttributeSetForAttribute(Recovery->RecoveryAttribute) &&
		ASC->GetNumericAttribute(UAOHealthAttributeSet::GetHealthAttribute()) > 0.f &&
		ASC->GetNumericAttribute(Recovery->RecoveryAttribute) < 100.f;
}

void UAOSurvivalRecoveryCalculation::Execute_Implementation(
	const FGameplayEffectCustomExecutionParameters& Parameters, FGameplayEffectCustomExecutionOutput& Output) const
{
	// 通过应用检查后，用物品效果上的回复量写入所选资源，属性集负责截断溢出。
	const UAOSurvivalItemRecoveryEffect* Recovery = Cast<UAOSurvivalItemRecoveryEffect>(Parameters.GetOwningSpec().Def);
	if (Recovery != nullptr)
	{
		Output.AddOutputModifier(FGameplayModifierEvaluatedData(Recovery->RecoveryAttribute,
			EGameplayModOp::Additive, Recovery->RecoveryAmount));
	}
}