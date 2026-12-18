#pragma once

#include "AegisOdyssey/Inventory/AOInventoryItemDefinition.h"
#include "AegisOdyssey/Inventory/AOInventoryItemInstance.h"
#include "AOFragment_Building.generated.h"

class AAOPlaceableBuilding;

UCLASS()
class AEGISODYSSEY_API UAOFragment_Building : public UAOInventoryItemFragment
{
	GENERATED_BODY()
public:
	// 一份物品放下后生成的建筑类型。客户端读取其默认模型，服务器按自己的物品定义生成同类实体。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Building")
	TSubclassOf<AAOPlaceableBuilding> BuildingClass;
};

UCLASS()
class AEGISODYSSEY_API UAOBuildingItemInstance : public UAOInventoryItemInstance
{
	GENERATED_BODY()
public:
	// 建筑物品选中后进入持续手持，确认放置才消耗。
	UAOBuildingItemInstance();
	// 另选快捷格即退出建筑选址，包括从背包直接开始的预览。
	virtual bool IsHeldUseBoundToSelection() const override { return true; }
	// 在持有者本机开启选址。
	virtual void BeginHeldUse(APawn* UserPawn) override;
	// 在切走、移出或耗尽源格时收起预览并交还输入。
	virtual void EndHeldUse(APawn* UserPawn) override;
};
