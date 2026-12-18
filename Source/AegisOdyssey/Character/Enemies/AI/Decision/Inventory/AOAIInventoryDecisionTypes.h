// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "AegisOdyssey/Character/Enemies/AI/Decision/AOAIDecisionTypes.h"
#include "AOAIInventoryDecisionTypes.generated.h"

USTRUCT(BlueprintType)
struct FAOAIInventoryDecisionFacts
{
	GENERATED_BODY()

	// Self health ratio observed by the inventory desire evaluator.
	UPROPERTY(VisibleAnywhere, Category = "Runtime")
	float HealthRatio = 1.0f;

	// Self stamina ratio observed by the inventory desire evaluator.
	UPROPERTY(VisibleAnywhere, Category = "Runtime")
	float StaminaRatio = 1.0f;

	// Recent received damage ratio observed by the inventory desire evaluator.
	UPROPERTY(VisibleAnywhere, Category = "Runtime")
	float RecentDamageRatio = 0.0f;

	// Whether the current decision frame has a valid target.
	UPROPERTY(VisibleAnywhere, Category = "Runtime")
	bool bHasTarget = false;

	// Current target distance. Meaningful only when bHasTarget is true.
	UPROPERTY(VisibleAnywhere, Category = "Runtime")
	float TargetDistance = 0.0f;

	// Whether the target is currently inside a useful combat window.
	UPROPERTY(VisibleAnywhere, Category = "Runtime")
	bool bTargetInCombatWindow = false;

	// Whether the target is currently performing stable combat.
	UPROPERTY(VisibleAnywhere, Category = "Runtime")
	bool bTargetCombating = false;

	// Whether the target is currently in recovery.
	UPROPERTY(VisibleAnywhere, Category = "Runtime")
	bool bTargetInRecovery = false;
};

USTRUCT(BlueprintType)
struct FAOAIInventoryDesireDefinition
{
	GENERATED_BODY()

	// The single semantic tag STE wants to submit, usually an item semantic tag such as Item.Semantic.Weapon.
	UPROPERTY(EditAnywhere, Category = "Config")
	FGameplayTag DesiredTag;

	// If true, this desire is evaluated only when a target exists.
	UPROPERTY(EditAnywhere, Category = "Config")
	bool bRequireTarget = false;

	// 空手准备武器的候选。评估者只在当前没装备武器且物品栏有匹配道具时给它评分。
	UPROPERTY(EditAnywhere, Category = "Config")
	bool bPrepareWeaponFromQuickBar = false;

	// 基础欲望分，库存评估器在这个整数分值上累加观察贡献。
	UPROPERTY(EditAnywhere, Category = "Config")
	int32 BaseDesire = 0;

	// 节奏分上限，按距离上次执行的时间逐步获得。
	UPROPERTY(EditAnywhere, Category = "Config")
	int32 CadenceWeight = 0;

	// Time span used to normalize cadence recovery.
	UPROPERTY(EditAnywhere, Category = "Config", meta = (ClampMin = "0.0", UIMin = "0.0"))
	float CadenceSeconds = 1.0f;

	// Health-ratio response factor.
	UPROPERTY(EditAnywhere, Category = "Config")
	FAOAIDecisionResponseCurveFactor HealthRatioFactor;

	// Stamina-ratio response factor.
	UPROPERTY(EditAnywhere, Category = "Config")
	FAOAIDecisionResponseCurveFactor StaminaRatioFactor;

	// Distance response factor. The raw input is current target distance.
	UPROPERTY(EditAnywhere, Category = "Config")
	FAOAIDecisionResponseCurveFactor DistanceFactor;

	// Recent-damage response factor.
	UPROPERTY(EditAnywhere, Category = "Config")
	FAOAIDecisionResponseCurveFactor RecentDamageFactor;

	// Time window used when sampling recent damage for this desire.
	UPROPERTY(EditAnywhere, Category = "Config", meta = (ClampMin = "0.0", UIMin = "0.0"))
	float RecentDamageWindowSeconds = 2.0f;

	// Attribute interval factors that affect desire.
	UPROPERTY(EditAnywhere, Category = "Config")
	TArray<FAOAIDecisionAttributeIntervalFactor> AttributeIntervalFactors;

	// Target-state tag factors that affect desire.
	UPROPERTY(EditAnywhere, Category = "Config")
	TArray<FAOAIDecisionTagScoreFactor> TargetStateTagFactors;



	// 短期记忆中每次执行同一物品意图的扣分。
	UPROPERTY(EditAnywhere, Category = "Config")
	int32 RepeatPenalty = 0;

	// 从上次执行的库存意图切换到本意图时加上的分值。
	UPROPERTY(EditAnywhere, Category = "Config")
	int32 SwitchBonus = 0;
};

USTRUCT(BlueprintType)
struct FAOAIInventoryDecisionRuntimeState
{
	GENERATED_BODY()

	// 本轮库存意图的整数欲望，由库存评估器写入。
	UPROPERTY(VisibleAnywhere, Category = "Runtime")
	int32 Desire = 0;

	// 本轮用于库存候选选优的非负整数分。
	UPROPERTY(VisibleAnywhere, Category = "Runtime")
	int32 Score = 0;

	// Last time this tag was formally executed.
	UPROPERTY(VisibleAnywhere, Category = "Runtime")
	float LastExecutedTime = -1.0f;
};

USTRUCT(BlueprintType)
struct FAOAIInventoryDecisionResult
{
	GENERATED_BODY()

	// Whether STE currently has a desired inventory semantic tag.
	UPROPERTY(VisibleAnywhere, Category = "Runtime")
	bool bHasAction = false;

	// The single semantic tag submitted by STE.
	UPROPERTY(VisibleAnywhere, Category = "Runtime")
	FGameplayTag ActionTag;

	// 提交时的整数欲望快照，供调试查看。
	UPROPERTY(VisibleAnywhere, Category = "Runtime")
	int32 Desire = 0;

	// 提交时的整数选优分数，供调试查看。
	UPROPERTY(VisibleAnywhere, Category = "Runtime")
	int32 Score = 0;
};

USTRUCT(BlueprintType)
struct FAOAIInventoryDecisionExecutionRecord
{
	GENERATED_BODY()

	// Most recent inventory semantic tag executed by STT.
	UPROPERTY(VisibleAnywhere, Category = "Runtime")
	FGameplayTag LastExecutedActionTag;

	// Repeated execution count for the same semantic tag.
	UPROPERTY(VisibleAnywhere, Category = "Runtime")
	int32 RepeatedActionCount = 0;
};
