// Fill out your copyright notice in the Description page of Project Settings.


#include "AOHUDLayout.h"
#include "AOMap.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SOverlay.h"
#include "Components/ProgressBar.h"

#include "Input/CommonUIInputTypes.h"
#include "AOHUD.h"
#include "AOHUDViewModelComponent.h"
#include "AOInteractionSessionWidget.h"
#include "CommonUIExtensions.h"
#include "AegisOdyssey/AOGameplayTags.h"
#include "AegisOdyssey/Interaction/AOInteractionSessionComponent.h"
#include "AegisOdyssey/Crafting/Components/AOCraftingComponent.h"
#include "AegisOdyssey/Interaction/Session/AOInteractionSessionModel.h"
#include "AegisOdyssey/UI/ViewModel/MVVM_ItemHoverTooltip.h"
#include "AegisOdyssey/UI/Widgets/HUD/AOItemHoverTooltipWidget.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AOHUDLayout)

UAOHUDLayout::UAOHUDLayout(const FObjectInitializer& InObjectInitializer)
{
}

void UAOHUDLayout::NativeOnInitialized()
{
	// 输入跟随 CommonUI 当前活动层，打开菜单后不把选点点击送给角色。
	Super::NativeOnInitialized();

	RegisterUIActionBinding(FBindUIActionArgs(FUIActionTag::ConvertChecked(AOGameplayTags::UI_ACTION_MAP),
		false, FSimpleDelegate::CreateWeakLambda(this, [this]
		{
			UCommonUIExtensions::PushContentToLayer_ForPlayer(GetOwningLocalPlayer(), AOGameplayTags::UI_LAYER_MENU, UAOMapMenu::StaticClass());
		})));
	RegisterUIActionBinding(FBindUIActionArgs(FUIActionTag::ConvertChecked(AOGameplayTags::UI_ACTION_MARK_POSITION),
		false, FSimpleDelegate::CreateWeakLambda(this, [this]
		{
			if (MiniMap) MiniMap->MarkAim();
		})));

	RegisterUIActionBinding(FBindUIActionArgs(
		FUIActionTag::ConvertChecked(AOGameplayTags::UI_ACTION_ESCAPE),
		false,
		FSimpleDelegate::CreateUObject(this, &ThisClass::HandleEscapeAction)));

	RegisterUIActionBinding(FBindUIActionArgs(
		FUIActionTag::ConvertChecked(AOGameplayTags::UI_ACTION_INVENTORY),
		false,
		FSimpleDelegate::CreateUObject(this, &ThisClass::HandleInventoryMenuAction)));

	EnsureItemHoverTooltipWidget();
	BindInteractionSessionComponent();
}

TSharedRef<SWidget> UAOHUDLayout::RebuildWidget()
{
	// 先让蓝图建立原有控件树。实机才需要取景，右上角为罗盘伸出底图的尖角保留空间。
	const TSharedRef<SWidget> HUD = Super::RebuildWidget();
	if (IsDesignTime() || !GetOwningPlayer()) return HUD;
	if (!MiniMap) MiniMap = CreateWidget<UAOMapView>(GetOwningPlayer());
	MiniMap->SetVisibility(ESlateVisibility::HitTestInvisible);
	return SNew(SOverlay).Visibility(EVisibility::SelfHitTestInvisible)
		+ SOverlay::Slot()[HUD]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(0, 46, 46, 0)
		[SNew(SBox).WidthOverride(228).HeightOverride(228).Visibility(EVisibility::HitTestInvisible)[MiniMap->TakeWidget()]];
}

void UAOHUDLayout::NativeConstruct()
{
	Super::NativeConstruct();
	if (!SurvivalStatusRow)
	{
		return;
	}

	// 游戏 HUD 挂载可能早于 ASC 就绪。先订阅持久的 ViewModel，再用已有快照设置首帧。
	UMVVM_HUD* ViewModel = GetHUDViewModel();
	SurvivalStatusSource = ViewModel;
	const UE::FieldNotification::FFieldId Field = UMVVM_HUD::FFieldNotificationClassDescriptor::SurvivalStatus;
	if (ViewModel)
	{
		SurvivalStatusChangedHandle = ViewModel->AddFieldValueChangedDelegate(
			Field, INotifyFieldValueChanged::FFieldValueChangedDelegate::CreateUObject(this, &ThisClass::UpdateSurvivalStatus));
	}
	UpdateSurvivalStatus(ViewModel, Field);
}

void UAOHUDLayout::NativeDestruct()
{
	// 只移除自己的订阅，避免重新挂载后同一属性变更刷新多次。
	if (UMVVM_HUD* ViewModel = SurvivalStatusSource.Get())
	{
		ViewModel->RemoveFieldValueChangedDelegate(
			UMVVM_HUD::FFieldNotificationClassDescriptor::SurvivalStatus, SurvivalStatusChangedHandle);
	}
	SurvivalStatusChangedHandle.Reset();
	SurvivalStatusSource.Reset();
	Super::NativeDestruct();
}

void UAOHUDLayout::UpdateSurvivalStatus(UObject* Source, UE::FieldNotification::FFieldId /*FieldId*/)
{
	const UMVVM_HUD* ViewModel = Cast<UMVVM_HUD>(Source);
	const FAOHUDSurvivalStatus* Status = ViewModel ? &ViewModel->GetSurvivalStatus() : nullptr;
	const bool bHasStats = Status && Status->bAvailable;
	SurvivalStatusRow->SetVisibility(bHasStats ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (!bHasStats)
	{
		return;
	}

	// 负重填充表达已占用容量。没有可用上限时保持空底板，超出上限时保持满格。
	if (CarryWeightMeter)
	{
		const float Capacity = Status->MaxCarryWeightKg;
		CarryWeightMeter->SetPercent(Capacity > 0.f ? FMath::Clamp(Status->CarryWeightKg / Capacity, 0.f, 1.f) : 0.f);
	}

	// 饱食和水分属性范围为 0 到 100，图标填充需要对应的 0 到 1 比例。
	if (SatietyMeter)
	{
		SatietyMeter->SetPercent(FMath::Clamp(Status->Satiety / 100.f, 0.f, 1.f));
	}
	if (HydrationMeter)
	{
		HydrationMeter->SetPercent(FMath::Clamp(Status->Hydration / 100.f, 0.f, 1.f));
	}
}

void UAOHUDLayout::BindInteractionSessionComponent()
{
	if (BoundInteractionSessionComponent && InteractionSessionChangedHandle.IsValid())
	{
		BoundInteractionSessionComponent->GetOnCurrentSessionChanged().Remove(InteractionSessionChangedHandle);
		InteractionSessionChangedHandle.Reset();
	}

	BoundInteractionSessionComponent = nullptr;

	if (APlayerController* OwningPlayerController = GetOwningPlayer())
	{
		if (UAOInteractionSessionComponent* SessionComponent = OwningPlayerController->FindComponentByClass<UAOInteractionSessionComponent>())
		{
			BoundInteractionSessionComponent = SessionComponent;
			InteractionSessionChangedHandle = SessionComponent->GetOnCurrentSessionChanged().AddUObject(
				this, &ThisClass::HandleCurrentInteractionSessionChanged);

			HandleCurrentInteractionSessionChanged(SessionComponent->GetCurrentSessionModel());
		}
	}
}

void UAOHUDLayout::HandleEscapeAction()
{
	if (ensure(!EscapeMenuClass.IsNull()))
	{
		UCommonUIExtensions::PushStreamedContentToLayer_ForPlayer(
			GetOwningLocalPlayer(),
			AOGameplayTags::UI_LAYER_MENU,
			EscapeMenuClass);
	}
}

void UAOHUDLayout::HandleInventoryMenuAction()
{
	if (!ensure(!InventoryMenuClass.IsNull()))
	{
		return;
	}

	// 背包界面需要拿到实际实例，后续对象交互才能选择“复用这份已经打开的界面”。
	// 因此这里改为先同步取到类，再走可返回实例的 PushContentToLayer_ForPlayer。
	if (TSubclassOf<UCommonActivatableWidget> InventoryMenuWidgetClass = InventoryMenuClass.LoadSynchronous())
	{
		if (UCommonActivatableWidget* NewWidget = UCommonUIExtensions::PushContentToLayer_ForPlayer(
			GetOwningLocalPlayer(),
			AOGameplayTags::UI_LAYER_MENU,
			InventoryMenuWidgetClass))
		{
			if (UAOInteractionSessionWidget* InteractionWidget = Cast<UAOInteractionSessionWidget>(NewWidget))
			{
				ActiveInventoryMenuWidget = InteractionWidget;
			}
		}
	}
}

void UAOHUDLayout::HandleCurrentInteractionSessionChanged(UAOInteractionSessionModel* NewSessionModel)
{
	if (const APawn* Pawn = GetOwningPlayerPawn())
	{
		if (UAOCraftingComponent* Crafting = Pawn->FindComponentByClass<UAOCraftingComponent>())
		{
			Crafting->OnCraftingObservationChanged.Broadcast();
		}
	}
	// UI 的打开行为发生在玩家客户端，但 push 什么界面由对象侧会话决定。
	if (!NewSessionModel)
	{
		CloseCurrentInteractionWidget();
		return;
	}

	TSubclassOf<UCommonActivatableWidget> SessionWidgetClass = NewSessionModel->GetSessionWidgetClass();
	if (!SessionWidgetClass)
	{
		CloseCurrentInteractionWidget();
		return;
	}

	// 如果对象交互想复用当前已经打开的背包布局，就直接把会话绑定到这份现成实例上。
	if (ActiveInventoryMenuWidget && ActiveInventoryMenuWidget->IsActivated() &&
		ActiveInventoryMenuWidget->GetClass() == SessionWidgetClass)
	{
		ActiveInteractionWidget = ActiveInventoryMenuWidget;
		bIsActiveInteractionWidgetOwnedBySession = false;
		ActiveInteractionWidget->SetInteractionSessionModel(NewSessionModel);
		return;
	}

	// 如果当前已经有同类交互界面，就直接改绑会话，不再重复 push。
	if (ActiveInteractionWidget && ActiveInteractionWidget->IsActivated() &&
		ActiveInteractionWidget->GetClass() == SessionWidgetClass)
	{
		ActiveInteractionWidget->SetInteractionSessionModel(NewSessionModel);
		return;
	}

	CloseCurrentInteractionWidget();

	if (UCommonActivatableWidget* NewWidget = UCommonUIExtensions::PushContentToLayer_ForPlayer(
		GetOwningLocalPlayer(),
		AOGameplayTags::UI_LAYER_MENU,
		SessionWidgetClass))
	{
		if (UAOInteractionSessionWidget* InteractionWidget = Cast<UAOInteractionSessionWidget>(NewWidget))
		{
			ActiveInteractionWidget = InteractionWidget;
			bIsActiveInteractionWidgetOwnedBySession = true;
			InteractionWidget->SetInteractionSessionModel(NewSessionModel);
		}
	}
}

void UAOHUDLayout::CloseCurrentInteractionWidget()
{
	if (!ActiveInteractionWidget)
	{
		return;
	}

	UAOInteractionSessionWidget* WidgetToClose = ActiveInteractionWidget;
	WidgetToClose->SetInteractionSessionModel(nullptr);

	// 只有确实由交互会话主动 push 出来的界面，才在会话结束时一起关掉。
	// 如果只是复用了 Tab 已经打开的背包布局，会话结束时只清掉会话绑定，背包界面本身继续留给玩家。
	if (bIsActiveInteractionWidgetOwnedBySession)
	{
		WidgetToClose->DeactivateWidget();
	}

	ActiveInteractionWidget = nullptr;
	bIsActiveInteractionWidgetOwnedBySession = false;
}

UMVVM_HUD* UAOHUDLayout::GetHUDViewModel() const
{
	if (const ULocalPlayer* OwningLocalPlayer = GetOwningLocalPlayer())
	{
		if (APlayerController* SourcePC = OwningLocalPlayer->GetPlayerController(GetWorld()))
		{
			if (UAOHUDViewModelComponent* HUDViewModelComponent = AAOHUD::FindHUDOwnedComponent<UAOHUDViewModelComponent>(SourcePC))
			{
				return HUDViewModelComponent->GetHUDMVVM();
			}
		}
	}

	return nullptr;
}

UMVVM_ItemHoverTooltip* UAOHUDLayout::GetItemHoverTooltipViewModel() const
{
	if (const UMVVM_HUD* HUDViewModel = GetHUDViewModel())
	{
		return HUDViewModel->GetItemHoverTooltipViewModel();
	}

	return nullptr;
}

void UAOHUDLayout::EnsureItemHoverTooltipWidget()
{
	if (IsValid(ActiveItemHoverTooltipWidget) || ItemHoverTooltipWidgetClass == nullptr || GetOwningPlayer() == nullptr)
	{
		return;
	}

	UMVVM_ItemHoverTooltip* TooltipViewModel = GetItemHoverTooltipViewModel();
	if (TooltipViewModel == nullptr)
	{
		return;
	}

	ActiveItemHoverTooltipWidget = CreateWidget<UAOItemHoverTooltipWidget>(GetOwningPlayer(), ItemHoverTooltipWidgetClass);
	if (ActiveItemHoverTooltipWidget == nullptr)
	{
		return;
	}

	ActiveItemHoverTooltipWidget->SetTooltipViewModel(TooltipViewModel);
	ActiveItemHoverTooltipWidget->InitializeForTooltip();
	ActiveItemHoverTooltipWidget->AddToViewport(1100);
}
