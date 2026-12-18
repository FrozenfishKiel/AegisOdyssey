#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Tests/AutomationEditorCommon.h"
#include "Editor.h"
#include "EngineUtils.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "PlayInEditorDataTypes.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "GameFramework/PlayerController.h"
#include "AegisOdyssey/Equipment/AOQuickBarComponent.h"
#include "AegisOdyssey/Equipment/AOWeaponManagerComponent.h"
#include "AegisOdyssey/Equipment/AOEquipmentInstance.h"
#include "AegisOdyssey/Inventory/AOBackPackComponent.h"
#include "AegisOdyssey/Inventory/AOInventoryItemDefinition.h"
#include "AegisOdyssey/Items/AOItem.h"
#include "AegisOdyssey/Items/AODroppedItem.h"
#include "AegisOdyssey/Interaction/Containers/AODroppedBag.h"

namespace
{
struct FInventoryPeer
{
	APawn* Pawn = nullptr;
	UAOQuickBarComponent* Bar = nullptr;
	UAOBackPackComponent* Pack = nullptr;
	UAOWeaponManagerComponent* Manager = nullptr;

	bool SetPawn(APawn* InPawn)
	{
		if (!InPawn)
		{
			return false;
		}
		Pawn = InPawn;
		Bar = Pawn->FindComponentByClass<UAOQuickBarComponent>();
		Pack = Pawn->FindComponentByClass<UAOBackPackComponent>();
		Manager = Pawn->FindComponentByClass<UAOWeaponManagerComponent>();
		return Bar && Pack && Manager && Bar->IsValidInventorySlotIndex(0) && Pack->IsValidInventorySlotIndex(0);
	}

	bool Matches(bool bInBar) const
	{
		const FAOInventoryEntry* Source = (bInBar ? static_cast<UAOInventoryComponent*>(Bar) : Pack)->GetInventoryEntryAtSlot(0);
		if (!Source->Instance || Source->StackCount != 1 || (bInBar ? Pack->HasItemAtSlot(0) : Bar->HasItemAtSlot(0)))
		{
			return false;
		}
		TArray<AActor*> Attached;
		Pawn->GetAttachedActors(Attached);
		Attached.RemoveAll([](const AActor* Actor) { return !IsValid(Actor) || !Actor->IsA<AAOItem>(); });
		UAOEquipmentInstance* Held = Manager->GetCurrentWeaponInstance();
		return bInBar ? Held == Source->Instance && Attached.Num() == 1 && Held->GetSpawnedActors().Contains(Attached[0])
			: !Held && Attached.IsEmpty();
	}

	// 只有源格和手持都已清空、铁剑和装有六根木棍的袋子各出现一次，才返回可拾取的剑。
	AAODroppedItem* FindCompletedDrop() const
	{
		// 槽位、刚体和子对象可以分帧抵达。每次都按这个玩家所在的世界重查，不用服务端结果代替客户端。
		if (Bar->HasItemAtSlot(0) || Bar->HasItemAtSlot(1) || Manager->GetCurrentWeaponInstance()) return nullptr;
		TActorIterator<AAODroppedItem> Sword(Pawn->GetWorld());
		TActorIterator<AAODroppedBag> Bag(Pawn->GetWorld());
		if (!Sword || !Bag || !Sword->PickUpBox->IsSimulatingPhysics() ||
			!CastChecked<UBoxComponent>(Bag->GetRootComponent())->IsSimulatingPhysics() ||
			(!Sword->DefaultSkeletalMesh->GetSkeletalMeshAsset() && !Sword->DefaultStaticMesh->GetStaticMesh())) return nullptr;
		const FInventoryPickUp Pickup = Sword->GetPickUpInventory();
		const auto* Materials = Bag->GetInventoryComponent()->GetInventoryEntryAtSlot(0);
		if (Pickup.Instances.Num() != 1 || Pickup.Instances[0].StackCount != 1 ||
			Pickup.Instances[0].Item->GetOuter() != *Sword ||
			!Materials || !Materials->Instance || Materials->StackCount != 6 ||
			!Materials->Instance->GetItemCDO() || Materials->Instance->GetItemCDO()->GetClass()->GetFName() != TEXT("BP_WoodStick_Definition_C"))
			return nullptr;
		AAODroppedItem* Result = *Sword;
		++Sword;
		++Bag;
		return Sword || Bag ? nullptr : Result;
	}
};

class FCheckRemoteInventoryUse : public IAutomationLatentCommand
{
public:
	explicit FCheckRemoteInventoryUse(FAutomationTestBase* InTest) : Test(InTest) {}

	// 驱动双人联机中的换格、批量丢弃与拾回，直到两端都恢复手持或超时。
	bool Update() override
	{
		// 由主机向远端角色发物品。每阶段先等两端同步，再从实际客户端组件请求下一次操作。
		if (Phase == EPhase::Start)
		{
			FRequestPlaySessionParams Params;
			Params.EditorPlaySettings = DuplicateObject(GetDefault<ULevelEditorPlaySettings>(), GetTransientPackage());
			Params.EditorPlaySettings->SetPlayNetMode(PIE_ListenServer);
			Params.EditorPlaySettings->SetRunUnderOneProcess(true);
			Params.EditorPlaySettings->SetPlayNumberOfClients(2);
			GEditor->RequestPlaySession(Params);
			Phase = EPhase::Give;
			Deadline = FPlatformTime::Seconds() + 90.0;
			return false;
		}

		if (FPlatformTime::Seconds() > Deadline)
		{
			Test->AddError(FString::Printf(TEXT("Timed out waiting for %s"), *Expected));
			return true;
		}

		FInventoryPeer Server, Client;
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			UWorld* World = Context.World();
			if (!World || Context.WorldType != EWorldType::PIE)
			{
				continue;
			}
			for (auto It = World->GetPlayerControllerIterator(); It; ++It)
			{
				APlayerController* PC = It->Get();
				if (PC && World->GetNetMode() == NM_ListenServer && !PC->IsLocalController())
				{
					Server.SetPawn(PC->GetPawn());
				}
				else if (PC && World->GetNetMode() == NM_Client && PC->IsLocalController())
				{
					Client.SetPawn(PC->GetPawn());
				}
			}
		}
		if (!Server.Bar || !Server.Pack || !Server.Manager || !Client.Bar || !Client.Pack || !Client.Manager ||
			!Server.Bar->IsValidInventorySlotIndex(0) || !Client.Pack->IsValidInventorySlotIndex(0) ||
			!Client.Bar->IsValidInventorySlotIndex(0) || !Server.Pack->IsValidInventorySlotIndex(0))
		{
			return false;
		}

		if (Phase == EPhase::Give)
		{
			if (!Test->TestFalse(TEXT("Remote pawn begins unarmed"), Server.Manager->GetCurrentWeaponInstance() != nullptr) ||
				!Test->TestFalse(TEXT("Starting quick slot is empty"), Server.Bar->HasItemAtSlot(0)) ||
				!Test->TestFalse(TEXT("Starting backpack slot is empty"), Server.Pack->HasItemAtSlot(0)))
			{
				return true;
			}
			const auto Sword = LoadClass<UAOInventoryItemDefinition>(nullptr, TEXT("/Game/Games/Items/Weapons/Sword/IronSword/BP_IronSwordDefinition.BP_IronSwordDefinition_C"));
			if (!Test->TestNotNull(TEXT("Iron sword definition"), Sword))
			{
				return true;
			}
			int32 Count = 1;
			bool bAdded = false;
			Server.Bar->AddItemDefinition(nullptr, Sword, Count, bAdded);
			if (bAdded)
			{
				Phase = EPhase::MoveOut;
				Expected = TEXT("the granted sword in both hands");
			}
			return false;
		}

		if (Phase == EPhase::WaitDrop)
		{
			// 两端都出现实物后才请求回收，防止在首次复制前销毁，掩盖远端缺模型或缺内容。
			AAODroppedItem* Sword = Server.FindCompletedDrop();
			if (!Sword || !Client.FindCompletedDrop()) return false;
			Test->AddInfo(TEXT("Both peers released the held item and received one physical sword and one bag with six sticks."));
			FGameplayEventData Event;
			Event.Instigator = Server.Pawn;
			if (!Test->TestTrue(TEXT("Server accepts the dropped sword"), Sword->ExecuteInteraction(
				FGameplayTag::RequestGameplayTag(TEXT("Interaction.Pickup")), Event))) return true;
			Phase = EPhase::Reclaimed;
			Expected = TEXT("the reclaimed sword equipped on both peers");
			return false;
		}

		const bool bInBar = Phase != EPhase::MoveBack;
		if (!Server.Matches(bInBar) || !Client.Matches(bInBar))
		{
			return false;
		}
		if (Phase == EPhase::Reclaimed)
		{
			Test->AddInfo(TEXT("Reclaimed sword re-equipped once on each peer."));
			return true;
		}
		if (Phase == EPhase::AddMaterials)
		{
			Test->AddInfo(TEXT("Returning the sword re-equipped exactly one actor on server and client."));
			const auto Sticks = LoadClass<UAOInventoryItemDefinition>(nullptr, TEXT("/Game/Games/Items/Resourece/Wood/BP_WoodStick_Definition.BP_WoodStick_Definition_C"));
			if (!Test->TestNotNull(TEXT("Wood stick definition"), Sticks)) return true;
			int32 Count = 6;
			bool bAdded = false;
			Server.Bar->AddItemDefinition(nullptr, Sticks, Count, bAdded);
			if (!Test->TestTrue(TEXT("Granted wood sticks"), bAdded)) return true;
			Phase = EPhase::Drop;
			Expected = TEXT("the replicated stack of wood sticks");
			Deadline = FPlatformTime::Seconds() + 15.0;
			return false;
		}
		if (Phase == EPhase::Drop)
		{
			const auto* Materials = Client.Bar->GetInventoryEntryAtSlot(1);
			if (!Materials || !Materials->Instance || Materials->StackCount != 6) return false;
			Client.Bar->ServerDropItems({{0, Client.Bar->GetInventoryEntryAtSlot(0)->Instance, 1}, {1, Materials->Instance, 6}});
			Phase = EPhase::WaitDrop;
			Expected = TEXT("the replicated sword, bag contents, empty slots and empty hands");
			return false;
		}

		auto* Bar = static_cast<UAOInventoryComponent*>(Client.Bar);
		auto* Pack = static_cast<UAOInventoryComponent*>(Client.Pack);
		if (!Test->TestTrue(TEXT("Client submits inventory exchange"), UAOInventoryComponent::ExecuteExchangeRequest(
			bInBar ? Bar : Pack, 0, bInBar ? Pack : Bar, 0)))
		{
			return true;
		}
		Test->AddInfo(bInBar ? TEXT("Client moved its equipped sword to the backpack.")
			: TEXT("Both peers released the weapon actor. Client moved the stored sword back."));
		Phase = bInBar ? EPhase::MoveBack : EPhase::AddMaterials;
		Expected = bInBar ? TEXT("the stored sword and empty hands on both peers") : TEXT("the re-equipped sword on both peers");
		return false;
	}

private:
	enum class EPhase { Start, Give, MoveOut, MoveBack, AddMaterials, Drop, WaitDrop, Reclaimed };
	FAutomationTestBase* Test;
	EPhase Phase = EPhase::Start;
	double Deadline = 0.0;
	FString Expected = TEXT("initialized remote pawn inventories");
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRemoteInventorySlotUseTest, "AegisOdyssey.Inventory.ActiveUse.RemoteTransfer",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRemoteInventorySlotUseTest::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/Levels/TestMap")));
	ADD_LATENT_AUTOMATION_COMMAND(FCheckRemoteInventoryUse(this));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}

#endif

