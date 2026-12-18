#pragma once

#include "CommonUserWidget.h"
#include "PreviewScene.h"
#include "AOInventoryCharacterPreview.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UMeshComponent;
class USceneCaptureComponent2D;
class UTextureRenderTarget2D;

// 背包只展示本机玩家身上已经可见的外观。预览世界只有绘制组件，不生成第二个游戏角色。
UCLASS()
class AEGISODYSSEY_API UAOInventoryCharacterPreview : public UCommonUserWidget
{
	GENERATED_BODY()

public:
	// 普通背包启用独立预览，切到设施或关窗时释放画面和场景。重复请求不重置当前朝向。
	void SetPreviewActive(bool bActive);

protected:
	// 在背包可见时同步当前角色和挂件，按显示大小取景。仅同角色、同尺寸的相邻帧参与抗锯齿。
	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;
	// 把本窗口的取景结果按边缘覆盖率叠在背包上，返回使用的最高图层。
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull,
		FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override;
	// 处理场景切换等没有走正常关窗流程的情况。
	virtual void NativeDestruct() override;
	// 仅在预览区域按下左键时接管本次拖动。
	virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	// 按横向位移改变预览模型朝向，不旋转玩家或关卡相机。
	virtual FReply NativeOnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override;
	// 松开左键后交还鼠标，保留玩家最后看到的角度。
	virtual FReply NativeOnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override;

private:
	// 首次显示时建立本窗口的灯光、相机、取景目标和历史缩图，场景不依赖特定人物蓝图。
	void CreatePreviewScene();

	// 关窗或失去受控角色时释放预览资源，保留窗口自己的交互状态。
	void ReleasePreviewScene();

	// 按实机挂接关系同步部件、姿势与材质，返回容纳整套外观需要的水平视角（度）。
	float SyncAppearance(const APawn& Pawn);

	// 仅本窗口使用的布光环境。背包负责开关它，关闭后连同模型和灯光一起释放。
	TUniquePtr<FPreviewScene> Scene;

	// 实机部件和显示副本的对应关系。预览场景持有副本，弱键不会延长已卸下装备或旧角色的寿命。
	TMap<TWeakObjectPtr<UMeshComponent>, UMeshComponent*> DisplayMeshes;

	// 玩家查看外观时选取的水平角度。只由窗口拖动改变，换装时保留，关窗后回到正面。
	float PreviewYaw = 0.f;

	// 取景画面的合成规则。窗口蓝图指定 UI 材质，让半透明轮廓与背包底图自然衔接。
	UPROPERTY(EditDefaultsOnly, Category = "Preview")
	TObjectPtr<UMaterialInterface> PortraitMaterial;

	// 当前窗口独享的合成材质。取景时绑定本帧和可用的前帧画面，让 UI 降低运动区域的历史权重。
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Portrait;

	// 上一帧所属的角色。窗口用弱引用判断控制对象是否变更，换人时丢弃旧采样，不延长角色寿命。
	TWeakObjectPtr<APawn> PreviousPawn;

	// 前一帧的线性颜色和透过率。取景前只保留显示尺寸的缩图，供材质稳定细边，关窗即解除引用。
	UPROPERTY(Transient)
	TObjectPtr<UTextureRenderTarget2D> History;

	// 本地外观专用的相机。所有部件同步完毕后统一取景，绘制时读取画面，关窗时随场景释放。
	UPROPERTY(Transient)
	TObjectPtr<USceneCaptureComponent2D> Capture;
};
