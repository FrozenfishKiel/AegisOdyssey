// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "AegisOdyssey/Interaction/Session/AOContainerInteractionSessionModel.h"
#include "AegisOdyssey/UI/Common/Inventory/AOInventorySlotBase.h"
#include "AOContainerSlot.generated.h"

class UImage;
class UTextBlock;

UCLASS()
class AEGISODYSSEY_API UAOContainerSlot : public UAOInventorySlotBase
{
	GENERATED_BODY()

public:
	// 根据设施分区的容量复用或增减格子，返回已占格数供标题显示。自动换行的面板无需指定列数。
	static int32 RefreshStationSlots(UPanelWidget& Panel, UAOInventoryComponent& Store,
		TSubclassOf<UAOContainerSlot> SlotClass, int32 Columns = 0);

	// 单击设施格取回物品。组合键和右键先让父类处理，以免勾选时把物品取走。
	virtual FReply NativeOnPreviewMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	// 设施统一由所在区域接收投料，普通箱子仍允许直接换格。
	virtual bool NativeOnDrop(const FGeometry& Geometry, const FDragDropEvent& Event, UDragDropOperation* Operation) override;

	// 按当前观察快照同步图标、数量和蓝图拖拽来源，空格会隐藏之前的内容。
	UFUNCTION(BlueprintCallable, Category = "AO|Interaction")
	void InitializeSlot();

public:
	UPROPERTY(BlueprintReadWrite, meta = (BindWidget))
	TObjectPtr<UImage> Icon = nullptr;

	UPROPERTY(BlueprintReadWrite, meta = (BindWidget))
	TObjectPtr<UTextBlock> ItemCount = nullptr;

	UPROPERTY(BlueprintReadWrite, Category = "AO|Interaction")
	FAOObservedInventorySlot ObservedSlot;

	UPROPERTY(BlueprintReadWrite, Category = "AO|Interaction")
	FAOInventorySlot InInventorySlot;
};
