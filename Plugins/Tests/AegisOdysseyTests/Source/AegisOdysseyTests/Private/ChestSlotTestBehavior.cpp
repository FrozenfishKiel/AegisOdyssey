#include "ChestSlotTestBehavior.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "SmartObjectComponent.h"

USmartObjectComponent* UChestSlotTestBehavior::InstallOnTestActor(AActor* Actor)
{
	if (!IsValid(Actor) || !Actor->GetWorld() || !Actor->GetWorld()->IsGameWorld()
		|| Actor->FindComponentByClass<USmartObjectComponent>())
	{
		return nullptr;
	}

	USmartObjectDefinition* Definition = NewObject<USmartObjectDefinition>();
	FSmartObjectSlotDefinition& Slot = Definition->DebugAddSlot();
	Slot.Offset = FVector3f(0, -90, -30);
	Slot.BehaviorDefinitions.Add(NewObject<UChestSlotTestBehavior>(Definition));
	USmartObjectComponent* Component = NewObject<USmartObjectComponent>(Actor, NAME_None, RF_Transient);
	Component->SetDefinition(Definition);
	Component->SetupAttachment(Actor->GetRootComponent());
	Actor->AddInstanceComponent(Component);
	Component->RegisterComponent();
	return Component;
}
