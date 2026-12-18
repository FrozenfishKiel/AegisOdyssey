#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "AOInventoryItemContextActionWidget.generated.h"

class UButton;
class UMVVM_InventoryItemContextAction;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FAOInventoryItemContextActionWidgetInvoked, UAOInventoryItemContextActionWidget*, ActionWidget);

// 右键菜单中的单个动作项 Widget。
// 样式完全交给蓝图承载，C++ 只负责注入动作项 ViewModel、同步基础交互状态并转发点击。
// 你可以把它理解成“菜单里的一行”，而不是会自己决定业务逻辑的按钮类。
UCLASS()
class AEGISODYSSEY_API UAOInventoryItemContextActionWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 接收主菜单本次分发的动作并刷新这一行。传入空值时释放原动作并隐藏行。
	UFUNCTION(BlueprintCallable, Category = "AO|Inventory Context Menu")
	void SetActionViewModel(UMVVM_InventoryItemContextAction* InActionViewModel);

	// 返回当前行代表的动作，供主菜单响应点击。按钮蓝图的数据源由 SetActionViewModel 同步更新。
	UFUNCTION(BlueprintPure, Category = "AO|Inventory Context Menu")
	UMVVM_InventoryItemContextAction* GetActionViewModel() const { return ActionViewModel; }

	// 按当前动作项 ViewModel 刷新显示态。
	// 目前主要负责同步按钮可点击状态、可见性等基础表现，不在这里决定按钮文案和业务语义。
	UFUNCTION(BlueprintCallable, Category = "AO|Inventory Context Menu")
	void RefreshFromViewModel();

	// 对外广播“这一行动作被点击了”。
	// 主菜单 Widget 会监听这个事件，再把执行链回收到统一的菜单逻辑中。
	UPROPERTY(BlueprintAssignable)
	FAOInventoryItemContextActionWidgetInvoked OnInvoked;

protected:
	// Widget 初始化入口。
	// 这里主要做一次性的按钮事件绑定，并补一次首帧显示同步。
	virtual void NativeOnInitialized() override;

	// 内部按钮点击回调。
	// 当前类不自己执行库存逻辑，只负责把“这行被点了”这个事实向外广播。
	UFUNCTION()
	void HandleButtonClicked();

	// Blueprint 扩展点。
	// 当动作项 ViewModel 被替换时，蓝图可以在这里绑定文本、图标、样式切换或过渡表现。
	UFUNCTION(BlueprintImplementableEvent, Category = "AO|Inventory Context Menu")
	void OnActionViewModelSet(UMVVM_InventoryItemContextAction* InActionViewModel);

protected:
	// 动作项主按钮。
	// 它承载这一行动作的主要点击区域，具体视觉样式、排版和交互动效都由蓝图负责。
	UPROPERTY(Transient, meta = (BindWidgetOptional))
	TObjectPtr<UButton> ActionButton = nullptr;

	// 这一行代表的菜单动作，由主菜单分发或清空。点击时读取的对象与按钮蓝图绑定的对象相同。
	UPROPERTY(BlueprintReadOnly, Category = "AO|Inventory Context Menu", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UMVVM_InventoryItemContextAction> ActionViewModel = nullptr;
};
