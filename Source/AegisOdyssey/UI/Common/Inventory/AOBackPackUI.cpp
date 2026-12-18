// Fill out your copyright notice in the Description page of Project Settings.

#include "AOBackPackUI.h"

#include "AOBackPackSlot.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Components/TextBlock.h"
#include "AegisOdyssey/AbilitySystem/Attributes/Core/AOSurvivalAttributeSet.h"
#include "AegisOdyssey/Inventory/AOBackPackComponent.h"
#include "AegisOdyssey/Inventory/AOInventoryItemInstance.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AOBackPackUI)

void UAOBackPackUI::NativeConstruct()
{
	Super::NativeConstruct();

	if (UMVVM_InventoryMenu* ViewModel = GetInventoryViewModel())
	{
		RefreshInventoryBoxDelegateHandle =
			ViewModel->OnInventoryListChangedDynamic.AddUObject(this, &ThisClass::RefreshInventoryBox);
	}

	RefreshInventoryBox();
	// 已有属性不一定会在打开时重新广播，需要立即填上标题栏。
	RefreshCarryWeightSource();
}

void UAOBackPackUI::NativeDestruct()
{
	if (UMVVM_InventoryMenu* ViewModel = GetInventoryViewModel())
	{
		if (RefreshInventoryBoxDelegateHandle.IsValid())
		{
			ViewModel->OnInventoryListChangedDynamic.Remove(RefreshInventoryBoxDelegateHandle);
		}
	}

	// 两组通知都属于本次显示生命周期。重开时再从当前持有者读值。
	RefreshInventoryBoxDelegateHandle.Reset();
	UnbindCarryWeightSource();
	Super::NativeDestruct();
}

void UAOBackPackUI::SetDisplayContext(const FAOInventoryDisplayContext& InDisplayContext)
{
	// This widget never decides "self or target" by itself.
	// The page injects the current display context, then this panel rebinds to that inventory view model.
	if (UMVVM_InventoryMenu* ViewModel = GetInventoryViewModel())
	{
		if (RefreshInventoryBoxDelegateHandle.IsValid())
		{
			ViewModel->OnInventoryListChangedDynamic.Remove(RefreshInventoryBoxDelegateHandle);
		}
	}

	RefreshInventoryBoxDelegateHandle.Reset();
	DisplayContext = InDisplayContext;

	if (UMVVM_InventoryMenu* ViewModel = GetInventoryViewModel())
	{
		RefreshInventoryBoxDelegateHandle =
			ViewModel->OnInventoryListChangedDynamic.AddUObject(this, &ThisClass::RefreshInventoryBox);
	}

	RefreshInventoryBox();
	// 同一个控件可被自身背包和目标背包复用，标题栏随上下文一起换源。
	RefreshCarryWeightSource();
}

void UAOBackPackUI::RefreshCarryWeightSource()
{
	if (!CurrentWeight && !MaxWeights)
	{
		return;
	}

	// 负重跟随正在展示的背包持有者。没有生存属性的容器保持占位。
	const UAOBackPackComponent* BackPack = GetObservedBackPackComponent();
	UAbilitySystemComponent* ASC = BackPack ? UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(BackPack->GetOwner()) : nullptr;
	if (ASC != CarryWeightSource.Get())
	{
		UnbindCarryWeightSource();
		if (ASC && ASC->GetSet<UAOSurvivalAttributeSet>())
		{
			CarryWeightSource = ASC;
			const auto UpdateReadout = [this](const FOnAttributeChangeData&) { RefreshCarryWeightReadout(); };
			ASC->GetGameplayAttributeValueChangeDelegate(UAOSurvivalAttributeSet::GetCarryWeightAttribute()).AddWeakLambda(this, UpdateReadout);
			ASC->GetGameplayAttributeValueChangeDelegate(UAOSurvivalAttributeSet::GetMaxCarryWeightAttribute()).AddWeakLambda(this, UpdateReadout);
		}
	}

	RefreshCarryWeightReadout();
}

void UAOBackPackUI::UnbindCarryWeightSource()
{
	// 属性委托归 ASC 持有，需要在背包切换或销毁前解除两个观察关系。
	if (UAbilitySystemComponent* ASC = CarryWeightSource.Get())
	{
		ASC->GetGameplayAttributeValueChangeDelegate(UAOSurvivalAttributeSet::GetCarryWeightAttribute()).RemoveAll(this);
		ASC->GetGameplayAttributeValueChangeDelegate(UAOSurvivalAttributeSet::GetMaxCarryWeightAttribute()).RemoveAll(this);
	}
	CarryWeightSource.Reset();
}

void UAOBackPackUI::RefreshCarryWeightReadout()
{
	const UAbilitySystemComponent* ASC = CarryWeightSource.Get();
	const UAOSurvivalAttributeSet* Survival = ASC ? ASC->GetSet<UAOSurvivalAttributeSet>() : nullptr;

	// 属性按克存储。换为千克时最多显示三位小数，以保留单克精度。
	const FText Unavailable = INVTEXT("—");
	FNumberFormattingOptions NumberFormat;
	NumberFormat.MaximumFractionalDigits = 3;

	if (CurrentWeight)
	{
		CurrentWeight->SetText(Survival ? FText::AsNumber(Survival->GetCarryWeight() / 1000.0, &NumberFormat) : Unavailable);
	}
	if (MaxWeights)
	{
		MaxWeights->SetText(Survival
			? FText::Format(NSLOCTEXT("AOInventory", "CarryWeightUnit", "{0} kg"), FText::AsNumber(Survival->GetMaxCarryWeight() / 1000.0, &NumberFormat))
			: Unavailable);
	}
}

void UAOBackPackUI::RefreshInventoryBox()
{
	check(BackPackSlotClass);

	if (DefaultInventoryBox == nullptr)
	{
		return;
	}

	DefaultInventoryBox->ClearChildren();

	if (UAOBackPackComponent* BackPackComponent = GetObservedBackPackComponent())
	{
		const TArray<FAOInventoryEntry> Entries = BackPackComponent->GetInventoryContainer();
		for (int32 i = 0; i < Entries.Num(); i++)
		{
			const FAOInventoryEntry& Entry = Entries[i];
			check(Entry.SlotOwnerComponent);

			UAOBackPackSlot* BackPackSlot = CreateWidget<UAOBackPackSlot>(GetOwningPlayer(), BackPackSlotClass);
			if (BackPackSlot == nullptr)
			{
				continue;
			}

			BackPackSlot->SetSlotContext(i, Entry.SlotOwnerComponent, Entry.Instance);
			BackPackSlot->InInventorySlot = Entry;
			BackPackSlot->InitializeSlot();
			DefaultInventoryBox->AddChild(BackPackSlot);
		}
	}
}

UMVVM_InventoryMenu* UAOBackPackUI::GetInventoryViewModel() const
{
	if (const UAOBackPackComponent* BackPackComponent = GetObservedBackPackComponent())
	{
		return BackPackComponent->GetInventoryViewModel();
	}

	return nullptr;
}

UAOBackPackComponent* UAOBackPackUI::GetObservedBackPackComponent() const
{
	return ResolveBackPackComponentFromDisplayContext(DisplayContext);
}
