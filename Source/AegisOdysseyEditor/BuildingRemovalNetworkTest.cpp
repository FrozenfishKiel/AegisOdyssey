#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Tests/AutomationEditorCommon.h"
#include "InteractionTestAim.h"
#include "Editor.h"
#include "EngineUtils.h"
#include "PlayInEditorDataTypes.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "GameFramework/PlayerController.h"
#include "GeometryCollection/GeometryCollectionComponent.h"
#include "GeometryCollection/GeometryCollectionObject.h"
#include "AegisOdyssey/Building/AOBuildingFracture.h"
#include "AegisOdyssey/Crafting/AOWorkbench.h"
#include "AegisOdyssey/Crafting/Components/AOCraftingComponent.h"
#include "AegisOdyssey/Interaction/AOInteractionComponent.h"
#include "AegisOdyssey/Interaction/AOInteractionSessionComponent.h"
#include "AegisOdyssey/Interaction/Containers/AODroppedBag.h"
#include "AegisOdyssey/Inventory/AOBackPackComponent.h"
#include "AegisOdyssey/Items/AOItemCatalogTypes.h"
#include "AegisOdyssey/System/AOGameData.h"

namespace
{
	// 每次从关卡和两端实时槽位重新取值，垃圾回收期间不保留建筑或物品的强引用。
	class FCheckBuildingRemoval final : public IAutomationLatentCommand
	{
	public:
		// 复用当前测试的结果收集器，让任何阶段的断言失败都能结束本轮 PIE。
		explicit FCheckBuildingRemoval(FAutomationTestBase& InTest) : Test(InTest) {}
		// 同一局复查长按与技能命中的物品结算、双端碎裂和清理，回收与失败路径应始终没有碎片。
		virtual bool Update() override;

	private:
		// 本轮验收报告，框架持有，测试步骤只追加断言。
		FAutomationTestBase& Test;
		// 等待的真实观察结果。每次提交后必须等两端都达到预期才能继续。
		enum class EStep { Start, Move, Cancel, Use, Smelt, Paid, Hold, Dismantle, Open, Take, Empty, Recover, Compete, Effects, Replicated, Cull, Cleanup };
		// 当前正在核对的阶段，只有两端达到预期才推进。
		EStep Step = EStep::Start;
		// 从请求启动 PIE 算起的实际时间上限，复现网络不同步时报告具体阶段。
		double Deadline = 0;
		// 当前阶段的服务端游戏时间界限。取消和拆除后按它等待复查，拆除同步超时则据此报告两端差异。
		double CheckAfter = 0;
		// 拆除前记下的服务端熔炉。弱引用不阻止回收，开袋前据此检查旧对象是否已清理。
		TWeakObjectPtr<AActor> Removed;
	};

	bool FCheckBuildingRemoval::Update()
	{
		// 新开双人监听服，远端提交生产、长按和取物。双人竞争结束后，用隔离的三座建筑测试效果范围。
		if (Step == EStep::Start)
		{
			FRequestPlaySessionParams Params;
			Params.EditorPlaySettings = DuplicateObject(GetDefault<ULevelEditorPlaySettings>(), GetTransientPackage());
			Params.EditorPlaySettings->SetPlayNetMode(PIE_ListenServer);
			Params.EditorPlaySettings->SetRunUnderOneProcess(true);
			Params.EditorPlaySettings->SetPlayNumberOfClients(2);
			GEditor->RequestPlaySession(Params);
			Step = EStep::Move;
			Deadline = FPlatformTime::Seconds() + 65;
			return false;
		}
		if (FPlatformTime::Seconds() > Deadline)
		{
			Test.AddError(FString::Printf(TEXT("建筑联机验收超时，阶段 %d"), int32(Step)));
			return true;
		}
		APawn* Server = nullptr;
		APawn* Client = nullptr;
		APawn* Host = nullptr;
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			UWorld* World = Context.World();
			if (!World || Context.WorldType != EWorldType::PIE) continue;
			for (auto It = World->GetPlayerControllerIterator(); It; ++It)
			{
				APlayerController* PC = It->Get();
				if (!PC) continue;
				if (World->GetNetMode() == NM_ListenServer && !PC->IsLocalController()) Server = PC->GetPawn();
				if (World->GetNetMode() == NM_ListenServer && PC->IsLocalController()) Host = PC->GetPawn();
				if (World->GetNetMode() == NM_Client && PC->IsLocalController()) Client = PC->GetPawn();
			}
		}
		if (!Server || !Client || !Host) return false;
		auto* Pack = Server->FindComponentByClass<UAOBackPackComponent>();
		auto* Replica = Client->FindComponentByClass<UAOBackPackComponent>();
		auto* Input = Client->FindComponentByClass<UAOInteractionComponent>();
		auto* Session = Client->GetController()->FindComponentByClass<UAOInteractionSessionComponent>();
		if (!Input || !Session || !Pack || !Replica || Pack->GetInventorySlotCount() < 5 || Replica->GetInventorySlotCount() < 5) return false;

		// TestMap 自带一座熔炉和一张普通工作台，均按实际建造配方定位。
		auto Find = [](APawn* Pawn, FName Row) -> AAOWorkbench*
		{
			for (TActorIterator<AAOWorkbench> It(Pawn->GetWorld()); It; ++It)
			{
				if (It->ConstructionRecipe.RowName == Row) return *It;
			}
			return nullptr;
		};
		auto Item = [](int32 Id)
		{
			const auto* Row = UAOGameData::Get().FindItemCatalogRowById(Id);
			return Row ? Row->ItemDefinitionClass : TSubclassOf<UAOInventoryItemDefinition>();
		};
		auto Count = [&](UAOInventoryComponent* Inventory, int32 Id)
		{
			int32 Total = 0;
			for (const auto& Entry : Inventory->GetInventoryContainer())
				if (Entry.Instance && Entry.Instance->ItemDef == Item(Id)) Total += Entry.StackCount;
			return Total;
		};
		// 分世界检查效果本体及其本地碎片，防止只剩空 Actor 时误判为已清理。
		auto DebrisCount = [this](APawn* Viewer)
		{
			int32 Total = 0;
			for (TActorIterator<AAOBuildingFracture> It(Viewer->GetWorld()); It; ++It)
			{
				TInlineComponentArray<UGeometryCollectionComponent*> Pieces(*It);
				Test.TestTrue(TEXT("仅初始状态复制，碎片按本地物理模拟"), It->bNetTemporary && It->GetIsReplicated() &&
					!It->IsReplicatingMovement() && Pieces.Num() == 1 && !Pieces[0]->GetIsReplicated() &&
					Pieces[0]->GetRestCollection() && Pieces[0]->GetCollisionEnabled() == ECollisionEnabled::PhysicsOnly);
				++Total;
			}
			return Total;
		};
		const auto Dismantle = FGameplayTag::RequestGameplayTag(TEXT("Interaction.Building.Dismantle"));
		const auto Recover = FGameplayTag::RequestGameplayTag(TEXT("Interaction.Building.Recover"));
		AAOWorkbench* Furnace = Find(Server, TEXT("Furnace"));
		AAOWorkbench* RemoteFurnace = Find(Client, TEXT("Furnace"));
		auto MoveTo = [Server](const AActor* Building)
		{
			FVector Point = Building->GetActorLocation() - FVector(0, 165, 0);
			Point.Z = 95;
			Server->SetActorLocation(Point, false, nullptr, ETeleportType::TeleportPhysics);
		};
		if (Step == EStep::Move)
		{
			if (!Furnace || !RemoteFurnace || !Furnace->GetInputInventory() || !Furnace->GetOutputInventory()) return false;
			if (!Test.TestTrue(TEXT("角色背包没有初始物品"), !Pack->HasItemAtSlot(0) && !Replica->HasItemAtSlot(0))) return true;
			MoveTo(Furnace);
			Step = EStep::Cancel;
		}
		if (Step == EStep::Cancel)
		{
			// 传送只改变位置。等客户端实际瞄到熔炉，再发起第一次拆除。
			if (Client->GetDistanceTo(RemoteFurnace) > 220 || !AimAtInteractionTarget(*Client, *RemoteFurnace)
				|| Input->QueryOptions(RemoteFurnace).IsEmpty()) return false;
			if (!Test.TestFalse(TEXT("客户端命中不能自行移除熔炉"), RemoteFurnace->ApplyDismantleEffect(Client)) ||
				!Test.TestFalse(TEXT("未指定操作者不能移除熔炉"), Furnace->ApplyDismantleEffect(nullptr))) return true;
			if (!Test.TestTrue(TEXT("远端开始拆除"), Input->RequestInteraction(RemoteFurnace, Dismantle) && Input->IsHolding())) return true;
			Input->CancelInteraction();
			CheckAfter = Server->GetWorld()->GetTimeSeconds() + 2;
			Step = EStep::Use;
		}
		if (Step == EStep::Use)
		{
			if (Server->GetWorld()->GetTimeSeconds() < CheckAfter) return false;
			if (!Test.TestTrue(TEXT("取消后建筑仍在，背包和两端均未产生返料或碎片"), Furnace && RemoteFurnace &&
				!Pack->HasItemAtSlot(0) && !DebrisCount(Server) && !DebrisCount(Client))) return true;

			// 留下 1 份铁矿和 3 块已完成的铁锭。其余 20 矿与 10 木棍随十次冶炼一起扣除。
			auto Give = [&](UAOInventoryComponent* Inventory, int32 Id, int32 Amount)
			{
				bool Added = false;
				Inventory->AddItemDefinition(nullptr, Item(Id), Amount, Added);
				return Added && Amount == 0;
			};
			auto* Material = Furnace->GetInputInventory();
			auto* Product = Furnace->GetOutputInventory();
			if (!Test.TestTrue(TEXT("两区库存初始化"), Give(Material, 5, 21) && Give(Material, 9, 10) && Give(Product, 28, 3)) ||
				!Test.TestTrue(TEXT("客户端请求使用熔炉"), Input->RequestInteraction(RemoteFurnace,
					FGameplayTag::RequestGameplayTag(TEXT("Interaction.Workbench.Use"))))) return true;
			Step = EStep::Smelt;
			return false;
		}
		if (Step == EStep::Smelt)
		{
			if (Session->GetCurrentInteractableActor() != RemoteFurnace || Count(RemoteFurnace->GetInputInventory(), 5) != 21) return false;
			auto* Craft = Client->FindComponentByClass<UAOCraftingComponent>();
			if (!Test.TestTrue(TEXT("远端提交十次冶炼"), Craft && Craft->RequestCraftRecipe(TEXT("IronIngot"), EAOCraftingRequestType::Ten))) return true;
			Step = EStep::Paid;
		}
		if (Step == EStep::Paid)
		{
			if (Furnace->GetProduction()->GetCraftingQueue().IsEmpty()) return false;
			if (!Test.TestTrue(TEXT("服务端实际扣除十份材料"), Count(Furnace->GetInputInventory(), 5) == 1 &&
				Count(Furnace->GetInputInventory(), 9) == 0)) return true;
			// 只在这次同步调用中模拟成品缺失运行时定义，迫使装袋在背包预留之后失败。退出作用域即恢复夹具。
			{
				auto* Product = Furnace->GetOutputInventory()->GetInventoryEntryAtSlot(0)->Instance.Get();
				if (!Test.TestNotNull(TEXT("已交付的成品"), Product)) return true;
				TGuardValue<TObjectPtr<UAOInventoryItemDefinition>> MissingDefinition(Product->ItemCDO, nullptr);
				FGameplayEventData Attempt;
				Attempt.Instigator = Server;
				Attempt.Target = Furnace;
				Attempt.EventTag = Dismantle;
				if (!Test.TestTrue(TEXT("确认已进入可执行状态"), Furnace->CanExecuteInteraction(Dismantle, Attempt)) ||
					!Test.TestFalse(TEXT("装袋失败拒绝移除"), Furnace->ExecuteInteraction(Dismantle, Attempt))) return true;
			}
			if (!Test.TestTrue(TEXT("失败恢复背包、两区存货和制造订单，无残留袋"), IsValid(Furnace) && !Furnace->IsRemovalInProgress() &&
				!Pack->HasItemAtSlot(0) && !DebrisCount(Server) && Count(Furnace->GetInputInventory(), 5) == 1 && Count(Furnace->GetOutputInventory(), 28) == 3 &&
				Furnace->GetProduction()->GetCraftingQueue().Num() == 1 && !TActorIterator<AAODroppedBag>(Server->GetWorld()))) return true;
			// 主动关掉制造界面，再从远端长按拆除，验证无人操作时仍在生产的熔炉。
			Session->RequestCloseCurrentSession();
			Step = EStep::Hold;
		}
		if (Step == EStep::Hold)
		{
			// 关窗与恢复游戏视角可能不在同一帧。看见原建筑后才重新按住拆除。
			if (Session->HasActiveSession() || !AimAtInteractionTarget(*Client, *RemoteFurnace)) return false;
			Removed = Furnace;
			if (!Test.TestTrue(TEXT("生产中仍可拆除"), Input->RequestInteraction(RemoteFurnace, Dismantle))) return true;
			CheckAfter = Server->GetWorld()->GetTimeSeconds() + 5;
			Step = EStep::Dismantle;
			return false;
		}
		TActorIterator<AAODroppedBag> RemoteBag(Client->GetWorld());
		TActorIterator<AAODroppedBag> Bag(Server->GetWorld());
		if (Step == EStep::Dismantle)
		{
			if (Server->GetWorld()->GetTimeSeconds() > CheckAfter)
			{
				Test.AddError(FString::Printf(TEXT("熔炉残留(服/客) %d/%d，袋(服/客) %d/%d，岩石(服/客) %d/%d，木板(服/客) %d/%d"),
					Furnace != nullptr, RemoteFurnace != nullptr, bool(Bag), bool(RemoteBag), Count(Pack, 4), Count(Replica, 4), Count(Pack, 10), Count(Replica, 10)));
				return true;
			}
			// 袋子、背包和表现属于不同 Actor，不假设同一帧到达；仍受上方超时和下方精确数量约束。
			if (Furnace || RemoteFurnace || !Bag || !RemoteBag || Count(Replica, 4) != 5 || Count(Replica, 10) != 2 ||
				!TActorIterator<AAOBuildingFracture>(Client->GetWorld())) return false;
			if (!Test.TestTrue(TEXT("监听服与远端各播放一次拆除"), DebrisCount(Server) == 1 && DebrisCount(Client) == 1) ||
				!Test.TestTrue(TEXT("返还熔炉造价，原料和成品进同一个袋子"), Count(Pack, 4) == 5 && Count(Pack, 10) == 2 &&
				Count(Bag->GetInventoryComponent(), 5) == 1 && Count(Bag->GetInventoryComponent(), 28) == 3 &&
				Count(Bag->GetInventoryComponent(), 9) == 0 && !Session->HasActiveSession())) return true;
			GEngine->ForceGarbageCollection(true);
			CheckAfter = Server->GetWorld()->GetTimeSeconds() + 7;
			Step = EStep::Open;
		}
		if (Step == EStep::Open)
		{
			// 等过原冶炼周期，确认被删设施不再交付，袋内实例与定义独立于旧设施。
			if (Server->GetWorld()->GetTimeSeconds() < CheckAfter || !RemoteBag
				|| !AimAtInteractionTarget(*Client, **RemoteBag)) return false;
			auto* Inventory = RemoteBag->GetInventoryComponent();
			if (!Test.TestTrue(TEXT("清理后已扣材料不退，未再产出"), !Removed.IsValid(true) && Count(Inventory, 28) == 3 && Count(Inventory, 5) == 1) ||
				!Test.TestTrue(TEXT("两端碎片均已释放"), !DebrisCount(Server) && !DebrisCount(Client))) return true;
			for (const auto& Slot : Inventory->GetInventoryContainer())
			{
				if (Slot.Instance && !Test.TestTrue(TEXT("袋内物品及运行时定义由袋子复制"), Slot.Instance->GetOuter() == *RemoteBag &&
					Slot.Instance->GetRuntimeOwnerActor() == *RemoteBag && Slot.Instance->ItemCDO && Slot.Instance->ItemCDO->GetOuter() == *RemoteBag)) return true;
			}
			auto Options = Input->QueryOptions(*RemoteBag);
			if (!Test.TestTrue(TEXT("远端打开小袋"), Options.Num() == 1 && Input->RequestInteraction(*RemoteBag, Options[0].ActionTag))) return true;
			Step = EStep::Take;
		}
		if (Step == EStep::Take)
		{
			if (!RemoteBag || Session->GetCurrentInteractableActor() != *RemoteBag) return false;
			auto* Inventory = RemoteBag->GetInventoryComponent();
			for (int32 Index = 0; Index < Inventory->GetInventorySlotCount(); ++Index)
			{
				if (!Inventory->HasItemAtSlot(Index)) continue;
				FAOContainerSessionMutationRequest Request;
				Request.MutationType = EAOContainerSessionMutationType::ExchangeInventorySlots;
				Request.SourceInventory = Inventory;
				Request.SourceSlotIndex = Index;
				Request.TargetInventory = Replica;
				Request.TargetSlotIndex = Index + 2;
				if (!Test.TestTrue(TEXT("通过正式会话逐格取物"), Session->ExecuteCurrentContainerMutationRequest(Request))) return true;
			}
			Step = EStep::Empty;
			return false;
		}
		if (Step == EStep::Empty)
		{
			if (Bag || RemoteBag || Session->HasActiveSession() || Count(Replica, 28) != 3 || Count(Replica, 5) != 1) return false;
			if (!Test.TestTrue(TEXT("空袋和会话已关闭，服务端持有完整存货"), Count(Pack, 28) == 3 && Count(Pack, 5) == 1)) return true;
			auto* Bench = Find(Server, TEXT("Workbench"));
			if (!Test.TestNotNull(TEXT("普通工作台"), Bench)) return true;
			MoveTo(Bench);
			FVector Opposite = Bench->GetActorLocation() + FVector(0, 165, 0);
			Opposite.Z = 95;
			Host->SetActorLocation(Opposite, false, nullptr, ETeleportType::TeleportPhysics);
			Step = EStep::Recover;
		}
		if (Step == EStep::Recover)
		{
			auto* Bench = Find(Client, TEXT("Workbench"));
			// 两人从对侧看同一张台，等两端都能选中才开始计时，避免抢拆时还在转镜头。
			auto* HostBench = Find(Server, TEXT("Workbench"));
			if (!Bench || !HostBench || Client->GetDistanceTo(Bench) > 220
				|| !AimAtInteractionTarget(*Client, *Bench) || !AimAtInteractionTarget(*Host, *HostBench)) return false;
			if (!Test.TestTrue(TEXT("远端回收工作台"), Input->RequestInteraction(Bench, Recover))) return true;
			Step = EStep::Compete;
		}
		if (Step == EStep::Compete)
		{
			// 服务端已开始为远端计时再抢拆，保证两条请求确实重叠，避免把目标消失后的拒绝算作竞争成功。
			if (Server->FindComponentByClass<UAOInteractionComponent>()->GetHoldProgress() < 0.2f) return false;
			auto* Rival = Host->FindComponentByClass<UAOInteractionComponent>();
			if (!Test.TestTrue(TEXT("主机同时长按拆除"), Rival && Rival->RequestInteraction(Find(Server, TEXT("Workbench")), Dismantle) &&
				Rival->IsHolding())) return true;
			CheckAfter = Server->GetWorld()->GetTimeSeconds() + 2;
			Step = EStep::Effects;
		}
		if (Step == EStep::Effects)
		{
			if (Server->GetWorld()->GetTimeSeconds() < CheckAfter) return false;
			auto* HostPack = Host->FindComponentByClass<UAOBackPackComponent>();
			Test.TestTrue(TEXT("两端工作台均消失，竞争者未领到材料"), !Find(Server, TEXT("Workbench")) &&
				!Find(Client, TEXT("Workbench")) && Count(Replica, 12) == 1 && HostPack &&
				Count(HostPack, 10) == 0 && Count(HostPack, 9) == 0 && Count(HostPack, 6) == 0);
			Test.TestTrue(TEXT("回收无碎片，原袋存货仍可用"), Count(Pack, 12) == 1 && !Bag && !RemoteBag && !DebrisCount(Server) && !DebrisCount(Client) &&
				Count(Replica, 28) == 3 && Count(Replica, 5) == 1);

			// 在关卡设施上方生成三座铁砧，隔开关卡内的其他目标。球体内两座，范围外的一座留给单体命中。
			auto* Sample = Find(Server, TEXT("Anvil"));
			if (!Test.TestNotNull(TEXT("铁砧样本"), Sample)) return true;
			const FVector Center(1800, 1400, 950);
			auto Spawn = [&](double Offset)
			{
				return Server->GetWorld()->SpawnActor<AAOWorkbench>(Sample->GetClass(), Center + FVector(Offset, 0, 0), FRotator::ZeroRotator);
			};
			auto* Left = Spawn(-110);
			auto* Right = Spawn(110);
			auto* Outside = Spawn(650);
			if (!Test.TestTrue(TEXT("三座建筑均已就位"), Left && Right && Outside)) return true;
			Test.TestEqual(TEXT("客户端不能直接结算范围破坏"), AAOPlaceableBuilding::ApplyDismantleInRadius(Client, Center, 200), 0);
			Test.TestEqual(TEXT("零半径不结算"), AAOPlaceableBuilding::ApplyDismantleInRadius(Server, Center, 0), 0);
			Test.TestEqual(TEXT("范围命中两座"), AAOPlaceableBuilding::ApplyDismantleInRadius(Server, Center, 200), 2);
			if (!Test.TestTrue(TEXT("范围外保留"), !IsValid(Left) && !IsValid(Right) && IsValid(Outside))) return true;
			Test.TestEqual(TEXT("重复施加不再结算"), AAOPlaceableBuilding::ApplyDismantleInRadius(Server, Center, 200), 0);
			Test.TestTrue(TEXT("单体命中立即拆除"), Outside->ApplyDismantleEffect(Server) && !IsValid(Outside));
			Test.TestTrue(TEXT("三个效果各发一份造价和一次碎裂"), Count(Pack, 28) == 9 && Count(Pack, 10) == 8 && DebrisCount(Server) == 3);
			Step = EStep::Replicated;
			CheckAfter = Server->GetWorld()->GetTimeSeconds() + 2.5;
			return false;
		}
		if (Step == EStep::Replicated)
		{
			// 三个原建筑在生成当帧就拆除，远端没有原建筑也必须能播放效果。
			const int32 Effects = DebrisCount(Client);
			if (Server->GetWorld()->GetTimeSeconds() < CheckAfter &&
				(Count(Replica, 28) != 9 || Count(Replica, 10) != 8 || Effects < 3)) return false;
			Test.TestTrue(TEXT("远端同步三次命中与返还"), Count(Replica, 28) == 9 && Count(Replica, 10) == 8 && Effects == 3);
			Step = EStep::Cull;
			CheckAfter = Server->GetWorld()->GetTimeSeconds() + 3.5;
			return false;
		}
		if (Step == EStep::Cull)
		{
			// 缩短本次效果的可见距离，确保远端在圈外。另一个没有破碎资源的对象仍应独立完成结算。
			if (Server->GetWorld()->GetTimeSeconds() < CheckAfter) return false;
			if (!Test.TestTrue(TEXT("三次命中两端均已清理"), !DebrisCount(Server) && !DebrisCount(Client))) return true;
			auto* Sample = Find(Server, TEXT("Anvil"));
			if (!Test.TestNotNull(TEXT("原铁砧仍可作为样本"), Sample)) return true;
			auto* Distant = Server->GetWorld()->SpawnActor<AAOWorkbench>(Sample->GetClass(), FVector(1800, 1400, 950), FRotator::ZeroRotator);
			auto* Missing = Server->GetWorld()->SpawnActor<AAOWorkbench>(Sample->GetClass(), FVector(2100, 1400, 950), FRotator::ZeroRotator);
			if (!Test.TestTrue(TEXT("可见范围与缺资源两个样本就位"), Distant && Missing && Distant->GetDistanceTo(Server) > 100)) return true;
			Distant->SetNetCullDistanceSquared(100.f * 100.f);
			Missing->FractureCollection = nullptr;
			Test.TestTrue(TEXT("缺资源只影响表现"), Missing->ApplyDismantleEffect(Server) && !DebrisCount(Server));
			Test.TestTrue(TEXT("圈外施加者仍可结算"), Distant->ApplyDismantleEffect(Server) && Count(Pack, 28) == 13 && Count(Pack, 10) == 12);
			Step = EStep::Cleanup;
			CheckAfter = Server->GetWorld()->GetTimeSeconds() + 3.5;
			return false;
		}
		if (Step == EStep::Cleanup)
		{
			// 覆盖完整存续期，防止把尚未到达的消息误判为距离剔除。
			if (!Test.TestEqual(TEXT("圈外远端不生成碎片"), DebrisCount(Client), 0)) return true;
			if (Server->GetWorld()->GetTimeSeconds() < CheckAfter) return false;
			Test.TestTrue(TEXT("远端返料完整，清理后无残留"), Count(Replica, 28) == 13 && Count(Replica, 10) == 12 && !DebrisCount(Server));
			return true;
		}
		return false;
	}
}

// 真实双端执行，覆盖回收、拆除与跨 Actor 的物品生命周期。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBuildingRemovalNetworkTest, "AegisOdyssey.Building.Removal.Network",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBuildingRemovalNetworkTest::RunTest(const FString& Parameters)
{
	// 每轮重开场景，结束时清除测试世界，避免把别轮留下的建筑或库存当作起始条件。
	ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/Levels/TestMap")));
	ADD_LATENT_AUTOMATION_COMMAND(FCheckBuildingRemoval(*this));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}

#endif
