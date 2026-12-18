#include "AOInventoryItemContextActionWidget.h"

#include "AegisOdyssey/UI/ViewModel/Inventory/MVVM_InventoryItemContextAction.h"
#include "Components/Button.h"
#include "ModelViewViewModel/Public/MVVMSubsystem.h"
#include "ModelViewViewModel/Public/View/MVVMView.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AOInventoryItemContextActionWidget)

void UAOInventoryItemContextActionWidget::SetActionViewModel(UMVVM_InventoryItemContextAction* InActionViewModel)
{
	// 菜单可以保持打开并改指另一件物品。同一行的点击目标和蓝图文案必须同时切到新动作。
	ActionViewModel = InActionViewModel;
	if (UMVVMView* View = UMVVMSubsystem::GetViewFromUserWidget(this))
	{
		// WBP_InventoryContext_Button 的手动源允许为空，回收行时由 MVVM 解绑旧动作。
		View->SetViewModel(TEXT("InventoryItemContextAction"), TScriptInterface<INotifyFieldValueChanged>(InActionViewModel));
	}

	// 回收多余行时也通知蓝图解除旧表现，随后按空动作折叠这一行。
	OnActionViewModelSet(ActionViewModel);
	RefreshFromViewModel();
}

void UAOInventoryItemContextActionWidget::RefreshFromViewModel()
{
	if (ActionButton != nullptr && ActionViewModel != nullptr)
	{
		ActionButton->SetIsEnabled(ActionViewModel->IsEnabled());
	}

	SetVisibility(ActionViewModel != nullptr ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
}

void UAOInventoryItemContextActionWidget::NativeOnInitialized()
{
	// 等父类完成控件初始化后只绑定一次点击，复用这一行时无需再注册。
	Super::NativeOnInitialized();

	if (ActionButton != nullptr)
	{
		ActionButton->OnClicked.AddDynamic(this, &ThisClass::HandleButtonClicked);
	}

	// 创建时主菜单还没有分发动作，无按钮的样式也按同一规则先隐藏。
	RefreshFromViewModel();
}

void UAOInventoryItemContextActionWidget::HandleButtonClicked()
{
	OnInvoked.Broadcast(this);
}
