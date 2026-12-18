// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "AegisOdyssey/Interaction/InteractableTarget.h"
#include "AegisOdyssey/Interaction/InteractionOption.h"
#include "AegisOdyssey/Interaction/PickUpable.h"
#include "AOInventoryItemInstance.generated.h"

class UAOInventoryItemDefinition;
class AActor;
class APawn;
struct FAOInventoryEntry;

// A selected slot may hold an item continuously or run an action on explicit input.
UENUM(BlueprintType)
enum class EAOQuickBarUse : uint8
{
	None,
	Held,
	OnSelect
};

// 库存中的运行时物品，随网络复制其定义和持有者。同一实例可由多个槽引用，各槽独立计数。
// 快捷栏在拿起、放下时通知实例。从库存使用物品时，默认交给消耗品片段，装备实例可以重写使用行为。
UCLASS(BlueprintType, Blueprintable)
class AEGISODYSSEY_API UAOInventoryItemInstance : public UObject
{
	GENERATED_BODY()

public:
	UAOInventoryItemInstance(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	virtual void SetItemDef(TSubclassOf<UAOInventoryItemDefinition> InDef);
	UAOInventoryItemDefinition* GetItemCDO() const;
	void SetRuntimeOwnerActor(AActor* InRuntimeOwnerActor);
	AActor* GetRuntimeOwnerActor() const;

	friend struct FAOInventoryList;

public:
	virtual void GetLifetimeReplicatedProps(TArray<class FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(Replicated)
	TSubclassOf<UAOInventoryItemDefinition> ItemDef;

	UPROPERTY(BlueprintReadOnly, Replicated)
	TObjectPtr<UAOInventoryItemDefinition> ItemCDO;

	UPROPERTY(BlueprintReadOnly, Replicated)
	TObjectPtr<AActor> RuntimeOwnerActor = nullptr;

	// 手持用途是否仅随当前选择生效。背包直接拿起的普通装备保留手持，选址类用途在另选快捷格时退出。
	virtual bool IsHeldUseBoundToSelection() const { return false; }
	EAOQuickBarUse GetQuickBarUse() const { return QuickBarUse; }
	virtual void BeginHeldUse(APawn* UserPawn) { OnHeld(UserPawn); }
	virtual void EndHeldUse(APawn* UserPawn) { OnReleased(UserPawn); }
	virtual bool CanUseFromInventory(const FAOInventoryEntry& InventoryEntry, APawn* UserPawn) const;
	// 返回这次使用是否成功。OutConsumeCount 是调用方还需扣除的份数，已随容器返还一起结算时为零。
	virtual bool TryUseFromInventory(FAOInventoryEntry& InventoryEntry, APawn* UserPawn, int32& OutConsumeCount);
	virtual bool IsSupportedForNetworking() const override { return true; }

protected:
	UPROPERTY(EditDefaultsOnly, Category = "Inventory|Use")
	EAOQuickBarUse QuickBarUse = EAOQuickBarUse::None;

	// Called on the authority and on peers when their replicated held item changes.
	UFUNCTION(BlueprintImplementableEvent, Category = "Inventory|Use")
	void OnHeld(APawn* UserPawn);

	UFUNCTION(BlueprintImplementableEvent, Category = "Inventory|Use")
	void OnReleased(APawn* UserPawn);

	bool CanUseConsumableFromInventory() const;
};

