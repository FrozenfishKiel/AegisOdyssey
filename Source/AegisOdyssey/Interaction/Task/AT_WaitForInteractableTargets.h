// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Abilities/Tasks/AbilityTask.h"
#include "AegisOdyssey/Interaction/InteractionOption.h"
#include "AT_WaitForInteractableTargets.generated.h"

/**
 * 
 */
class IInteractableTarget;
struct FInteractionOption;
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FInteractableObjectsChangedEvent, const TArray<FInteractionOption>&, InteractableOptions);
UCLASS()
class AEGISODYSSEY_API UAT_WaitForInteractableTargets : public UAbilityTask
{
	GENERATED_BODY()
public:
	// 沿用 GAS 的任务初始化器，供蓝图节点派生的扫描任务构造。
	UAT_WaitForInteractableTargets(const FObjectInitializer& Initializer) : Super(Initializer) {}

	// 蓝图交互能力只在候选或优先目标变化时收到通知，避免重新挂起相同输入。
	UPROPERTY(BlueprintAssignable)
	FInteractableObjectsChangedEvent InteractableObjectsChanged;

protected:
	// 逐个向角色查询场景对象，保留对象内的操作顺序，变化时才通知能力。
	void UpdateInteractableOptions(const TArray<UObject*>& Targets);

	// 上次已通知的候选及准星顺序。用于扫描去重，任务结束后不再持有对象。
	UPROPERTY(Transient)
	TArray<FInteractionOption> CurrentOptions;
};

