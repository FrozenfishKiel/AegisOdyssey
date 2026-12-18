// Fill out your copyright notice in the Description page of Project Settings.


#include "AOQuickBarComponent.h"
#include "AegisOdyssey/Inventory/AOInventoryChange.h"
#include "AegisOdyssey/Inventory/AOInventoryItemDefinition.h"
#include "NativeGameplayTags.h"
#include "AegisOdyssey/AOGameplayTags.h"
#include "AegisOdyssey/Character/AOHeroComponent.h"
#include "Components/GameFrameworkComponentManager.h"
#include "AegisOdyssey/Inventory/AOInventoryIteminstance.h"
#include "GameFramework/Pawn.h"
#include "AegisOdyssey/UI/ViewModel/Inventory/MVVM_InventoryMenu.h"
#include "Net/UnrealNetwork.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AOQuickBarComponent)

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_Input_QuickSlotSelect, "Input.QuickSlotSelect");
const FName UAOQuickBarComponent::NAME_ActorFeatureName("QuickBar");

UAOQuickBarComponent::UAOQuickBarComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetIsReplicatedByDefault(true);
	ActivateSlotIndex = 0;

	// QuickBar 现在允许作为统一入包的前置尝试目标。
	// 真正的“先试 QuickBar，失败再回退到其他库存组件”选择逻辑仍然收口在 AOInventoryStatics。
	bAllowUnifiedInventoryIntake = true;
}

void UAOQuickBarComponent::BeginPlay()
{
	Super::BeginPlay();
	ensure(TryToChangeInitState(AOGameplayTags::InitState_Spawned));
	// 和背包同理，AI 的 PawnExt 初始化推进可能早于 QuickBar 自己的 BeginPlay。
	// 这里必须在打完 Spawned 后立刻补一次默认初始化，避免快捷栏槽位骨架没有真正建起来。
	CheckDefaultInitialization();
}

void UAOQuickBarComponent::BroadCastInventoryChange(const int32 ChangedIndex)
{
	Super::BroadCastInventoryChange(ChangedIndex);
	NotifyLocalQuickBarViewModelChanged();
}

void UAOQuickBarComponent::RefreshSlotUseAfterCommit()
{
	Super::RefreshSlotUseAfterCommit();
	RefreshSelectedItem(false);
}

void UAOQuickBarComponent::OnActorInitStateChanged(const FActorInitStateChangedParams& Params)
{
	IGameFrameworkInitStateInterface::OnActorInitStateChanged(Params);
	if (Params.FeatureName == UAOHeroComponent::NAME_ActorFeatureName)
	{
		if (Params.FeatureState == AOGameplayTags::InitState_DataInitialized)
		{
		}
	}
}

void UAOQuickBarComponent::HandleChangeInitState(
	UGameFrameworkComponentManager* Manager,
	FGameplayTag CurrentState,
	FGameplayTag DesiredState)
{
	if (CurrentState == AOGameplayTags::InitState_DataInitialized && DesiredState == AOGameplayTags::InitState_GameplayReady)
	{
		InitializeParams();
		if (HasAuthority())
		{
			InitializeOrRefreshInventorySlots();
		}
	}
}

void UAOQuickBarComponent::CheckDefaultInitialization()
{
	IGameFrameworkInitStateInterface::CheckDefaultInitialization();

	static const TArray<FGameplayTag> StateChain = {
		AOGameplayTags::InitState_Spawned,
		AOGameplayTags::InitState_DataAvailable,
		AOGameplayTags::InitState_DataInitialized,
		AOGameplayTags::InitState_GameplayReady
	};

	ContinueInitStateChain(StateChain);
}

void UAOQuickBarComponent::OnRegister()
{
	Super::OnRegister();
	RegisterInitStateFeature();
}

void UAOQuickBarComponent::SetActivateIndex_Implementation(int32 NewIndex)
{
	UE_LOG(LogTemp, Log, TEXT("UAOQuickBarComponent::SetActivateIndex: NewIndex = %d"), NewIndex);

	if (!HasAuthority() || !InventoryList.Entries.IsValidIndex(NewIndex))
	{
		return;
	}

	// 从背包进入的选址也随新选择结束。普通持续装备仍沿用其原有的手持生命周期。
	if (HeldSource != this && HeldItem && HeldItem->IsHeldUseBoundToSelection())
	{
		ReleaseHeldItem();
	}

	if (ActivateSlotIndex != NewIndex)
	{
		const int32 OldIndex = ActivateSlotIndex;
		ActivateSlotIndex = NewIndex;
		if (HeldSource == this && HeldSlot == OldIndex)
		{
			ReleaseHeldItem();
		}
	}
	RefreshSelectedItem(true);
}

void UAOQuickBarComponent::CycleActiveSlotForward()
{
	if (NumSlots <= 0)
	{
		return;
	}

	int32 NewIndex = 0;
	if (ActivateSlotIndex == INDEX_NONE)
	{
		NewIndex = 0;
	}
	else
	{
		NewIndex = ActivateSlotIndex + 1;
		if (NewIndex >= NumSlots)
		{
			NewIndex = 0;
		}
	}

	SetActivateIndex(NewIndex);
}

void UAOQuickBarComponent::CycleActiveSlotBackward()
{
	if (NumSlots <= 0)
	{
		return;
	}

	int32 NewIndex = NumSlots - 1;
	if (ActivateSlotIndex == INDEX_NONE)
	{
		NewIndex = NumSlots - 1;
	}
	else
	{
		NewIndex = ActivateSlotIndex - 1;
		if (NewIndex < 0)
		{
			NewIndex = NumSlots - 1;
		}
	}

	SetActivateIndex(NewIndex);
}

void UAOQuickBarComponent::RefreshSelectedItem(bool bExplicitUse)
{
	if (!InventoryList.Entries.IsValidIndex(ActivateSlotIndex))
	{
		SelectedItem.Reset();
		return;
	}
	FAOInventoryEntry& Entry = InventoryList.Entries[ActivateSlotIndex];
	UAOInventoryItemInstance* Item = Entry.StackCount > 0 ? Entry.Instance.Get() : nullptr;
	if (!bExplicitUse && SelectedItem.Get() == Item)
	{
		return;
	}
	SelectedItem = Item;
	if (Item && Item->GetQuickBarUse() == EAOQuickBarUse::Held)
	{
		UseHeldSlot(*this, ActivateSlotIndex, bExplicitUse);
	}
	else if (Item && bExplicitUse && Item->GetQuickBarUse() == EAOQuickBarUse::OnSelect)
	{
		TryUseItemAtSlot(ActivateSlotIndex);
	}
}

bool UAOQuickBarComponent::UseHeldSlot(UAOInventoryComponent& Source, int32 SlotIndex, bool bToggle)
{
	APawn* Pawn = Cast<APawn>(GetOwner());
	const FAOInventoryEntry* Entry = Source.GetInventoryEntryAtSlot(SlotIndex);
	if (!HasAuthority() || !Pawn || Source.GetOwner() != Pawn || !Entry || !Entry->Instance || Entry->StackCount <= 0)
	{
		return false;
	}
	UAOInventoryItemInstance* Item = Entry->Instance;
	if (Item->GetQuickBarUse() != EAOQuickBarUse::Held || !Item->CanUseFromInventory(*Entry, Pawn))
	{
		return false;
	}
	if (HeldSource == &Source && HeldSlot == SlotIndex && HeldItem == Item)
	{
		if (bToggle)
		{
			ReleaseHeldItem();
		}
		return true;
	}

	ReleaseHeldItem();
	// Releasing equipment can synchronously change a slot through an ability or feature.
	Entry = Source.GetInventoryEntryAtSlot(SlotIndex);
	if (HeldItem || !Entry || Entry->Instance != Item || Entry->StackCount <= 0)
	{
		return false;
	}
	HeldSource = &Source;
	HeldSlot = SlotIndex;
	HeldItem = Item;
	Item->BeginHeldUse(Pawn);
	return true;
}

bool UAOQuickBarComponent::ReserveHeldUnit(const UAOInventoryItemInstance& Expected, FAOInventoryChange& Change,
	TSubclassOf<UAOInventoryItemDefinition> Replacement) const
{
	// 只核对当前源格；同一个实例可能同时出现在多个格，按实例反查会扣错堆叠。
	UAOInventoryComponent* Source = HeldSource.Get();
	const auto* Entry = Source ? Source->GetInventoryEntryAtSlot(HeldSlot) : nullptr;
	if (!HasAuthority() || HeldItem != &Expected || !Entry || Entry->Instance != HeldItem)
	{
		return false;
	}
	// 建造只扣手中一件。容器装填还需要为成品留位置，由同一次库存变动核对净重和可用格。
	return Replacement ? Change.PrepareExchange(*Entry, 1, *GetOwner(), Replacement)
		: Change.PrepareRemoval(*Source, HeldSlot, 1);
}

void UAOQuickBarComponent::ValidateHeldSlotFrom(const UAOInventoryComponent& Source)
{
	if (HeldSource != &Source)
	{
		return;
	}
	const FAOInventoryEntry* Slot = Source.GetInventoryEntryAtSlot(HeldSlot);
	if (!Slot || Slot->Instance != HeldItem || Slot->StackCount <= 0)
	{
		ReleaseHeldItem();
	}
}

void UAOQuickBarComponent::ReleaseHeldItem()
{
	if (UAOInventoryItemInstance* Previous = HeldItem)
	{
		HeldItem = nullptr;
		HeldSource.Reset();
		HeldSlot = INDEX_NONE;
		Previous->EndHeldUse(CastChecked<APawn>(GetOwner()));
	}
}

void UAOQuickBarComponent::OnRep_HeldItem(UAOInventoryItemInstance* Previous)
{
	if (Previous != HeldItem)
	{
		APawn* Pawn = CastChecked<APawn>(GetOwner());
		if (Previous)
		{
			Previous->EndHeldUse(Pawn);
		}
		if (HeldItem)
		{
			HeldItem->BeginHeldUse(Pawn);
		}
	}
}

void UAOQuickBarComponent::InitializeParams()
{
	Super::InitializeParams();
	if (!QuickBarViewModel && GetOwner()->HasAuthority())
	{
		QuickBarViewModel = NewObject<UMVVM_InventoryMenu>(this);
		AddReplicatedSubObject(QuickBarViewModel);
		MARK_PROPERTY_DIRTY_FROM_NAME(UAOQuickBarComponent, QuickBarViewModel, this);
	}
}

void UAOQuickBarComponent::InitializeOrRefreshInventorySlots()
{
	Super::InitializeOrRefreshInventorySlots();

	// 初始化快捷栏槽位。
	if (InventoryList.Entries.Num() < NumSlots)
	{
		InventoryList.Entries.Reserve(NumSlots);
		for (int32 i = 0; i < NumSlots; i++)
		{
			FAOInventoryEntry Entry(this);
			InventoryList.Entries.Emplace(Entry);
		}
		InventoryList.MarkArrayDirty();
		NotifyLocalQuickBarViewModelChanged();
	}
}

void UAOQuickBarComponent::GetLifetimeReplicatedProps(TArray<class FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ThisClass, ActivateSlotIndex);
	DOREPLIFETIME(ThisClass, HeldItem);
	DOREPLIFETIME_CONDITION_NOTIFY(ThisClass, QuickBarViewModel, COND_None, REPNOTIFY_Always);
}

void UAOQuickBarComponent::BroadCastInventoryAddOnClient(const TArrayView<int32> AddIndices, int32 FinalSize, const TArray<FAOInventoryEntry>& TargetList)
{
	NotifyLocalQuickBarViewModelChanged();
}

void UAOQuickBarComponent::BroadCastInventoryChangeOnClient(const TArrayView<int32> ChangedIndices, int32 FinalSize)
{
	NotifyLocalQuickBarViewModelChanged();
}

void UAOQuickBarComponent::BroadCastInventoryRemoveOnClient(const TArrayView<int32> RemovedIndices, int32 FinalSize)
{
	NotifyLocalQuickBarViewModelChanged();
}

void UAOQuickBarComponent::OnRep_QuickBarViewModel()
{
}

void UAOQuickBarComponent::NotifyLocalQuickBarViewModelChanged() const
{
	if (QuickBarViewModel)
	{
		QuickBarViewModel->OnQuickBarListChangedDynamic.Broadcast();
	}
}
