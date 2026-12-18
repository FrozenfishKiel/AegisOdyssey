// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "AegisOdyssey/UI/Widgets/Inventory/AOInventoryUI.h"
#include "AOInventorySlotBase.generated.h"

class UAOInventoryComponent;
class UAOInventoryItemInstance;

UCLASS(Abstract)
class AEGISODYSSEY_API UAOInventorySlotBase : public UAOInventoryUI
{
	GENERATED_BODY()

public:
	void SetSlotIndex(int32 InIndex);
	void SetSourceContainer(UAOInventoryComponent* InSourceContainer);
	void SetItemInstance(UAOInventoryItemInstance* InItemInstance);
	// 绑定本格的库存、位置和物品。来源、位置或实例改变时清空之前的勾选。
	void SetSlotContext(int32 InIndex, UAOInventoryComponent* InSourceContainer, UAOInventoryItemInstance* InItemInstance = nullptr);

	// 按本次右键命中的选择生成整格丢弃动作，保留单件的原有菜单。
	virtual TArray<FAOInventoryItemContextAction> BuildInventoryItemContextActions(
		UAOInventoryComponent* Inventory, int32 SlotIndex, UAOInventoryItemInstance* Item) const override;

protected:
	// 在蓝图检测拖拽之前接收选择手势，普通按下仍交给原控件处理。
	virtual FReply NativeOnPreviewMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	// 在物品格上绘制勾选边框和角标，返回占用的最高图层。
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull,
		FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override;

	virtual bool ResolveInventoryItemContextMenuRequest(
		UAOInventoryComponent*& OutSourceInventory,
		int32& OutSourceSlotIndex,
		UAOInventoryItemInstance*& OutItemInstance) const override;

	virtual bool ResolveDropTargetInventorySlot(
		UAOInventoryComponent*& OutTargetInventory,
		int32& OutTargetSlotIndex) const override;

protected:
	UPROPERTY(BlueprintReadWrite, Category = "AO|Inventory Slot")
	TObjectPtr<UAOInventoryItemInstance> ItemInstance = nullptr;

	UPROPERTY(BlueprintReadWrite, Category = "AO|Inventory Slot")
	int32 Index = INDEX_NONE;

	UPROPERTY(BlueprintReadWrite, Category = "AO|Inventory Slot")
	TObjectPtr<UAOInventoryComponent> SourceContainer = nullptr;

private:
	// 本次面板中是否勾选了这格。鼠标更新它，绘制与右键菜单共享这一结果，库存刷新重建时失效。
	bool bSelected = false;
	// 连续选择的起点。普通点击和同类选择会重设起点，反复按 Shift 改变终点时保持原位。
	bool bRangeAnchor = false;
};
