// Fill out your copyright notice in the Description page of Project Settings.

#include "GA_ParriedReact.h"
#include "AegisOdyssey/AOGameplayTags.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Abilities/Tasks/AbilityTask_WaitGameplayEvent.h"
#include "AegisOdyssey/AOCombatEventTags.h"
#include "AegisOdyssey/Character/AOCharacter.h"
#include "AegisOdyssey/Character/AOCharacterCombatManagerComponent.h"
#include "Animation/AnimMontage.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(GA_ParriedReact)

UGA_ParriedReact::UGA_ParriedReact(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetAssetTags(FGameplayTagContainer(AOGameplayTags::Ability_Behavior_InterruptibleByCombat_Reaction));
	bRetriggerInstancedAbility = true;

	FAbilityTriggerData Trigger;
	Trigger.TriggerTag = AOCombatEventTags::GameplayEvent_Combat_ParriedReact_Activate;
	Trigger.TriggerSource = EGameplayAbilityTriggerSource::GameplayEvent;
	AbilityTriggers.Add(Trigger);
}

bool UGA_ParriedReact::CanActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayTagContainer* SourceTags,
	const FGameplayTagContainer* TargetTags,
	FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags))
	{
		return false;
	}

	return ActorInfo != nullptr && ActorInfo->AvatarActor.IsValid();
}

// 先执行父类及蓝图入口；若蓝图已结束则不再创建任务。动画缺失时统一收尾，否则应用配置效果，
// 再监听允许移动和结束事件并启动动画任务；配置效果仍按自身的持续时间管理，不由移动锁代管。
void UGA_ParriedReact::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
	if (!IsActive())
	{
		return;
	}

	Montage = ReactMontage.LoadSynchronous();
	if (Montage == nullptr)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ApplyActivateEffectToSelf();

	WaitAllowMoveTask = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(this, AOCombatEventTags::GameplayEvent_Combat_ParriedReact_AllowMove, nullptr, false, true);
	if (WaitAllowMoveTask != nullptr)
	{
		WaitAllowMoveTask->EventReceived.AddDynamic(this, &ThisClass::OnAllowMoveEvent);
		WaitAllowMoveTask->ReadyForActivation();
	}

	WaitFinishTask = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(this, AOCombatEventTags::GameplayEvent_Combat_ParriedReact_Finish, nullptr, false, true);
	if (WaitFinishTask != nullptr)
	{
		WaitFinishTask->EventReceived.AddDynamic(this, &ThisClass::OnFinishEvent);
		WaitFinishTask->ReadyForActivation();
	}

	PlayMontageAnimation();
}

// 拒绝重复结束；GAS 正在锁定时延后完整收尾。先解除任务回调并清理本反应状态，再让父类结束任务。
// 蒙太奇任务必须收到 TaskOwnerEnded，才会停止自己播放的动画；提前 EndTask 会丢失这项所有权清理。
void UGA_ParriedReact::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	if (!IsEndAbilityValid(Handle, ActorInfo))
	{
		return;
	}
	if (ScopeLockCount > 0)
	{
		WaitingToExecute.Add(FPostLockDelegate::CreateUObject(this, &ThisClass::EndAbility,
			Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled));
		return;
	}
	if (MontageTask != nullptr)
	{
		MontageTask->OnBlendOut.RemoveAll(this);
		MontageTask->OnCompleted.RemoveAll(this);
		MontageTask->OnInterrupted.RemoveAll(this);
		MontageTask->OnCancelled.RemoveAll(this);
		MontageTask = nullptr;
	}

	if (WaitAllowMoveTask != nullptr)
	{
		WaitAllowMoveTask->EndTask();
		WaitAllowMoveTask = nullptr;
	}

	if (WaitFinishTask != nullptr)
	{
		WaitFinishTask->EndTask();
		WaitFinishTask = nullptr;
	}

	if (AAOCharacter* OwnerCharacter = GetLyraCharacterFromActorInfo())
	{
		if (UAOCharacterCombatManagerComponent* CombatManager = OwnerCharacter->FindComponentByClass<UAOCharacterCombatManagerComponent>())
		{
			CombatManager->EndParriedReaction();
		}
	}

	Montage = nullptr;
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UGA_ParriedReact::OnMontageCompleted()
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

void UGA_ParriedReact::OnMontageBlendedOut()
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

void UGA_ParriedReact::OnMontageInterrupted()
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
}

void UGA_ParriedReact::OnMontageCancelled()
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
}

// 动画事件只归还本反应的移动锁，其他反应及外部输入限制仍由各自持有者管理。
void UGA_ParriedReact::OnAllowMoveEvent(FGameplayEventData Payload)
{
	if (AAOCharacter* Character = GetLyraCharacterFromActorInfo())
	{
		if (UAOCharacterCombatManagerComponent* Combat = Character->FindComponentByClass<UAOCharacterCombatManagerComponent>())
		{
			Combat->ReleaseParriedMoveLock();
		}
	}
}

void UGA_ParriedReact::OnFinishEvent(FGameplayEventData Payload)
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

void UGA_ParriedReact::PlayMontageAnimation()
{
	const FGameplayAbilityActorInfo* ActorInfo = GetCurrentActorInfo();
	UAnimInstance* AnimInstance = ActorInfo != nullptr ? ActorInfo->GetAnimInstance() : nullptr;
	if (AnimInstance == nullptr || Montage == nullptr)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
		return;
	}

	if (MontageTask != nullptr)
	{
		MontageTask->EndTask();
		MontageTask = nullptr;
	}

	MontageTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
		this,
		FName("ParriedReactMontage"),
		Montage,
		1.0f,
		NAME_None,
		true,
		1.0f,
		0.0f,
		false);

	if (MontageTask == nullptr)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
		return;
	}

	MontageTask->OnBlendOut.AddDynamic(this, &ThisClass::OnMontageBlendedOut);
	MontageTask->OnCompleted.AddDynamic(this, &ThisClass::OnMontageCompleted);
	MontageTask->OnInterrupted.AddDynamic(this, &ThisClass::OnMontageInterrupted);
	MontageTask->OnCancelled.AddDynamic(this, &ThisClass::OnMontageCancelled);
	MontageTask->ReadyForActivation();
}

void UGA_ParriedReact::ApplyActivateEffectToSelf()
{
	if (ActivateEffectClass == nullptr)
	{
		return;
	}

	UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
	if (ASC == nullptr)
	{
		return;
	}

	FGameplayEffectSpecHandle SpecHandle = MakeOutgoingGameplayEffectSpec(ActivateEffectClass, GetAbilityLevel());
	if (SpecHandle.IsValid())
	{
		ASC->ApplyGameplayEffectSpecToSelf(*SpecHandle.Data.Get());
	}
}
