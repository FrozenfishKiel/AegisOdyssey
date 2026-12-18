// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "InteractableTarget.h"
#include "InteractionStatics.generated.h"

/**
 * 交互相关的静态辅助函数集合。
 * 只解析目标及会话选项，发起和计时归角色的交互组件。
 */
UCLASS()
class AEGISODYSSEY_API UInteractionStatics : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UInteractionStatics();

	/** 从交互接口对象中反查所属 Actor。 */
	UFUNCTION(BlueprintCallable, Category = "AO|Interaction")
	static AActor* GetActorFromInteractableTarget(TScriptInterface<IInteractableTarget> InteractableTarget);

	// 旧箱子和角色背包的打开操作沿用原配置，显式标签保持原义。
	static FGameplayTag GetContainerAction(const FInteractionOption& Option);

	// 按操作标识定位原始配置，列表增删或排序不改变会话对应的界面。
	static const FInteractionOption* FindContainerAction(const TArray<FInteractionOption>& Options, FGameplayTag Action);

	// 兼容旧控制器转发的组件名。指定组件已消失时返回空。
	static TScriptInterface<IInteractableTarget> ResolveInteractableTarget(AActor* TargetActor, FName TargetComponentName);
};
