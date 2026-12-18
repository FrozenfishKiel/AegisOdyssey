#pragma once

#include "Blueprint/UserWidget.h"
#include "AOInteractionList.generated.h"

class UMVVM_HUD;
class UAOInteractionComponent;
class UMaterialInterface;
class UTexture2D;

// 玩家附近的交互提示。只绘制可见部分，不创建逐项按钮，不保存目标 Actor 或接管输入。
UCLASS()
class AEGISODYSSEY_API UAOInteractionList : public UUserWidget
{
	GENERATED_BODY()
public:
	// 复用物品栏、标题和按键图集现有纹理，随控件类一起加载。
	UAOInteractionList(const FObjectInitializer& Initializer);
	// 将 HUD 快照和当前角色的本地进度作为只读来源，角色结束时不阻止回收。
	void Observe(UMVVM_HUD* ViewModel, UAOInteractionComponent* Interaction);
	// 按最新快照准备可复用的图标，决定保留原操作的位置、整列的位置，或重新居中。
	void PrepareLayout(bool bKeepRow, bool bRecenter);
private:
	// 为一份原始贴图建立本列表专用的采样画刷。材质未加载时仍可显示原图。
	FSlateBrush MakeIconBrush(UTexture2D* Texture);
	// 在可见区域绘制分组和操作，让键帽与进度跟随选中行，返回本次最高图层。
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull,
		FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override;

	// 本地 HUD 的操作快照，失效后停止绘制，避免复活时仍显示前一个角色的目标。
	TWeakObjectPtr<UMVVM_HUD> Model;
	// 本角色的长按读数来源，只影响当前行的进度，不用于触发完成。
	TWeakObjectPtr<UAOInteractionComponent> Source;
	// 上帧列表起点在视口中的高度比例。手动换行保留它，只有焦点越过可见范围才滚动。
	mutable TOptional<float> ColumnTop;
	// 上帧高亮行的相对高度。列表增减时用它对齐同一操作，无需持有旧对象或整份列表。
	mutable TOptional<float> FocusTop;
	// 小尺寸图标的局部采样材质。按键和物品图标复用它，不改变背包等其他入口的贴图设置。
	UPROPERTY()
	TObjectPtr<UMaterialInterface> IconMaterial;
	// 当前候选中每种图标的绘制资源，列表更新时增减。重复物品共用一份，移出列表后释放引用。
	UPROPERTY(Transient)
	TMap<TObjectPtr<UTexture2D>, FSlateBrush> ItemBrushes;
	// 操作行的普通底纹，按物品格原图的角半径延展。
	UPROPERTY()
	FSlateBrush RowBackground;
	// 选中行的半透明底和细描边，由列表绘制在当前操作下方，禁用时也保留焦点。
	UPROPERTY()
	FSlateBrush Focus;
	// 多项操作共用的对象标题底图，取自背包标题。
	UPROPERTY()
	FSlateBrush Heading;
	// 交互动作的项目键帽，由本地玩家选中行显示。
	UPROPERTY()
	FSlateBrush Key;
	// 多项操作时使用项目滚轮图标，单项无需提示切换。
	UPROPERTY()
	FSlateBrush Wheel;
	// 现有 HUD 填充纹理，按本次长按完成比例裁定宽度。
	UPROPERTY()
	FSlateBrush Fill;
};
