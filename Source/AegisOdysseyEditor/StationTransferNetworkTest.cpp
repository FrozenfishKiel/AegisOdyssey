#if WITH_DEV_AUTOMATION_TESTS

#include "Editor.h"
#include "EngineUtils.h"
#include "Engine/GameViewportClient.h"
#include "Slate/SObjectWidget.h"
#include "AegisOdyssey/UI/Common/Inventory/AOContainerSlot.h"
#include "AegisOdyssey/Interaction/Containers/AODroppedBag.h"
#include "Widgets/SViewport.h"
#include "GameFramework/PlayerController.h"
#include "Misc/AutomationTest.h"
#include "PlayInEditorDataTypes.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "Tests/AutomationEditorCommon.h"
#include "InteractionTestAim.h"
#include "AegisOdyssey/Crafting/AOWorkbench.h"
#include "AegisOdyssey/Crafting/Components/AOCraftingComponent.h"
#include "AegisOdyssey/Interaction/AOInteractionComponent.h"
#include "AegisOdyssey/Interaction/AOInteractionSessionComponent.h"
#include "AegisOdyssey/Inventory/AOBackPackComponent.h"
#include "AegisOdyssey/Inventory/AOInventoryItemInstance.h"
#include "AegisOdyssey/Items/AOItemCatalogTypes.h"
#include "AegisOdyssey/System/AOGameData.h"

namespace
{
	// 从当前远端视口找出真实承载该物品的格子，排除刷新时尚未回收的旧控件。
	TSharedPtr<SWidget> FindStationSlot(const TSharedRef<SWidget>& Widget, UAOInventoryComponent* Store)
	{
		// 只读遍历当前界面。返回后才投递按键，避免库存更新在遍历中重建面板。
		if (Widget->GetType() == TEXT("SObjectWidget"))
		{
			auto* Slot = Cast<UAOContainerSlot>(StaticCastSharedRef<SObjectWidget>(Widget)->GetWidgetObject());
			UAOInventoryComponent* Source = nullptr;
			UAOInventoryItemInstance* Item = nullptr;
			int32 Index = INDEX_NONE;
			if (Slot && Slot->TryResolveInventorySlotContext(Source, Index, Item) && Source == Store && Index == 0 && Item)
				return Widget;
		}
		FChildren* Children = Widget->GetChildren();
		for (int32 Index = 0; Children && Index < Children->Num(); ++Index)
			if (auto Result = FindStationSlot(Children->GetChildAt(Index), Store)) return Result;
		return nullptr;
	}

	// 跨帧只保留验收阶段。远端角色、设施组件和物品实例都从本轮 PIE 世界重新查询。
	class FStationRoundTrip final : public IAutomationLatentCommand
	{
	public:
		// 保存自动化框架提供的测试引用，供后续各帧记录断言。
		explicit FStationRoundTrip(FAutomationTestBase& InTest) : Test(InTest) {}
		// 逐步核对存入、关窗拒绝、停工、接手、取货及重开后丢弃，两端不得重复结算。
		virtual bool Update() override;

	private:
		// 由自动化框架持有，记录首次失败的阶段和断言。
		FAutomationTestBase& Test;
		// 测试等待的观察点，每次提交只允许切换一次。
		enum class EStep { Start, Prepare, Open, Deposit, Craft, Close, Stop, Resume, Reopen, Collect, Check, Dropped };
		// 当前操作在网络上的进度。超时也报告此值，便于按顺序定位失败。
		EStep Step = EStep::Start;
		// 真实时间上限，防止复制失败时一直停在 PIE。
		double Deadline = 0;
	};

	bool FStationRoundTrip::Update()
	{
		// 临时复制播放设置，不改变开发者下次开局的网络配置。
		if (Step == EStep::Start)
		{
			FRequestPlaySessionParams Params;
			Params.EditorPlaySettings = DuplicateObject(GetDefault<ULevelEditorPlaySettings>(), GetTransientPackage());
			Params.EditorPlaySettings->SetPlayNetMode(PIE_ListenServer);
			Params.EditorPlaySettings->SetRunUnderOneProcess(true);
			Params.EditorPlaySettings->SetPlayNumberOfClients(2);
			GEditor->RequestPlaySession(Params);
			Step = EStep::Prepare;
			Deadline = FPlatformTime::Seconds() + 60;
			return false;
		}
		if (FPlatformTime::Seconds() > Deadline)
		{
			Test.AddError(FString::Printf(TEXT("设施双端验证超时，步骤 %d"), int32(Step)));
			return true;
		}

		// 首先定位同一名远端角色的两份实例。场景只取预置工作台，避免通过测试替角色注入会话。
		APawn* Server = nullptr;
		APawn* Client = nullptr;
		for (const auto& Context : GEngine->GetWorldContexts())
		{
			UWorld* World = Context.World();
			if (Context.WorldType != EWorldType::PIE || !World) continue;
			for (auto It = World->GetPlayerControllerIterator(); It; ++It)
			{
				const APlayerController* PC = It->Get();
				if (!PC) continue;
				if (World->GetNetMode() == NM_Client && PC->IsLocalController()) Client = PC->GetPawn();
				if (World->GetNetMode() == NM_ListenServer && !PC->IsLocalController()) Server = PC->GetPawn();
			}
		}
		if (!Server || !Client) return false;
		auto Find = [](APawn* Pawn) -> AAOWorkbench*
		{
			for (TActorIterator<AAOWorkbench> It(Pawn->GetWorld()); It; ++It)
				if (It->ConstructionRecipe.RowName == TEXT("Workbench")) return *It;
			return nullptr;
		};
		auto* Local = Find(Client);
		auto* Actual = Find(Server);
		auto* Session = Client->GetController()->FindComponentByClass<UAOInteractionSessionComponent>();
		auto* Action = Client->FindComponentByClass<UAOInteractionComponent>();
		auto* Craft = Client->FindComponentByClass<UAOCraftingComponent>();
		auto* Bag = Server->FindComponentByClass<UAOBackPackComponent>();
		auto* RemoteBag = Client->FindComponentByClass<UAOBackPackComponent>();
		if (!Local || !Actual || !Session || !Action || !Craft || !Bag || !RemoteBag ||
			!Bag->IsValidInventorySlotIndex(0) || !RemoteBag->IsValidInventorySlotIndex(0)) return false;
		auto Count = [](const UAOInventoryComponent* Inventory, int32 Id)
		{
			const auto* Item = UAOGameData::Get().FindItemCatalogRowById(Id);
			int32 Units = 0;
			for (const auto& Entry : Inventory->GetAllLists())
				if (Item && Entry.Instance && Entry.Instance->ItemDef == Item->ItemDefinitionClass) Units += Entry.StackCount;
			return Units;
		};
		auto Request = [&](const TCHAR* Tag)
		{
			return Test.TestTrue(Tag, Action->RequestInteraction(Local, FGameplayTag::RequestGameplayTag(FName(Tag))));
		};
		const auto& Orders = Local->GetProduction()->GetCraftingQueue();
		const auto& Live = Actual->GetProduction()->GetCraftingQueue();
		switch (Step)
		{
		case EStep::Prepare:
		{
			// 两份原料可检测重复扣料。确保本局起点是空台和未操作状态。
			const auto* Oak = UAOGameData::Get().FindItemCatalogRowById(2);
			if (!Test.TestTrue(TEXT("新局空台"), Oak && Live.IsEmpty() && !Actual->GetWorker() &&
				!Actual->GetInputInventory()->HasItemAtSlot(0) && !Actual->GetOutputInventory()->HasItemAtSlot(0))) return true;
			bool bAdded = false;
			int32 N = 2;
			Bag->AddItemDefinition(nullptr, Oak->ItemDefinitionClass, N, bAdded);
			if (!Test.TestTrue(TEXT("备料进入远端角色背包"), bAdded && N == 0)) return true;
			// 站在长边端部，台沿在交互范围内，台心超过旧的 225 厘米限制。此处曾只剩回收和拆除。
			Server->SetActorLocation(Actual->GetActorLocation() + FVector(230, 0, 50), false, nullptr, ETeleportType::TeleportPhysics);
			Step = EStep::Open;
			break;
		}
		case EStep::Open:
		{
			// 等远端位置和背包同步，原地瞄准工作台。保留超过 225 厘米的台心距离，验证台沿可达。
			if (Count(RemoteBag, 2) != 2 || !Server->GetVelocity().IsNearlyZero() ||
				!Client->GetActorLocation().Equals(Server->GetActorLocation(), 2.f)) return false;
			if (!AimAtInteractionTarget(*Client, *Local)) return false;
			const auto Options = Action->QueryOptions(Local);
			if (Options.IsEmpty()) return false;
			auto HasAction = [&Options](const TCHAR* Name)
			{
				const auto Tag = FGameplayTag::RequestGameplayTag(FName(Name));
				return Options.ContainsByPredicate([Tag](const FInteractionOption& Option) { return Option.ActionTag == Tag; });
			};
			if (!Test.TestTrue(TEXT("台沿可达且已处在旧中心距离之外"), Client->GetDistanceTo(Local) > 225.f &&
				HasAction(TEXT("Interaction.Building.Recover")) && HasAction(TEXT("Interaction.Building.Dismantle"))) ||
				!Test.TestTrue(TEXT("能回收、拆除的普通工作台也要提供使用"), HasAction(TEXT("Interaction.Workbench.Use")))) return true;
			if (!Request(TEXT("Interaction.Workbench.Use"))) return true;
			Step = EStep::Deposit;
			break;
		}
		case EStep::Deposit:
			if (Session->GetCurrentInteractableActor() != Local) return false;
			// 背包直接拖到原料区，由角色发送源格。等双端入库后才提交订单，成品仍点击取回。
			if (!Test.TestTrue(TEXT("从远端背包转入原料区"), Craft->RequestStationTransfer(Local, RemoteBag, 0))) return true;
			Step = EStep::Craft;
			break;
		case EStep::Craft:
			if (Count(Local->GetInputInventory(), 2) != 2 || Count(Actual->GetInputInventory(), 2) != 2 || RemoteBag->HasItemAtSlot(0)) return false;
			if (!Test.TestTrue(TEXT("本台制造一批"), Craft->RequestEnqueueRecipe(TEXT("OakPlank")))) return true;
			Step = EStep::Close;
			break;
		case EStep::Close:
			if (Orders.Num() != 1 || Live.Num() != 1 || Actual->GetWorker() != Server || Local->GetWorker() != Client) return false;
			Session->RequestCloseCurrentSession();
			Step = EStep::Stop;
			break;
		case EStep::Stop:
			// 会话关闭和输入模式恢复分两步完成。在准心重新可用前不发送停工请求。
			if (Session->HasActiveSession() || !AimAtInteractionTarget(*Client, *Local)) return false;
			// 模拟关窗后到达的旧请求。即使格号、实例和数量仍完全匹配，后续重开也必须还能看到原料。
			if (Count(Local->GetInputInventory(), 2) != 1) return false;
			Session->ServerDropInventoryItems(Local->GetInputInventory(), {{0, Local->GetInputInventory()->GetInventoryEntryAtSlot(0)->Instance, 1}});
			if (!Test.TestTrue(TEXT("关窗继续，随身队列为空"), Actual->GetWorker() == Server && Craft->GetCraftingQueue().IsEmpty()) ||
				!Request(TEXT("Interaction.Workbench.Stop"))) return true;
			Step = EStep::Resume;
			break;
		case EStep::Resume:
			if (Local->GetWorker() || Actual->GetWorker() || Orders.Num() != 1 || Orders[0].State != EAOCraftingQueueEntryState::Paused) return false;
			if (!Request(TEXT("Interaction.Workbench.Resume"))) return true;
			Step = EStep::Reopen;
			break;
		case EStep::Reopen:
			if (!Orders.IsEmpty() || !Live.IsEmpty() || Count(Local->GetOutputInventory(), 56) != 2) return false;
			if (!Request(TEXT("Interaction.Workbench.Use"))) return true;
			Step = EStep::Collect;
			break;
		case EStep::Collect:
		{
			// 沿真实成品格的输入入口取出，确认单击没有被公共选择拦截。
			if (Session->GetCurrentInteractableActor() != Local) return false;
			auto* Viewport = Client->GetWorld()->GetGameViewport();
			if (!Viewport || !Viewport->GetGameViewportWidget()) return false;
			auto Cell = FindStationSlot(Viewport->GetGameViewportWidget().ToSharedRef(), Local->GetOutputInventory());
			if (!Cell) return false;
			const TSet<FKey> Keys{EKeys::LeftMouseButton};
			const FPointerEvent Click(0, FVector2D::ZeroVector, FVector2D::ZeroVector, Keys, EKeys::LeftMouseButton, 0.f, FModifierKeysState());
			if (!Cell->OnPreviewMouseButtonDown(Cell->GetCachedGeometry(), Click).IsEventHandled()) return false;
			Step = EStep::Check;
			break;
		}
		case EStep::Check:
		{
			if (Count(RemoteBag, 56) != 2 || Local->GetOutputInventory()->HasItemAtSlot(0)) return false;
			Test.TestFalse(TEXT("成品格已空，不能再次取货"), Craft->RequestStationTransfer(Local, Local->GetOutputInventory(), 0));
			Test.TestTrue(TEXT("整笔交易两端一致，只消耗一份橡木且不能重复取货"), Count(Bag, 56) == 2 &&
				Count(Actual->GetInputInventory(), 2) == 1 && Count(Local->GetInputInventory(), 2) == 1 &&
				!Actual->GetOutputInventory()->HasItemAtSlot(0) && !Actual->GetWorker());
			// 重开后同一格允许丢弃。客户端重发一次，不能多出第二只袋子。
			const auto* Entry = Local->GetInputInventory()->GetInventoryEntryAtSlot(0);
			if (!Test.TestTrue(TEXT("关窗期间保留原格"), Entry && Entry->Instance && Entry->StackCount == 1)) return true;
			const TArray<FAOInventoryDropSlot> Slots{{0, Entry->Instance, 1}};
			Session->ServerDropInventoryItems(Local->GetInputInventory(), Slots);
			Session->ServerDropInventoryItems(Local->GetInputInventory(), Slots);
			Step = EStep::Dropped;
			break;
		}
		case EStep::Dropped:
			// 两端都看到来源清空、袋内一份橡木，原先取回的成品仍留在背包。
			for (APawn* Peer : {Server, Client})
			{
				TActorIterator<AAODroppedBag> Dropped(Peer->GetWorld());
				if (!Dropped || Count(Dropped->GetInventoryComponent(), 2) != 1 ||
					Find(Peer)->GetInputInventory()->HasItemAtSlot(0)) return false;
				++Dropped;
				Test.TestFalse(TEXT("重发不能复制物品袋"), bool(Dropped));
			}
			Test.TestTrue(TEXT("丢弃原料不改变已取出的成品"), Count(Bag, 56) == 2 && Count(RemoteBag, 56) == 2);
			Test.AddInfo(TEXT("关窗拒绝丢弃，重开后两端只收到一袋原料。"));
			return true;
		default: break;
		}
		return false;
	}
}

// 从真实角色拥有的组件走网络请求，防止用服务器直接改库存冒充玩家操作。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAOStationTransferNetworkTest, "AegisOdyssey.Crafting.Station.RemoteTransfer",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAOStationTransferNetworkTest::RunTest(const FString& Parameters)
{
	// 独立重开地图并在最后关闭，避免把其他用例的队列带进来。
	ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/Levels/TestMap")));
	ADD_LATENT_AUTOMATION_COMMAND(FStationRoundTrip(*this));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}

#endif
