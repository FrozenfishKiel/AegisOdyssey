// Fill out your copyright notice in the Description page of Project Settings.

#include "AOLayout_Inventory.h"

#include "Input/CommonUIInputTypes.h"
#include "AegisOdyssey/AOGameplayTags.h"
#include "AegisOdyssey/Crafting/AOWorkbench.h"
#include "AegisOdyssey/Crafting/Components/AOCraftingComponent.h"
#include "AegisOdyssey/Equipment/AOQuickBarComponent.h"
#include "AegisOdyssey/Interaction/AOInteractionSessionComponent.h"
#include "AegisOdyssey/Interaction/Session/AOInteractionSessionModel.h"
#include "AegisOdyssey/Inventory/AOBackPackComponent.h"
#include "AegisOdyssey/Inventory/AOInventoryItemInstance.h"
#include "AegisOdyssey/UI/Common/Inventory/AOContainerSlot.h"
#include "Components/UniformGridPanel.h"
#include "AegisOdyssey/UI/Widgets/Inventory/AOInventoryCharacterPreview.h"
#include "AegisOdyssey/UI/Widgets/Inventory/AOInventoryPageUI.h"
#include "Blueprint/DragDropOperation.h"
#include "Engine/Texture2D.h"
#include "GameFramework/Pawn.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AOLayout_Inventory)

void UAOLayout_Inventory::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	RegisterUIActionBinding(FBindUIActionArgs(
		FUIActionTag::ConvertChecked(AOGameplayTags::UI_ACTION_INVENTORY),
		false,
		FSimpleDelegate::CreateUObject(this, &ThisClass::HandleInventoryMenuAction)));
}

void UAOLayout_Inventory::NativeOnActivated()
{
	// 保留原库存页的初始化顺序。若菜单先于会话打开，等会话回调再接入设施。
	Super::NativeOnActivated();
	// 每次打开都从物品页开始，不沿用上次关窗时的未保存指令。
	ShowTeam(false);
	RefreshInventoryPageContext();
	BindStationInventories(InteractionSessionModel ? Cast<AAOWorkbench>(InteractionSessionModel->GetInteractableActor()) : nullptr);
}

void UAOLayout_Inventory::HandleInteractionSessionChanged(UAOInteractionSessionModel* NewSessionModel)
{
	// 已打开的背包可直接切换到设施，关闭会话后也可能继续留在屏幕上。
	Super::HandleInteractionSessionChanged(NewSessionModel);
	// 设施会话接手原菜单时让出页签与物品操作区。
	ShowTeam(false);
	RefreshInventoryPageContext();
	BindStationInventories(NewSessionModel ? Cast<AAOWorkbench>(NewSessionModel->GetInteractableActor()) : nullptr);
}

TSharedRef<SWidget> UAOLayout_Inventory::RebuildWidget()
{
	// 原布局左侧是配方和队列，右侧是装备与背包。只在中间留白处等比缩放设施格，
	// 外层不接收命中，普通菜单和面板外的拖放仍由原来的控件处理。
	const TSharedRef<SWidget> Menu = Super::RebuildWidget();
	if (IsDesignTime()) return Menu;
	return BuildTeamTabs(SNew(SOverlay).Visibility(EVisibility::SelfHitTestInvisible)
		+ SOverlay::Slot()[Menu]
		+ SOverlay::Slot()
		[
			SNew(SConstraintCanvas).Visibility(EVisibility::SelfHitTestInvisible)
			+ SConstraintCanvas::Slot().Anchors(FAnchors(0.25f, 0.13f, 0.59f, 0.88f)).Offset(FMargin(0))
			[
				SNew(SScaleBox).Stretch(EStretch::ScaleToFit).Visibility(EVisibility::SelfHitTestInvisible)
				[
					SNew(SBox).WidthOverride(588).HeightOverride(808).Visibility(EVisibility::SelfHitTestInvisible)
					[
						SAssignNew(StationSlots, SScrollBox).Visibility(EVisibility::Collapsed)
					]
				]
			]
		]);
}

void UAOLayout_Inventory::NativeOnDeactivated()
{
	// 关闭时只清掉未保存的界面选择，已经下达的安排继续执行。
	ShowTeam(false);
	// 先停止显示与订阅，再让父类关闭会话。设施自行管理生产进度。
	BindStationInventories(nullptr);
	Super::NativeOnDeactivated();
}

void UAOLayout_Inventory::ReleaseSlateResources(bool bReleaseChildren)
{
	// 场景切换时不保证先收到正常关窗通知，重复解绑也是安全的。
	BindStationInventories(nullptr);
	// 场景切换也要解除团队事件，释放两页内容。
	ShowTeam(false);
	TeamPage.Reset();
	ItemsPage.Reset();
	MenuTabs.Reset();
	StationSlots.Reset();
	Super::ReleaseSlateResources(bReleaseChildren);
}

void UAOLayout_Inventory::BindStationInventories(AAOWorkbench* Station)
{
	// 每个会话有自己的观察范围。切换时一并清除拖放区域、滚动位置和旧分区里的格子。
	for (const auto& Source : ObservedStationInventories)
	{
		if (Source.IsValid()) Source->OnInventoryObservedChanged.RemoveAll(this);
	}
	ObservedStationInventories.Reset();
	InputDropZone.Reset();
	StationGrids.Reset();
	// 设施和普通背包共享中央区域。关闭时也会传空，只有仍激活的普通背包才需要预览。
	if (WBP_ShowCharacterWindow)
		WBP_ShowCharacterWindow->SetPreviewActive(IsActivated() && !Station);
	if (!StationSlots) return;
	StationSlots->ClearChildren();
	StationSlots->ScrollToStart();
	StationSlots->SetVisibility(EVisibility::Collapsed);

	APawn* Pawn = GetOwningPlayerPawn();
	if (!IsActivated() || !IsValid(Pawn) || !IsValid(Station) ||
		!Station->GetInputInventory() || !Station->GetOutputInventory()) return;

	// 纹理已经随背包蓝图引入，第一次打开生产设施时沿用同一份资源。
	if (!StationHeading.GetResourceObject())
	{
		StationHeading.SetResourceObject(LoadObject<UTexture2D>(nullptr, TEXT("/Game/UI/wupinjiemian/biaotiditu.biaotiditu")));
	}

	// 与箱子共用已有格子蓝图，UMG 父面板提供同区选择范围。布局只负责分区标题和拖入区域。
	static const FSoftClassPath SlotPath(TEXT("/Game/Games/Interaction/Container/Chest/UI/WBP_ChestUISlot.WBP_ChestUISlot_C"));
	UClass* SlotClass = SlotPath.TryLoadClass<UAOContainerSlot>();
	if (!SlotClass) return;

	// 原料和成品独立更新，生产入库不能清掉玩家在另一区的勾选。离开会话时统一解除两个订阅。
	StationSlots->SetVisibility(EVisibility::Visible);
	auto AddSection = [this, Station, SlotClass](const FText& Title, UAOInventoryComponent* Area)
	{
		UUniformGridPanel* Panel = NewObject<UUniformGridPanel>(this);
		StationGrids.Add(Panel);
		Panel->SetMinDesiredSlotWidth(94.f);
		Panel->SetMinDesiredSlotHeight(82.f);
		const auto Heading = SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold", 18));
		StationSlots->AddSlot().Padding(0, 4)
		[
			SNew(SBorder).BorderImage(&StationHeading).Padding(FMargin(16, 3))[Heading]
		];
		const auto Grid = Panel->TakeWidget();
		StationSlots->AddSlot().HAlign(HAlign_Left)[Grid];
		if (Area == Station->GetInputInventory()) InputDropZone = Grid;

		// 先按容量补齐或移除格子，再用本区最新内容更新计数。正常存取复用原格，不重建整张菜单。
		auto Refresh = [Area, Panel, Heading, Title, SlotClass]()
		{
			const int32 Capacity = Area->GetInventorySlotCount();
			const int32 Occupied = UAOContainerSlot::RefreshStationSlots(*Panel, *Area, SlotClass, 6);
			Heading->SetText(FText::Format(NSLOCTEXT("Station", "Capacity", "{0}     {1} / {2}"),
				Title, FText::AsNumber(Occupied), FText::AsNumber(Capacity)));
		};
		ObservedStationInventories.Add(Area);
		Area->OnInventoryObservedChanged.AddWeakLambda(this, Refresh);
		Refresh();
	};
	AddSection(NSLOCTEXT("Station", "Ingredients", "原料"), Station->GetInputInventory());
	AddSection(NSLOCTEXT("Station", "Products", "成品"), Station->GetOutputInventory());
}

bool UAOLayout_Inventory::NativeOnDrop(const FGeometry& Geometry, const FDragDropEvent& Event, UDragDropOperation* Operation)
{
	// 转换到当前屏幕上的原料区，不能用设计尺寸推算命中。沿用背包拖放负载取出真实来源。
	const auto Grid = InputDropZone.Pin();
	const auto* Dragged = Operation ? Cast<UAOInventoryUI>(Operation->Payload) : nullptr;
	UAOInventoryComponent* Source = nullptr;
	UAOInventoryItemInstance* Item = nullptr;
	int32 Index = INDEX_NONE;
	// 只允许本人背包或快捷栏拖入可见原料格。滚出视口的格子仍保有布局坐标，不能只测格子。
	const auto& Pointer = Event.GetScreenSpacePosition();
	if (Grid && StationSlots && StationSlots->GetCachedGeometry().IsUnderLocation(Pointer) &&
		Grid->GetCachedGeometry().IsUnderLocation(Pointer) && Dragged &&
		Dragged->TryResolveInventorySlotContext(Source, Index, Item) && Source && Source->GetOwner() == GetOwningPlayerPawn() &&
		(Source->IsA<UAOBackPackComponent>() || Source->IsA<UAOQuickBarComponent>()))
	{
		// 按当前会话目标和拖动格里的实例核对投料请求，换过物品时不转移新货。
		auto* Station = InteractionSessionModel ? Cast<AAOWorkbench>(InteractionSessionModel->GetInteractableActor()) : nullptr;
		const auto* Entry = Source->GetInventoryEntryAtSlot(Index);
		auto* Crafting = GetOwningPlayerPawn()->FindComponentByClass<UAOCraftingComponent>();
		return Station && Entry && Item && Entry->Instance == Item && Crafting &&
			Crafting->RequestStationTransfer(Station, Source, Index);
	}
	return Super::NativeOnDrop(Geometry, Event, Operation);
}

void UAOLayout_Inventory::HandleInventoryMenuAction()
{
	DeactivateWidget();
}

void UAOLayout_Inventory::RefreshInventoryPageContext()
{
	if (InventoryPageWidget != nullptr)
	{
		InventoryPageWidget->RefreshInventoryPageContexts();
	}
}
