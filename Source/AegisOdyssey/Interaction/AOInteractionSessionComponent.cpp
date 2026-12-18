// Fill out your copyright notice in the Description page of Project Settings.

#include "AOInteractionSessionComponent.h"
#include "AegisOdyssey/Crafting/AOWorkbench.h"
#include "AegisOdyssey/Interaction/AOInteractionComponent.h"
#include "AegisOdyssey/Interaction/InteractionOption.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"

#include "AegisOdyssey/Inventory/AOInventoryComponent.h"
#include "AegisOdyssey/Interaction/Session/AOInteractionSessionModel.h"
#include "Net/UnrealNetwork.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AOInteractionSessionComponent)

UAOInteractionSessionComponent::UAOInteractionSessionComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetIsReplicatedByDefault(true);
	PrimaryComponentTick.bCanEverTick = true;
}

void UAOInteractionSessionComponent::BeginPlay()
{
	Super::BeginPlay();
}

void UAOInteractionSessionComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (CurrentSessionModel && CurrentSessionModel->GetClass() == UAOInteractionSessionModel::StaticClass() && GetOwner()->HasAuthority())
	{
		const AAOWorkbench* Bench = Cast<AAOWorkbench>(GetCurrentInteractableActor());
		const APlayerController* Controller = Cast<APlayerController>(GetOwner());
		if (!IsValid(Bench) || !Controller || !Bench->CanUse(Controller->GetPawn()))
		{
			CloseCurrentSession();
		}
	}
	FlushPendingCurrentInteractableMutationsIfReady();
}

bool UAOInteractionSessionComponent::OpenContainerFor(const APawn* Viewer, UAOInventoryComponent* Inventory,
	const FInteractionOption& Option)
{
	// 只接受同一世界内的服务端请求。库存所属对象就是观察目标，不能另外传一个不匹配的目标。
	const auto* Player = IsValid(Viewer) ? Cast<APlayerController>(Viewer->GetController()) : nullptr;
	AActor* Target = IsValid(Inventory) ? Inventory->GetOwner() : nullptr;
	if (!Player || !Player->HasAuthority() || !IsValid(Target) || !Target->HasAuthority() ||
		Target->IsActorBeingDestroyed() || Target->GetWorld() != Viewer->GetWorld()) return false;

	// 查看者的会话组件持有面板和观察模型。先确定面板可用，避免加载失败时提前关闭原会话。
	auto* Session = Player->FindComponentByClass<UAOInteractionSessionComponent>();
	if (!Session) return false;
	UClass* Panel = Option.InteractionWidgetClass.LoadSynchronous();
	if (!Panel) return false;
	auto* Model = NewObject<UAOContainerInteractionSessionModel>(Session);
	Model->InitializeContainerSession(Target, Inventory);
	Model->SetSessionWidgetClass(Panel);
	Session->StartSession(Model);
	return true;
}

void UAOInteractionSessionComponent::OpenWorkbench(AAOWorkbench* Workbench)
{
	const APlayerController* Controller = Cast<APlayerController>(GetOwner());
	// 这里只建立浏览会话，菜单缺失时不阻塞 AI 的生产能力，关菜单也不终止工作。
	if (!Controller || !Controller->HasAuthority() || !IsValid(Workbench) || !Workbench->MenuClass ||
		!Workbench->CanUse(Controller->GetPawn()) || GetCurrentInteractableActor() == Workbench)
	{
		return;
	}
	auto* Session = NewObject<UAOInteractionSessionModel>(this);
	Session->SetInteractableActor(Workbench);
	Session->SetSessionWidgetClass(Workbench->MenuClass);
	StartSession(Session);
}

bool UAOInteractionSessionComponent::CanAccessInventory(const UAOInventoryComponent* Inventory) const
{
	// 目标和库存必须同时属于当前会话。失去控制、切换对象或目标销毁后，旧菜单不能操作原库存。
	const auto* Controller = Cast<APlayerController>(GetOwner());
	const APawn* Viewer = Controller ? Controller->GetPawn() : nullptr;
	const AActor* Target = GetCurrentInteractableActor();
	if (!IsValid(Viewer) || !IsValid(Target) || Target->IsActorBeingDestroyed() ||
		!IsValid(Inventory) || Inventory->GetOwner() != Target) return false;

	// 外部容器可能是另一个角色，所见背包、装备等由会话登记。设施的浏览会话另由设施判断距离和使用资格。
	if (const auto* Container = GetCurrentContainerSessionModel())
	{
		return Container->IsObservedTargetInventoryComponent(Inventory) && UAOInteractionComponent::IsWithinReach(*Viewer, *Target);
	}
	const auto* Station = Cast<AAOWorkbench>(Target);
	return Station && (Inventory == Station->GetInputInventory() || Inventory == Station->GetOutputInventory()) &&
		Station->CanUse(Viewer);
}

void UAOInteractionSessionComponent::ServerDropInventoryItems_Implementation(UAOInventoryComponent* Source,
	const TArray<FAOInventoryDropSlot>& Slots)
{
	// 不接收客户端指定的操作者或落点。来源库存沿用与本人库存相同的授权、预留、生成和整批提交。
	const auto* Controller = Cast<APlayerController>(GetOwner());
	if (Controller && Controller->HasAuthority() && IsValid(Source))
		Source->DropItemsOnAuthority(Controller->GetPawn(), Slots);
}

void UAOInteractionSessionComponent::GetLifetimeReplicatedProps(TArray<class FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME_CONDITION(ThisClass, ReplicatedSessionState, COND_OwnerOnly);
}

void UAOInteractionSessionComponent::StartSession(UAOInteractionSessionModel* NewSessionModel)
{
	if (CurrentSessionModel == NewSessionModel)
	{
		return;
	}

	ResetCurrentSessionModel();
	CurrentSessionModel = NewSessionModel;

	if (CurrentSessionModel)
	{
		CurrentSessionModel->ActivateSession(this);
	}

	// 会话一建立就沿用现有容器交互的成熟权限链，
	// 先把当前可交互对象的 owner 收到会话拥有者名下，避免 target-side 变更再临时掉回旧 RPC。
	if (GetOwner() && GetOwner()->HasAuthority() && CurrentSessionModel != nullptr)
	{
		RequestAcquireCurrentInteractableOwner();
	}

	UpdateReplicatedStateFromCurrentSession();
	ForceSessionReplicationUpdate();
	OnCurrentSessionChanged.Broadcast(CurrentSessionModel);
}

void UAOInteractionSessionComponent::CloseCurrentSession()
{
	ResetCurrentSessionModel();
	UpdateReplicatedStateFromCurrentSession();
	ForceSessionReplicationUpdate();
	OnCurrentSessionChanged.Broadcast(CurrentSessionModel);
}

void UAOInteractionSessionComponent::CloseSessionsForActor(AActor* Target)
{
	// 目标进入销毁流程时，只有服务器能撤销会话。先收集弱引用，避免关闭回调影响控制器遍历。
	if (!Target || !Target->HasAuthority() || !Target->GetWorld()) return;
	TArray<TWeakObjectPtr<UAOInteractionSessionComponent>, TInlineAllocator<2>> Sessions;
	for (auto It = Target->GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		auto* Session = PC ? PC->FindComponentByClass<UAOInteractionSessionComponent>() : nullptr;
		if (Session && Session->GetCurrentInteractableActor() == Target)
		{
			Sessions.Add(Session);
		}
	}
	// 前一个回调可能切换了其他人的对象。只结束仍指向原目标的会话，复用正常关闭流程清空待处理请求。
	for (const auto& Session : Sessions)
	{
		if (Session.IsValid() && Session->GetCurrentInteractableActor() == Target)
		{
			Session->CloseCurrentSession();
		}
	}
}

void UAOInteractionSessionComponent::RequestCloseCurrentSession()
{
	if (GetOwner() && GetOwner()->HasAuthority())
	{
		CloseCurrentSession();
		return;
	}

	Server_RequestCloseCurrentSession();
}

void UAOInteractionSessionComponent::RequestAcquireCurrentInteractableOwner()
{
	if (GetOwner() && GetOwner()->HasAuthority())
	{
		SetCurrentInteractableOwner(Cast<AActor>(GetOwner()));
		return;
	}

	Server_RequestAcquireCurrentInteractableOwner();
}

void UAOInteractionSessionComponent::RequestReleaseCurrentInteractableOwner()
{
	if (GetOwner() && GetOwner()->HasAuthority())
	{
		if (AActor* Interactable = GetCurrentInteractableActor())
		{
			if (Interactable->GetOwner() == GetOwner())
			{
				SetCurrentInteractableOwner(nullptr);
			}
		}

		return;
	}

	Server_RequestReleaseCurrentInteractableOwner();
}

bool UAOInteractionSessionComponent::HasCurrentInteractableMutationAuthority() const
{
	if (GetOwner() && GetOwner()->HasAuthority())
	{
		return true;
	}

	const AActor* Interactable = GetCurrentInteractableActor();
	const AActor* SessionOwnerActor = Cast<AActor>(GetOwner());
	if (Interactable == nullptr || SessionOwnerActor == nullptr)
	{
		return false;
	}

	return Interactable->GetOwner() == SessionOwnerActor;
}

bool UAOInteractionSessionComponent::SubmitCurrentInteractableMutation(FAOInteractableMutationRequest&& MutationRequest)
{
	if (!MutationRequest.IsValid())
	{
		return false;
	}

	auto TryExecuteMutation = [&MutationRequest]() -> bool
	{
		if (!MutationRequest.CanExecute())
		{
			return false;
		}

		MutationRequest.Execute();
		return true;
	};

	if (!HasActiveSession() || !GetCurrentInteractableActor())
	{
		return TryExecuteMutation();
	}

	if (GetOwner() && GetOwner()->HasAuthority())
	{
		RequestAcquireCurrentInteractableOwner();
		return TryExecuteMutation();
	}

	if (HasCurrentInteractableMutationAuthority())
	{
		return TryExecuteMutation();
	}

	PendingCurrentInteractableMutations.Add(MoveTemp(MutationRequest));
	RequestAcquireCurrentInteractableOwner();
	return false;
}

bool UAOInteractionSessionComponent::ExecuteOrQueueCurrentInteractableMutation(TFunction<void()>&& MutationAction)
{
	return SubmitCurrentInteractableMutation(
		FAOInteractableMutationRequest(NAME_None, MoveTemp(MutationAction)));
}

bool UAOInteractionSessionComponent::ExecuteCurrentContainerMutationRequest(
	const FAOContainerSessionMutationRequest& MutationRequest)
{
	UAOContainerInteractionSessionModel* ContainerSessionModel = GetCurrentContainerSessionModel();
	if (ContainerSessionModel == nullptr)
	{
		return false;
	}

	if (!HasActiveSession() || !GetCurrentInteractableActor())
	{
		return ContainerSessionModel->ExecuteMutationRequestOnAuthority(MutationRequest);
	}

	if (GetOwner() && GetOwner()->HasAuthority())
	{
		RequestAcquireCurrentInteractableOwner();
		return ContainerSessionModel->ExecuteMutationRequestOnAuthority(MutationRequest);
	}

	if (HasCurrentInteractableMutationAuthority())
	{
		Server_ExecuteCurrentContainerMutationRequest(MutationRequest);
		return true;
	}

	FAOContainerSessionMutationRequest DeferredRequest = MutationRequest;
	return SubmitCurrentInteractableMutation(
		FAOInteractableMutationRequest(
			TEXT("ExecuteCurrentContainerMutationRequest"),
			[this, DeferredRequest]()
			{
				const UAOContainerInteractionSessionModel* ResolvedSessionModel = GetCurrentContainerSessionModel();
				return ResolvedSessionModel != nullptr && ResolvedSessionModel->CanExecuteMutationRequest(DeferredRequest);
			},
			[this, DeferredRequest]()
			{
				Server_ExecuteCurrentContainerMutationRequest(DeferredRequest);
			}));
}

void UAOInteractionSessionComponent::SyncCurrentSessionToReplication()
{
	UpdateReplicatedStateFromCurrentSession();
	ForceSessionReplicationUpdate();
}

bool UAOInteractionSessionComponent::HasActiveSession() const
{
	return CurrentSessionModel != nullptr;
}

AActor* UAOInteractionSessionComponent::GetCurrentInteractableActor() const
{
	return CurrentSessionModel ? CurrentSessionModel->GetInteractableActor() : nullptr;
}

UAOContainerInteractionSessionModel* UAOInteractionSessionComponent::GetCurrentContainerSessionModel() const
{
	return GetCurrentSessionModelAs<UAOContainerInteractionSessionModel>();
}

void UAOInteractionSessionComponent::OnRep_ReplicatedSessionState()
{
	RebuildClientSessionFromReplicatedState();
}

void UAOInteractionSessionComponent::ResetCurrentSessionModel()
{
	if (!CurrentSessionModel)
	{
		return;
	}

	ClearPendingCurrentInteractableMutations();

	// 会话关闭或切换时，把当前交互对象的 owner 归还，
	// 避免旧会话残留 owner 继续影响后续交互权限判断。
	if (GetOwner() && GetOwner()->HasAuthority())
	{
		RequestReleaseCurrentInteractableOwner();
	}

	CurrentSessionModel->DeactivateSession();
	CurrentSessionModel = nullptr;
}

void UAOInteractionSessionComponent::UpdateReplicatedStateFromCurrentSession()
{
	ReplicatedSessionState = FAOReplicatedInteractionSessionState();

	if (CurrentSessionModel)
	{
		ReplicatedSessionState.bHasActiveSession = true;
		ReplicatedSessionState.InteractableActor = CurrentSessionModel->GetInteractableActor();
		ReplicatedSessionState.SessionWidgetClass = CurrentSessionModel->GetSessionWidgetClass();
	}
	if (UAOContainerInteractionSessionModel* ContainerSession = Cast<UAOContainerInteractionSessionModel>(CurrentSessionModel))
	{
		ReplicatedSessionState.ContainerInventory = ContainerSession->GetCurrentContainerInventory();
		ReplicatedSessionState.ContainerSlots = ContainerSession->GetObservedContainerSlots();
	}
}

void UAOInteractionSessionComponent::ForceSessionReplicationUpdate() const
{
	if (const AActor* OwnerActor = Cast<AActor>(GetOwner()))
	{
		const_cast<AActor*>(OwnerActor)->ForceNetUpdate();
	}
}

void UAOInteractionSessionComponent::RebuildClientSessionFromReplicatedState()
{
	if (GetOwner() && GetOwner()->HasAuthority())
	{
		return;
	}

	if (!ReplicatedSessionState.bHasActiveSession)
	{
		if (CurrentSessionModel)
		{
			ResetCurrentSessionModel();
			OnCurrentSessionChanged.Broadcast(CurrentSessionModel);
		}
		return;
	}

	if (Cast<AAOWorkbench>(ReplicatedSessionState.InteractableActor))
	{
		ResetCurrentSessionModel();
		CurrentSessionModel = NewObject<UAOInteractionSessionModel>(this);
		CurrentSessionModel->SetInteractableActor(ReplicatedSessionState.InteractableActor);
		CurrentSessionModel->SetSessionWidgetClass(ReplicatedSessionState.SessionWidgetClass);
		CurrentSessionModel->ActivateSession(this);
		OnCurrentSessionChanged.Broadcast(CurrentSessionModel);
		return;
	}
	if (CurrentSessionModel && !GetCurrentContainerSessionModel())
	{
		ResetCurrentSessionModel();
	}
	UAOContainerInteractionSessionModel* ContainerSession = GetCurrentSessionModelAs<UAOContainerInteractionSessionModel>();
	const bool bCreatedNewSession = (ContainerSession == nullptr);
	AActor* PreviousInteractableActor = ContainerSession != nullptr ? ContainerSession->GetInteractableActor() : nullptr;
	if (!ContainerSession)
	{
		ContainerSession = NewObject<UAOContainerInteractionSessionModel>(this);
		CurrentSessionModel = ContainerSession;
	}

	ContainerSession->SetSessionWidgetClass(ReplicatedSessionState.SessionWidgetClass);
	ContainerSession->InitializeContainerSession(
		ReplicatedSessionState.InteractableActor,
		ReplicatedSessionState.ContainerInventory);

	if (bCreatedNewSession)
	{
		ContainerSession->ActivateSession(this);
	}

	ContainerSession->ApplyObservedSlotsSnapshot(ReplicatedSessionState.ContainerSlots);
	OnCurrentSessionChanged.Broadcast(CurrentSessionModel);

	// 客户端收到正式会话后，立刻补发一次权限申请，
	// 让后续 target-side 交互站回现有“先拿权限、再走旧执行语义”的成熟链上。
	if (bCreatedNewSession || PreviousInteractableActor != ReplicatedSessionState.InteractableActor)
	{
		RequestAcquireCurrentInteractableOwner();
	}

	FlushPendingCurrentInteractableMutationsIfReady();
}

void UAOInteractionSessionComponent::FlushPendingCurrentInteractableMutationsIfReady()
{
	if (PendingCurrentInteractableMutations.IsEmpty())
	{
		return;
	}

	if (!HasActiveSession() || !GetCurrentInteractableActor())
	{
		ClearPendingCurrentInteractableMutations();
		return;
	}

	if (!HasCurrentInteractableMutationAuthority())
	{
		return;
	}

	TArray<FAOInteractableMutationRequest> ReadyMutations = MoveTemp(PendingCurrentInteractableMutations);
	ClearPendingCurrentInteractableMutations();

	for (FAOInteractableMutationRequest& MutationRequest : ReadyMutations)
	{
		if (!MutationRequest.CanExecute())
		{
			continue;
		}

		MutationRequest.Execute();
	}
}

void UAOInteractionSessionComponent::ClearPendingCurrentInteractableMutations()
{
	PendingCurrentInteractableMutations.Reset();
}

void UAOInteractionSessionComponent::SetCurrentInteractableOwner(AActor* NewOwnerActor)
{
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return;
	}

	if (AActor* Interactable = GetCurrentInteractableActor())
	{
		if (Interactable->IsA<AAOWorkbench>()) return;
		if (Interactable->GetOwner() != NewOwnerActor)
		{
			Interactable->SetOwner(NewOwnerActor);
			Interactable->ForceNetUpdate();
		}
	}

	FlushPendingCurrentInteractableMutationsIfReady();
}

void UAOInteractionSessionComponent::Server_RequestAcquireCurrentInteractableOwner_Implementation()
{
	SetCurrentInteractableOwner(Cast<AActor>(GetOwner()));
}

void UAOInteractionSessionComponent::Server_RequestReleaseCurrentInteractableOwner_Implementation()
{
	if (AActor* Interactable = GetCurrentInteractableActor())
	{
		if (Interactable->GetOwner() == GetOwner())
		{
			SetCurrentInteractableOwner(nullptr);
		}
	}
}

void UAOInteractionSessionComponent::Server_RequestCloseCurrentSession_Implementation()
{
	CloseCurrentSession();
}

void UAOInteractionSessionComponent::Server_ExecuteCurrentContainerMutationRequest_Implementation(
	const FAOContainerSessionMutationRequest& MutationRequest)
{
	if (UAOContainerInteractionSessionModel* ContainerSessionModel = GetCurrentContainerSessionModel())
	{
		ContainerSessionModel->ExecuteMutationRequestOnAuthority(MutationRequest);
	}
}
