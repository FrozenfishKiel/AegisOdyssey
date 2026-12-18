#include "AOInventoryChange.h"

#include "AOInventoryItemInstance.h"
#include "AOInventoryStatics.h"
#include "GameFramework/Actor.h"

bool FAOInventoryChange::PrepareRemoval(UAOInventoryComponent& Owner, int32 Index, int32 Count)
{
	// 一批只允许同一库存的不同源格，不能再次扣除本次刚收到的物品。每格只保存一次原值，便于完整撤回。
	if (!Owner.HasAuthority() || !Owner.IsValidInventorySlotIndex(Index) || Count <= 0 || !Added.IsEmpty() ||
		(!Removed.IsEmpty() && Removed[0].Inventory != &Owner) ||
		Removed.ContainsByPredicate([Index](const FSlot& Slot) { return Slot.Index == Index; }))
	{
		return false;
	}
	FAOInventoryEntry& Source = Owner.InventoryList.Entries[Index];
	if (!Source.Instance || Source.StackCount < Count)
	{
		return false;
	}
	Removed.Add(FSlot{&Owner, Index, Source});
	Source.StackCount -= Count;
	if (Source.StackCount == 0)
	{
		Source.Instance = nullptr;
	}
	return true;
}

bool FAOInventoryChange::PrepareExchange(const FAOInventoryEntry& Source, int32 Count, AActor& Recipient,
	TSubclassOf<UAOInventoryItemDefinition> Incoming)
{
	// 源格引用只用来定位。同一实例可能占多格，按条目地址找到使用者选中的格，再由库存预留扣量。
	UAOInventoryComponent* Owner = Source.SlotOwnerComponent;
	if (!Removed.IsEmpty() || !Owner || !Incoming || !Recipient.HasAuthority())
	{
		return false;
	}
	const int32 Index = Owner->InventoryList.Entries.IndexOfByPredicate(
		[&Source](const FAOInventoryEntry& Entry) { return &Entry == &Source; });
	const int64 BeforeWeight = UAOInventoryComponent::GetCarriedWeightGrams(&Recipient);
	if (!PrepareRemoval(*Owner, Index, Count))
	{
		return false;
	}

	// 按接收优先级查找尚有空间的同类物品堆，记下第一个空格作为备选。刚释放的源格也可承接产物。
	TArray<UAOInventoryComponent*> Inventories;
	UAOInventoryStatics::AppendInventoryComponentsFromActor(&Recipient, Inventories);
	const UAOInventoryItemDefinition* Definition = Incoming.GetDefaultObject();
	FSlot Destination;
	for (UAOInventoryComponent* Inventory : Inventories)
	{
		if (!Inventory->CanReceiveUnifiedInventoryIntake())
		{
			continue;
		}
		const auto& Slots = Inventory->InventoryList.Entries;
		const int32 Stack = Slots.IndexOfByPredicate([Definition](const FAOInventoryEntry& Entry)
		{
			// 置换承诺交付指定物品；同名、同重的其他定义不能替它接收数量。
			return Entry.Instance && Entry.Instance->ItemDef == Definition->GetClass() && Entry.GetFreeStackSpaceFor(Definition) > 0;
		});
		if (Stack != INDEX_NONE)
		{
			Destination = {Inventory, Stack, Slots[Stack]};
			break;
		}
		if (!Destination.Inventory)
		{
			const int32 Empty = Slots.IndexOfByPredicate([](const FAOInventoryEntry& Entry) { return !Entry.Instance; });
			if (Empty != INDEX_NONE)
			{
				Destination = {Inventory, Empty, Slots[Empty]};
			}
		}
	}
	if (!Destination.Inventory)
	{
		return false;
	}
	// 预留完成后再按角色两端变化的净重校验。此时尚未发送通知，任一步失败会在析构时还原。
	Added.Add(Destination);
	FAOInventoryEntry& Target = Destination.Inventory->InventoryList.Entries[Destination.Index];
	if (!Target.Instance)
	{
		Target.Instance = Destination.Inventory->CreateInventoryItemInstance(nullptr, Incoming);
		if (!Target.Instance)
		{
			return false;
		}
	}
	++Target.StackCount;
	return UAOInventoryComponent::CanCarryWeightAfterChange(&Recipient, BeforeWeight,
		UAOInventoryComponent::GetCarriedWeightGrams(&Recipient));
}

bool FAOInventoryChange::PrepareReceipt(UAOInventoryComponent& Recipient, const FAOInventoryReceiveBatch& Batch)
{
	// 预演只描述默认定义和数量，不能用它重建已有实例或带自定义实例类的物品。
	if (!Recipient.HasAuthority() || !Removed.IsEmpty() || !Added.IsEmpty() || Batch.IsEmpty() ||
		!Batch.InstanceEntries.IsEmpty() || Batch.DefinitionEntries.ContainsByPredicate(
			[](const FAOInventoryDefinitionEntry& Entry) { return Entry.ItemInstanceClass != nullptr; }))
	{
		return false;
	}

	TArray<UAOInventoryComponent::FSimulatedInventorySlot> Plan;
	if (!Recipient.PlanInventoryBatch(Batch, Plan))
	{
		return false;
	}

	// 在真实槽位记录预留，不触发观察者。中途创建失败时由析构把之前的所有格子恢复。
	for (int32 Index = 0; Index < Plan.Num(); ++Index)
	{
		FAOInventoryEntry& Target = Recipient.InventoryList.Entries[Index];
		if (Plan[Index].StackCount == Target.StackCount)
		{
			continue;
		}
		Added.Add(FSlot{&Recipient, Index, Target});
		if (!Target.Instance)
		{
			Target.Instance = Recipient.CreateInventoryItemInstance(nullptr, Plan[Index].ItemDefinition->GetClass());
			if (!Target.Instance)
			{
				return false;
			}
		}
		Target.StackCount = Plan[Index].StackCount;
	}
	return !Added.IsEmpty();
}

FAOInventoryChange::~FAOInventoryChange()
{
	// 释放每个新建定义的复制登记，恢复接收格。置换两端重合时最后还原扣量前的源格。
	for (const FSlot& Slot : Added)
	{
		FAOInventoryEntry& Target = Slot.Inventory->InventoryList.Entries[Slot.Index];
		if (!Slot.Before.Instance && Target.Instance)
		{
			Slot.Inventory->GetOwner()->RemoveReplicatedSubObject(Target.Instance->GetItemCDO());
		}
		Target = Slot.Before;
	}
	for (const FSlot& Slot : Removed)
	{
		Slot.Inventory->InventoryList.Entries[Slot.Index] = Slot.Before;
	}
}

void FAOInventoryChange::Commit()
{
	// 先取消回滚责任，再完整登记所有变化。同步通知即使触发另一次操作也看不到半批返还。
	auto Sources = MoveTemp(Removed);
	auto Targets = MoveTemp(Added);
	check(!Sources.IsEmpty() || !Targets.IsEmpty());
	// 同一实例可能同时从多格移出。保留未选中格的登记，最后一格离开时也只撤销一次。
	TArray<UAOInventoryItemInstance*, TInlineAllocator<1>> Released;
	for (const FSlot& Slot : Sources)
	{
		FAOInventoryEntry& Source = Slot.Inventory->InventoryList.Entries[Slot.Index];
		if (Source.Instance != Slot.Before.Instance && !Released.Contains(Slot.Before.Instance) &&
			!Slot.Inventory->IsItemInstanceReferencedByOtherSlots(Slot.Before.Instance, Slot.Index))
		{
			Slot.Inventory->UpdateReplicatedItemRegistration(Slot.Before.Instance, Slot.Inventory, nullptr);
			Released.Add(Slot.Before.Instance);
		}
		Slot.Inventory->InventoryList.MarkItemDirty(Source);
	}

	// 只有单格置换会同时扣量和入库，原格也可能正是接收格。先记下增量，再让观察者看到最终库存。
	const FSlot From = Sources.IsEmpty() ? FSlot{} : Sources[0];
	FAOInventoryReceiveBatch Received;
	for (const FSlot& To : Targets)
	{
		FAOInventoryEntry& Target = To.Inventory->InventoryList.Entries[To.Index];
		if (!To.Before.Instance)
		{
			To.Inventory->UpdateReplicatedItemRegistration(Target.Instance, nullptr, To.Inventory);
		}
		if (To.Inventory != From.Inventory || To.Index != From.Index)
		{
			To.Inventory->InventoryList.MarkItemDirty(Target);
		}
		FAOInventoryDefinitionEntry& Entry = Received.DefinitionEntries.AddDefaulted_GetRef();
		Entry.ItemDefinitionClass = Target.Instance->ItemDef;
		Entry.Count = Target.StackCount - To.Before.StackCount;
	}

	if (From.Inventory)
	{
		From.Inventory->BroadCastInventoryChange(Sources.Num() == 1 ? From.Index : INDEX_NONE);
	}
	for (const FSlot& To : Targets)
	{
		if (From.Inventory != To.Inventory || From.Index != To.Index)
		{
			To.Inventory->BroadCastInventoryChange(To.Index);
		}
	}
	// 槽位变化通知完毕后，按物品定义合并本次获得的数量。
	if (!Targets.IsEmpty())
	{
		UAOInventoryComponent* Recipient = Targets[0].Inventory;
		TArray<FAOInventoryAcquisitionMessage> Messages;
		Recipient->BuildInventoryAcquisitionMessagesFromReceiveBatch(Received, Messages);
		Recipient->DispatchInventoryAcquisitionMessages(Messages);
	}
}
