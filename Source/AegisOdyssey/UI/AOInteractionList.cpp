#include "AOInteractionList.h"

#include "AegisOdyssey/Interaction/AOInteractionComponent.h"
#include "AegisOdyssey/UI/ViewModel/MVVM_HUD.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "Fonts/FontMeasure.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "UObject/ConstructorHelpers.h"

UAOInteractionList::UAOInteractionList(const FObjectInitializer& Initializer) : Super(Initializer)
{
	// 与物品栏共用角部纹理，中段延展到行宽。按键和滚轮保持原图比例，不另制按钮。
	static ConstructorHelpers::FObjectFinder<UTexture2D> RowArt(TEXT("/Game/UI/wupinjiemian/tongyongdaojukuang_bg"));
	static ConstructorHelpers::FObjectFinder<UTexture2D> SelectedArt(TEXT("/Game/UI/hud/jianzhutips_xuanting"));
	static ConstructorHelpers::FObjectFinder<UTexture2D> TitleArt(TEXT("/Game/UI/wupinjiemian/biaotiditu"));
	static ConstructorHelpers::FObjectFinder<UTexture2D> KeyArt(TEXT("/Game/Games/UI/Input/Art/Glyphs/Keyboard/T_Input_E"));
	static ConstructorHelpers::FObjectFinder<UTexture2D> ScrollArt(TEXT("/Game/Games/UI/Input/Art/Glyphs/Mouse/T_Input_MouseWheelAxis"));
	static ConstructorHelpers::FObjectFinder<UTexture2D> FillArt(TEXT("/Game/UI/hud/zhuangtaijindutiao_1"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> IconArt(TEXT("/Game/Games/UI/MainUI/Slot/Art/M_InteractionIcon"));
	IconMaterial = IconArt.Object;
	RowBackground.SetResourceObject(RowArt.Object);
	RowBackground.DrawAs = ESlateBrushDrawType::Box;
	RowBackground.Margin = FMargin(18.f / 128.f);
	// 高亮原图最外圈带白线，拉宽后两侧容易晕开。只取中央的半透明底色，
	// 由 Slate 单独绘制一条细边，右上、左下沿用物品格的圆角方向。
	Focus.SetResourceObject(SelectedArt.Object);
	Focus.DrawAs = ESlateBrushDrawType::RoundedBox;
	Focus.SetUVRegion(FBox2f(FVector2f(.25f), FVector2f(.75f)));
	Focus.OutlineSettings = FSlateBrushOutlineSettings(FVector4(0,5,0,5), FLinearColor(1,1,1,.5f), 1.f);
	Heading.SetResourceObject(TitleArt.Object);
	// 标题图从左端铺到行宽的 130%，截去右侧多出的部分，保持原图渐隐位置。
	Heading.SetUVRegion(FBox2f(FVector2f::ZeroVector, FVector2f(1.f / 1.3f, 1.f)));
	Key.SetResourceObject(KeyArt.Object);
	Wheel.SetResourceObject(ScrollArt.Object);
	Fill.SetResourceObject(FillArt.Object);
}

void UAOInteractionList::Observe(UMVVM_HUD* ViewModel, UAOInteractionComponent* Interaction)
{
	// 绑定本角色的快照与进度，按键只在控件初次显示时建立画刷，滚动选择时沿用。
	Model = ViewModel;
	Source = Interaction;
	if (auto* Texture = Cast<UTexture2D>(Key.GetResourceObject())) Key = MakeIconBrush(Texture);
	if (auto* Texture = Cast<UTexture2D>(Wheel.GetResourceObject())) Wheel = MakeIconBrush(Texture);
	ForceVolatile(true);
}

FSlateBrush UAOInteractionList::MakeIconBrush(UTexture2D* Texture)
{
	// 只在出现新图标时绑定原始贴图。材质按实际绘制尺寸取样，分辨率变化不需要创建新实例。
	FSlateBrush Brush;
	Brush.SetResourceObject(Texture);
	if (IconMaterial)
	{
		UMaterialInstanceDynamic* Instance = UMaterialInstanceDynamic::Create(IconMaterial, this);
		Instance->SetTextureParameterValue(TEXT("Icon"), Texture);
		Brush.SetResourceObject(Instance);
	}
	return Brush;
}

void UAOInteractionList::PrepareLayout(bool bKeepRow, bool bRecenter)
{
	// 按住或手选的目标仍在时，前面增减几行就反向补偿几行。主动换行要保留整列位置。
	// 结束浏览或收起菜单则放弃旧位置，防止下次只剩一个物品还停在屏幕边缘。
	if (bKeepRow || bRecenter) ColumnTop.Reset();
	if (!bKeepRow) FocusTop.Reset();

	// 同图标的其他实例可能仍在场。只清理当前快照已经不用的资源，收起时空快照会释放所有物品画刷。
	if (!Model.IsValid())
	{
		ItemBrushes.Reset();
		return;
	}
	const auto& Options = Model->GetInteractionOptions();
	for (auto It = ItemBrushes.CreateIterator(); It; ++It)
	{
		if (!Options.ContainsByPredicate([&It](const auto& Option) { return Option.Icon == It.Key(); }))
			It.RemoveCurrent();
	}
	for (const auto& Option : Options)
	{
		if (Option.Icon && !ItemBrushes.Contains(Option.Icon))
			ItemBrushes.Add(Option.Icon, MakeIconBrush(Option.Icon));
	}
}

int32 UAOInteractionList::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull,
	FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const
{
	Layer = Super::NativePaint(Args, Geometry, Cull, Elements, Layer, Style, bEnabled);
	if (!Model.IsValid() || !Source.IsValid()) return Layer;
	const auto& Options = Model->GetInteractionOptions();
	const int32 Selected = Model->GetSelectedInteractionIndex();
	if (!Options.IsValidIndex(Selected)) return Layer;

	// 用 960×540 设计稿的单位计算排版。大视口等比放大，小视口保留字高和键帽尺寸。
	// 父级已经应用过 DPI，先还原可用像素再做一次整体变换，避免文字和底图分别缩放。
	const float DPI = Geometry.GetAccumulatedLayoutTransform().GetScale();
	const FVector2f Pixels = FVector2f(Geometry.GetLocalSize()) * DPI;
	if (DPI <= 0.f || Pixels.X < 1.f || Pixels.Y < 1.f) return Layer;
	const float Scale = FMath::Max(1.f, FMath::Min(Pixels.X / 960.f, Pixels.Y / 540.f));
	const FVector2f Size = Pixels / Scale;
	const FGeometry Canvas = Geometry.MakeChild(Size, FSlateLayoutTransform(Scale / DPI));
	const float Height = FMath::Clamp(Size.X * .0354f, 32.f, 37.f);
	const float Gap = FMath::Clamp(Size.X * .0045f, 3.f, 5.f);
	const float Step = Height + Gap;
	const float Width = Size.X <= 460.f ? 177.f : FMath::Clamp(Size.X * .21f, 176.f, 216.f);
	const float Left = Size.X > 650.f ? Size.X * .63f : Size.X * (Size.X > 460.f ? .96f : .98f) - Width;
	const float FontSize = FMath::Clamp(Size.X * .0156f, 15.f, 16.f);
	const float IconSize = Height * .9f;
	const float IconLeft = Left + .45f * FontSize;
	const float Indent = IconSize + .95f * FontSize;
	const float Right = Left + Width - .82f * FontSize;
	const bool bMultiple = Options.Num() > 1;
	const auto SameGroup = [&Options](int32 A, int32 B)
	{
		return Options.IsValidIndex(A) && Options.IsValidIndex(B)
			&& Options[A].InteractableTarget.GetObject() == Options[B].InteractableTarget.GetObject();
	};

	// 标题占一行，组与组之间多留一点间距。先算出各操作的相对高度，键帽、焦点和进度共用同一个坐标。
	TArray<float, TInlineAllocator<16>> Offsets;
	float Total = 0.f;
	for (int32 I = 0; I < Options.Num(); ++I)
	{
		if (!SameGroup(I-1,I) && SameGroup(I,I+1))
			Total += Step + (I > 0 ? Gap * .9f : 0.f);
		Offsets.Add(Total);
		Total += Step;
	}
	Total += bMultiple ? 26.f : -Gap;
	const float Center = Size.Y * (Size.X > 650.f ? .47f : .49f);
	const float Top = Size.Y * .08f;
	const float Bottom = FMath::Max(Top + Step * 2.f, Size.Y * .81f - (bMultiple ? 26.f : 0.f));
	const bool bGroupedSelection = SameGroup(Selected-1,Selected) || SameGroup(Selected,Selected+1);
	float Origin = Center - .48f * Total;
	if (ColumnTop.IsSet()) Origin = ColumnTop.GetValue() * Size.Y;
	else if (FocusTop.IsSet()) Origin = FocusTop.GetValue() * Size.Y - Offsets[Selected];
	else Origin = FMath::Max(Top, Origin);

	// 普通切换只移高亮。列表太长时仅滚动到能看全当前行和所属标题的位置。
	const float SelectedY = FMath::Clamp(Origin + Offsets[Selected], Top + (bGroupedSelection ? Step : 0.f), Bottom - Height);
	Origin = SelectedY - Offsets[Selected];
	ColumnTop = Origin / Size.Y;
	FocusTop = SelectedY / Size.Y;

	const auto Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	// 选中反馈只由行底、标记和按键承担。同一段正文移动焦点前后保持相同字重和亮度。
	const FLinearColor Normal = FLinearColor::FromSRGBColor(FColor(241,240,236));
	const FLinearColor Secondary = FLinearColor::FromSRGBColor(FColor(229,229,226));
	const FLinearColor Muted = FLinearColor::FromSRGBColor(FColor(195,197,199));
	const auto Area = [&Canvas](float X, float Y, float W, float H)
	{
		return Canvas.ToPaintGeometry(FVector2f(W,H), FSlateLayoutTransform(FVector2f(X,Y)));
	};
	// 图标材质根据透明度降低饱和度。这里不再叠加 Slate 的禁用效果，避免透明度再次被压低。
	const auto Box = [&](const FSlateBrush& Brush, float X, float Y, float W, float H, float Alpha = 1.f)
	{
		if (W <= 0.f || !Brush.GetResourceObject()) return;
		FSlateDrawElement::MakeBox(Elements, ++Layer, Area(X,Y,W,H), &Brush, ESlateDrawEffect::None, FLinearColor(1,1,1,Alpha));
	};
	// 标题底色和文字右侧的分隔线都从左向右渐隐，结束位置不超出当前列。
	const auto Fade = [&](float X, float Y, float W, float H, FLinearColor Color)
	{
		if (W <= 0.f) return;
		FSlateDrawElement::MakeGradient(Elements, ++Layer, Area(X,Y,W,H),
			{ FSlateGradientStop(FVector2f::ZeroVector, Color), FSlateGradientStop(FVector2f(W,0), Color.CopyWithNewOpacity(0.f)) },
			Orient_Vertical);
	};
	// 按最终像素测量、截断和绘制，避免先在设计尺寸取整再放大，让字宽误差累积到行末。
	const FGeometry TextCanvas = Geometry.MakeChild(Pixels, FSlateLayoutTransform(1.f / DPI));
	const auto Label = [&](FString Text, float X, float Y, float Available, float Em, FLinearColor Color,
		bool bRight = false, float OutlineOpacity = .26f)
	{
		if (Text.IsEmpty() || Available <= 0.f) return 0.f;
		// 小视口给名称留出至少 16 像素的字高，长按和切换等次要文字仍按原比例排版。
		const float TextSize = FMath::Max(bRight ? 13.f : 16.f, FMath::RoundToFloat(Em * Scale));
		const float MaxWidth = FMath::FloorToFloat(Available * Scale);
		// 由 Slate 对一份正常字形做抗锯齿，浅色场景下用低透明度轮廓分隔背景，保留笔画间的空隙。
		FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Regular", TextSize * .75f,
			FFontOutlineSettings(1, FLinearColor(.006f,.008f,.012f,OutlineOpacity)));
		Font.LetterSpacing = bRight ? 20 : 35;
		if (Measure->Measure(Text, Font).X > MaxWidth)
		{
			while (!Text.IsEmpty() && Measure->Measure(Text + TEXT("…"), Font).X > MaxWidth)
				Text.LeftChopInline(1);
			Text += TEXT("…");
		}
		const auto Extent = Measure->Measure(Text, Font);
		const float AtX = FMath::RoundToFloat(X * Scale - (bRight ? Extent.X : 0.f));
		const float AtY = FMath::RoundToFloat((Y + Height * .5f) * Scale - Extent.Y * .5f);
		const FVector2f Bounds(MaxWidth, Height * Scale);
		// 抵消 Slate 为轮廓预留的左侧宽度，使字面仍然对齐到预定的像素。
		FSlateDrawElement::MakeText(Elements, ++Layer,
			TextCanvas.ToPaintGeometry(Bounds, FSlateLayoutTransform(FVector2f(AtX - Font.OutlineSettings.OutlineSize,AtY))),
			Text, Font, ESlateDrawEffect::None, Color);
		return float(Extent.X) / Scale;
	};

	float End = Top;
	for (int32 I = 0; I < Options.Num(); ++I)
	{
		const float Y = Origin + Offsets[I];
		if (Y + Height > Bottom + .01f) break;
		const bool bGroup = SameGroup(I-1,I) || SameGroup(I,I+1);
		if (Y + .01f < Top + (bGroup ? Step : 0.f)) continue;
		const auto& Option = Options[I];
		const bool bSelected = I == Selected;
		const bool bDisabled = !Option.DisabledReason.IsEmpty();
		// 上方被裁掉的组在第一条可见操作前再显示一次标题，避免只看到一串同名操作。
		const bool bTitle = bGroup && (!SameGroup(I-1,I) || End == Top);
		if (bTitle)
		{
			const float HeaderY = Y - Step;
			// 在标题文字背后压低亮场景的明度，避免靠加粗或加亮字形维持可读性。
			Fade(Left, HeaderY, Width, Height, FLinearColor(.006f,.008f,.01f,.39f));
			Box(Heading, Left, HeaderY, Width, Height);
			const float TextWidth = Label(Option.TargetName.ToString(), Left + Indent, HeaderY,
				Width - Indent - FontSize, FontSize, Normal);
			const float LineX = Left + Indent + TextWidth + FontSize * .5f;
			Fade(LineX, HeaderY + Height * .5f, Right - LineX, 1.f, FLinearColor(1,1,1,.47f));
		}
		// 只有普通行需要把九宫格的 18 像素切片缩到 5 个设计单位。选中行使用原始行框，
		// 避免把独立描边一同缩放。切换时两者占据相同位置和尺寸。
		const float CornerScale = bSelected ? 1.f : 5.f / 18.f;
		const auto Row = Canvas.ToPaintGeometry(FVector2f(Width,Height) / CornerScale,
			FSlateLayoutTransform(CornerScale, FVector2f(Left,Y)));
		FSlateDrawElement::MakeBox(Elements, ++Layer, Row, bSelected ? &Focus : &RowBackground,
			ESlateDrawEffect::None, FLinearColor::White);
		if ((bTitle || !bGroup) && Option.Icon)
		{
			const bool bDim = !bTitle && bDisabled;
			if (const auto* Icon = ItemBrushes.Find(Option.Icon))
				Box(*Icon, IconLeft, Y - (bTitle ? Step : 0.f) + (Height - IconSize) * .5f, IconSize, IconSize,
					bDim ? .62f : 1.f);
		}

		const bool bNamed = !bGroup && !Option.TargetName.IsEmpty();
		FString Hint;
		if (bDisabled) Hint = Option.DisabledReason.ToString();
		else if (Option.HoldSeconds > 0.f) Hint = TEXT("长按");
		else if (bNamed) Hint = Option.Text.ToString();
		const float Used = Label(Hint, Right, Y, Width * .48f, FMath::Max(13.f, FontSize * .9f),
			bDisabled ? Muted : Secondary, true);
		const float TextX = bGroup || Option.Icon ? Left + Indent : IconLeft;
		Label((bNamed ? Option.TargetName : Option.Text).ToString(), TextX, Y, Right - TextX - Used - 6.f,
			FontSize, bDisabled ? Muted : Normal);
		if (bGroup)
			Label(bSelected ? TEXT("▶") : TEXT("◆"), IconLeft + IconSize * .5f - 4.f, Y, 19.f,
				bSelected ? 20.f : 16.f, bSelected ? Normal : Normal.CopyWithNewOpacity(.6f));
		if (bSelected)
		{
			const float KeySize = Height * .92f;
			Box(Key, Left - 6.f - KeySize, Y + (Height - KeySize) * .5f, KeySize, KeySize, bDisabled ? .62f : 1.f);
			Box(Fill, Left + 4.f, Y + Height - 4.f, (Width - 7.f) * Source->GetHoldProgress(), 3.f);
		}
		End = Y + Step;
	}
	if (bMultiple)
	{
		Box(Wheel, Left + Width - 56.f, End + 1.f, 24.f, 24.f);
		// 滚轮提示直接叠在场景上，没有行底遮住亮地面。只加深细边，保持同一套字重与亮度。
		Label(TEXT("切换"), Left + Width - 2.f, End + 13.f - Height * .5f, 34.f,
			FMath::Max(13.f, FontSize * .86f), Secondary, true, .52f);
	}
	return Layer;
}
