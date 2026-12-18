// Fill out your copyright notice in the Description page of Project Settings.


#include "AOCombatAttributeSet.h"
#include "AegisOdyssey/AbilitySystem/Abilities/Attack/Combat/GA_DurationRecovery.h"
#include "AegisOdyssey/AbilitySystem/Attributes/Core/AOSurvivalAttributeSet.h"

#include "AbilitySystemComponent.h"
#include "GameplayEffectExtension.h"
#include "AegisOdyssey/Character/AOCharacter.h"
#include "AegisOdyssey/Character/AOCharacterCombatManagerComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Net/UnrealNetwork.h"
#include "AegisOdyssey/AOLogChannels.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AOCombatAttributeSet)

UAOCombatAttributeSet::UAOCombatAttributeSet()
{
	
}

// 先读本击前的余额，支出最多到零。通过 GAS 更新属性后回读差值，余额用尽时不再写入。
float UAOCombatAttributeSet::SpendAvailable(UAbilitySystemComponent& ASC, const FGameplayAttribute& Resource, float Cost)
{
	const float Before = ASC.GetNumericAttribute(Resource);
	const float Amount = FMath::Min(Cost, Before);
	if (Amount <= 0.0f)
	{
		return 0.0f;
	}
	ASC.ApplyModToAttribute(Resource, EGameplayModOp::Additive, -Amount);
	return Before - ASC.GetNumericAttribute(Resource);
}

void UAOCombatAttributeSet::GetLifetimeReplicatedProps(TArray<class FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME_CONDITION_NOTIFY(UAOCombatAttributeSet , Attack , COND_None , REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UAOCombatAttributeSet , Defense , COND_None , REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UAOCombatAttributeSet , Resistance , COND_None , REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UAOCombatAttributeSet , MaxSpeed , COND_None , REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UAOCombatAttributeSet , MaxVigor , COND_None , REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UAOCombatAttributeSet , Vigor , COND_None , REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UAOCombatAttributeSet , MaxStamina , COND_None , REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UAOCombatAttributeSet , Stamina , COND_None , REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UAOCombatAttributeSet , CritChance , COND_None , REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UAOCombatAttributeSet , CritDamage , COND_None , REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UAOCombatAttributeSet , HitReactTotalThreshold , COND_None , REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UAOCombatAttributeSet , CraftingSpeedBonus , COND_None , REPNOTIFY_Always);

}

// 先辨认常驻自然恢复来源：体力增量沿用饥渴倍率，韧性正增量在等待期内拒绝执行。
// 其他效果仍按原增量结算并限制到资源上下界，最后交给父类处理效果的其余规则。
bool UAOCombatAttributeSet::PreGameplayEffectExecute(struct FGameplayEffectModCallbackData& Data)
{
	const UGA_DurationRecovery* Recovery = Cast<UGA_DurationRecovery>(Data.EffectSpec.GetContext().GetSourceObject());
	const bool bNaturalRecovery = Recovery && Recovery->GetActivationPolicy() == EAOAbilityActivationPolicy::OnSpawn;
	// OnSpawn 的持续恢复能力对应自然恢复。冲刺成本、消耗品及其他体力变化仍用原始结算量。
	if (Data.EvaluatedData.Attribute == GetVigorBonusAttribute())
	{
		float Change = Data.EvaluatedData.Magnitude;
		if (Change > 0.f && bNaturalRecovery)
		{
			if (const UAOSurvivalAttributeSet* Survival = Data.Target.GetSet<UAOSurvivalAttributeSet>())
			{
				Change *= Survival->GetNaturalVigorRecoveryMultiplier();
			}
		}
		SetVigor(FMath::Clamp(GetVigor() + Change, 0.f, GetMaxVigor()));
	}
	if (Data.EvaluatedData.Attribute == GetStaminaBonusAttribute())
	{
		const UWorld* World = GetWorld();
		if (bNaturalRecovery && Data.EvaluatedData.Magnitude > 0.0f
			&& World && World->GetTimeSeconds() < StaminaRecoveryAllowedTime)
		{
			return false;
		}
		const float OldStamina = GetStamina();
		SetStamina(FMath::Clamp(OldStamina + Data.EvaluatedData.Magnitude , 0.f, GetMaxStamina()));
	}
	return Super::PreGameplayEffectExecute(Data);
}

void UAOCombatAttributeSet::PostGameplayEffectExecute(const struct FGameplayEffectModCallbackData& Data)
{
	Super::PostGameplayEffectExecute(Data);
	FEffectProperties Properties;
	SetEffectContext(Data, Properties);
	const FGameplayEffectContextHandle& EffectContext = Data.EffectSpec.GetContext();
	AActor* Instigator = EffectContext.GetOriginalInstigator();
	AActor* Causer = EffectContext.GetEffectCauser();
	if (Data.EvaluatedData.Attribute == GetStaminaAttribute() && GetStamina() <= KINDA_SMALL_NUMBER)
	{
		if (AAOCharacter* OwnerCharacter = Cast<AAOCharacter>(GetOwningActor()))
		{
			if (UAbilitySystemComponent* OwnerASC = OwnerCharacter->GetAbilitySystemComponent())
			{
				if (!OwnerASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Combat.Broken"))))
				{
					if (UAOCharacterCombatManagerComponent* CombatManager = OwnerCharacter->FindComponentByClass<UAOCharacterCombatManagerComponent>())
					{
						CombatManager->HandleBrokenState(
							Instigator,
							Causer,
							EffectContext.GetSourceObject());
					}
				}
			}
		}
	}
	(void)Properties;
}

void UAOCombatAttributeSet::PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& NewValue) const
{
	Super::PreAttributeBaseChange(Attribute, NewValue);
}

void UAOCombatAttributeSet::PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue)
{
	Super::PreAttributeChange(Attribute, NewValue);
	if (Attribute == GetVigorAttribute())
	{
		NewValue = FMath::Clamp(NewValue , 0.f , GetMaxVigor());
	}
	else if (Attribute == GetMaxVigorAttribute())
	{
		NewValue = FMath::Max(NewValue , 1.0f);
	}
	else if (Attribute == GetMaxStaminaAttribute())
	{
		NewValue = FMath::Max(NewValue , 1.0f);
	}
	else if (Attribute == GetStaminaAttribute())
	{
		NewValue = FMath::Clamp(NewValue , 0.f  , GetMaxStamina());
	}
	else if (Attribute == GetHitReactTotalThresholdAttribute())
	{
		NewValue = FMath::Max(NewValue, 0.0f);
	}
}

// 父类完成属性回调后，只在韧性实际下降时重置期限；恢复、重复写入和体力变化不延长等待。
// 所有伤害来源共用此回调，包括直接 GAS 扣除与效果结算；无世界的初始化阶段不建立计时。
// 最终移速变化仍写回移动组件，不改变其原有合成路径。
void UAOCombatAttributeSet::PostAttributeChange(const FGameplayAttribute& Attribute, float OldValue, float NewValue)
{
	Super::PostAttributeChange(Attribute, OldValue, NewValue);
	if (Attribute == GetStaminaAttribute() && NewValue < OldValue)
	{
		if (const UWorld* World = GetWorld())
		{
			StaminaRecoveryAllowedTime = World->GetTimeSeconds() + FMath::Max(0.0f, StaminaRecoveryDelay);
		}
	}

	// 冲刺和满载的原始输入均交给 MMC，移动组件只接收合成结果。
	if (Attribute == GetMaxSpeedAttribute())
	{
		ApplyMaxSpeedToAvatar();
	}
}

void UAOCombatAttributeSet::ApplyMaxSpeedToAvatar() const
{
	// ASC 已有 Avatar 才能写入实际移动组件，空指针常见于属性创建或换人阶段。
	const UAbilitySystemComponent* ASC = GetOwningAbilitySystemComponent();
	AAOCharacter* Character = ASC != nullptr ? Cast<AAOCharacter>(ASC->GetAvatarActor()) : nullptr;
	if (Character != nullptr && Character->GetCharacterMovement() != nullptr)
	{
		Character->GetCharacterMovement()->MaxWalkSpeed = GetMaxSpeed();
	}
}

void UAOCombatAttributeSet::OnRep_Stamina(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UAOCombatAttributeSet, Stamina, OldValue);
	OnStaminaChanged.Broadcast(nullptr,nullptr,nullptr,GetStamina() - OldValue.GetCurrentValue(),OldValue.GetCurrentValue(),GetStamina());

}

void UAOCombatAttributeSet::OnRep_MaxStamina(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UAOCombatAttributeSet, MaxStamina, OldValue);
	OnMaxStaminaChanged.Broadcast(nullptr,nullptr,nullptr,GetMaxStamina() - OldValue.GetCurrentValue(),OldValue.GetCurrentValue() , GetMaxStamina());

}

void UAOCombatAttributeSet::OnRep_Vigor(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UAOCombatAttributeSet, Vigor, OldValue);
	OnVigorChanged.Broadcast(nullptr,nullptr,nullptr,GetVigor() - OldValue.GetCurrentValue(),OldValue.GetCurrentValue(),GetVigor());
}

void UAOCombatAttributeSet::OnRep_MaxVigor(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UAOCombatAttributeSet, MaxVigor, OldValue);
	OnMaxVigorChanged.Broadcast(nullptr,nullptr,nullptr,GetMaxVigor() - OldValue.GetCurrentValue() , OldValue.GetCurrentValue() , GetMaxVigor());
}

void UAOCombatAttributeSet::OnRep_VigorBonus()
{
	
}

void UAOCombatAttributeSet::OnRep_CritChance(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UAOCombatAttributeSet, CritChance, OldValue);
	OnCritChanceChanged.Broadcast(nullptr,nullptr,nullptr,GetCritChance() - OldValue.GetCurrentValue() , OldValue.GetCurrentValue() , GetCritChance());
}

void UAOCombatAttributeSet::OnRep_CritDamage(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UAOCombatAttributeSet, CritDamage, OldValue);
	OnCritDamageChanged.Broadcast(nullptr,nullptr,nullptr,GetCritDamage() - OldValue.GetCurrentValue() , OldValue.GetCurrentValue() , GetCritDamage());
}

void UAOCombatAttributeSet::OnRep_HitReactTotalThreshold(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UAOCombatAttributeSet, HitReactTotalThreshold, OldValue);
	OnHitReactTotalThresholdChanged.Broadcast(
		nullptr,
		nullptr,
		nullptr,
		GetHitReactTotalThreshold() - OldValue.GetCurrentValue(),
		OldValue.GetCurrentValue(),
		GetHitReactTotalThreshold());
}

void UAOCombatAttributeSet::OnRep_Attack(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UAOCombatAttributeSet, Attack, OldValue);
	OnAttackChanged.Broadcast(nullptr,nullptr,nullptr,GetAttack() - OldValue.GetCurrentValue() , OldValue.GetCurrentValue() , GetAttack());

}

void UAOCombatAttributeSet::OnRep_Defense(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UAOCombatAttributeSet, Defense, OldValue);
	OnDefenseChanged.Broadcast(nullptr, nullptr, nullptr, GetDefense() - OldValue.GetCurrentValue(), OldValue.GetCurrentValue(), GetDefense());
}

void UAOCombatAttributeSet::OnRep_Resistance(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UAOCombatAttributeSet, Resistance, OldValue);
	OnResistanceChanged.Broadcast(nullptr, nullptr, nullptr, GetResistance() - OldValue.GetCurrentValue(), OldValue.GetCurrentValue(), GetResistance());
}

void UAOCombatAttributeSet::OnRep_MaxSpeed(const FGameplayAttributeData& OldValue)
{
	// 先同步 GAS 聚合器，再把最终地面移速用于客户端移动预测。
	GAMEPLAYATTRIBUTE_REPNOTIFY(ThisClass, MaxSpeed, OldValue);
	ApplyMaxSpeedToAvatar();
}

void UAOCombatAttributeSet::OnRep_SprintSpeedBonus()
{

}

void UAOCombatAttributeSet::OnRep_CraftingSpeedBonus(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UAOCombatAttributeSet, CraftingSpeedBonus, OldValue);
}

