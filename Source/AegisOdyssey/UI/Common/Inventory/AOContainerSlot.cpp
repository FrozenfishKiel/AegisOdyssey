// Fill out your copyright notice in the Description page of Project Settings.

#include "AOContainerSlot.h"

#include "AegisOdyssey/Crafting/AOWorkbench.h"
#include "AegisOdyssey/Crafting/Components/AOCraftingComponent.h"
#include "AegisOdyssey/Inventory/AOInventoryComponent.h"
#include "AegisOdyssey/Inventory/AOInventoryItemDefinition.h"
#include "AegisOdyssey/Inventory/AOInventoryItemInstance.h"
#include "AegisOdyssey/Inventory/Fragments/AOFragment_InventoryIcon.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Components/PanelWidget.h"
#include "Components/UniformGridSlot.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AOContainerSlot)

int32 UAOContainerSlot::RefreshStationSlots(UPanelWidget& Panel, UAOInventoryComponent& Store,
	TSubclassOf<UAOContainerSlot> SlotClass, int32 Columns)
{
	// 容量变化时只增减末尾的格子。工作台按固定列数排列，熔炉交给已有的自动换行面板。
	const int32 Capacity = Store.GetInventorySlotCount();
	while (Panel.GetChildrenCount() > Capacity) Panel.RemoveChildAt(Capacity);
	int32 Occupied = 0;
	for (int32 Index = 0; Index < Capacity; ++Index)
	{
		auto* Cell = Cast<UAOContainerSlot>(Panel.GetChildAt(Index));
		if (!Cell)
		{
			Cell = CreateWidget<UAOContainerSlot>(Panel.GetTypedOuter<UUserWidget>(), SlotClass);
			if (!Cell) break;
			auto* GridSlot = Cast<UUniformGridSlot>(Panel.AddChild(Cell));
			if (GridSlot && Columns > 0)
			{
				GridSlot->SetRow(Index / Columns);
				GridSlot->SetColumn(Index % Columns);
				GridSlot->SetHorizontalAlignment(HAlign_Center);
				GridSlot->SetVerticalAlignment(VAlign_Center);
			}
		}

		// 每格只读取自己的一条记录。远端物品尚未到达时清空旧内容，防止旧图标和勾号指向新物品。
		auto& Snapshot = Cell->ObservedSlot;
		Snapshot = {};
		Snapshot.SlotIndex = Index;
		const auto* Entry = Store.GetInventoryEntryAtSlot(Index);
		if (Entry && Entry->Instance)
		{
			++Occupied;
			Snapshot.Instance = Entry->Instance;
			Snapshot.StackCount = Entry->StackCount;
			Snapshot.ItemDefClass = Entry->Instance->ItemDef;
		}
		Cell->SetSlotContext(Index, &Store, Snapshot.Instance);
		Cell->InitializeSlot();
	}
	return Occupied;
}

FReply UAOContainerSlot::NativeOnPreviewMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	// 父类会消费 Shift 和 Alt 选择。普通箱子保留蓝图的拖拽，设施的左键只请求取出当前看到的那一堆。
	const FReply Selection = Super::NativeOnPreviewMouseButtonDown(Geometry, Event);
	if (Selection.IsEventHandled() || Event.GetEffectingButton() != EKeys::LeftMouseButton || !SourceContainer)
		return Selection;
	auto* Station = Cast<AAOWorkbench>(SourceContainer->GetOwner());
	if (!Station) return Selection;
	// 会话刚失效或库存禁用选择时，父类可能不接管组合键。此时也不能把选区手势当成取出。
	if (Event.IsShiftDown() || Event.IsAltDown()) return FReply::Handled();
	APawn* User = GetOwningPlayerPawn();
	const auto* Entry = SourceContainer->GetInventoryEntryAtSlot(Index);
	if (User && ItemInstance && Entry && Entry->Instance == ItemInstance && Entry->StackCount == ObservedSlot.StackCount)
	{
		if (auto* Crafting = User->FindComponentByClass<UAOCraftingComponent>())
			Crafting->RequestStationTransfer(Station, SourceContainer, Index);
	}
	return FReply::Handled();
}

bool UAOContainerSlot::NativeOnDrop(const FGeometry& Geometry, const FDragDropEvent& Event, UDragDropOperation* Operation)
{
	// 设施不能直接交换到指定格。让投料区接收拖放，由制造系统挑选目的格并拒绝成品区投料。
	if (SourceContainer && SourceContainer->IsA<UAOStationInventory>()) return false;
	return Super::NativeOnDrop(Geometry, Event, Operation);
}

void UAOContainerSlot::InitializeSlot()
{
	// 使用同一次观察得到的物品、数量和图标。库存已换格而界面尚未刷新时，不能让旧图标指向新物品。
	Index = ObservedSlot.SlotIndex;
	ItemInstance = ObservedSlot.Instance;
	InInventorySlot.Instance = ItemInstance;
	InInventorySlot.StackCount = ObservedSlot.StackCount;
	InInventorySlot.SlotOwnerComponent = SourceContainer;

	// 空格或定义尚未复制过来时也要先清除上一次显示的内容。
	if (Icon)
	{
		Icon->SetVisibility(ESlateVisibility::Hidden);
	}

	if (ItemCount)
	{
		ItemCount->SetVisibility(ESlateVisibility::Hidden);
		ItemCount->SetText(FText::GetEmpty());
	}

	if (!ObservedSlot.ItemDefClass)
	{
		return;
	}

	const UAOInventoryItemDefinition* ItemDefCDO = GetDefault<UAOInventoryItemDefinition>(ObservedSlot.ItemDefClass);
	if (!ItemDefCDO)
	{
		return;
	}

	if (Icon)
	{
		if (const UAOFragment_InventoryIcon* InventoryIcon = ItemDefCDO->FindFragmentByClass<UAOFragment_InventoryIcon>())
		{
			Icon->SetVisibility(ESlateVisibility::Visible);
			Icon->SetBrush(InventoryIcon->Brush);
		}
	}

	if (ItemCount && ObservedSlot.StackCount > 0)
	{
		ItemCount->SetVisibility(ESlateVisibility::Visible);
		ItemCount->SetText(FText::AsNumber(ObservedSlot.StackCount));
	}
}
