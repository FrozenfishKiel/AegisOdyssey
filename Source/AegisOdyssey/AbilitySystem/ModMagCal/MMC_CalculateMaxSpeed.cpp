// Fill out your copyright notice in the Description page of Project Settings.


#include "MMC_CalculateMaxSpeed.h"
#include "AbilitySystemComponent.h"
#include "AegisOdyssey/AbilitySystem/Attributes/Combat/AOCombatAttributeSet.h"
#include "AegisOdyssey/AbilitySystem/Attributes/Core/AOSurvivalAttributeSet.h"
#include UE_INLINE_GENERATED_CPP_BY_NAME(MMC_CalculateMaxSpeed)

UMMC_CalculateMaxSpeed::UMMC_CalculateMaxSpeed()
{
	// 仅捕获真正参与计算的输入，MaxSpeed 是本计算的输出，读取它会建立对自己的依赖。

	SprintSpeedBonusDef.AttributeToCapture = UAOCombatAttributeSet::GetSprintSpeedBonusAttribute();
	SprintSpeedBonusDef.AttributeSource = EGameplayEffectAttributeCaptureSource::Target;
	SprintSpeedBonusDef.bSnapshot = false;
	RelevantAttributesToCapture.Add(SprintSpeedBonusDef);

	CarrySpeedMultiplierDef.AttributeToCapture = UAOSurvivalAttributeSet::GetCarrySpeedMultiplierAttribute();
	CarrySpeedMultiplierDef.AttributeSource = EGameplayEffectAttributeCaptureSource::Target;
	CarrySpeedMultiplierDef.bSnapshot = false;
	RelevantAttributesToCapture.Add(CarrySpeedMultiplierDef);

}

float UMMC_CalculateMaxSpeed::CalculateBaseMagnitude_Implementation(const FGameplayEffectSpec& Spec) const
{
	// 从当前效果上下文读取目标属性。没有生存属性的角色使用中性负重倍率。
	const FGameplayTagContainer* SourceTags = Spec.CapturedSourceTags.GetAggregatedTags();
	const FGameplayTagContainer* TargetTags = Spec.CapturedTargetTags.GetAggregatedTags();

	FAggregatorEvaluateParameters EvaluateParameters;
	EvaluateParameters.SourceTags = SourceTags;
	EvaluateParameters.TargetTags = TargetTags;

	float SprintSpeedBonus = 0.f;
	GetCapturedAttributeMagnitude(SprintSpeedBonusDef, Spec, EvaluateParameters, SprintSpeedBonus);
	
	float CarrySpeedMultiplier = 1.f;
	GetCapturedAttributeMagnitude(CarrySpeedMultiplierDef, Spec, EvaluateParameters, CarrySpeedMultiplier);

	// MaxSpeed 的授予 GE 使用 Override，所以负重倍率在现有计算里合成。
	return (500.f + SprintSpeedBonus) * CarrySpeedMultiplier;
}
