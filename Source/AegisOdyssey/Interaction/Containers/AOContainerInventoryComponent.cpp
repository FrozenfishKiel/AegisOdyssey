// Fill out your copyright notice in the Description page of Project Settings.

#include "AOContainerInventoryComponent.h"
#include "AegisOdyssey/Inventory/AOInventoryChange.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AOContainerInventoryComponent)

UAOContainerInventoryComponent::UAOContainerInventoryComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetIsReplicatedByDefault(true);
}

void UAOContainerInventoryComponent::BeginPlay()
{
	Super::BeginPlay();

	if (GetOwner() && GetOwner()->HasAuthority())
	{
		InitializeOrRefreshInventorySlots();
	}
}

void UAOContainerInventoryComponent::InitializeOrRefreshInventorySlots()
{
	Super::InitializeOrRefreshInventorySlots();

	if (InventoryList.Entries.Num() < NumSlots)
	{
		InventoryList.Entries.Reserve(NumSlots);
		for (int32 i = InventoryList.Entries.Num(); i < NumSlots; ++i)
		{
			FAOInventoryEntry Entry(this);
			InventoryList.Entries.Emplace(Entry);
		}

		InventoryList.MarkArrayDirty();
	}
}

bool UAOContainerInventoryComponent::InitializeDrop(const TArray<FAOInventoryEntry>& Contents,
	const FAOInventoryReceiveBatch& Overflow)
{
	// 每堆存货占一格，不沿用建筑中的格号。额外返还按各自堆叠上限预留空格，实际入袋时仍可并入存货。
	if (!HasAuthority() || !InventoryList.Entries.IsEmpty() || !Overflow.InstanceEntries.IsEmpty())
	{
		return false;
	}
	int64 Required = Contents.Num();
	for (const FAOInventoryDefinitionEntry& Entry : Overflow.DefinitionEntries)
	{
		if (!Entry.ItemDefinitionClass || Entry.Count <= 0)
		{
			return false;
		}
		const int32 Limit = GetMaxStackCountForDefinition(*Entry.ItemDefinitionClass.GetDefaultObject());
		Required += FMath::DivideAndRoundUp<int64>(Entry.Count, Limit);
	}
	if (Required <= 0 || Required > MAX_int32)
	{
		return false;
	}
	NumSlots = static_cast<int32>(Required);
	InitializeOrRefreshInventorySlots();

	// 旧建筑还可能因移除失败而保留。此处只建立归新容器所有的副本，不能提前扣源格或改原实例的持有者。
	for (int32 Index = 0; Index < Contents.Num(); ++Index)
	{
		const FAOInventoryEntry& Source = Contents[Index];
		if (!IsValid(Source.Instance) || !Source.Instance->GetItemCDO() || Source.StackCount <= 0)
		{
			return false;
		}
		FAOInventoryEntry& Target = InventoryList.Entries[Index];
		Target.Instance = CopyStackToOwner(Source, *GetOwner());
		Target.StackCount = Source.StackCount;
		UpdateReplicatedItemRegistration(Target.Instance, nullptr, this);
		InventoryList.MarkItemDirty(Target);
	}
	if (!Overflow.IsEmpty())
	{
		FAOInventoryChange Receipt;
		if (!Receipt.PrepareReceipt(*this, Overflow))
		{
			return false;
		}
		Receipt.Commit();
	}
	return true;
}
