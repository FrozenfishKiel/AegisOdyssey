// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "InventoryInterface.h"
#include "Components/GameFrameworkComponent.h"
#include "AegisOdyssey/Inventory/AOInventoryAcquisitionMessage.h"
#include "AegisOdyssey/Inventory/AOInventoryStatics.h"
#include "Net/Serialization/FastArraySerializer.h"
#include "AOInventoryComponent.generated.h"

class UAOInventoryItemDefinition;
class UAOInventoryItemInstance;
class UAOInventoryComponent;
class UAOEquipmentInstance;
class UAbilitySystemComponent;
class APawn;
class UMVVM_InventoryMenu;
class UMVVM_InventoryItemContextMenu;
struct FAOInventoryList;
struct FAOItemCatalogRow;

// 玩家确认丢弃的一整格。跨网络只携带预期值，实际发到场景的内容始终取自服务端槽位。
USTRUCT(BlueprintType)
struct FAOInventoryDropSlot
{
	GENERATED_BODY()

	// 本次来源库存内的格号。界面按显示顺序记录，服务器用它区分共用同一实例的多堆物品。
	UPROPERTY(BlueprintReadWrite)
	int32 Index = INDEX_NONE;

	// 打开菜单时这格的物品。服务器核对身份，防止迟到请求误丢换入的另一件。
	UPROPERTY(BlueprintReadWrite)
	TObjectPtr<UAOInventoryItemInstance> Instance = nullptr;

	// 当时选中的整堆数量。期间有过合堆或扣料导致数量不符时，服务器拒绝整批。
	UPROPERTY(BlueprintReadWrite)
	int32 Count = 0;
};

// 一个槽位的库存事实。所在容器负责写入，复制和库存观察者据此得知该格装了什么、有多少份。
USTRUCT(BlueprintType)
struct FAOInventoryEntry : public FFastArraySerializerItem
{
	GENERATED_BODY()

	FAOInventoryEntry() {}
	FAOInventoryEntry(UAOInventoryComponent* InInventoryComponentPtr)
		: SlotOwnerComponent(InInventoryComponentPtr)
	{
	}

	bool operator==(const FAOInventoryEntry& Other) const
	{
		return Instance == Other.Instance;
	}

	bool operator==(const UAOInventoryItemInstance* InInstance) const
	{
		if (SlotOwnerComponent == nullptr || InInstance == nullptr)
		{
			return false;
		}

		return Instance == InInstance;
	}

	bool operator!=(const UAOInventoryItemInstance* InInstance) const
	{
		return !(*this == InInstance);
	}

	void operator=(const FAOInventoryEntry& Other)
	{
		if (this != &Other)
		{
			Instance = Other.Instance;
			StackCount = Other.StackCount;
			SlotOwnerComponent = Other.SlotOwnerComponent;
		}
	}

public:
	friend FAOInventoryList;
	friend UAOInventoryComponent;

	// 当前堆还能接收多少份指定定义的物品；空格、身份不符或不能堆叠时为零。
	int32 GetFreeStackSpaceFor(const UAOInventoryItemDefinition* Incoming) const;

	UPROPERTY(BlueprintReadOnly)
	TObjectPtr<UAOInventoryItemInstance> Instance = nullptr;

	UPROPERTY(BlueprintReadOnly)
	int32 StackCount = 0;

	UPROPERTY()
	int32 LastObservedCount = 0;

	UPROPERTY(BlueprintReadOnly)
	TObjectPtr<UAOInventoryComponent> SlotOwnerComponent = nullptr;
};

USTRUCT(BlueprintType)
struct FAOInventoryList : public FFastArraySerializer
{
	GENERATED_BODY()

	FAOInventoryList() {}
	FAOInventoryList(UAOInventoryComponent* InInventoryItemDefinitionPtr)
		: OwnerComponent(InInventoryItemDefinitionPtr)
	{
	}
	~FAOInventoryList() {}

	TArray<UAOInventoryItemInstance*> GetAllItems() const;

private:
	friend UAOInventoryComponent;

public:
	void PreReplicatedRemove(const TArrayView<int32> RemovedIndices, int32 FinalSize);
	void PostReplicatedAdd(const TArrayView<int32> AddedIndices, int32 FinalSize);
	void PostReplicatedChange(const TArrayView<int32> ChangedIndices, int32 FinalSize);

	bool NetDeltaSerialize(FNetDeltaSerializeInfo& DeltaParms)
	{
		return FFastArraySerializer::FastArrayDeltaSerialize<FAOInventoryEntry, FAOInventoryList>(Entries, DeltaParms, *this);
	}

	UPROPERTY()
	TArray<FAOInventoryEntry> Entries;

	UPROPERTY(NotReplicated)
	TObjectPtr<UAOInventoryComponent> OwnerComponent = nullptr;
};

template<>
struct TStructOpsTypeTraits<FAOInventoryList> : public TStructOpsTypeTraitsBase2<FAOInventoryList>
{
	enum { WithNetDeltaSerializer = true };
};

// 持有单个容器的槽位，负责权威端入库、扣量、交换、复制与变更通知。
// 按使用请求定位源格。需要手持时交给快捷栏，其余操作由物品实例处理，库存只扣除实例报告的待扣数量。
UCLASS(Abstract)
class AEGISODYSSEY_API UAOInventoryComponent : public UGameFrameworkComponent, public IInventoryInterface
{
	GENERATED_BODY()
	friend class FAOInventoryChange;

public:
	DECLARE_MULTICAST_DELEGATE(FOnInventoryObservedChanged);

	UAOInventoryComponent(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	virtual void InitializeComponent() override;
	virtual void BeginPlay() override;

	// 按定义入库，制造回滚也用此入口归还材料。回写剩余件数和是否全部入库。
	// 返回第一个新入格的实例，全部并入旧堆时也会返回空。
	UAOInventoryItemInstance* AddEntry(TSubclassOf<UAOInventoryItemInstance> ItemClass,
		TSubclassOf<UAOInventoryItemDefinition> ItemDefClass, int32& ItemStackCount, bool& bCheck);
	// 提交已通过准入的实例条目，返回实际处理后的剩余件数与整批成功状态。
	void AddEntry(UAOInventoryItemInstance* Instance, int32& InCount, bool& bCheck);
	// 查找可容纳该物品的格子。已占用格需要满足和提交相同的堆叠身份条件。
	int32 FindAvaliableSlot(UAOInventoryItemInstance* Instance, int32 Count) const;

	virtual void InitializeOrRefreshInventorySlots();
	virtual void InitializeParams();
	// 移除容器中的这个物品实例，并通知依赖库存内容的观察方。
	void RemoveEntry(UAOInventoryItemInstance* ItemInstance);

	UFUNCTION(BlueprintCallable, Category = Inventory, BlueprintPure = false)
	inline TArray<UAOInventoryItemInstance*> GetAllItems() const;

	UFUNCTION(BlueprintCallable, Category = Inventory, BlueprintPure = false)
	inline TArray<FAOInventoryEntry> GetAllLists() const;

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = Inventory)
	// 按负重与堆叠规则接收实例。跨持有者时保留独立副本，纯并堆只增加已有格的数量。
	virtual void AddItemInstance(UAOInventoryItemInstance* ItemInstance, int32& InCount, bool& bCheck);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = Inventory)
	// 从定义增加整批物品时应用角色负重限制，蓝图调用同样受限。
	virtual void AddItemDefinition(TSubclassOf<UAOInventoryItemInstance> ItemClass,
		TSubclassOf<UAOInventoryItemDefinition> ItemDefClass, int32& StackCount, bool& bCheck);

	// 同时预检重量和槽位，整批可存时才允许进入定义批次写入。
	bool CanFullyAcceptItemDefinitions(const TArray<FAOItemCatalogRow>& ItemRows, const TArray<int32>& ItemCounts) const;
	bool TryAddItemDefinitionsBatch(const TArray<FAOItemCatalogRow>& ItemRows, const TArray<int32>& ItemCounts);

	// 判断能否整批接收，可选结果标明是否已有空间却会超重，供拾取提示区分原因。
	bool CanFullyAcceptInventoryBatch(const FAOInventoryReceiveBatch& ReceiveBatch, bool* bOutOverweight = nullptr) const;
	// 权威端重新预检后接收整个批次，供拾取、采集和制造共用。
	bool TryAddInventoryBatch(const FAOInventoryReceiveBatch& ReceiveBatch);
	bool CanReceiveUnifiedInventoryIntake() const { return bAllowUnifiedInventoryIntake; }
	int32 GetUnifiedInventoryIntakePriority() const { return UnifiedInventoryIntakePriority; }

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = Inventory)
	void RemoveItemInstance(UAOInventoryItemInstance* ItemInstance);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = Inventory)
	// 清空指定槽并广播变化，角色依赖一次提交后的内容刷新总重。
	void RemoveItemInstanceFromIndex(int32 TargetIndex);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = Inventory)
	// 从权威库存的指定格扣除整批数量，数量不足时保留原堆。
	bool ConsumeItemAtSlot(int32 SlotIndex, int32 ConsumeCount);

	UFUNCTION(BlueprintPure, Category = Inventory)
	bool IsValidInventorySlotIndex(int32 SlotIndex) const;

	UFUNCTION(BlueprintPure, Category = Inventory)
	bool HasItemAtSlot(int32 SlotIndex) const;

	UFUNCTION(BlueprintPure, Category = Inventory)
	int32 FindInventorySlotIndexFromInstance(const UAOInventoryItemInstance* ItemInstance) const;

	// 统计角色背包和快捷栏的实际槽位重量，供服务端提交检查与 GAS 当前负重同步共用。
	static int64 GetCarriedWeightGrams(const AActor* Carrier);

	int32 GetInventorySlotCount() const;
	const FAOInventoryEntry* GetInventoryEntryAtSlot(int32 SlotIndex) const;
	bool CanUseItemAtSlot(int32 SlotIndex, APawn* UserPawn = nullptr) const;

	// 默认开放本人的库存和当前会话授权的外部库存，与负重无关。需要禁用丢弃的子类可直接返回 false。
	virtual bool CanDropFrom(const APawn* User) const;

	// 请求把本库存的若干整格一起扔出。任一格失效或场景无法接收时，整批保留在原处。
	UFUNCTION(Server, Reliable, BlueprintCallable, Category = Inventory)
	void ServerDropItems(const TArray<FAOInventoryDropSlot>& Slots);

	// 服务端统一复查操作者和源格，再扔出整批。任一检查或生成失败时保留所有原格。
	void DropItemsOnAuthority(APawn* User, const TArray<FAOInventoryDropSlot>& Slots);

	// 给接收者复制一堆物品的实例与运行时定义，来源销毁后新物品仍归接收者独立持有。
	static UAOInventoryItemInstance* CopyStackToOwner(const FAOInventoryEntry& Source, AActor& Recipient);

	// 取出或创建当前库存组件持有的右键菜单主 ViewModel。
	// InventoryComponent 在这条链路里只负责“存一份对象”，不再负责推断宿主或来源。
	// 外部谁要消费这份 ViewModel，就自己先拿到目标 InventoryComponent，再从它这里取。
	UMVVM_InventoryItemContextMenu* GetOrCreateContextMenuViewModel();

	// 使用指定格里的物品。客户端返回 true 表示已发出请求，权威端的返回值表示这次持用或消耗是否成功。
	UFUNCTION(BlueprintCallable, Category = Inventory)
	bool TryUseItemAtSlot(int32 SlotIndex, APawn* UserPawn = nullptr);

	UFUNCTION(BlueprintCallable, Server, Reliable)
	// 接收拖拽交换请求，服务端用实时槽位与容量决定是否提交。
	void WhenItemExchange(UAOInventoryComponent* DropInventory, int32 DraggedSlotIndex, int32 DropSlotIndex);

	// 检查拖出格仍有物品且两侧槽位允许操作，供界面预检与服务端提交共同使用。
	static bool CanExecuteExchangeRequest(UAOInventoryComponent* DraggedInventory, int32 DraggedSlotIndex,
		UAOInventoryComponent* DropInventory, int32 DropSlotIndex);
	// 服务端交换入口向会话返回真实提交结果，包括超重拒绝。
	static bool ExecuteExchangeRequestOnAuthority(UAOInventoryComponent* DraggedInventory, int32 DraggedSlotIndex,
		UAOInventoryComponent* DropInventory, int32 DropSlotIndex);
	static bool ExecuteExchangeRequest(UAOInventoryComponent* DraggedInventory, int32 DraggedSlotIndex,
		UAOInventoryComponent* DropInventory, int32 DropSlotIndex);

	FAOInventoryEntry FindInventoryEntryFromInstance(UAOInventoryItemInstance* ItemInstance) const;
	virtual UAOInventoryComponent* GetInventoryComponent() override { return this; }
	virtual inline TArray<FAOInventoryEntry> GetInventoryContainer() const { return InventoryList.Entries; }

public:
	virtual bool ReplicateSubobjects(class UActorChannel* Channel, class FOutBunch* Bunch, FReplicationFlags* RepFlags) override;
	virtual void ReadyForReplication() override;

protected:
	virtual void GetLifetimeReplicatedProps(TArray<class FLifetimeProperty>& OutLifetimeProps) const override;

public:
	virtual void BroadCastInventoryRemoveOnClient(const TArrayView<int32> RemovedIndices, int32 FinalSize) {}
	virtual void BroadCastInventoryAddOnClient(const TArrayView<int32> AddIndices, int32 FinalSize, const TArray<FAOInventoryEntry>& TargetList) {}
	virtual void BroadCastInventoryChangeOnClient(const TArrayView<int32> ChangedIndices, int32 FinalSize) {}
	virtual void BroadCastInventoryChange(int32 ChangedIndex = 0);
	virtual bool CanAcceptInventoryEntryAtSlot(const FAOInventoryEntry& IncomingEntry, int32 TargetSlotIndex) const { return IsValidInventorySlotIndex(TargetSlotIndex); }

	FOnInventoryObservedChanged OnInventoryObservedChanged;

protected:
	virtual void RefreshSlotUseAfterCommit();
	void ValidateHeldSlot() const;

	struct FSimulatedInventorySlot
	{
		const UAOInventoryItemDefinition* ItemDefinition = nullptr;
		int32 StackCount = 0;
	};

	// 在同一份槽位快照上计划整批堆叠，再核对负重。调用者可读取预计格子和是否仅被负重挡住。
	bool PlanInventoryBatch(const FAOInventoryReceiveBatch& ReceiveBatch, TArray<FSimulatedInventorySlot>& SimulatedSlots,
		bool* bOutOverweight = nullptr) const;

	// 按 Definition 解析最终应生成的 Instance 类，并创建真正要入库的物品实例。
	UAOInventoryItemInstance* CreateInventoryItemInstance(TSubclassOf<UAOInventoryItemInstance> ItemClass,
		TSubclassOf<UAOInventoryItemDefinition> ItemDefClass);

	// 在“模拟库存槽位”里尝试放入一批同类物品。
	// 这里只做容量预演，不会修改正式库存。
	// 在预检中模拟一个槽位承接的数量，已占用槽沿用实际提交的堆叠身份条件。
	bool SimulateAddItemDefinition(FSimulatedInventorySlot& SimulatedSlot, const UAOInventoryItemDefinition& ItemDefinition,
		int32& InOutRemainingCount) const;
	// 用整批输入预演一次“如果现在入库，最终能不能全部放下”。
	// 成功时，SimulatedSlots 会变成预演后的库存快照。
	// 模拟批次提交后的槽位状态，为重量预检和后续实例预检保留一致的条目视图。
	bool SimulateAddItemDefinitionBatch(const TArray<FAOItemCatalogRow>& ItemRows, const TArray<int32>& ItemCounts,
		TArray<FSimulatedInventorySlot>& SimulatedSlots) const;
	// 负重只约束背包和快捷栏的增重。其他容器及减重操作沿用各自的准入规则。
	bool CanIncreaseCarriedWeight(int64 WeightChangeGrams) const;
	// 比较同一角色变动前后的总重。减重总能通过，增重时读取角色实际容量。
	static bool CanCarryWeightAfterChange(AActor* Carrier, int64 BeforeGrams, int64 AfterGrams);
	// 服务端把可并堆的物品叠到落点并将余量留在拖出格，其他物品按槽位规则交换。返回本次是否实际提交。
	bool TryCommitItemExchange(UAOInventoryComponent* DropInventory, int32 DraggedSlotIndex, int32 DropSlotIndex);

	int32 GetMaxStackCountForDefinition(const UAOInventoryItemDefinition& ItemDefinition) const;

	// 某个槽位被清空后，要确认这个实例有没有被别的槽位继续共用。
	// 只有完全没有其他引用时，才把它从复制子对象列表里移除。
	bool IsItemInstanceReferencedByOtherSlots(const UAOInventoryItemInstance* ItemInstance, int32 IgnoredSlotIndex) const;
	// 库存移出最后一个引用时撤销复制登记，接收方就绪时登记新实例。
	void UpdateReplicatedItemRegistration(UAOInventoryItemInstance* ItemInstance, UAOInventoryComponent* PreviousOwnerComponent,
		UAOInventoryComponent* NewOwnerComponent);

	void DispatchInventoryAcquisitionMessages(const TArray<FAOInventoryAcquisitionMessage>& Messages);
	void BuildInventoryAcquisitionMessagesFromReceiveBatch(const FAOInventoryReceiveBatch& ReceiveBatch, TArray<FAOInventoryAcquisitionMessage>& OutMessages) const;
	void BuildInventoryAcquisitionMessagesFromItemRows(const TArray<FAOItemCatalogRow>& ItemRows, const TArray<int32>& ItemCounts, TArray<FAOInventoryAcquisitionMessage>& OutMessages) const;
	void BroadcastInventoryAcquisitionMessagesLocally(const TArray<FAOInventoryAcquisitionMessage>& Messages) const;

	UFUNCTION(Client, Reliable)
	void ClientBroadcastInventoryAcquisitionMessages(const TArray<FAOInventoryAcquisitionMessage>& Messages);

	// 在权威库存上处理远端的使用请求。编辑器脚本把 RPC 留在客户端时直接结束，避免再次发送同一请求。
	UFUNCTION(Server, Reliable)
	void ServerTryUseItemAtSlot(int32 SlotIndex, APawn* UserPawn);

	UPROPERTY(Replicated)
	FAOInventoryList InventoryList;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "InventoryConfig")
	int32 NumSlots = 0;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "InventoryConfig")
	bool bAllowUnifiedInventoryIntake = true;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "InventoryConfig")
	int32 UnifiedInventoryIntakePriority = 0;

	// 当前 InventoryComponent 持有的右键菜单主 ViewModel。
	// 这份对象的作用域和生命周期直接跟着组件走，不再经过额外的宿主解析逻辑。
	UPROPERTY(Transient)
	TObjectPtr<UMVVM_InventoryItemContextMenu> ContextMenuViewModel = nullptr;
};
