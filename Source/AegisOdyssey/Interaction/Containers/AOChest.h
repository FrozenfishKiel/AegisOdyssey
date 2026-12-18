// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "AegisOdyssey/Building/AOPlaceableBuilding.h"
#include "AegisOdyssey/Inventory/InventoryInterface.h"
#include "AegisOdyssey/Inventory/AOInventoryStatics.h"
#include "AOChest.generated.h"

class APawn;
class UAOContainerInventoryComponent;
class UAOInventoryComponent;
class UBoxComponent;
class UStaticMeshComponent;

// 储物建筑。开箱使用容器会话，移除与其他建筑共享返还规则和库存落袋流程。
UCLASS(Blueprintable, BlueprintType)
class AEGISODYSSEY_API AAOChest : public AAOPlaceableBuilding, public IInventoryInterface
{
	GENERATED_BODY()

public:
	// 建立箱子的碰撞、外观和库存，并允许网络客户端接收箱内物品。
	AAOChest();

	// 容器面板沿用交互列表中的场景名称，未命名的箱子使用建筑物品名。
	virtual FText GetContainerTitle() const override;

	// 先提供库存操作，再由建筑提供当前角色可见的移除操作。
	virtual void GatherInteractionOptions(FInteractionOptionBuilder& OptionBuilder) override;
	// 分别复核建筑移除资格和库存查看资格。
	virtual bool CanExecuteInteraction(const FGameplayTag& InteractionEventTag, const FGameplayEventData& EventData) const override;
	// 将移除交给建筑结算，打开交给当前箱子的容器会话。
	virtual bool ExecuteInteraction(const FGameplayTag& InteractionEventTag, const FGameplayEventData& EventData) override;
	virtual UAOInventoryComponent* GetInventoryComponent() override;

	bool CanInventoryAccessChest(const UAOInventoryComponent* InventoryComponent) const;
	// 检查外部库存的持有者是否仍通过容器会话访问本箱。
	bool IsInventoryOwnedByActiveSessionParticipant(const UAOInventoryComponent* InventoryComponent) const;

	bool TransferChestSlotToInventorySlot(UAOInventoryComponent* ExternalInventory, int32 ChestSlotIndex, int32 ExternalSlotIndex);
	bool TransferInventorySlotToChestSlot(UAOInventoryComponent* ExternalInventory, int32 ExternalSlotIndex, int32 ChestSlotIndex);
	bool TransferChestSlotToInventoryComponent(UAOInventoryComponent* TargetInventoryComponent, int32 ChestSlotIndex, int32 TargetSlotIndex);

	// 历史兼容壳：仍然保留“交互者默认接收入包”的蓝图入口。
	UFUNCTION(BlueprintCallable, Category = "AO|Chest")
	bool TransferItemToInteractorInventory(APawn* InteractingPawn, int32 ChestSlotIndex, int32 TargetSlotIndex);

	UFUNCTION(BlueprintPure, Category = "AO|Chest")
	UAOContainerInventoryComponent* GetChestInventoryComponent() const { return ChestInventory; }

protected:
	// 在箱子进入游戏时把配置的起始物资交给本箱库存。随后玩家打开的是同一份库存。
	virtual void BeginPlay() override;
	// 为打开、回收和拆除提供一致的实例名称与建筑图标。
	virtual void DescribeBuilding(FInteractionOption& Option) const override;
	// 确认移除时关闭仍在查看本箱的会话。
	virtual void OnBuildingRemoved() override;

	// 蓝图保存的交互盒引用，指向建筑根组件，保留已放置箱子的查询范围。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "AO|Chest")
	TObjectPtr<UBoxComponent> InteractionBounds = nullptr;

	// 蓝图保留的原模型引用，与建筑选址使用同一个网格组件。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "AO|Chest")
	TObjectPtr<UStaticMeshComponent> ChestMesh = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "AO|Chest")
	TObjectPtr<UAOContainerInventoryComponent> ChestInventory = nullptr;

	// 本箱生成时待投放的物品清单，由关卡或箱子蓝图指定。服务端消费本实例的清单一次，剩余数量由槽位记录。
	UPROPERTY(EditAnywhere, Category = "AO|Chest", meta = (TitleProperty = "ItemDefinitionClass"))
	TArray<FAOInventoryDefinitionEntry> InitialContents;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AO|Interaction")
	TArray<FInteractionOption> InteractionOptions;
};
