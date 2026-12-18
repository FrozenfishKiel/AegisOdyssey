#include "STE_UpdateInventoryDecision.h"
#include "AegisOdyssey/Character/Enemies/AI/AOAIInventoryRuntimeUseLibrary.h"

#include "AbilitySystemComponent.h"
#include "AegisOdyssey/AbilitySystem/Attributes/Combat/AOCombatAttributeSet.h"
#include "AegisOdyssey/AbilitySystem/Attributes/Core/AOHealthAttributeSet.h"
#include "AegisOdyssey/Character/Enemies/AI/Decision/AOAIDecisionComponent.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "StateTreeExecutionContext.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(STE_UpdateInventoryDecision)

namespace
{
APawn* ResolveInventoryDecisionOwnerPawn(const FStateTreeExecutionContext& Context)
{
	if (AActor* OwnerActor = Cast<AActor>(Context.GetOwner()))
	{
		if (APawn* OwnerPawn = Cast<APawn>(OwnerActor))
		{
			return OwnerPawn;
		}

		if (AController* OwnerController = Cast<AController>(OwnerActor))
		{
			return OwnerController->GetPawn();
		}
	}

	return nullptr;
}

void ResetInventoryDecisionOutputs(FUpdateInventoryDecisionInstanceData& InstanceData)
{
	InstanceData.bHasCurrentSubmittedInventoryDecision = false;
	InstanceData.CurrentSubmittedInventoryDecision = FAOAIInventoryDecisionResult();
}

// 逐项累加整数贡献，截断范围后输出欲望。负分保留，供最终结算与调试查看。
int32 ComputeInventoryDesire(
	const UAOAIDecisionComponent& DecisionComponent,
	const FAOAIDecisionCombatFacts& CombatFacts,
	const FAOAIInventoryDecisionFacts& InventoryDecisionFacts,
	const FAOAIInventoryDesireDefinition& Definition,
	const float TimeSinceLastExecution,
	const float CurrentWorldTimeSeconds)
{
	const float SafeCadenceSeconds = FMath::Max(KINDA_SMALL_NUMBER, Definition.CadenceSeconds);
	const float CadenceAlpha = FMath::Clamp(TimeSinceLastExecution / SafeCadenceSeconds, 0.0f, 1.0f);
	const float RecentDamageRatio = DecisionComponent.GetRecentDamageRatio(
		CurrentWorldTimeSeconds,
		Definition.RecentDamageWindowSeconds);

	int64 Desire = Definition.BaseDesire;
	Desire += AOAIDecision::RoundPoints(static_cast<double>(CadenceAlpha) * Definition.CadenceWeight);
	Desire += AOAIDecision::EvaluateResponsePoints(Definition.HealthRatioFactor, InventoryDecisionFacts.HealthRatio);
	Desire += AOAIDecision::EvaluateResponsePoints(Definition.StaminaRatioFactor, InventoryDecisionFacts.StaminaRatio);
	Desire += AOAIDecision::EvaluateResponsePoints(Definition.DistanceFactor, InventoryDecisionFacts.TargetDistance);
	Desire += AOAIDecision::EvaluateResponsePoints(Definition.RecentDamageFactor, RecentDamageRatio);

	for (const FAOAIDecisionAttributeIntervalFactor& AttributeFactor : Definition.AttributeIntervalFactors)
	{
		Desire += AOAIDecision::EvaluateAttributePoints(DecisionComponent, AttributeFactor);
	}

	for (const FAOAIDecisionTagScoreFactor& TagFactor : Definition.TargetStateTagFactors)
	{
		if (!TagFactor.Tag.IsValid())
		{
			continue;
		}

		if (DecisionComponent.HasMatchingTag(CombatFacts.CurrentTarget, TagFactor.Tag, TagFactor.bExactMatch))
		{
			Desire += TagFactor.ScoreDelta;
		}
	}

	return static_cast<int32>(FMath::Clamp<int64>(Desire, MIN_int32, MAX_int32));
}

}

// 读战斗属性与库存可用性，对配置允许的候选算分，送入现有提交流程并读取已提交结果。
// 拾取、交换或装备会改变库存，因此每轮重新核对准备武器的候选。
void FSTE_UpdateInventoryDecision::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	FInstanceDataType& InstanceData = Context.GetInstanceData(*this);
	APawn* OwnerPawn = ResolveInventoryDecisionOwnerPawn(Context);
	UAOAIDecisionComponent* DecisionComponent = OwnerPawn ? UAOAIDecisionComponent::FindAIDecisionComponent(OwnerPawn) : nullptr;

	if (DecisionComponent == nullptr)
	{
		ResetInventoryDecisionOutputs(InstanceData);
		return;
	}

	DecisionComponent->EnsureDecisionDefinitionsInitialized();
	DecisionComponent->RefreshObservationContext();

	const UWorld* World = OwnerPawn ? OwnerPawn->GetWorld() : nullptr;
	const float CurrentWorldTimeSeconds = World ? World->GetTimeSeconds() : -1.0f;
	const FAOAIDecisionCombatFacts& CombatFacts = DecisionComponent->GetCombatFacts();

	FAOAIInventoryDecisionFacts InventoryDecisionFacts;
	InventoryDecisionFacts.HealthRatio = FMath::Clamp(
		DecisionComponent->GetAttributeValue(UAOHealthAttributeSet::GetHealthAttribute()) /
			FMath::Max(KINDA_SMALL_NUMBER, DecisionComponent->GetAttributeValue(UAOHealthAttributeSet::GetMaxHealthAttribute())),
		0.0f,
		1.0f);
	InventoryDecisionFacts.StaminaRatio = FMath::Clamp(
		DecisionComponent->GetAttributeValue(UAOCombatAttributeSet::GetStaminaAttribute()) /
			FMath::Max(KINDA_SMALL_NUMBER, DecisionComponent->GetAttributeValue(UAOCombatAttributeSet::GetMaxStaminaAttribute())),
		0.0f,
		1.0f);
	InventoryDecisionFacts.RecentDamageRatio = CombatFacts.RecentDamageRatio;
	InventoryDecisionFacts.bHasTarget = InstanceData.bHasTarget && InstanceData.CurrentTarget != nullptr;
	InventoryDecisionFacts.TargetDistance = InventoryDecisionFacts.bHasTarget ? FMath::Max(0.0f, InstanceData.DistanceToTarget) : 0.0f;
	InventoryDecisionFacts.bTargetInCombatWindow = CombatFacts.bTargetInCombatWindow;
	InventoryDecisionFacts.bTargetCombating = CombatFacts.bTargetCombating;
	InventoryDecisionFacts.bTargetInRecovery = CombatFacts.bTargetInRecovery;

	const TArray<FAOAIInventoryDesireDefinition>& InventoryDesireDefinitions =
		DecisionComponent->GetInventoryDesireDefinitions();
	TMap<FGameplayTag, FAOAIInventoryDecisionRuntimeState> InventoryRuntimeStates =
		DecisionComponent->GetInventoryRuntimeStates();

	TSet<FGameplayTag> EvaluatedDesiredTags;
	int32 BestScore = 0;
	FGameplayTag BestDesiredTag;

	for (const FAOAIInventoryDesireDefinition& Definition : InventoryDesireDefinitions)
	{
		if (!Definition.DesiredTag.IsValid() || EvaluatedDesiredTags.Contains(Definition.DesiredTag))
		{
			continue;
		}

		EvaluatedDesiredTags.Add(Definition.DesiredTag);

		FAOAIInventoryDecisionRuntimeState& RuntimeState = InventoryRuntimeStates.FindOrAdd(Definition.DesiredTag);
		RuntimeState.Desire = 0;
		RuntimeState.Score = 0;

		if (Definition.bRequireTarget && !InventoryDecisionFacts.bHasTarget)
		{
			continue;
		}

		if (Definition.bPrepareWeaponFromQuickBar)
		{
			FAOAIInventoryUseCommand Search;
			Search.CommandType = EAOAIInventoryUseCommandType::QuickBarSearch;
			Search.ItemQuery.SemanticTag = Definition.DesiredTag;
			FAOAIResolvedInventoryUseTarget AvailableWeapon;
			if (CombatFacts.bHasEquippedWeapon || !UAOAIInventoryRuntimeUseLibrary::TryResolveUseCommand(OwnerPawn, Search, AvailableWeapon))
			{
				continue;
			}
		}

		const float TimeSinceLastExecution = (RuntimeState.LastExecutedTime < 0.0f || CurrentWorldTimeSeconds < 0.0f)
			? TNumericLimits<float>::Max()
			: FMath::Max(0.0f, CurrentWorldTimeSeconds - RuntimeState.LastExecutedTime);
		RuntimeState.Desire = ComputeInventoryDesire(
			*DecisionComponent,
			CombatFacts,
			InventoryDecisionFacts,
			Definition,
			TimeSinceLastExecution,
			CurrentWorldTimeSeconds);
		const FAOAIInventoryDecisionExecutionRecord& ExecutionRecord = DecisionComponent->GetInventoryDecisionExecutionRecord();
		// 仅统计同一库存意图的完成记录。切换奖励仍看上一次成功执行的库存动作。
		const FGameplayTag& LastAction = ExecutionRecord.LastExecutedActionTag;
		const int32 SwitchPoints = LastAction.IsValid() && !LastAction.MatchesTagExact(Definition.DesiredTag) ? Definition.SwitchBonus : 0;
		RuntimeState.Score = AOAIDecision::ScoreAction(RuntimeState.Desire,
			DecisionComponent->CountRecentActionExecutions(Definition.DesiredTag, true), Definition.RepeatPenalty, SwitchPoints);

		UE_LOG(
			LogStateTree,
			Log,
			TEXT("FSTE_UpdateInventoryDecision::Tick DesireTag=%s Desire=%d Score=%d TimeSinceLastExecution=%.3f HasTarget=%s"),
			*Definition.DesiredTag.ToString(),
			RuntimeState.Desire,
			RuntimeState.Score,
			TimeSinceLastExecution,
			InventoryDecisionFacts.bHasTarget ? TEXT("true") : TEXT("false"));

		if (RuntimeState.Score > BestScore)
		{
			BestScore = RuntimeState.Score;
			BestDesiredTag = Definition.DesiredTag;
		}
	}

	FAOAIInventoryDecisionResult EvaluationInventoryDecisionResult;
	if (BestDesiredTag.IsValid() && BestScore > 0)
	{
		const FAOAIInventoryDecisionRuntimeState* RuntimeState = InventoryRuntimeStates.Find(BestDesiredTag);
		EvaluationInventoryDecisionResult.bHasAction = true;
		EvaluationInventoryDecisionResult.ActionTag = BestDesiredTag;
		EvaluationInventoryDecisionResult.Desire = RuntimeState ? RuntimeState->Desire : 0;
		EvaluationInventoryDecisionResult.Score = RuntimeState ? RuntimeState->Score : BestScore;
	}

	UE_LOG(
		LogStateTree,
		Log,
		TEXT("FSTE_UpdateInventoryDecision::Tick EvaluationResult HasAction=%s ActionTag=%s Score=%d Desire=%d"),
		EvaluationInventoryDecisionResult.bHasAction ? TEXT("true") : TEXT("false"),
		*EvaluationInventoryDecisionResult.ActionTag.ToString(),
		EvaluationInventoryDecisionResult.Score,
		EvaluationInventoryDecisionResult.Desire);

	DecisionComponent->CacheInventoryEvaluation(
		CurrentWorldTimeSeconds,
		InventoryDecisionFacts,
		InventoryRuntimeStates,
		EvaluationInventoryDecisionResult);

	InstanceData.bHasCurrentSubmittedInventoryDecision =
		DecisionComponent->GetCurrentSubmittedInventoryDecisionResult(InstanceData.CurrentSubmittedInventoryDecision);
}
