#pragma once

#include "CoreMinimal.h"
#include "AegisOdyssey/UI/ViewModel/AOMVVMViewModelBase.h"
#include "Styling/SlateBrush.h"
#include "MVVM_ItemHoverTooltip.generated.h"

class UAOInventoryItemDefinition;

// HUD 全局唯一的物品悬浮信息框 ViewModel。
// 它只保存当前正在显示的 Tooltip 快照，不持有库存或制造系统里的长期业务真相。
UCLASS(Blueprintable)
class AEGISODYSSEY_API UMVVM_ItemHoverTooltip : public UAOMVVMViewModelBase
{
	GENERATED_BODY()

public:
	DECLARE_MULTICAST_DELEGATE(FOnTooltipSnapshotChanged);

	UMVVM_ItemHoverTooltip(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	// 发布当前物品、位置与操作提示。旧来源离开不会收回新卡片。
	void ShowTooltip(const UAOInventoryItemDefinition* ItemDefinition, const FVector2D& InScreenSpacePosition,
		const UObject* SourceToken, bool bInHasContextActions = false, float InSourceWidth = 0.f);

	// 返回来源在布局中的宽度，定位时让整行配方或物品格保持可见。
	float GetSourceWidth() const { return SourceWidth; }

	// 返回这次悬停是否有右键菜单，点击时仍须按最新物品状态重新判定。
	bool HasContextActions() const { return bHasContextActions; }

	// 只有当前活动来源自己离开时，才允许关闭 Tooltip。
	void HideTooltip(const UObject* SourceToken);

	// 强制关闭当前 Tooltip，不校验来源。
	void ForceHideTooltip();

	// 菜单 / Tooltip Widget 复用时，把当前整份快照重播给现有绑定。
	void BroadcastCurrentSnapshot();

	// 纯 C++ Widget 也需要知道“当前整份快照已经换了一次”，
	// 这样在没有额外蓝图绑定的情况下，仍然能跟着 Show / Hide 正常刷新显示。
	FOnTooltipSnapshotChanged& OnTooltipSnapshotChanged() { return TooltipSnapshotChangedEvent; }

	UFUNCTION(BlueprintPure, FieldNotify, Category = "AO|Item Tooltip")
	FText GetItemDisplayName() const { return ItemDisplayName; }

	UFUNCTION(BlueprintPure, FieldNotify, Category = "AO|Item Tooltip")
	FText GetItemDescription() const { return ItemDescription; }

	UFUNCTION(BlueprintPure, FieldNotify, Category = "AO|Item Tooltip")
	FSlateBrush GetItemIconBrush() const { return ItemIconBrush; }

	UFUNCTION(BlueprintPure, FieldNotify, Category = "AO|Item Tooltip")
	bool HasValidItemIcon() const { return bHasValidItemIcon; }

	UFUNCTION(BlueprintPure, FieldNotify, Category = "AO|Item Tooltip")
	bool IsTooltipVisible() const { return bTooltipVisible; }

	UFUNCTION(BlueprintPure, FieldNotify, Category = "AO|Item Tooltip")
	FVector2D GetScreenSpacePosition() const { return ScreenSpacePosition; }

private:
	// 以下 Setter 只维护“当前 Tooltip 显示快照”，
	// 不回写库存或制造系统里的底层数据。
	void SetItemDisplayName(const FText& InItemDisplayName);
	void SetItemDescription(const FText& InItemDescription);
	void SetItemIconBrush(const FSlateBrush& InItemIconBrush);
	void SetHasValidItemIcon(bool bInHasValidItemIcon);
	void SetTooltipVisible(bool bInTooltipVisible);
	void SetScreenSpacePosition(const FVector2D& InScreenSpacePosition);
	// 清空物品、位置和操作提示，供下一次悬停复用。
	void ResetDisplay();

private:
	// 当前活动 Tooltip 的本地来源标识。
	// 只用来判断 Hide 请求是不是来自当前真正悬浮着的那个条目。
	TWeakObjectPtr<const UObject> ActiveSourceToken;

	// 当前来源是否提供右键操作。显示和清空快照时写入，悬停卡据此收放底栏。
	bool bHasContextActions = false;

	// 悬停条目的布局宽度。进入时记录，收起时清零，卡片据此避开不同宽度的来源。
	float SourceWidth = 0.f;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Getter = GetItemDisplayName, Category = "AO|Item Tooltip",
		meta = (AllowPrivateAccess = "true"))
	FText ItemDisplayName;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Getter = GetItemDescription, Category = "AO|Item Tooltip",
		meta = (AllowPrivateAccess = "true"))
	FText ItemDescription;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Getter = GetItemIconBrush, Category = "AO|Item Tooltip",
		meta = (AllowPrivateAccess = "true"))
	FSlateBrush ItemIconBrush;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Getter = HasValidItemIcon, Category = "AO|Item Tooltip",
		meta = (AllowPrivateAccess = "true"))
	bool bHasValidItemIcon = false;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Getter = IsTooltipVisible, Category = "AO|Item Tooltip",
		meta = (AllowPrivateAccess = "true"))
	bool bTooltipVisible = false;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Getter = GetScreenSpacePosition, Category = "AO|Item Tooltip",
		meta = (AllowPrivateAccess = "true"))
	FVector2D ScreenSpacePosition = FVector2D::ZeroVector;

	FOnTooltipSnapshotChanged TooltipSnapshotChangedEvent;
};
