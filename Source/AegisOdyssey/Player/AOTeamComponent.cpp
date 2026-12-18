#include "AOTeamComponent.h"
#include "AOMapMarkerComponent.h"
#include "AAOAIPlayerBotController.h"
#include "AegisOdyssey/Character/AOAllyWork.h"
#include "AegisOdyssey/Character/AOCharacter.h"
#include "AegisOdyssey/GameModes/AOWorldSettings.h"
#include "AegisOdyssey/Inventory/AOInventoryStatics.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"
#include "StateTree.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AOTeamComponent)

UAOTeamComponent::UAOTeamComponent()
{
	// 队伍随玩家控制器同步，只有安排和执行状态变化才需要更新。
	SetIsReplicatedByDefault(true);
}

void UAOTeamComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	// 保留父类字段，队伍清单只发给发出指令的玩家。
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ThisClass, Members, COND_OwnerOnly);
}

void UAOTeamComponent::BeginPlay()
{
	// 处理先占有和后占有两种启动顺序。客户端等待复制，不能再生成一份队友。
	Super::BeginPlay();
	APlayerController* PC = CastChecked<APlayerController>(GetOwner());
	if (!PC->HasAuthority()) return;
	PC->FindComponentByClass<UAOMapMarkerComponent>()->OnMarkerChanged.AddUObject(this, &ThisClass::MarkerChanged);
	if (PC->GetPawn()) SpawnAllies(nullptr, PC->GetPawn());
	else PC->OnPossessedPawnChanged.AddDynamic(this, &ThisClass::SpawnAllies);
}

void UAOTeamComponent::SpawnAllies(APawn* Previous, APawn* Player)
{
	// 首次有玩家角色后取消等待。关卡可以不配置队员，换人也不重复赠送物品。
	if (!Player) return;
	CastChecked<APlayerController>(GetOwner())->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::SpawnAllies);
	const auto* Settings = Cast<AAOWorldSettings>(GetWorld()->GetWorldSettings());
	if (!Settings) return;
	for (const FAOStartingAlly& Setup : Settings->StartingAllies)
	{
		if (!Setup.PawnClass || !Setup.WorkTree || !Setup.PawnClass.GetDefaultObject()->GetPawnData()) continue;
		// 与 GameMode 一样在首次初始化之前指定这名同伴的能力集。晚到的控制器无法替换已授予的默认玩家能力。
		FActorSpawnParameters Params;
		Params.bDeferConstruction = true;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding;
		const FTransform Transform(Player->GetActorRotation(), Player->GetActorLocation()+Setup.Offset);
		auto* Pawn = GetWorld()->SpawnActor<AAOCharacter>(Setup.PawnClass, Transform, Params);
		if (!Pawn) continue;
		UAOExtPawnComponent::FindAOExtPawnComponent(Pawn)->SetDataPawn(Pawn->GetPawnData());
		Pawn->FinishSpawning(Transform);
		Pawn->SpawnDefaultController();
		if (!Pawn->GetController())
		{
			Pawn->Destroy();
			continue;
		}

		// 角色接管后才有库存和能力。放不下时保持真实库存，队员仍可接受采集等工作。
		FAOInventoryReceiveBatch Batch;
		for (auto Item : Setup.Items)
		{
			if (!Item) continue;
			auto& Entry = Batch.DefinitionEntries.AddDefaulted_GetRef();
			Entry.ItemDefinitionClass = Item;
			Entry.Count = 1;
		}
		if (!Batch.DefinitionEntries.IsEmpty() && !UAOInventoryStatics::TryAddInventoryBatchToActor(Pawn, Batch))
			UE_LOG(LogTemp, Warning, TEXT("Team: %s could not receive starting items"), *GetNameSafe(Pawn));

		AddMember(Pawn, Setup.WorkTree, Setup.DisplayName, true);
	}
}

const FAOTeamMember* UAOTeamComponent::FindMember(int32 Id) const
{
	// 名单最多只需扫到指定入队记录。离队已经抹去该行，旧编号不会再匹配。
	return Members.FindByPredicate([Id](const auto& Entry){ return Entry.Id == Id; });
}

FAOTeamMember* UAOTeamComponent::FindMutableMember(int32 Id)
{
	// 在可写的服务器名单上沿用只读查找规则，不维护第二份编号索引。
	return const_cast<FAOTeamMember*>(FindMember(Id));
}

void UAOTeamComponent::AddMember(AAOCharacter* Pawn, UStateTree* Tree, const FText& Name, bool bSpawnedForPlayer)
{
	// 先建立空队列再注册工作树。广播时菜单已经可以对这次入队派工。
	FAOTeamMember& Ally = Members.AddDefaulted_GetRef();
	Ally.Id = NextMemberId++;
	// Pawn 被 AI 接管后 Owner 指向 AI 控制器，不能用 Owner 推断这个角色由谁生成。
	Ally.bSpawnedForPlayer = bSpawnedForPlayer;
	Ally.DisplayName = Name;
	Ally.Pawn = Pawn;
	NewObject<UAOAllyWork>(Pawn)->Initialize(this, Ally.Id, Tree);
	OnChanged.Broadcast();
}

void UAOTeamComponent::RemoveMember(int32 Id)
{
	// 名单仍在使用且确实撤掉了这行时才通知菜单。
	if (Members.RemoveAll([Id](const auto& Entry){ return Entry.Id == Id; }) && HasBegunPlay())
		OnChanged.Broadcast();
}

void UAOTeamComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	// 离线时停止接收地点事件，清理仍在场的队员。关卡整体退出时由世界统一释放角色。
	if (auto* PC = Cast<APlayerController>(GetOwner()); PC && PC->HasAuthority())
	{
		PC->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::SpawnAllies);
		if (auto* Map = PC->FindComponentByClass<UAOMapMarkerComponent>()) Map->OnMarkerChanged.RemoveAll(this);
		// 先移出名单再通知角色，避免组件销毁时回写正在遍历的数组。
		auto Leaving = MoveTemp(Members);
		if (Reason == EEndPlayReason::Destroyed)
			for (auto& Ally : Leaving)
			{
				if (!IsValid(Ally.Pawn)) continue;
				if (Ally.bSpawnedForPlayer) Ally.Pawn->Destroy();
				else if (auto* Bot = Cast<AAOAIPlayerBotController>(Ally.Pawn->GetController()))
					Bot->ReturnToHostileBehavior();
			}
	}
	Super::EndPlay(Reason);
}

void UAOTeamComponent::ServerAddOrder_Implementation(int32 Member, EAOJob Job, int32 MarkerId, int32 Radius)
{
	// 所有请求按服务器当前队员和标点核对。迟到或超限的操作不会挤掉已有安排。
	FAOMapMarker Point;
	auto* Ally = FindMutableMember(Member);
	if (!Ally || Job > EAOJob::Foraging || LastId == MAX_int32 ||
		Radius < FAOWorkOrder::MinRadius || Radius > FAOWorkOrder::MaxRadius ||
		!GetOwner()->FindComponentByClass<UAOMapMarkerComponent>()->TryGetMarker(MarkerId, Point)) return;
	if (!IsValid(Ally->Pawn) || Ally->Orders.Num() >= FAOTeamMember::Capacity) return;
	auto* Work = Ally->Pawn->FindComponentByClass<UAOAllyWork>();
	if (!Work || Work->Team.Get() != this || Work->Member != Member) return;
	auto& Order = Ally->Orders.AddDefaulted_GetRef();
	Order.Id = ++LastId;
	Order.Job = Job;
	Order.MarkerId = MarkerId;
	Order.Radius = Radius;
	Work->Refresh();
	OnChanged.Broadcast();
}

void UAOTeamComponent::ServerRemoveOrder_Implementation(int32 Member, int32 Id)
{
	// 保持其余项的相对顺序。已被标点删除的旧请求直接忽略。
	auto* Ally = FindMutableMember(Member);
	if (!Ally || !Ally->Orders.RemoveAll([Id](const auto& Order){ return Order.Id == Id; })) return;
	if (IsValid(Ally->Pawn))
		if (auto* Work = Ally->Pawn->FindComponentByClass<UAOAllyWork>()) Work->Refresh();
	OnChanged.Broadcast();
}

void UAOTeamComponent::MarkerChanged(int32 Id)
{
	// 同一地点可能跨队员复用。删除时先批量清理每人所有引用，移动时只复核执行位置。
	FAOMapMarker Point;
	const bool bExists = GetOwner()->FindComponentByClass<UAOMapMarkerComponent>()->TryGetMarker(Id, Point);
	for (auto& Ally : Members)
	{
		if (!bExists) Ally.Orders.RemoveAll([Id](const auto& Order){ return Order.MarkerId == Id; });
		if (IsValid(Ally.Pawn))
			if (auto* Work = Ally.Pawn->FindComponentByClass<UAOAllyWork>()) Work->Refresh();
	}
	if (!bExists) OnChanged.Broadcast();
}

void UAOTeamComponent::Report(int32 Member, int32 Id, EAOJobStatus Status)
{
	// 旧状态树回调不能修改新安排。只发布确有变化的结果。
	auto* Ally = FindMutableMember(Member);
	if (!GetOwner()->HasAuthority() || !Ally) return;
	auto* Order = Ally->Orders.FindByPredicate([Id](const auto& O){ return O.Id == Id; });
	if (!Order || Order->Status == Status) return;
	Order->Status = Status;
	UE_LOG(LogTemp, Log, TEXT("Team %d order %d: %s"), Member, Id, *UEnum::GetValueAsString(Status));
	OnChanged.Broadcast();
}

void UAOTeamComponent::OnRep_Members()
{
	// 客户端收到完整队列再刷新，避免显示半项安排。
	OnChanged.Broadcast();
}
