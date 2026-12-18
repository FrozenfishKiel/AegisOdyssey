// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/PawnComponent.h"
#include "AOInventoryManagerComponent.generated.h"

UCLASS(Abstract)
class AEGISODYSSEY_API UAOInventoryManagerComponent : public UPawnComponent
{
	GENERATED_BODY()
public:
	UAOInventoryManagerComponent(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());
};
