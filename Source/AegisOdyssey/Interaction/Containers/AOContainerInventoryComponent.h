// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "AegisOdyssey/Inventory/AOInventoryComponent.h"
#include "AOContainerInventoryComponent.generated.h"

// 通用世界容器库存组件。
// 负责把世界中的可交互容器对象正式接入现有库存系统。
UCLASS(ClassGroup = ("AO"), BlueprintType, Blueprintable, meta = (BlueprintSpawnableComponent))
class AEGISODYSSEY_API UAOContainerInventoryComponent : public UAOInventoryComponent
{
	GENERATED_BODY()

public:
	UAOContainerInventoryComponent(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	// 为新生成的掉落容器准备独立的物品实例及额外返还物。只写尚未开放的空容器，失败由生成方撤销容器。
	bool InitializeDrop(const TArray<FAOInventoryEntry>& Contents, const FAOInventoryReceiveBatch& Overflow);

protected:
	// 在服务端初始化容器默认槽位。
	virtual void BeginPlay() override;

	// 按照配置补齐容器槽位。
	virtual void InitializeOrRefreshInventorySlots() override;
};
