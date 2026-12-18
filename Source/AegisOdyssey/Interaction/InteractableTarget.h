// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "InteractionOption.h"
#include "InteractableTarget.generated.h"

// 交互选项构建器。
// 目标对象在 GatherInteractionOptions 中通过它向外填充当前可用的交互选项。
class FInteractionOptionBuilder
{
public:
	FInteractionOptionBuilder(TScriptInterface<IInteractableTarget> InterfaceTargetScope, TArray<FInteractionOption>& InteractOptions, const AActor* InInstigator = nullptr)
		: Scope(InterfaceTargetScope)
		, Options(InteractOptions)
		, Instigator(InInstigator)
	{
	}
	const AActor* GetInstigator() const { return Instigator; }

	// 将一个交互选项加入结果集，并自动回填当前所属的交互目标。
	void AddInteractionOption(const FInteractionOption& Option)
	{
		FInteractionOption& OptionEntry = Options.Add_GetRef(Option);
		OptionEntry.InteractableTarget = Scope;
	}

private:
	// 当前正在生成交互选项的目标对象。
	TScriptInterface<IInteractableTarget> Scope;

	// 外部传入的交互选项结果数组。
	TArray<FInteractionOption>& Options;
	const AActor* Instigator;
};

// 可交互目标接口。
// 交互能力只负责发现与分发，具体行为由实现该接口的对象自己决定。
UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class UInteractableTarget : public UInterface
{
	GENERATED_BODY()
};

class AEGISODYSSEY_API IInteractableTarget
{
	GENERATED_BODY()

public:
	// 收集当前目标对外暴露的交互选项。
	virtual void GatherInteractionOptions(FInteractionOptionBuilder& OptionBuilder) = 0;

	// 允许目标在真正执行交互前，对事件数据做最后补充或修正。
	virtual void CustomizeInteractionEventData(const FGameplayTag& InteractionEventTag, FGameplayEventData& InOutEventData) { }

	// 首参就是选中操作的 ActionTag。服务器开始、维持长按和提交前都可询问，不应在此扣料或占位。
	virtual bool CanExecuteInteraction(const FGameplayTag& InteractionEventTag, const FGameplayEventData& EventData) const { return true; }

	// 服务器仅在资格与时长都满足后提交一次，false 表示操作失败，不再尝试其他选项。
	virtual bool ExecuteInteraction(const FGameplayTag& InteractionEventTag, const FGameplayEventData& EventData) { return false; }
};
