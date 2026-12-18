// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "AegisOdyssey/Inventory/AOInventoryIteminstance.h"
#include "AegisOdyssey/Inventory/AOInventoryItemDefinition.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "AOInventoryStatics.generated.h"

class UAOInventoryComponent;

USTRUCT(BlueprintType)
struct FAOInventoryDefinitionEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory")
	int32 Count = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory")
	TSubclassOf<UAOInventoryItemDefinition> ItemDefinitionClass = nullptr;

	// 可选的实例类覆盖项。
	// 留空时，库存接收链路会回到 ItemDefinition::PreferredInstanceType。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory")
	TSubclassOf<UAOInventoryItemInstance> ItemInstanceClass = nullptr;
};

USTRUCT(BlueprintType)
struct FAOInventoryInstanceEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory")
	int32 Count = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory")
	TObjectPtr<UAOInventoryItemInstance> ItemInstance = nullptr;
};

USTRUCT(BlueprintType)
struct FAOInventoryReceiveBatch
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory")
	TArray<FAOInventoryDefinitionEntry> DefinitionEntries;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory")
	TArray<FAOInventoryInstanceEntry> InstanceEntries;

	bool IsEmpty() const
	{
		return DefinitionEntries.IsEmpty() && InstanceEntries.IsEmpty();
	}
};

// 拾取、采集或制造发放一批物品时，预检和提交都先尝试目标 Actor 的快捷栏，再按优先级查找其余容器。
// 选中的一个库存组件接收整批物品，写入槽位并发布获得消息。单独枚举候选容器时按优先级排序。
UCLASS()
class AEGISODYSSEY_API UAOInventoryStatics : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	// 判断角色能否整批接收。失败时可查询是否有容器能放下整批、仅因超重而拒绝。
	static bool CanActorFullyAcceptInventoryBatch(const AActor* TargetActor, const FAOInventoryReceiveBatch& ReceiveBatch,
		bool* bOutOverweight = nullptr);

	// 统一库存接收入口：按库存组件顺序寻找第一个能完整接收整批物品的组件并正式入库。
	static bool TryAddInventoryBatchToActor(AActor* TargetActor, const FAOInventoryReceiveBatch& ReceiveBatch);

	// 收集对象当前暴露出的全部库存组件，并按统一入包优先级排序。
	static void AppendInventoryComponentsFromActor(const AActor* TargetActor, TArray<UAOInventoryComponent*>& OutInventoryComponents);

private:
	static UAOInventoryComponent* FindPreferredQuickBarInventoryComponent(const AActor* TargetActor, const TArray<UAOInventoryComponent*>& InventoryComponents);
	static void CollectInventoryComponentsFromActor(const AActor* TargetActor, TArray<UAOInventoryComponent*>& OutInventoryComponents);
};
