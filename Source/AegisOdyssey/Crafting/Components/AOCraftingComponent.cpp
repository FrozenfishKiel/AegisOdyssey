#include "AegisOdyssey/Crafting/Components/AOCraftingComponent.h"
#include "AegisOdyssey/Crafting/AOWorkbench.h"
#include "AegisOdyssey/Interaction/AOInteractionSessionComponent.h"
#include "GameFramework/PlayerController.h"
#include "AegisOdyssey/Inventory/AOInventoryItemInstance.h"

#include "AegisOdyssey/AbilitySystem/AOAbilitySystem.h"
#include "AegisOdyssey/AbilitySystem/Attributes/Combat/AOCombatAttributeSet.h"
#include "AegisOdyssey/AbilitySystem/Attributes/Core/AOHealthAttributeSet.h"
#include "AegisOdyssey/Character/AOCharacter.h"
#include "AegisOdyssey/Character/AOExtPawnComponent.h"
#include "AegisOdyssey/Character/AOPawnData.h"
#include "AegisOdyssey/Interaction/PickUpable.h"
#include "AegisOdyssey/Inventory/AOInventoryComponent.h"
#include "AegisOdyssey/Inventory/AOInventoryItemDefinition.h"
#include "AegisOdyssey/Inventory/AOInventoryStatics.h"
#include "AegisOdyssey/Inventory/Fragments/AOFragment_InventoryIcon.h"
#include "AegisOdyssey/Inventory/InventoryInterface.h"
#include "AegisOdyssey/Items/AOItem.h"
#include "AegisOdyssey/Items/AOItemCatalogTypes.h"
#include "AegisOdyssey/System/AOGameData.h"
#include "AegisOdyssey/UI/ViewModel/Inventory/MVVM_InventoryItemContextMenu.h"
#include "Components/GameFrameworkComponentManager.h"
#include "Engine/DataTable.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AOCraftingComponent)

namespace AOCraftingComponentPrivate
{
	constexpr float MinimumCraftDurationSeconds = 0.01f;
	constexpr float FailedDeliveryRetryDelaySeconds = 1.0f;

	struct FRecipeListBuildEntry
	{
		FAOCraftingRecipeListEntryViewData ViewData;
		int32 SortOrder = 0;
		int32 DiscoveryOrder = 0;
	};

	void AddOrMergeRequiredItem(TArray<FAOCraftingItemCount>& InOutRequirements, const FAOCraftingItemCount& Requirement)
	{
		if (Requirement.ItemId == INDEX_NONE || Requirement.Count <= 0)
		{
			return;
		}

		for (FAOCraftingItemCount& ExistingRequirement : InOutRequirements)
		{
			if (ExistingRequirement.ItemId == Requirement.ItemId)
			{
				ExistingRequirement.Count += Requirement.Count;
				return;
			}
		}

		InOutRequirements.Add(Requirement);
	}

	FText BuildMissingMaterialsText()
	{
		return FText::FromString(TEXT("无法制作，材料不足"));
	}

	FText BuildQueueFullText()
	{
		return FText::FromString(TEXT("制造队列已满"));
	}

	FText BuildLockedText()
	{
		return FText::FromString(TEXT("尚未解锁"));
	}

	FText BuildInvalidRecipeText()
	{
		return FText::FromString(TEXT("配方无效"));
	}

	FText BuildStartedCraftingText(int32 RequestedCraftCount, int32 ActualCraftCount)
	{
		if (ActualCraftCount <= 0)
		{
			return BuildMissingMaterialsText();
		}

		if (RequestedCraftCount > 0 && RequestedCraftCount != ActualCraftCount)
		{
			return FText::Format(
				FText::FromString(TEXT("已开始制作 {0} 个（本次最多可制作 {0} 个）")),
				FText::AsNumber(ActualCraftCount));
		}

		return FText::Format(
			FText::FromString(TEXT("已开始制作 {0} 个")),
			FText::AsNumber(ActualCraftCount));
	}
}

UAOCraftingComponent::UAOCraftingComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetIsReplicatedByDefault(true);
	DroppedItemActorClass = AAOItem::StaticClass();
}

bool UAOCraftingComponent::LearnRecipe(FName Knowledge)
{
	// 工艺只属于实际学习的角色，预设配方不需要额外记录。重复授予不改变列表。
	if (!HasAuthority() || !Cast<APawn>(GetOwner()) || Knowledge.IsNone() || RecipeKnowledge.Contains(Knowledge)) return false;
	RecipeKnowledge.Add(Knowledge);
	GetOwner()->ForceNetUpdate();
	OnRep_RecipeKnowledge();
	return true;
}

void UAOCraftingComponent::OnRep_RecipeKnowledge()
{
	// 观察者按当前设施重新算可用操作，不能把新知识直接追加到所有制造表。
	NotifyCraftingObservationChanged();
}

bool UAOCraftingComponent::KnowsRecipe(const FAOCraftingRecipeRow& Row) const
{
	// 旧表未指定学习条件，保留原来的等级限制。接手同样查本人，不能借用下单人的知识。
	const auto* Character = Cast<AAOCharacter>(GetOwner());
	return (Character ? Character->GetCharacterLevel() : 1) >= Row.UnlockLevel &&
		(Row.RequiredKnowledge.IsNone() || RecipeKnowledge.Contains(Row.RequiredKnowledge));
}

bool UAOCraftingComponent::RequestStationTransfer(AAOWorkbench* Station, UAOInventoryComponent* Source, int32 SlotIndex)
{
	// 角色与当前会话必须同时成立。客户端发送看到的实例，AI 直接进入同一服务端结算。
	APawn* Pawn = Cast<APawn>(GetOwner());
	if (!Pawn || !IsValid(Station) || Station != GetCurrentWorkbench() || !IsValid(Source)) return false;
	const FAOInventoryEntry* Entry = Source->GetInventoryEntryAtSlot(SlotIndex);
	if (!Entry || !Entry->Instance) return false;
	if (HasAuthority()) return Station->TransferItem(Pawn, Source, SlotIndex);
	ServerStationTransfer(Station, Source, SlotIndex, Entry->Instance);
	return true;
}

void UAOCraftingComponent::ServerStationTransfer_Implementation(AAOWorkbench* Station, UAOInventoryComponent* Source,
	int32 SlotIndex, UAOInventoryItemInstance* Expected)
{
	// 编辑器脚本有时在客户端本地调用 RPC 实现，必须在此终止，避免重新发送请求形成递归。
	if (!HasAuthority()) return;
	// 延迟到达时原物可能已取走。不得对新填入同一格的物品重放上次操作。
	const FAOInventoryEntry* Entry = IsValid(Source) ? Source->GetInventoryEntryAtSlot(SlotIndex) : nullptr;
	if (IsValid(Station) && Station == GetCurrentWorkbench() && IsValid(Expected) && Entry && Entry->Instance == Expected)
		Station->TransferItem(Cast<APawn>(GetOwner()), Source, SlotIndex);
}

UAOCraftingComponent* UAOCraftingComponent::GetOrderOwner() const
{
	// 只在角色请求和浏览时选目标。设施自身和没有独立队列的旧入口保持本组件。
	AAOWorkbench* Station = GetCurrentWorkbench();
	return Station && Station->GetProduction() ? Station->GetProduction() : const_cast<UAOCraftingComponent*>(this);
}

const TArray<FAOCraftingQueueEntry>& UAOCraftingComponent::GetCraftingQueue() const
{
	// 返回唯一队列的引用，切换菜单不复制或迁移正在生产的任务。
	return GetOrderOwner()->CraftingQueue;
}

int32 UAOCraftingComponent::GetMaxQueueSize() const
{
	// 随观察对象切换队列容量，和服务端入队检查使用相同配置。
	return GetOrderOwner()->MaxQueueSize;
}

bool UAOCraftingComponent::RequestEnqueueRecipe(FName RecipeRowName)
{
	return RequestCraftRecipe(RecipeRowName, EAOCraftingRequestType::Single);
}

bool UAOCraftingComponent::RequestCraftRecipe(FName RecipeRowName, EAOCraftingRequestType RequestType)
{
	// 网络请求携带原设施，禁止界面切换后误做另一张表的同名配方。
	if (!Cast<APawn>(GetOwner()) || RecipeRowName.IsNone())
	{
		UpdateLastCraftRequestResult(BuildCraftRequestFailureResult(
			RecipeRowName,
			RequestType,
			EAOCraftingRecipeBlockReason::InvalidRecipe));
		return false;
	}

	if (GetOwner() != nullptr && GetOwner()->HasAuthority())
	{
		const FAOCraftingRequestResult RequestResult = TryRequestCraftRecipeOnAuthority(RecipeRowName, RequestType);
		UpdateLastCraftRequestResult(RequestResult);
		return RequestResult.bAccepted;
	}

	AAOWorkbench* Station = GetCurrentWorkbench();
	ServerRequestCraftRecipe(RecipeRowName, RequestType, Station, Station != nullptr);
	return true;
}

UMVVM_InventoryItemContextMenu* UAOCraftingComponent::GetOrCreateCraftingContextMenuViewModel()
{
	if (CraftingContextMenuViewModel == nullptr)
	{
		// 制造右键菜单的 ViewModel 直接挂在当前制造源上，
		// 这样未来切到工作台、熔炉等非玩家制造源时，也不用再借道库存来源找宿主。
		CraftingContextMenuViewModel = NewObject<UMVVM_InventoryItemContextMenu>(this);
	}

	return CraftingContextMenuViewModel;
}

TArray<FAOCraftingRecipeListEntryViewData> UAOCraftingComponent::BuildRecipeListViewData() const
{
	TArray<FAOCraftingRecipeListEntryViewData> Result;

	const UDataTable* RecipeDataTable = GetOwnerCraftingRecipeTable();
	if (RecipeDataTable == nullptr || RecipeDataTable->GetRowStruct() != FAOCraftingRecipeRow::StaticStruct())
	{
		return Result;
	}

	// 列表可见性也查询实际操作者的工艺，避免只看等级而泄露隐藏配方。
	TArray<AOCraftingComponentPrivate::FRecipeListBuildEntry> PendingEntries;
	int32 DiscoveryOrder = 0;
	for (const TPair<FName, uint8*>& RowPair : RecipeDataTable->GetRowMap())
	{
		const FAOCraftingRecipeRow* RecipeRow = reinterpret_cast<const FAOCraftingRecipeRow*>(RowPair.Value);
		if (RecipeRow == nullptr || !RowPair.Key.IsValid())
		{
			continue;
		}

		const bool bUnlocked = KnowsRecipe(*RecipeRow);
		if (!bUnlocked && !RecipeRow->bVisibleBeforeUnlock)
		{
			continue;
		}

		float ResolvedDurationSeconds = 0.0f;
		const EAOCraftingRecipeBlockReason BlockReason = ResolveRecipeBlockReason(RowPair.Key, RecipeRow, ResolvedDurationSeconds);

		AOCraftingComponentPrivate::FRecipeListBuildEntry& PendingEntry = PendingEntries.AddDefaulted_GetRef();
		PendingEntry.SortOrder = RecipeRow->SortOrder;
		PendingEntry.DiscoveryOrder = DiscoveryOrder++;

		FAOCraftingRecipeListEntryViewData& Entry = PendingEntry.ViewData;
		Entry.RecipeRowName = RowPair.Key;
		Entry.PrimaryOutputDefinition = ResolvePrimaryOutputDefinition(RecipeRow);
		Entry.ResolvedDurationSeconds = ResolvedDurationSeconds;
		Entry.bCanEnqueue = BlockReason == EAOCraftingRecipeBlockReason::None;
		Entry.BlockReason = BlockReason;
	}

	PendingEntries.Sort([](const AOCraftingComponentPrivate::FRecipeListBuildEntry& Left, const AOCraftingComponentPrivate::FRecipeListBuildEntry& Right)
	{
		if (Left.SortOrder != Right.SortOrder)
		{
			return Left.SortOrder < Right.SortOrder;
		}

		return Left.DiscoveryOrder < Right.DiscoveryOrder;
	});

	Result.Reserve(PendingEntries.Num());
	for (const AOCraftingComponentPrivate::FRecipeListBuildEntry& PendingEntry : PendingEntries)
	{
		Result.Add(PendingEntry.ViewData);
	}

	return Result;
}

bool UAOCraftingComponent::BuildRecipeDetailViewData(FName RecipeRowName, FAOCraftingRecipeDetailViewData& OutViewData) const
{
	OutViewData = FAOCraftingRecipeDetailViewData();

	const FAOCraftingRecipeRow* RecipeRow = nullptr;
	if (!FindRecipeRow(RecipeRowName, RecipeRow))
	{
		return false;
	}

	float ResolvedDurationSeconds = 0.0f;
	const EAOCraftingRecipeBlockReason BlockReason = ResolveRecipeBlockReason(RecipeRowName, RecipeRow, ResolvedDurationSeconds);

	OutViewData.RecipeRowName = RecipeRowName;
	OutViewData.PrimaryOutputDefinition = ResolvePrimaryOutputDefinition(RecipeRow);
	OutViewData.ResolvedDurationSeconds = ResolvedDurationSeconds;
	OutViewData.bCanEnqueue = BlockReason == EAOCraftingRecipeBlockReason::None;
	OutViewData.BlockReason = BlockReason;

	for (const FAOCraftingItemCount& MaterialEntry : RecipeRow->MaterialEntries)
	{
		FAOCraftingMaterialViewData& ViewData = OutViewData.MaterialEntries.AddDefaulted_GetRef();
		ViewData.ItemId = MaterialEntry.ItemId;
		ViewData.ItemDefinition = const_cast<UAOInventoryItemDefinition*>(FindItemDefinitionByItemId(MaterialEntry.ItemId));
		ViewData.RequiredCount = MaterialEntry.Count;
		ViewData.OwnedCount = CountAvailableMaterialByItemId(MaterialEntry.ItemId);
		ViewData.bSatisfied = ViewData.OwnedCount >= ViewData.RequiredCount;
	}

	for (const FAOCraftingItemCount& OutputEntry : RecipeRow->OutputEntries)
	{
		FAOCraftingOutputViewData& ViewData = OutViewData.OutputEntries.AddDefaulted_GetRef();
		ViewData.ItemId = OutputEntry.ItemId;
		ViewData.ItemDefinition = const_cast<UAOInventoryItemDefinition*>(FindItemDefinitionByItemId(OutputEntry.ItemId));
		ViewData.Count = OutputEntry.Count;
	}

	return true;
}

TArray<FAOCraftingQueueEntryViewData> UAOCraftingComponent::BuildQueueViewData() const
{
	TArray<FAOCraftingQueueEntryViewData> Result;
	// 已经支付的订单不再用当前缺料或队列已满来判定阻塞原因。
	const auto& Orders = GetCraftingQueue();
	Result.Reserve(Orders.Num());
	for (const FAOCraftingQueueEntry& QueueEntry : Orders)
	{
		FAOCraftingQueueEntryViewData& ViewData = Result.AddDefaulted_GetRef();
		ViewData.QueueEntryId = QueueEntry.QueueEntryId;
		ViewData.RecipeRowName = QueueEntry.RecipeRowName;
		ViewData.PrimaryOutputDefinition = ResolvePrimaryOutputDefinition(QueueEntry.OutputEntries);
		ViewData.BlockReason = QueueEntry.State == EAOCraftingQueueEntryState::OutputFull
			? EAOCraftingRecipeBlockReason::OutputFull : EAOCraftingRecipeBlockReason::None;
		switch (QueueEntry.State)
		{
		case EAOCraftingQueueEntryState::Active: ViewData.State = EAOCraftingQueueEntryViewState::Active; break;
		case EAOCraftingQueueEntryState::Paused: ViewData.State = EAOCraftingQueueEntryViewState::Paused; break;
		case EAOCraftingQueueEntryState::OutputFull: ViewData.State = EAOCraftingQueueEntryViewState::OutputFull; break;
		default: ViewData.State = EAOCraftingQueueEntryViewState::Queued; break;
		}
		ViewData.SavedProgress = QueueEntry.SavedProgress;
		ViewData.ResolvedDurationSeconds = QueueEntry.ResolvedDurationSeconds;
		ViewData.StartServerWorldTimeSeconds = QueueEntry.StartServerWorldTimeSeconds;
		ViewData.ExpectedFinishServerWorldTimeSeconds = QueueEntry.ExpectedFinishServerWorldTimeSeconds;
		ViewData.TotalCraftCount = QueueEntry.TotalCraftCount;
		ViewData.RemainingCraftCount = QueueEntry.RemainingCraftCount;
		ViewData.CompletedCraftCount = FMath::Max(0, QueueEntry.TotalCraftCount - QueueEntry.RemainingCraftCount);
	}

	return Result;
}

void UAOCraftingComponent::HandleOwnerRuntimeInterrupted()
{
	if (GetOwner() == nullptr || !GetOwner()->HasAuthority())
	{
		return;
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ActiveCraftingTimerHandle);
	}

	// 角色离开只暂停设施，只有实际拥有者被清理时才销毁它自己的订单。
	if (WorkingAt.IsValid()) WorkingAt->StopWork();
	AIWorkbench.Reset();
	CraftingQueue.Reset();
	NotifyCraftingObservationChanged();
}

void UAOCraftingComponent::OnRegister()
{
	Super::OnRegister();
	// 默认子对象在网络通道创建前就确定队列观察范围，角色队列不会广播给旁观者。
	if (GetOwner())
	{
		DOREPDYNAMICCONDITION_SETCONDITION_FAST(ThisClass, CraftingQueue, Cast<APawn>(GetOwner()) ? COND_OwnerOnly : COND_None);
	}

	if (APawn* OwnerPawn = Cast<APawn>(GetOwner()))
	{
		if (UAOExtPawnComponent* ExtPawnComponent = UAOExtPawnComponent::FindAOExtPawnComponent(OwnerPawn))
		{
			ExtPawnComponent->CallRegister_OnASCWasAssign(FOnASCWasAssign::FDelegate::CreateUObject(this, &ThisClass::TryBindOwnerOutOfHealthDelegate));
		}
	}
}

void UAOCraftingComponent::BeginPlay()
{
	Super::BeginPlay();

	TryBindOwnerOutOfHealthDelegate();
	// 观察库存绑定在实际拥有者上，关闭角色的菜单不会解除设施对成品区的监听。
	BindObservedInventorySources();
}

void UAOCraftingComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UnbindObservedInventorySources();

	if (BoundHealthAttributeSet.IsValid())
	{
		const_cast<UAOHealthAttributeSet*>(BoundHealthAttributeSet.Get())->OnOutOfHealth.RemoveAll(this);
		BoundHealthAttributeSet.Reset();
	}

	if (GetOwner() != nullptr && GetOwner()->HasAuthority())
	{
		HandleOwnerRuntimeInterrupted();
	}

	Super::EndPlay(EndPlayReason);
}

void UAOCraftingComponent::GetLifetimeReplicatedProps(TArray<class FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	// 不能在此按当前对象改变类复制布局。用动态条件区分私有随身队列与公开设施。
	DOREPLIFETIME_CONDITION_NOTIFY(ThisClass, CraftingQueue, COND_Dynamic, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION(ThisClass, RecipeKnowledge, COND_OwnerOnly);
}

void UAOCraftingComponent::OnRep_CraftingQueue()
{
	NotifyCraftingObservationChanged();
}

void UAOCraftingComponent::ServerRequestCraftRecipe_Implementation(FName RecipeRowName, EAOCraftingRequestType RequestType,
	AAOWorkbench* Station, bool bAtStation)
{
	// 客户端指向的建筑可能已经销毁，网络空指针不能退回随身表。仅接受本角色当前选择的来源。
	const bool bSame = Cast<APawn>(GetOwner()) && Station == GetCurrentWorkbench() && bAtStation == IsValid(Station);
	const FAOCraftingRequestResult Result = bSame ? TryRequestCraftRecipeOnAuthority(RecipeRowName, RequestType)
		: BuildCraftRequestFailureResult(RecipeRowName, RequestType, EAOCraftingRecipeBlockReason::Unavailable);
	ClientNotifyCraftRequestResult(Result);
}

void UAOCraftingComponent::ClientNotifyCraftRequestResult_Implementation(const FAOCraftingRequestResult& RequestResult)
{
	UpdateLastCraftRequestResult(RequestResult);
}

FAOCraftingRequestResult UAOCraftingComponent::TryRequestCraftRecipeOnAuthority(FName RecipeRowName, EAOCraftingRequestType RequestType)
{
	AActor* OwnerActor = GetOwner();
	if (OwnerActor == nullptr || !OwnerActor->HasAuthority())
	{
		return BuildCraftRequestFailureResult(RecipeRowName, RequestType, EAOCraftingRecipeBlockReason::InvalidRecipe);
	}

	// 客户端预览与服务端写入选择相同的容器。
	if (GetCraftingQueue().Num() >= GetMaxQueueSize())
	{
		return BuildCraftRequestFailureResult(RecipeRowName, RequestType, EAOCraftingRecipeBlockReason::QueueFull);
	}

	// 先用本次请求的设施表约束范围，再看实际操作者的知识。预览与提交均按同一配方行解析产物。
	const FAOCraftingRecipeRow* Recipe = nullptr;
	if (!FindRecipeRow(RecipeRowName, Recipe))
		return BuildCraftRequestFailureResult(RecipeRowName, RequestType, EAOCraftingRecipeBlockReason::InvalidRecipe);
	if (!KnowsRecipe(*Recipe))
		return BuildCraftRequestFailureResult(RecipeRowName, RequestType, EAOCraftingRecipeBlockReason::Locked);

	TArray<FAOCraftingResolvedItemEntry> Outputs;
	if (!ResolveRecipeOutputs(*Recipe, Outputs))
		return BuildCraftRequestFailureResult(RecipeRowName, RequestType, EAOCraftingRecipeBlockReason::InvalidRecipe);

	const int32 MaxCraftableCount = CountMaxCraftableCount(*Recipe);
	const int32 ActualCraftCount = ResolveActualCraftCount(RequestType, MaxCraftableCount);
	if (ActualCraftCount <= 0)
	{
		return BuildCraftRequestFailureResult(RecipeRowName, RequestType, EAOCraftingRecipeBlockReason::MissingMaterials);
	}

	const int32 RequestedCraftCount =
		RequestType == EAOCraftingRequestType::All
			? MaxCraftableCount
			: (RequestType == EAOCraftingRequestType::Ten ? 10 : 1);

	TArray<FAOCraftingMaterialConsumePlanEntry> ConsumePlan;
	if (!BuildMaterialConsumePlan(*Recipe, ActualCraftCount, ConsumePlan))
	{
		return BuildCraftRequestFailureResult(RecipeRowName, RequestType, EAOCraftingRecipeBlockReason::MissingMaterials);
	}

	AAOWorkbench* Station = GetCurrentWorkbench();
	UAOCraftingComponent* Orders = GetOrderOwner();
	if (Orders->bCommitting || !Orders->HasOutputSpace(Outputs, ActualCraftCount, true))
		return BuildCraftRequestFailureResult(RecipeRowName, RequestType, EAOCraftingRecipeBlockReason::OutputFull);

	// 操作位和队首资格都要在扣料前确认。追加任务同样要能接续已付款的队首。
	const bool bNeedsWorker = Station && Station->GetProduction() && Station->bRequiresOperator;
	const bool bStarted = bNeedsWorker && !Station->GetWorker();
	if (bNeedsWorker && ((!Orders->CraftingQueue.IsEmpty() && !Orders->CanContinue(Cast<APawn>(OwnerActor))) ||
		!Station->BeginWork(Cast<APawn>(OwnerActor))))
		return BuildCraftRequestFailureResult(RecipeRowName, RequestType, EAOCraftingRecipeBlockReason::Unavailable);

	TGuardValue<bool> Commit(Orders->bCommitting, true);
	int32 ConsumedPlanCount = 0;
	if (!ExecuteMaterialConsumePlan(ConsumePlan, ConsumedPlanCount))
	{
		RollbackMaterialConsumePlan(ConsumePlan, ConsumedPlanCount);
		if (bStarted) Station->StopWork();
		return BuildCraftRequestFailureResult(RecipeRowName, RequestType, EAOCraftingRecipeBlockReason::MissingMaterials);
	}

	FAOCraftingQueueEntry& NewEntry = Orders->CraftingQueue.AddDefaulted_GetRef();
	NewEntry.QueueEntryId = Orders->NextQueueEntryId++;
	NewEntry.RecipeRowName = RecipeRowName;
	NewEntry.State = EAOCraftingQueueEntryState::Queued;
	NewEntry.ResolvedDurationSeconds = ResolveCraftingDurationSeconds(*Recipe);
	NewEntry.TotalCraftCount = ActualCraftCount;
	NewEntry.RemainingCraftCount = ActualCraftCount;
	NewEntry.OutputEntries = MoveTemp(Outputs);
	NewEntry.SourceRecipeTable = GetOwnerCraftingRecipeTable();

	if (Orders->CraftingQueue.Num() > 1 && Orders->CraftingQueue[0].State == EAOCraftingQueueEntryState::Active)
		Orders->NotifyCraftingObservationChanged();
	else
		Orders->RefreshActiveCraftingTimer();
	return BuildCraftRequestSuccessResult(RecipeRowName, RequestType, RequestedCraftCount, ActualCraftCount);
}

bool UAOCraftingComponent::ResolveRecipeOutputs(const FAOCraftingRecipeRow& RecipeRow, TArray<FAOCraftingResolvedItemEntry>& OutOutputs) const
{
	// 仅接受目录中可创建且数量为正的产物。空配方或任一项缺失时，调用方不得扣料。
	OutOutputs.Reset();
	for (const FAOCraftingItemCount& OutputEntry : RecipeRow.OutputEntries)
	{
		const FAOItemCatalogRow* ItemCatalogRow = UAOGameData::Get().FindItemCatalogRowById(OutputEntry.ItemId);
		if (OutputEntry.ItemId == INDEX_NONE || OutputEntry.Count <= 0 || ItemCatalogRow == nullptr || ItemCatalogRow->ItemDefinitionClass == nullptr)
		{
			return false;
		}

		FAOCraftingResolvedItemEntry& ResolvedOutput = OutOutputs.AddDefaulted_GetRef();
		ResolvedOutput.ItemId = OutputEntry.ItemId;
		ResolvedOutput.Count = OutputEntry.Count;
		ResolvedOutput.ItemDefinitionClass = ItemCatalogRow->ItemDefinitionClass;
	}

	return !OutOutputs.IsEmpty();
}

bool UAOCraftingComponent::BuildOutputReceiveBatch(const TArray<FAOCraftingResolvedItemEntry>& OutputEntries, FAOInventoryReceiveBatch& OutReceiveBatch) const
{
	OutReceiveBatch = FAOInventoryReceiveBatch();

	for (const FAOCraftingResolvedItemEntry& OutputEntry : OutputEntries)
	{
		if (OutputEntry.ItemDefinitionClass == nullptr || OutputEntry.Count <= 0)
		{
			return false;
		}

		FAOInventoryDefinitionEntry& DefinitionEntry = OutReceiveBatch.DefinitionEntries.AddDefaulted_GetRef();
		DefinitionEntry.Count = OutputEntry.Count;
		DefinitionEntry.ItemDefinitionClass = OutputEntry.ItemDefinitionClass;
	}

	return !OutReceiveBatch.IsEmpty();
}

bool UAOCraftingComponent::BuildMaterialConsumePlan(
	const FAOCraftingRecipeRow& RecipeRow,
	int32 CraftCount,
	TArray<FAOCraftingMaterialConsumePlanEntry>& OutConsumePlan) const
{
	OutConsumePlan.Reset();
	// 预览和服务端共用扣料预检。设施自供的配方不占库存，但仍需满足同一生产条件。
	if (CraftCount <= 0)
	{
		return false;
	}

	if (RecipeRow.MaterialEntries.IsEmpty())
	{
		return CraftCount <= CountMaxCraftableCount(RecipeRow);
	}

	// 合并同类需求，再按库存登记顺序分摊到实际槽位。这里只记计划，缺料时不改变库存。
	TArray<FAOCraftingItemCount> AggregatedRequirements;
	for (const FAOCraftingItemCount& MaterialEntry : RecipeRow.MaterialEntries)
	{
		FAOCraftingItemCount ScaledRequirement = MaterialEntry;
		ScaledRequirement.Count *= CraftCount;
		AOCraftingComponentPrivate::AddOrMergeRequiredItem(AggregatedRequirements, ScaledRequirement);
	}

	TArray<UAOInventoryComponent*> InventoryComponents;
	CollectOwnerInventoryComponentsInRegistrationOrder(InventoryComponents);

	TArray<FInventorySlotSnapshot> SlotSnapshots;
	for (UAOInventoryComponent* InventoryComponent : InventoryComponents)
	{
		if (InventoryComponent == nullptr)
		{
			continue;
		}

		const TArray<FAOInventoryEntry> InventoryEntries = InventoryComponent->GetAllLists();
		for (int32 SlotIndex = 0; SlotIndex < InventoryEntries.Num(); ++SlotIndex)
		{
			const FAOInventoryEntry& InventoryEntry = InventoryEntries[SlotIndex];
			if (InventoryEntry.Instance == nullptr || InventoryEntry.StackCount <= 0)
			{
				continue;
			}

			FInventorySlotSnapshot& SlotSnapshot = SlotSnapshots.AddDefaulted_GetRef();
			SlotSnapshot.InventoryComponent = InventoryComponent;
			SlotSnapshot.SlotIndex = SlotIndex;
			SlotSnapshot.RemainingCount = InventoryEntry.StackCount;
		}
	}

	for (const FAOCraftingItemCount& Requirement : AggregatedRequirements)
	{
		int32 RemainingRequiredCount = Requirement.Count;
		for (FInventorySlotSnapshot& SlotSnapshot : SlotSnapshots)
		{
			if (RemainingRequiredCount <= 0 || SlotSnapshot.InventoryComponent == nullptr || SlotSnapshot.RemainingCount <= 0)
			{
				continue;
			}

			const TArray<FAOInventoryEntry> InventoryEntries = SlotSnapshot.InventoryComponent->GetAllLists();
			if (!InventoryEntries.IsValidIndex(SlotSnapshot.SlotIndex))
			{
				continue;
			}

			const FAOInventoryEntry& InventoryEntry = InventoryEntries[SlotSnapshot.SlotIndex];
			if (InventoryEntry.Instance == nullptr)
			{
				continue;
			}

			const FAOItemCatalogRow* InventoryItemCatalogRow = UAOGameData::Get().FindItemCatalogRowByDefinitionClass(InventoryEntry.Instance->ItemDef);
			if (InventoryItemCatalogRow == nullptr || InventoryItemCatalogRow->ItemId != Requirement.ItemId)
			{
				continue;
			}

			const int32 ConsumedCount = FMath::Min(RemainingRequiredCount, SlotSnapshot.RemainingCount);
			if (ConsumedCount <= 0)
			{
				continue;
			}

			FAOCraftingMaterialConsumePlanEntry& ConsumePlanEntry = OutConsumePlan.AddDefaulted_GetRef();
			ConsumePlanEntry.InventoryComponent = SlotSnapshot.InventoryComponent;
			ConsumePlanEntry.SlotIndex = SlotSnapshot.SlotIndex;
			ConsumePlanEntry.ItemId = Requirement.ItemId;
			ConsumePlanEntry.Count = ConsumedCount;

			SlotSnapshot.RemainingCount -= ConsumedCount;
			RemainingRequiredCount -= ConsumedCount;
		}

		if (RemainingRequiredCount > 0)
		{
			OutConsumePlan.Reset();
			return false;
		}
	}

	return true;
}

int32 UAOCraftingComponent::CountMaxCraftableCount(const FAOCraftingRecipeRow& RecipeRow) const
{
	// 空材料不能自动变成无限产出。只允许可达的自供设施按时间生产，批量请求也只启动一次。
	if (RecipeRow.MaterialEntries.IsEmpty())
	{
		const AAOWorkbench* Bench = GetCurrentWorkbench();
		return Bench && Bench->bSuppliesMaterials && Bench->CanUse(Cast<APawn>(GetOwner())) &&
			RecipeRow.BaseCraftDurationSeconds > 0.f ? 1 : 0;
	}

	// 普通配方按每种材料的库存求整批数，没有有效材料时保持拒绝。
	int32 MaxCraftableCount = MAX_int32;
	bool bHasValidRequirement = false;

	for (const FAOCraftingItemCount& MaterialEntry : RecipeRow.MaterialEntries)
	{
		if (MaterialEntry.ItemId == INDEX_NONE || MaterialEntry.Count <= 0)
		{
			continue;
		}

		bHasValidRequirement = true;
		const int32 OwnedCount = CountAvailableMaterialByItemId(MaterialEntry.ItemId);
		MaxCraftableCount = FMath::Min(MaxCraftableCount, OwnedCount / MaterialEntry.Count);
	}

	if (!bHasValidRequirement)
	{
		return 0;
	}

	// 每轮按配方交付一组产物，所有有效原料中最先用完的那种决定了批量上限。
	return FMath::Max(0, MaxCraftableCount);
}

int32 UAOCraftingComponent::ResolveActualCraftCount(EAOCraftingRequestType RequestType, int32 MaxCraftableCount) const
{
	if (MaxCraftableCount <= 0)
	{
		return 0;
	}

	switch (RequestType)
	{
	case EAOCraftingRequestType::Single:
		return FMath::Min(1, MaxCraftableCount);
	case EAOCraftingRequestType::Ten:
		return FMath::Min(10, MaxCraftableCount);
	case EAOCraftingRequestType::All:
		return MaxCraftableCount;
	default:
		return 0;
	}
}

FAOCraftingRequestResult UAOCraftingComponent::BuildCraftRequestFailureResult(
	FName RecipeRowName,
	EAOCraftingRequestType RequestType,
	EAOCraftingRecipeBlockReason FailureReason) const
{
	// 保留本次请求的配方和次数类型，用制造失败原因选择反馈文案，随后由调用方送回玩家。
	FAOCraftingRequestResult RequestResult;
	RequestResult.RecipeRowName = RecipeRowName;
	RequestResult.RequestType = RequestType;
	RequestResult.FailureReason = FailureReason;

	switch (FailureReason)
	{
	case EAOCraftingRecipeBlockReason::OutputFull:
		RequestResult.FeedbackText = FText::FromString(TEXT("成品区空间不足"));
		break;
	case EAOCraftingRecipeBlockReason::Unavailable:
		RequestResult.FeedbackText = FText::FromString(TEXT("当前无法操作"));
		break;
	case EAOCraftingRecipeBlockReason::MissingMaterials:
		RequestResult.FeedbackText = AOCraftingComponentPrivate::BuildMissingMaterialsText();
		break;
	case EAOCraftingRecipeBlockReason::QueueFull:
		RequestResult.FeedbackText = AOCraftingComponentPrivate::BuildQueueFullText();
		break;
	case EAOCraftingRecipeBlockReason::Locked:
		RequestResult.FeedbackText = AOCraftingComponentPrivate::BuildLockedText();
		break;
	case EAOCraftingRecipeBlockReason::InvalidRecipe:
	default:
		RequestResult.FeedbackText = AOCraftingComponentPrivate::BuildInvalidRecipeText();
		break;
	}

	return RequestResult;
}

FAOCraftingRequestResult UAOCraftingComponent::BuildCraftRequestSuccessResult(
	FName RecipeRowName,
	EAOCraftingRequestType RequestType,
	int32 RequestedCraftCount,
	int32 ActualCraftCount) const
{
	FAOCraftingRequestResult RequestResult;
	RequestResult.RecipeRowName = RecipeRowName;
	RequestResult.RequestType = RequestType;
	RequestResult.bAccepted = ActualCraftCount > 0;
	RequestResult.RequestedCraftCount = RequestedCraftCount;
	RequestResult.ActualCraftCount = ActualCraftCount;
	RequestResult.FailureReason = EAOCraftingRecipeBlockReason::None;
	RequestResult.FeedbackText = AOCraftingComponentPrivate::BuildStartedCraftingText(RequestedCraftCount, ActualCraftCount);
	return RequestResult;
}

bool UAOCraftingComponent::ExecuteMaterialConsumePlan(const TArray<FAOCraftingMaterialConsumePlanEntry>& ConsumePlan, int32& OutConsumedPlanCount)
{
	OutConsumedPlanCount = 0;

	for (const FAOCraftingMaterialConsumePlanEntry& ConsumePlanEntry : ConsumePlan)
	{
		if (ConsumePlanEntry.InventoryComponent == nullptr || !ConsumePlanEntry.InventoryComponent->ConsumeItemAtSlot(ConsumePlanEntry.SlotIndex, ConsumePlanEntry.Count))
		{
			return false;
		}

		++OutConsumedPlanCount;
	}

	return true;
}

void UAOCraftingComponent::RollbackMaterialConsumePlan(const TArray<FAOCraftingMaterialConsumePlanEntry>& ConsumePlan, int32 ConsumedPlanCount)
{
	// 从最后一笔成功扣料往回处理，只恢复本次实际扣掉的数量。
	for (int32 ConsumePlanIndex = FMath::Min(ConsumedPlanCount, ConsumePlan.Num()) - 1; ConsumePlanIndex >= 0; --ConsumePlanIndex)
	{
		const FAOCraftingMaterialConsumePlanEntry& ConsumePlanEntry = ConsumePlan[ConsumePlanIndex];
		if (ConsumePlanEntry.InventoryComponent == nullptr || ConsumePlanEntry.ItemId == INDEX_NONE || ConsumePlanEntry.Count <= 0)
		{
			continue;
		}

		const FAOItemCatalogRow* ItemCatalogRow = UAOGameData::Get().FindItemCatalogRowById(ConsumePlanEntry.ItemId);
		if (ItemCatalogRow == nullptr || ItemCatalogRow->ItemDefinitionClass == nullptr)
		{
			continue;
		}

		int32 RestoreCount = ConsumePlanEntry.Count;
		bool bRestored = false;
		// 回滚还原的是本事务已经扣掉的材料，即使角色原先满载也必须恢复。
		ConsumePlanEntry.InventoryComponent->AddEntry(nullptr, ItemCatalogRow->ItemDefinitionClass, RestoreCount, bRestored);
	}
}

int32 UAOCraftingComponent::CountAvailableMaterialByItemId(int32 ItemId) const
{
	if (ItemId == INDEX_NONE)
	{
		return 0;
	}

	int32 TotalCount = 0;
	TArray<UAOInventoryComponent*> InventoryComponents;
	CollectOwnerInventoryComponentsInRegistrationOrder(InventoryComponents);

	for (const UAOInventoryComponent* InventoryComponent : InventoryComponents)
	{
		if (InventoryComponent == nullptr)
		{
			continue;
		}

		for (const FAOInventoryEntry& InventoryEntry : InventoryComponent->GetAllLists())
		{
			if (InventoryEntry.Instance == nullptr || InventoryEntry.StackCount <= 0)
			{
				continue;
			}

			const FAOItemCatalogRow* ItemCatalogRow = UAOGameData::Get().FindItemCatalogRowByDefinitionClass(InventoryEntry.Instance->ItemDef);
			if (ItemCatalogRow != nullptr && ItemCatalogRow->ItemId == ItemId)
			{
				TotalCount += InventoryEntry.StackCount;
			}
		}
	}

	return TotalCount;
}

EAOCraftingRecipeBlockReason UAOCraftingComponent::ResolveRecipeBlockReason(
	FName RecipeRowName,
	const FAOCraftingRecipeRow* RecipeRow,
	float& OutResolvedDurationSeconds) const
{
	OutResolvedDurationSeconds = 0.0f;

	if (!RecipeRowName.IsValid() || RecipeRow == nullptr)
	{
		return EAOCraftingRecipeBlockReason::InvalidRecipe;
	}

	// 客户端预览与服务端写入选择相同的容器。
	if (GetCraftingQueue().Num() >= GetMaxQueueSize())
	{
		return EAOCraftingRecipeBlockReason::QueueFull;
	}

	if (!KnowsRecipe(*RecipeRow))
	{
		return EAOCraftingRecipeBlockReason::Locked;
	}

	OutResolvedDurationSeconds = ResolveCraftingDurationSeconds(*RecipeRow);

	TArray<FAOCraftingMaterialConsumePlanEntry> ConsumePlan;
	if (!BuildMaterialConsumePlan(*RecipeRow, 1, ConsumePlan)) return EAOCraftingRecipeBlockReason::MissingMaterials;
	if (const AAOWorkbench* Station = GetCurrentWorkbench(); Station && Station->GetProduction())
	{
		const APawn* Pawn = Cast<APawn>(GetOwner());
		if (Station->bRequiresOperator && ((Station->GetWorker() && Station->GetWorker() != Pawn) ||
			(!Station->GetProduction()->CraftingQueue.IsEmpty() && !Station->GetProduction()->CanContinue(Pawn))))
			return EAOCraftingRecipeBlockReason::Unavailable;
		TArray<FAOCraftingResolvedItemEntry> Outputs;
		if (!ResolveRecipeOutputs(*RecipeRow, Outputs)) return EAOCraftingRecipeBlockReason::InvalidRecipe;
		if (!Station->GetProduction()->HasOutputSpace(Outputs, 1, true)) return EAOCraftingRecipeBlockReason::OutputFull;
	}
	return EAOCraftingRecipeBlockReason::None;
}

const UAOInventoryItemDefinition* UAOCraftingComponent::FindItemDefinitionByItemId(int32 ItemId) const
{
	const FAOItemCatalogRow* ItemCatalogRow = UAOGameData::Get().FindItemCatalogRowById(ItemId);
	if (ItemCatalogRow == nullptr || ItemCatalogRow->ItemDefinitionClass == nullptr)
	{
		return nullptr;
	}

	return ItemCatalogRow->ItemDefinitionClass->GetDefaultObject<UAOInventoryItemDefinition>();
}

UAOInventoryItemDefinition* UAOCraftingComponent::ResolvePrimaryOutputDefinition(const FAOCraftingRecipeRow* RecipeRow) const
{
	if (RecipeRow == nullptr)
	{
		return nullptr;
	}

	for (const FAOCraftingItemCount& OutputEntry : RecipeRow->OutputEntries)
	{
		if (const UAOInventoryItemDefinition* ItemDefinition = FindItemDefinitionByItemId(OutputEntry.ItemId))
		{
			return const_cast<UAOInventoryItemDefinition*>(ItemDefinition);
		}
	}

	return nullptr;
}

UAOInventoryItemDefinition* UAOCraftingComponent::ResolvePrimaryOutputDefinition(
	const TArray<FAOCraftingResolvedItemEntry>& OutputEntries) const
{
	for (const FAOCraftingResolvedItemEntry& OutputEntry : OutputEntries)
	{
		if (OutputEntry.ItemDefinitionClass != nullptr)
		{
			return OutputEntry.ItemDefinitionClass->GetDefaultObject<UAOInventoryItemDefinition>();
		}
	}

	return nullptr;
}

bool UAOCraftingComponent::FindRecipeRow(FName RecipeRowName, const FAOCraftingRecipeRow*& OutRecipeRow) const
{
	// 切换设施或首次打开列表时，详情面板可能暂时没有选中项。清掉旧结果，等选中后再查表。
	OutRecipeRow = nullptr;
	if (RecipeRowName.IsNone())
	{
		return false;
	}

	// 只查当前来源的制造表。表结构不匹配或找不到该行时，调用方拿到空结果。
	const UDataTable* CraftingRecipeDataTable = GetOwnerCraftingRecipeTable();
	if (CraftingRecipeDataTable == nullptr || CraftingRecipeDataTable->GetRowStruct() != FAOCraftingRecipeRow::StaticStruct())
	{
		return false;
	}

	OutRecipeRow = CraftingRecipeDataTable->FindRow<FAOCraftingRecipeRow>(RecipeRowName, TEXT("UAOCraftingComponent::FindRecipeRow"));
	return OutRecipeRow != nullptr;
}

bool UAOCraftingComponent::HasOutputSpace(const TArray<FAOCraftingResolvedItemEntry>& Outputs, int32 Count, bool bIncludePending) const
{
	// 设施复用库存的整批预检，绝不把预留数量写成第二份存货。随身制造保留落地规则。
	const auto* Station = Cast<AAOWorkbench>(GetOwner());
	if (!Station) return true;
	UAOInventoryComponent* Destination = Station->GetOutputInventory();
	if (!Destination || Station->IsRemovalInProgress() || Count <= 0) return false;
	FAOInventoryReceiveBatch Batch;
	auto Append = [&Batch](const TArray<FAOCraftingResolvedItemEntry>& Items, int32 Times)
	{
		for (const auto& Item : Items)
		{
			const int64 Units = int64(Item.Count) * Times;
			if (Units <= 0 || Units > MAX_int32) return false;
			auto& Entry = Batch.DefinitionEntries.AddDefaulted_GetRef();
			Entry.ItemDefinitionClass = Item.ItemDefinitionClass;
			Entry.Count = static_cast<int32>(Units);
		}
		return !Items.IsEmpty();
	};
	if (bIncludePending)
	{
		for (const auto& Order : CraftingQueue)
			if (!Append(Order.OutputEntries, Order.RemainingCraftCount)) return false;
	}
	return Append(Outputs, Count) && Destination->CanFullyAcceptInventoryBatch(Batch);
}

bool UAOCraftingComponent::CanContinue(const APawn* Pawn) const
{
	// 已有订单不再检查材料。接手时只认当前台的原始配方和新操作者本人的知识。
	const auto* Station = Cast<AAOWorkbench>(GetOwner());
	if (!IsValid(Pawn) || !Station || CraftingQueue.IsEmpty()) return false;
	const auto& Head = CraftingQueue[0];
	const auto* Craft = Pawn->FindComponentByClass<UAOCraftingComponent>();
	const auto* Row = Head.SourceRecipeTable && Head.SourceRecipeTable == Station->RecipeTable
		? Head.SourceRecipeTable->FindRow<FAOCraftingRecipeRow>(Head.RecipeRowName, TEXT("Resume station")) : nullptr;
	return Craft && Row && Craft->KnowsRecipe(*Row);
}

void UAOCraftingComponent::PauseProduction()
{
	// 移动、攻击或主动停工时按服务端时钟冻结进度，先停计时再通知。单独关菜单不会暂停。
	if (!HasAuthority() || CraftingQueue.IsEmpty()) return;
	auto& Head = CraftingQueue[0];
	if (Head.State != EAOCraftingQueueEntryState::Active) return;
	const float Duration = FMath::Max(Head.ResolvedDurationSeconds, AOCraftingComponentPrivate::MinimumCraftDurationSeconds);
	Head.SavedProgress = FMath::Clamp((GetWorld()->GetTimeSeconds() - Head.StartServerWorldTimeSeconds) / Duration, 0.f, 1.f);
	GetWorld()->GetTimerManager().ClearTimer(ActiveCraftingTimerHandle);
	Head.State = EAOCraftingQueueEntryState::Paused;
	NotifyCraftingObservationChanged();
}

void UAOCraftingComponent::RefreshActiveCraftingTimer()
{
	// 只有服务端推进订单。追加订单或收到库存通知时，不重置已经开始的计时。
	if (!HasAuthority() || (!CraftingQueue.IsEmpty() && CraftingQueue[0].State == EAOCraftingQueueEntryState::Active)) return;

	// 设施操作位只属于队首，暂停时不能越过它启动下一项。无人值守的自动设施只检查空间。
	auto* Station = Cast<AAOWorkbench>(GetOwner());
	if (CraftingQueue.IsEmpty())
	{
		if (Station) Station->StopWork();
		return;
	}
	auto& Head = CraftingQueue[0];
	if (Station)
	{
		if (Station->IsRemovalInProgress() || Station->IsActorBeingDestroyed()) return;
		if (!HasOutputSpace(Head.OutputEntries, 1, false))
		{
			Head.State = EAOCraftingQueueEntryState::OutputFull;
			NotifyCraftingObservationChanged();
			return;
		}
		if (Station->bRequiresOperator)
		{
			APawn* Worker = Station->GetWorker();
			if (!Station->CanOperate(Worker) || !CanContinue(Worker))
			{
				Head.State = EAOCraftingQueueEntryState::Paused;
				Station->StopWork();
				NotifyCraftingObservationChanged();
				return;
			}
			// 换人时只按新操作者的速度折算未完成的部分，已经产生的工作量不变。
			const auto* Row = Head.SourceRecipeTable->FindRow<FAOCraftingRecipeRow>(Head.RecipeRowName, TEXT("Station speed"));
			Head.ResolvedDurationSeconds = Worker->FindComponentByClass<UAOCraftingComponent>()->ResolveCraftingDurationSeconds(*Row);
		}
	}
	const float Duration = FMath::Max(Head.ResolvedDurationSeconds, AOCraftingComponentPrivate::MinimumCraftDurationSeconds);
	Head.State = EAOCraftingQueueEntryState::Active;
	Head.StartServerWorldTimeSeconds = GetWorld()->GetTimeSeconds() - Duration * Head.SavedProgress;
	Head.ExpectedFinishServerWorldTimeSeconds = Head.StartServerWorldTimeSeconds + Duration;
	// 若上次已完成但没能入库，下一次只需重试交付；零延时在 UE 会清除计时器。
	GetWorld()->GetTimerManager().SetTimer(ActiveCraftingTimerHandle, this, &ThisClass::HandleActiveCraftingFinished,
		FMath::Max(AOCraftingComponentPrivate::MinimumCraftDurationSeconds, Duration * (1.f - Head.SavedProgress)), false);
	NotifyCraftingObservationChanged();
}

void UAOCraftingComponent::HandleActiveCraftingFinished()
{
	// 先复查操作者，再提交当前一批。库存变更的同步通知不能提前启动第二次交付。
	if (!HasAuthority() || bCommitting || CraftingQueue.IsEmpty() || CraftingQueue[0].State != EAOCraftingQueueEntryState::Active) return;
	auto* Station = Cast<AAOWorkbench>(GetOwner());
	if (Station && Station->bRequiresOperator && !Station->CanOperate(Station->GetWorker()))
	{
		Station->StopWork();
		return;
	}
	TGuardValue<bool> Commit(bCommitting, true);
	auto& Head = CraftingQueue[0];
	FAOInventoryReceiveBatch Batch;
	const bool bBuilt = BuildOutputReceiveBatch(Head.OutputEntries, Batch);
	const bool bDelivered = Station
		? bBuilt && HasOutputSpace(Head.OutputEntries, 1, false) && Station->GetOutputInventory()->TryAddInventoryBatch(Batch)
		: (bBuilt && UAOInventoryStatics::TryAddInventoryBatchToActor(GetOwner(), Batch)) || DropCraftingOutputsToWorld(Head.OutputEntries);
	if (!bDelivered)
	{
		if (Station)
		{
			// 不丢到地上，也不重复加工。取走成品后由库存通知唤醒队首。
			Head.SavedProgress = 1.f;
			Head.State = EAOCraftingQueueEntryState::OutputFull;
			NotifyCraftingObservationChanged();
		}
		else
		{
			GetWorld()->GetTimerManager().SetTimer(ActiveCraftingTimerHandle, this, &ThisClass::HandleActiveCraftingFinished,
				AOCraftingComponentPrivate::FailedDeliveryRetryDelaySeconds, false);
		}
		return;
	}
	if (--Head.RemainingCraftCount == 0) CraftingQueue.RemoveAt(0);
	else
	{
		Head.SavedProgress = 0.f;
		Head.State = EAOCraftingQueueEntryState::Queued;
	}
	RefreshActiveCraftingTimer();
	if (CraftingQueue.IsEmpty()) NotifyCraftingObservationChanged();
}

void UAOCraftingComponent::NotifyCraftingObservationChanged()
{
	// 本地界面一直观察角色组件。仅把变化通知送到正在看这座设施的玩家，不复制第二份队列。
	OnCraftingObservationChanged.Broadcast();
	if (auto* Station = Cast<AAOWorkbench>(GetOwner()); Station && GetWorld())
	{
		for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		{
			const auto* PC = It->Get();
			const APawn* Pawn = PC && PC->IsLocalController() ? PC->GetPawn() : nullptr;
			auto* Craft = Pawn ? Pawn->FindComponentByClass<UAOCraftingComponent>() : nullptr;
			if (Craft && Craft->GetCurrentWorkbench() == Station) Craft->OnCraftingObservationChanged.Broadcast();
		}
	}
}

void UAOCraftingComponent::UpdateLastCraftRequestResult(const FAOCraftingRequestResult& RequestResult)
{
	LastCraftRequestResult = RequestResult;
	NotifyCraftingObservationChanged();
}

float UAOCraftingComponent::ResolveCraftingDurationSeconds(const FAOCraftingRecipeRow& RecipeRow) const
{
	const float TotalCraftingSpeedBonus = ResolveTotalCraftingSpeedBonus();
	const float DurationScale = FMath::Max(0.1f, 1.0f + TotalCraftingSpeedBonus);
	return FMath::Max(AOCraftingComponentPrivate::MinimumCraftDurationSeconds, RecipeRow.BaseCraftDurationSeconds / DurationScale);
}

float UAOCraftingComponent::ResolveTotalCraftingSpeedBonus() const
{
	if (const UAOCombatAttributeSet* CombatAttributeSet = ResolveCombatAttributeSet())
	{
		return CombatAttributeSet->GetCraftingSpeedBonus();
	}

	return 0.0f;
}

bool UAOCraftingComponent::DropCraftingOutputsToWorld(const TArray<FAOCraftingResolvedItemEntry>& OutputEntries) const
{
	AActor* OwnerActor = GetOwner();
	UWorld* World = GetWorld();
	if (OwnerActor == nullptr || World == nullptr || DroppedItemActorClass == nullptr)
	{
		return false;
	}

	FInventoryPickUp DroppedInventory;
	for (const FAOCraftingResolvedItemEntry& OutputEntry : OutputEntries)
	{
		if (OutputEntry.Count <= 0 || OutputEntry.ItemDefinitionClass == nullptr)
		{
			continue;
		}

		FPickUpTemplate& PickUpTemplate = DroppedInventory.Templates.AddDefaulted_GetRef();
		PickUpTemplate.StackCount = OutputEntry.Count;
		PickUpTemplate.ItemDef = OutputEntry.ItemDefinitionClass;
	}

	if (DroppedInventory.Templates.IsEmpty())
	{
		return false;
	}

	const FVector SpawnLocation = OwnerActor->GetActorLocation() + OwnerActor->GetActorForwardVector() * 60.0f;
	const FTransform SpawnTransform(OwnerActor->GetActorRotation(), SpawnLocation);
	AAOItem* DroppedItemActor = World->SpawnActorDeferred<AAOItem>(DroppedItemActorClass, SpawnTransform, OwnerActor);
	if (DroppedItemActor == nullptr)
	{
		return false;
	}

	DroppedItemActor->SetStaticInventory(DroppedInventory);
	DroppedItemActor->SetInteractionText(NSLOCTEXT("AOCrafting", "DroppedCraftResultInteractionText", "拾取"));
	DroppedItemActor->SetLifeSpan(DroppedCraftItemLifeSeconds);
	DroppedItemActor->FinishSpawning(SpawnTransform);
	return true;
}

void UAOCraftingComponent::SetAIWorkbench(AAOWorkbench* Station)
{
	// 只有服务端的非玩家角色需要行为目标。实际取物或下单时仍要复查可达性。
	const APawn* Pawn = Cast<APawn>(GetOwner());
	if (HasAuthority() && Pawn && !Pawn->IsPlayerControlled() && (!Station || Station->CanUse(Pawn)))
		AIWorkbench = Station;
}

AAOWorkbench* UAOCraftingComponent::GetCurrentWorkbench() const
{
	// 设施组件自身不再查找其他订单来源。玩家用正式会话，AI 只保留弱目标引用。
	const APawn* Pawn = Cast<APawn>(GetOwner());
	const AController* Controller = Pawn ? Pawn->GetController() : nullptr;
	if (!Controller) return nullptr;
	const auto* Session = Controller->FindComponentByClass<UAOInteractionSessionComponent>();
	if (Session) return Cast<AAOWorkbench>(Session->GetCurrentInteractableActor());
	// AI 离开设施后恢复随身配方，不能因旧目标仍在世界里就一直阻断随身制造。
	return AIWorkbench.IsValid() && AIWorkbench->CanUse(Pawn) ? AIWorkbench.Get() : nullptr;
}

const UDataTable* UAOCraftingComponent::GetOwnerCraftingRecipeTable() const
{
	// 先确认角色仍存在。设施会话尚未关闭时只接受该设施的表，失去可达性后立即停止接单。
	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	if (OwnerPawn == nullptr)
	{
		return nullptr;
	}

	if (const AAOWorkbench* Bench = GetCurrentWorkbench())
	{
		return Bench->CanUse(OwnerPawn) ? Bench->RecipeTable.Get() : nullptr;
	}
	// 没有设施时才回到角色的随身表，装配未完成时暂时没有配方。
	const UAOExtPawnComponent* ExtPawnComponent = UAOExtPawnComponent::FindAOExtPawnComponent(OwnerPawn);
	if (ExtPawnComponent == nullptr)
	{
		return nullptr;
	}

	const UAOPawnData* PawnData = ExtPawnComponent->GetPawnData<UAOPawnData>();
	return PawnData != nullptr ? PawnData->GetCraftingRecipeDataTable() : nullptr;
}

const UAOCombatAttributeSet* UAOCraftingComponent::ResolveCombatAttributeSet() const
{
	// 设施没有角色属性。只有角色才沿扩展组件取战斗属性，未就绪时返回空。
	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	if (OwnerPawn == nullptr)
	{
		return nullptr;
	}

	const UAOExtPawnComponent* ExtPawnComponent = UAOExtPawnComponent::FindAOExtPawnComponent(OwnerPawn);
	if (ExtPawnComponent == nullptr)
	{
		return nullptr;
	}

	const UAOAbilitySystem* AbilitySystemComponent = ExtPawnComponent->GetAOAbilitySystemComponent();
	return AbilitySystemComponent != nullptr
		? Cast<UAOCombatAttributeSet>(AbilitySystemComponent->GetAttributeSet(UAOCombatAttributeSet::StaticClass()))
		: nullptr;
}

const UAOHealthAttributeSet* UAOCraftingComponent::ResolveHealthAttributeSet() const
{
	// 仅角色通过扩展组件查找生命属性，设施不订阅操作者的死亡事件。
	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	if (OwnerPawn == nullptr)
	{
		return nullptr;
	}

	const UAOExtPawnComponent* ExtPawnComponent = UAOExtPawnComponent::FindAOExtPawnComponent(OwnerPawn);
	if (ExtPawnComponent == nullptr)
	{
		return nullptr;
	}

	const UAOAbilitySystem* AbilitySystemComponent = ExtPawnComponent->GetAOAbilitySystemComponent();
	return AbilitySystemComponent != nullptr
		? Cast<UAOHealthAttributeSet>(AbilitySystemComponent->GetAttributeSet(UAOHealthAttributeSet::StaticClass()))
		: nullptr;
}

void UAOCraftingComponent::TryBindOwnerOutOfHealthDelegate()
{
	const UAOHealthAttributeSet* HealthAttributeSet = ResolveHealthAttributeSet();
	if (HealthAttributeSet == nullptr)
	{
		return;
	}

	if (BoundHealthAttributeSet.Get() == HealthAttributeSet)
	{
		return;
	}

	if (BoundHealthAttributeSet.IsValid())
	{
		const_cast<UAOHealthAttributeSet*>(BoundHealthAttributeSet.Get())->OnOutOfHealth.RemoveAll(this);
		BoundHealthAttributeSet.Reset();
	}

	BoundHealthAttributeSet = HealthAttributeSet;
	const_cast<UAOHealthAttributeSet*>(HealthAttributeSet)->OnOutOfHealth.AddUObject(this, &ThisClass::HandleOwnerOutOfHealth);
}

void UAOCraftingComponent::HandleOwnerOutOfHealth(
	AActor* EffectInstigator,
	AActor* EffectCauser,
	const FGameplayEffectSpec* EffectSpec,
	float EffectMagnitude,
	float OldValue,
	float NewValue)
{
	(void)EffectInstigator;
	(void)EffectCauser;
	(void)EffectSpec;
	(void)EffectMagnitude;
	(void)OldValue;
	(void)NewValue;

	HandleOwnerRuntimeInterrupted();
}

void UAOCraftingComponent::CollectOwnerInventoryComponentsInRegistrationOrder(TArray<UAOInventoryComponent*>& OutInventoryComponents) const
{
	OutInventoryComponents.Reset();

	const AActor* OwnerActor = GetOwner();
	if (OwnerActor == nullptr)
	{
		return;
	}

	// 设施制造绝不把成品、玩家背包或周围其他容器计为原料。
	if (const auto* Station = GetCurrentWorkbench(); Station && Station->GetInputInventory())
	{
		OutInventoryComponents.Add(Station->GetInputInventory());
		return;
	}
	const TArray<UActorComponent*> InventoryComponents = OwnerActor->GetComponentsByInterface(UInventoryInterface::StaticClass());
	for (UActorComponent* ActorComponent : InventoryComponents)
	{
		TScriptInterface<IInventoryInterface> InventoryInterface(ActorComponent);
		if (!InventoryInterface)
		{
			continue;
		}

		if (UAOInventoryComponent* InventoryComponent = InventoryInterface->GetInventoryComponent())
		{
			OutInventoryComponents.Add(InventoryComponent);
		}
	}
}

void UAOCraftingComponent::BindObservedInventorySources()
{
	UnbindObservedInventorySources();

	TArray<UAOInventoryComponent*> InventoryComponents;
	CollectOwnerInventoryComponentsInRegistrationOrder(InventoryComponents);
	for (UAOInventoryComponent* InventoryComponent : InventoryComponents)
	{
		if (InventoryComponent == nullptr)
		{
			continue;
		}

		InventoryComponent->OnInventoryObservedChanged.AddUObject(this, &ThisClass::HandleObservedInventoryChanged);
		ObservedInventoryComponents.Add(InventoryComponent);
	}
}

void UAOCraftingComponent::UnbindObservedInventorySources()
{
	for (const TWeakObjectPtr<UAOInventoryComponent>& InventoryComponent : ObservedInventoryComponents)
	{
		if (InventoryComponent.IsValid())
		{
			InventoryComponent->OnInventoryObservedChanged.RemoveAll(this);
		}
	}

	ObservedInventoryComponents.Reset();
}

void UAOCraftingComponent::HandleObservedInventoryChanged()
{
	// 成品被取走后立即复查整批空间，正在交付时忽略同步回调，待剩余次数更新再通知。
	if (bCommitting) return;
	if (HasAuthority() && !CraftingQueue.IsEmpty() && CraftingQueue[0].State == EAOCraftingQueueEntryState::OutputFull)
		RefreshActiveCraftingTimer();
	else
		NotifyCraftingObservationChanged();
}
