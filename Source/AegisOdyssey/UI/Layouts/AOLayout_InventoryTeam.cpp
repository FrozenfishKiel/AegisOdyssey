#include "AOLayout_Inventory.h"
#include "AegisOdyssey/Player/AOMapMarkerComponent.h"
#include "AegisOdyssey/Player/AOTeamComponent.h"
#include "AegisOdyssey/UI/Widgets/Inventory/AOInventoryCharacterPreview.h"
#include "AegisOdyssey/Interaction/Session/AOInteractionSessionModel.h"
#include "AegisOdyssey/Crafting/AOWorkbench.h"
#include "Brushes/SlateNoResource.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBackgroundBlur.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	// 选中项与背包原有的金色高亮保持一致，任务状态由服务器提供。
	const FLinearColor Highlight = FLinearColor::FromSRGBColor(FColor(255,215,139));

	// 单行名称在窄列内省略，避免长名称挤走半径和操作按钮。
	TSharedRef<STextBlock> TeamText(const FString& Value, int32 Size = 17, FLinearColor Color = FLinearColor::White)
	{
		return SNew(STextBlock).Text(FText::FromString(Value)).Font(FCoreStyle::GetDefaultFontStyle("Regular", Size))
			.ColorAndOpacity(Color).OverflowPolicy(ETextOverflowPolicy::Ellipsis).ShadowOffset(FVector2D(1,1)).ShadowColorAndOpacity(FLinearColor(0,0,0,.65f));
	}

	// 同一标点在选择和队列里共用名称，编号可以区分留空或重名的地点。
	FString TeamPlace(const FAOMapMarker& Point)
	{
		return FString::Printf(TEXT("%02d   %s"), Point.Id, Point.Label.IsEmpty() ? TEXT("标点") : *Point.Label.ToString());
	}

	// 直接显示服务器上报的受阻原因，界面不自行估算队员负重或剩余格数。
	FString JobState(EAOJobStatus State)
	{
		switch (State)
		{
		case EAOJobStatus::Working: return TEXT("工作中");
		case EAOJobStatus::Cleared: return TEXT("已清空");
		case EAOJobStatus::Blocked: return TEXT("受阻");
		case EAOJobStatus::MissingTool: return TEXT("缺工具");
		case EAOJobStatus::Overweight: return TEXT("负重不足");
		case EAOJobStatus::NoSpace: return TEXT("空间不足");
		default: return TEXT("等待中");
		}
	}
}

TSharedRef<SWidget> UAOLayout_Inventory::BuildTeamTabs(TSharedRef<SWidget> Menu)
{
	// 菜单持有原背包使用的页签、列表、标题和图标。Slate 按钮只引用这些稳定的画刷。
	if (TeamArt.IsEmpty())
	{
		auto Load = [this](FName Key, FString Path)
		{
			if (!Path.StartsWith(TEXT("/"))) Path = TEXT("/Game/UI/wupinjiemian/") + Path;
			TeamArt.Add(Key).SetResourceObject(LoadObject<UTexture2D>(nullptr, *(Path + TEXT(".") + FPaths::GetCleanFilename(Path))));
		};
		Load("Background",TEXT("tongyongheidi"));
		Load("Header",TEXT("biaotiditu"));
		Load("Navigation",TEXT("yijiqieyeditu"));
		Load("Line",TEXT("yijiqieyehengxian"));
		Load("Selected",TEXT("qieyexuangzhong"));
		Load("Hover",TEXT("qieyexuanting"));
		Load("Marker",TEXT("/Game/InterfaceDarkFantasyHUD/Sprites/Icons_Map/ICON_DarkFantasy_Map_Flag_01_Clean"));
		Load("Play",TEXT("icon_kaishigongzuo"));
		Load("Tab",TEXT("/Game/Games/UI/Input/Art/Glyphs/Keyboard/T_Input_Tab"));
		Load("Axe",TEXT("/Game/Games/UI/InventoryMenu/Art/ItemIcons/Tools/T_ItemIcon_SimpleAxe"));
		Load("Pickaxe",TEXT("/Game/Games/UI/InventoryMenu/Art/ItemIcons/Tools/T_ItemIcon_SimplePickaxe"));
		Load("Plant",TEXT("/Game/Games/UI/InventoryMenu/Art/ItemIcons/Materials/Foraging/T_ItemIcon_Datura"));
		Load("Delete",TEXT("lajitong_moren"));
		Load("DeleteHover",TEXT("lajitong_xuanting"));
		Load("DeletePressed",TEXT("lajitong_anya"));
		RemoveStyle.SetNormal(TeamArt["Delete"]).SetHovered(TeamArt["DeleteHover"]).SetPressed(TeamArt["DeletePressed"]);
		// 用背包物品格的九宫格底图承载长行，四角按原比例保留。
		Load("Slot",TEXT("tongyongdaojukuang_bg"));
		auto& RowBrush = TeamArt["Slot"];
		RowBrush.DrawAs = ESlateBrushDrawType::Box;
		RowBrush.Margin = FMargin(.16f);
		RowBrush.ImageSize = FVector2f(72,72);
		TeamRow.SetNormal(RowBrush).SetHovered(TeamArt["Hover"]).SetPressed(TeamArt["Selected"]);
		TabStyle.SetNormal(FSlateNoResource()).SetHovered(TeamArt["Hover"]).SetPressed(TeamArt["Selected"]);
		SelectedRow = TeamRow;
		SelectedRow.SetNormal(TeamArt["Selected"]);
	}

	// 顶部两页共享原来的 Tab 关窗输入。团队页覆盖蓝图内容但不销毁蓝图，切回时保留背包状态。
	auto Tabs = SNew(SHorizontalBox);
	for (bool bTeam : {false,true})
	{
		auto Label = SNew(SHorizontalBox);
		Label->AddSlot().AutoWidth().VAlign(VAlign_Center)[TeamText(bTeam ? TEXT("团队管理") : TEXT("物品"),21)];
		if (!bTeam) Label->AddSlot().AutoWidth().Padding(12,0,0,0)
			[SNew(SBox).WidthOverride(48).HeightOverride(40)[SNew(SImage).Image(&TeamArt["Tab"])]];
		Tabs->AddSlot().AutoWidth()
		[
			SNew(SBox).WidthOverride(256).HeightOverride(90)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SImage).Image(&TeamArt["Selected"]).Visibility_Lambda([this,bTeam]{
					return (Team.IsValid() == bTeam) ? EVisibility::HitTestInvisible : EVisibility::Hidden; })]
				// 页签响应鼠标，键盘焦点留给背包。否则点击常驻页签后 Tab 会被 Slate 用于焦点导航。
				+ SOverlay::Slot()[SNew(SButton).IsFocusable(false).ButtonStyle(&TabStyle).HAlign(HAlign_Center).VAlign(VAlign_Center).ContentPadding(FMargin(0,20,0,0))
					.OnClicked_Lambda([this,bTeam]{ if (Team.IsValid()!=bTeam) ShowTeam(bTeam); return FReply::Handled(); })[Label]]
			]
		];
	}
	return SNew(SOverlay).Visibility(EVisibility::SelfHitTestInvisible)
		+ SOverlay::Slot()[SAssignNew(ItemsPage,SBox).Visibility(EVisibility::SelfHitTestInvisible)[Menu]]
		+ SOverlay::Slot()
		[
			SAssignNew(TeamPage,SBox).Visibility(EVisibility::Collapsed)
		]
		+ SOverlay::Slot().VAlign(VAlign_Top)
		[
			SAssignNew(MenuTabs,SBox).HeightOverride(84)
			[
				SNew(SOverlay).Visibility(EVisibility::SelfHitTestInvisible)
				+ SOverlay::Slot()[SNew(SImage).Image(&TeamArt["Navigation"]).Visibility(EVisibility::HitTestInvisible)]
				+ SOverlay::Slot().VAlign(VAlign_Bottom)[SNew(SBox).HeightOverride(2)[SNew(SImage).Image(&TeamArt["Line"])]]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom)[Tabs]
			]
		];
}

void UAOLayout_Inventory::ShowTeam(bool bOpen)
{
	// 先释放旧监听。关窗、切页、设施接手都不保留上次未保存的草稿。
	if (Team.IsValid()) Team->OnChanged.RemoveAll(this);
	if (Locations.IsValid()) Locations->OnListChanged.RemoveAll(this);
	Team.Reset();
	Locations.Reset();
	SelectedMember = INDEX_NONE;
	DraftJob.Reset();
	DraftMarker = 0;
	if (!TeamPage) return;
	MenuTabs->SetVisibility(InteractionSessionModel ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible);
	if (bOpen && GetOwningPlayer() && !InteractionSessionModel)
	{
		Team = GetOwningPlayer()->FindComponentByClass<UAOTeamComponent>();
		Locations = GetOwningPlayer()->FindComponentByClass<UAOMapMarkerComponent>();
		Team->OnChanged.AddUObject(this, &ThisClass::RefreshTeam, true);
		Locations->OnListChanged.AddUObject(this, &ThisClass::RefreshTeam, true);
	}
	// 角色预览只在普通物品页采集，团队页与工作台不需要后台渲染角色。
	if (WBP_ShowCharacterWindow)
		WBP_ShowCharacterWindow->SetPreviewActive(IsActivated() && !Team.IsValid() &&
			(!InteractionSessionModel || !Cast<AAOWorkbench>(InteractionSessionModel->GetInteractableActor())));
	// 先准备整页内容，再切换可见性，避免页签已选中却露出场景。
	RefreshTeam();
	ItemsPage->SetVisibility(Team.IsValid() ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible);
	TeamPage->SetVisibility(Team.IsValid() ? EVisibility::Visible : EVisibility::Collapsed);
}

void UAOLayout_Inventory::RefreshTeam(bool bFromNotification)
{
	// 按钮先确认点击，再释放鼠标。已确认的选择可以立刻更新，只有外部通知才需要保护按住的控件。
	if (bFromNotification && FSlateApplication::Get().HasAnyMouseCaptor())
	{
		if (PendingTeamRefresh.IsValid()) return;
		// 松手后在 Slate 测量控件前换内容。等到绘制时才重建会让新列表在第一帧没有尺寸。
		PendingTeamRefresh = FSlateApplication::Get().OnPreTick().AddWeakLambda(this, [this](float)
		{
			if (!FSlateApplication::Get().HasAnyMouseCaptor()) RefreshTeam();
		});
		return;
	}
	// 点击、松手和关窗都在此撤销等待。一次读取覆盖其间的全部变化，旧回调不能再重建菜单。
	if (PendingTeamRefresh.IsValid())
	{
		if (FSlateApplication::IsInitialized()) FSlateApplication::Get().OnPreTick().Remove(PendingTeamRefresh);
		PendingTeamRefresh.Reset();
	}
	if (!TeamPage) return;
	if (!Team.IsValid() || !Locations.IsValid())
	{
		TeamPage->SetContent(SNullWidget::NullWidget);
		return;
	}
	// 保留队员、工种、地点和半径草稿。标点被删时退回选点，重新选点才重置半径。
	const auto& Members = Team->GetMembers();
	FAOMapMarker Point;
	if (!Locations->TryGetMarker(DraftMarker, Point)) DraftMarker = 0;
	const TCHAR* Names[] = {TEXT("伐木"),TEXT("采矿"),TEXT("采集")};
	const FName Icons[] = {"Axe","Pickaxe","Plant"};
	auto Picture = [this](FName Key, int Size, FLinearColor Tint = FLinearColor::White)
	{
		return SNew(SBox).WidthOverride(Size).HeightOverride(Size)[SNew(SImage).Image(&TeamArt[Key]).ColorAndOpacity(Tint)];
	};
	auto Header = [this](const FString& Title)
	{
		return SNew(SBox).HeightOverride(42)[SNew(SBorder).BorderImage(&TeamArt["Header"]).Padding(FMargin(19,0)).VAlign(VAlign_Center)[TeamText(Title,20)]];
	};
	auto Action = [this](TSharedRef<SWidget> Label, TFunction<void()> Click, bool bSelected = false)
	{
		return SNew(SBox).HeightOverride(68)
			[SNew(SButton).IsFocusable(false).ButtonStyle(bSelected ? &SelectedRow : &TeamRow).VAlign(VAlign_Center).ContentPadding(FMargin(18,0))
			.OnClicked_Lambda([Click]{ Click(); return FReply::Handled(); })[Label]];
	};

	// 在固定设计尺寸下等比适配，队伍和标点可滚动，十项安排始终同时可见。
	auto Roster = SNew(SScrollBox);
	auto List = SNew(SVerticalBox);
	auto Draft = SNew(SVerticalBox);
	auto Body = SNew(SHorizontalBox);
	Body->AddSlot().FillWidth(.85f)[SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0,0,0,16)[Header(TEXT("队员"))]
		+ SVerticalBox::Slot().FillHeight(1)[Roster]];
	Body->AddSlot().FillWidth(1.7f).Padding(54,0)[List];
	Body->AddSlot().FillWidth(1.05f)[Draft];
	TeamPage->SetContent(SNew(SOverlay)
		+ SOverlay::Slot()[SNew(SBackgroundBlur).BlurStrength(28.f)]
		+ SOverlay::Slot()[SNew(SImage).Image(&TeamArt["Background"])]
		+ SOverlay::Slot().Padding(0,105,0,0)[SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
			[SNew(SBox).WidthOverride(1920).HeightOverride(970).Padding(FMargin(88,55,88,62))[Body]]]);

	if (!Members.Num()) Roster->AddSlot()[TeamText(TEXT("暂无队员"))];
	// 行只捕获本次入队的编号，名单发生增减时仍然指向原队员。
	for (const auto& Ally : Members)
	{
		const auto* Active = Ally.Orders.FindByPredicate([](const auto& O){ return O.Status == EAOJobStatus::Working; });
		Roster->AddSlot().Padding(0,0,0,6)[Action(SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1)[TeamText(Ally.DisplayName.ToString(),19)]
			+ SHorizontalBox::Slot().AutoWidth()[TeamText(Active ? Names[int32(Active->Job)] : TEXT("待命"),16,Highlight)],
			[this,Id=Ally.Id]{ SelectedMember=Id; DraftJob.Reset(); DraftMarker=0; RefreshTeam(); },Ally.Id==SelectedMember)];
	}
	const auto* Selected = Team->FindMember(SelectedMember);
	if (!Selected)
	{
		SelectedMember = INDEX_NONE;
		DraftJob.Reset();
		DraftMarker = 0;
		return;
	}
	const auto& Orders = Selected->Orders;
	List->AddSlot().AutoHeight().Padding(0,0,0,16)[Header(FString::Printf(TEXT("工作队列     %d / %d"),Orders.Num(),FAOTeamMember::Capacity))];
	// 所有行动都按稳定工作编号撤销，前面删除一项也不会误删另一项。
	for (int32 Index=0; Index<FAOTeamMember::Capacity; ++Index)
	{
		auto Row = SNew(SHorizontalBox);
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,18,0)[TeamText(FString::Printf(TEXT("%02d"),Index+1),15,Highlight)];
		const bool bActive = Orders.IsValidIndex(Index) && Orders[Index].Status==EAOJobStatus::Working;
		List->AddSlot().AutoHeight().Padding(0,0,0,6)
			[SNew(SBox).HeightOverride(70)[SNew(SBorder).BorderImage(bActive ? &SelectedRow.Normal : &TeamRow.Normal)
				.Padding(FMargin(16,0,6,0)).VAlign(VAlign_Center)[Row]]];
		if (!Orders.IsValidIndex(Index)) continue;
		const auto& Order = Orders[Index];
		FAOMapMarker Place;
		Locations->TryGetMarker(Order.MarkerId,Place);
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center)[Picture(Icons[int32(Order.Job)],48)];
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(10,0,24,0)[TeamText(Names[int32(Order.Job)])];
		Row->AddSlot().FillWidth(1).VAlign(VAlign_Center)[TeamText(TeamPlace(Place),16,FLinearColor::FromSRGBColor(Place.Color))];
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(12,0,26,0)[TeamText(FString::Printf(TEXT("%d 米"),Order.Radius),16)];
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center)[TeamText(JobState(Order.Status),16,bActive ? Highlight : FLinearColor::White)];
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(16,0,6,0)[SNew(SBox).WidthOverride(62).HeightOverride(32)
			[SNew(SButton).IsFocusable(false).ButtonStyle(&RemoveStyle).OnClicked_Lambda([this,Id=Order.Id]{
				if (Team.IsValid()) Team->ServerRemoveOrder(SelectedMember,Id);
				// 本机已收到的删除结果随点击一起显示。远端仍等服务器同步队列，不提前移除行。
				if (PendingTeamRefresh.IsValid()) RefreshTeam();
				return FReply::Handled(); })]];
	}
	const bool bFull = Orders.Num() >= FAOTeamMember::Capacity;
	Draft->AddSlot().AutoHeight().Padding(0,0,0,16)[Header(bFull ? TEXT("工作队列已满") : TEXT("安排工作"))];
	if (bFull) return;

	// 每步都保留已选对象，点已选行即可回到对应选择，不需要额外弹窗。
	for (EAOJob Job : {EAOJob::Logging, EAOJob::Mining, EAOJob::Foraging})
	{
		if (DraftJob && *DraftJob != Job) continue;
		Draft->AddSlot().AutoHeight().Padding(0,0,0,6)[Action(SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[Picture(Icons[int32(Job)],54)]
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(18,0)[TeamText(Names[int32(Job)],19)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[TeamText(DraftJob ? TEXT("更改") : TEXT(""),15,Highlight)],
			[this,Job]{
				if (DraftJob) DraftJob.Reset();
				else DraftJob=Job;
				DraftMarker=0;
				RefreshTeam();
			}, DraftJob.IsSet())];
	}
	if (!DraftJob) return;

	Draft->AddSlot().AutoHeight().Padding(0,30,0,14)[Header(DraftMarker ? TEXT("工作地点") : TEXT("选择标点"))];
	auto Places = SNew(SScrollBox);
	if (!DraftMarker)
	{
		Draft->AddSlot().FillHeight(1)[Places];
		if (Locations->GetMarkers().IsEmpty()) Places->AddSlot().Padding(16,12)[TeamText(TEXT("暂无标点"),16)];
	}
	for (const auto& Place : Locations->GetMarkers())
	{
		if (DraftMarker && Place.Id != DraftMarker) continue;
		const auto Color = FLinearColor::FromSRGBColor(Place.Color);
		auto Button = Action(SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[Picture("Marker",42,Color)]
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(10,0)[TeamText(TeamPlace(Place),17,Color)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[TeamText(DraftMarker ? TEXT("更改") : TEXT(""),15,Highlight)],
			[this,Id=Place.Id]{
				DraftMarker=DraftMarker ? 0 : Id;
				DraftRadius=10;
				RefreshTeam();
			},DraftMarker!=0);
		if (DraftMarker) Draft->AddSlot().AutoHeight()[Button];
		else Places->AddSlot().Padding(0,0,0,6)[Button];
	}
	if (!DraftMarker) return;

	// 半径只修改当前草稿。拖动直接预览数值，加减按钮可逐米微调，不回写地点。
	Draft->AddSlot().AutoHeight().Padding(0,36,0,16)[Header(TEXT("工作半径"))];
	auto Radius = SNew(SHorizontalBox);
	Draft->AddSlot().AutoHeight()[Radius];
	for (int Delta : {-1,1})
	{
		if (Delta>0) Radius->AddSlot().FillWidth(1).HAlign(HAlign_Center).VAlign(VAlign_Center)
			[SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular",25)).ColorAndOpacity(Highlight)
				.Text_Lambda([this]{ return FText::FromString(FString::Printf(TEXT("%d 米"),DraftRadius)); })];
		Radius->AddSlot().AutoWidth()[SNew(SBox).WidthOverride(76).HeightOverride(60)
			[SNew(SButton).IsFocusable(false).ButtonStyle(&TeamRow).HAlign(HAlign_Center).VAlign(VAlign_Center).ContentPadding(0)
				.OnClicked_Lambda([this,Delta]{
					DraftRadius=FMath::Clamp(DraftRadius+Delta, FAOWorkOrder::MinRadius, FAOWorkOrder::MaxRadius);
					return FReply::Handled();
				})[TeamText(Delta>0 ? TEXT("+") : TEXT("−"),24)]]];
	}
	Draft->AddSlot().AutoHeight().Padding(8,22)[SNew(SSlider).IsFocusable(false).MinValue(FAOWorkOrder::MinRadius).MaxValue(FAOWorkOrder::MaxRadius)
		.StepSize(1).SliderHandleColor(Highlight).Value_Lambda([this]{return float(DraftRadius);})
		.OnValueChanged_Lambda([this](float Value){ DraftRadius=FMath::RoundToInt(Value); })];
	Draft->AddSlot().AutoHeight().Padding(0,20,0,0)[Action(SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1).HAlign(HAlign_Right).Padding(0,0,12,0)[Picture("Play",38)]
		+ SHorizontalBox::Slot().FillWidth(1.55f).VAlign(VAlign_Center)[TeamText(TEXT("保存工作"),19,Highlight)],
		[this]{
			// 本地服务器可能在请求中立即广播。先摘下草稿，防止重入刷新仍显示已提交的内容。
			if (!Team.IsValid() || !DraftJob || !DraftMarker) return;
			const EAOJob Job = *DraftJob;
			const int32 Id = DraftMarker;
			DraftJob.Reset();
			DraftMarker=0;
			Team->ServerAddOrder(SelectedMember,Job,Id,DraftRadius);
			RefreshTeam();
		})];
}
