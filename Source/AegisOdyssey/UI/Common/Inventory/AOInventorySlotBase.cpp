// Fill out your copyright notice in the Description page of Project Settings.

#include "AOInventorySlotBase.h"

#include "AegisOdyssey/Inventory/AOInventoryComponent.h"
#include "AegisOdyssey/Inventory/AOInventoryItemInstance.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/PanelWidget.h"
#include "Rendering/DrawElements.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AOInventorySlotBase)

void UAOInventorySlotBase::SetSlotIndex(int32 InIndex)
{
	Index = InIndex;
}

void UAOInventorySlotBase::SetSourceContainer(UAOInventoryComponent* InSourceContainer)
{
	SourceContainer = InSourceContainer;
}

void UAOInventorySlotBase::SetItemInstance(UAOInventoryItemInstance* InItemInstance)
{
	ItemInstance = InItemInstance;
}

void UAOInventorySlotBase::SetSlotContext(
	int32 InIndex,
	UAOInventoryComponent* InSourceContainer,
	UAOInventoryItemInstance* InItemInstance)
{
	// 复用格子时，只有原库存、原位置的同一个实例仍可保留选择。换物后即使图标相同也要重绘勾号。
	if (Index != InIndex || SourceContainer != InSourceContainer || ItemInstance != InItemInstance)
	{
		if (bSelected) Invalidate(EInvalidateWidgetReason::Paint);
		bSelected = bRangeAnchor = false;
	}
	Index = InIndex;
	SourceContainer = InSourceContainer;
	ItemInstance = InItemInstance;
}

FReply UAOInventorySlotBase::NativeOnPreviewMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	// 只处理当前库存的同组格子。右键命中已选项时保留整组，普通点击其他物品改为单选，普通点击空格清空。
	UPanelWidget* Panel = GetParent();
	const bool bLeft = Event.GetEffectingButton() == EKeys::LeftMouseButton;
	const bool bRight = Event.GetEffectingButton() == EKeys::RightMouseButton;
	if (!Panel || !SourceContainer || !SourceContainer->CanDropFrom(GetOwningPlayerPawn()) ||
		(!bLeft && !bRight) || (bRight && bSelected))
	{
		return Super::NativeOnPreviewMouseButtonDown(Geometry, Event);
	}

	// 首次按 Shift 没有起点时从本格开始。后续可越过起点反向选择，空格始终跳过。
	const bool bSameType = bLeft && Event.IsAltDown();
	const bool bRange = bLeft && !bSameType && Event.IsShiftDown();
	int32 Anchor = Index;
	if (bRange)
	{
		for (int32 i = 0; i < Panel->GetChildrenCount(); ++i)
		{
			const auto* SlotWidget = Cast<UAOInventorySlotBase>(Panel->GetChildAt(i));
			if (SlotWidget && SlotWidget->SourceContainer == SourceContainer && SlotWidget->bRangeAnchor)
			{
				Anchor = SlotWidget->Index;
				break;
			}
		}
	}

	for (int32 i = 0; i < Panel->GetChildrenCount(); ++i)
	{
		auto* Peer = Cast<UAOInventorySlotBase>(Panel->GetChildAt(i));
		if (!Peer || Peer->SourceContainer != SourceContainer) continue;
		Peer->bRangeAnchor = Peer->Index == Anchor && Peer->ItemInstance;
		// 不同实例可以来自同一物品定义。显示名、图标及能否并堆均不决定“同类”。
		const bool bMatch = Peer->ItemInstance && (bSameType
			? ItemInstance && ItemInstance->ItemDef && Peer->ItemInstance->ItemDef == ItemInstance->ItemDef
			: Peer->Index >= FMath::Min(Anchor, Index) && Peer->Index <= FMath::Max(Anchor, Index));
		if (Peer->bSelected != bMatch)
		{
			Peer->bSelected = bMatch;
			Peer->Invalidate(EInvalidateWidgetReason::Paint);
		}
	}
	// 带修饰键的选择不启动拖拽；普通点击保留既有的拖动换格和右键菜单行为。
	return bSameType || bRange ? FReply::Handled() : Super::NativeOnPreviewMouseButtonDown(Geometry, Event);
}

int32 UAOInventorySlotBase::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull,
	FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const
{
	// 先绘制图标和数量。只在上方正方形区域标记选中，避开快捷栏下方的按键编号。
	Layer = Super::NativePaint(Args, Geometry, Cull, Elements, Layer, Style, bEnabled);
	if (!bSelected) return Layer;
	const float Side = Geometry.GetLocalSize().GetMin();
	const FLinearColor Gold = FLinearColor::FromSRGBColor(FColor(255, 230, 166)) * Style.GetColorAndOpacityTint();
	const FSlateRoundedBoxBrush Frame(FLinearColor::Transparent, FVector4(0, 9, 0, 9), Gold, 2.5f);
	FSlateDrawElement::MakeBox(Elements, ++Layer, Geometry.ToPaintGeometry(FVector2f(Side), FSlateLayoutTransform()),
		&Frame, ESlateDrawEffect::None, FLinearColor::Transparent);

	// 角标放在数量的对角，用深色勾号让悬停高亮和已选中容易区分。
	const FSlateRoundedBoxBrush Badge(FLinearColor::White, FVector4(0, 0, 7, 0));
	FSlateDrawElement::MakeBox(Elements, ++Layer, Geometry.ToPaintGeometry(FVector2f(19), FSlateLayoutTransform()),
		&Badge, ESlateDrawEffect::None, Gold);
	FSlateDrawElement::MakeLines(Elements, ++Layer, Geometry.ToPaintGeometry(),
		TArray<FVector2f>{{4, 9}, {8, 13}, {15, 5}}, ESlateDrawEffect::None, FLinearColor(0.04f, 0.03f, 0.02f), true, 2.4f);
	return Layer;
}

TArray<FAOInventoryItemContextAction> UAOInventorySlotBase::BuildInventoryItemContextActions(
	UAOInventoryComponent* Inventory, int32 SlotIndex, UAOInventoryItemInstance* Item) const
{
	// 先取得原来的单件动作。背包、装备和外部容器复用这份选择，菜单和提交时都要核对来源。
	auto Actions = Super::BuildInventoryItemContextActions(Inventory, SlotIndex, Item);
	if (!Inventory || Inventory != SourceContainer || SlotIndex != Index || !Item || Item != ItemInstance ||
		!Inventory->CanDropFrom(GetOwningPlayerPawn()) || !GetParent()) return Actions;

	// 右键时冻结整组格号、实例和数量。即使菜单未关闭就发生换格，执行也不会重新选入别的东西。
	FAOInventoryItemContextAction Drop;
	Drop.ActionType = EAOInventoryItemActionType::Drop;
	for (int32 i = 0; i < GetParent()->GetChildrenCount(); ++i)
	{
		const auto* Peer = Cast<UAOInventorySlotBase>(GetParent()->GetChildAt(i));
		if (!Peer || Peer->SourceContainer != Inventory || (bSelected ? !Peer->bSelected : Peer != this)) continue;
		const auto* Entry = Inventory->GetInventoryEntryAtSlot(Peer->Index);
		if (!Entry || !Peer->ItemInstance || Entry->Instance != Peer->ItemInstance || Entry->StackCount <= 0) return Actions;
		Drop.DropSlots.Add({Peer->Index, Peer->ItemInstance, Entry->StackCount});
	}
	if (Drop.DropSlots.IsEmpty()) return Actions;
	const bool bBatch = Drop.DropSlots.Num() > 1;
	Drop.Label = bBatch ? FText::Format(NSLOCTEXT("Inventory", "DropMany", "丢弃选中（{0} 格）"), Drop.DropSlots.Num())
		: NSLOCTEXT("Inventory", "DropOne", "丢弃");
	// 多选时不显示只能作用于一件物品的“使用”。单件仍把常用的使用动作排在前面。
	if (bBatch) Actions.RemoveAll([](const auto& Action) { return Action.ActionType == EAOInventoryItemActionType::Use; });
	const int32 Close = Actions.IndexOfByPredicate([](const auto& Action) { return Action.ActionType == EAOInventoryItemActionType::Close; });
	Actions.Insert(MoveTemp(Drop), Close == INDEX_NONE ? Actions.Num() : Close);
	return Actions;
}

bool UAOInventorySlotBase::ResolveInventoryItemContextMenuRequest(
	UAOInventoryComponent*& OutSourceInventory,
	int32& OutSourceSlotIndex,
	UAOInventoryItemInstance*& OutItemInstance) const
{
	if (ItemInstance == nullptr || SourceContainer == nullptr || Index == INDEX_NONE)
	{
		return false;
	}

	OutSourceInventory = SourceContainer;
	OutSourceSlotIndex = Index;
	OutItemInstance = ItemInstance;
	return true;
}

bool UAOInventorySlotBase::ResolveDropTargetInventorySlot(
	UAOInventoryComponent*& OutTargetInventory,
	int32& OutTargetSlotIndex) const
{
	if (SourceContainer == nullptr || Index == INDEX_NONE)
	{
		return false;
	}

	OutTargetInventory = SourceContainer;
	OutTargetSlotIndex = Index;
	return true;
}
