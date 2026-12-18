#include "STT_PlayAnimation.h"
#include "StateTreeExecutionContext.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AegisOdyssey/Character/AOCharacter.h"
#include "AegisOdyssey/AbilitySystem/AOAbilitySystem.h"
#include "AegisOdyssey/AbilitySystem/Abilities/Attack/Combat/GA_LightAttack.h"
#include "AbilitySystemGlobals.h"
#include "GameplayAbilitySpec.h"
#include "Abilities/GameplayAbility.h"
#include "GameplayPrediction.h"
#include "AegisOdyssey/Equipment/AOWeaponManagerComponent.h"
#include "AegisOdyssey/Equipment/Weapons/AOWeaponInstance.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(STT_PlayAnimation)

EStateTreeRunStatus FSTT_PlayAnimation::EnterState(FStateTreeExecutionContext& Context,
	const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& InstanceData = Context.GetInstanceData(*this);
	// 状态可以重复进入。重新找当前武器和能力，避免沿用上一次连招的实例或句柄。
	InstanceData.AbilitySpecHandle = FGameplayAbilitySpecHandle();
	InstanceData.bActivated = false;
	
	AAOCharacter* Character = Cast<AAOCharacter>(Context.GetOwner());
	if (!Character) 
	{
		return EStateTreeRunStatus::Failed;
	}
	InstanceData.OwningWeaponInstance = UAOWeaponManagerComponent::FindEquippedWeapon(Character);
	if (!InstanceData.OwningWeaponInstance || !InstanceData.Montage)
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

	UE_LOG(LogStateTree, Warning, TEXT("FSTT_PlayAnimation::EnterState: Canceling current abilities with tag: %s"), *InstanceData.InputTag.ToString());
	for (const FGameplayAbilitySpec& AbilitySpec : InstanceData.AbilitySystemComponent->GetActivatableAbilities())
	{
		if (AbilitySpec.Ability && AbilitySpec.Ability->GetAssetTags().HasTagExact(InstanceData.InputTag))
		{
			if (AbilitySpec.IsActive())
			{
				UE_LOG(LogStateTree, Warning, TEXT("FSTT_PlayAnimation::EnterState: Canceling ability: %s with AbilityTag: %s"), 
					*AbilitySpec.Ability->GetName(), *InstanceData.InputTag.ToString());
				InstanceData.AbilitySystemComponent->CancelAbilityHandle(AbilitySpec.Handle);
			}
		}
	}

	FLightAttackTargetData* TargetData = new FLightAttackTargetData();
	TargetData->InputTag = InstanceData.InputTag;
	TargetData->Montage = InstanceData.Montage;
	TargetData->PlayRate = InstanceData.PlayRate;
	TargetData->StartTime = InstanceData.StartTime;
	TargetData->StartSection = InstanceData.StartSection;
	TargetData->DataWeaponInstance = InstanceData.OwningWeaponInstance;

	FGameplayAbilityTargetDataHandle TargetDataHandle;
	TargetDataHandle.Data.Add(TSharedPtr<FGameplayAbilityTargetData>(TargetData));
	
	FGameplayEventData EventData;
	EventData.EventTag = InstanceData.InputTag;
	EventData.TargetData = TargetDataHandle;

	UE_LOG(LogStateTree, Warning, TEXT("FSTT_PlayAnimation::EnterState: Activating GA_LightAttack with TargetData - InputTag: %s, Montage: %s, PlayRate: %.2f"), 
		*InstanceData.InputTag.ToString(), 
		*GetNameSafe(InstanceData.Montage), 
		InstanceData.PlayRate);

	for (const FGameplayAbilitySpec& AbilitySpec : InstanceData.AbilitySystemComponent->GetActivatableAbilities())
	{
		if (AbilitySpec.Ability && AbilitySpec.Ability->GetAssetTags().HasTagExact(InstanceData.InputTag))
		{
			if (!AbilitySpec.IsActive())
			{
				InstanceData.AbilitySpecHandle = AbilitySpec.Handle;
			}
		}
	}
	if (!InstanceData.AbilitySpecHandle.IsValid()) return EStateTreeRunStatus::Failed;

	InstanceData.bActivated = InstanceData.AbilitySystemComponent->InternalTryActivateAbility(InstanceData.AbilitySpecHandle,FPredictionKey(),nullptr,
		nullptr, &EventData);

	// GAS 接受请求后，能力仍可能因动作数据失效而立即取消。只有仍在执行时才进入等待。
	const FGameplayAbilitySpec* ActivatedSpec = InstanceData.AbilitySystemComponent->FindAbilitySpecFromHandle(InstanceData.AbilitySpecHandle);
	return InstanceData.bActivated && ActivatedSpec && ActivatedSpec->IsActive()
		? EStateTreeRunStatus::Running : EStateTreeRunStatus::Failed;
}

void FSTT_PlayAnimation::ExitState(FStateTreeExecutionContext& Context,
	const FStateTreeTransitionResult& Transition) const
{
	const FInstanceDataType& InstanceData = Context.GetInstanceData(*this);
}


void FSTT_PlayAnimation::StateCompleted(FStateTreeExecutionContext& Context, const EStateTreeRunStatus CompletionStatus,
	const FStateTreeActiveStates& CompletedActiveStates) const
{
	FStateTreeTaskCommonBase::StateCompleted(Context, CompletionStatus, CompletedActiveStates);
}

EStateTreeRunStatus FSTT_PlayAnimation::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	FInstanceDataType& InstanceData = Context.GetInstanceData(*this);
	FGameplayAbilitySpec* AbilitySpec = InstanceData.AbilitySystemComponent->FindAbilitySpecFromHandle(InstanceData.AbilitySpecHandle);
	if (!AbilitySpec) return EStateTreeRunStatus::Failed;
	InstanceData.bActivated = AbilitySpec->IsActive();
	if (!InstanceData.bActivated)
	{
		UE_LOG(LogStateTree, Warning, TEXT("FSTT_PlayAnimation::Tick: Ability activation failed"));
		return EStateTreeRunStatus::Succeeded;
	}
	return EStateTreeRunStatus::Running;
}


