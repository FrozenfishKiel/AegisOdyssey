#include "AOMap.h"

#include "Brushes/SlateNoResource.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Framework/Application/SlateApplication.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "Rendering/DrawElements.h"
#include "UObject/ConstructorHelpers.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBackgroundBlur.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AOMap)

namespace
{
	// 两个入口轮流使用同一组识别色，改色不影响编号或工作。
	const FColor Palette[] = { FColor(255,196,87), FColor(109,224,245), FColor(148,222,125),
		FColor(255,124,108), FColor(202,158,255), FColor(255,245,221) };

	// 准星命中和地图中键共用默认配色。只提交位置与外观，实际落地和连续编号由服务器决定。
	void QuickMark(UAOMapMarkerComponent& Source, FVector2D Position)
	{
		Source.ServerSaveMarker(0, Position, FString(), Palette[Source.GetMarkers().Num() % UE_ARRAY_COUNT(Palette)]);
	}

	// 背包面板上的白色正文。标点列表、名称输入和按键说明共用，地形上的读数另加细描边。
	const FLinearColor MapText = FLinearColor::White;

	// 以背包常规字重和字距直接栅格化，避免小字号笔画和描边挤在一起。只有压在地形上的读数保留半透明细描边。
	FSlateFontInfo MapFont(int32 Size, bool bOnTerrain = false)
	{
		auto Font = FCoreStyle::GetDefaultFontStyle("Regular", Size);
		Font.LetterSpacing = 12;
		if (bOnTerrain) Font.OutlineSettings = FFontOutlineSettings(1, FLinearColor(.005f,.013f,.023f,.62f));
		return Font;
	}

	// 从工程原图建立画刷，由控件的反射属性持有贴图，避免在绘制时找资产。
	FSlateBrush MapArt(const TCHAR* Path)
	{
		ConstructorHelpers::FObjectFinder<UTexture2D> Texture(Path);
		FSlateBrush Brush;
		Brush.SetResourceObject(Texture.Object);
		return Brush;
	}
}

UAOMapView::UAOMapView(const FObjectInitializer& Initializer) : Super(Initializer)
{
	// 地形材质在 HUD 的圆形边界内绘制金属环。玩家、地点和按键仍沿用项目原图，独立于地表调色。
	ConstructorHelpers::FObjectFinder<UMaterialInterface> Terrain(TEXT("/Game/Games/UI/MainUI/Map/M_AOMap"));
	Art.Add("Terrain").SetResourceObject(Terrain.Object);
	Art.Add("Player", MapArt(TEXT("/Game/InterfaceDarkFantasyHUD/Sprites/HUD/SPR_HUD_DarkFantasy_Map_Player_Clean")));
	Art.Add("Pin", MapArt(TEXT("/Game/InterfaceDarkFantasyHUD/Sprites/Icons_Map/ICON_DarkFantasy_Map_Flag_01_Clean")));
	Art.Add("Ring", MapArt(TEXT("/Game/InterfaceDarkFantasyHUD/Sprites/HUD/SPR_HUD_DarkFantasy_Ring_Medium_01_Clean")));
	Art.Add("Key", MapArt(TEXT("/Game/Games/UI/Input/Art/Glyphs/Keyboard/T_Input_M")));
	Art.Add("Middle", MapArt(TEXT("/Game/Games/UI/Input/Art/Glyphs/Mouse/T_Input_MiddleMouseButton")));
}

void UAOMapView::NativeConstruct()
{
	// 每个视图只订阅本玩家的地点簿。局部实时绘制让转向不必重拍底图。
	Super::NativeConstruct();
	ForceVolatile(true);
	if (APlayerController* PC = GetOwningPlayer())
	{
		Source = PC->FindComponentByClass<UAOMapMarkerComponent>();
		if (Source.IsValid()) Source->OnSaveRejected.AddUObject(this, &ThisClass::Reject);
	}
}

void UAOMapView::NativeDestruct()
{
	// 关闭菜单后不能留下注册在世界里的取景器，再次打开按最新环境取景。
	if (Source.IsValid()) Source->OnSaveRejected.RemoveAll(this);
	if (Capture) Capture->DestroyComponent();
	Capture = nullptr;
	Surface = nullptr;
	ErrorUntil = 0;
	Super::NativeDestruct();
}

void UAOMapView::Reject()
{
	// 只改变本地提示时长，已保存的标点和编辑草稿不动。
	ErrorUntil = FPlatformTime::Seconds() + 2.;
}

void UAOMapView::MarkAim()
{
	// 从玩家实际镜头穿过准星找静态地表。射线落空时不提交世界原点。
	APlayerController* PC = GetOwningPlayer();
	if (!Source.IsValid() || !PC || !PC->GetPawn() || PC->ShouldShowMouseCursor()) return;
	FVector Eye;
	FRotator Direction;
	PC->GetPlayerViewPoint(Eye, Direction);
	FHitResult Hit;
	if (!GetWorld()->LineTraceSingleByObjectType(Hit, Eye, Eye + Direction.Vector() * 100000.,
		FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(MapAim), false, PC->GetPawn())))
	{
		Reject();
		return;
	}
	ErrorUntil = 0;
	QuickMark(*Source.Get(), FVector2D(Hit.ImpactPoint));
}

void UAOMapView::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);
	// HUD 随玩家移动，展开时保持选定中心。按实际视口取景，宽屏不会把底图横向拉长。
	const APawn* Pawn = GetOwningPlayerPawn();
	const FVector2D Size = Geometry.GetLocalSize();
	const bool bLarge = Menu.IsValid();
	if (!FApp::CanEverRender() || !Pawn || !Source.IsValid() || Size.GetMin() <= 0 ||
		(!bLarge && GetOwningPlayer()->ShouldShowMouseCursor())) return;
	if (!bLarge) Center = FVector2D(Pawn->GetActorLocation());
	const double Aspect = Size.X / Size.Y;
	// HUD 目标是每个屏幕像素每轴约三个纹素，另留平移余量。按实际像素计入 DPI，避免高分屏把同一张小图拉大。
	// 按 64 像素分档，缩放窗口时无需逐像素重建。小窗口保留原有细节，方形 HUD 的单张 FloatRGBA 最多占 32 MiB。
	const double Coverage = bLarge ? 1.2 : 1.5;
	const int32 Height = bLarge ? 1296 : FMath::Clamp(FMath::RoundToInt(Geometry.GetAbsoluteSize().Y * Coverage * 3. / 64.) * 64, 768, 2048);
	const int32 Pixels = FMath::Clamp(FMath::RoundToInt(Height * Aspect), 1, 4608);
	if (!Capture)
	{
		// 一份材质实例只读自己的取景纹理。只要相机存在，二者就可供后续平移与重绘复用。
		Surface = UMaterialInstanceDynamic::Create(CastChecked<UMaterialInterface>(Art["Terrain"].GetResourceObject()), this);
		Capture = NewObject<USceneCaptureComponent2D>(GetOwningPlayer(), NAME_None, RF_Transient);
		Capture->bCaptureEveryFrame = false;
		Capture->bCaptureOnMovement = false;
		Capture->ProjectionType = ECameraProjectionMode::Orthographic;
		// 同一次正交取景把无光照颜色写进 RGB，深度写进 A。深度以厘米计，普通八位颜色会把它截断。
		Capture->CaptureSource = SCS_SceneColorSceneDepth;
		Capture->TextureTarget = NewObject<UTextureRenderTarget2D>(this);
		// 坡度要比较相邻像素。边界沿用最后一个有效高度，不能绕到地图另一端取样形成假峭壁。
		Capture->TextureTarget->AddressX = TA_Clamp;
		Capture->TextureTarget->AddressY = TA_Clamp;
		Capture->TextureTarget->InitCustomFormat(Pixels, Height, PF_FloatRGBA, true);
		Surface->SetTextureParameterValue("Terrain", Capture->TextureTarget);
		// 注册会从类默认值重置显示选项，因此必须在注册后排除移动角色、粒子和环境效果。
		Capture->RegisterComponent();
		Capture->ShowFlags.SetLighting(false);
		Capture->ShowFlags.SetMotionBlur(false);
		Capture->ShowFlags.SetDynamicShadows(false);
		Capture->ShowFlags.SetSkeletalMeshes(false);
		Capture->ShowFlags.SetFog(false);
		Capture->ShowFlags.SetAtmosphere(false);
		Capture->ShowFlags.SetParticles(false);
	}

	// 大图四边各多取 10%，在缓存内拖动只改变取样区域。小图四边各留 25%，行走时同样按需补拍。
	const double Depth = Span * Coverage;
	const float Width = Depth * Aspect;
	FVector2D Shift = Center - FVector2D(Capture->GetComponentLocation());
	// 世界 X 对应画面高度，Y 对应宽度。保留半个百分点给边缘采样，避免拖到缓存尽头才换图。
	const double Margin = Span * ((Coverage - 1.) * .5 - .005);
	if (Capture->TextureTarget->SizeX != Pixels || Capture->OrthoWidth != Width ||
		FMath::Abs(Shift.X) >= Margin || FMath::Abs(Shift.Y) >= Margin * Aspect)
	{
		if (Capture->TextureTarget->SizeX != Pixels) Capture->TextureTarget->ResizeTarget(Pixels, Height);
		Capture->OrthoWidth = Width;
		// 每次补拍都把取景器放在当前角色高度以上八十米。单独升降不补拍，材质只比较相邻表面的深度差。
		const double CameraZ = Pawn->GetActorLocation().Z + 8000.;
		// 小地图在同一分辨率档内对准固定的世界采样格，减少补拍时树梢和路面边缘的跳动。
		// 只对齐取景器，余下的亚像素位移交给材质，玩家坐标和旗子仍然连续移动。
		FVector2D CaptureCenter = Center;
		if (!bLarge)
		{
			const double Texel = Depth / Height;
			CaptureCenter = FVector2D(FMath::GridSnap(Center.X, Texel), FMath::GridSnap(Center.Y, Texel));
		}
		Capture->SetWorldLocationAndRotation(FVector(CaptureCenter, CameraZ), FRotator(-90, 0, 0));
		Capture->CaptureScene();
		Shift = Center - CaptureCenter;
	}

	// +X 朝北，+Y 朝右。纹理坐标向下为正，材质用米计算地表细节和采样距离，选点仍用厘米。
	// 比例的符号区分圆形 HUD 与全屏地图。两者都有预留区域，不能再用比例是否为一来判断形状。
	Surface->SetVectorParameterValue("MapWindow", FLinearColor(.5 + Shift.Y/Width, .5 - Shift.X/Depth, (bLarge ? 1. : -1.)/Coverage, 0));
	Surface->SetVectorParameterValue("MapMeters", FLinearColor(Center.Y/100., -Center.X/100., Span/100., 0));
}

FVector2D UAOMapView::Project(FVector Location, FVector2D Size) const
{
	// 相对视口中心按每厘米占用的界面尺寸换算。屏幕向下为正，北向距离需要取反。
	return Size * .5 + FVector2D(Location.Y - Center.Y, Center.X - Location.X) * (Size.Y / Span);
}

FReply UAOMapView::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	// 从当前视口还原中键落点。探索遮罩只影响地形显示，地表是否存在仍交给服务器判断。
	if (!Menu.IsValid() || !Source.IsValid()) return FReply::Unhandled();
	if (Event.GetEffectingButton() == EKeys::MiddleMouseButton)
	{
		if (!HasMouseCapture())
		{
			const FVector2D Size = Geometry.GetLocalSize();
			const FVector2D Offset = (Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()) - Size * .5) * (Span / Size.Y);
			ErrorUntil = 0;
			Menu->MarkAt(Center + FVector2D(-Offset.Y, Offset.X));
		}
		return FReply::Handled();
	}
	// 无论是否按在旗子上都等到松开再选择。捕获让指针拖过面板和视口边缘时仍能结束这次手势。
	if (Event.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
	LastPointer = Event.GetScreenSpacePosition();
	bPanning = false;
	return FReply::Handled().CaptureMouse(TakeWidget());
}

FReply UAOMapView::NativeOnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event)
{
	// 只有本视图捕获的左键能平移。丢失按键时立即结束，避免返回窗口后地图继续跟随鼠标。
	if (!HasMouseCapture()) return FReply::Unhandled();
	if (!Event.IsMouseButtonDown(EKeys::LeftMouseButton) || !Source.IsValid())
		return FReply::Handled().ReleaseMouseCapture();
	const FVector2D Now = Event.GetScreenSpacePosition();
	if (!bPanning && (Now - LastPointer).SizeSquared() < FSlateApplication::Get().GetDragTriggerDistanceSquared())
		return FReply::Handled();

	// 鼠标向右拖，浏览中心向西移。先转换为本地单位以消除 DPI 缩放，再按当前比例换算世界厘米。
	bPanning = true;
	const FVector2D Delta = Geometry.AbsoluteToLocal(Now) - Geometry.AbsoluteToLocal(LastPointer);
	LastPointer = Now;
	Center = Source->ClampViewCenter(Center + FVector2D(Delta.Y,-Delta.X) * (Span / Geometry.GetLocalSize().Y));
	return FReply::Handled();
}

FReply UAOMapView::NativeOnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event)
{
	// 拖动或在窗口外松开时只释放捕获。单击按松开时的最新列表找最近的有效旗子，空白处保留当前编辑状态。
	if (Event.GetEffectingButton() != EKeys::LeftMouseButton || !HasMouseCapture()) return FReply::Unhandled();
	const FVector2D Now = Event.GetScreenSpacePosition();
	if (!bPanning && Menu.IsValid() && Source.IsValid() && Geometry.IsUnderLocation(Now) &&
		(Now - LastPointer).SizeSquared() < FSlateApplication::Get().GetDragTriggerDistanceSquared())
	{
		const FVector2D Click = Geometry.AbsoluteToLocal(Now);
		double Best = 20.;
		int32 Id = 0;
		for (const auto& Point : Source->GetMarkers())
		{
			// 当前编辑中的旗子已经有草稿，不能点它的旧位置把未保存的内容覆盖掉。
			if (Menu->Draft && Menu->Draft->Id == Point.Id) continue;
			const double Distance = (Project(Point.Location, Geometry.GetLocalSize()) - Click).Size();
			if (Distance <= Best)
			{
				Best = Distance;
				Id = Point.Id;
			}
		}
		if (Id) Menu->Choose(Id);
	}
	return FReply::Handled().ReleaseMouseCapture();
}

FReply UAOMapView::NativeOnMouseWheel(const FGeometry& Geometry, const FPointerEvent& Event)
{
	// 仅改变地图比例，不向快捷栏转发滚轮。下一帧按新比例补拍。
	if (!Menu.IsValid()) return FReply::Unhandled();
	Span = FMath::Clamp(Span * FMath::Pow(2., -double(Event.GetWheelDelta())), 1500., 24000.);
	return FReply::Handled();
}

int32 UAOMapView::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull,
	FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const
{
	Layer = Super::NativePaint(Args, Geometry, Cull, Elements, Layer, Style, bEnabled);
	const APawn* Pawn = GetOwningPlayerPawn();
	const bool bLarge = Menu.IsValid();
	if (!Pawn || !Source.IsValid() || !Surface || (!bLarge && GetOwningPlayer()->ShouldShowMouseCursor())) return Layer;
	const FVector2D Extent = Geometry.GetLocalSize();
	const FVector2D Middle = Extent * .5;
	const auto Box = [&](double X, double Y, double W, double H)
	{
		return Geometry.ToPaintGeometry(FVector2f(W, H), FSlateLayoutTransform(FVector2f(X, Y)));
	};
	const auto Text = [&](FVector2D P, const FString& Value, int32 Size)
	{
		FSlateDrawElement::MakeText(Elements, ++Layer, Box(P.X, P.Y, Extent.X, 36), Value, MapFont(Size, true));
	};
	const auto Icon = [&](FName Name, FVector2D P, float Size, FLinearColor Color, float Angle = 0.f)
	{
		FSlateDrawElement::MakeRotatedBox(Elements, ++Layer, Box(P.X-Size/2, P.Y-Size/2, Size, Size), &Art.FindChecked(Name),
			ESlateDrawEffect::None, Angle, TOptional<FVector2f>(), FSlateDrawElement::RelativeToElement, Color);
	};

	// 材质只对 HUD 的圆周外侧输出透明度。展开时地形铺满视口，控件层独立接收点击。
	FSlateBrush Ground;
	Ground.SetResourceObject(Surface);
	FSlateDrawElement::MakeBox(Elements, ++Layer, Geometry.ToPaintGeometry(), &Ground);
	Elements.PushClip(FSlateClippingZone(Geometry));

	// 只检查视口相交的区块。每个未探索方块裁出同一层遮罩，之后再绘制玩家和旗子，让未知地形上的标点仍可见。
	const FVector2D Half = Middle * (Span / Extent.Y);
	const FIntPoint First = UAOMapMarkerComponent::ChunkAt(Center - Half);
	const FIntPoint Last = UAOMapMarkerComponent::ChunkAt(Center + Half);
	const double Side = UAOMapMarkerComponent::ChunkSize * Extent.Y / Span;
	const double Inset = bLarge ? 0. : 7.;
	const FSlateRoundedBoxBrush Fog(FLinearColor::White, bLarge ? 0.f : float(Middle.X - Inset));
	for (int32 X = First.X; X <= Last.X; ++X)
	{
		for (int32 Y = First.Y; Y <= Last.Y; ++Y)
		{
			if (Source->IsExplored(FIntPoint(X,Y))) continue;
			const FVector2D Top = Project(FVector(X,Y,0) * UAOMapMarkerComponent::ChunkSize, Extent) - FVector2D(Side*.5);
			Elements.PushClip(FSlateClippingZone(Box(Top.X,Top.Y,Side,Side)));
			// 直接构造绘制元素时由调用方提供最终颜色，省略颜色会使未探索区域呈纯白。
			FSlateDrawElement::MakeBox(Elements, ++Layer, Box(Inset,Inset,Extent.X-2*Inset,Extent.Y-2*Inset),
				&Fog, ESlateDrawEffect::None, FLinearColor(.042f,.042f,.042f));
			Elements.PopClip();
		}
	}

	// 两张 256 像素原图都有透明留白。HUD 用 32 个布局单位保留箭头镂空，默认 1080p 下旗杆约两像素宽。
	const float IconSize = bLarge ? 36 : 32;
	// 全屏时让可选旗子在前。HUD 则把玩家朝向叠在旗子上，经过标点时仍能看清箭头。
	const auto DrawPlayer = [&]
	{
		const FVector2D Player = Project(Pawn->GetActorLocation(), Extent);
		const float Yaw = FMath::DegreesToRadians(GetOwningPlayer()->GetControlRotation().Yaw);
		Icon("Player", Player, bLarge ? 44 : 38, FLinearColor::Black, Yaw);
		Icon("Player", Player, IconSize, FLinearColor(.38f,.97f,1), Yaw);
	};
	if (bLarge) DrawPlayer();

	// 草稿只在展开地图中替代原点。玩家取消时不需要向服务端发任何恢复请求。
	const auto Pin = [&](const FAOMapMarker& Point, bool bSelected)
	{
		const FVector2D P = Project(Point.Location, Extent);
		if (P.X < 0 || P.Y < 0 || P.X > Extent.X || P.Y > Extent.Y) return;
		// 金属环占圆内侧七个布局单位。旗面和旗杆的最外端距图心约为图宽的四成，透明边距不参与裁切。
		if (!bLarge && (P - Middle).Size() > Middle.X - 7. - IconSize*.4) return;
		if (bSelected) Icon("Ring", P, 54, FLinearColor::White);
		Icon("Pin", P + FVector2D(0,1), IconSize+5, FLinearColor::Black);
		Icon("Pin", P, IconSize, FLinearColor::FromSRGBColor(Point.Color));
		if (Point.Id)
		{
			const FString Number = FString::FromInt(Point.Id);
			// HUD 编号固定在旗杆中段附近，按左右半区和估算字宽向圆心排，越过水平中线时不会上下跳动。
			const FVector2D Offset = bLarge ? FVector2D(IconSize*.36, -IconSize*.65)
				: FVector2D(P.X > Middle.X ? -14. - Number.Len()*11. : 14., -11.);
			Text(P + Offset, Number, bLarge ? 15 : 14);
		}
	};
	const auto* Draft = bLarge && Menu->Draft ? &Menu->Draft.GetValue() : nullptr;
	for (const auto& Point : Source->GetMarkers())
	{
		if (!Draft || Draft->Id != Point.Id) Pin(Point, false);
	}
	if (Draft) Pin(*Draft, true);
	if (!bLarge) DrawPlayer();
	Text({Middle.X-(bLarge ? 13. : 9.), bLarge ? 30. : 10.}, TEXT("北"), bLarge ? 19 : 14);
	if (bLarge)
	{
		const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
		// 比例尺占可视高度的六分之一，缩放后按新的实际跨度换算米数。
		FSlateDrawElement::MakeBox(Elements, ++Layer, Box(44,Extent.Y-123,Extent.Y/6,3), White, ESlateDrawEffect::None, MapText);
		Text({44,Extent.Y-155}, FString::Printf(TEXT("%g m"), Span / 600.), 15);
	}
	if (ErrorUntil > FPlatformTime::Seconds()) Text({Middle.X-51,Extent.Y-(bLarge ? 112 : 51)}, TEXT("此处无法标记"), 13);
	Elements.PopClip();
	if (!bLarge)
	{
		// 把两个输入图标留在圆形之外，边框和地形共用同一个材质，不再放大外框贴图。
		Icon("Key", {Extent.X,Extent.Y-3}, 36, FLinearColor::White);
		Icon("Middle", {0,Extent.Y-3}, 34, FLinearColor::White);
		Text({16,Extent.Y-13}, TEXT("标记"), 12);
	}
	return Layer;
}

UAOMapMenu::UAOMapMenu(const FObjectInitializer& Initializer) : Super(Initializer)
{
	// 操作提示沿用 HUD 按键。面板、标题、输入框和物品格直接使用背包原图，保留透明度和各自的交互反馈。
	InputConfig = EAOWidgetInputMode::Menu;
	SetIsFocusable(true);
	Art.Add("Pin", MapArt(TEXT("/Game/InterfaceDarkFantasyHUD/Sprites/Icons_Map/ICON_DarkFantasy_Map_Flag_01_Clean")));
	Art.Add("Key", MapArt(TEXT("/Game/Games/UI/Input/Art/Glyphs/Keyboard/T_Input_M")));
	Art.Add("Wheel", MapArt(TEXT("/Game/Games/UI/Input/Art/Glyphs/Mouse/T_Input_MouseWheelAxis")));
	Art.Add("Click", MapArt(TEXT("/Game/Games/UI/Input/Art/Glyphs/Mouse/T_Input_LeftMouseButton")));
	Art.Add("Middle", MapArt(TEXT("/Game/Games/UI/Input/Art/Glyphs/Mouse/T_Input_MiddleMouseButton")));
	Art.Add("Heading", MapArt(TEXT("/Game/UI/wupinjiemian/biaotiditu")));
	Art.Add("Panel", MapArt(TEXT("/Game/UI/wupinjiemian/tongyongheidi")));
	Art.Add("Cell", MapArt(TEXT("/Game/UI/wupinjiemian/tongyongdaojukuang_bg")));
	Art.Add("Selected", MapArt(TEXT("/Game/UI/wupinjiemian/daojukuang_xuanzhong2")));
	// 长行沿用制作队列的横条。只有六个近方形的选色格才需要物品框，避免把弧角横向拉长。
	ActionStyle.SetNormal(MapArt(TEXT("/Game/UI/wupinjiemian/sousuokuang")))
		.SetHovered(MapArt(TEXT("/Game/UI/wupinjiemian/qieyexuanting")))
		.SetPressed(MapArt(TEXT("/Game/UI/wupinjiemian/qieyexuangzhong"))).SetDisabled(FSlateNoResource());
}

TSharedRef<SWidget> UAOMapMenu::RebuildWidget()
{
	// 地图覆盖整个视口。标题和按键只占自身范围且不拦截输入，右侧可交互面板随列表或表单的实际高度收缩。
	Super::RebuildWidget();
	if (!View) View = CreateWidget<UAOMapView>(GetOwningPlayer());
	View->Menu = this;
	View->SetVisibility(ESlateVisibility::Visible);
	const auto Hint = [this](FName Key, const FString& Text)
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(42).HeightOverride(42)[SNew(SImage).Image(&Art[Key])]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6,0,16,0)
			[SNew(STextBlock).Font(MapFont(16)).ColorAndOpacity(MapText).Text(FText::FromString(Text))];
	};
	const auto* White = FCoreStyle::Get().GetBrush("WhiteBrush");
	return SNew(SBorder).BorderImage(White).BorderBackgroundColor(FLinearColor(.11f,.15f,.13f)).Padding(0)
	[
		SNew(SOverlay)
		+ SOverlay::Slot()[View->TakeWidget()]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(44,42)
		[
			SNew(SBorder).BorderImage(&Art["Panel"]).Padding(0).Visibility(EVisibility::HitTestInvisible)
			[SNew(SBorder).BorderImage(&Art["Heading"]).Padding(22,10)
				[SNew(STextBlock).Text(NSLOCTEXT("AOMap","Map","地图")).Font(MapFont(21)).ColorAndOpacity(MapText)]]
		]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(44,42)
		[
			SNew(SBox).WidthOverride(408).MaxDesiredHeight(900)
			[
				// 只模糊面板后面的地形和标点。面板文字与控件在模糊之后绘制，保持 Slate 原生像素大小。
				SNew(SBackgroundBlur).BlurStrength(28.f).Padding(0)
				[SNew(SBorder).BorderImage(&Art["Panel"]).Padding(20)[SAssignNew(Panel,SVerticalBox)]]
			]
		]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(44,50)
		[
			SNew(SBorder).BorderImage(&Art["Panel"]).Padding(12,7,2,7).Visibility(EVisibility::HitTestInvisible)
			[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[Hint("Click", TEXT("拖动"))]
			+ SHorizontalBox::Slot().AutoWidth()[Hint("Middle", TEXT("标点"))]
			+ SHorizontalBox::Slot().AutoWidth()[Hint("Wheel", TEXT("缩放"))]
			+ SHorizontalBox::Slot().AutoWidth()[Hint("Key", TEXT("返回"))]]
		]
	];
}

void UAOMapMenu::NativeOnActivated()
{
	// 菜单会被缓存复用，每次打开都从当前角色和本人的列表开始。
	Super::NativeOnActivated();
	SetVisibility(ESlateVisibility::Visible);
	Source = GetOwningPlayer()->FindComponentByClass<UAOMapMarkerComponent>();
	if (Source.IsValid())
	{
		Source->OnListChanged.AddUObject(this, &ThisClass::Browse);
	}
	if (APawn* Pawn = GetOwningPlayerPawn()) View->Center = FVector2D(Pawn->GetActorLocation());
	Browse();
}

void UAOMapMenu::NativeOnDeactivated()
{
	// 清掉临时控件和未提交的草稿，再交还菜单层的焦点。
	if (Source.IsValid())
	{
		Source->OnListChanged.RemoveAll(this);
	}
	Source.Reset();
	Draft.Reset();
	if (Panel) Panel->ClearChildren();
	Super::NativeOnDeactivated();
}

UWidget* UAOMapMenu::NativeGetDesiredFocusTarget() const
{
	// 默认焦点留在菜单本身，避免首次按键误改地点名。
	return const_cast<UAOMapMenu*>(this);
}

FReply UAOMapMenu::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	// 名称输入期间保留所有字母。退出键始终允许玩家不保存直接离开。
	const auto Box = NameBox.Pin();
	if (Event.GetKey() == EKeys::Escape || (Event.GetKey() == EKeys::M && (!Box || !Box->HasFocusedDescendants())))
	{
		if (!Event.IsRepeat()) DeactivateWidget();
		return FReply::Handled().ReleaseMouseCapture();
	}
	return Super::NativeOnPreviewKeyDown(Geometry, Event);
}

void UAOMapMenu::Browse()
{
	// 调用时列表已是最新结果，不从草稿推测服务器给出的编号。
	Draft.Reset();
	bMoving = false;
	RefreshPanel();
}

void UAOMapMenu::Choose(int32 Id)
{
	// 从本人的最新列表复制现有地点，旗子和右侧列表走同一入口。选中有效地点才退出移动状态。
	FAOMapMarker Point;
	if (!Source.IsValid() || !Source->TryGetMarker(Id, Point)) return;
	Draft = Point;
	bMoving = false;
	RefreshPanel();
}

void UAOMapMenu::MarkAt(FVector2D Position)
{
	// 只有玩家明确选择移动时才改草稿，并保留原编号和未保存的名字、颜色。普通中键直接走快速标点。
	if (!Source.IsValid()) return;
	if (bMoving && Draft)
	{
		Draft->Location = FVector(Position, 0);
		bMoving = false;
		RefreshPanel();
		return;
	}
	QuickMark(*Source.Get(), Position);
}

void UAOMapMenu::RefreshPanel()
{
	// 浏览与编辑互斥。卸下旧控件后只保留当前可用的操作，行回调捕获编号，不借用数组元素。
	if (!Panel || !Source.IsValid()) return;
	Panel->ClearChildren();
	NameBox.Reset();
	// 面板上的文字与背包共用常规字重。标题、地名和次要读数依靠字号和位置区分。
	const auto Label = [](const FString& Text, int32 Size = 16)
	{
		return SNew(STextBlock).Font(MapFont(Size))
			.Text(FText::FromString(Text)).ColorAndOpacity(MapText).OverflowPolicy(ETextOverflowPolicy::Ellipsis);
	};
	const auto Button = [this](TSharedRef<SWidget> Content, TFunction<void()> Perform)
	{
		return SNew(SBox).HeightOverride(54)
			[SNew(SButton).ButtonStyle(&ActionStyle).HAlign(HAlign_Center).VAlign(VAlign_Center)
				.OnClicked_Lambda([Perform]{ Perform(); return FReply::Handled(); })[Content]];
	};
	const FString Title = Draft ? FString::Printf(TEXT("标点   %02d"), Draft->Id) :
		FString::Printf(TEXT("标点   %d"), Source->GetMarkers().Num());
	Panel->AddSlot().AutoHeight().Padding(0,0,0,17)
	[SNew(SBox).HeightOverride(48)
		[SNew(SBorder).BorderImage(&Art["Heading"])
			.Padding(14,0).VAlign(VAlign_Center)[Label(Title,18)]]];

	if (!Draft)
	{
		// 始终显示稳定编号。重名、重叠和地图可视区域外的地点都可从列表定位。
		TSharedPtr<SScrollBox> List;
		Panel->AddSlot().FillHeight(1)[SAssignNew(List, SScrollBox)];
		// 水平距离和相对高差都以玩家脚下为基准。高差取整到米，同一高度不额外占用一列。
		const APawn* Pawn = GetOwningPlayerPawn();
		const FVector Player = Pawn ? Pawn->GetNavAgentLocation() : FVector::ZeroVector;
		for (const FAOMapMarker& Point : Source->GetMarkers())
		{
			const FString Name = FString::Printf(TEXT("%02d   %s"), Point.Id, Point.Label.IsEmpty() ? TEXT("标点") : *Point.Label.ToString());
			FString Distance = FString::Printf(TEXT("%.0f m"), FVector::Dist2D(Player, Point.Location)/100.);
			const int32 Rise = FMath::RoundToInt((Point.Location.Z - Player.Z) / 100.);
			if (Rise && Pawn)
			{
				Distance += FString::Printf(TEXT("   %s %d m"), Rise > 0 ? TEXT("高") : TEXT("低"), FMath::Abs(Rise));
			}
			const auto Row = SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0,0,10,0)
				[SNew(SBox).WidthOverride(34).HeightOverride(34)[SNew(SImage).Image(&Art["Pin"]).ColorAndOpacity(FLinearColor::FromSRGBColor(Point.Color))]]
				+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(0,0,8,0)[Label(Name)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).HAlign(HAlign_Right)
				[Label(Distance,14)];
			List->AddSlot().Padding(0,0,0,6)[Button(SNew(SBox).WidthOverride(320)[Row],[this, Id=Point.Id]
			{
				Choose(Id);
				if (Draft) View->Center = Source->ClampViewCenter(FVector2D(Draft->Location));
			})];
		}
		if (Source->GetMarkers().IsEmpty()) List->AddSlot().Padding(14,8)[Label(TEXT("暂无标点"),16)];
		Panel->AddSlot().AutoHeight().Padding(0,12,0,0)[Button(Label(TEXT("回到我的位置")), [this]
		{
			if (APawn* Pawn = GetOwningPlayerPawn()) View->Center = FVector2D(Pawn->GetActorLocation());
		})];
		return;
	}

	// 名字、识别色和重选位置都先进入同一份草稿。只有点击保存才把它送到权威入口。
	Panel->AddSlot().AutoHeight().Padding(4,6)[Label(TEXT("名称"),15)];
	auto Edit = SNew(SEditableTextBox).Font(MapFont(18))
		.Text(Draft->Label).HintText(NSLOCTEXT("AOMap","Optional","标点名称"))
		.Padding(FMargin(12,10)).ForegroundColor(MapText).FocusedForegroundColor(MapText)
		.BackgroundColor(FLinearColor::Transparent)
		.OnVerifyTextChanged_Lambda([](const FText& Text, FText& Reason)
		{
			if (Text.ToString().Len() <= FAOMapMarker::MaxLabelLength) return true;
			Reason = FText::Format(NSLOCTEXT("AOMap","LongName","名称最多 {0} 个字符"), FAOMapMarker::MaxLabelLength);
			return false;
		})
		.OnTextChanged_Lambda([this](const FText& Text){ if (Draft) Draft->Label = Text; });
	NameBox = Edit;
	Panel->AddSlot().AutoHeight()[SNew(SBorder).BorderImage(&ActionStyle.Normal).Padding(0)[Edit]];
	Panel->AddSlot().AutoHeight().Padding(4,24,4,8)[Label(TEXT("颜色"),15)];
	TSharedPtr<SHorizontalBox> Swatches;
	Panel->AddSlot().AutoHeight()[SAssignNew(Swatches,SHorizontalBox)];
	for (FColor Color : Palette)
	{
		Swatches->AddSlot().FillWidth(1).Padding(2,0)
		[SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SImage).Image(&Art["Cell"])]
			+ SOverlay::Slot()[Button(SNew(SBox).WidthOverride(38).HeightOverride(38)
				[SNew(SImage).Image(&Art["Pin"]).ColorAndOpacity(FLinearColor::FromSRGBColor(Color))],
				[this, Color]{ if (Draft) Draft->Color = Color; })]
			+ SOverlay::Slot()[SNew(SImage).Image(&Art["Selected"])
				.Visibility_Lambda([this, Color]{ return Draft && Draft->Color == Color ? EVisibility::HitTestInvisible : EVisibility::Hidden; })]];
	}
	Panel->AddSlot().AutoHeight().Padding(0,30,0,0)[Button(SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()
		[SNew(SBox).WidthOverride(34).HeightOverride(34).Visibility(bMoving ? EVisibility::HitTestInvisible : EVisibility::Collapsed)
			[SNew(SImage).Image(&Art["Middle"])]]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(bMoving ? TEXT("选择新位置") : TEXT("移动标点"),17)],
		[this]{ bMoving = !bMoving; RefreshPanel(); })];
	Panel->AddSlot().AutoHeight().Padding(0,8,0,0)[Button(Label(TEXT("删除标点")), [this]
	{
		if (Source.IsValid() && Draft) Source->ServerDeleteMarker(Draft->Id);
	})];
	Panel->AddSlot().FillHeight(1)[SNullWidget::NullWidget];
	Panel->AddSlot().AutoHeight().Padding(0,12,0,0)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1).Padding(0,0,4,0)[Button(Label(TEXT("取消")), [this]{ Browse(); })]
		+ SHorizontalBox::Slot().FillWidth(1).Padding(4,0,0,0)[Button(Label(TEXT("保存"),17), [this]
		{
			if (!Source.IsValid() || !Draft) return;
			// 单机提交会立即通知菜单，使用局部副本以免通知清空草稿后仍引用其中的字段。
			FAOMapMarker Pending = *Draft;
			const FString Name = Pending.Label.ToString().TrimStartAndEnd();
			// 相同内容不会产生网络复制，原样保存直接回到列表，不等待不存在的通知。
			FAOMapMarker Previous;
			if (Source->TryGetMarker(Pending.Id, Previous) && Previous.Label.ToString().Equals(Name, ESearchCase::CaseSensitive) &&
				Previous.Color == Pending.Color && FVector2D(Previous.Location) == FVector2D(Pending.Location))
			{
				Browse();
				return;
			}
			Source->ServerSaveMarker(Pending.Id, FVector2D(Pending.Location), Name, Pending.Color);
		})]
	];
}
