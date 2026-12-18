// Fill out your copyright notice in the Description page of Project Settings.

#include "GA_HeavyAttack.h"
#include "AegisOdyssey/AOGameplayTags.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "AegisOdyssey/AbilitySystem/AOAbilitySystem.h"
#include "AegisOdyssey/Animation/NotifyState/AOAttackEffectWindow.h"
#include "AbilitySystemGlobals.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "AegisOdyssey/AOLogChannels.h"
#include "AegisOdyssey/AbilitySystem/AOAbilitySet.h"
#include "AegisOdyssey/AbilitySystem/Tasks/AT_WaitMovementInput.h"
#include "AegisOdyssey/AbilitySystem/Tasks/AT_WaitRotateToDirection.h"
#include "AegisOdyssey/Animation/AOAnimInstance.h"
#include "AegisOdyssey/Animation/NotifyState/AOCombatWindow.h"
#include "AegisOdyssey/Character/AOCharacter.h"
#include "AegisOdyssey/Equipment/AOWeaponManagerComponent.h"
#include "AegisOdyssey/Equipment/Weapons/AOWeaponDefinition.h"
#include "AegisOdyssey/Equipment/Weapons/AOWeaponInstance.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "InterchangeTranslatorBase.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(GA_HeavyAttack)

UGA_HeavyAttack::UGA_HeavyAttack(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetAssetTags(FGameplayTagContainer(AOGameplayTags::Ability_Behavior_InterruptibleByCombat));
	InputType = EInputType::None;
	Montage = nullptr;
	PlayRate = 0.f;
	StartTime = 0.f;
	StartSection = NAME_None;
	RotationInterpSpeed = 360.0f;
}

bool UGA_HeavyAttack::CanActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags,
	const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags))
	{
		return false;
	}

	// 先过 GAS 的通用限制，再从本次激活的角色读取装备状态。
	return UAOWeaponManagerComponent::FindEquippedWeapon(ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr) != nullptr;
}

void UGA_HeavyAttack::ActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	// 能力实例会复用。先清空上次的蒙太奇引用，避免这次提前取消时又去移除上次的战斗窗口标签。
	Montage = nullptr;
	UAOWeaponInstance* EquippedWeapon = UAOWeaponManagerComponent::FindEquippedWeapon(ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr);
	const FHeavyAttackTargetData* AttackData = nullptr;
	if (TriggerEventData)
	{
		for (const TSharedPtr<FGameplayAbilityTargetData>& Data : TriggerEventData->TargetData.Data)
		{
			if (Data.IsValid() && Data->GetScriptStruct() == FHeavyAttackTargetData::StaticStruct())
			{
				AttackData = static_cast<const FHeavyAttackTargetData*>(Data.Get());
				break;
			}
		}
	}

	// 输入到激活之间可能已经换武器。旧武器的动作和命中窗口都不能接到新装备上。
	if (!EquippedWeapon || !AttackData || !AttackData->Montage || AttackData->DataWeaponInstance.Get() != EquippedWeapon)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
	InputTag = AttackData->InputTag;
	InputType = AttackData->InputType;
	Montage = AttackData->Montage.Get();
	PlayRate = AttackData->PlayRate;
	StartSection = AttackData->StartSection;
	StartTime = AttackData->StartTime;

	// 命中检测和随后的转向、蒙太奇都由这次有效的武器攻击启动。
	if (!WaitCombatHit)
	{
		WaitCombatHit = UAT_WaitHeavyAttackCombatHit::WaitCombatHit(this, EquippedWeapon);
		WaitCombatHit->ReadyForActivation();
	}

	if (!MovementInputTask)
	{
		MovementInputTask = UAT_WaitMovementInput::WaitMovementInput(this);
		if (MovementInputTask)
		{
			MovementInputTask->OnMovementInputDetected.AddDynamic(this, &UGA_HeavyAttack::OnMovementInputDetected);
			MovementInputTask->ReadyForActivation();
		}
	}
	else
	{
		MovementInputTask->EndTask();
		MovementInputTask = nullptr;
	}

	SetCharacterRotationToAttackDirection();
	PlayMontageAnimation();
}

void UGA_HeavyAttack::PlayMontageAnimation()
{
	const FGameplayAbilityActorInfo* ActorInfo = GetCurrentActorInfo();
	UAnimInstance* AnimInstance = ActorInfo ? ActorInfo->GetAnimInstance() : nullptr;
	if (!AnimInstance)
	{
		UE_LOG(LogAegisOdysseyAbilitySystem, Error, TEXT("UGA_HeavyAttack::PlayMontageAnimation: AnimInstance is null"));
		return;
	}

	MontageTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
		this,
		FName("PlayHeavyAttackMontage"),
		Montage,
		PlayRate,
		StartSection,
		true,
		1.0f,
		StartTime,
		false);

	if (MontageTask)
	{
		MontageTask->OnBlendOut.AddDynamic(this, &UGA_HeavyAttack::OnMontageBlendedOut);
		MontageTask->OnCompleted.AddDynamic(this, &UGA_HeavyAttack::OnMontageCompleted);
		MontageTask->OnInterrupted.AddDynamic(this, &UGA_HeavyAttack::OnMontageInterrupted);
		MontageTask->OnCancelled.AddDynamic(this, &UGA_HeavyAttack::OnMontageCancelled);
		MontageTask->ReadyForActivation();
	}
}

void UGA_HeavyAttack::OnMovementInputDetected()
{
	if (!CancelAbilityTag.IsValid())
	{
		return;
	}

	if (GetAbilitySystemComponentFromActorInfo()->HasMatchingGameplayTag(CancelAbilityTag))
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}

void UGA_HeavyAttack::OnMontageCompleted()
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

void UGA_HeavyAttack::OnMontageBlendedOut()
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

void UGA_HeavyAttack::OnMontageInterrupted()
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
}

void UGA_HeavyAttack::OnMontageCancelled()
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
}

void UGA_HeavyAttack::ClearCombatTags()
{
	AAOCharacter* AOCharacter = Cast<AAOCharacter>(GetAvatarActorFromActorInfo());
	if (!AOCharacter)
	{
		return;
	}

	UAbilitySystemComponent* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(AOCharacter);
	if (!ASC)
	{
		return;
	}

	TArray<FGameplayTag> CombatTags;
	if (Montage)
	{
		GetCombatWindowTagsFromMontage(Montage, CombatTags);
	}

	for (const FGameplayTag& Tag : CombatTags)
	{
		if (Tag.IsValid())
		{
			ASC->RemoveLooseGameplayTag(Tag);
		}
	}
}

void UGA_HeavyAttack::GetCombatWindowTagsFromMontage(UAnimMontage* InMontage, TArray<FGameplayTag>& OutTags)
{
	if (!InMontage)
	{
		return;
	}

	for (const FAnimNotifyEvent& NotifyEvent : InMontage->Notifies)
	{
		if (NotifyEvent.NotifyStateClass && NotifyEvent.NotifyStateClass->IsA<UAOCombatWindow>())
		{
			UAOCombatWindow* CombatWindowCDO = Cast<UAOCombatWindow>(NotifyEvent.NotifyStateClass);
			if (!CombatWindowCDO)
			{
				continue;
			}

			const FGameplayTag CombatWindowTag = CombatWindowCDO->GetCombatWindowTag();
			if (CombatWindowTag.IsValid())
			{
				OutTags.AddUnique(CombatWindowTag);
			}

			const FGameplayTag CombatingTag = CombatWindowCDO->GetCombatingTag();
			if (CombatingTag.IsValid())
			{
				OutTags.AddUnique(CombatingTag);
			}
		}
	}
}

void UGA_HeavyAttack::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	// 动画任务可能在取消通知中先结束能力，GAS 随后还会请求结束。已结束或正在结束时跳过重复清理。
	// 有效请求负责释放本次重击的命中窗口和转向任务。
	if (!IsActive() || !IsEndAbilityValid(Handle, ActorInfo))
	{
		return;
	}

	ClearCombatTags();

	if (MovementInputTask)
	{
		MovementInputTask->EndTask();
		MovementInputTask = nullptr;
	}

	if (RotationTask)
	{
		RotationTask->EndTask();
		RotationTask = nullptr;
	}

	if (WaitCombatHit)
	{
		WaitCombatHit->EndTask();
		WaitCombatHit = nullptr;
	}

	// 动画任务仍由能力系统在结束时停止，角色常驻的能力实例不再持有这次动作。
	MontageTask = nullptr;
	Montage = nullptr;
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UGA_HeavyAttack::SetCharacterRotationToAttackDirection()
{
	if (!CurrentActorInfo)
	{
		return;
	}

	APawn* Pawn = Cast<APawn>(CurrentActorInfo->AvatarActor);
	if (!Pawn)
	{
		return;
	}

	AController* Controller = Pawn->GetController();
	if (!Controller)
	{
		return;
	}

	const FRotator ControlRotation = Controller->GetControlRotation();
	const FRotator TargetRotation(0.0f, ControlRotation.Yaw, 0.0f);

	if (!RotationTask)
	{
		RotationTask = UAT_WaitRotateToDirection::WaitRotateToDirection(this, TargetRotation, RotationInterpSpeed);
		if (RotationTask)
		{
			RotationTask->ReadyForActivation();
		}
	}
}

UAT_WaitHeavyAttackCombatHit::UAT_WaitHeavyAttackCombatHit(const FObjectInitializer& ObjectInitializer)
{
	Weapon = nullptr;
	HitResultPool.Reserve(100);
	UniqueTargetsPool.Reserve(20);
}

UAT_WaitHeavyAttackCombatHit* UAT_WaitHeavyAttackCombatHit::WaitCombatHit(UGA_HeavyAttack* OwningAbility,
	UAOWeaponInstance* WeaponInstance)
{
	UAT_WaitHeavyAttackCombatHit* MyObj = NewAbilityTask<UAT_WaitHeavyAttackCombatHit>(OwningAbility);
	MyObj->Weapon = WeaponInstance;
	MyObj->HeavyAttack = OwningAbility;
	return MyObj;
}

void UAT_WaitHeavyAttackCombatHit::Activate()
{
	Super::Activate();
	// 先从本次装备建立采样网格，再接收角色动画发出的各个伤害窗口。
	UAOAbilitySystem* ASC = Cast<UAOAbilitySystem>(AbilitySystemComponent.Get());
	if (!Weapon.IsValid() || !ASC || !HeavyAttack.IsValid())
	{
		EndTask();
		return;
	}

	WeaponTrace.Initialize(*Weapon.Get());
	FAOMeleeWeaponTrace::BindAfterActorTick(*this, FSimpleDelegate::CreateUObject(this, &UAT_WaitHeavyAttackCombatHit::SampleHitsAfterActorTick));
	HitWindowChangedHandle = ASC->OnMeleeWindowChanged().AddUObject(this, &UAT_WaitHeavyAttackCombatHit::OnHitWindowChanged);

	UE_LOG(LogAegisOdysseyCombatTrace, Warning, TEXT("[CombatTrace][Heavy] Activate. Ability=%s"), *GetNameSafe(HeavyAttack.Get()));
}

void UAT_WaitHeavyAttackCombatHit::SampleHitsAfterActorTick()
{
	// 先核对本次挥动仍由有效角色和装备执行，失去任一方就结束任务并解除帧末订阅。
	AActor* Attacker = GetAvatarActor();
	if (!Weapon.IsValid() || !AbilitySystemComponent.IsValid() || !HeavyAttack.IsValid() || !Attacker)
	{
		EndTask();
		return;
	}

	// 同帧可以有两个动画窗口。每个窗口各扫一次并按自己的目标记录去重，结算打断动作时立即停止。
	for (const TSharedPtr<FAOMeleeWeaponTrace::FHitWindow>& Window : WeaponTrace.GetActiveWindows())
	{
		if (!IsActive())
		{
			break;
		}

		HitResultPool.Reset();
		UniqueTargetsPool.Reset();
		FirstHitResultByTargetPool.Reset();
		WeaponTrace.CollectHits(*Ability, *Attacker, TEXT("Heavy"), *Window, HitResultPool);
		ProcessHitsBatch(Window->HitTargets);
	}
}

void UAT_WaitHeavyAttackCombatHit::ProcessHitsBatch(TSet<TObjectKey<AActor>>& WindowTargets)
{
	// 仅权威端结算。先把本帧对同一角色的碰撞合并，再用当前窗口的记录过滤已结算目标。
	ENetMode NetMode = NM_Standalone;
	if (Ability && Ability->GetWorld())
	{
		NetMode = Ability->GetWorld()->GetNetMode();
		if (NetMode == NM_Client)
		{
			return;
		}
	}

	if (HitResultPool.Num() == 0)
	{
		UE_LOG(
			LogAegisOdysseyCombatTrace,
			Warning,
			TEXT("[CombatTrace][Heavy] No hits collected. Ability=%s"),
			*GetNameSafe(HeavyAttack.Get()));
		return;
	}

	for (const FHitResult& Hit : HitResultPool)
	{
		AActor* Target = Hit.GetActor();
		if (Target && Target->Implements<UCombatInterface>())
		{
			const TObjectKey<AActor> TargetKey(Target);
			if (!FirstHitResultByTargetPool.Contains(TargetKey))
			{
				FirstHitResultByTargetPool.Add(TargetKey, Hit);
				UniqueTargetsPool.Add(Target);
			}
		}
	}

	UE_LOG(
		LogAegisOdysseyCombatTrace,
		Warning,
		TEXT("[CombatTrace][Heavy] RawHits=%d UniqueTargets=%d WindowTrackedTargets=%d Ability=%s"),
		HitResultPool.Num(),
		UniqueTargetsPool.Num(),
		WindowTargets.Num(),
		*GetNameSafe(HeavyAttack.Get()));

	TArray<TSubclassOf<UGameplayEffect>> MetaEffects;
	if (Weapon.IsValid())
	{
		if (UAOWeaponDefinition* WeaponDef = Cast<UAOWeaponDefinition>(Weapon->GetItemCDO()))
		{
			const TArray<TObjectPtr<UAOAbilitySet>>& AbilitySets = WeaponDef->GetAbilitySetsToGrant();
			for (const TObjectPtr<UAOAbilitySet>& AbilitySet : AbilitySets)
			{
				if (!AbilitySet)
				{
					continue;
				}

				for (const FAOAbilitySet_MetaGameplayEffect& MetaEffect : AbilitySet->MetaGameplayEffects)
				{
					if (MetaEffect.GameplayEffect)
					{
						MetaEffects.Add(MetaEffect.GameplayEffect);
					}
				}
			}
		}
	}

	for (AActor* Target : UniqueTargetsPool)
	{
		if (!IsActive() || !HeavyAttack.IsValid())
		{
			break;
		}

		const TObjectKey<AActor> TargetKey(Target);
		if (WindowTargets.Contains(TargetKey))
		{
			UE_LOG(
				LogAegisOdysseyCombatTrace,
				Warning,
				TEXT("[CombatTrace][Heavy] Skip duplicate target in same window. Ability=%s Target=%s"),
				*GetNameSafe(HeavyAttack.Get()),
				*GetNameSafe(Target));
			continue;
		}

		WindowTargets.Add(TargetKey);

		if (ICombatInterface* CombatInterface = Cast<ICombatInterface>(Target))
		{
			FAttackedInfo AttackedInfo;
			AttackedInfo.SourceASC = AbilitySystemComponent.Get();
			AttackedInfo.TargetASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Target);
			AttackedInfo.SourceObject = Weapon.IsValid() ? StaticCast<UObject*>(Weapon.Get()) : StaticCast<UObject*>(HeavyAttack.Get());
			AttackedInfo.EffectCauser = GetAvatarActor();
			AttackedInfo.AttackTag = HeavyAttack.IsValid() ? HeavyAttack->AttackTag : FGameplayTag();
			AttackedInfo.MetaGameplayEffects = MetaEffects;
			if (const FHitResult* FirstHitResult = FirstHitResultByTargetPool.Find(TObjectKey<AActor>(Target)))
			{
				AttackedInfo.HitResult = *FirstHitResult;
			}

			if (Weapon.IsValid())
			{
				if (const UAOWeaponDefinition* WeaponDef = Cast<UAOWeaponDefinition>(Weapon->GetItemCDO()))
				{
					AttackedInfo.WeaponTag = WeaponDef->GetWeaponTag();
					AttackedInfo.DamageTypeTags = WeaponDef->GetDamageTypeTags();
				}
			}

			CombatInterface->ApplyDamageToTarget(AttackedInfo);
		}
	}
}

void UAT_WaitHeavyAttackCombatHit::OnDestroy(bool bInOwnerFinished)
{
	// 先解除订阅再释放本次攻击的窗口。蒙太奇打断或卸武器后，迟来的通知不会改到下一次攻击。
	if (UAOAbilitySystem* ASC = Cast<UAOAbilitySystem>(AbilitySystemComponent.Get()))
	{
		ASC->OnMeleeWindowChanged().Remove(HitWindowChangedHandle);
	}
	WeaponTrace.StopSampling(*this);

	Super::OnDestroy(bInOwnerFinished);
}

void UAT_WaitHeavyAttackCombatHit::OnHitWindowChanged(const FAOMeleeWindowNotify& Notification)
{
	// 先按能力配置选择伤害窗口，再由共享采样处理匹配本次蒙太奇及其中具体的通知。
	if (HeavyAttack.IsValid() && Notification.Window.GetWindowTag() == HeavyAttack->ListenAttackActionTag
		&& WeaponTrace.UpdateWindow(*HeavyAttack.Get(), Notification))
	{
		UE_LOG(LogAegisOdysseyCombatTrace, Warning, TEXT("[CombatTrace][Heavy] %s. Ability=%s Window=%d"),
			Notification.bOpening ? TEXT("BeginHitWindow") : TEXT("EndHitWindow"),
			*HeavyAttack->GetName(), Notification.Reference.GetNotifyInstanceID());
	}
}

UAOWeaponInstance* UGA_HeavyAttack::GetAOWeaponInstance() const
{
	if (AAOCharacter* SourceCharacter = Cast<AAOCharacter>(GetAvatarActorFromActorInfo()))
	{
		UAOWeaponManagerComponent* WeaponManagerComponent = SourceCharacter->GetComponentByClass<UAOWeaponManagerComponent>();
		if (!WeaponManagerComponent)
		{
			return nullptr;
		}

		return Cast<UAOWeaponInstance>(WeaponManagerComponent->GetCurrentWeaponInstance());
	}

	return nullptr;
}

UAOWeaponDefinition* UGA_HeavyAttack::GetAOWeaponDefinition() const
{
	if (AAOCharacter* SourceCharacter = Cast<AAOCharacter>(GetAvatarActorFromActorInfo()))
	{
		UAOWeaponManagerComponent* WeaponManagerComponent = SourceCharacter->GetComponentByClass<UAOWeaponManagerComponent>();
		if (!WeaponManagerComponent)
		{
			return nullptr;
		}

		if (UAOWeaponInstance* Weapon = Cast<UAOWeaponInstance>(WeaponManagerComponent->GetCurrentWeaponInstance()))
		{
			return Cast<UAOWeaponDefinition>(Weapon->GetItemCDO());
		}
	}

	return nullptr;
}
