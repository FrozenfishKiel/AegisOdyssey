// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "AegisOdyssey/UI/Common/Inventory/AOInventorySlotBase.h"
#include "Components/Image.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "AOQuickBarSlot.generated.h"

class UBorder;

UCLASS()
class AEGISODYSSEY_API UAOQuickBarSlot : public UAOInventorySlotBase
{
	GENERATED_BODY()

public:
	void InitializeSlot();

	UPROPERTY(BlueprintReadWrite, meta = (BindWidget))
	UImage* Icon = nullptr;

	UPROPERTY(BlueprintReadWrite, meta = (BindWidget))
	UTextBlock* ItemCount = nullptr;

	UPROPERTY(BlueprintReadWrite)
	FAOInventorySlot InQuickBarSlot;

	UPROPERTY(BlueprintReadWrite, meta = (BindWidget))
	UProgressBar* Durability = nullptr;

	UPROPERTY(BlueprintReadWrite, meta = (BindWidget))
	UTextBlock* InputIndex = nullptr;

private:
	// 仅在 HUD 快捷栏为选中格描边，其他界面保留原样。返回绘制使用的最高图层。
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull,
		FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override;

	// 物品格的底框，不含下方的数字键。UMG 绑定现有底图，绘制时用它定位选中框，空格也有相同的边界。
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UBorder> SlotBackGround = nullptr;
};
