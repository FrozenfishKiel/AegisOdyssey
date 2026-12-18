#include "STT_PlayHeavyAttack.h"

#include "Abilities/GameplayAbility.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemGlobals.h"
#include "GameplayAbilitySpec.h"
#include "GameplayPrediction.h"
#include "StateTreeExecutionContext.h"
#include "AegisOdyssey/AbilitySystem/AOAbilitySystem.h"
#include "AegisOdyssey/AbilitySystem/Abilities/Attack/Combat/GA_HeavyAttack.h"
#include "AegisOdyssey/Character/AOCharacter.h"
#include "AegisOdyssey/Equipment/AOWeaponManagerComponent.h"
#include "AegisOdyssey/Equipment/Weapons/AOWeaponInstance.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(STT_PlayHeavyAttack)

EStateTreeRunStatus FSTT_PlayHeavyAttack::EnterState(FStateTreeExecutionContext& Context,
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
	if (!InstanceData.AbilitySystemComponent || !InstanceData.InputTag.IsValid())
	{
		return EStateTreeRunStatus::Failed;
	}

	for (const FGameplayAbilitySpec& AbilitySpec : InstanceData.AbilitySystemComponent->GetActivatableAbilities())
	{
		if (AbilitySpec.Ability && AbilitySpec.Ability->GetAssetTags().HasTagExact(InstanceData.InputTag) && AbilitySpec.IsActive())
		{
			InstanceData.AbilitySystemComponent->CancelAbilityHandle(AbilitySpec.Handle);
		}
	}

	FHeavyAttackTargetData* TargetData = new FHeavyAttackTargetData();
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

	for (const FGameplayAbilitySpec& AbilitySpec : InstanceData.AbilitySystemComponent->GetActivatableAbilities())
	{
		if (AbilitySpec.Ability && AbilitySpec.Ability->GetAssetTags().HasTagExact(InstanceData.InputTag) && !AbilitySpec.IsActive())
		{
			InstanceData.AbilitySpecHandle = AbilitySpec.Handle;
		}
	}

	if (!InstanceData.AbilitySpecHandle.IsValid())
	{
		return EStateTreeRunStatus::Failed;
	}

	InstanceData.bActivated = InstanceData.AbilitySystemComponent->InternalTryActivateAbility(
		InstanceData.AbilitySpecHandle, FPredictionKey(), nullptr, nullptr, &EventData);

	// GAS 接受请求后，能力仍可能因动作数据失效而立即取消。只有仍在执行时才进入等待。
	const FGameplayAbilitySpec* ActivatedSpec = InstanceData.AbilitySystemComponent->FindAbilitySpecFromHandle(InstanceData.AbilitySpecHandle);
	return InstanceData.bActivated && ActivatedSpec && ActivatedSpec->IsActive()
		? EStateTreeRunStatus::Running : EStateTreeRunStatus::Failed;
}

void FSTT_PlayHeavyAttack::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
}

void FSTT_PlayHeavyAttack::StateCompleted(FStateTreeExecutionContext& Context, const EStateTreeRunStatus CompletionStatus,
	const FStateTreeActiveStates& CompletedActiveStates) const
{
	FStateTreeTaskCommonBase::StateCompleted(Context, CompletionStatus, CompletedActiveStates);
}

EStateTreeRunStatus FSTT_PlayHeavyAttack::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	FInstanceDataType& InstanceData = Context.GetInstanceData(*this);
	FGameplayAbilitySpec* AbilitySpec = InstanceData.AbilitySystemComponent->FindAbilitySpecFromHandle(InstanceData.AbilitySpecHandle);
	if (!AbilitySpec)
	{
		return EStateTreeRunStatus::Failed;
	}

	InstanceData.bActivated = AbilitySpec->IsActive();
	if (!InstanceData.bActivated)
	{
		return EStateTreeRunStatus::Succeeded;
	}

	return EStateTreeRunStatus::Running;
}
