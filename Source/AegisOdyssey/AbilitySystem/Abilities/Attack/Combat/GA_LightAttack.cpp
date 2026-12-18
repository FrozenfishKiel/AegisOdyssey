// Fill out your copyright notice in the Description page of Project Settings.


#include "GA_LightAttack.h"
#include "AegisOdyssey/AOGameplayTags.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "AegisOdyssey/AbilitySystem/AOAbilitySystem.h"
#include "AegisOdyssey/Animation/NotifyState/AOAttackEffectWindow.h"
#include "AegisOdyssey/StateTree/AOStateTreeComponentBase.h"
#include "AegisOdyssey/StateTree/CombatStateTree/AOCombatStateTree.h"
#include "AegisOdyssey/Character/AOCharacter.h"
#include "AegisOdyssey/Character/AOCharacterCombatManagerComponent.h"
#include "AegisOdyssey/Animation/AOAnimInstance.h"
#include "AegisOdyssey/Animation/NotifyState/AOCombatWindow.h"
#include "AegisOdyssey/AOLogChannels.h"
#include "AbilitySystemGlobals.h"
#include "InterchangeTranslatorBase.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "AegisOdyssey/AbilitySystem/Tasks/AT_WaitMovementInput.h"
#include "AegisOdyssey/AbilitySystem/Tasks/AT_WaitRotateToDirection.h"
#include "AegisOdyssey/Equipment/AOWeaponManagerComponent.h"
#include "AegisOdyssey/Equipment/Weapons/AOWeaponDefinition.h"
#include "AegisOdyssey/Equipment/Weapons/AOWeaponInstance.h"
#include "GameFramework/Controller.h"
#include "GameFramework/CharacterMovementComponent.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(GA_LightAttack)

UGA_LightAttack::UGA_LightAttack(const FObjectInitializer& ObjectInitializer)
	:Super(ObjectInitializer)
{
	SetAssetTags(FGameplayTagContainer(AOGameplayTags::Ability_Behavior_InterruptibleByCombat));
	InputType = EInputType::None;
	Montage = nullptr;
	PlayRate = 0.f;
	StartTime = 0.f;
	Montage = nullptr;
	RotationInterpSpeed = 360.0f;
}

bool UGA_LightAttack::CanActivateAbility(const FGameplayAbilitySpecHandle Handle,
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

void UGA_LightAttack::ActivateAbility(const FGameplayAbilitySpecHandle Handle,
                                      const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
                                      const FGameplayEventData* TriggerEventData)
{
	// 能力实例会复用。先清空上次的蒙太奇引用，避免这次提前取消时又去移除上次的战斗窗口标签。
	Montage = nullptr;
	UAOWeaponInstance* EquippedWeapon = UAOWeaponManagerComponent::FindEquippedWeapon(ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr);
	const FLightAttackTargetData* AttackData = nullptr;
	if (TriggerEventData)
	{
		for (const TSharedPtr<FGameplayAbilityTargetData>& Data : TriggerEventData->TargetData.Data)
		{
			if (Data.IsValid() && Data->GetScriptStruct() == FLightAttackTargetData::StaticStruct())
			{
				AttackData = static_cast<const FLightAttackTargetData*>(Data.Get());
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
		WaitCombatHit = UAT_WaitCombatHit::WaitCombatHit(this, EquippedWeapon);
		WaitCombatHit->ReadyForActivation();
	}

	if (!MovementInputTask)
	{
		MovementInputTask = UAT_WaitMovementInput::WaitMovementInput(this);
		if (MovementInputTask)
		{
			MovementInputTask->OnMovementInputDetected.AddDynamic(this, &UGA_LightAttack::OnMovementInputDetected);
			MovementInputTask->ReadyForActivation();
			UE_LOG(LogAegisOdysseyAbilitySystem, Log, TEXT("UGA_LightAttack::OnRecoveryTagChanged: Started movement input detection"));
		}
	}
	else
	{
		if (MovementInputTask)
		{
			MovementInputTask->EndTask();
			MovementInputTask = nullptr;
			UE_LOG(LogAegisOdysseyAbilitySystem, Log, TEXT("UGA_LightAttack::OnRecoveryTagChanged: Stopped movement input detection"));
		}
	}

	SetCharacterRotationToAttackDirection();

	PlayMontageAnimation();
}

// 确认动画实例后创建 GAS 蒙太奇任务，把起手得到的位移比例交给它管理，并绑定各种结束结果。
void UGA_LightAttack::PlayMontageAnimation()
{
	const FGameplayAbilityActorInfo* ActorInfo = GetCurrentActorInfo();
	UAnimInstance* AnimInstance = ActorInfo ? ActorInfo->GetAnimInstance() : nullptr;
	UE_LOG(LogAegisOdysseyAbilitySystem, Log, TEXT("UGA_LightAttack::PlayMontageAnimation: AnimInstance: %s"), 
		*GetNameSafe(AnimInstance));
    
	if (!AnimInstance)
	{
		UE_LOG(LogAegisOdysseyAbilitySystem, Error, TEXT("UGA_LightAttack::PlayMontageAnimation: AnimInstance is null!"));
		return;
	}
	

	MontageTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
		this,
		FName("PlayMontageAndWait"),
		Montage,
		PlayRate,
		StartSection,
		true,
		AttackRootMotionScale,
		StartTime,
		false
	);

	if (MontageTask)
	{
		MontageTask->OnBlendOut.AddDynamic(this, &UGA_LightAttack::OnMontageBlendedOut);
		MontageTask->OnCompleted.AddDynamic(this, &UGA_LightAttack::OnMontageCompleted);
		MontageTask->OnInterrupted.AddDynamic(this, &UGA_LightAttack::OnMontageInterrupted);
		MontageTask->OnCancelled.AddDynamic(this, &UGA_LightAttack::OnMontageCancelled);
		MontageTask->ReadyForActivation();
	}
}

void UGA_LightAttack::OnMovementInputDetected()
{
	if (!CancelAbilityTag.IsValid()) return;
	if (GetAbilitySystemComponentFromActorInfo()->HasMatchingGameplayTag(CancelAbilityTag))
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);  //强制和通知服务器结束能力
	}
}

void UGA_LightAttack::OnMontageCompleted()
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

void UGA_LightAttack::OnMontageBlendedOut()
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

void UGA_LightAttack::OnMontageInterrupted()
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
}

void UGA_LightAttack::OnMontageCancelled()
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
}

void UGA_LightAttack::ClearCombatTags()
{
	AAOCharacter* AOCharacter = Cast<AAOCharacter>(GetAvatarActorFromActorInfo());
	if (!AOCharacter)
	{
		UE_LOG(LogAegisOdysseyAbilitySystem, Warning, TEXT("UGA_LightAttack::ClearCombatTags: AOCharacter is null"));
		return;
	}

	UAbilitySystemComponent* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(AOCharacter);
	if (!ASC)
	{
		UE_LOG(LogAegisOdysseyAbilitySystem, Warning, TEXT("UGA_LightAttack::ClearCombatTags: ASC is null"));
		return;
	}

	// 中途卸下武器会跳过部分动画结束通知，借本次蒙太奇找出需要回收的战斗窗口标签。
	TArray<FGameplayTag> CombatTags;
	if (Montage)
	{
		GetCombatWindowTagsFromMontage(Montage, CombatTags);
	}

	// 立即移除所有连招窗口标签
	for (const FGameplayTag& Tag : CombatTags)
	{
		if (Tag.IsValid())
		{
			ASC->RemoveLooseGameplayTag(Tag);
			UE_LOG(LogAegisOdysseyAbilitySystem, Log, TEXT("UGA_LightAttack::ClearCombatTags: Removed tag: %s"), *Tag.ToString());
		}
	}
}

void UGA_LightAttack::GetCombatWindowTagsFromMontage(UAnimMontage* InMontage, TArray<FGameplayTag>& OutTags)
{
	if (!InMontage)
	{
		return;
	}

	// 标签由各段连招的动画通知配置，因此用本次播放的蒙太奇确定清理范围。
	for (const FAnimNotifyEvent& NotifyEvent : InMontage->Notifies)
	{
		// 只回收战斗窗口通知写入的标签，其他动画通知有各自的结束逻辑。
		if (NotifyEvent.NotifyStateClass && NotifyEvent.NotifyStateClass->IsA<UAOCombatWindow>())
		{
			// NotifyEvent.NotifyStateClass指向的是CDO（Class Default Object）
			// Tag的值是在编辑器中配置的，存储在CDO中
			UAOCombatWindow* CombatWindowCDO = Cast<UAOCombatWindow>(NotifyEvent.NotifyStateClass);
			if (!CombatWindowCDO)
			{
				continue;
			}
			
			// 直接使用Getter方法获取Tag值
			FGameplayTag CombatWindowTag = CombatWindowCDO->GetCombatWindowTag();
			if (CombatWindowTag.IsValid())
			{
				OutTags.AddUnique(CombatWindowTag);
				UE_LOG(LogAegisOdysseyAbilitySystem, Log, TEXT("UGA_LightAttack::GetCombatWindowTagsFromMontage: Found CombatWindowTag: %s"), *CombatWindowTag.ToString());
			}
			
			FGameplayTag CombatingTag = CombatWindowCDO->GetCombatingTag();
			if (CombatingTag.IsValid())
			{
				OutTags.AddUnique(CombatingTag);
				UE_LOG(LogAegisOdysseyAbilitySystem, Log, TEXT("UGA_LightAttack::GetCombatWindowTagsFromMontage: Found CombatingTag: %s"), *CombatingTag.ToString());
			}
		}
	}
}

// 先归还本次仍持有的动画位移比例，再清理战斗任务和标签。主动停止蒙太奇时，GAS 可能跳过正常混出回调。
void UGA_LightAttack::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	// 动画任务可能在取消通知中先结束能力，GAS 随后还会请求结束。已结束或正在结束时跳过重复清理。
	// 先恢复本次攻击调整的根运动缩放，再关闭命中窗口并释放输入和转向任务。
	if (!IsActive() || !IsEndAbilityValid(Handle, ActorInfo))
	{
		return;
	}

	const UAbilitySystemComponent* ASC = ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr;
	if (AttackRootMotionScale != 1.0f && ASC && ASC->GetAnimatingAbility() == this)
	{
		if (ACharacter* Character = Cast<ACharacter>(ActorInfo->AvatarActor.Get()))
		{
			Character->SetAnimRootMotionTranslationScale(1.0f);
		}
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
	UE_LOG(LogAegisOdysseyAbilitySystem, Warning, TEXT("UGA_LightAttack::EndAbility: Called"));
}

// 先恢复本次的默认位移比例。控制器提供瞄准，只有找到可接战目标时才调整朝向与位移。
void UGA_LightAttack::SetCharacterRotationToAttackDirection()
{
	AttackRootMotionScale = 1.0f;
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
	
	FRotator ControlRotation = Controller->GetControlRotation();
	FRotator TargetRotation = FRotator(0.0f, ControlRotation.Yaw, 0.0f);
	if (AAOCharacter* Character = Cast<AAOCharacter>(Pawn); Character && Montage)
	{
		if (UAOCharacterCombatManagerComponent* Combat = Character->FindComponentByClass<UAOCharacterCombatManagerComponent>())
		{
			AttackRootMotionScale = Combat->ResolveLightAttackApproach(*Montage, StartTime, StartSection, TargetRotation);
		}
	}

	if (!RotationTask)
	{
		RotationTask = UAT_WaitRotateToDirection::WaitRotateToDirection(this, TargetRotation, RotationInterpSpeed);
		if (RotationTask)
		{
			RotationTask->ReadyForActivation();
			UE_LOG(LogAegisOdysseyAbilitySystem, Log, TEXT("UGA_LightAttack::SetCharacterRotationToAttackDirection: Started rotation to Yaw: %.2f with speed: %.2f"), TargetRotation.Yaw, RotationInterpSpeed);
		}
	}
}

UAT_WaitCombatHit::UAT_WaitCombatHit(const FObjectInitializer& ObjectInitializer)
{
	Weapon = nullptr;
	
	// 预分配内存，减少动态分配
	HitResultPool.Reserve(100);
	UniqueTargetsPool.Reserve(20);
}

UAT_WaitCombatHit* UAT_WaitCombatHit::WaitCombatHit(UGA_LightAttack* OwningAbility,
	UAOWeaponInstance* WeaponInstance)
{
	UAT_WaitCombatHit* MyObj = NewAbilityTask<UAT_WaitCombatHit>(OwningAbility);
	MyObj->Weapon = WeaponInstance;
	MyObj->LightAttack = OwningAbility;
	return MyObj;
}
void UAT_WaitCombatHit::Activate()
{
	Super::Activate();
	// 先从本次装备建立采样网格，再接收角色动画发出的各个伤害窗口。
	UAOAbilitySystem* ASC = Cast<UAOAbilitySystem>(AbilitySystemComponent.Get());
	if (!Weapon.IsValid() || !ASC || !LightAttack.IsValid())
	{
		EndTask();
		return;
	}

	WeaponTrace.Initialize(*Weapon.Get());
	FAOMeleeWeaponTrace::BindAfterActorTick(*this, FSimpleDelegate::CreateUObject(this, &UAT_WaitCombatHit::SampleHitsAfterActorTick));
	HitWindowChangedHandle = ASC->OnMeleeWindowChanged().AddUObject(this, &UAT_WaitCombatHit::OnHitWindowChanged);

	UE_LOG(LogAegisOdysseyCombatTrace, Warning, TEXT("[CombatTrace][Light] Activate. Ability=%s"), *GetNameSafe(LightAttack.Get()));
}

void UAT_WaitCombatHit::SampleHitsAfterActorTick()
{
	// 先核对本次挥动仍由有效角色和装备执行，失去任一方就结束任务并解除帧末订阅。
	AActor* Attacker = GetAvatarActor();
	if (!Weapon.IsValid() || !AbilitySystemComponent.IsValid() || !LightAttack.IsValid() || !Attacker)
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
		WeaponTrace.CollectHits(*Ability, *Attacker, TEXT("Light"), *Window, HitResultPool);
		ProcessHitsBatch(Window->HitTargets);
	}
}

void UAT_WaitCombatHit::ProcessHitsBatch(TSet<TObjectKey<AActor>>& WindowTargets)
{
	// 仅权威端结算。先把本帧对同一角色的碰撞合并，再用当前窗口的记录过滤已结算目标。
	ENetMode NetMode = NM_Standalone;
	if (Ability && Ability->GetWorld())
	{
		NetMode = Ability->GetWorld()->GetNetMode();
		if (NetMode == NM_Client) return;  //客户端没必要具体算法
	}
	
	if (HitResultPool.Num() == 0)
	{
		UE_LOG(
			LogAegisOdysseyCombatTrace,
			Warning,
			TEXT("[CombatTrace][Light] No hits collected. Ability=%s"),
			*GetNameSafe(LightAttack.Get()));
		return;
	}

	// 去重，避免同一帧里同一目标被多个碰撞点重复推进战斗入口。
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
		TEXT("[CombatTrace][Light] RawHits=%d UniqueTargets=%d WindowTrackedTargets=%d Ability=%s"),
		HitResultPool.Num(),
		UniqueTargetsPool.Num(),
		WindowTargets.Num(),
		*GetNameSafe(LightAttack.Get()));
	
	// 伤害附带的效果取决于这次实际挥动的武器，后面会应用给本窗口命中的目标。
	TArray<TSubclassOf<UGameplayEffect>> MetaEffects;
	if (Weapon.IsValid())
	{
		if (UAOWeaponDefinition* WeaponDef = Cast<UAOWeaponDefinition>(Weapon->GetItemCDO()))
		{
			const TArray<TObjectPtr<UAOAbilitySet>>& AbilitySets = WeaponDef->GetAbilitySetsToGrant();
			for (const TObjectPtr<UAOAbilitySet>& AbilitySet : AbilitySets)
			{
				if (AbilitySet)
				{
					// 收集MetaGameplayEffects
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
	}
	
	// 批量应用伤害
	for (AActor* Target : UniqueTargetsPool)
	{
		if (!IsActive() || !LightAttack.IsValid())
		{
			break;
		}

		const TObjectKey<AActor> TargetKey(Target);
		if (WindowTargets.Contains(TargetKey))
		{
			UE_LOG(
				LogAegisOdysseyCombatTrace,
				Warning,
				TEXT("[CombatTrace][Light] Skip duplicate target in same window. Ability=%s Target=%s"),
				*GetNameSafe(LightAttack.Get()),
				*GetNameSafe(Target));
			continue;
		}

		WindowTargets.Add(TargetKey);
		
		if (ICombatInterface* CombatInterface = Cast<ICombatInterface>(Target))
		{
			// 构建伤害信息
			FAttackedInfo AttackedInfo;
			AttackedInfo.SourceASC = AbilitySystemComponent.Get();
			AttackedInfo.TargetASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Target);
			AttackedInfo.SourceObject = Weapon.IsValid() ? StaticCast<UObject*>(Weapon.Get()) : StaticCast<UObject*>(LightAttack.Get());
			AttackedInfo.EffectCauser = GetAvatarActor();
			AttackedInfo.AttackTag = LightAttack.IsValid() ? LightAttack->AttackTag : FGameplayTag();
			AttackedInfo.MetaGameplayEffects = MetaEffects;  //传递Meta效果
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
			
			// 应用伤害
			CombatInterface->ApplyDamageToTarget(AttackedInfo);
		}
	}
}

void UAT_WaitCombatHit::OnDestroy(bool bInOwnerFinished)
{
	// 先解除订阅再释放本次攻击的窗口。蒙太奇打断或卸武器后，迟来的通知不会改到下一次攻击。
	if (UAOAbilitySystem* ASC = Cast<UAOAbilitySystem>(AbilitySystemComponent.Get()))
	{
		ASC->OnMeleeWindowChanged().Remove(HitWindowChangedHandle);
	}
	WeaponTrace.StopSampling(*this);

	Super::OnDestroy(bInOwnerFinished);
}

void UAT_WaitCombatHit::OnHitWindowChanged(const FAOMeleeWindowNotify& Notification)
{
	// 先按能力配置选择伤害窗口，再由共享采样处理匹配本次蒙太奇及其中具体的通知。
	if (LightAttack.IsValid() && Notification.Window.GetWindowTag() == LightAttack->ListenAttackActionTag
		&& WeaponTrace.UpdateWindow(*LightAttack.Get(), Notification))
	{
		UE_LOG(LogAegisOdysseyCombatTrace, Warning, TEXT("[CombatTrace][Light] %s. Ability=%s Window=%d"),
			Notification.bOpening ? TEXT("BeginHitWindow") : TEXT("EndHitWindow"),
			*LightAttack->GetName(), Notification.Reference.GetNotifyInstanceID());
	}
}

UAOWeaponInstance* UGA_LightAttack::GetAOWeaponInstance() const
{
	if (AAOCharacter* SourceCharacter = Cast<AAOCharacter>(GetAvatarActorFromActorInfo()))
	{
		UAOWeaponManagerComponent* WeaponManagerComponent = SourceCharacter->GetComponentByClass<UAOWeaponManagerComponent>();
		if (!WeaponManagerComponent) return nullptr;
		return Cast<UAOWeaponInstance>(WeaponManagerComponent->GetCurrentWeaponInstance());
	}
	return nullptr;
}

UAOWeaponDefinition* UGA_LightAttack::GetAOWeaponDefinition() const
{
	if (AAOCharacter* SourceCharacter = Cast<AAOCharacter>(GetAvatarActorFromActorInfo()))
	{
		UAOWeaponManagerComponent* WeaponManagerComponent = SourceCharacter->GetComponentByClass<UAOWeaponManagerComponent>();
		if (!WeaponManagerComponent) return nullptr;
		if (UAOWeaponInstance* Weapon = Cast<UAOWeaponInstance>(WeaponManagerComponent->GetCurrentWeaponInstance()))
		{
			return Cast<UAOWeaponDefinition>( Weapon->GetItemCDO());
		}
	}
	return nullptr;
}
