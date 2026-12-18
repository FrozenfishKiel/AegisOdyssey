// Fill out your copyright notice in the Description page of Project Settings.

#include "AegisOdyssey/Character/Enemies/AI/StateTree/Tasks/STT_UseResolvedInventoryItem.h"

#include "AIController.h"
#include "AegisOdyssey/Character/Enemies/AI/AOAIInventoryRuntimeUseLibrary.h"
#include "AegisOdyssey/Character/Enemies/AI/Decision/AOAIDecisionComponent.h"
#include "GameFramework/Pawn.h"
#include "StateTreeExecutionContext.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(STT_UseResolvedInventoryItem)

// 进入状态后清空上次结果并解析角色与指令。优先读取正式提交时，若没有提交可消费，
// 则保留未执行结果并正常完成，由所在状态决定后续转移。实际执行成功后回写决策组件。
EStateTreeRunStatus FSTT_UseResolvedInventoryItem::EnterState(
	FStateTreeExecutionContext& Context,
	const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& InstanceData = Context.GetInstanceData(*this);
	InstanceData.bUseSucceeded = false;
	InstanceData.ExecutionResult = FAOAIInventoryUseExecutionResult();

	APawn* UserPawn = ResolveUserPawn(Context);
	if (UserPawn == nullptr)
	{
		UE_LOG(LogStateTree, Warning, TEXT("FSTT_UseResolvedInventoryItem::EnterState: Failed to resolve user pawn."));
		return EStateTreeRunStatus::Failed;
	}

	FAOAIInventoryDecisionResult ResolvedDecisionResult;
	FAOAIInventoryUseCommand ResolvedUseCommand;
	if (!ResolveUseCommand(Context, UserPawn, InstanceData, ResolvedDecisionResult, ResolvedUseCommand))
	{
		// 保留未执行结果，允许所在状态按完成条件转移。
		return EStateTreeRunStatus::Succeeded;
	}

	InstanceData.bUseSucceeded =
		UAOAIInventoryRuntimeUseLibrary::TryExecuteUseCommand(UserPawn, ResolvedUseCommand, InstanceData.ExecutionResult);

	if (!InstanceData.bUseSucceeded)
	{
		UE_LOG(
			LogStateTree,
			Warning,
			TEXT("FSTT_UseResolvedInventoryItem::EnterState: Use command execution failed. ActionTag=%s CommandType=%d SemanticTag=%s AllowedInventoryClassCount=%d QuickBarSlotIndex=%d QuickBarSlotCount=%d"),
			*ResolvedDecisionResult.ActionTag.ToString(),
			static_cast<int32>(ResolvedUseCommand.CommandType),
			*ResolvedUseCommand.ItemQuery.SemanticTag.ToString(),
			ResolvedUseCommand.AllowedInventoryComponentClasses.Num(),
			ResolvedUseCommand.QuickBarSlotIndex,
			ResolvedUseCommand.QuickBarSlotIndices.Num());
		return EStateTreeRunStatus::Failed;
	}

	if (UAOAIDecisionComponent* DecisionComponent = UAOAIDecisionComponent::FindAIDecisionComponent(UserPawn))
	{
		const UWorld* World = UserPawn->GetWorld();
		DecisionComponent->CommitExecutedInventoryAction(ResolvedDecisionResult, World ? World->GetTimeSeconds() : -1.0f);
	}

	return EStateTreeRunStatus::Succeeded;
}

APawn* FSTT_UseResolvedInventoryItem::ResolveUserPawn(const FStateTreeExecutionContext& Context) const
{
	AActor* OwnerActor = Cast<AActor>(Context.GetOwner());
	if (OwnerActor == nullptr)
	{
		return nullptr;
	}

	if (AAIController* AIController = Cast<AAIController>(OwnerActor))
	{
		return AIController->GetPawn();
	}

	return Cast<APawn>(OwnerActor);
}

bool FSTT_UseResolvedInventoryItem::ResolveUseCommand(
	const FStateTreeExecutionContext& Context,
	APawn* UserPawn,
	const FInstanceDataType& InstanceData,
	FAOAIInventoryDecisionResult& OutResolvedDecisionResult,
	FAOAIInventoryUseCommand& OutUseCommand) const
{
	OutResolvedDecisionResult = FAOAIInventoryDecisionResult();
	OutUseCommand = InstanceData.UseCommand;

	if (!InstanceData.bPreferDecisionPendingCommand)
	{
		OutResolvedDecisionResult.bHasAction = true;
		OutResolvedDecisionResult.ActionTag = OutUseCommand.ItemQuery.SemanticTag;
		return true;
	}

	if (InstanceData.CurrentSubmittedInventoryDecision.bHasAction)
	{
		OutResolvedDecisionResult = InstanceData.CurrentSubmittedInventoryDecision;
		if (OutResolvedDecisionResult.ActionTag.IsValid())
		{
			OutUseCommand.ItemQuery.SemanticTag = OutResolvedDecisionResult.ActionTag;
		}
		return true;
	}

	if (UAOAIDecisionComponent* DecisionComponent = UAOAIDecisionComponent::FindAIDecisionComponent(UserPawn))
	{
		if (DecisionComponent->GetCurrentSubmittedInventoryDecisionResult(OutResolvedDecisionResult))
		{
			if (OutResolvedDecisionResult.ActionTag.IsValid())
			{
				OutUseCommand.ItemQuery.SemanticTag = OutResolvedDecisionResult.ActionTag;
			}
			return true;
		}
	}

	return false;
}
