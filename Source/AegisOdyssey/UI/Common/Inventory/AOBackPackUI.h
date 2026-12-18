// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "AegisOdyssey/UI/Widgets/Inventory/AOInventoryUI.h"
#include "Components/WrapBox.h"
#include "AOBackPackUI.generated.h"

class UAOBackPackComponent;
class UAOBackPackSlot;
class UAbilitySystemComponent;
class UTextBlock;

UCLASS()
class AEGISODYSSEY_API UAOBackPackUI : public UAOInventoryUI
{
	GENERATED_BODY()

public:
	// 首次打开页面时绑定背包的列表和负重数据。
	virtual void NativeConstruct() override;
	// 页面离开时解除列表和负重监听，供下次打开重新读取。
	virtual void NativeDestruct() override;
	virtual UMVVM_InventoryMenu* GetInventoryViewModel() const override;

	// 换到页面指定的背包，刷新它的物品与负重。
	UFUNCTION(BlueprintCallable, Category = "AO|Inventory UI")
	void SetDisplayContext(const FAOInventoryDisplayContext& InDisplayContext);

	UPROPERTY(BlueprintReadWrite, meta = (BindWidget))
	TObjectPtr<UWrapBox> DefaultInventoryBox = nullptr;

	UPROPERTY(EditDefaultsOnly)
	TSubclassOf<UAOBackPackSlot> BackPackSlotClass;

private:
	UAOBackPackComponent* GetObservedBackPackComponent() const;

	UFUNCTION(BlueprintCallable)
	void RefreshInventoryBox();

	// 让标题栏跟随当前背包持有者的两个 GAS 负重属性。
	void RefreshCarryWeightSource();

	// 解除对上一个背包持有者的属性监听。
	void UnbindCarryWeightSource();

	// 在现有标题栏写入当前重量及上限，无数据时显示占位。
	void RefreshCarryWeightReadout();

private:
	// 标题旁的当前携带重量文本。项目背包蓝图保留原有位置和样式。
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> CurrentWeight;

	// 标题旁的携带重量上限文本，同时标出两个数字共同使用的千克单位。
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> MaxWeights;

	// 当前标题栏读数所属的 ASC。换背包或关界面时通过它移除旧监听。
	TWeakObjectPtr<UAbilitySystemComponent> CarryWeightSource;
	UPROPERTY(Transient)
	FAOInventoryDisplayContext DisplayContext;

	FDelegateHandle RefreshInventoryBoxDelegateHandle;
};
