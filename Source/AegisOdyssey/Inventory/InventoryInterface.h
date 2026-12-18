// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "InventoryInterface.generated.h"

class UAOInventoryComponent;
// This class does not need to be modified.
UINTERFACE(MinimalAPI)
class UInventoryInterface : public UInterface
{
	GENERATED_BODY()
};

/**
 * 
 */
class AEGISODYSSEY_API IInventoryInterface
{
	GENERATED_BODY()

	// Add interface functions to this class. This is the class that will be inherited to implement this interface.
public:
	virtual UAOInventoryComponent* GetInventoryComponent() = 0;

	// 世界容器为查看面板提供与交互列表一致的名称。只有库存而没有容器面板的对象不提供标题。
	virtual FText GetContainerTitle() const { return FText::GetEmpty(); }
};
