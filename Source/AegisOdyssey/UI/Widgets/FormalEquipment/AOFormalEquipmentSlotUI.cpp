#include "AegisOdyssey/UI/Widgets/FormalEquipment/AOFormalEquipmentSlotUI.h"

#include "AegisOdyssey/Equipment/Formal/AOFormalEquipmentManagerComponent.h"
#include "AegisOdyssey/Equipment/Formal/AOFormalEquipmentSlotInventoryComponent.h"
#include "AegisOdyssey/Inventory/AOInventoryComponent.h"
#include "AegisOdyssey/Inventory/AOInventoryItemDefinition.h"
#include "AegisOdyssey/Inventory/AOInventoryItemInstance.h"
#include "AegisOdyssey/Inventory/Fragments/AOFragment_InventoryIcon.h"
#include "Blueprint/DragDropOperation.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AOFormalEquipmentSlotUI)

void UAOFormalEquipmentSlotUI::NativeConstruct()
{
	Super::NativeConstruct();
	RefreshFormalEquipmentSlotDisplay();
}

bool UAOFormalEquipmentSlotUI::NativeOnDragOver(
	const FGeometry& InGeometry,
	const FDragDropEvent& InDragDropEvent,
	UDragDropOperation* InOperation)
{
	(void)InGeometry;
	(void)InDragDropEvent;

	UAOInventoryComponent* DraggedSourceInventory = nullptr;
	UAOInventoryItemInstance* DraggedItemInstance = nullptr;
	int32 DraggedSourceSlotIndex = INDEX_NONE;
	return ResolveDraggedSourceSlotFromOperation(
		InOperation,
		DraggedSourceInventory,
		DraggedSourceSlotIndex,
		DraggedItemInstance)
		&& CanAcceptDraggedSourceSlotForThisFormalSlot(DraggedSourceInventory, DraggedSourceSlotIndex);
}

bool UAOFormalEquipmentSlotUI::NativeOnDrop(
	const FGeometry& InGeometry,
	const FDragDropEvent& InDragDropEvent,
	UDragDropOperation* InOperation)
{
	(void)InGeometry;
	(void)InDragDropEvent;

	UAOInventoryComponent* DraggedSourceInventory = nullptr;
	UAOInventoryItemInstance* DraggedItemInstance = nullptr;
	int32 DraggedSourceSlotIndex = INDEX_NONE;
	if (!ResolveDraggedSourceSlotFromOperation(
		InOperation,
		DraggedSourceInventory,
		DraggedSourceSlotIndex,
		DraggedItemInstance))
	{
		return Super::NativeOnDrop(InGeometry, InDragDropEvent, InOperation);
	}

	return RequestEquipDraggedSourceSlotToThisFormalSlot(DraggedSourceInventory, DraggedSourceSlotIndex);
}

void UAOFormalEquipmentSlotUI::SetObservedSlotData(
	int32 InObservedSlotIndex,
	EAOFormalEquipmentSlotType InFormalSlotType,
	UAOInventoryComponent* InSourceContainer)
{
	// 部位名属于装备界面，格号、来源和选择由所有物品格共用。
	SetSlotContext(InObservedSlotIndex, InSourceContainer);
	ObservedSlotEntry = {};
	ObservedSlotIndex = InObservedSlotIndex;
	FormalSlotType = InFormalSlotType;
	FormalSlotDisplayName = BuildFormalSlotLabel();
	RefreshFormalEquipmentSlotDisplay();
}

void UAOFormalEquipmentSlotUI::SetObservedSlotEntry(const FAOInventoryEntry& InObservedSlotEntry)
{
	// 收到新投影后同步交互目标，避免卸下后还选中原装备。
	ObservedSlotEntry = InObservedSlotEntry;
	SetSlotContext(ObservedSlotIndex, SourceContainer, InObservedSlotEntry.Instance);
	RefreshFormalEquipmentSlotDisplay();
}

void UAOFormalEquipmentSlotUI::SetOwningFormalEquipmentManager(UAOFormalEquipmentManagerComponent* InFormalEquipmentManager)
{
	FormalEquipmentManager = InFormalEquipmentManager;
}

void UAOFormalEquipmentSlotUI::SetOwningFormalEquipmentSlotInventory(
	UAOFormalEquipmentSlotInventoryComponent* InFormalEquipmentSlotInventory)
{
	FormalEquipmentSlotInventory = InFormalEquipmentSlotInventory;
}

void UAOFormalEquipmentSlotUI::RefreshFormalEquipmentSlotDisplay()
{
	FAOInventoryEntry CurrentEntry;
	const bool bHasValidItem = ResolveCurrentSlotEntry(CurrentEntry) && CurrentEntry.Instance != nullptr;

	if (SlotNameText != nullptr)
	{
		SlotNameText->SetText(FormalSlotDisplayName.IsEmpty() ? BuildFormalSlotLabel() : FormalSlotDisplayName);
	}

	if (ItemNameText != nullptr)
	{
		if (bHasValidItem && CurrentEntry.Instance->GetItemCDO() != nullptr)
		{
			ItemNameText->SetText(FText::FromName(CurrentEntry.Instance->GetItemCDO()->DisplayName));
		}
		else
		{
			ItemNameText->SetText(FText::GetEmpty());
		}
	}

	if (ItemIcon != nullptr)
	{
		if (bHasValidItem)
		{
			if (const UAOInventoryItemDefinition* ItemDefinition = CurrentEntry.Instance->GetItemCDO())
			{
				if (const UAOFragment_InventoryIcon* IconFragment = ItemDefinition->FindFragmentByClass<UAOFragment_InventoryIcon>())
				{
					ItemIcon->SetBrush(IconFragment->Brush);
				}
				else
				{
					ItemIcon->SetBrushFromTexture(nullptr, false);
				}
			}
		}
		else
		{
			ItemIcon->SetBrushFromTexture(nullptr, false);
		}

		ItemIcon->SetVisibility(bHasValidItem ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Hidden);
	}

	HandleFormalEquipmentSlotUpdated(bHasValidItem);
}

UAOFormalEquipmentManagerComponent* UAOFormalEquipmentSlotUI::GetOwningFormalEquipmentManager() const
{
	return FormalEquipmentManager.Get();
}

UAOFormalEquipmentSlotInventoryComponent* UAOFormalEquipmentSlotUI::GetOwningFormalEquipmentSlotInventory() const
{
	return FormalEquipmentSlotInventory.Get();
}

bool UAOFormalEquipmentSlotUI::CanAcceptDraggedSourceSlotForThisFormalSlot(
	UAOInventoryComponent* InSourceContainer,
	int32 InSourceSlotIndex) const
{
	if (InSourceContainer == nullptr)
	{
		return false;
	}

	const TArray<FAOInventoryEntry> SourceEntries = InSourceContainer->GetInventoryContainer();
	if (!SourceEntries.IsValidIndex(InSourceSlotIndex))
	{
		return false;
	}

	return CanAcceptDraggedItemForThisFormalSlot(SourceEntries[InSourceSlotIndex].Instance);
}

bool UAOFormalEquipmentSlotUI::CanAcceptDraggedItemForThisFormalSlot(const UAOInventoryItemInstance* SourceItemInstance) const
{
	if (SourceItemInstance == nullptr)
	{
		return false;
	}

	if (const UAOFormalEquipmentManagerComponent* ResolvedFormalEquipmentManager = GetOwningFormalEquipmentManager())
	{
		return ResolvedFormalEquipmentManager->CanAcceptInventoryItemForFormalSlot(SourceItemInstance, ObservedSlotIndex);
	}

	return false;
}

bool UAOFormalEquipmentSlotUI::RequestEquipDraggedSourceSlotToThisFormalSlot(
	UAOInventoryComponent* InSourceContainer,
	int32 InSourceSlotIndex)
{
	UAOInventoryComponent* DraggedInventory = InSourceContainer;
	UAOInventoryComponent* DropInventory = SourceContainer;
	if (DraggedInventory == nullptr || DropInventory == nullptr)
	{
		return false;
	}

	if (!DraggedInventory->IsValidInventorySlotIndex(InSourceSlotIndex))
	{
		return false;
	}

	const int32 DropSlotIndex = ObservedSlotIndex;
	if (!DropInventory->IsValidInventorySlotIndex(DropSlotIndex))
	{
		return false;
	}

	if (!CanAcceptDraggedSourceSlotForThisFormalSlot(DraggedInventory, InSourceSlotIndex))
	{
		return false;
	}

	RequestExchangeBetweenInventories(DraggedInventory, InSourceSlotIndex, DropInventory, DropSlotIndex);
	return true;
}

TArray<FAOInventoryItemContextAction> UAOFormalEquipmentSlotUI::BuildInventoryItemContextActions(
	UAOInventoryComponent* SourceInventory, int32 SourceSlotIndex, UAOInventoryItemInstance* Item) const
{
	// 先让父类冻结选中格。卸下只针对单件，多选时不能误卸右键命中的那一件。
	auto Actions = Super::BuildInventoryItemContextActions(SourceInventory, SourceSlotIndex, Item);
	if (!Item || Item != ItemInstance || SourceInventory != SourceContainer || SourceSlotIndex != Index ||
		Actions.ContainsByPredicate([](const auto& Action) { return Action.DropSlots.Num() > 1; })) return Actions;

	Actions.RemoveAll([](const auto& Action) { return Action.ActionType == EAOInventoryItemActionType::Use; });
	FAOInventoryItemContextAction Unequip;
	Unequip.ActionType = EAOInventoryItemActionType::Unequip;
	Unequip.Label = NSLOCTEXT("Inventory", "Unequip", "卸下");
	Actions.Insert(MoveTemp(Unequip), 0);
	return Actions;
}

bool UAOFormalEquipmentSlotUI::ExecuteInventoryItemContextAction(
	const FAOInventoryItemContextAction& Action,
	UAOInventoryComponent* SourceInventory,
	int32 SourceSlotIndex,
	UAOInventoryItemInstance* Item,
	FName CraftingRecipeRowName)
{
	// 卸下时保留装备管理器的回包检查。丢弃与关闭都走父类，不另外改写穿戴槽。
	switch (Action.ActionType)
	{
	case EAOInventoryItemActionType::Unequip:
		if (UAOFormalEquipmentManagerComponent* ResolvedFormalEquipmentManager = GetOwningFormalEquipmentManager())
		{
			return ResolvedFormalEquipmentManager->RequestUnequipFormalSlot(ObservedSlotIndex);
		}
		return false;
	default:
		return Super::ExecuteInventoryItemContextAction(
			Action,
			SourceInventory,
			SourceSlotIndex,
			Item,
			CraftingRecipeRowName);
	}
}

const UAOInventoryItemDefinition* UAOFormalEquipmentSlotUI::ResolveHoverTooltipItemDefinition() const
{
	FAOInventoryEntry CurrentEntry;
	if (!ResolveCurrentSlotEntry(CurrentEntry) || CurrentEntry.Instance == nullptr)
	{
		return nullptr;
	}

	return CurrentEntry.Instance->GetItemCDO();
}

void UAOFormalEquipmentSlotUI::HandleFormalEquipmentSlotUpdated(bool bHasValidItem)
{
	(void)bHasValidItem;
}

bool UAOFormalEquipmentSlotUI::ResolveCurrentSlotEntry(FAOInventoryEntry& OutEntry) const
{
	OutEntry = ObservedSlotEntry;
	return ObservedSlotEntry.SlotOwnerComponent != nullptr || ObservedSlotEntry.Instance != nullptr || SourceContainer != nullptr;
}

bool UAOFormalEquipmentSlotUI::ResolveDraggedSourceSlotFromOperation(
	const UDragDropOperation* InOperation,
	UAOInventoryComponent*& OutSourceInventory,
	int32& OutSourceSlotIndex,
	UAOInventoryItemInstance*& OutItemInstance) const
{
	OutSourceInventory = nullptr;
	OutSourceSlotIndex = INDEX_NONE;
	OutItemInstance = nullptr;

	if (InOperation == nullptr || InOperation->Payload == nullptr)
	{
		return false;
	}

	const UAOInventoryUI* DraggedInventoryUI = Cast<UAOInventoryUI>(InOperation->Payload);
	if (DraggedInventoryUI == nullptr)
	{
		return false;
	}

	UAOInventoryComponent* ResolvedSourceInventory = nullptr;
	UAOInventoryItemInstance* ResolvedItemInstance = nullptr;
	int32 ResolvedSourceSlotIndex = INDEX_NONE;
	if (!DraggedInventoryUI->TryResolveInventorySlotContext(
		ResolvedSourceInventory,
		ResolvedSourceSlotIndex,
		ResolvedItemInstance))
	{
		return false;
	}

	OutSourceInventory = ResolvedSourceInventory;
	OutSourceSlotIndex = ResolvedSourceSlotIndex;
	OutItemInstance = ResolvedItemInstance;
	return ResolvedSourceInventory != nullptr && ResolvedSourceSlotIndex != INDEX_NONE;
}

FText UAOFormalEquipmentSlotUI::BuildFormalSlotLabel() const
{
	switch (FormalSlotType)
	{
	case EAOFormalEquipmentSlotType::Helmet:
		return FText::FromString(TEXT("头盔"));
	case EAOFormalEquipmentSlotType::Armor:
		return FText::FromString(TEXT("护甲"));
	case EAOFormalEquipmentSlotType::Gloves:
		return FText::FromString(TEXT("手套"));
	case EAOFormalEquipmentSlotType::Necklace:
		return FText::FromString(TEXT("项链"));
	case EAOFormalEquipmentSlotType::Boots:
		return FText::FromString(TEXT("靴子"));
	default:
		return FText::FromString(TEXT("正式装备"));
	}
}
