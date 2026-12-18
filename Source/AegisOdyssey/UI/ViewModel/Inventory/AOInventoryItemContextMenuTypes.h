#pragma once

#include "CoreMinimal.h"
#include "AegisOdyssey/Inventory/AOInventoryComponent.h"
#include "AOInventoryItemContextMenuTypes.generated.h"

UENUM(BlueprintType)
enum class EAOInventoryItemActionType : uint8
{
	Use,
	Unequip,
	CraftOne,
	CraftTen,
	CraftAll,
	Close,
	// 仅对打开菜单时选中的来源格整堆执行，保留已有蓝图动作的枚举序号。
	Drop,
};

USTRUCT(BlueprintType)
struct FAOInventoryItemContextAction
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "AO|Inventory")
	EAOInventoryItemActionType ActionType = EAOInventoryItemActionType::Close;

	UPROPERTY(BlueprintReadOnly, Category = "AO|Inventory")
	FText Label;

	UPROPERTY(BlueprintReadOnly, Category = "AO|Inventory")
	bool bEnabled = true;

	UPROPERTY(BlueprintReadOnly, Category = "AO|Inventory")
	bool bCloseMenuAfterExecute = true;

	UPROPERTY(BlueprintReadOnly, Category = "AO|Inventory")
	int32 SortOrder = 0;

	// 丢弃按钮对应的整格快照。打开菜单时由库存格填写，点击后交给来源库存复核，其他动作保持为空。
	UPROPERTY(Transient)
	TArray<FAOInventoryDropSlot> DropSlots;
};
