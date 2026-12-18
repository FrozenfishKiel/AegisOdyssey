// Fill out your copyright notice in the Description page of Project Settings.

#include "AAOAIPlayerBotController.h"
#include "AOTeamComponent.h"
#include "AegisOdyssey/Character/AOAllyWork.h"
#include "AegisOdyssey/Harvest/Core/AOHarvestableComponent.h"
#include "Components/CapsuleComponent.h"
#include "NavigationData.h"
#include "AegisOdyssey/Character/AOCharacter.h"
#include "AegisOdyssey/Character/AOCharacterCombatManagerComponent.h"
#include "AegisOdyssey/Interaction/AOInteractionComponent.h"
#include "AegisOdyssey/Character/Enemies/AI/Decision/AOAIDecisionComponent.h"
#include "AegisOdyssey/AbilitySystem/Attributes/Core/AOHealthAttributeSet.h"
#include "AegisOdyssey/StateTree/AI/Enemies/AOAILogicStateTreeComponentBase.h"
#include "AegisOdyssey/StateTree/CombatStateTree/AOCombatStateTree.h"
#include "AegisOdyssey/StateTree/CombatStateTree/AOCombatLocomotionStateTree.h"
#include "StateTree.h"

#include "AegisOdyssey/Character/AOExtPawnComponent.h"
#include "AegisOdyssey/Character/CombatInterface.h"
#include "AegisOdyssey/Character/Interfaces/AOBotInterface.h"
#include "AegisOdyssey/GameModes/AOGameMode.h"
#include "AegisOdyssey/Player/AOPlayerState.h"
#include "AegisOdyssey/StateTree/AOStateTreeComponentBase.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerState.h"
#include "Net/UnrealNetwork.h"
#include "Perception/AIPerceptionComponent.h"
#include "TimerManager.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AAOAIPlayerBotController)

AAOAIPlayerBotController::AAOAIPlayerBotController(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	bWantsPlayerState = true;
	bStopAILogicOnUnposses = false;
}

void AAOAIPlayerBotController::FindPathForMoveRequest(const FAIMoveRequest& MoveRequest, FPathFindingQuery& Query, FNavPathSharedPtr& OutPath) const
{
	// 先让引擎规划完整路径。只在队员赶往工作目标时修正地面起步段，不改巡逻、接战或特殊导航连接。
	Super::FindPathForMoveRequest(MoveRequest, Query, OutPath);
	const auto* Worker = GetCharacter();
	const auto* Work = Worker ? Worker->FindComponentByClass<UAOAllyWork>() : nullptr;
	if (!Work || !Work->Target.IsValid() || !OutPath || !OutPath->GetNavigationDataUsed()) return;
	auto& Points = OutPath->GetPathPoints();
	if (Points.Num() < 2 || Points[0].CustomNavLinkId.IsValid()) return;

	// 倒下的树仍有物理碰撞，导航面可能看不到它。沿第一段用角色自身的碰撞设置探测，略缩高度避开地板。
	const auto* Capsule = Worker->GetCapsuleComponent();
	const float Radius = Capsule->GetScaledCapsuleRadius();
	const float Height = Capsule->GetScaledCapsuleHalfHeight();
	const auto Shape = FCollisionShape::MakeCapsule(Radius, Height - 2.f);
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(WorkDeparture), false, Worker);
	const FCollisionResponseParams Responses(Capsule->GetCollisionResponseToChannels());
	const auto Channel = Capsule->GetCollisionObjectType();
	const FVector Start = Worker->GetActorLocation();
	const FVector End = Points[1].Location + FVector::UpVector * Height;
	FHitResult Hit;
	if (!GetWorld()->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, Channel, Shape, Params, Responses)) return;
	const auto* Node = Hit.GetActor() ? Hit.GetActor()->FindComponentByClass<UAOHarvestableComponent>() : nullptr;
	if (!Node || !Node->IsDepleted()) return;

	// 从窄到宽试两侧。只接受两段都能走通的落点，找不到时仍由原导航处理，不穿透障碍或传送角色。
	const auto* Nav = OutPath->GetNavigationDataUsed();
	const FVector Forward = (End - Start).GetSafeNormal2D();
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Forward);
	const FVector Along = Points[0].Location + Forward * (Hit.Distance + Radius * 2.f);
	for (float Offset : {3.f, -3.f, 5.f, -5.f, 7.f, -7.f})
	{
		FNavLocation Bend;
		FVector Wall;
		if (!Nav->ProjectPoint(Along + Side * (Radius * Offset), Bend, FVector(Radius, Radius, Height), OutPath->GetFilter(), this)
			|| Nav->Raycast(Points[0].Location, Bend.Location, Wall, OutPath->GetFilter(), this)
			|| Nav->Raycast(Bend.Location, Points[1].Location, Wall, OutPath->GetFilter(), this)) continue;
		const FVector Middle = Bend.Location + FVector::UpVector * Height;
		if (GetWorld()->SweepTestByChannel(Start, Middle, FQuat::Identity, Channel, Shape, Params, Responses)
			|| GetWorld()->SweepTestByChannel(Middle, End, FQuat::Identity, Channel, Shape, Params, Responses)) continue;
		Points.Insert(FNavPathPoint(Bend.Location, Bend.NodeRef), 1);
		UE_LOG(LogTemp, Log, TEXT("Team departure around %s via %s"), *GetNameSafe(Hit.GetActor()), *Bend.Location.ToCompactString());
		break;
	}
}

void AAOAIPlayerBotController::OnPlayerStateChanged()
{
}

void AAOAIPlayerBotController::BroadcastOnPlayerStateChanged()
{
	OnPlayerStateChanged();
	LastSeenPlayerState = PlayerState;
}

void AAOAIPlayerBotController::OnPlayerStateChangedTeam(UObject* TeamAgent, int32 OldTeam, int32 NewTeam)
{
}

void AAOAIPlayerBotController::InitPlayerState()
{
	Super::InitPlayerState();
	BroadcastOnPlayerStateChanged();
}

void AAOAIPlayerBotController::CleanupPlayerState()
{
	Super::CleanupPlayerState();
	BroadcastOnPlayerStateChanged();
}

void AAOAIPlayerBotController::OnRep_PlayerState()
{
	Super::OnRep_PlayerState();
	BroadcastOnPlayerStateChanged();
}

void AAOAIPlayerBotController::OnPossess(APawn* InPawn)
{
	// 父类先交还原角色。新角色接管成功后，上一名角色的死亡计时不能再销毁当前角色或重启控制器。
	Super::OnPossess(InPawn);

	if (!InPawn || GetPawn() != InPawn)
	{
		return;
	}
	GetWorldTimerManager().ClearTimer(DeathHandle_Timer);
	bDeathHandled = false;

	IAOBotInterface* EnemyPawnInterface = Cast<IAOBotInterface>(InPawn);
	if (EnemyPawnInterface == nullptr)
	{
		return;
	}

	if (!bHasPatrolAnchorLocation)
	{
		// 只在第一次接管时记录默认锚点，这样脱战、重生后仍能回到稳定的 Home 区域。
		PatrolAnchorLocation = InPawn->GetActorLocation();
		bHasPatrolAnchorLocation = true;
	}

	// 控制器只提供路径和注视目标。保留角色的转向规则，避免接管时改写步态蓝图使用的朝向设置。
	// 同一角色可能重复收到接管请求。监听只在本次控制期间有效，由交还或销毁回调解除。
	InPawn->OnDestroyed.AddUniqueDynamic(this, &AAOAIPlayerBotController::OnPawnDeath);

	if (AAOPlayerState* SourcePS = GetPlayerState<AAOPlayerState>())
	{
		SourcePS->SetPawnData(EnemyPawnInterface->GetPawnData());
	}

	if (UAOExtPawnComponent* ExtPawnComponent = InPawn->FindComponentByClass<UAOExtPawnComponent>())
	{
		if (!ExtPawnComponent->GetPawnData<UAOPawnData>())
		{
			ExtPawnComponent->SetDataPawn(EnemyPawnInterface->GetPawnData());
			ExtPawnComponent->CheckDefaultInitialization();
		}
	}

	// This StateTree component is added inside SetPawnData() via GameFeature AddComponent,
	// so it misses the earlier PossessedBy-driven restart on the pawn.
	TArray<UActorComponent*> StateTreeComponents;
	InPawn->GetComponents(UAOStateTreeComponentBase::StaticClass(), StateTreeComponents);
	for (UActorComponent* Component : StateTreeComponents)
	{
		UAOStateTreeComponentBase* StateTreeComponent = Cast<UAOStateTreeComponentBase>(Component);
		if (StateTreeComponent != nullptr && StateTreeComponent->GetStateTreeAsset() != nullptr)
		{
			StateTreeComponent->RestartLogic();
		}
	}
}

void AAOAIPlayerBotController::GetLifetimeReplicatedProps(TArray<class FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
}

void AAOAIPlayerBotController::OnPawnDeath(AActor* DestroyedActor)
{
	// 引擎先解除控制再广播销毁。收到通知就解绑，若此时已经接管另一人，不能再处理旧角色的死亡。
	DestroyedActor->OnDestroyed.RemoveDynamic(this, &AAOAIPlayerBotController::OnPawnDeath);
	if (bDeathHandled || (GetPawn() && GetPawn() != DestroyedActor))
	{
		return;
	}

	bDeathHandled = true;
	GetWorldTimerManager().ClearTimer(DeathHandle_Timer);
	HandleBotDeath();
}

void AAOAIPlayerBotController::HandleBotDeath()
{
	if (BotType == EAIBotType::Temporary)
	{
		UE_LOG(LogTemp, Log, TEXT("Temporary AI [%s] died and will be destroyed in %.1f seconds"), *GetName(), DestroyDelay);
		GetWorldTimerManager().SetTimer(DeathHandle_Timer, this, &AAOAIPlayerBotController::DelayedDestroy, DestroyDelay);
	}
	else
	{
		UE_LOG(LogTemp, Log, TEXT("Permanent AI [%s] died and will respawn in %.1f seconds"), *GetName(), RespawnDelay);

		if (GetPawn())
		{
			UnPossess();
		}

		GetWorldTimerManager().SetTimer(DeathHandle_Timer, this, &AAOAIPlayerBotController::ServerRestartController, RespawnDelay);
	}
}

void AAOAIPlayerBotController::DelayedDestroy()
{
	UE_LOG(LogTemp, Log, TEXT("Destroying temporary AI [%s]"), *GetName());

	if (GetPawn())
	{
		GetPawn()->Destroy();
	}

	Destroy();
}

void AAOAIPlayerBotController::DestroyAI()
{
	HandleBotDeath();
}

void AAOAIPlayerBotController::ServerRestartController()
{
	if (GetNetMode() == NM_Client)
	{
		return;
	}

	if (BotType != EAIBotType::Permanent)
	{
		UE_LOG(LogTemp, Warning, TEXT("Temporary AI [%s] cannot respawn"), *GetName());
		return;
	}

	ensure((GetPawn() == nullptr) && IsInState(NAME_Inactive));
	if (IsInState(NAME_Inactive) || IsInState(NAME_Spectating))
	{
		AAOGameMode* const GameMode = GetWorld()->GetAuthGameMode<AAOGameMode>();

		if ((GameMode == nullptr) || !GameMode->ControllerCanRestart(this))
		{
			return;
		}

		if (GetPawn() != nullptr)
		{
			UnPossess();
		}

		ResetIgnoreInputFlags();
		bDeathHandled = false;

		GameMode->RestartPlayer(this);
	}
}

ETeamAttitude::Type AAOAIPlayerBotController::GetTeamAttitudeTowards(const AActor& Other) const
{
	// 工作组件只存在于本次入队期间。按实际指挥者区分玩家、其队员和仍在独立巡逻的敌人。
	const auto* OtherPawn = Cast<APawn>(&Other);
	const auto* OtherController = OtherPawn ? OtherPawn->GetController() : nullptr;
	if (!OtherController || !GetPawn()) return ETeamAttitude::Neutral;
	const auto* Work = GetPawn()->FindComponentByClass<UAOAllyWork>();
	const auto* OtherWork = OtherPawn->FindComponentByClass<UAOAllyWork>();
	const auto* Team = Work ? Work->Team.Get() : nullptr;
	const bool bFriendly = OtherController->IsA<AAOAIPlayerBotController>()
		? Team == (OtherWork ? OtherWork->Team.Get() : nullptr)
		: Team && Team->GetOwner() == OtherController;
	return bFriendly ? ETeamAttitude::Friendly : ETeamAttitude::Hostile;
}

void AAOAIPlayerBotController::RequestTeamChange(UAOTeamComponent* Team, UStateTree* WorkTree, FText DisplayName)
{
	// 这是服务器内部确认后的行为入口。弱引用不会延长队伍或资产的生命，失去控制时撤销等待。
	if (!HasAuthority() || !GetPawn() || (Team && (!IsValid(Team) || Team->GetWorld() != GetWorld() || !IsValid(WorkTree)))) return;
	GetWorldTimerManager().ClearTimer(PendingTeamChange);
	PendingTeamChange = GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this,
		[this, Destination = TWeakObjectPtr<UAOTeamComponent>(Team), Tree = TWeakObjectPtr<UStateTree>(WorkTree), DisplayName]()
	{
		// 避开 StateTree 的 Tick、ExitState 和 GAS 回调栈。复核最新状态，资产缺失不拆现有行为。
		PendingTeamChange.Invalidate();
		auto* ControlledCharacter = Cast<AAOCharacter>(GetPawn());
		if (!IsValid(ControlledCharacter) || ControlledCharacter->IsActorBeingDestroyed() || !ControlledCharacter->GetAbilitySystemComponent() ||
			ControlledCharacter->GetAbilitySystemComponent()->GetNumericAttribute(UAOHealthAttributeSet::GetHealthAttribute()) <= 0) return;
		if (Destination.IsExplicitlyNull())
		{
			ReturnToHostileBehavior();
			return;
		}
		auto* Enemy = ControlledCharacter->FindComponentByClass<UAOAILogicStateTreeComponentBase>();
		if (!Destination.IsValid() || !Destination->HasBegunPlay() || Destination->NextMemberId == MAX_int32 ||
			!Tree.IsValid() || !Tree->IsReadyToRun() || !Enemy || !Enemy->GetStateTreeAsset() ||
			ControlledCharacter->FindComponentByClass<UAOAllyWork>()) return;

		// 同一角色退出旧行为后才交给团队。待命时不运行工作树，也不会重新发放初始装备。
		if (Enemy->IsRunning()) Enemy->StopLogic(TEXT("Recruited"));
		else ClearBehaviorActions(); // 树已自然结束时仍可能收过新刺激，不能沿用待机期间的目标。
		if (!Destination.IsValid() || !IsValid(ControlledCharacter) || GetPawn() != ControlledCharacter ||
			!IsValid(Enemy) || Enemy->IsRunning()) return;
		Destination->AddMember(ControlledCharacter, Tree.Get(), DisplayName, false);
		UpdateTeamAttitude(GetPerceptionComponent());
		UE_LOG(LogTemp, Log, TEXT("[AIChange] %s recruited; enemy=%d"), *ControlledCharacter->GetName(), Enemy->IsRunning());
	}));
}

void AAOAIPlayerBotController::ReturnToHostileBehavior()
{
	// 没有敌人配置的初始队员仍保持原状。工作组件销毁时同步撤销队伍记录，之后才能恢复巡逻。
	APawn* ControlledCharacter = GetPawn();
	auto* Enemy = ControlledCharacter ? ControlledCharacter->FindComponentByClass<UAOAILogicStateTreeComponentBase>() : nullptr;
	auto* Work = ControlledCharacter ? ControlledCharacter->FindComponentByClass<UAOAllyWork>() : nullptr;
	if (!Work || !Enemy || !Enemy->GetStateTreeAsset() || !Enemy->GetStateTreeAsset()->IsReadyToRun()) return;
	Work->DestroyComponent();
	if (!IsValid(ControlledCharacter) || GetPawn() != ControlledCharacter) return;
	UpdateTeamAttitude(GetPerceptionComponent());
	Enemy->StartLogic();
	UE_LOG(LogTemp, Log, TEXT("[AIChange] %s hostile; enemy=%d"), *ControlledCharacter->GetName(), Enemy->IsRunning());
}

void AAOAIPlayerBotController::ClearBehaviorActions()
{
	// 上层任务已自行退出。补收不可由普通走位任务取消的移动、感知结果和控制器目标。
	auto* ControlledCharacter = Cast<AAOCharacter>(GetPawn());
	if (!ControlledCharacter) return;
	StopMovement();
	if (auto* Senses = GetPerceptionComponent()) Senses->ForgetAll();
	if (Implements<UAOEnemyPercepInterface>()) IAOEnemyPercepInterface::Execute_SetSenseResultActor(this, nullptr);
	SetCurrentTarget(nullptr);
	ClearPatrolTargetLocation();
	// 立即拾取已经结算。仍在长按的交互必须在旧控制意图下结束，不能等到新行为里才提交。
	if (auto* Interaction = ControlledCharacter->FindComponentByClass<UAOInteractionComponent>())
		Interaction->CancelInteraction();
	if (auto* ASC = ControlledCharacter->GetAbilitySystemComponent())
	{
		UAOCharacterCombatManagerComponent::InterruptCombatActions(ASC);
		// 清空输入队列后不再有下一帧松手事件，旧按键也不能留在能力规格里。
		for (auto& Spec : ASC->GetActivatableAbilities()) Spec.InputPressed = false;
	}
	if (auto* Decision = UAOAIDecisionComponent::FindAIDecisionComponent(ControlledCharacter)) Decision->ResetDecisionState();

	// 松手可能已经写进下层动作树的事件队列。只重置正在接收输入的武器与移动树，不重授能力或切换装备。
	if (ControlledCharacter->IsActorBeingDestroyed() || !ControlledCharacter->HasActorBegunPlay()) return;
	for (auto* Input : TInlineComponentArray<UAOStateTreeComponentBase*>(ControlledCharacter))
	{
		if (Input->IsRunning() && (Input->IsA<UAOCombatStateTree>() || Input->IsA<UAOCombatLocomotionStateTree>()))
			Input->RestartLogic();
	}
}

void AAOAIPlayerBotController::UpdateTeamAttitude(UAIPerceptionComponent* AIPerception)
{
	if (AIPerception)
	{
		AIPerception->RequestStimuliListenerUpdate();
	}
}

void AAOAIPlayerBotController::SetCurrentTarget(AActor* NewTarget)
{
	// 感知组件可能在切换后送达上一轮刺激，不能夺走工作目标的朝向。
	if (NewTarget && GetPawn() && GetPawn()->FindComponentByClass<UAOAllyWork>()) return;
	CurrentTarget = NewTarget;

	if (NewTarget != nullptr)
	{
		SetFocus(NewTarget, EAIFocusPriority::Gameplay);
	}
	else
	{
		ClearFocus(EAIFocusPriority::Gameplay);
	}
}

float AAOAIPlayerBotController::GetDistanceToCurrentTarget() const
{
	if (CurrentTarget.IsValid() && GetPawn())
	{
		return FVector::Dist(GetPawn()->GetActorLocation(), CurrentTarget->GetActorLocation());
	}

	return 0.0f;
}

void AAOAIPlayerBotController::SetPatrolAnchorLocation(const FVector& NewPatrolAnchorLocation)
{
	PatrolAnchorLocation = NewPatrolAnchorLocation;
	bHasPatrolAnchorLocation = true;
}

void AAOAIPlayerBotController::ResetPatrolAnchorLocationToPawn()
{
	if (APawn* ControlledPawn = GetPawn())
	{
		PatrolAnchorLocation = ControlledPawn->GetActorLocation();
		bHasPatrolAnchorLocation = true;
	}
}

void AAOAIPlayerBotController::SetPatrolTargetLocation(const FVector& NewPatrolTargetLocation)
{
	PatrolTargetLocation = NewPatrolTargetLocation;
	bHasPatrolTargetLocation = true;
}

void AAOAIPlayerBotController::ClearPatrolTargetLocation()
{
	PatrolTargetLocation = FVector::ZeroVector;
	bHasPatrolTargetLocation = false;
}

void AAOAIPlayerBotController::OnUnPossess()
{
	// 在父类清除 Pawn 前取消未执行请求，退出仍在运行的行为，阻止旧角色继续收到派工。
	GetWorldTimerManager().ClearTimer(PendingTeamChange);
	if (APawn* PreviousPawn = GetPawn())
	{
		// 主动交还时立刻解绑。销毁流程中 APawn 会在解除控制之后才广播死亡，必须保留本次通知。
		if (!PreviousPawn->IsActorBeingDestroyed())
			PreviousPawn->OnDestroyed.RemoveDynamic(this, &AAOAIPlayerBotController::OnPawnDeath);
		if (auto* Work = PreviousPawn->FindComponentByClass<UAOAllyWork>()) Work->DestroyComponent();
		if (auto* Enemy = PreviousPawn->FindComponentByClass<UAOAILogicStateTreeComponentBase>()) Enemy->StopLogic(TEXT("Unpossessed"));
	}
	ClearFocus(EAIFocusPriority::Gameplay);
	CurrentTarget = nullptr;
	ClearPatrolTargetLocation();

	if (APawn* PawnBeingUnpossessed = GetPawn())
	{
		if (UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(PlayerState))
		{
			if (ASC->GetAvatarActor() == PawnBeingUnpossessed)
			{
				ASC->SetAvatarActor(nullptr);
			}
		}
	}

	Super::OnUnPossess();
}
