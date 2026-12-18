#include "STT_PlayRollAnimation.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemGlobals.h"
#include "AegisOdyssey/AbilitySystem/Abilities/Attack/Locomotion/GA_Roll.h"
#include "AegisOdyssey/Character/AOCharacter.h"
#include "AegisOdyssey/Character/Enemies/AI/Decision/AOAIDecisionComponent.h"
#include "AIController.h"
#include "AegisOdyssey/AOGameplayTags.h"
#include "Abilities/GameplayAbility.h"
#include "GameFramework/Pawn.h"
#include "GameplayAbilitySpec.h"
#include "GameplayPrediction.h"
#include "StateTreeExecutionContext.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(STT_PlayRollAnimation)

// 从玩家输入或 AI 已核对的退路构造同一份翻滚请求。AI 重按不会取消正在播放的翻滚，只有能力确实运行才消耗成功次数。
EStateTreeRunStatus FSTT_PlayRollAnimation::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& InstanceData = Context.GetInstanceData(*this);

	AAOCharacter* Character = ResolveCharacter(Context);
	if (Character == nullptr)
	{
		return EStateTreeRunStatus::Failed;
	}

	InstanceData.AbilitySystemComponent = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Character);
	if (InstanceData.AbilitySystemComponent == nullptr || !InstanceData.InputTag.IsValid())
	{
		return EStateTreeRunStatus::Failed;
	}

	InstanceData.AbilitySpecHandle = {};
	InstanceData.bActivated = false;
	auto* DirectionOwner = UAOAIDecisionComponent::FindAIDecisionComponent(Character);
	// 只有由战斗意图驱动的 AI 使用按键预算。脚本或玩家单独调用共享翻滚时，仍可不提供 AI 意图和方向。
	auto* Decision = !Character->IsPlayerControlled() && DirectionOwner
		&& DirectionOwner->GetIntentRuntimeStates().Contains(AOGameplayTags::AI_Intent_Roll) ? DirectionOwner : nullptr;
	FVector PendingActionDirection;
	if (Decision && (!Decision->CanPressRoll(Character->GetWorld()->GetTimeSeconds())
		|| !Decision->MatchesCurrentDecisionTag(AOGameplayTags::AI_Intent_Roll)
		|| !Decision->GetPendingActionDirection(PendingActionDirection)))
	{
		return EStateTreeRunStatus::Failed;
	}
	for (const FGameplayAbilitySpec& AbilitySpec : InstanceData.AbilitySystemComponent->GetActivatableAbilities())
	{
		if (AbilitySpec.Ability != nullptr && AbilitySpec.Ability->GetAssetTags().HasTagExact(InstanceData.InputTag) && AbilitySpec.IsActive())
		{
			if (Decision)
			{
				return EStateTreeRunStatus::Failed;
			}
			InstanceData.AbilitySystemComponent->CancelAbilityHandle(AbilitySpec.Handle);
		}
	}

	FRollTargetData* TargetData = new FRollTargetData();
	TargetData->InputTag = InstanceData.InputTag;
	TargetData->PlayRate = InstanceData.PlayRate;
	TargetData->StartTime = InstanceData.StartTime;
	TargetData->StartSection = InstanceData.StartSection;
	TargetData->ForwardMontage = InstanceData.ForwardMontage;
	TargetData->RightMontage = InstanceData.RightMontage;
	TargetData->LeftMontage = InstanceData.LeftMontage;
	TargetData->BackwardMontage = InstanceData.BackwardMontage;
	TargetData->ForwardLeftMontage = InstanceData.ForwardLeftMontage;
	TargetData->ForwardRightMontage = InstanceData.ForwardRightMontage;
	TargetData->BackwardLeftMontage = InstanceData.BackwardLeftMontage;
	TargetData->BackwardRightMontage = InstanceData.BackwardRightMontage;

	if (Decision)
	{
		TargetData->ExplicitDirection = PendingActionDirection;
	}
	else if (DirectionOwner && DirectionOwner->GetPendingActionDirection(PendingActionDirection))
	{
		// 受玩家控制的角色也可能由既有行为提供一次显式方向；仍按原规则消费它。
		TargetData->ExplicitDirection = PendingActionDirection;
		DirectionOwner->ClearPendingActionDirection();
	}

	TargetData->MoveInputDirection = Character->GetLastMovementInputVector();

	FGameplayAbilityTargetDataHandle TargetDataHandle;
	TargetDataHandle.Data.Add(TSharedPtr<FGameplayAbilityTargetData>(TargetData));

	FGameplayEventData EventData;
	EventData.EventTag = InstanceData.InputTag;
	EventData.TargetData = TargetDataHandle;

	for (const FGameplayAbilitySpec& AbilitySpec : InstanceData.AbilitySystemComponent->GetActivatableAbilities())
	{
		if (AbilitySpec.Ability != nullptr && AbilitySpec.Ability->GetAssetTags().HasTagExact(InstanceData.InputTag) && !AbilitySpec.IsActive())
		{
			InstanceData.AbilitySpecHandle = AbilitySpec.Handle;
		}
	}

	if (!InstanceData.AbilitySpecHandle.IsValid())
	{
		return EStateTreeRunStatus::Failed;
	}

	InstanceData.bActivated = InstanceData.AbilitySystemComponent->InternalTryActivateAbility(
		InstanceData.AbilitySpecHandle,
		FPredictionKey(),
		nullptr,
		nullptr,
		&EventData);

	if (Decision)
	{
		const auto* Spec = InstanceData.AbilitySystemComponent->FindAbilitySpecFromHandle(InstanceData.AbilitySpecHandle);
		const bool bStarted = InstanceData.bActivated && Spec && Spec->IsActive();
		UE_LOG(LogStateTree, Log, TEXT("[EscapeRoll] %s started=%d pressure=%d direction=%s"),
			*Character->GetName(), bStarted, !!Decision->GetCombatFacts().EscapeAttacker, *PendingActionDirection.ToCompactString());
		if (!bStarted)
		{
			return EStateTreeRunStatus::Failed;
		}
		Decision->RecordStartedRoll(Character->GetWorld()->GetTimeSeconds());
		Decision->ClearPendingActionDirection();
	}
	return EStateTreeRunStatus::Running;
}

void FSTT_PlayRollAnimation::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
}

void FSTT_PlayRollAnimation::StateCompleted(FStateTreeExecutionContext& Context, const EStateTreeRunStatus CompletionStatus, const FStateTreeActiveStates& CompletedActiveStates) const
{
	FStateTreeTaskCommonBase::StateCompleted(Context, CompletionStatus, CompletedActiveStates);
}

EStateTreeRunStatus FSTT_PlayRollAnimation::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	FInstanceDataType& InstanceData = Context.GetInstanceData(*this);
	if (InstanceData.AbilitySystemComponent == nullptr)
	{
		return EStateTreeRunStatus::Failed;
	}

	FGameplayAbilitySpec* AbilitySpec = InstanceData.AbilitySystemComponent->FindAbilitySpecFromHandle(InstanceData.AbilitySpecHandle);
	if (AbilitySpec == nullptr)
	{
		return EStateTreeRunStatus::Failed;
	}

	InstanceData.bActivated = AbilitySpec->IsActive();
	return InstanceData.bActivated ? EStateTreeRunStatus::Running : EStateTreeRunStatus::Succeeded;
}

AAOCharacter* FSTT_PlayRollAnimation::ResolveCharacter(const FStateTreeExecutionContext& Context) const
{
	AActor* OwnerActor = Cast<AActor>(Context.GetOwner());
	if (OwnerActor == nullptr)
	{
		return nullptr;
	}

	if (AAOCharacter* Character = Cast<AAOCharacter>(OwnerActor))
	{
		return Character;
	}

	if (AAIController* AIController = Cast<AAIController>(OwnerActor))
	{
		return Cast<AAOCharacter>(AIController->GetPawn());
	}

	if (APawn* Pawn = Cast<APawn>(OwnerActor))
	{
		return Cast<AAOCharacter>(Pawn);
	}

	return nullptr;
}
