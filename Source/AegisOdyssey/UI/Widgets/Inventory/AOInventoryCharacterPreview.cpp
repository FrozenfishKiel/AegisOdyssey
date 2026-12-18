#include "AOInventoryCharacterPreview.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/SkinnedAsset.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "GameFramework/Pawn.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/PerspectiveMatrix.h"
#include "Rendering/DrawElements.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AOInventoryCharacterPreview)

void UAOInventoryCharacterPreview::SetPreviewActive(bool bActive)
{
	// 打开工作台时，背包可能先激活再收到设施会话。等窗口实际显示再建场景，避免同一帧反复创建和销毁。
	if (bActive)
	{
		SetVisibility(ESlateVisibility::Visible);
		return;
	}

	// 菜单关闭后可能被缓存。先移除命中区域和取景引用，再让预览世界释放资源。
	SetVisibility(ESlateVisibility::Collapsed);
	ReleasePreviewScene();
	PreviewYaw = 0.f;
}

void UAOInventoryCharacterPreview::ReleasePreviewScene()
{
	// 同时丢弃两帧画面及其来源，防止缓存窗口重开时混入上次的轮廓。最后释放持有部件副本的场景。
	PreviousPawn.Reset();
	History = nullptr;
	Portrait = nullptr;
	Capture = nullptr;
	DisplayMeshes.Reset();
	Scene.Reset();
}

void UAOInventoryCharacterPreview::CreatePreviewScene()
{
	// 只在预览里布光，不改变关卡的照明和共享贴图的常驻标记。
	Scene = MakeUnique<FPreviewScene>(FPreviewScene::ConstructionValues().SetEditor(false)
		.SetTransactional(false).SetCreateDefaultLighting(false).SetForceMipsResident(false));

	// 相机沿负 X 轴看向角色。主光塑造脸部，另一侧补足暗部，背光分开头发和深色衣料。
	const auto AddLight = [this](FRotator Direction, float Intensity, FColor Color)
	{
		auto* Light = NewObject<UDirectionalLightComponent>();
		Light->SetIntensity(Intensity);
		Light->SetLightColor(FLinearColor::FromSRGBColor(Color));
		Light->SetCastShadows(false);
		Scene->AddComponent(Light, FTransform(Direction));
	};
	AddLight(FRotator(-32, 145, 0), 4.6f, FColor(255, 244, 231));
	AddLight(FRotator(-8, -125, 0), 2.5f, FColor(212, 231, 255));
	AddLight(FRotator(-24, -20, 0), 4.2f, FColor(255, 242, 218));

	// 镜头看向角色中心，关闭自动取景。等身体和手持物更新到同一帧再拍一次。
	Capture = NewObject<USceneCaptureComponent2D>();
	Capture->bCaptureEveryFrame = false;
	Capture->bCaptureOnMovement = false;
	Capture->CaptureSource = SCS_SceneColorHDR;
	Capture->PostProcessBlendWeight = 0.f;
	// SceneColorHDR 保留透过率，跳过常规后处理。由窗口交错取样和合成，避免引入第二套抖动。
	Capture->bUseCustomProjectionMatrix = true;
	Capture->ShowFlags.SetTemporalAA(false);
	Capture->ShowFlags.SetMotionBlur(false);
	Scene->AddComponent(Capture, FTransform(FRotator(-6.5, 180, 0), FVector(400, 0, 44)));
	// 每次取景后在 GPU 逐级合并颜色和透明度。直接从大图双线性采样只会读四个像素，会跳过细剑刃。
	Capture->TextureTarget = NewObject<UTextureRenderTarget2D>(this);
	Capture->TextureTarget->ClearColor = FLinearColor::Black;
	Capture->TextureTarget->bAutoGenerateMips = true;
	Capture->TextureTarget->MipsSamplerFilter = TF_Bilinear;
	Capture->TextureTarget->Filter = TF_Trilinear;
	// 两帧都用线性颜色，历史图只按屏幕像素读取，无需再生成缩图。
	History = NewObject<UTextureRenderTarget2D>(this);
	History->Filter = TF_Bilinear;
	Portrait = UMaterialInstanceDynamic::Create(PortraitMaterial, this);
}

float UAOInventoryCharacterPreview::SyncAppearance(const APawn& Pawn)
{
	// 沿受控角色的挂接树收集可见、参与主通道绘制的骨骼和静态网格，包括独立 Actor 上的装备。
	TArray<USceneComponent*> Parts;
	if (USceneComponent* Root = Pawn.GetRootComponent())
	{
		Root->GetChildrenComponents(true, Parts);
		Parts.Add(Root);
	}
	Parts.RemoveAllSwap([](USceneComponent* Part)
	{
		const UMeshComponent* Mesh = Cast<UMeshComponent>(Part);
		if (!IsValid(Mesh) || !Mesh->IsRegistered() || !Mesh->ShouldRender() || Mesh->bOwnerNoSee || !Mesh->bRenderInMainPass)
			return true;
		if (const auto* Body = Cast<USkeletalMeshComponent>(Mesh)) return !Body->GetSkinnedAsset();
		const auto* Rigid = Cast<UStaticMeshComponent>(Mesh);
		return !Rigid || !Rigid->GetStaticMesh();
	});

	// 卸下、隐藏或更换角色后，当帧就从画面撤掉旧部件，无需等待原 Actor 被垃圾回收。
	for (auto It = DisplayMeshes.CreateIterator(); It; ++It)
	{
		if (!Parts.Contains(It.Key().Get()))
		{
			Scene->RemoveComponent(It.Value());
			It.RemoveCurrent();
		}
	}

	// 只去掉角色在关卡中的位置和朝向，保留体型缩放。各部件共用同一个旋转中心，武器不会脱手。
	const FTransform Origin(Pawn.GetActorQuat(), Pawn.GetActorLocation());
	const FTransform Turn(FRotator(0, PreviewYaw, 0));
	// 3∶4 画幅下，水平半宽取角色半高的 90%，给头脚和待机起伏留白。更高的外观还需检查实际网格。
	const FTransform& Camera = Capture->GetComponentTransform();
	double HalfFovTangent = FMath::Max(1.f, Pawn.GetSimpleCollisionHalfHeight()) * 0.9 / Camera.GetLocation().X;
	for (USceneComponent* Part : Parts)
	{
		UMeshComponent* Source = CastChecked<UMeshComponent>(Part);
		UMeshComponent*& Copy = DisplayMeshes.FindOrAdd(Source);
		const FTransform Placement = Source->GetComponentTransform().GetRelativeTransform(Origin) * Turn;
		auto* Skeletal = Cast<USkeletalMeshComponent>(Source);
		if (!Copy)
		{
			if (Skeletal)
			{
				auto* Posed = NewObject<UPoseableMeshComponent>();
				Posed->SetForcedLOD(1);
				Copy = Posed;
			}
			else
			{
				auto* Rigid = NewObject<UStaticMeshComponent>();
				Rigid->SetForcedLodModel(1);
				Copy = Rigid;
			}
			Copy->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Copy->SetGenerateOverlapEvents(false);
			Copy->bForceMipStreaming = true;
			Scene->AddComponent(Copy, Placement);
		}
		else
		{
			Copy->SetWorldTransform(Placement);
		}

		// 有骨骼驱动组件的衣物跟随驱动姿势，其余部件使用自身姿势。形变权重始终来自部件本身，预览不执行动画蓝图。
		if (Skeletal)
		{
			auto* Posed = CastChecked<UPoseableMeshComponent>(Copy);
			Posed->SetSkinnedAssetAndUpdate(Skeletal->GetSkinnedAsset());
			auto* Leader = Cast<USkeletalMeshComponent>(Skeletal->LeaderPoseComponent.Get());
			Posed->CopyPoseFromSkeletalComponent(Leader ? Leader : Skeletal);
			Posed->ActiveMorphTargets = Skeletal->ActiveMorphTargets;
			Posed->MorphTargetWeights = Skeletal->MorphTargetWeights;
			if (Skeletal->GetBoneVisibilityStates().Num() == Posed->GetNumComponentSpaceTransforms())
				Posed->GetEditableBoneVisibilityStates() = Skeletal->GetBoneVisibilityStates();
			Posed->RefreshBoneTransforms();
		}
		else
		{
			CastChecked<UStaticMeshComponent>(Copy)->SetStaticMesh(CastChecked<UStaticMeshComponent>(Source)->GetStaticMesh());
		}

		// 直接使用实机材质实例。染色参数随实例变化，整槽换材质时再更新引用，不向源对象写入。
		for (int32 Index = 0; Index < Source->GetNumMaterials(); ++Index)
		{
			UMaterialInterface* Material = Source->GetMaterial(Index);
			if (Copy->GetMaterial(Index) != Material) Copy->SetMaterial(Index, Material);
		}
		if (Copy->GetOverlayMaterial() != Source->GetOverlayMaterial())
			Copy->SetOverlayMaterial(Source->GetOverlayMaterial());
		// 同一份材质也能用部件自己的参数着色，参数列表缩短时不能留下先前的值。
		const auto& Parameters = Source->GetCustomPrimitiveData().Data;
		const auto& Previous = Copy->GetCustomPrimitiveData().Data;
		if (Previous != Parameters)
		{
			if (Previous.Num() > Parameters.Num())
			{
				Copy->ResetCustomPrimitiveData();
				Copy->MarkRenderStateDirty();
			}
			Copy->SetCustomPrimitiveDataFloatArray(0, Parameters);
		}

		// 同一个胶囊可以换成更高的身体。只补足竖向范围，不让骨骼网格导入时展开的双臂撑宽取景。
		if (Source->GetOwner() == &Pawn)
		{
			const double HalfHeight = FMath::Abs(Source->Bounds.Origin.Z - Pawn.GetActorLocation().Z) + Source->Bounds.BoxExtent.Z;
			HalfFovTangent = FMath::Max(HalfFovTangent, 0.85 * HalfHeight / Camera.GetLocation().X);
			continue;
		}

		// 武器的碰撞可能只覆盖握柄。把挂件网格包围盒的八个角投到镜头空间，用 3∶4 画幅容纳剑尖或长杆。
		const FBoxSphereBounds Bounds = Skeletal ? Skeletal->GetSkinnedAsset()->GetBounds()
			: CastChecked<UStaticMeshComponent>(Source)->GetStaticMesh()->GetBounds();
		FVector Corners[8];
		Bounds.GetBox().GetVertices(Corners);
		const FTransform InCamera = Placement.GetRelativeTransform(Camera);
		for (const FVector& Corner : Corners)
		{
			const FVector P = InCamera.TransformPosition(Corner);
			// 镜头后方和紧贴镜头的点不参与透视除法，避免异常挂接把整个人缩成一个点。
			if (P.X > 1.)
				HalfFovTangent = FMath::Max(HalfFovTangent, 1.05 * FMath::Max(FMath::Abs(P.Y), FMath::Abs(P.Z) * 0.75) / P.X);
		}
	}
	return FMath::RadiansToDegrees(2. * FMath::Atan(HalfFovTangent));
}

void UAOInventoryCharacterPreview::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);
	// 只在有显示面积的游戏窗口内取景。保留查看角度，复用仍挂在当前角色上的显示副本。
	const float Height = Geometry.GetLocalSize().Y * Geometry.GetAccumulatedLayoutTransform().GetScale();
	if (IsDesignTime() || !IsVisible() || Height < 1.f || !PortraitMaterial) return;
	// 重生、切换控制对象时可能暂时没有 Pawn。清掉上一人的画面，保留窗口以便下一帧重新获取。
	APawn* Pawn = GetOwningPlayerPawn();
	if (!IsValid(Pawn))
	{
		ReleasePreviewScene();
		return;
	}
	const bool bFirstFrame = !Scene;
	if (bFirstFrame) CreatePreviewScene();

	// 3∶4 画幅先分别对齐到显示像素，再放大四倍。两次对半缩小都能整除，避免非整数 DPI 下轮廓忽粗忽细。
	// 限制单个取景目标最高 3072×4096，含各级缩图约 128 MiB。
	const float ViewHeight = FMath::Clamp(Height, 200.f, 1024.f);
	const int32 SizeX = FMath::RoundToInt(ViewHeight * 0.75f) * 4;
	const int32 SizeY = FMath::RoundToInt(ViewHeight) * 4;
	UTextureRenderTarget2D* Target = Capture->TextureTarget;
	const bool bResized = Target->SizeY != SizeY || Target->SizeX != SizeX;
	if (bResized)
	{
		Target->InitCustomFormat(SizeX, SizeY, PF_FloatRGBA, true);
		History->InitCustomFormat(SizeX / 4, SizeY / 4, PF_FloatRGBA, true);
	}
	if (bFirstFrame) Portrait->SetTextureParameterValue(TEXT("Portrait"), Target);

	// 先在 GPU 上把旧画面缩到显示尺寸，再用同一张大图拍新帧。拖动、换人和重建纹理时直接用新画面。
	UTextureRenderTarget2D* Reference = Target;
	if (!bResized && PreviousPawn.Get() == Pawn && !HasMouseCapture())
	{
		UCanvas* Canvas = nullptr;
		FVector2D Size;
		FDrawToRenderTargetContext Context;
		UKismetRenderingLibrary::BeginDrawCanvasToRenderTarget(this, History, Canvas, Size, Context);
		if (Canvas)
		{
			// A 通道存的是透过率，必须直接覆盖，按透明度混合反而会丢掉不透明的角色。
			Canvas->K2_DrawTexture(Target, FVector2D::ZeroVector, Size, FVector2D::ZeroVector,
				FVector2D::UnitVector, FLinearColor::White, BLEND_Opaque);
			UKismetRenderingLibrary::EndDrawCanvasToRenderTarget(this, Context);
			Reference = History;
		}
	}
	Portrait->SetTextureParameterValue(TEXT("Previous"), Reference);
	PreviousPawn = Pawn;

	// 首帧直接对准当前外观。换装和转身时快速让出武器空间，回收留白稍慢，避免随拔剑动作来回跳变。
	const float RequiredFov = SyncAppearance(*Pawn);
	Capture->FOVAngle = bFirstFrame ? RequiredFov : FMath::FInterpTo(Capture->FOVAngle, RequiredFov, DeltaTime,
		RequiredFov > Capture->FOVAngle ? 16.f : 4.f);
	// 维持引擎的水平视野与反向深度。投影宽度为 2，正负 0.5 / 尺寸对应各偏移四分之一个取景像素。
	// 两组采样点交错覆盖斜边，无法融合前帧时回到像素中心，避免转动中抖动。
	const double Offset = Reference == History ? (Capture->CustomProjectionMatrix.M[2][0] > 0. ? -0.5 : 0.5) : 0.;
	const double HalfFov = FMath::DegreesToRadians(Capture->FOVAngle * 0.5);
	FMatrix& Projection = Capture->CustomProjectionMatrix;
	Projection = FReversedZPerspectiveMatrix(HalfFov, HalfFov, 1., double(SizeX) / SizeY,
		GNearClippingPlane, GNearClippingPlane);
	Projection.M[2][0] = Offset / SizeX;
	Projection.M[2][1] = Offset / SizeY;
	Capture->CaptureScene();
}

int32 UAOInventoryCharacterPreview::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull,
	FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const
{
	// 蓝图先画渐变底图，底图不参与鼠标命中。首帧纹理尚未就绪时保留背景。
	Layer = Super::NativePaint(Args, Geometry, Cull, Elements, Layer, Style, bEnabled);
	if (!Portrait || !Capture->TextureTarget->GetResource()) return Layer;

	// 当前 UI 渲染路径会把半透明材质背景画成黑块。先用本帧覆盖率（1−透过率）遮住角色下方的底图，
	// 即使武器刚移开，底图也能立即恢复，不会因历史采样而留下暗影。
	FSlateBrush Brush;
	Brush.SetResourceObject(Capture->TextureTarget);
	FSlateDrawElement::MakeBox(Elements, ++Layer, Geometry.ToPaintGeometry(), &Brush,
		ESlateDrawEffect::InvertAlpha, FLinearColor::Black);

	// 第二层只加回抗锯齿后的前景，材质在显示变换前补偿半透明轮廓的亮度。
	Brush.SetResourceObject(Portrait);
	FSlateDrawElement::MakeBox(Elements, ++Layer, Geometry.ToPaintGeometry(), &Brush);
	return Layer;
}

void UAOInventoryCharacterPreview::NativeDestruct()
{
	// 切图时菜单可能直接被移出控件树，释放场景后再让父类拆除控件。
	SetPreviewActive(false);
	Super::NativeDestruct();
}

FReply UAOInventoryCharacterPreview::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	// 捕获只属于这次左键拖动，拖出窗口后仍能收到松键。其他按键由菜单正常处理。
	if (Capture && Event.GetEffectingButton() == EKeys::LeftMouseButton)
		return FReply::Handled().CaptureMouse(TakeWidget());
	return Super::NativeOnMouseButtonDown(Geometry, Event);
}

FReply UAOInventoryCharacterPreview::NativeOnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event)
{
	// 以 Slate 捕获为准，失焦后不延续上次拖动。横跨整个展示区转半圈，分辨率不会改变手感。
	if (!HasMouseCapture()) return Super::NativeOnMouseMove(Geometry, Event);
	if (!Event.IsMouseButtonDown(EKeys::LeftMouseButton)) return FReply::Handled().ReleaseMouseCapture();
	const float Width = Geometry.GetLocalSize().X * Geometry.GetAccumulatedLayoutTransform().GetScale();
	if (Width > 0.f)
	{
		PreviewYaw = FRotator::NormalizeAxis(PreviewYaw - 180.f * Event.GetCursorDelta().X / Width);
	}
	return FReply::Handled();
}

FReply UAOInventoryCharacterPreview::NativeOnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event)
{
	// 只释放本窗口捕获的左键，其他松键事件交给父类处理。
	if (HasMouseCapture() && Event.GetEffectingButton() == EKeys::LeftMouseButton)
		return FReply::Handled().ReleaseMouseCapture();
	return Super::NativeOnMouseButtonUp(Geometry, Event);
}
