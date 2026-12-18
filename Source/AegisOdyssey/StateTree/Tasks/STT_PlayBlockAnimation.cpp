#include "STT_PlayBlockAnimation.h"
#include "StateTreeExecutionContext.h"
#include "GameFramework/Controller.h"
#include "AegisOdyssey/AOStateTags.h"
#include "AegisOdyssey/AOGameplayTags.h"
#include "AegisOdyssey/Character/Enemies/AI/Decision/AOAIDecisionComponent.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AegisOdyssey/Character/AOCharacter.h"
#include "AegisOdyssey/AbilitySystem/AOAbilitySystem.h"
#include "AbilitySystemGlobals.h"
#include "GameplayAbilitySpec.h"
#include "Abilities/GameplayAbility.h"
#include "GameplayPrediction.h"
#include "AegisOdyssey/AbilitySystem/Abilities/Attack/Combat/GA_Block.h"

// 解析实际持有能力的角色，校验当前动作可防御，再把所选策略随动画载荷交给共享能力。
EStateTreeRunStatus FSTT_PlayBlockAnimation::EnterState(FStateTreeExecutionContext& Context,
                                                        const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& InstanceData = Context.GetInstanceData(*this);

	InstanceData.AbilitySpecHandle = {};
	InstanceData.RemainingHold = -1.0f;
	const AController* Controller = Cast<AController>(Context.GetOwner());
	AAOCharacter* Character = Controller ? Cast<AAOCharacter>(Controller->GetPawn()) : Cast<AAOCharacter>(Context.GetOwner());
	if (!Character) 
	{
		return EStateTreeRunStatus::Failed;
	}

	InstanceData.AbilitySystemComponent = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Character);
	if (!InstanceData.AbilitySystemComponent) 
	{
		return EStateTreeRunStatus::Failed;
	}

	if (!InstanceData.InputTag.IsValid()) 
	{
		return EStateTreeRunStatus::Failed;
	}

	UAOAIDecisionComponent* Decision = UAOAIDecisionComponent::FindAIDecisionComponent(Character);
	const bool bParry = InstanceData.DefenseMethod == AOStateTags::Defense_ParryAttempt;
	if (InstanceData.DefenseMethod.IsValid())
	{
		const FGameplayTag Intent = bParry ? AOGameplayTags::AI_Intent_Parry : AOGameplayTags::AI_Intent_Block;
		if ((!bParry && InstanceData.DefenseMethod != AOStateTags::Defense_GuardOnly)
			|| !Decision || !Decision->MatchesCurrentDecisionTag(Intent) || !Decision->CanStartDefense()
			|| (bParry ? Decision->GetCombatFacts().WeaponThreat.TimingConfidence <= 0.0f
				: Decision->GetCombatFacts().GuardValue <= 0.0f))
		{
			return EStateTreeRunStatus::Failed;
		}
	}

	FBlockTargetData* TargetData = new FBlockTargetData();
	TargetData->InputTag = InstanceData.InputTag;
	TargetData->InputType = InstanceData.InputType;
	TargetData->StartBlockMontage = InstanceData.StartBlockMontage;
	TargetData->LoopBlockMontage = InstanceData.LoopBlockMontage;
	TargetData->EndBlockMontage = InstanceData.EndBlockMontage;
	TargetData->PlayRate = InstanceData.PlayRate;
	TargetData->StartTime = InstanceData.StartTime;
	TargetData->StartSection = InstanceData.StartSection;
	
	FGameplayAbilityTargetDataHandle TargetDataHandle;
	TargetDataHandle.Data.Add(TSharedPtr<FGameplayAbilityTargetData>(TargetData));
	
	FGameplayEventData EventData;
	EventData.EventTag = InstanceData.DefenseMethod.IsValid() ? InstanceData.DefenseMethod : InstanceData.InputTag;
	EventData.TargetData = TargetDataHandle;

	UE_LOG(LogStateTree, Warning, TEXT("FSTT_PlayBlockAnimation::EnterState: Activating GA_Block with TargetData - InputTag: %s, InputType: %d, PlayRate: %.2f"), 
		*InstanceData.InputTag.ToString(), 
		(int32)InstanceData.InputType,
		InstanceData.PlayRate);

	for (const FGameplayAbilitySpec& AbilitySpec : InstanceData.AbilitySystemComponent->GetActivatableAbilities())
	{
		if (AbilitySpec.Ability && !AbilitySpec.IsActive() && AbilitySpec.Ability->IsA<UGA_Block>()
			&& (InstanceData.DefenseMethod.IsValid() || AbilitySpec.Ability->GetAssetTags().HasTagExact(InstanceData.InputTag)))
		{
			InstanceData.AbilitySpecHandle = AbilitySpec.Handle;
			break;
		}
	}
	if (!InstanceData.AbilitySpecHandle.IsValid() || !InstanceData.AbilitySystemComponent->InternalTryActivateAbility(
		InstanceData.AbilitySpecHandle, FPredictionKey(), nullptr, nullptr, &EventData))
	{
		InstanceData.AbilitySpecHandle = {};
		return EStateTreeRunStatus::Failed;
	}
	if (InstanceData.DefenseMethod.IsValid())
	{
		InstanceData.RemainingHold = InstanceData.HoldSeconds;
		Decision->CommitExecutedIntent(bParry ? AOGameplayTags::AI_Intent_Parry : AOGameplayTags::AI_Intent_Block, Character->GetWorld()->GetTimeSeconds());
		const auto& Facts = Decision->GetCombatFacts();
		InstanceData.GuardedOpponent = Facts.CurrentTarget;
		int32 GuardDesire, GuardScore, ParryDesire, ParryScore;
		Decision->GetIntentRuntimeMetrics(AOGameplayTags::AI_Intent_Block, GuardDesire, GuardScore);
		Decision->GetIntentRuntimeMetrics(AOGameplayTags::AI_Intent_Parry, ParryDesire, ParryScore);
		UE_LOG(LogStateTree, Log, TEXT("[DefenseAction] %s %s contact=%.3f timing=%.2f pressure=%.2f guardValue=%.2f guardScore=%d parryScore=%d"),
			*Character->GetName(), *InstanceData.DefenseMethod.ToString(), Facts.WeaponThreat.ContactSeconds,
			Facts.WeaponThreat.TimingConfidence, Facts.WeaponThreat.Pressure, Facts.GuardValue, GuardScore, ParryScore);
	}

	return EStateTreeRunStatus::Running;
}

// 提前离开主动防御状态时只取消本次启动的能力，正常收招后句柄已经释放。
void FSTT_PlayBlockAnimation::ExitState(FStateTreeExecutionContext& Context,
	const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (Data.DefenseMethod.IsValid() && Data.AbilitySystemComponent && Data.AbilitySpecHandle.IsValid())
	{
		Data.AbilitySystemComponent->CancelAbilityHandle(Data.AbilitySpecHandle);
		Data.AbilitySpecHandle = {};
	}
	FStateTreeTaskCommonBase::ExitState(Context, Transition);
}

void FSTT_PlayBlockAnimation::StateCompleted(FStateTreeExecutionContext& Context,
	const EStateTreeRunStatus CompletionStatus, const FStateTreeActiveStates& CompletedActiveStates) const
{
	FStateTreeTaskCommonBase::StateCompleted(Context, CompletionStatus, CompletedActiveStates);
}

// 确认能力仍在运行，再看当前局面是否值得持挡。来势消失时倒计时，撤出或换目标即时松手，之后等真实收招。
EStateTreeRunStatus FSTT_PlayBlockAnimation::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	FInstanceDataType& InstanceData = Context.GetInstanceData(*this);
	FGameplayAbilitySpec* AbilitySpec = InstanceData.AbilitySystemComponent->FindAbilitySpecFromHandle(InstanceData.AbilitySpecHandle);
	if (!AbilitySpec) return EStateTreeRunStatus::Failed;
	InstanceData.bActivated = AbilitySpec->IsActive();
	if (!InstanceData.bActivated)
	{
		InstanceData.AbilitySpecHandle = {};
		return EStateTreeRunStatus::Succeeded;
	}
	if (InstanceData.RemainingHold >= 0.0f)
	{
		if (InstanceData.DefenseMethod == AOStateTags::Defense_GuardOnly)
		{
			const auto* Decision = UAOAIDecisionComponent::FindAIDecisionComponent(InstanceData.AbilitySystemComponent->GetAvatarActor());
			const auto* Facts = Decision ? &Decision->GetCombatFacts() : nullptr;
			if (Facts && Facts->CurrentTarget == InstanceData.GuardedOpponent.Get() && Facts->GuardValue > 0.0f
				&& Decision->MatchesCurrentDecisionTag(AOGameplayTags::AI_Intent_Block))
			{
				InstanceData.RemainingHold = InstanceData.HoldSeconds;
				return EStateTreeRunStatus::Running;
			}
			// 仍有守位价值却输给其他行为时就开始收招；仅仅在近身短暂看不清来势时保留一次松手余量。
			if (!Facts || Facts->CurrentTarget != InstanceData.GuardedOpponent.Get() || !Facts->WeaponThreat.bInGuardReach
				|| Facts->GuardValue > 0.0f)
			{
				InstanceData.RemainingHold = 0.0f;
			}
		}
		InstanceData.RemainingHold -= DeltaTime;
		if (InstanceData.RemainingHold <= 0.0f)
		{
			InstanceData.RemainingHold = -1.0f;
			if (auto* Active = Cast<UGA_Block>(AbilitySpec->GetPrimaryInstance()))
			{
				if (InstanceData.DefenseMethod == AOStateTags::Defense_GuardOnly)
				{
					UE_LOG(LogStateTree, Verbose, TEXT("[GuardRelease] %s"), *GetNameSafe(InstanceData.AbilitySystemComponent->GetAvatarActor()));
				}
				Active->ReleaseDefense();
			}
		}
	}
	return EStateTreeRunStatus::Running;
}
