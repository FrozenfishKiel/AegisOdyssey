// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "AegisOdyssey/Character/Enemies/AI/AOAIInventoryUseTypes.h"
#include "AegisOdyssey/Character/Enemies/AI/Decision/Inventory/AOAIInventoryDecisionTypes.h"
#include "StateTreeTaskBase.h"
#include "STT_UseResolvedInventoryItem.generated.h"

USTRUCT()
struct FSTT_UseResolvedInventoryItemInstanceData
{
	GENERATED_BODY()

	// 决定库存任务读取哪类指令。设为 true 时消费正式提交，尚无提交则让所在状态继续。
	UPROPERTY(EditAnywhere, Category = "Config")
	bool bPreferDecisionPendingCommand = true;

	// 统一提交主链已经正式提交的库存决策结果。
	UPROPERTY(EditAnywhere, Category = "Input")
	FAOAIInventoryDecisionResult CurrentSubmittedInventoryDecision;

	// 当不走决策结果时，直接执行的固定库存使用命令。
	UPROPERTY(EditAnywhere, Category = "Config")
	FAOAIInventoryUseCommand UseCommand;

	// 库存执行入口是否返回成功。无提交而正常完成时仍为 false。
	UPROPERTY(EditAnywhere, Category = "Output")
	bool bUseSucceeded = false;

	// 本次库存使用的执行结果。
	UPROPERTY(EditAnywhere, Category = "Output")
	FAOAIInventoryUseExecutionResult ExecutionResult;
};

USTRUCT(DisplayName = "Use Resolved Inventory Item", Category = "AegisOdyssey|AI")
struct AEGISODYSSEY_API FSTT_UseResolvedInventoryItem : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FSTT_UseResolvedInventoryItemInstanceData;

	FSTT_UseResolvedInventoryItem() = default;

	// StateTree 据此为每次进入分配独立的库存指令和执行结果。
	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	// 进入状态时按配置执行库存指令。决策尚无库存提交时允许状态树继续推进。
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;

private:
	// 从 StateTree Owner 上解析真正执行库存动作的 Pawn。
	APawn* ResolveUserPawn(const FStateTreeExecutionContext& Context) const;

	// 按优先级解析要执行的库存决策结果和实际 UseCommand。
	bool ResolveUseCommand(
		const FStateTreeExecutionContext& Context,
		APawn* UserPawn,
		const FInstanceDataType& InstanceData,
		FAOAIInventoryDecisionResult& OutResolvedDecisionResult,
		FAOAIInventoryUseCommand& OutUseCommand) const;
};
