#include "AegisOdyssey/Equipment/Formal/AOFormalEquipmentInstance.h"

#include "AegisOdyssey/Equipment/Formal/AOFormalEquipmentDefinition.h"
#include "AegisOdyssey/Inventory/AOInventoryComponent.h"
#include "AegisOdyssey/Equipment/Formal/AOFormalEquipmentManagerComponent.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AOFormalEquipmentInstance)

UAOFormalEquipmentInstance::UAOFormalEquipmentInstance(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	QuickBarUse = EAOQuickBarUse::OnSelect;
}

bool UAOFormalEquipmentInstance::CanUseFromInventory(const FAOInventoryEntry& InventoryEntry, APawn* UserPawn) const
{
	return InventoryEntry.Instance == this && UserPawn && GetPawn() == UserPawn && GetFormalEquipmentDefinition() &&
		UAOFormalEquipmentManagerComponent::FindFormalEquipmentManagerComponent(UserPawn);
}

bool UAOFormalEquipmentInstance::TryUseFromInventory(FAOInventoryEntry& InventoryEntry, APawn* UserPawn, int32& OutConsumeCount)
{
	OutConsumeCount = 0;
	if (!CanUseFromInventory(InventoryEntry, UserPawn))
	{
		return false;
	}
	UAOFormalEquipmentManagerComponent* Formal = UAOFormalEquipmentManagerComponent::FindFormalEquipmentManagerComponent(UserPawn);
	return Formal->EquipInMatchingSlot(*this);
}

const UAOFormalEquipmentDefinition* UAOFormalEquipmentInstance::GetFormalEquipmentDefinition() const
{
	return Cast<UAOFormalEquipmentDefinition>(GetItemCDO());
}
