// Fill out your copyright notice in the Description page of Project Settings.

#include "AOQuickBarSlot.h"
#include "AegisOdyssey/Equipment/AOQuickBarComponent.h"
#include "AegisOdyssey/Inventory/AOInventoryIteminstance.h"
#include "AegisOdyssey/Inventory/Fragments/AOFragment_InventoryIcon.h"
#include "AegisOdyssey/UI/AOHUDLayout.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Border.h"
#include "Components/PanelWidget.h"
#include "Rendering/DrawElements.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AOQuickBarSlot)

int32 UAOQuickBarSlot::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull,
	FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const
{
	// 先画完物品和数量，再核对这个格子所属的快捷栏。只切槽时库存内容可能完全不变。
	Layer = Super::NativePaint(Args, Geometry, Cull, Elements, Layer, Style, bEnabled);
	const auto* QuickBar = Cast<UAOQuickBarComponent>(SourceContainer);
	if (!QuickBar || QuickBar->GetActiveSlotIndex() != Index || !SlotBackGround)
	{
		return Layer;
	}

	// HUD 和库存页都用同一个玩家控制器创建格子，因此从父面板往上查它是否属于 HUD。
	const UPanelWidget* Panel = GetParent();
	if (!Panel || !Panel->GetTypedOuter<UAOHUDLayout>())
	{
		return Layer;
	}

	// 沿用底图右上、左下的圆角。只画边线，保留图标、数量和悬停底色。
	const FSlateRoundedBoxBrush Outline(FLinearColor::Transparent, FVector4(0, 9, 0, 9),
		FLinearColor::FromSRGBColor(FColor(255, 230, 166)) * Style.GetColorAndOpacityTint(), 2.5f);
	FSlateDrawElement::MakeBox(Elements, ++Layer, SlotBackGround->GetPaintSpaceGeometry().ToPaintGeometry(),
		&Outline, ESlateDrawEffect::None, FLinearColor::Transparent);
	return Layer;
}

void UAOQuickBarSlot::InitializeSlot()
{
	SourceContainer = InQuickBarSlot.SlotOwnerComponent;
	if (InQuickBarSlot.Instance != nullptr)
	{
		UAOInventoryItemInstance* Instance = InQuickBarSlot.Instance;
		ItemInstance = Instance;
		UAOInventoryItemDefinition* ItemCDO = Instance->GetItemCDO();
		if (ItemCDO)
		{
			if (const UAOFragment_InventoryIcon* InventoryIcon = ItemCDO->FindFragmentByClass<UAOFragment_InventoryIcon>())
			{
				Icon->SetVisibility(ESlateVisibility::Visible);
				Icon->SetBrush(InventoryIcon->Brush);
			}
			int32 StackCount = InQuickBarSlot.StackCount;
			if (StackCount > 0)
			{
				ItemCount->SetVisibility(ESlateVisibility::Visible);
				ItemCount->SetText(FText::AsNumber(StackCount));
			}
		}
	}
}
