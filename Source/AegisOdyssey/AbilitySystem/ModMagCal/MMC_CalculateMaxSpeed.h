// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameplayEffectTypes.h"
#include "GameplayModMagnitudeCalculation.h"
#include "MMC_CalculateMaxSpeed.generated.h"

class UAOCombatAttributeSet;

UCLASS()
class AEGISODYSSEY_API UMMC_CalculateMaxSpeed : public UGameplayModMagnitudeCalculation
{
	GENERATED_BODY()

public:
	// 捕获当前冲刺修饰与负重效果给出的倍率，使持续 GE 随两项输入实时重算。
	UMMC_CalculateMaxSpeed();

	// 沿用基础速度和冲刺加成，再应用当前负重倍率并输出最终 MaxSpeed。
	virtual float CalculateBaseMagnitude_Implementation(const FGameplayEffectSpec& Spec) const override;

protected:
	// 活跃冲刺提供的速度增量，计算最终速度时先加入原有基础速度。
	UPROPERTY(EditAnywhere, Category = "Capture")
	FGameplayEffectAttributeCaptureDefinition SprintSpeedBonusDef;

	// 满载效果提供的速度倍率，从目标实时捕获，移除后重新计算。
	UPROPERTY()
	FGameplayEffectAttributeCaptureDefinition CarrySpeedMultiplierDef;
};
