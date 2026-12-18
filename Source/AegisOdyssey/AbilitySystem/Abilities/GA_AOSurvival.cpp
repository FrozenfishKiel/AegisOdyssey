#include "GA_AOSurvival.h"

#include "AegisOdyssey/AbilitySystem/AOEffects/AOSurvivalEffects.h"
#include "AegisOdyssey/AbilitySystem/Attributes/Core/AOHealthAttributeSet.h"
#include "AegisOdyssey/AbilitySystem/Attributes/Core/AOSurvivalAttributeSet.h"
#include "AegisOdyssey/AOGameplayTags.h"
#include "AegisOdyssey/Equipment/AOQuickBarComponent.h"
#include "AegisOdyssey/Inventory/AOBackPackComponent.h"
#include "GameFramework/Pawn.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(GA_AOSurvival)

namespace
{
	// 统一列出驱动持续效果的属性，启动和结束时对称订阅。
	const TArray<FGameplayAttribute>& GetObservedAttributes()
	{
		static const TArray<FGameplayAttribute> Attributes = {
			UAOSurvivalAttributeSet::GetCarryWeightAttribute(),
			UAOSurvivalAttributeSet::GetMaxCarryWeightAttribute(),
			UAOSurvivalAttributeSet::GetSatietyAttribute(),
			UAOSurvivalAttributeSet::GetHydrationAttribute(),
			UAOHealthAttributeSet::GetHealthAttribute()
		};
		return Attributes;
	}

	// 状态进入时只创建一个持续 GE，状态离开时按句柄移除并停止它的周期。
	bool SetEffectActive(UAbilitySystemComponent& ASC, TSubclassOf<UGameplayEffect> EffectClass,
		bool bShouldBeActive, FActiveGameplayEffectHandle& Handle)
	{
		if (bShouldBeActive && !Handle.IsValid() && EffectClass != nullptr)
		{
			Handle = ASC.ApplyGameplayEffectToSelf(EffectClass.GetDefaultObject(), 1.f, ASC.MakeEffectContext());
			return Handle.IsValid();
		}
		if (!bShouldBeActive && Handle.IsValid())
		{
			ASC.RemoveActiveGameplayEffect(Handle);
			Handle.Invalidate();
		}
		return false;
	}
}

UGA_AOSurvival::UGA_AOSurvival()
{
	// 只让服务端实例维护效果。GAS 负责把结果复制给各地观察者。
	ActivationPolicy = EAOAbilityActivationPolicy::OnSpawn;
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
	DecayEffect = UAOSurvivalDecayEffect::StaticClass();
	CarryLimitEffect = UAOSurvivalCarryLimitEffect::StaticClass();
	VigorPenaltyEffect = UAOSurvivalVigorPenaltyEffect::StaticClass();
	HealthLossEffect = UAOSurvivalHealthLossEffect::StaticClass();
}

void UGA_AOSurvival::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
	UAbilitySystemComponent* ASC = ActorInfo->AbilitySystemComponent.Get();
	APawn* Pawn = Cast<APawn>(ActorInfo->AvatarActor.Get());

	// 能力依赖 AbilitySet 已完成属性授予。失败时结束实例，避免持有不完整的观察关系。
	if (ASC == nullptr || Pawn == nullptr || ASC->GetSet<UAOSurvivalAttributeSet>() == nullptr)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, false, true);
		return;
	}

	BackPack = Pawn->FindComponentByClass<UAOBackPackComponent>();
	QuickBar = Pawn->FindComponentByClass<UAOQuickBarComponent>();
	if (BackPack.IsValid())
	{
		BackPack->OnInventoryObservedChanged.AddUObject(this, &ThisClass::RefreshCarryWeight);
	}
	if (QuickBar.IsValid())
	{
		QuickBar->OnInventoryObservedChanged.AddUObject(this, &ThisClass::RefreshCarryWeight);
	}
	Pawn->ReceiveControllerChangedDelegate.AddUniqueDynamic(this, &ThisClass::OnControllerChanged);
	for (const FGameplayAttribute& Attribute : GetObservedAttributes())
	{
		ASC->GetGameplayAttributeValueChangeDelegate(Attribute).AddUObject(this, &ThisClass::OnAttributeChanged);
	}

	// 绑定后主动计算一次，覆盖已有开局物品和授予前已经确定的控制权。
	RefreshCarryWeight();
	RefreshEffects();
}

void UGA_AOSurvival::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	// 先解绑，再撤销效果，避免销毁阶段的属性更新触发重新施加。
	if (BackPack.IsValid())
	{
		BackPack->OnInventoryObservedChanged.RemoveAll(this);
	}
	if (QuickBar.IsValid())
	{
		QuickBar->OnInventoryObservedChanged.RemoveAll(this);
	}
	if (APawn* Pawn = Cast<APawn>(ActorInfo->AvatarActor.Get()))
	{
		Pawn->ReceiveControllerChangedDelegate.RemoveDynamic(this, &ThisClass::OnControllerChanged);
	}
	if (UAbilitySystemComponent* ASC = ActorInfo->AbilitySystemComponent.Get())
	{
		for (const FGameplayAttribute& Attribute : GetObservedAttributes())
		{
			ASC->GetGameplayAttributeValueChangeDelegate(Attribute).RemoveAll(this);
		}

		SetEffectActive(*ASC, DecayEffect, false, ActiveDecay);
		SetEffectActive(*ASC, CarryLimitEffect, false, ActiveCarryLimit);
		SetEffectActive(*ASC, VigorPenaltyEffect, false, ActiveVigorPenalty);
		SetEffectActive(*ASC, HealthLossEffect, false, ActiveHealthLoss);
	}
	BackPack.Reset();
	QuickBar.Reset();
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UGA_AOSurvival::RefreshCarryWeight()
{
	UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
	// 库存通知可能来自两个同时提交的槽，只在总量真的变化时写一次 ASC。
	if (ASC != nullptr)
	{
		const FGameplayAttribute Attribute = UAOSurvivalAttributeSet::GetCarryWeightAttribute();
		const float Weight = static_cast<float>(UAOInventoryComponent::GetCarriedWeightGrams(GetAvatarActorFromActorInfo()));
		if (ASC->GetNumericAttributeBase(Attribute) != Weight)
		{
			ASC->SetNumericAttributeBase(Attribute, Weight);
		}
	}
}

void UGA_AOSurvival::OnAttributeChanged(const FOnAttributeChangeData& Change)
{
	// 几个属性都可能改变效果组合，统一按 ASC 当前值计算。
	RefreshEffects();
}

void UGA_AOSurvival::OnControllerChanged(APawn* Pawn, AController* OldController, AController* NewController)
{
	// 所有读数保留在 ASC，失去控制权时仅停掉需要玩家在线控制的效果。
	RefreshEffects();
}

void UGA_AOSurvival::RefreshEffects()
{
	UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
	const APawn* Pawn = Cast<APawn>(GetAvatarActorFromActorInfo());
	const UAOSurvivalAttributeSet* Survival = ASC != nullptr ? ASC->GetSet<UAOSurvivalAttributeSet>() : nullptr;
	if (Pawn == nullptr || Survival == nullptr)
	{
		return;
	}

	// 库存准入允许恰好装满。到达上限时只施加一次 GE，并取消已有冲刺。
	const bool bAlive = ASC->GetNumericAttribute(UAOHealthAttributeSet::GetHealthAttribute()) > 0.f;
	const bool bAtCarryLimit = bAlive && Survival->GetCarryWeight() >= Survival->GetMaxCarryWeight();
	if (SetEffectActive(*ASC, CarryLimitEffect, bAtCarryLimit, ActiveCarryLimit))
	{
		const FGameplayTagContainer SprintTag(AOGameplayTags::Input_Sprint);
		ASC->CancelAbilities(&SprintTag);
	}

	// 共用一个耗尽条件，双重耗尽时恢复惩罚与掉血都不叠加。
	const bool bSurvivalActive = bAlive && Pawn->IsPlayerControlled();
	const bool bDepleted = bSurvivalActive && (Survival->GetSatiety() <= 0.f || Survival->GetHydration() <= 0.f);
	SetEffectActive(*ASC, DecayEffect, bSurvivalActive, ActiveDecay);
	SetEffectActive(*ASC, VigorPenaltyEffect, bDepleted, ActiveVigorPenalty);
	SetEffectActive(*ASC, HealthLossEffect, bDepleted, ActiveHealthLoss);
}