// Fill out your copyright notice in the Description page of Project Settings.

#include "AOFragment_Consumable.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "AegisOdyssey/Inventory/AOInventoryChange.h"
#include "GameFramework/Pawn.h"
#include "GameplayEffect.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AOFragment_Consumable)

bool UAOFragment_Consumable::HasUsableEffect() const
{
	if (!bAllowUseFromInventory)
	{
		return false;
	}

	for (const TSubclassOf<UGameplayEffect>& EffectClass : EffectsToApply)
	{
		if (EffectClass != nullptr)
		{
			return true;
		}
	}

	return false;
}

bool UAOFragment_Consumable::TryUse(FAOInventoryEntry& Source, APawn* UserPawn, int32& OutConsumeCount) const
{
	// 先确认角色有能力系统且物品配有可用效果。带容器时要先预留扣量和返还位置，预留失败便退出。
	OutConsumeCount = 0;
	UAbilitySystemComponent* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(UserPawn);
	FAOInventoryChange Change;
	if (!ASC || !HasUsableEffect() || (ReturnedContainer && !Change.PrepareExchange(Source, 1, *UserPawn, ReturnedContainer)))
	{
		return false;
	}
	bool bApplied = false;
	for (const TSubclassOf<UGameplayEffect>& Effect : EffectsToApply)
	{
		if (Effect)
		{
			// 瞬时效果没有存续句柄；使用 GAS 的实际施加结果判断本次是否花掉一份。
			bApplied |= ASC->ApplyGameplayEffectToSelf(Effect.GetDefaultObject(), EffectLevel,
				ASC->MakeEffectContext()).WasSuccessfullyApplied();
		}
	}
	if (bApplied)
	{
		if (ReturnedContainer)
		{
			Change.Commit();
		}
		else
		{
			OutConsumeCount = 1;
		}
	}
	// 所有效果均被拒绝时，让预留退出作用域，源物品和目标格一起恢复。
	return bApplied;
}
