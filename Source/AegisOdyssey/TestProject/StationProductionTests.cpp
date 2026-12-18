#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "AIController.h"
#include "AegisOdyssey/Crafting/AOWorkbench.h"
#include "AegisOdyssey/Crafting/Components/AOCraftingComponent.h"
#include "AegisOdyssey/Interaction/AOInteractionComponent.h"
#include "AegisOdyssey/Inventory/AOInventoryItemInstance.h"
#include "AegisOdyssey/Items/AOItemCatalogTypes.h"
#include "AegisOdyssey/System/AOGameData.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/DefaultPawn.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/WorldSettings.h"
#include "LoadingScreenManager.h"
#include "Misc/AutomationTest.h"
#include "SmartObjectComponent.h"
#include "SmartObjectRequestTypes.h"
#include "SmartObjectSubsystem.h"
#include "Tests/AutomationCommon.h"

// 用真实工作台、角色交互入口与临时配方副本验证操作位、知识和成品区之间的边界。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAOStationProductionTest, "AegisOdyssey.Crafting.Station.HandoffAndCapacity",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAOStationProductionTest::RunTest(const FString& Parameters)
{
	// 测试世界没有玩家界面。两名 AI 分别从台前和台后操作，避免视线穿过对方。
	FTestWorldWrapper Fixture;
	if (!Fixture.CreateTestWorld(EWorldType::Game)) return false;
	UWorld* World = Fixture.GetTestWorld();
	World->GetWorldSettings()->DefaultGameMode = AGameModeBase::StaticClass();
	if (auto* Loading = World->GetGameInstance()->GetSubsystem<ULoadingScreenManager>())
		Loading->SetTickableTickType(ETickableTickType::Never);
	UClass* Type = LoadClass<AAOWorkbench>(nullptr, TEXT("/Game/Games/Items/Buildings/Workbench/BP_Workbench.BP_Workbench_C"));
	if (!TestNotNull(TEXT("普通工作台蓝图"), Type)) return false;
	auto* Bench = World->SpawnActor<AAOWorkbench>(Type);
	if (!TestNotNull(TEXT("独立队列"), Bench ? Bench->GetProduction() : nullptr) ||
		!TestNotNull(TEXT("工作台制造表"), Bench->RecipeTable.Get())) return false;
	Bench->OutputSlotCount = 1;
	Bench->RecipeTable = DuplicateObject<UDataTable>(Bench->RecipeTable, Bench);
	const FName Recipe(TEXT("OakPlank"));
	auto* Row = Bench->RecipeTable->FindRow<FAOCraftingRecipeRow>(Recipe, TEXT("Station test"));
	if (!TestNotNull(TEXT("保留原表的橡木板用料与产量"), Row)) return false;
	Row->RequiredKnowledge = TEXT("Test.Oak");
	Row->bVisibleBeforeUnlock = false;
	Row->BaseCraftDurationSeconds = 1.f;
	auto SpawnOperator = [World](double X)
	{
		auto* Pawn = World->SpawnActor<ADefaultPawn>(FVector(X, 0, 50), FRotator::ZeroRotator);
		if (!Pawn) return static_cast<ADefaultPawn*>(nullptr);
		World->SpawnActor<AAIController>()->Possess(Pawn);
		NewObject<UAOInteractionComponent>(Pawn)->RegisterComponent();
		NewObject<UAOCraftingComponent>(Pawn)->RegisterComponent();
		return Pawn;
	};
	auto* First = SpawnOperator(-160);
	auto* Second = SpawnOperator(160);
	if (!First || !Second || !Fixture.BeginPlayInTestWorld())
	{
		Fixture.ForwardErrorMessages(this);
		return false;
	}
	Fixture.TickTestWorld(.05f);
	auto* Production = Bench->GetProduction();
	auto* Input = Bench->GetInputInventory();
	auto* Output = Bench->GetOutputInventory();
	auto* A = First->FindComponentByClass<UAOCraftingComponent>();
	auto* B = Second->FindComponentByClass<UAOCraftingComponent>();
	auto* Smart = Bench->FindComponentByClass<USmartObjectComponent>();
	auto* Objects = World->GetSubsystem<USmartObjectSubsystem>();
	if (!TestNotNull(TEXT("智能对象组件"), Smart) || !Objects || !A || !B || !Input || !Output) return false;
	FSmartObjectRequestFilter Filter;
	Filter.BehaviorDefinitionClasses.Add(UAOStationUseDefinition::StaticClass());
	auto FreeSlots = [&]()
	{
		TArray<FSmartObjectSlotHandle> Slots;
		Objects->FindSlots(Smart->GetRegisteredHandle(), Filter, Slots);
		return Slots.Num();
	};
	TestEqual(TEXT("注册后能找到一个可用操作位"), FreeSlots(), 1);
	auto Act = [Bench](APawn* Pawn, const TCHAR* Tag)
	{
		return Pawn->FindComponentByClass<UAOInteractionComponent>()->RequestInteraction(Bench, FGameplayTag::RequestGameplayTag(FName(Tag)));
	};
	if (!TestTrue(TEXT("两名角色可以先查看同一设施"), Act(First, TEXT("Interaction.Workbench.Use")) &&
		Act(Second, TEXT("Interaction.Workbench.Use")))) return false;

	// 以一格成品区精确控制容量。用别的物品占满该格时，即使原料够也不能扣料。
	auto Put = [](UAOInventoryComponent* Inventory, int32 Id, int32 Count)
	{
		const auto* Item = UAOGameData::Get().FindItemCatalogRowById(Id);
		if (!Item) return false;
		bool bAdded = false;
		Inventory->AddItemDefinition(nullptr, Item->ItemDefinitionClass, Count, bAdded);
		return bAdded && Count == 0;
	};
	if (!TestTrue(TEXT("原料和占位物已实际入库"), Put(Input, 2, 3) && Put(Output, 4, 1))) return false;
	// 只改本次测试的配方副本。学习后本人能看到该行，另一人的预览和提交仍受限制。
	auto Visible = [Recipe](const UAOCraftingComponent* Craft)
	{
		return Craft->BuildRecipeListViewData().ContainsByPredicate([Recipe](const auto& Item) { return Item.RecipeRowName == Recipe; });
	};
	TestFalse(TEXT("未学会时按配方配置隐藏"), Visible(A));
	TestFalse(TEXT("未学会不能下单"), A->RequestEnqueueRecipe(Recipe));
	TestTrue(TEXT("本人学习"), A->LearnRecipe(Row->RequiredKnowledge));
	TestTrue(TEXT("学习只影响本人列表"), Visible(A) && !Visible(B));
	TestFalse(TEXT("满格不接单"), A->RequestEnqueueRecipe(Recipe));
	TestEqual(TEXT("失败没有消耗橡木"), Input->GetInventoryEntryAtSlot(0)->StackCount, 3);
	Output->ConsumeItemAtSlot(0, 1);
	if (!TestTrue(TEXT("腾空后可以下单"), A->RequestEnqueueRecipe(Recipe))) return false;
	TestEqual(TEXT("开始操作后位置不可重复预约"), FreeSlots(), 0);
	Fixture.TickTestWorld(.2f);
	Fixture.TickTestWorld(.2f);
	if (!TestTrue(TEXT("主动停工保留队首"), Act(First, TEXT("Interaction.Workbench.Stop")) &&
		Production->GetCraftingQueue().Num() == 1)) return false;
	const float Progress = Production->GetCraftingQueue()[0].SavedProgress;
	TestTrue(TEXT("已经保存部分进度"), Progress > 0.f && Progress < 1.f);
	TestEqual(TEXT("停工后释放位置"), FreeSlots(), 1);
	TestFalse(TEXT("接手不能借用前一人的知识"), Act(Second, TEXT("Interaction.Workbench.Resume")));
	TestTrue(TEXT("另一角色学习后可以继续"), B->LearnRecipe(Row->RequiredKnowledge) &&
		Act(Second, TEXT("Interaction.Workbench.Resume")));
	TestFalse(TEXT("原操作者不能抢占"), Act(First, TEXT("Interaction.Workbench.Resume")));

	// 用测试注入模拟预检后空间发生变化，真实交付必须等待腾格，既不掉地也不二次扣料。
	if (!TestTrue(TEXT("生产期间注入占位物"), Put(Output, 4, 1))) return false;
	for (int32 I = 0; I < 16; ++I) Fixture.TickTestWorld(.1f);
	if (!TestTrue(TEXT("满格保留原单"), Production->GetCraftingQueue().Num() == 1 &&
		Production->GetCraftingQueue()[0].State == EAOCraftingQueueEntryState::OutputFull)) return false;
	Output->ConsumeItemAtSlot(0, 1);
	for (int32 I = 0; I < 16; ++I) Fixture.TickTestWorld(.1f);
	TestTrue(TEXT("恢复后交付并释放操作位"), Production->GetCraftingQueue().IsEmpty() && !Bench->GetWorker() && FreeSlots() == 1);
	TestEqual(TEXT("只交付两块橡木板"), Output->GetInventoryEntryAtSlot(0)->StackCount, 2);
	TestEqual(TEXT("前后只扣一份橡木"), Input->GetInventoryEntryAtSlot(0)->StackCount, 2);

	// 堆叠到只剩一次空间。两笔订单不能同时许诺最后两块，移除后队首不再计时。
	const auto* Entry = Output->GetInventoryEntryAtSlot(0);
	if (!Entry->Instance) return false;
	const int32 Extra = Entry->GetFreeStackSpaceFor(Entry->Instance->GetItemCDO()) - 2;
	if (Extra > 0 && !Put(Output, 56, Extra)) return false;
	TestFalse(TEXT("两轮只能放一轮时整单拒绝"), A->RequestCraftRecipe(Recipe, EAOCraftingRequestType::All));
	TestTrue(TEXT("拒绝后没有扣料、占位或入队"), Input->GetInventoryEntryAtSlot(0)->StackCount == 2 &&
		FreeSlots() == 1 && Production->GetCraftingQueue().IsEmpty());
	TestTrue(TEXT("恰好容纳最后两块"), A->RequestEnqueueRecipe(Recipe));
	TestFalse(TEXT("在途产物也占用容量"), A->RequestEnqueueRecipe(Recipe));
	TestEqual(TEXT("被拒绝的第二笔不会扣料"), Input->GetInventoryEntryAtSlot(0)->StackCount, 1);
	Bench->Destroy();
	Fixture.TickTestWorld(.1f);
	TestFalse(TEXT("销毁后操作者没有旧工作台"), A->WorkingAt.IsValid());
	return !HasAnyErrors();
}

#endif
