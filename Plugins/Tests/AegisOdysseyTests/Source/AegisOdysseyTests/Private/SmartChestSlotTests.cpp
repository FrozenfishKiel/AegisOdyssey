#if WITH_DEV_AUTOMATION_TESTS

#include "ChestSlotTestBehavior.h"
#include "AIController.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"
#include "SmartObjectComponent.h"
#include "SmartObjectRequestTypes.h"
#include "SmartObjectSubsystem.h"
#include "Tests/AutomationCommon.h"

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FSmartChestSlotTest, "AegisOdyssey.SmartObjects.Chest",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

void FSmartChestSlotTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	Names = { TEXT("PlayerUsesFirst"), TEXT("AIUsesFirst"), TEXT("AICancelsReservation") };
	Commands = Names;
}

bool FSmartChestSlotTest::RunTest(const FString& Scenario)
{
	FTestWorldWrapper TestWorld;
	if (!TestWorld.CreateTestWorld(EWorldType::Game))
	{
		TestWorld.ForwardErrorMessages(this);
		return false;
	}
	UWorld* World = TestWorld.GetTestWorld();
	World->GetWorldSettings()->DefaultGameMode = AGameModeBase::StaticClass();
	if (!TestWorld.BeginPlayInTestWorld())
	{
		TestWorld.ForwardErrorMessages(this);
		return false;
	}

	UClass* ChestClass = LoadClass<AActor>(nullptr,
		TEXT("/Game/Games/Interaction/Container/Chest/BP_Chest.BP_Chest_C"));
	if (!TestNotNull(TEXT("Chest blueprint loads"), ChestClass))
	{
		return false;
	}
	AActor* Chest = World->SpawnActor<AActor>(ChestClass);
	APlayerController* Player = World->SpawnActor<APlayerController>();
	AAIController* AI = World->SpawnActor<AAIController>();
	USmartObjectSubsystem* Objects = World->GetSubsystem<USmartObjectSubsystem>();
	if (!TestNotNull(TEXT("Chest instance"), Chest) || !TestNotNull(TEXT("Player controller"), Player)
		|| !TestNotNull(TEXT("AI controller"), AI) || !TestNotNull(TEXT("Smart Object subsystem"), Objects))
	{
		return false;
	}

	USmartObjectComponent* Component = UChestSlotTestBehavior::InstallOnTestActor(Chest);
	if (!TestNotNull(TEXT("Test slot component installed"), Component))
	{
		return false;
	}

	const bool bPlayerFirst = Scenario == TEXT("PlayerUsesFirst");
	const FSmartObjectActorUserData First(bPlayerFirst ? static_cast<AController*>(Player) : AI);
	const FSmartObjectActorUserData Second(bPlayerFirst ? static_cast<AController*>(AI) : Player);
	const FConstStructView FirstUser = FConstStructView::Make(First);
	const FConstStructView SecondUser = FConstStructView::Make(Second);
	FSmartObjectRequestFilter Filter;
	Filter.BehaviorDefinitionClasses.Add(UChestSlotTestBehavior::StaticClass());
	TArray<FSmartObjectSlotHandle> Slots;
	Objects->FindSlots(Component->GetRegisteredHandle(), Filter, Slots, FirstUser);
	if (!TestEqual(TEXT("One use position is available"), Slots.Num(), 1))
	{
		return false;
	}
	const FSmartObjectSlotHandle UseSlot = Slots[0];
	const auto FirstClaim = Objects->MarkSlotAsClaimed(UseSlot, Filter.ClaimPriority, FirstUser);
	if (!TestTrue(TEXT("First user reserves the slot"), FirstClaim.IsValid()))
	{
		return false;
	}
	TestFalse(TEXT("Second user cannot take a reservation"),
		Objects->MarkSlotAsClaimed(UseSlot, Filter.ClaimPriority, SecondUser).IsValid());
	if (Scenario != TEXT("AICancelsReservation"))
	{
		TestNotNull(TEXT("First user begins using the chest"), Objects->MarkSlotAsOccupied<UChestSlotTestBehavior>(FirstClaim));
		TestFalse(TEXT("Second user cannot take an occupied slot"),
			Objects->MarkSlotAsClaimed(UseSlot, Filter.ClaimPriority, SecondUser).IsValid());
	}

	if (!TestTrue(TEXT("First user releases the slot"), Objects->MarkSlotAsFree(FirstClaim)))
	{
		return false;
	}
	Slots.Reset();
	Objects->FindSlots(Component->GetRegisteredHandle(), Filter, Slots, SecondUser);
	if (!TestTrue(TEXT("Second user can find the same slot after release"), Slots.Contains(UseSlot)))
	{
		return false;
	}
	const auto SecondClaim = Objects->MarkSlotAsClaimed(UseSlot, Filter.ClaimPriority, SecondUser);
	if (!TestTrue(TEXT("Second user reserves the released slot"), SecondClaim.IsValid()))
	{
		return false;
	}
	TestNotNull(TEXT("Second user begins using the chest"), Objects->MarkSlotAsOccupied<UChestSlotTestBehavior>(SecondClaim));
	TestTrue(TEXT("Second user releases the slot"), Objects->MarkSlotAsFree(SecondClaim));
	TestTrue(TEXT("Slot ends free"), Objects->GetSlotState(UseSlot) == ESmartObjectSlotState::Free);
	return !HasAnyErrors();
}

#endif
