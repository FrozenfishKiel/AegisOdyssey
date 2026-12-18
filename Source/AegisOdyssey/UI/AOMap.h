#pragma once

#include "AOActivatableWidget.h"
#include "AegisOdyssey/Player/AOMapMarkerComponent.h"
#include "AOMap.generated.h"

class SEditableTextBox;
class SVerticalBox;
class UAOMapMenu;
class UMaterialInstanceDynamic;
class USceneCaptureComponent2D;

// HUD 和展开地图均朝北。初次显示、缩放和浏览中心越出缓存时取景，标点和朝向单独绘制。
UCLASS()
class UAOMapView : public UUserWidget
{
	GENERATED_BODY()
public:
	// 载入绘制底图和圆形外框的材质，以及工程已有的玩家、选中与输入图标。
	UAOMapView(const FObjectInitializer& Initializer);
	// 由 HUD 在游戏视角调用，使用准星命中的水平位置快速创建一个标点。
	void MarkAim();

	// 展开地图的交互归属。小地图不绑定菜单，只跟随玩家且不接收指针事件。
	TWeakObjectPtr<UAOMapMenu> Menu;
	// 当前画面中心的世界坐标，单位厘米。HUD 跟随玩家，全屏时由左键拖动、列表选点和回到玩家操作更新。
	FVector2D Center = FVector2D::ZeroVector;

private:
	// 开始观察本地标点提交结果，允许玩家在原地转向时实时查看朝向。
	virtual void NativeConstruct() override;
	// 移出视口时释放本世界的取景组件和对应的材质实例，并解除失败反馈。
	virtual void NativeDestruct() override;
	// 根据实际像素尺寸缓存地表颜色与深度，移动时保持取景采样格稳定并向材质提供精确的可见范围。
	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;
	// 在圆形 HUD 或全屏地图上按界面尺寸独立绘制视向、标点和读数，返回最高绘制层。
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull,
		FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override;
	// 中键按指针位置请求标点，左键只开始区分拖动和单击。
	virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	// 持有鼠标并越过拖动阈值后，让图上的地物跟随指针平移。
	virtual FReply NativeOnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override;
	// 左键松开时释放捕获，仅对未拖动的旗子单击打开编辑。
	virtual FReply NativeOnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override;
	// 展开地图以当前视图中心缩放，保留选中项。
	virtual FReply NativeOnMouseWheel(const FGeometry& Geometry, const FPointerEvent& Event) override;
	// 按视口高度统一两轴比例，横向屏幕更宽时多显示两侧地形，不拉伸距离。
	FVector2D Project(FVector Location, FVector2D Size) const;
	// 短暂提示选点失败，不覆盖已有的有效地点。
	void Reject();

	// 左键按下时的屏幕像素位置。进入平移后改记上个事件的位置，边界折返无需抵消越界距离。
	FVector2D LastPointer = FVector2D::ZeroVector;
	// 本次鼠标捕获是否已经进入平移。按下时清空，一旦开始拖动就不再触发旗子单击。
	bool bPanning = false;

	// 本地玩家的标点来源。菜单和 HUD 都只通过它读写本局地点。
	TWeakObjectPtr<UAOMapMarkerComponent> Source;
	// 当前视图独享的地形取景器。颜色和深度来自同一帧，视野超出缓存时补拍，随视图卸载注销。
	UPROPERTY(Transient)
	TObjectPtr<USceneCaptureComponent2D> Capture;
	// 当前视图独立的地形样式与取景范围。随取景器创建和释放，避免全屏缩放改变小地图。
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Surface;
	// 竖直方向可见的世界距离，单位厘米。展开时滚轮可变更，HUD 保持固定比例。
	double Span = 6000;
	// 上次失败提示的结束时刻，使用实时时间，不受游戏速度影响。
	double ErrorUntil = 0;
	// 视图所需的项目图标和底图材质。按用途查找，各分辨率共用原资产。
	UPROPERTY()
	TMap<FName, FSlateBrush> Art;
};

// CommonUI 菜单层持有尚未提交的编辑内容，关闭或取消不会把预览位置写进工作系统。
UCLASS()
class UAOMapMenu : public UAOActivatableWidget
{
	GENERATED_BODY()
public:
	// 设置菜单输入模式，载入背包标题和项目图标，配置面板与按钮的视觉反馈。
	UAOMapMenu(const FObjectInitializer& Initializer);
	// 从地图旗子或列表进入已有标点编辑，忽略已经失效的编号。
	void Choose(int32 Id);
	// 在地图上按中键时，移动模式更新草稿位置，普通模式直接创建带编号的标点。
	void MarkAt(FVector2D Position);

	// 当前已有地点的编辑副本，地图用它预览位置与颜色。更改只有按下保存后才提交。
	TOptional<FAOMapMarker> Draft;

private:
	// 底图占满菜单，标点面板和操作提示只覆盖各自所在区域。
	virtual TSharedRef<SWidget> RebuildWidget() override;
	// 每次打开都以当前玩家为中心，订阅本人的标点变化。
	virtual void NativeOnActivated() override;
	// 返回游戏前清掉未保存的编辑，解除对玩家的订阅。
	virtual void NativeOnDeactivated() override;
	// 地图先获得键盘焦点，输入框在玩家点击后接管打字。
	virtual UWidget* NativeGetDesiredFocusTarget() const override;
	// 允许按地图键或退出键返回，改名时不把字母输入误当快捷键。
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	// 取消草稿或收到已提交的列表，回到正常浏览。
	void Browse();
	// 根据浏览或编辑状态组装当前可用操作。
	void RefreshPanel();

	// 全屏地图视图，菜单让它在点选和浏览列表时展示同一草稿。
	UPROPERTY(Transient)
	TObjectPtr<UAOMapView> View;
	// 本地玩家的标点簿。菜单激活时取回，关闭后不再接收列表通知。
	TWeakObjectPtr<UAOMapMarkerComponent> Source;
	// 当前是否等待重新选址。开启后下一次中键只改变草稿，取消时恢复已保存位置。
	bool bMoving = false;
	// 右侧列表或编辑表单的宿主。内容只在操作状态或标点集合变化时重建。
	TSharedPtr<SVerticalBox> Panel;
	// 玩家当前正在使用的名称输入框，编辑时用它识别打字焦点。
	TWeakPtr<SEditableTextBox> NameBox;
	// 列表与编辑按钮的交互样式。菜单持有制作队列行底、悬停与按下画刷，供每次重建表单时复用。
	UPROPERTY()
	FButtonStyle ActionStyle;
	// 菜单的标题、面板与操作图标。由菜单统一持有，列表和编辑表单重建时仍可复用。
	UPROPERTY()
	TMap<FName, FSlateBrush> Art;
};
