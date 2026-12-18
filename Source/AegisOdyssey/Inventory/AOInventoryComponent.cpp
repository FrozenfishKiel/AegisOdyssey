// Fill out your copyright notice in the Description page of Project Settings.


#include "AOInventoryComponent.h"

#include "AOInventoryItemDefinition.h"
#include "AOInventoryChange.h"
#include "AegisOdyssey/AOLogChannels.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AegisOdyssey/AbilitySystem/Attributes/Core/AOSurvivalAttributeSet.h"
#include "AegisOdyssey/Equipment/AOQuickBarComponent.h"
#include "AOBackPackComponent.h"
#include "AOInventoryIteminstance.h"
#include "AOInventoryMessageSubsystem.h"
#include "AegisOdyssey/Items/AOItemCatalogTypes.h"
#include "AegisOdyssey/Items/AODroppedItem.h"
#include "AegisOdyssey/Interaction/AOInteractionSessionComponent.h"
#include "AegisOdyssey/UI/ViewModel/Inventory/MVVM_InventoryItemContextMenu.h"
#include "Engine/ActorChannel.h"
#include "Fragments/AOFragment_SetStats.h"
#include "GameFramework/Pawn.h"
#include "Net/UnrealNetwork.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AOInventoryComponent)

namespace AOInventoryComponentPrivate
{
	// 所有重量入口共享碎片上的克数。旧物品未补碎片时沿用碎片类型的正重量默认值。
	int64 GetItemWeightGrams(const UAOInventoryItemDefinition* Definition, int32 Count)
	{
		if (Definition == nullptr || Count <= 0)
		{
			return 0;
		}

		const UAOFragment_SetStats* Stats = Definition->FindFragmentByClass<UAOFragment_SetStats>();
		const int32 UnitWeight = (Stats != nullptr ? Stats : GetDefault<UAOFragment_SetStats>())->UnitWeightGrams;
		return static_cast<int64>(FMath::Clamp(UnitWeight, 1, 1000000)) * Count;
	}

	// 保留已有的名称堆叠口径，同时保证并堆前后的单重相同，避免物品随堆叠改变总重。
	bool HasSameStackIdentity(const UAOInventoryItemDefinition* Left, const UAOInventoryItemDefinition* Right)
	{
		return Left != nullptr && Right != nullptr && Left->DisplayName == Right->DisplayName &&
			GetItemWeightGrams(Left, 1) == GetItemWeightGrams(Right, 1);
	}

	// 空槽在交换预检和提交后都贡献零重量。
	int64 GetEntryWeightGrams(const FAOInventoryEntry& Entry)
	{
		return GetItemWeightGrams(Entry.Instance != nullptr ? Entry.Instance->GetItemCDO() : nullptr, Entry.StackCount);
	}

	// 首版只汇总参与携带重量的两种角色库存，其他容器仍可使用同一条交换链。
	bool CountsTowardCarriedWeight(const UAOInventoryComponent* Inventory)
	{
		return Inventory->IsA<UAOBackPackComponent>() || Inventory->IsA<UAOQuickBarComponent>();
	}

	bool ShouldForwardAcquisitionMessagesToOwningClient(const AActor* OwningActor)
	{
		if (OwningActor == nullptr || OwningActor->GetNetMode() == NM_Standalone)
		{
			return false;
		}

		if (const APawn* OwningPawn = Cast<APawn>(OwningActor))
		{
			if (OwningPawn->IsLocallyControlled())
			{
				return false;
			}
		}

		return true;
	}
}

int32 FAOInventoryEntry::GetFreeStackSpaceFor(const UAOInventoryItemDefinition* Incoming) const
{
	// 先比对两种物品的显示名称和单重，再按已有物品堆的叠放上限计算余量。
	const UAOInventoryItemDefinition* Existing = Instance ? Instance->GetItemCDO() : nullptr;
	if (!AOInventoryComponentPrivate::HasSameStackIdentity(Existing, Incoming))
	{
		return 0;
	}
	const UAOFragment_SetStats* Stats = Existing->FindFragmentByClass<UAOFragment_SetStats>();
	return Stats && Stats->CanStack ? FMath::Max(0, Stats->MaxStack - StackCount) : 0;
}

UAOInventoryComponent::UAOInventoryComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
	, InventoryList(this)
{
	SetIsReplicatedByDefault(true);
	bReplicateUsingRegisteredSubObjectList = true;
}

void UAOInventoryComponent::InitializeComponent()
{
	Super::InitializeComponent();
}

void UAOInventoryComponent::BeginPlay()
{
	Super::BeginPlay();
}

void UAOInventoryComponent::BroadCastInventoryChange(int32 ChangedIndex)
{
	if (HasAuthority())
	{
		RefreshSlotUseAfterCommit();
	}
	OnInventoryObservedChanged.Broadcast();
}

void UAOInventoryComponent::RefreshSlotUseAfterCommit()
{
	ValidateHeldSlot();
}

void UAOInventoryComponent::ValidateHeldSlot() const
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	if (UAOQuickBarComponent* Bar = Pawn ? Pawn->FindComponentByClass<UAOQuickBarComponent>() : nullptr)
	{
		Bar->ValidateHeldSlotFrom(*this);
	}
}

UMVVM_InventoryItemContextMenu* UAOInventoryComponent::GetOrCreateContextMenuViewModel()
{
	if (ContextMenuViewModel == nullptr)
	{
		// ViewModel 的 Outer 直接挂在当前库存组件上，
		// 这样生命周期、GC 和调试归属都跟着这一个明确来源走，不再额外做宿主解析或来源兜底。
		ContextMenuViewModel = NewObject<UMVVM_InventoryItemContextMenu>(this);
	}

	return ContextMenuViewModel;
}

UAOInventoryItemInstance* UAOInventoryComponent::CreateInventoryItemInstance(
	TSubclassOf<UAOInventoryItemInstance> ItemClass,
	TSubclassOf<UAOInventoryItemDefinition> ItemDefClass)
{
	if (ItemDefClass == nullptr)
	{
		return nullptr;
	}

	AActor* OwningActor = GetOwner();
	if (OwningActor == nullptr)
	{
		return nullptr;
	}

	const TSubclassOf<UAOInventoryItemInstance> ResolvedItemClass =
		UAOInventoryItemDefinition::ResolveItemInstanceClass(ItemDefClass, ItemClass);
	if (ResolvedItemClass == nullptr)
	{
		return nullptr;
	}

	UAOInventoryItemInstance* NewInstance = NewObject<UAOInventoryItemInstance>(OwningActor, ResolvedItemClass);
	if (NewInstance == nullptr)
	{
		return nullptr;
	}

	NewInstance->SetItemDef(ItemDefClass);
	NewInstance->SetRuntimeOwnerActor(OwningActor);
	return NewInstance;
}

void UAOInventoryComponent::UpdateReplicatedItemRegistration(
	UAOInventoryItemInstance* ItemInstance,
	UAOInventoryComponent* PreviousOwnerComponent,
	UAOInventoryComponent* NewOwnerComponent)
{
	// 实例由槽位所在组件复制，运行时定义由 Actor 复制。背包与快捷栏间换格时仍需保留同一个定义。
	if (ItemInstance == nullptr || PreviousOwnerComponent == NewOwnerComponent)
	{
		return;
	}

	if (PreviousOwnerComponent != nullptr && PreviousOwnerComponent->IsUsingRegisteredSubObjectList())
	{
		PreviousOwnerComponent->RemoveReplicatedSubObject(ItemInstance);
		// 调用方已确认原库存不再引用该实例。还要查同一 Actor 的其他库存，最后一格移出才能撤销定义登记。
		AActor* Owner = PreviousOwnerComponent->GetOwner();
		const TInlineComponentArray<UAOInventoryComponent*> Inventories(Owner);
		if (ItemInstance->ItemCDO && ItemInstance->ItemCDO->GetOuter() == Owner &&
			!Inventories.ContainsByPredicate([ItemInstance](const UAOInventoryComponent* Inventory)
			{
				return Inventory->IsItemInstanceReferencedByOtherSlots(ItemInstance, INDEX_NONE);
			}))
		{
			Owner->RemoveReplicatedSubObject(ItemInstance->ItemCDO);
		}
	}

	// 新库存尚未就绪时，由 ReadyForReplication 遍历已有槽位补登记。
	if (NewOwnerComponent != nullptr && NewOwnerComponent->IsUsingRegisteredSubObjectList() && NewOwnerComponent->IsReadyForReplication())
	{
		NewOwnerComponent->AddReplicatedSubObject(ItemInstance);
	}
}

namespace
{
	static void SyncInventoryItemRuntimeOwner(UAOInventoryItemInstance* ItemInstance, const UAOInventoryComponent* OwningInventoryComponent)
	{
		if (ItemInstance == nullptr)
		{
			return;
		}

		ItemInstance->SetRuntimeOwnerActor(
			OwningInventoryComponent != nullptr ? OwningInventoryComponent->GetOwner() : nullptr);
	}
}

void UAOInventoryComponent::WhenItemExchange_Implementation(
	UAOInventoryComponent* DropInventory,
	const int32 DraggedSlotIndex,
	const int32 DropSlotIndex)
{
	// 直接到达 RPC 的请求和服务端交互会话汇入同一条权威提交路径。
	TryCommitItemExchange(DropInventory, DraggedSlotIndex, DropSlotIndex);
}

bool UAOInventoryComponent::TryCommitItemExchange(
	UAOInventoryComponent* DropInventory, int32 DraggedSlotIndex, int32 DropSlotIndex)
{
	if (!HasAuthority() || !DropInventory || !DropInventory->HasAuthority() ||
		!CanExecuteExchangeRequest(this, DraggedSlotIndex, DropInventory, DropSlotIndex))
	{
		return false;
	}

	// 先在副本上计算两格的结果。容量或负重不允许时，实际槽位和复制状态都保持原样。
	FAOInventoryEntry& LiveDropEntry = DropInventory->InventoryList.Entries[DropSlotIndex];
	FAOInventoryEntry& LiveDraggedEntry = InventoryList.Entries[DraggedSlotIndex];
	FAOInventoryEntry DropEntry = LiveDropEntry;
	FAOInventoryEntry DraggedEntry = LiveDraggedEntry;
	UAOInventoryItemInstance* DraggedInstanceBefore = DraggedEntry.Instance;
	UAOInventoryItemInstance* DropInstanceBefore = DropEntry.Instance;

	bool bSwapEntries = true;
	if (DropEntry.Instance)
	{
		const UAOInventoryItemDefinition* DraggedDefinition = DraggedEntry.Instance->GetItemCDO();
		const UAOInventoryItemDefinition* DropDefinition = DropEntry.Instance->GetItemCDO();
		if (DraggedDefinition == nullptr || DropDefinition == nullptr)
		{
			return false;
		}

		const UAOFragment_SetStats* DraggedStats = DraggedDefinition->FindFragmentByClass<UAOFragment_SetStats>();
		const UAOFragment_SetStats* DropStats = DropDefinition->FindFragmentByClass<UAOFragment_SetStats>();
		const bool bCanStackTogether =
			DraggedStats != nullptr &&
			DropStats != nullptr &&
			DraggedStats->CanStack &&
			DropStats->CanStack &&
			AOInventoryComponentPrivate::HasSameStackIdentity(DraggedDefinition, DropDefinition);

		if (bCanStackTogether)
		{
			bSwapEntries = false;
			// 只向落点补数量，保留落点的实例。超出落点上限的部分留在拖出格。
			const int32 TransferCount = FMath::Min(DraggedEntry.StackCount, DropStats->MaxStack - DropEntry.StackCount);
			if (TransferCount <= 0)
			{
				return false;
			}

			DropEntry.StackCount += TransferCount;
			DraggedEntry.StackCount -= TransferCount;
			if (DraggedEntry.StackCount == 0)
			{
				DraggedEntry.Instance = nullptr;
			}
		}
	}
	if (bSwapEntries)
	{
		Swap(DraggedEntry, DropEntry);
	}

	using namespace AOInventoryComponentPrivate;
	const int64 DraggedDelta = GetEntryWeightGrams(DraggedEntry) - GetEntryWeightGrams(LiveDraggedEntry);
	const int64 DropDelta = GetEntryWeightGrams(DropEntry) - GetEntryWeightGrams(LiveDropEntry);
	// 同一角色的两个负重容器共用额度，按净变化判断。跨角色或取自世界容器时，各自核对增重。
	if (GetOwner() == DropInventory->GetOwner() && CountsTowardCarriedWeight(this) && CountsTowardCarriedWeight(DropInventory))
	{
		if (!CanIncreaseCarriedWeight(DraggedDelta + DropDelta))
		{
			return false;
		}
	}
	else if (!CanIncreaseCarriedWeight(DraggedDelta) || !DropInventory->CanIncreaseCarriedWeight(DropDelta))
	{
		return false;
	}

	// 两边都通过负重检查才移交。即使原容器只剩这一格，也可能在清空后销毁，接收者不能借用它名下的对象。
	if (bSwapEntries && GetOwner() != DropInventory->GetOwner())
	{
		DropEntry.Instance = CopyStackToOwner(LiveDraggedEntry, *DropInventory->GetOwner());
		DraggedEntry.Instance = CopyStackToOwner(LiveDropEntry, *GetOwner());
	}

	DraggedEntry.SlotOwnerComponent = this;
	DropEntry.SlotOwnerComponent = DropInventory;

	// 两个槽一起落定再发送通知，ASC 不会观察到只移除或只添加一侧的中间重量。
	LiveDraggedEntry = DraggedEntry;
	LiveDropEntry = DropEntry;
	// 同一库存的多堆可能共用一个实例。两格落定后才检查其余格，最后一处引用移出时才停止复制。
	auto RefreshSlotRegistration = [&](UAOInventoryComponent* Inventory, int32 SlotIndex, UAOInventoryItemInstance* Before)
	{
		UAOInventoryItemInstance* After = Inventory->InventoryList.Entries[SlotIndex].Instance;
		if (Before == After)
		{
			return;
		}
		if (Before && !Inventory->IsItemInstanceReferencedByOtherSlots(Before, SlotIndex))
		{
			UpdateReplicatedItemRegistration(Before, Inventory, nullptr);
		}
		// 同一库存内换格沿用原登记。跨容器时，新接收的实例由目标库存复制给观察者。
		if (After && this != DropInventory && !Inventory->IsItemInstanceReferencedByOtherSlots(After, SlotIndex))
		{
			UpdateReplicatedItemRegistration(After, nullptr, Inventory);
		}
	};
	RefreshSlotRegistration(this, DraggedSlotIndex, DraggedInstanceBefore);
	RefreshSlotRegistration(DropInventory, DropSlotIndex, DropInstanceBefore);

	// 用两端的新槽位复查持用状态，再通知背包、快捷栏和箱子界面。
	ValidateHeldSlot();
	if (DropInventory != this)
	{
		DropInventory->ValidateHeldSlot();
	}
	SyncInventoryItemRuntimeOwner(DraggedEntry.Instance, this);
	SyncInventoryItemRuntimeOwner(DropEntry.Instance, DropInventory);
	InventoryList.MarkItemDirty(LiveDraggedEntry);
	DropInventory->InventoryList.MarkItemDirty(LiveDropEntry);
	BroadCastInventoryChange(DraggedSlotIndex);
	DropInventory->BroadCastInventoryChange(DropSlotIndex);
	return true;
}

UAOInventoryItemInstance* UAOInventoryComponent::CopyStackToOwner(const FAOInventoryEntry& Source, AActor& Recipient)
{
	// 复制物品状态并改由接收者持有。运行时定义与实例同属源 Actor，复制实例不会一并迁移定义，须单独复制并登记。
	if (!Source.Instance)
	{
		return nullptr;
	}
	UAOInventoryItemInstance* Copy = DuplicateObject(Source.Instance.Get(), &Recipient);
	Copy->SetRuntimeOwnerActor(&Recipient);
	if (UAOInventoryItemDefinition* Definition = Source.Instance->GetItemCDO())
	{
		Copy->ItemCDO = DuplicateObject(Definition, &Recipient);
		Recipient.AddReplicatedSubObject(Copy->ItemCDO);
	}
	return Copy;
}

UAOInventoryItemInstance* UAOInventoryComponent::AddEntry(
	TSubclassOf<UAOInventoryItemInstance> ItemClass,
	TSubclassOf<UAOInventoryItemDefinition> ItemDefClass,
	int32& ItemStackCount,
	bool& bCheck)
{
	// 进入写入前只验证实例和槽位条件，正常入包的重量检查由上层完成。
	if (ItemDefClass == nullptr)
	{
		bCheck = false;
		return nullptr;
	}

	if (InventoryList.Entries.IsEmpty())
	{
		UE_LOG(LogTemp, Error, TEXT("UAOInventoryComponent::AddEntry: InventoryList.Entries is empty."));
		bCheck = false;
		return nullptr;
	}

	AActor* OwningActor = GetOwner();
	check(OwningActor->HasAuthority());

	UAOInventoryItemInstance* TemplateInstance = CreateInventoryItemInstance(ItemClass, ItemDefClass);
	if (TemplateInstance == nullptr)
	{
		bCheck = false;
		return nullptr;
	}

	UAOInventoryItemDefinition* TargetItemCDO = TemplateInstance->GetItemCDO();
	if (TargetItemCDO == nullptr)
	{
		bCheck = false;
		return nullptr;
	}

	const UAOFragment_SetStats* StatsFrag = TargetItemCDO->FindFragmentByClass<UAOFragment_SetStats>();
	bool bAddedAnything = false;
	UAOInventoryItemInstance* FirstCreatedInstance = nullptr;
	bool bTemplateRegistered = false;

	// 先补已有堆，再用空格接收余量。可堆叠物的新格共用模板实例，因此只向组件登记一次。
	for (int32 SlotIndex = 0; SlotIndex < InventoryList.Entries.Num() && ItemStackCount > 0; ++SlotIndex)
	{
		FAOInventoryEntry& Entry = InventoryList.Entries[SlotIndex];
		if (Entry.Instance == nullptr)
		{
			continue;
		}

		const int32 AvailableSpace = Entry.GetFreeStackSpaceFor(TargetItemCDO);
		if (AvailableSpace <= 0)
		{
			continue;
		}

		const int32 AddAmount = FMath::Min(ItemStackCount, AvailableSpace);
		Entry.StackCount += AddAmount;
		ItemStackCount -= AddAmount;
		bAddedAnything = true;
		InventoryList.MarkItemDirty(Entry);
	}

	while (ItemStackCount > 0)
	{
		const int32 TargetIndex = FindAvaliableSlot(TemplateInstance, ItemStackCount);
		if (TargetIndex == INDEX_NONE)
		{
			break;
		}

		FAOInventoryEntry& TargetEntry = InventoryList.Entries[TargetIndex];
		if (StatsFrag != nullptr && StatsFrag->CanStack)
		{
			const int32 AddAmount = FMath::Min(ItemStackCount, StatsFrag->MaxStack);
			TargetEntry.StackCount = AddAmount;
			TargetEntry.Instance = TemplateInstance;
			ItemStackCount -= AddAmount;
			bAddedAnything = true;

			if (FirstCreatedInstance == nullptr)
			{
				FirstCreatedInstance = TemplateInstance;
			}

			if (IsUsingRegisteredSubObjectList() && IsReadyForReplication() && !bTemplateRegistered)
			{
				AddReplicatedSubObject(TemplateInstance);
				bTemplateRegistered = true;
			}

			InventoryList.MarkItemDirty(TargetEntry);
		}
		else
		{
			// 非堆叠物的第一格直接接收预先创建的实例，避免留下从未入格的复制定义。
			UAOInventoryItemInstance* UniqueInstance = FirstCreatedInstance ? CreateInventoryItemInstance(ItemClass, ItemDefClass) : TemplateInstance;
			if (UniqueInstance == nullptr)
			{
				break;
			}

			TargetEntry.StackCount = 1;
			TargetEntry.Instance = UniqueInstance;
			--ItemStackCount;
			bAddedAnything = true;

			if (FirstCreatedInstance == nullptr)
			{
				FirstCreatedInstance = UniqueInstance;
			}

			if (IsUsingRegisteredSubObjectList() && IsReadyForReplication())
			{
				AddReplicatedSubObject(UniqueInstance);
			}

			InventoryList.MarkItemDirty(TargetEntry);
		}
	}

	// 全部并入已有堆或完全未写入时，预建定义不属于任何槽位。
	if (!FirstCreatedInstance)
	{
		OwningActor->RemoveReplicatedSubObject(TargetItemCDO);
	}
	bCheck = bAddedAnything && ItemStackCount == 0;
	if (GetOwner()->HasAuthority() && bAddedAnything)
	{
		BroadCastInventoryChange();
	}

	return FirstCreatedInstance;
}

void UAOInventoryComponent::AddEntry(UAOInventoryItemInstance* Instance, int32& InCount, bool& bCheck)
{
	// 只操作已获准写入的实例，优先并堆，再按空槽与剩余数量提交。
	if (Instance == nullptr)
	{
		bCheck = false;
		return;
	}

	if (InventoryList.Entries.IsEmpty())
	{
		UE_LOG(LogTemp, Error, TEXT("UAOInventoryComponent::AddEntry: InventoryList.Entries is empty."));
		bCheck = false;
		return;
	}

	AActor* OwningActor = GetOwner();
	check(OwningActor->HasAuthority());

	UAOInventoryItemDefinition* TargetItemCDO = Instance->GetItemCDO();
	if (TargetItemCDO == nullptr)
	{
		bCheck = false;
		return;
	}

	bool bAddedAnything = false;

	for (int32 SlotIndex = 0; SlotIndex < InventoryList.Entries.Num() && InCount > 0; ++SlotIndex)
	{
		FAOInventoryEntry& Entry = InventoryList.Entries[SlotIndex];
		if (Entry.Instance == nullptr)
		{
			continue;
		}

		const int32 AvailableSpace = Entry.GetFreeStackSpaceFor(TargetItemCDO);
		if (AvailableSpace <= 0)
		{
			continue;
		}

		const int32 AddAmount = FMath::Min(InCount, AvailableSpace);
		Entry.StackCount += AddAmount;
		InCount -= AddAmount;
		bAddedAnything = true;
		InventoryList.MarkItemDirty(Entry);
	}

	const UAOFragment_SetStats* StatsFrag = TargetItemCDO->FindFragmentByClass<UAOFragment_SetStats>();
	while (InCount > 0)
	{
		const int32 TargetIndex = FindAvaliableSlot(Instance, InCount);
		if (TargetIndex == INDEX_NONE)
		{
			break;
		}

		FAOInventoryEntry& TargetEntry = InventoryList.Entries[TargetIndex];
		if (StatsFrag != nullptr && StatsFrag->CanStack)
		{
			const int32 AddAmount = FMath::Min(InCount, StatsFrag->MaxStack);
			TargetEntry.StackCount = AddAmount;
			TargetEntry.Instance = Instance;
			InCount -= AddAmount;
			bAddedAnything = true;
			InventoryList.MarkItemDirty(TargetEntry);
		}
		else
		{
			UAOInventoryItemInstance* TargetInstance =
				(InCount == 1) ? Instance : CreateInventoryItemInstance(Instance->GetClass(), Instance->ItemDef);
			if (TargetInstance == nullptr)
			{
				break;
			}

			TargetEntry.StackCount = 1;
			TargetEntry.Instance = TargetInstance;
			--InCount;
			bAddedAnything = true;

			if (TargetInstance != Instance && IsUsingRegisteredSubObjectList() && IsReadyForReplication())
			{
				AddReplicatedSubObject(TargetInstance);
			}

			InventoryList.MarkItemDirty(TargetEntry);
		}
	}

	bCheck = bAddedAnything && InCount == 0;
	if (GetOwner()->HasAuthority() && bAddedAnything)
	{
		BroadCastInventoryChange();
	}
}

int32 UAOInventoryComponent::FindAvaliableSlot(UAOInventoryItemInstance* Instance, int32 Count) const
{
	// 先查空槽，再按实际堆叠身份和现有堆叠空间查找候选。
	(void)Count;

	UAOInventoryItemDefinition* TargetItemCDO = Instance != nullptr ? Instance->GetItemCDO() : nullptr;
	const UAOFragment_SetStats* StatsFrag =
		TargetItemCDO != nullptr ? TargetItemCDO->FindFragmentByClass<UAOFragment_SetStats>() : nullptr;

	for (int32 SlotIndex = 0; SlotIndex < GetAllLists().Num(); ++SlotIndex)
	{
		if (GetAllLists()[SlotIndex].Instance == nullptr)
		{
			return SlotIndex;
		}
	}

	if (StatsFrag != nullptr && StatsFrag->CanStack && TargetItemCDO != nullptr)
	{
		for (int32 SlotIndex = 0; SlotIndex < GetAllLists().Num(); ++SlotIndex)
		{
			const FAOInventoryEntry& Entry = GetAllLists()[SlotIndex];
			if (Entry.Instance == nullptr)
			{
				continue;
			}

			UAOInventoryItemDefinition* ExistingDefinition = Entry.Instance->GetItemCDO();
			if (!AOInventoryComponentPrivate::HasSameStackIdentity(ExistingDefinition, TargetItemCDO))
			{
				continue;
			}

			if (Entry.StackCount < StatsFrag->MaxStack)
			{
				return SlotIndex;
			}
		}
	}

	return INDEX_NONE;
}

void UAOInventoryComponent::InitializeOrRefreshInventorySlots()
{
}

void UAOInventoryComponent::RemoveItemInstanceFromIndex(const int32 TargetIndex)
{
	// 只清实际存在且有物品的槽，并按正常槽变化通知负重和本地库存。
	if (!InventoryList.Entries.IsValidIndex(TargetIndex) || InventoryList.Entries[TargetIndex].Instance == nullptr)
	{
		return;
	}
	FAOInventoryEntry& Entry = InventoryList.Entries[TargetIndex];
	Entry = FAOInventoryEntry();
	Entry.SlotOwnerComponent = this;
	// 这里只清空格内条目，复制时同一个格子仍然存在，必须标记该条目自身的变化。
	InventoryList.MarkItemDirty(Entry);
	BroadCastInventoryChange(TargetIndex);
}

void UAOInventoryComponent::InitializeParams()
{
}

void UAOInventoryComponent::RemoveEntry(UAOInventoryItemInstance* ItemInstance)
{
	// 先清除该实例占用的所有槽，再通知重量观察方读取提交后的总数。
	if (ItemInstance == nullptr)
	{
		return;
	}
	TArray<int32, TInlineAllocator<4>> RemovedSlots;
	for (int32 SlotIndex = 0; SlotIndex < InventoryList.Entries.Num(); ++SlotIndex)
	{
		FAOInventoryEntry& Entry = InventoryList.Entries[SlotIndex];
		if (Entry.Instance == ItemInstance)
		{
			Entry = FAOInventoryEntry();
			Entry.SlotOwnerComponent = this;
			InventoryList.MarkItemDirty(Entry);
			RemovedSlots.Add(SlotIndex);
		}
	}
	for (const int32 SlotIndex : RemovedSlots)
	{
		BroadCastInventoryChange(SlotIndex);
	}
}

inline TArray<UAOInventoryItemInstance*> UAOInventoryComponent::GetAllItems() const
{
	return InventoryList.GetAllItems();
}

inline TArray<FAOInventoryEntry> UAOInventoryComponent::GetAllLists() const
{
	return InventoryList.Entries;
}

TArray<UAOInventoryItemInstance*> FAOInventoryList::GetAllItems() const
{
	TArray<UAOInventoryItemInstance*> Results;
	Results.Reserve(Entries.Num());

	for (const FAOInventoryEntry& Entry : Entries)
	{
		if (Entry.Instance != nullptr)
		{
			Results.Add(Entry.Instance);
		}
	}

	return Results;
}

void FAOInventoryList::PreReplicatedRemove(const TArrayView<int32> RemovedIndices, int32 FinalSize)
{
	for (const int32 Index : RemovedIndices)
	{
		FAOInventoryEntry& Stack = Entries[Index];
		Stack.LastObservedCount = 0;
	}

	OwnerComponent->BroadCastInventoryRemoveOnClient(RemovedIndices, FinalSize);
}

void FAOInventoryList::PostReplicatedAdd(const TArrayView<int32> AddedIndices, int32 FinalSize)
{
	for (const int32 Index : AddedIndices)
	{
		FAOInventoryEntry& Stack = Entries[Index];
		Stack.LastObservedCount = Stack.StackCount;
	}

	OwnerComponent->BroadCastInventoryAddOnClient(AddedIndices, FinalSize, Entries);
	OwnerComponent->OnInventoryObservedChanged.Broadcast();
}

void FAOInventoryList::PostReplicatedChange(const TArrayView<int32> ChangedIndices, int32 FinalSize)
{
	for (const int32 Index : ChangedIndices)
	{
		FAOInventoryEntry& Stack = Entries[Index];
		check(Stack.LastObservedCount != INDEX_NONE);
		Stack.LastObservedCount = Stack.StackCount;
	}

	OwnerComponent->BroadCastInventoryChangeOnClient(ChangedIndices, FinalSize);
	OwnerComponent->OnInventoryObservedChanged.Broadcast();
}

void UAOInventoryComponent::GetLifetimeReplicatedProps(TArray<class FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ThisClass, InventoryList);
}

void UAOInventoryComponent::AddItemInstance(UAOInventoryItemInstance* ItemInstance, int32& InCount, bool& bCheck)
{
	// 跨容器的实例仍在源方手上时，只有权威端通过容量检查后才能转移持有者。
	if (!HasAuthority() || ItemInstance == nullptr || !CanIncreaseCarriedWeight(
		AOInventoryComponentPrivate::GetItemWeightGrams(ItemInstance->GetItemCDO(), InCount)))
	{
		bCheck = false;
		return;
	}
	// 拾取物会在入库成功后销毁。不能让新格继续引用以世界物为 Outer 的实例或定义。
	const bool bCrossOwner = ItemInstance->GetOuter() != GetOwner();
	if (bCrossOwner)
	{
		FAOInventoryEntry Source;
		Source.Instance = ItemInstance;
		ItemInstance = CopyStackToOwner(Source, *GetOwner());
	}
	const int32 RequestedCount = InCount;
	AddEntry(ItemInstance, InCount, bCheck);
	// 纯并堆只改数量，或根本没有接收时，不能把临时副本留在接收者的复制列表里。
	if (bCrossOwner && !IsItemInstanceReferencedByOtherSlots(ItemInstance, INDEX_NONE))
	{
		GetOwner()->RemoveReplicatedSubObject(ItemInstance->GetItemCDO());
		return;
	}
	if (RequestedCount == InCount)
	{
		return;
	}
	if (ItemInstance != nullptr)
	{
		ItemInstance->SetRuntimeOwnerActor(GetOwner());
	}
	if (IsUsingRegisteredSubObjectList() && IsReadyForReplication() && ItemInstance != nullptr)
	{
		AddReplicatedSubObject(ItemInstance);
	}
}

void UAOInventoryComponent::AddItemDefinition(
	TSubclassOf<UAOInventoryItemInstance> ItemClass,
	TSubclassOf<UAOInventoryItemDefinition> ItemDefClass,
	int32& StackCount,
	bool& bCheck)
{
	// 蓝图直接发放时同样只由权威端修改库存，并遵守统一入包的重量限制。
	if (HasAuthority() && ItemDefClass != nullptr && CanIncreaseCarriedWeight(AOInventoryComponentPrivate::GetItemWeightGrams(
		GetDefault<UAOInventoryItemDefinition>(ItemDefClass), StackCount)))
	{
		AddEntry(ItemClass, ItemDefClass, StackCount, bCheck);
	}
	else
	{
		bCheck = false;
	}
}

bool UAOInventoryComponent::CanFullyAcceptItemDefinitions(const TArray<FAOItemCatalogRow>& ItemRows, const TArray<int32>& ItemCounts) const
{
	if (ItemRows.Num() != ItemCounts.Num())
	{
		return false;
	}

	// 先累计所有定义条目，整批通过重量限制后再模拟槽位落点。
	int64 AddedWeight = 0;
	for (int32 Index = 0; Index < ItemRows.Num(); ++Index)
	{
		AddedWeight += AOInventoryComponentPrivate::GetItemWeightGrams(
			ItemRows[Index].ItemDefinitionClass.GetDefaultObject(), ItemCounts[Index]);
	}
	TArray<FSimulatedInventorySlot> SimulatedSlots;
	return CanIncreaseCarriedWeight(AddedWeight) && SimulateAddItemDefinitionBatch(ItemRows, ItemCounts, SimulatedSlots);
}

bool UAOInventoryComponent::TryAddItemDefinitionsBatch(const TArray<FAOItemCatalogRow>& ItemRows, const TArray<int32>& ItemCounts)
{
	if (!CanFullyAcceptItemDefinitions(ItemRows, ItemCounts))
	{
		return false;
	}

	for (int32 Index = 0; Index < ItemRows.Num(); ++Index)
	{
		const FAOItemCatalogRow& ItemRow = ItemRows[Index];
		int32 StackCount = ItemCounts[Index];
		bool bAdded = false;
		AddItemDefinition(nullptr, ItemRow.ItemDefinitionClass, StackCount, bAdded);
		if (!bAdded || StackCount != 0)
		{
			return false;
		}
	}

	TArray<FAOInventoryAcquisitionMessage> AcquisitionMessages;
	BuildInventoryAcquisitionMessagesFromItemRows(ItemRows, ItemCounts, AcquisitionMessages);
	DispatchInventoryAcquisitionMessages(AcquisitionMessages);
	return true;
}

bool UAOInventoryComponent::CanFullyAcceptInventoryBatch(const FAOInventoryReceiveBatch& ReceiveBatch, bool* bOutOverweight) const
{
	// 提示和实际接收共用预演规则。这里只给出结果，不保留格子或预占容量。
	TArray<FSimulatedInventorySlot> SimulatedSlots;
	return PlanInventoryBatch(ReceiveBatch, SimulatedSlots, bOutOverweight);
}

bool UAOInventoryComponent::PlanInventoryBatch(const FAOInventoryReceiveBatch& ReceiveBatch,
	TArray<FSimulatedInventorySlot>& SimulatedSlots, bool* bOutOverweight) const
{
	// 先过滤关闭的接收入口，再依次放入定义和实例，最后按整批增重检查角色负重。预演不改真实库存。
	if (bOutOverweight) *bOutOverweight = false;
	if (ReceiveBatch.IsEmpty())
	{
		return true;
	}

	// 统一入包只试接收容器。背包超重后，装备槽和技能槽不能作为绕过容量限制的备用落点。
	if (!CanReceiveUnifiedInventoryIntake())
	{
		return false;
	}

	TArray<FAOItemCatalogRow> ItemRows;
	TArray<int32> ItemCounts;
	ItemRows.Reserve(ReceiveBatch.DefinitionEntries.Num());
	ItemCounts.Reserve(ReceiveBatch.DefinitionEntries.Num());
	int64 AddedWeight = 0;

	for (const FAOInventoryDefinitionEntry& DefinitionEntry : ReceiveBatch.DefinitionEntries)
	{
		if (DefinitionEntry.Count <= 0 || DefinitionEntry.ItemDefinitionClass == nullptr)
		{
			return false;
		}

		if (UAOInventoryItemDefinition::ResolveItemInstanceClass(
				DefinitionEntry.ItemDefinitionClass,
				DefinitionEntry.ItemInstanceClass) == nullptr)
		{
			return false;
		}

		FAOItemCatalogRow& ItemRow = ItemRows.AddDefaulted_GetRef();
		ItemRow.ItemDefinitionClass = DefinitionEntry.ItemDefinitionClass;
		ItemCounts.Add(DefinitionEntry.Count);
		AddedWeight += AOInventoryComponentPrivate::GetItemWeightGrams(
			GetDefault<UAOInventoryItemDefinition>(DefinitionEntry.ItemDefinitionClass), DefinitionEntry.Count);
	}

	// 两次预检若各自从空槽开始，同一个格子会被重复占用。实例条目承接定义条目之后的预演结果。
	if (!SimulateAddItemDefinitionBatch(ItemRows, ItemCounts, SimulatedSlots))
	{
		return false;
	}

	if (!ReceiveBatch.InstanceEntries.IsEmpty())
	{
		for (const FAOInventoryInstanceEntry& InstanceEntry : ReceiveBatch.InstanceEntries)
		{
			if (InstanceEntry.Count <= 0 || InstanceEntry.ItemInstance == nullptr)
			{
				return false;
			}

			const UAOInventoryItemDefinition* ItemDefinition = InstanceEntry.ItemInstance->GetItemCDO();
			if (ItemDefinition == nullptr)
			{
				return false;
			}

			AddedWeight += AOInventoryComponentPrivate::GetItemWeightGrams(ItemDefinition, InstanceEntry.Count);
			int32 RemainingCount = InstanceEntry.Count;

			for (FSimulatedInventorySlot& SimulatedSlot : SimulatedSlots)
			{
				if (RemainingCount <= 0)
				{
					break;
				}

				if (!AOInventoryComponentPrivate::HasSameStackIdentity(SimulatedSlot.ItemDefinition, ItemDefinition))
				{
					continue;
				}

				SimulateAddItemDefinition(SimulatedSlot, *ItemDefinition, RemainingCount);
			}

			for (FSimulatedInventorySlot& SimulatedSlot : SimulatedSlots)
			{
				if (RemainingCount <= 0)
				{
					break;
				}

				if (SimulatedSlot.ItemDefinition != nullptr)
				{
					continue;
				}

				SimulateAddItemDefinition(SimulatedSlot, *ItemDefinition, RemainingCount);
			}

			if (RemainingCount > 0)
			{
				return false;
			}
		}
	}

	// 到这里整批已能放下，最后一步失败时不能把空格误报为已满。
	const bool bCanCarry = CanIncreaseCarriedWeight(AddedWeight);
	if (bOutOverweight) *bOutOverweight = !bCanCarry;
	return bCanCarry;
}

bool UAOInventoryComponent::TryAddInventoryBatch(const FAOInventoryReceiveBatch& ReceiveBatch)
{
	// 预检可以给客户端显示提示，真正接收批次必须由权威库存执行。
	if (!HasAuthority() || !CanFullyAcceptInventoryBatch(ReceiveBatch))
	{
		return false;
	}

	for (const FAOInventoryDefinitionEntry& DefinitionEntry : ReceiveBatch.DefinitionEntries)
	{
		int32 StackCount = DefinitionEntry.Count;
		bool bAdded = false;
		AddItemDefinition(DefinitionEntry.ItemInstanceClass, DefinitionEntry.ItemDefinitionClass, StackCount, bAdded);
		if (!bAdded || StackCount != 0)
		{
			return false;
		}
	}

	for (const FAOInventoryInstanceEntry& InstanceEntry : ReceiveBatch.InstanceEntries)
	{
		int32 StackCount = InstanceEntry.Count;
		bool bAdded = false;
		AddItemInstance(InstanceEntry.ItemInstance, StackCount, bAdded);
		if (!bAdded || StackCount != 0)
		{
			return false;
		}
	}

	TArray<FAOInventoryAcquisitionMessage> AcquisitionMessages;
	BuildInventoryAcquisitionMessagesFromReceiveBatch(ReceiveBatch, AcquisitionMessages);
	DispatchInventoryAcquisitionMessages(AcquisitionMessages);
	return true;
}

void UAOInventoryComponent::RemoveItemInstance(UAOInventoryItemInstance* ItemInstance)
{
	RemoveEntry(ItemInstance);

	if (ItemInstance != nullptr && IsUsingRegisteredSubObjectList())
	{
		RemoveReplicatedSubObject(ItemInstance);
	}
}

bool UAOInventoryComponent::ConsumeItemAtSlot(int32 SlotIndex, int32 ConsumeCount)
{
	// 制造等直接扣料的入口只需要扣量。槽位与权威校验通过后，一次提交复制与变化通知。
	FAOInventoryChange Change;
	if (!Change.PrepareRemoval(*this, SlotIndex, ConsumeCount))
	{
		return false;
	}
	Change.Commit();
	return true;
}

bool UAOInventoryComponent::ReplicateSubobjects(class UActorChannel* Channel, class FOutBunch* Bunch, FReplicationFlags* RepFlags)
{
	return Super::ReplicateSubobjects(Channel, Bunch, RepFlags);
}

void UAOInventoryComponent::ReadyForReplication()
{
	Super::ReadyForReplication();

	if (IsUsingRegisteredSubObjectList())
	{
		for (const FAOInventoryEntry& Entry : InventoryList.Entries)
		{
			if (UAOInventoryItemInstance* Instance = Entry.Instance)
			{
				if (IsValid(Instance))
				{
					AddReplicatedSubObject(Instance);
				}
			}
		}
	}
}

FAOInventoryEntry UAOInventoryComponent::FindInventoryEntryFromInstance(UAOInventoryItemInstance* ItemInstance) const
{
	for (const FAOInventoryEntry& Entry : InventoryList.Entries)
	{
		if (Entry.Instance == ItemInstance)
		{
			return Entry;
		}
	}

	return FAOInventoryEntry();
}

int32 UAOInventoryComponent::FindInventorySlotIndexFromInstance(const UAOInventoryItemInstance* ItemInstance) const
{
	if (ItemInstance == nullptr)
	{
		return INDEX_NONE;
	}

	for (int32 SlotIndex = 0; SlotIndex < InventoryList.Entries.Num(); ++SlotIndex)
	{
		if (InventoryList.Entries[SlotIndex].Instance == ItemInstance)
		{
			return SlotIndex;
		}
	}

	return INDEX_NONE;
}

int64 UAOInventoryComponent::GetCarriedWeightGrams(const AActor* Carrier)
{
	// 只读取角色的两个承载容器，即使 ASC 尚未收到上次更新也能看到真实条目。
	if (Carrier == nullptr)
	{
		return 0;
	}

	int64 Weight = 0;
	const UAOInventoryComponent* Containers[] = {
		Carrier->FindComponentByClass<UAOBackPackComponent>(),
		Carrier->FindComponentByClass<UAOQuickBarComponent>()
	};
	for (const UAOInventoryComponent* Container : Containers)
	{
		if (Container != nullptr)
		{
			for (const FAOInventoryEntry& Entry : Container->InventoryList.Entries)
			{
				Weight += AOInventoryComponentPrivate::GetEntryWeightGrams(Entry);
			}
		}
	}
	return Weight;
}

bool UAOInventoryComponent::CanIncreaseCarriedWeight(int64 WeightChangeGrams) const
{
	// 允许整理和减重。玩家以 GAS 容量为准，世界或没有生存属性的库存沿用原规则。
	if (WeightChangeGrams <= 0 || !AOInventoryComponentPrivate::CountsTowardCarriedWeight(this))
	{
		return true;
	}
	const int64 Before = GetCarriedWeightGrams(GetOwner());
	return CanCarryWeightAfterChange(GetOwner(), Before, Before + WeightChangeGrams);
}

bool UAOInventoryComponent::CanCarryWeightAfterChange(AActor* Carrier, int64 BeforeGrams, int64 AfterGrams)
{
	// 减重即使在超载时也可提交。发生增重才读取 GAS 容量，没有容量属性的拥有者沿用原规则。
	if (AfterGrams <= BeforeGrams)
	{
		return true;
	}
	const UAbilitySystemComponent* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Carrier);
	const FGameplayAttribute Capacity = UAOSurvivalAttributeSet::GetMaxCarryWeightAttribute();
	return ASC == nullptr || !ASC->HasAttributeSetForAttribute(Capacity) ||
		static_cast<double>(AfterGrams) <= ASC->GetNumericAttribute(Capacity);
}

int32 UAOInventoryComponent::GetInventorySlotCount() const
{
	return InventoryList.Entries.Num();
}

const FAOInventoryEntry* UAOInventoryComponent::GetInventoryEntryAtSlot(int32 SlotIndex) const
{
	if (!IsValidInventorySlotIndex(SlotIndex))
	{
		return nullptr;
	}

	return &InventoryList.Entries[SlotIndex];
}

bool UAOInventoryComponent::IsValidInventorySlotIndex(int32 SlotIndex) const
{
	return InventoryList.Entries.IsValidIndex(SlotIndex);
}

bool UAOInventoryComponent::HasItemAtSlot(int32 SlotIndex) const
{
	return IsValidInventorySlotIndex(SlotIndex) && InventoryList.Entries[SlotIndex].Instance != nullptr;
}

bool UAOInventoryComponent::CanUseItemAtSlot(int32 SlotIndex, APawn* UserPawn) const
{
	if (GetOwner() == nullptr)
	{
		return false;
	}

	if (UserPawn == nullptr)
	{
		UserPawn = Cast<APawn>(GetOwner());
	}

	if (!IsValidInventorySlotIndex(SlotIndex) || UserPawn == nullptr)
	{
		return false;
	}

	const FAOInventoryEntry& Entry = InventoryList.Entries[SlotIndex];
	if (Entry.Instance == nullptr || Entry.StackCount <= 0 || Entry.Instance->GetItemCDO() == nullptr)
	{
		return false;
	}

	return Entry.Instance->CanUseFromInventory(Entry, UserPawn);
}

bool UAOInventoryComponent::CanDropFrom(const APawn* User) const
{
	// 角色可以直接操作自己的库存。其他库存必须仍在这个控制器的会话内，单凭组件引用不能获得权限。
	const AController* Controller = IsValid(User) ? User->GetController() : nullptr;
	if (!IsValid(Controller) || Controller->GetPawn() != User) return false;
	if (GetOwner() == User) return true;
	const auto* Session = Controller->FindComponentByClass<UAOInteractionSessionComponent>();
	return Session && Session->CanAccessInventory(this);
}

void UAOInventoryComponent::ServerDropItems_Implementation(const TArray<FAOInventoryDropSlot>& Slots)
{
	// 角色自身的原有入口不接收额外的库存或角色参数。非角色库存只能经查看者的会话请求。
	DropItemsOnAuthority(Cast<APawn>(GetOwner()), Slots);
}

void UAOInventoryComponent::DropItemsOnAuthority(APawn* User, const TArray<FAOInventoryDropSlot>& Slots)
{
	// 先复核操作资格，再读当前槽位。负重、是否能接收统一入包都不决定能否从本库存取走实物。
	UE_LOG(LogAegisOdysseyInventory, Verbose, TEXT("Drop request %s slots=%d"), *GetPathName(), Slots.Num());
	if (!HasAuthority() || !CanDropFrom(User) || Slots.IsEmpty() || Slots.Num() > GetInventorySlotCount()) return;

	// 保存扣量前的整堆交给世界物。重复格在第一次预留后已经为空，任何失效请求都由析构恢复此前的格子。
	FAOInventoryChange Removal;
	TArray<FAOInventoryEntry> Contents;
	Contents.Reserve(Slots.Num());
	for (const FAOInventoryDropSlot& Slot : Slots)
	{
		const FAOInventoryEntry* Entry = GetInventoryEntryAtSlot(Slot.Index);
		if (!Entry || !IsValid(Entry->Instance) || Entry->Instance != Slot.Instance ||
			Entry->StackCount != Slot.Count || !Entry->Instance->GetItemCDO())
		{
			UE_LOG(LogAegisOdysseyInventory, Verbose, TEXT("Drop rejected index=%d requested=%s x%d live=%s x%d"),
				Slot.Index, *GetNameSafe(Slot.Instance), Slot.Count, *GetNameSafe(Entry ? Entry->Instance.Get() : nullptr),
				Entry ? Entry->StackCount : 0);
			return;
		}
		Contents.Add(*Entry);
		if (!Removal.PrepareRemoval(*this, Slot.Index, Slot.Count)) return;
	}

	// 只有所有实体均已取得独立内容并能抛出，才发布一次变更，结束已被移出的手持物并刷新负重。
	// 角色携带的物品由持有者扔出。没有角色身体的容器和设施从操作者胸前抛出。
	APawn* Carrier = Cast<APawn>(GetOwner());
	if (AAODroppedItem::SpawnBatch(Carrier ? *Carrier : *User, Contents))
	{
		Removal.Commit();
		UE_LOG(LogAegisOdysseyInventory, Verbose, TEXT("Drop committed slots=%d"), Contents.Num());
	}
}

bool UAOInventoryComponent::CanExecuteExchangeRequest(
	UAOInventoryComponent* DraggedInventory,
	int32 DraggedSlotIndex,
	UAOInventoryComponent* DropInventory,
	int32 DropSlotIndex)
{
	if (DraggedInventory == nullptr || DropInventory == nullptr)
	{
		return false;
	}

	// 同一槽位没有实际交换，拒绝这种请求也避免两份预演覆盖同一个条目。
	if ((DraggedInventory == DropInventory && DraggedSlotIndex == DropSlotIndex)
		|| !DraggedInventory->IsValidInventorySlotIndex(DraggedSlotIndex)
		|| !DropInventory->IsValidInventorySlotIndex(DropSlotIndex))
	{
		return false;
	}

	const FAOInventoryEntry& DraggedEntry = DraggedInventory->InventoryList.Entries[DraggedSlotIndex];
	const FAOInventoryEntry& DropEntry = DropInventory->InventoryList.Entries[DropSlotIndex];

	// 拖出格必须仍有物品，落点也必须允许接收它。首次请求清空源格后，重发不会把落点的物品搬回去。
	if (!DraggedEntry.Instance || !DropInventory->CanAcceptInventoryEntryAtSlot(DraggedEntry, DropSlotIndex))
	{
		return false;
	}

	// 如果落点槽原本有东西，还要确认被换下来的旧条目能不能回到拖起侧原槽。
	if (DropEntry.Instance != nullptr && !DraggedInventory->CanAcceptInventoryEntryAtSlot(DropEntry, DraggedSlotIndex))
	{
		return false;
	}

	return true;
}

bool UAOInventoryComponent::ExecuteExchangeRequestOnAuthority(
	UAOInventoryComponent* DraggedInventory,
	int32 DraggedSlotIndex,
	UAOInventoryComponent* DropInventory,
	int32 DropSlotIndex)
{
	// 交互会话依赖这里区分成功和拒绝，返回服务端真实的提交结果。
	if (DraggedInventory == nullptr || DropInventory == nullptr ||
		!DraggedInventory->HasAuthority() || !DropInventory->HasAuthority())
	{
		return false;
	}
	return DraggedInventory->TryCommitItemExchange(DropInventory, DraggedSlotIndex, DropSlotIndex);
}

bool UAOInventoryComponent::ExecuteExchangeRequest(
	UAOInventoryComponent* DraggedInventory,
	int32 DraggedSlotIndex,
	UAOInventoryComponent* DropInventory,
	int32 DropSlotIndex)
{
	if (!CanExecuteExchangeRequest(DraggedInventory, DraggedSlotIndex, DropInventory, DropSlotIndex))
	{
		return false;
	}

	// 真正交换仍由被拖起侧发起 RPC。
	DraggedInventory->WhenItemExchange(DropInventory, DraggedSlotIndex, DropSlotIndex);
	return true;
}

bool UAOInventoryComponent::SimulateAddItemDefinition(
	FSimulatedInventorySlot& SimulatedSlot,
	const UAOInventoryItemDefinition& ItemDefinition,
	int32& InOutRemainingCount) const
{
	// 预演占用和堆叠使用实际提交的重量兼容规则，保证两条路径对同一批次作出相同判断。
	if (InOutRemainingCount <= 0)
	{
		return true;
	}

	const int32 MaxStackCount = GetMaxStackCountForDefinition(ItemDefinition);
	const bool bCanStack = MaxStackCount > 1;

	if (SimulatedSlot.ItemDefinition == nullptr)
	{
		const int32 AddedCount = FMath::Min(InOutRemainingCount, bCanStack ? MaxStackCount : 1);
		SimulatedSlot.ItemDefinition = &ItemDefinition;
		SimulatedSlot.StackCount = AddedCount;
		InOutRemainingCount -= AddedCount;
		return true;
	}

	if (!bCanStack || !AOInventoryComponentPrivate::HasSameStackIdentity(SimulatedSlot.ItemDefinition, &ItemDefinition))
	{
		return false;
	}

	const int32 AvailableInStack = FMath::Max(0, MaxStackCount - SimulatedSlot.StackCount);
	const int32 AddedCount = FMath::Min(InOutRemainingCount, AvailableInStack);
	SimulatedSlot.StackCount += AddedCount;
	InOutRemainingCount -= AddedCount;
	return true;
}

bool UAOInventoryComponent::SimulateAddItemDefinitionBatch(
	const TArray<FAOItemCatalogRow>& ItemRows,
	const TArray<int32>& ItemCounts,
	TArray<FSimulatedInventorySlot>& SimulatedSlots) const
{
	if (ItemRows.Num() != ItemCounts.Num())
	{
		return false;
	}

	// 从实时库存复制槽位供预演，任何拒绝都不会触及实际条目。
	SimulatedSlots.Reset();
	SimulatedSlots.Reserve(InventoryList.Entries.Num());

	for (const FAOInventoryEntry& Entry : InventoryList.Entries)
	{
		FSimulatedInventorySlot& SimulatedSlot = SimulatedSlots.AddDefaulted_GetRef();
		SimulatedSlot.ItemDefinition = Entry.Instance != nullptr ? Entry.Instance->GetItemCDO() : nullptr;
		SimulatedSlot.StackCount = Entry.StackCount;
	}

	for (int32 Index = 0; Index < ItemRows.Num(); ++Index)
	{
		const FAOItemCatalogRow& ItemRow = ItemRows[Index];
		if (UAOInventoryItemDefinition::ResolveItemInstanceClass(ItemRow.ItemDefinitionClass) == nullptr)
		{
			return false;
		}

		const UAOInventoryItemDefinition* ItemDefinition = GetDefault<UAOInventoryItemDefinition>(ItemRow.ItemDefinitionClass);
		if (ItemDefinition == nullptr)
		{
			return false;
		}

		int32 RemainingCount = ItemCounts[Index];
		if (RemainingCount <= 0)
		{
			return false;
		}

		for (FSimulatedInventorySlot& SimulatedSlot : SimulatedSlots)
		{
			if (RemainingCount <= 0)
			{
				break;
			}

			if (!AOInventoryComponentPrivate::HasSameStackIdentity(SimulatedSlot.ItemDefinition, ItemDefinition))
			{
				continue;
			}

			SimulateAddItemDefinition(SimulatedSlot, *ItemDefinition, RemainingCount);
		}

		for (FSimulatedInventorySlot& SimulatedSlot : SimulatedSlots)
		{
			if (RemainingCount <= 0)
			{
				break;
			}

			if (SimulatedSlot.ItemDefinition != nullptr)
			{
				continue;
			}

			SimulateAddItemDefinition(SimulatedSlot, *ItemDefinition, RemainingCount);
		}

		if (RemainingCount > 0)
		{
			return false;
		}
	}

	return true;
}

int32 UAOInventoryComponent::GetMaxStackCountForDefinition(const UAOInventoryItemDefinition& ItemDefinition) const
{
	if (const UAOFragment_SetStats* StatsFragment = ItemDefinition.FindFragmentByClass<UAOFragment_SetStats>())
	{
		if (StatsFragment->CanStack)
		{
			return FMath::Max(1, StatsFragment->MaxStack);
		}
	}

	return 1;
}

bool UAOInventoryComponent::TryUseItemAtSlot(int32 SlotIndex, APawn* UserPawn)
{
	// 客户端将格号交给权威端。请求到达时按格内当前物品处理，格号无效或格子已空时保留库存。
	if (GetOwner() == nullptr)
	{
		return false;
	}

	if (UserPawn == nullptr)
	{
		UserPawn = Cast<APawn>(GetOwner());
	}

	if (!GetOwner()->HasAuthority())
	{
		ServerTryUseItemAtSlot(SlotIndex, UserPawn);
		return true;
	}

	if (!IsValidInventorySlotIndex(SlotIndex) || UserPawn == nullptr)
	{
		return false;
	}

	FAOInventoryEntry& Entry = InventoryList.Entries[SlotIndex];
	if (Entry.Instance == nullptr || Entry.StackCount <= 0 || Entry.Instance->GetItemCDO() == nullptr)
	{
		return false;
	}

	if (Entry.Instance->GetQuickBarUse() == EAOQuickBarUse::Held)
	{
		UAOQuickBarComponent* Bar = UserPawn->FindComponentByClass<UAOQuickBarComponent>();
		return Bar && Bar->UseHeldSlot(*this, SlotIndex, true);
	}

	// 实例负责装备或使用效果。仅当实例仍有待扣数量时，再通过标准槽位消耗入口结算。
	int32 ConsumeCount = 0;
	if (!Entry.Instance->TryUseFromInventory(Entry, UserPawn, ConsumeCount))
	{
		return false;
	}

	return ConsumeCount == 0 || ConsumeItemAtSlot(SlotIndex, ConsumeCount);
}

bool UAOInventoryComponent::IsItemInstanceReferencedByOtherSlots(const UAOInventoryItemInstance* ItemInstance, int32 IgnoredSlotIndex) const
{
	if (ItemInstance == nullptr)
	{
		return false;
	}

	for (int32 SlotIndex = 0; SlotIndex < InventoryList.Entries.Num(); ++SlotIndex)
	{
		if (SlotIndex == IgnoredSlotIndex)
		{
			continue;
		}

		if (InventoryList.Entries[SlotIndex].Instance == ItemInstance)
		{
			return true;
		}
	}

	return false;
}

void UAOInventoryComponent::ServerTryUseItemAtSlot_Implementation(int32 SlotIndex, APawn* UserPawn)
{
	// 编辑器脚本可强制 RPC 在调用端执行。只有真正收到请求的权威端才能回到使用入口进行结算。
	if (HasAuthority())
	{
		TryUseItemAtSlot(SlotIndex, UserPawn);
	}
}

void UAOInventoryComponent::DispatchInventoryAcquisitionMessages(const TArray<FAOInventoryAcquisitionMessage>& Messages)
{
	if (Messages.IsEmpty())
	{
		return;
	}

	AActor* OwningActor = GetOwner();
	if (OwningActor == nullptr || !OwningActor->HasAuthority())
	{
		return;
	}

	BroadcastInventoryAcquisitionMessagesLocally(Messages);

	if (!AOInventoryComponentPrivate::ShouldForwardAcquisitionMessagesToOwningClient(OwningActor))
	{
		return;
	}

	ClientBroadcastInventoryAcquisitionMessages(Messages);
}

void UAOInventoryComponent::BuildInventoryAcquisitionMessagesFromReceiveBatch(
	const FAOInventoryReceiveBatch& ReceiveBatch,
	TArray<FAOInventoryAcquisitionMessage>& OutMessages) const
{
	OutMessages.Reset();

	auto AppendOrMergeMessage = [&](TSubclassOf<UAOInventoryItemDefinition> ItemDefinitionClass, int32 Count)
	{
		if (ItemDefinitionClass == nullptr || Count <= 0)
		{
			return;
		}

		for (FAOInventoryAcquisitionMessage& ExistingMessage : OutMessages)
		{
			if (ExistingMessage.ItemDefinitionClass == ItemDefinitionClass)
			{
				ExistingMessage.Count += Count;
				return;
			}
		}

		FAOInventoryAcquisitionMessage& NewMessage = OutMessages.AddDefaulted_GetRef();
		NewMessage.Receiver = GetOwner();
		NewMessage.ItemDefinitionClass = ItemDefinitionClass;
		NewMessage.Count = Count;
	};

	for (const FAOInventoryDefinitionEntry& DefinitionEntry : ReceiveBatch.DefinitionEntries)
	{
		AppendOrMergeMessage(DefinitionEntry.ItemDefinitionClass, DefinitionEntry.Count);
	}

	for (const FAOInventoryInstanceEntry& InstanceEntry : ReceiveBatch.InstanceEntries)
	{
		const TSubclassOf<UAOInventoryItemDefinition> ItemDefinitionClass =
			InstanceEntry.ItemInstance != nullptr ? InstanceEntry.ItemInstance->ItemDef : nullptr;
		AppendOrMergeMessage(ItemDefinitionClass, InstanceEntry.Count);
	}
}

void UAOInventoryComponent::BuildInventoryAcquisitionMessagesFromItemRows(
	const TArray<FAOItemCatalogRow>& ItemRows,
	const TArray<int32>& ItemCounts,
	TArray<FAOInventoryAcquisitionMessage>& OutMessages) const
{
	OutMessages.Reset();

	if (ItemRows.Num() != ItemCounts.Num())
	{
		return;
	}

	for (int32 Index = 0; Index < ItemRows.Num(); ++Index)
	{
		const FAOItemCatalogRow& ItemRow = ItemRows[Index];
		const int32 Count = ItemCounts[Index];
		if (ItemRow.ItemDefinitionClass == nullptr || Count <= 0)
		{
			continue;
		}

		bool bMerged = false;
		for (FAOInventoryAcquisitionMessage& ExistingMessage : OutMessages)
		{
			if (ExistingMessage.ItemDefinitionClass == ItemRow.ItemDefinitionClass)
			{
				ExistingMessage.Count += Count;
				bMerged = true;
				break;
			}
		}

		if (!bMerged)
		{
			FAOInventoryAcquisitionMessage& NewMessage = OutMessages.AddDefaulted_GetRef();
			NewMessage.Receiver = GetOwner();
			NewMessage.ItemDefinitionClass = ItemRow.ItemDefinitionClass;
			NewMessage.Count = Count;
		}
	}
}

void UAOInventoryComponent::BroadcastInventoryAcquisitionMessagesLocally(const TArray<FAOInventoryAcquisitionMessage>& Messages) const
{
	if (UAOInventoryMessageSubsystem* InventoryMessageSubsystem = UAOInventoryMessageSubsystem::Get(this))
	{
		for (const FAOInventoryAcquisitionMessage& Message : Messages)
		{
			InventoryMessageSubsystem->BroadcastInventoryAcquisition(Message);
		}
	}
}

void UAOInventoryComponent::ClientBroadcastInventoryAcquisitionMessages_Implementation(const TArray<FAOInventoryAcquisitionMessage>& Messages)
{
	BroadcastInventoryAcquisitionMessagesLocally(Messages);
}
