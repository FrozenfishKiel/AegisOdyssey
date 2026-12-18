#pragma once

#include "SmartObjectDefinition.h"
#include "ChestSlotTestBehavior.generated.h"

class USmartObjectComponent;

UCLASS(Transient, NotBlueprintable, HideDropdown)
class UChestSlotTestBehavior : public USmartObjectBehaviorDefinition
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category="Tests")
	static USmartObjectComponent* InstallOnTestActor(AActor* Actor);
};
