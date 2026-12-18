// Fill out your copyright notice in the Description page of Project Settings.


#include "AOInventoryItemInstance.h"
#if UE_WITH_IRIS
#include "Iris/ReplicationSystem/ReplicationFragmentUtil.h"
#endif // UE_WITH_IRIS
#include "AOInventoryItemDefinition.h"
#include "AOInventoryComponent.h"
#include "GameFramework/Pawn.h"
#include "AegisOdyssey/Inventory/Fragments/AOFragment_Consumable.h"
#include "Net/UnrealNetwork.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AOInventoryItemInstance)



UAOInventoryItemInstance::UAOInventoryItemInstance(const FObjectInitializer& ObjectInitializer)
{
	
}


void UAOInventoryItemInstance::GetLifetimeReplicatedProps(TArray<class FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ThisClass , ItemDef);
	DOREPLIFETIME(ThisClass , ItemCDO);
	DOREPLIFETIME(ThisClass , RuntimeOwnerActor);
}

bool UAOInventoryItemInstance::CanUseFromInventory(const FAOInventoryEntry& InventoryEntry, APawn* UserPawn) const
{
	if (GetQuickBarUse() == EAOQuickBarUse::Held)
	{
		return UserPawn && InventoryEntry.Instance == this && InventoryEntry.SlotOwnerComponent &&
			InventoryEntry.SlotOwnerComponent->GetOwner() == UserPawn;
	}
	return CanUseConsumableFromInventory();
}

bool UAOInventoryItemInstance::TryUseFromInventory(FAOInventoryEntry& InventoryEntry, APawn* UserPawn, int32& OutConsumeCount)
{
	// 先核对源格仍持有这个实例且允许使用，再让定义上的消耗品片段结算效果与用量。前置检查失败时无需扣量。
	OutConsumeCount = 0;
	const UAOInventoryItemDefinition* Definition = GetItemCDO();
	const UAOFragment_Consumable* Consumable = Definition ? Definition->FindFragmentByClass<UAOFragment_Consumable>() : nullptr;
	return Consumable && InventoryEntry.Instance == this && CanUseFromInventory(InventoryEntry, UserPawn) &&
		Consumable->TryUse(InventoryEntry, UserPawn, OutConsumeCount);
}

bool UAOInventoryItemInstance::CanUseConsumableFromInventory() const
{
	const UAOInventoryItemDefinition* ItemDefinition = GetItemCDO();
	if (ItemDefinition == nullptr)
	{
		return false;
	}

	const UAOFragment_Consumable* ConsumableFragment = ItemDefinition->FindFragmentByClass<UAOFragment_Consumable>();
	return ConsumableFragment != nullptr && ConsumableFragment->HasUsableEffect();
}

//在创建Instance的时候要设定ItemDef
void UAOInventoryItemInstance::SetItemDef(TSubclassOf<UAOInventoryItemDefinition> InDef)
{
	ItemDef = InDef;
	if (AActor* Outer = Cast<AActor>(GetOuter()))
	{
		RuntimeOwnerActor = Outer;
		if (!ItemCDO)
		{
			ItemCDO = NewObject<UAOInventoryItemDefinition>(Outer , InDef);
		}
		Outer->AddReplicatedSubObject(ItemCDO);
	}
}

void UAOInventoryItemInstance::SetRuntimeOwnerActor(AActor* InRuntimeOwnerActor)
{
	RuntimeOwnerActor = InRuntimeOwnerActor;
}

AActor* UAOInventoryItemInstance::GetRuntimeOwnerActor() const
{
	if (RuntimeOwnerActor != nullptr)
	{
		return RuntimeOwnerActor;
	}

	return Cast<AActor>(GetOuter());
}

UAOInventoryItemDefinition* UAOInventoryItemInstance::GetItemCDO() const
{
	if (ItemCDO)
	{
		return ItemCDO;
	}
	return nullptr;
}
