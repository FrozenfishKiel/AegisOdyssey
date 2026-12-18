// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "Blueprint/UserWidget.h"
#include "CommonActivatableWidget.h"
#include "InteractionOption.generated.h"

class IInteractableTarget;
class UAbilitySystemComponent;
class UTexture2D;

/**
 * 交互选项描述。
 * 它表示当前目标对象向外暴露出的一个候选交互动作。
 */
USTRUCT(BlueprintType)
struct FInteractionOption
{
	GENERATED_BODY()

public:
	/** 这个选项所属的交互目标，由构建器自动回填。 */
	UPROPERTY(BlueprintReadWrite, Category = "AO|Interaction")
	TScriptInterface<IInteractableTarget> InteractableTarget;

	/** 目标内唯一的操作身份。对象提供，角色和服务器用它匹配本次请求，重排列表不改变操作。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AO|Interaction")
	FGameplayTag ActionTag;

	/** 完成操作需要连续保持的秒数。对象设置，服务器计时，零表示按下即可提交。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AO|Interaction", meta=(ClampMin="0"))
	float HoldSeconds = 0.f;

	/** 当前阻止操作的原因。对象重新查询时填写，非空时允许浏览但拒绝提交。 */
	UPROPERTY(BlueprintReadOnly, Category = "AO|Interaction")
	FText DisabledReason;

	/** 场景中这组操作所属的对象名称。对象提供，列表用来区分多组同类动作。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AO|Interaction")
	FText TargetName;

	/** 对象的现有物品图标。可由目标从物品定义取出，列表在组标题或单项左侧显示。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AO|Interaction")
	TObjectPtr<UTexture2D> Icon = nullptr;

	/** 选项主标题。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AO|Interaction")
	FText Text;

	/** 选项副标题或补充提示。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AO|Interaction")
	FText SubText;

	/** 旧拾取物蓝图的能力配置。保留序列化兼容，角色按 ActionTag 请求，不再额外激活第二次拾取。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AO|Interaction")
	TSubclassOf<UGameplayAbility> InteractionAbilityToGrant = nullptr;

	/** 既有蓝图拆分结构引脚保留的旧句柄。当前操作不从客户端句柄判断资格。 */
	UPROPERTY(BlueprintReadOnly, Category = "AO|Interaction")
	FGameplayAbilitySpecHandle TargetInteractionAbilityHandle;

	/** 既有选项蓝图结构中的能力组件引用。当前扫描不填充，不能作为交互的前置条件。 */
	UPROPERTY(BlueprintReadOnly, Category = "AO|Interaction")
	TObjectPtr<UAbilitySystemComponent> TargetAbilitySystem = nullptr;

	/** 这个选项正式执行后希望打开的 UI 类。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AO|Interaction")
	TSoftClassPtr<UCommonActivatableWidget> InteractionWidgetClass;

public:
	// 选择只绑定到这一个对象的这一种操作，名称、禁用原因和进度变化不抢走焦点。
	bool IsSameAction(const FInteractionOption& Other) const
	{
		return InteractableTarget.GetObject() == Other.InteractableTarget.GetObject() && ActionTag == Other.ActionTag;
	}

	// 对比行内容时按实际显示的文字判断，避免现场构造的 FText 每次扫描都被当作新提示。
	bool operator==(const FInteractionOption& Other) const
	{
		return IsSameAction(Other) && HoldSeconds == Other.HoldSeconds && Icon == Other.Icon &&
			TargetName.EqualTo(Other.TargetName) && DisabledReason.EqualTo(Other.DisabledReason) &&
			InteractionAbilityToGrant == Other.InteractionAbilityToGrant &&
			TargetAbilitySystem == Other.TargetAbilitySystem &&
			TargetInteractionAbilityHandle == Other.TargetInteractionAbilityHandle &&
			InteractionWidgetClass == Other.InteractionWidgetClass &&
			Text.EqualTo(Other.Text) && SubText.EqualTo(Other.SubText);
	}

	FORCEINLINE bool operator!=(const FInteractionOption& Other) const
	{
		return !operator==(Other);
	}

};
