#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "AegisOdyssey/Interaction/Containers/AOChest.h"
#include "AegisOdyssey/Interaction/Containers/AODroppedBag.h"
#include "AegisOdyssey/Interaction/Containers/AOContainerInventoryComponent.h"
#include "AegisOdyssey/Inventory/AOInventoryChange.h"
#include "AegisOdyssey/Inventory/AOInventoryComponent.h"
#include "AegisOdyssey/Inventory/AOInventoryItemDefinition.h"
#include "AegisOdyssey/Inventory/AOInventoryItemInstance.h"

// 通过权威交换入口检验落点堆叠上限、源格余量，以及跨箱移动一堆后的持有者。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FInventoryStackDropTest, "AegisOdyssey.Inventory.StackDrop",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FInventoryStackDropTest::RunTest(const FString& Parameters)
{
	// 采用已有的 35 格宝箱和可堆叠的浆果。两个临时箱各有自己的库存，不依赖玩家当前所在的关卡。
	UClass* ChestClass = LoadClass<AAOChest>(nullptr, TEXT("/Game/Games/Interaction/Container/Chest/BP_Chest.BP_Chest_C"));
	UClass* Berries = LoadClass<UAOInventoryItemDefinition>(nullptr, TEXT("/Game/Games/Items/Resourece/Foraging/BP_Berries_Definition.BP_Berries_Definition_C"));
	if (!TestNotNull(TEXT("场景箱子类"), ChestClass) || !TestNotNull(TEXT("浆果定义"), Berries))
	{
		return false;
	}
	UAOInventoryComponent* Source = NewObject<AAOChest>(GetTransientPackage(), ChestClass)->GetInventoryComponent();
	UAOInventoryComponent* Target = NewObject<AAOChest>(GetTransientPackage(), ChestClass)->GetInventoryComponent();
	Source->InitializeOrRefreshInventorySlots();
	Target->InitializeOrRefreshInventorySlots();
	int32 SourceCount = 65;
	int32 TargetCount = 63;
	bool bAdded = false;
	Source->AddItemDefinition(nullptr, Berries, SourceCount, bAdded);
	Target->AddItemDefinition(nullptr, Berries, TargetCount, bAdded);
	if (!TestEqual(TEXT("源箱收下两格浆果"), SourceCount, 0) || !TestEqual(TEXT("目标箱收下 63 份"), TargetCount, 0))
	{
		return false;
	}

	// 从满堆拖往 63 份的落点，只转 1 份。重复拖入满堆不得改写任一格。
	TestTrue(TEXT("落点有一个空位"), UAOInventoryComponent::ExecuteExchangeRequestOnAuthority(Source, 0, Target, 0));
	TestFalse(TEXT("满堆拒绝重复拖入"), UAOInventoryComponent::ExecuteExchangeRequestOnAuthority(Source, 0, Target, 0));
	TestEqual(TEXT("源格剩余"), Source->GetInventoryEntryAtSlot(0)->StackCount, 63);
	TestEqual(TEXT("落点已满"), Target->GetInventoryEntryAtSlot(0)->StackCount, 64);

	// 从源箱移动另一格的 1 份，再反向拖回原来的 63 份上。移动期间两个箱子都应持有自己的实例。
	if (!TestTrue(TEXT("整堆放进空格"), UAOInventoryComponent::ExecuteExchangeRequestOnAuthority(Source, 1, Target, 1)))
	{
		return false;
	}
	if (!TestTrue(TEXT("原箱保留另一堆"), Source->HasItemAtSlot(0)) || !TestTrue(TEXT("空格接到移出的堆"), Target->HasItemAtSlot(1)))
	{
		return false;
	}
	TestEqual(TEXT("原箱剩余堆仍属于原箱"), Source->GetInventoryEntryAtSlot(0)->Instance->GetRuntimeOwnerActor(), Source->GetOwner());
	TestEqual(TEXT("移出的堆属于目标箱"), Target->GetInventoryEntryAtSlot(1)->Instance->GetRuntimeOwnerActor(), Target->GetOwner());
	TestTrue(TEXT("反向并堆"), UAOInventoryComponent::ExecuteExchangeRequestOnAuthority(Target, 1, Source, 0));
	TestFalse(TEXT("用完的拖出格清空"), Target->HasItemAtSlot(1));
	TestFalse(TEXT("源格清空后重发不倒搬"), UAOInventoryComponent::ExecuteExchangeRequestOnAuthority(Target, 1, Source, 0));
	TestEqual(TEXT("反向落点收齐 64 份"), Source->GetInventoryEntryAtSlot(0)->StackCount, 64);
	return true;
}

// 对两格共用实例的物品检查整批扣量、重复选择、撤回和一次性通知。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FInventoryBatchRemovalTest, "AegisOdyssey.Inventory.Drop.BatchRemoval",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FInventoryBatchRemovalTest::RunTest(const FString& Parameters)
{
	// 用一批浆果填满第一格并溢到第二格。两格共享实例，不能用实例反查格号。
	auto* Berries = LoadClass<UAOInventoryItemDefinition>(nullptr,
		TEXT("/Game/Games/Items/Resourece/Foraging/BP_Berries_Definition.BP_Berries_Definition_C"));
	auto* Chest = LoadClass<AAOChest>(nullptr, TEXT("/Game/Games/Interaction/Container/Chest/BP_Chest.BP_Chest_C"));
	if (!TestNotNull(TEXT("浆果物品定义"), Berries) || !TestNotNull(TEXT("测试库存"), Chest)) return false;
	auto* Store = NewObject<AAOChest>(GetTransientPackage(), Chest)->GetInventoryComponent();
	Store->InitializeOrRefreshInventorySlots();
	int32 Count = 65;
	bool bAdded = false;
	Store->AddItemDefinition(nullptr, Berries, Count, bAdded);
	auto* Original = Store->GetInventoryEntryAtSlot(0)->Instance.Get();
	if (!TestTrue(TEXT("两格共用实例"), bAdded && Original && Store->GetInventoryEntryAtSlot(1)->Instance == Original)) return false;

	int32 Notifications = 0;
	const auto Handle = Store->OnInventoryObservedChanged.AddLambda([&Notifications]() { ++Notifications; });
	{
		// 重复预留第二格失败后放弃整批，退出作用域时恢复该格，不提前通知 UI。
		FAOInventoryChange Change;
		TestTrue(TEXT("第二格预留"), Change.PrepareRemoval(*Store, 1, 1));
		TestFalse(TEXT("不能重复扣同一格"), Change.PrepareRemoval(*Store, 1, 1));
	}
	TestTrue(TEXT("放弃后原实例和数量均恢复"), Store->GetInventoryEntryAtSlot(1)->Instance == Original &&
		Store->GetInventoryEntryAtSlot(1)->StackCount == 1 && Store->GetInventoryEntryAtSlot(0)->StackCount == 64);
	TestEqual(TEXT("未提交不通知"), Notifications, 0);
	// 重试时按反向选中的顺序移出，两格一并提交。
	FAOInventoryChange Retry;
	if (Retry.PrepareRemoval(*Store, 1, 1) && Retry.PrepareRemoval(*Store, 0, 64)) Retry.Commit();
	Store->OnInventoryObservedChanged.Remove(Handle);
	TestTrue(TEXT("整批移出"), !Store->HasItemAtSlot(0) && !Store->HasItemAtSlot(1));
	TestEqual(TEXT("整批仅通知一次"), Notifications, 1);
	return true;
}

// 模拟建筑移除在提交前失败，核对原槽恢复、临时定义撤销登记和库存通知次数，再验证同批物品可入袋并取出。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBuildingReceiptTest, "AegisOdyssey.Building.Removal.Receipt",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBuildingReceiptTest::RunTest(const FString& Parameters)
{
	// 使用现有可堆叠物与装备。第一格只剩一个空位，第二格必须新建，第三格用来验证多类物品的共同回滚。
	auto* Chest = LoadClass<AAOChest>(nullptr, TEXT("/Game/Games/Interaction/Container/Chest/BP_Chest.BP_Chest_C"));
	auto* Berries = LoadClass<UAOInventoryItemDefinition>(nullptr, TEXT("/Game/Games/Items/Resourece/Foraging/BP_Berries_Definition.BP_Berries_Definition_C"));
	auto* Equipment = LoadClass<UAOInventoryItemDefinition>(nullptr, TEXT("/Game/Games/Items/Weapons/Sword/IronSword/BP_IronSwordDefinition.BP_IronSwordDefinition_C"));
	if (!TestNotNull(TEXT("场景容器"), Chest) || !TestNotNull(TEXT("浆果"), Berries) || !TestNotNull(TEXT("成品定义"), Equipment)) return false;
	auto* Receiver = NewObject<AAOChest>(GetTransientPackage(), Chest)->GetInventoryComponent();
	Receiver->InitializeOrRefreshInventorySlots();
	int32 Count = 63;
	bool Added = false;
	Receiver->AddItemDefinition(nullptr, Berries, Count, Added);
	if (!TestTrue(TEXT("初始物品已创建"), Added && Count == 0)) return false;
	FAOInventoryReceiveBatch Return;
	auto& Fruit = Return.DefinitionEntries.AddDefaulted_GetRef();
	Fruit.ItemDefinitionClass = Berries;
	Fruit.Count = 3;
	auto& Product = Return.DefinitionEntries.AddDefaulted_GetRef();
	Product.ItemDefinitionClass = Equipment;
	Product.Count = 1;

	// 不提交即模拟外部销毁被拒绝。预留期间没有广播，恢复时原堆和复制登记必须同时恢复。
	int32 Changes = 0;
	auto Handle = Receiver->OnInventoryObservedChanged.AddLambda([&Changes]() { ++Changes; });
	UAOInventoryItemDefinition* Temporary = nullptr;
	{
		FAOInventoryChange Change;
		if (!TestTrue(TEXT("多格返还可以预留"), Change.PrepareReceipt(*Receiver, Return))) return false;
		Temporary = Receiver->GetInventoryEntryAtSlot(2)->Instance->GetItemCDO();
		TestTrue(TEXT("装备可以在角色以外的容器中生成"), Temporary && Receiver->GetOwner()->IsReplicatedSubObjectRegistered(Temporary));
	}
	Receiver->OnInventoryObservedChanged.Remove(Handle);
	TestTrue(TEXT("预留未对外发布"), Changes == 0 && !Receiver->GetOwner()->IsReplicatedSubObjectRegistered(Temporary));
	TestTrue(TEXT("已有堆及两个空槽均已恢复"), Receiver->GetInventoryEntryAtSlot(0)->StackCount == 63 &&
		!Receiver->HasItemAtSlot(1) && !Receiver->HasItemAtSlot(2));

	// 新袋未开放时，存货来自原库存，额外返还合并进袋。原库存完全不变，接收者拥有独立的运行时对象。
	auto* Bag = NewObject<AAODroppedBag>();
	auto* Contents = Bag->GetChestInventoryComponent();
	if (!TestTrue(TEXT("装袋成功"), Contents->InitializeDrop({*Receiver->GetInventoryEntryAtSlot(0)}, Return))) return false;
	TestTrue(TEXT("整批入袋仍按堆叠上限分格"), Contents->GetInventoryEntryAtSlot(0)->StackCount == 64 &&
		Contents->GetInventoryEntryAtSlot(1)->StackCount == 2 && Contents->GetInventoryEntryAtSlot(2)->StackCount == 1);
	TestTrue(TEXT("重入不能二次装袋"), !Contents->InitializeDrop({}, Return));
	TestTrue(TEXT("袋内成品可以移入另一容器"), UAOInventoryComponent::ExecuteExchangeRequestOnAuthority(Contents, 2, Receiver, 1));
	const auto* Moved = Receiver->GetInventoryEntryAtSlot(1)->Instance.Get();
	return TestTrue(TEXT("袋子不再持有移出物品的实例或定义"), Moved && Moved->GetOuter() == Receiver->GetOwner() &&
		Moved->GetRuntimeOwnerActor() == Receiver->GetOwner() && Moved->GetItemCDO()->GetOuter() == Receiver->GetOwner() &&
		Receiver->GetInventoryEntryAtSlot(0)->StackCount == 63);
}

#endif
