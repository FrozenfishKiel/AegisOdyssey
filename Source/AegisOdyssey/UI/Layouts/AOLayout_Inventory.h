// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "AegisOdyssey/UI/AOInteractionSessionWidget.h"
#include "Styling/SlateTypes.h"
#include "AOLayout_Inventory.generated.h"

class AAOWorkbench;
class SScrollBox;
class UAOCraftingPanelWidget;
class UAOInventoryComponent;
class UAOInventoryCharacterPreview;
class UUniformGridPanel;
class UAOInventoryPageUI;
class UAOInteractionSessionModel;
class SBox;
class UAOTeamComponent;
class UAOMapMarkerComponent;
enum class EAOJob : uint8;

// 库存主布局。
// 当前正式制造 UI 就挂在这个布局里，作为库存界面的一部分被承载和刷新。
UCLASS()
class AEGISODYSSEY_API UAOLayout_Inventory : public UAOInteractionSessionWidget
{
	GENERATED_BODY()

public:
	virtual void NativeOnInitialized() override;
	// 每次启用先回到物品页，恢复当前角色和设施的库存观察。
	virtual void NativeOnActivated() override;

	// 返回当前库存布局里承载的制造面板。
	UFUNCTION(BlueprintPure, Category = "AO|Inventory UI")
	UAOCraftingPanelWidget* GetCraftingPanelWidget() const { return CraftingPanelWidget; }

protected:
	// 在既有菜单两列之间承载设施库存，顶部加入团队页签，保留蓝图原有控件与输入。
	virtual TSharedRef<SWidget> RebuildWidget() override;
	// 菜单停用时解除队伍、地点与设施库存的订阅。
	virtual void NativeOnDeactivated() override;
	// 释放本布局持有的面板引用，允许菜单和角色一起退出场景。
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;
	// 只接收玩家拖到原料区的背包或快捷栏物品，其余拖放交给原有菜单。
	virtual bool NativeOnDrop(const FGeometry& Geometry, const FDragDropEvent& Event, UDragDropOperation* Operation) override;
	// 根据会话目标切换库存来源，普通背包和其他容器不显示设施面板。
	virtual void HandleInteractionSessionChanged(UAOInteractionSessionModel* NewSessionModel) override;

private:
	// 用背包现有美术创建分页和团队内容区，保留原蓝图布局及输入。
	TSharedRef<SWidget> BuildTeamTabs(TSharedRef<SWidget> Menu);
	// 切换时绑定或释放队伍和地点观察，回到物品页时丢弃未保存的选择。
	void ShowTeam(bool bOpen);
	// 按已确认的选择立即构建当前步骤。队伍和标点通知需避开正在进行的点击或拖动。
	void RefreshTeam(bool bFromNotification = false);

	// 物品页的显示容器，切到团队时停掉物品页命中与预览。
	TSharedPtr<SBox> ItemsPage;
	// 团队页的内容容器，只有打开时才构建队员和工作行。
	TSharedPtr<SBox> TeamPage;
	// 等待本次鼠标操作结束的刷新订阅。团队页只登记一份，刷新前或离开页面时撤销。
	FDelegateHandle PendingTeamRefresh;
	// 顶部选项区，设施交互期间隐藏以保留原有操作。
	TSharedPtr<SBox> MenuTabs;
	// 当前观察的玩家队伍，菜单关闭时解除绑定。
	TWeakObjectPtr<UAOTeamComponent> Team;
	// 当前观察的玩家标点簿，移动和删除地点时负责刷新草稿。
	TWeakObjectPtr<UAOMapMarkerComponent> Locations;
	// 正在查看的入队编号。成员离队后旧草稿不会转交给列表中的下一人。
	int32 SelectedMember = INDEX_NONE;
	// 玩家在本次派工选中的类别，选择后才列出可用标点。
	TOptional<EAOJob> DraftJob;
	// 尚未保存的地点编号，失效时退回到选择标点。
	int32 DraftMarker = 0;
	// 仅用于这一次派工的半径，单位米。保存时交服务端验证和写入。
	int32 DraftRadius = 10;
	// 团队页借用的物品栏纹理。由菜单持有，避免滚动和刷新时反复加载。
	UPROPERTY(Transient)
	TMap<FName, FSlateBrush> TeamArt;
	// 列表行沿用背包的正常、悬停、按下三种效果。
	UPROPERTY(Transient)
	FButtonStyle TeamRow;
	// 当前选项使用已有选中底纹，让选中和悬停可区分。
	UPROPERTY(Transient)
	FButtonStyle SelectedRow;
	// 物品与团队共用页签的悬停和按下反馈。
	UPROPERTY(Transient)
	FButtonStyle TabStyle;
	// 删除安排使用物品栏已有的垃圾桶按钮。
	UPROPERTY(Transient)
	FButtonStyle RemoveStyle;

	void HandleInventoryMenuAction();
	void RefreshInventoryPageContext();

	// 切换背包中央的角色预览和设施库存，并清理上一会话的库存订阅。
	void BindStationInventories(AAOWorkbench* Station);

	// 普通背包中央的角色展示区，由菜单蓝图提供。进入设施时让出位置和鼠标操作范围。
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UAOInventoryCharacterPreview> WBP_ShowCharacterWindow;

	// 设施库存面板由本布局创建，只在设施会话内填充。格子较多时可滚动查看。
	TSharedPtr<SScrollBox> StationSlots;
	// 原料区的拖放范围。绑定设施时记录，分区刷新沿用同一面板，切换或关闭会话时清空。
	TWeakPtr<SWidget> InputDropZone;
	// 面板订阅的库存来源。换会话时逐一解除监听，避免界面延长建筑或角色的寿命。
	TArray<TWeakObjectPtr<UAOInventoryComponent>> ObservedStationInventories;
	// 中央区域使用 Slate，原料和成品各由一个 UMG 面板持有容器格。布局在切换或关闭会话时释放它们。
	UPROPERTY(Transient)
	TArray<TObjectPtr<UUniformGridPanel>> StationGrids;
	// 设施分区标题沿用库存页标题纹理，由布局保管供各分区共用。
	UPROPERTY(Transient)
	FSlateBrush StationHeading;

protected:
	// 交互会话感知停在库存布局层。
	// 具体展示谁的库存，仍然交给库存页自己根据当前会话去取数。
	UPROPERTY(BlueprintReadWrite, meta = (BindWidgetOptional))
	TObjectPtr<UAOInventoryPageUI> InventoryPageWidget = nullptr;

	// 库存布局层只负责承载角色制造面板。
	// 不在这里重新管理制造状态真相。
	UPROPERTY(BlueprintReadWrite, meta = (BindWidgetOptional))
	TObjectPtr<UAOCraftingPanelWidget> CraftingPanelWidget = nullptr;
};
