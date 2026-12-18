#include "AOItemHoverTooltipWidget.h"

#include "AegisOdyssey/UI/ViewModel/MVVM_ItemHoverTooltip.h"
#include "AegisOdyssey/UI/Widgets/Inventory/AOInventoryUI.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Input/Events.h"
#include "InputCoreTypes.h"
#include "ModelViewViewModel/Public/MVVMSubsystem.h"
#include "ModelViewViewModel/Public/View/MVVMView.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AOItemHoverTooltipWidget)

const FName UAOItemHoverTooltipWidget::TooltipViewModelName(TEXT("ItemHoverTooltip"));

UAOItemHoverTooltipWidget::UAOItemHoverTooltipWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// Tooltip 只负责显示，不参与鼠标命中，否则会把来源格子的 Hover 链打断。
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UAOItemHoverTooltipWidget::InitializeForTooltip()
{
	RefreshDisplay();
}

void UAOItemHoverTooltipWidget::SetTooltipViewModel(UMVVM_ItemHoverTooltip* InViewModel)
{
	UnbindTooltipSnapshotChanged();
	TooltipViewModel = InViewModel;
	OnTooltipViewModelSet(TooltipViewModel);
	BindViewModelToWidget();
	BindTooltipSnapshotChanged();
}

void UAOItemHoverTooltipWidget::NativeOnInitialized()
{
	// 卡面由 HUD 指定的蓝图提供。等控件绑定好后再监听快照，并按首次状态决定是否显示。
	Super::NativeOnInitialized();
	BindViewModelToWidget();
	BindTooltipSnapshotChanged();
	RefreshDisplay();
}

void UAOItemHoverTooltipWidget::NativeDestruct()
{
	UnbindTooltipSnapshotChanged();
	Super::NativeDestruct();
}

void UAOItemHoverTooltipWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (FadeState != ETooltipFadeState::FadingIn && FadeState != ETooltipFadeState::FadingOut)
	{
		return;
	}

	const float FadeDurationSeconds = ResolveActiveFadeDuration();
	FadeElapsedSeconds = FMath::Min(FadeElapsedSeconds + InDeltaTime, FadeDurationSeconds);
	const float Alpha = FadeDurationSeconds > KINDA_SMALL_NUMBER ? FadeElapsedSeconds / FadeDurationSeconds : 1.0f;

	if (FadeState == ETooltipFadeState::FadingIn)
	{
		ApplyAnimatedOpacity(Alpha);
		if (FadeElapsedSeconds >= FadeDurationSeconds)
		{
			FadeState = ETooltipFadeState::Visible;
		}
		return;
	}

	ApplyAnimatedOpacity(1.0f - Alpha);
	if (FadeElapsedSeconds >= FadeDurationSeconds)
	{
		FadeState = ETooltipFadeState::Hidden;
		SetVisibility(ESlateVisibility::Collapsed);
	}
}

FReply UAOItemHoverTooltipWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	return FReply::Unhandled();
}

void UAOItemHoverTooltipWidget::RefreshDisplay()
{
	// 丢失数据源时立即复位。正常离开仍走淡出，以便快速移入下一格时从当前透明度继续。
	if (TooltipViewModel == nullptr)
	{
		FadeState = ETooltipFadeState::Hidden;
		FadeElapsedSeconds = 0.0f;
		ApplyAnimatedOpacity(0.0f);
		SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	if (TooltipViewModel->IsTooltipVisible())
	{
		RefreshHeaderFromViewModel();

		// 折叠的控件不会参与预排版。先恢复可见性，再用新内容定位，本帧绘制时已经避开来源格。
		BeginFadeIn();
		UAOInventoryUI::PositionItemPopup(*this, RootBorder, TooltipViewModel->GetScreenSpacePosition(),
			TooltipViewModel->GetSourceWidth() * .5f + 10.f);
		return;
	}

	if (FadeState != ETooltipFadeState::Hidden && FadeState != ETooltipFadeState::FadingOut)
	{
		BeginFadeOut();
	}
}

void UAOItemHoverTooltipWidget::BindViewModelToWidget()
{
	if (TooltipViewModel == nullptr)
	{
		return;
	}

	if (UMVVMView* View = UMVVMSubsystem::GetViewFromUserWidget(this))
	{
		TScriptInterface<INotifyFieldValueChanged> ViewModelInterface(TooltipViewModel);
		View->SetViewModel(TooltipViewModelName, ViewModelInterface);
	}

	TooltipViewModel->BroadcastCurrentSnapshot();
}

void UAOItemHoverTooltipWidget::BindTooltipSnapshotChanged()
{
	if (TooltipViewModel == nullptr || TooltipSnapshotChangedHandle.IsValid())
	{
		return;
	}

	TooltipSnapshotChangedHandle = TooltipViewModel->OnTooltipSnapshotChanged().AddUObject(this, &ThisClass::HandleTooltipSnapshotChanged);
}

void UAOItemHoverTooltipWidget::UnbindTooltipSnapshotChanged()
{
	if (TooltipViewModel != nullptr && TooltipSnapshotChangedHandle.IsValid())
	{
		TooltipViewModel->OnTooltipSnapshotChanged().Remove(TooltipSnapshotChangedHandle);
	}

	TooltipSnapshotChangedHandle.Reset();
}

void UAOItemHoverTooltipWidget::HandleTooltipSnapshotChanged()
{
	RefreshDisplay();
}

void UAOItemHoverTooltipWidget::BeginFadeIn()
{
	SetVisibility(ESlateVisibility::HitTestInvisible);

	// 如果旧 Tooltip 正在淡出，这里直接从当前透明度反向接回淡入，
	// 保证新悬浮不会先被旧淡出清空一帧，再重新弹出来。
	const float StartOpacity =
		(FadeState == ETooltipFadeState::FadingOut || FadeState == ETooltipFadeState::Visible)
			? CurrentOpacity
			: 0.0f;

	const float FadeDurationSeconds = FMath::Max(0.0f, FadeInDurationSeconds);
	ApplyAnimatedOpacity(StartOpacity);
	FadeElapsedSeconds = FadeDurationSeconds * FMath::Clamp(StartOpacity, 0.0f, 1.0f);

	if (FadeDurationSeconds <= KINDA_SMALL_NUMBER)
	{
		ApplyAnimatedOpacity(1.0f);
		FadeState = ETooltipFadeState::Visible;
		return;
	}

	FadeState = ETooltipFadeState::FadingIn;
}

void UAOItemHoverTooltipWidget::BeginFadeOut()
{
	// 隐藏前先走一段淡出，而不是立刻 Collapsed，
	// 这样 Tooltip 在鼠标离开时不会生硬闪断。
	const float FadeDurationSeconds = FMath::Max(0.0f, FadeOutDurationSeconds);
	FadeElapsedSeconds = FadeDurationSeconds * FMath::Clamp(1.0f - CurrentOpacity, 0.0f, 1.0f);
	SetVisibility(ESlateVisibility::HitTestInvisible);

	if (FadeDurationSeconds <= KINDA_SMALL_NUMBER)
	{
		ApplyAnimatedOpacity(0.0f);
		FadeState = ETooltipFadeState::Hidden;
		SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	FadeState = ETooltipFadeState::FadingOut;
}

void UAOItemHoverTooltipWidget::ApplyAnimatedOpacity(float InOpacity)
{
	CurrentOpacity = FMath::Clamp(InOpacity, 0.0f, 1.0f);
	SetRenderOpacity(CurrentOpacity);
}

float UAOItemHoverTooltipWidget::ResolveActiveFadeDuration() const
{
	switch (FadeState)
	{
	case ETooltipFadeState::FadingIn:
		return FMath::Max(0.0f, FadeInDurationSeconds);
	case ETooltipFadeState::FadingOut:
		return FMath::Max(0.0f, FadeOutDurationSeconds);
	default:
		return 0.0f;
	}
}

void UAOItemHoverTooltipWidget::RefreshHeaderFromViewModel()
{
	// 先按本次来源切换操作行，再更新图文。没有说明或图标时不复用上一格留下的空白。
	if (TooltipViewModel == nullptr)
	{
		return;
	}

	if (ContextHint)
	{
		ContextHint->SetVisibility(TooltipViewModel->HasContextActions()
			? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}

	if (ItemNameText != nullptr)
	{
		ItemNameText->SetText(TooltipViewModel->GetItemDisplayName());
	}

	if (ItemDescriptionText != nullptr)
	{
		ItemDescriptionText->SetText(TooltipViewModel->GetItemDescription());
		ItemDescriptionText->SetVisibility(TooltipViewModel->GetItemDescription().IsEmpty()
			? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}

	if (ItemIconImage != nullptr)
	{
		ItemIconImage->SetBrush(TooltipViewModel->GetItemIconBrush());
		ItemIconImage->SetVisibility(
			TooltipViewModel->HasValidItemIcon() ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
}
