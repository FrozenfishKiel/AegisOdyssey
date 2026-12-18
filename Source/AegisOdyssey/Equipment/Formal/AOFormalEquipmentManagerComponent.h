#pragma once

#include "CoreMinimal.h"
#include "AegisOdyssey/AbilitySystem/AOAbilitySet.h"
#include "AegisOdyssey/Inventory/AOInventoryManagerComponent.h"
#include "AegisOdyssey/Equipment/Formal/AOFormalEquipmentTypes.h"
#include "Components/GameFrameworkInitStateInterface.h"
#include "AOFormalEquipmentManagerComponent.generated.h"

class UAOInventoryItemInstance;
class UAOInventoryComponent;
struct FAOInventoryEntry;
class UAOFormalEquipmentInstance;
class UAOFormalEquipmentSlotInventoryComponent;
class UAOAbilitySystem;

USTRUCT(BlueprintType)
struct FAOFormalEquipmentSlotEntry
{
	GENERATED_BODY()

public:
	FAOFormalEquipmentSlotEntry() = default;

	FAOFormalEquipmentSlotEntry(const EAOFormalEquipmentSlotType InSlotType, const int32 InSlotIndex)
		: SlotType(InSlotType), SlotIndex(InSlotIndex)
	{
	}

	UPROPERTY(BlueprintReadOnly, Category = "FormalEquipment")
	EAOFormalEquipmentSlotType SlotType = EAOFormalEquipmentSlotType::None;

	UPROPERTY(BlueprintReadOnly, Category = "FormalEquipment")
	int32 SlotIndex = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category = "FormalEquipment")
	TObjectPtr<UAOFormalEquipmentInstance> EquippedInstance = nullptr;

	UPROPERTY()
	FAOAbilitySet_GrantedHandles GrantedHandles;

	void ResetRuntimeState()
	{
		EquippedInstance = nullptr;
		GrantedHandles = FAOAbilitySet_GrantedHandles();
	}
};

UCLASS(Blueprintable, meta = (BlueprintSpawnableComponent))
class AEGISODYSSEY_API UAOFormalEquipmentManagerComponent : public UAOInventoryManagerComponent, public IGameFrameworkInitStateInterface
{
	GENERATED_BODY()

public:
	// 正式穿戴功能的初始化标识。装备槽库存据此等待管理器就绪，再同步穿戴实例、能力和外观。
	static const FName NAME_ActorFeatureName;

	UAOFormalEquipmentManagerComponent(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	virtual FName GetFeatureName() const override { return NAME_ActorFeatureName; }

	static UAOFormalEquipmentManagerComponent* FindFormalEquipmentManagerComponent(const AActor* Actor)
	{
		return Actor ? Actor->FindComponentByClass<UAOFormalEquipmentManagerComponent>() : nullptr;
	}

	bool EquipInMatchingSlot(UAOFormalEquipmentInstance& Item);

	UFUNCTION(BlueprintPure, Category = "FormalEquipment")
	bool IsValidFormalSlotIndex(int32 SlotIndex) const;

	UFUNCTION(BlueprintPure, Category = "FormalEquipment")
	EAOFormalEquipmentSlotType GetFormalSlotTypeByIndex(int32 SlotIndex) const;

	UFUNCTION(BlueprintPure, Category = "FormalEquipment")
	bool CanAcceptInventoryItemForFormalSlot(const UAOInventoryItemInstance* InventoryItemInstance, int32 SlotIndex) const;

	// 对外的正式装备请求入口。
	// 客户端可以调用它，组件内部会在本地校验后决定直接执行还是走服务端 RPC。
	bool RequestEquipInventoryItemToSlot(UAOInventoryItemInstance* InventoryItemInstance, int32 SlotIndex);

	// 真正执行一次“把库存实例装备进正式槽”。
	// 这里最终仍然复用统一库存交换主链，而不是自己手写一套装备迁移。
	bool EquipInventoryItemToSlot(UAOInventoryItemInstance* InventoryItemInstance, int32 SlotIndex);

	// 对外的正式装备卸下请求入口。
	// 这条链主要服务正式装备栏自己的右键菜单等表现层交互。
	bool RequestUnequipFormalSlot(int32 SlotIndex);
	bool UnequipFormalSlot(int32 SlotIndex);

	/** 按已提交的库存快照更新穿戴实例、装备实体和能力授予。重复通知不重建外观。 */
	void SyncFormalEquipmentFromInventoryProjection(const TArray<FAOInventoryEntry>& Slots);

	const TArray<FAOFormalEquipmentSlotEntry>& GetFormalEquipmentSlots() const { return FormalEquipmentSlots; }

protected:
	virtual void BeginPlay() override;
	/** 角色退出时释放仍在身上的装备及其授予，不向背包发起交换。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnRegister() override;
	virtual void GetLifetimeReplicatedProps(TArray<class FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void OnActorInitStateChanged(const FActorInitStateChangedParams& Params) override;
	virtual void HandleChangeInitState(UGameFrameworkComponentManager* Manager, FGameplayTag CurrentState, FGameplayTag DesiredState) override;
	virtual void CheckDefaultInitialization() override;

	UFUNCTION(Server, Reliable)
	void ServerRequestEquipInventoryItemToSlot(UAOInventoryItemInstance* InventoryItemInstance, int32 SlotIndex);

	UFUNCTION(Server, Reliable)
	void ServerRequestUnequipFormalSlot(int32 SlotIndex);

private:
	void InitializeFormalSlots();
	UAOAbilitySystem* GetAbilitySystemComponent() const;
	/** 结束该槽的穿戴，收回该件的能力和场景实体，清空本次穿戴记录。 */
	void ReleaseSlot(FAOFormalEquipmentSlotEntry& SlotEntry);
	const UAOFormalEquipmentInstance* ResolveFormalEquipmentInstance(const UAOInventoryItemInstance* InventoryItemInstance) const;
	UAOInventoryComponent* FindOwningInventoryContainingItem(const UAOInventoryItemInstance* InventoryItemInstance) const;

	/** 角色当前的穿戴状态。服务端在库存交换后写入，客户端读取复制结果，外观由装备实例持有。 */
	UPROPERTY(Replicated)
	TArray<FAOFormalEquipmentSlotEntry> FormalEquipmentSlots;
};
