// Fill out your copyright notice in the Description page of Project Settings.


#include "AOWeaponManagerComponent.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "AOEquipmentInstance.h"
#include "AegisOdyssey/AOGameplayTags.h"
#include "AegisOdyssey/AbilitySystem/AOAbilitySet.h"
#include "AegisOdyssey/AbilitySystem/AOAbilitySystem.h"
#include "AegisOdyssey/Equipment/AOEquipmentDefinition.h"
#include "AegisOdyssey/Equipment/Weapons/AOWeaponDefinition.h"
#include "AegisOdyssey/Equipment/Weapons/AOWeaponInstance.h"
#include "AOQuickBarComponent.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AOWeaponManagerComponent)
UAOWeaponManagerComponent::UAOWeaponManagerComponent(const FObjectInitializer& ObjectInitializer)
	:Super(ObjectInitializer)
{
	SetIsReplicatedByDefault(true);
}

void UAOWeaponManagerComponent::Equip(UAOEquipmentInstance& Equipment)
{
	const UAOEquipmentDefinition* Definition = CastChecked<UAOEquipmentDefinition>(Equipment.GetItemCDO());
	if (UAOAbilitySystem* ASC = Cast<UAOAbilitySystem>(UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(GetOwner())))
	{
		for (const UAOAbilitySet* AbilitySet : Definition->GetAbilitySetsToGrant())
		{
			if (AbilitySet)
			{
				AbilitySet->GiveToAbilitySystem(ASC, &GrantedHandles, &Equipment);
			}
		}
	}
	Equipment.OnEquiped(GetPawn<APawn>());
	Equipment.SpawnEquipmentActors(Definition->ActorToSpawn);
}

void UAOWeaponManagerComponent::Unequip(UAOEquipmentInstance& Equipment)
{
	// Cancel only weapon attacks before dismantling their equipment features.
	UAOAbilitySystem* ASC = Cast<UAOAbilitySystem>(UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(GetOwner()));
	if (Equipment.IsA<UAOWeaponInstance>() && ASC)
	{
		FGameplayTagContainer AttackTags;
		AttackTags.AddTag(AOGameplayTags::Input_LightAttack);
		AttackTags.AddTag(AOGameplayTags::Input_HeavyAttack);
		ASC->CancelAbilities(&AttackTags);
	}
	Equipment.OnUnEquiped(GetPawn<APawn>());
	if (ASC)
	{
		GrantedHandles.TakeFromAbilitySystemStackAware(ASC);
	}
	GrantedHandles = FAOAbilitySet_GrantedHandles();
	Equipment.DestoryEquipmentActors();
}

UAOWeaponInstance* UAOWeaponManagerComponent::FindEquippedWeapon(const AActor* Actor)
{
	// 库存实例可能还在背包里。从装备组件读取当前实例，再确认它的定义是武器。
	const UAOWeaponManagerComponent* Manager = Actor ? Actor->FindComponentByClass<UAOWeaponManagerComponent>() : nullptr;
	UAOWeaponInstance* WeaponInstance = Manager ? Cast<UAOWeaponInstance>(Manager->GetCurrentWeaponInstance()) : nullptr;
	if (!IsValid(WeaponInstance) || !Cast<UAOWeaponDefinition>(WeaponInstance->GetItemCDO()))
	{
		return nullptr;
	}

	// 装备实例和武器实体在客户端分开复制，由负责生成实体的服务器确认已经挂接成功。
	if (Actor->HasAuthority() && !WeaponInstance->GetSpawnedActors().ContainsByPredicate([Actor](const AActor* SpawnedActor)
	{
		return IsValid(SpawnedActor) && SpawnedActor->GetAttachParentActor() == Actor;
	}))
	{
		return nullptr;
	}

	return WeaponInstance;
}

UAOEquipmentInstance* UAOWeaponManagerComponent::GetCurrentWeaponInstance() const
{
	const UAOQuickBarComponent* Bar = GetOwner()->FindComponentByClass<UAOQuickBarComponent>();
	return Bar ? Cast<UAOEquipmentInstance>(Bar->GetHeldItem()) : nullptr;
}
