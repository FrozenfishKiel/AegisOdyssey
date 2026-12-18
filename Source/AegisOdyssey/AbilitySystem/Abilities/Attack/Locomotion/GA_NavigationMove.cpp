#include "GA_NavigationMove.h"
#include "AegisOdyssey/AOGameplayTags.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "AIController.h"
#include "AegisOdyssey/AOLogChannels.h"
#include "AegisOdyssey/AOStateTags.h"
#include "GameFramework/Pawn.h"
#include "Tasks/AITask_MoveTo.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(GA_NavigationMove)

// 权威端启动导航，客户端只接收角色的运动。已有占用位移的战斗状态会阻止导航激活。
UGA_NavigationMove::UGA_NavigationMove(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetAssetTags(FGameplayTagContainer(AOGameplayTags::Ability_Behavior_InterruptibleByCombat));
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
	NetSecurityPolicy = EGameplayAbilityNetSecurityPolicy::ServerOnly;
	ActivationBlockedTags.AddTag(AOStateTags::State_Combat_Roll);
	ActivationBlockedTags.AddTag(AOStateTags::State_Combat_HitReact_Light);
	ActivationBlockedTags.AddTag(AOStateTags::State_Combat_HitReact_Heavy);
	ActivationBlockedTags.AddTag(AOStateTags::State_Combat_Broken);
	ActivationBlockedTags.AddTag(AOStateTags::State_Combat_Parried);
}

// 查找已授予该角色的导航 GA。若已有移动或能力无法激活，保留当前状态。
// GAS 接收本次服务器载荷后，立即结束的请求同步返回原因。仍在跑的请求交回标识和异步回调。
EAONavigationMoveResult UGA_NavigationMove::StartMove(AActor* Avatar, const FAONavigationMoveRequest& Request,
	TFunction<void(EAONavigationMoveResult)> Completed, TWeakObjectPtr<UGA_NavigationMove>& OutAbility, FGuid& OutMoveId)
{
	OutAbility.Reset();
	OutMoveId.Invalidate();
	if (!IsValid(Avatar) || !Avatar->HasAuthority() || !Request.Path.IsValid())
	{
		return EAONavigationMoveResult::Unavailable;
	}

	UAbilitySystemComponent* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Avatar);
	if (!ASC || ASC->GetAvatarActor() != Avatar)
	{
		return EAONavigationMoveResult::Unavailable;
	}

	for (const FGameplayAbilitySpec& Spec : ASC->GetActivatableAbilities())
	{
		if (!Cast<UGA_NavigationMove>(Spec.Ability))
		{
			continue;
		}
		UGA_NavigationMove* Ability = Cast<UGA_NavigationMove>(Spec.GetPrimaryInstance());
		if (!Ability || Spec.IsActive())
		{
			return EAONavigationMoveResult::Unavailable;
		}

		FGameplayEventData Event;
		auto* Data = new FAONavigationMoveTargetData();
		Data->Request = Request;
		Data->MoveId = FGuid::NewGuid();
		Event.TargetData.Add(Data);
		const FGameplayAbilitySpecHandle Handle = Spec.Handle;
		if (!ASC->InternalTryActivateAbility(Handle, FPredictionKey(), nullptr, nullptr, &Event))
		{
			return EAONavigationMoveResult::Unavailable;
		}
		if (Ability->ActiveMoveId == Data->MoveId)
		{
			Ability->OnMoveCompleted = MoveTemp(Completed);
			OutAbility = Ability;
			OutMoveId = Data->MoveId;
			return EAONavigationMoveResult::InProgress;
		}
		return Ability->MoveResult;
	}
	return EAONavigationMoveResult::Unavailable;
}

// 只有持有当前标识的行为才能提出取消。若规则不允许主动撤销，能力按自己的条件继续。
void UGA_NavigationMove::RequestStop(const FGuid& MoveId)
{
	if (MoveId.IsValid() && MoveId == ActiveMoveId && ActiveRequest.bAllowBehaviorCancel)
	{
		FinishMove(EAONavigationMoveResult::BehaviorCanceled);
	}
}

// 到点或走完一步时返回成功，其他结果由行为决定如何继续。
bool UGA_NavigationMove::IsSuccessfulMove(EAONavigationMoveResult Result)
{
	return Result == EAONavigationMoveResult::ReachedGoal || Result == EAONavigationMoveResult::FinishedStep;
}

// 沿角色真实 ASC 找到仍在执行的短步，按其开始时间与时长返回剩余比例。
// 只观察匹配意图的有效请求；能力结束、非短步或未授予导航时都不提供持续收益。
float UGA_NavigationMove::GetRemainingStepFraction(AActor* Avatar, FGameplayTag IntentTag)
{
	const UAbilitySystemComponent* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Avatar);
	if (!ASC || !IntentTag.IsValid())
	{
		return 0.0f;
	}
	for (const FGameplayAbilitySpec& Spec : ASC->GetActivatableAbilities())
	{
		const UGA_NavigationMove* Move = Cast<UGA_NavigationMove>(Spec.GetPrimaryInstance());
		if (Spec.IsActive() && Move && Move->ActiveMoveId.IsValid() && Move->ActiveRequest.bFinishAfterStep
			&& Move->ActiveRequest.IntentTag == IntentTag && Move->GetWorld())
		{
			return FMath::Clamp(1.0f - static_cast<float>(Move->GetWorld()->GetTimeSeconds() - Move->StartTime)
				/ FMath::Max(KINDA_SMALL_NUMBER, Move->StepDuration), 0.0f, 1.0f);
		}
	}
	return 0.0f;
}

// 验证载荷和角色的 AI 控制器，再建立本次激活的结束标识。
// 按行为选择申请步态并检查立即完成条件，再按跟随设置启动 GT。同步结束也会释放步态请求。
void UGA_NavigationMove::ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
	MoveResult = EAONavigationMoveResult::InProgress;
	const FGameplayAbilityTargetData* TargetData = TriggerEventData ? TriggerEventData->TargetData.Get(0) : nullptr;
	const auto* Data = TargetData && TargetData->GetScriptStruct() == FAONavigationMoveTargetData::StaticStruct()
		? static_cast<const FAONavigationMoveTargetData*>(TargetData) : nullptr;
	const APawn* Pawn = Cast<APawn>(GetAvatarActorFromActorInfo());
	AAIController* Controller = Pawn ? Cast<AAIController>(Pawn->GetController()) : nullptr;
	UWorld* World = GetWorld();
	if (!Data || !Controller || !World || !Data->Request.Path.IsValid() || !CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		FinishMove(EAONavigationMoveResult::Unavailable);
		return;
	}

	ActiveRequest = Data->Request;
	ActiveMoveId = Data->MoveId;
	if (ActiveRequest.bUseWalkingGait)
	{
		if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
		{
			ASC->AddLooseGameplayTag(AOStateTags::State_Movement_Walk, 1, EGameplayTagReplicationState::TagOnly);
		}
	}
	StartTime = World->GetTimeSeconds();
	StartLocation = Pawn->GetActorLocation();
	UE_LOG(LogAegisOdysseyAbilitySystem, Log, TEXT("[NavigationMove] Start %s Id=%s Goal=%s Arrival=%.1f Step=%d Cancelable=%d Intent=%s Origin=%s"),
		*GetNameSafe(Pawn), *ActiveMoveId.ToString(), *ActiveRequest.Path.GetDestination().ToCompactString(),
		ActiveRequest.Path.GetAcceptanceRadius(), ActiveRequest.bFinishAfterStep, ActiveRequest.bAllowBehaviorCancel,
		*ActiveRequest.IntentTag.ToString(), *StartLocation.ToCompactString());
	CheckMoveConditions();
	if (ActiveMoveId != Data->MoveId)
	{
		return;
	}

	NavigationTask = UAITask::NewAITask<UAITask_MoveTo>(*Controller, *this);
	if (!NavigationTask)
	{
		FinishMove(EAONavigationMoveResult::Unavailable);
		return;
	}
	NavigationTask->SetUp(Controller, ActiveRequest.Path);
	NavigationTask->SetContinuousGoalTracking(ActiveRequest.bKeepFollowing);
	NavigationTask->OnMoveTaskFinished.AddUObject(this, &ThisClass::OnPathFinished);
	NavigationTask->ReadyForActivation();
	if (ActiveMoveId == Data->MoveId)
	{
		World->GetTimerManager().SetTimer(ConditionTimer, this, &ThisClass::CheckMoveConditions, 0.05f, true);
	}
}

// 强制状态优先结束。随后验证跟随目标是否仍存在，再检查短步时间窗和导航总超时。
// 短步时间用完时确认角色确实有水平位移，原地卡住按路径失败处理。
void UGA_NavigationMove::CheckMoveConditions()
{
	const APawn* Pawn = Cast<APawn>(GetAvatarActorFromActorInfo());
	const UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
	const UWorld* World = GetWorld();
	if (!Pawn || !Pawn->GetController() || !World || !ASC || ASC->HasAnyMatchingGameplayTags(ActivationBlockedTags))
	{
		FinishMove(EAONavigationMoveResult::Interrupted);
		return;
	}
	if (ActiveRequest.Path.IsMoveToActorRequest() && !IsValid(ActiveRequest.Path.GetGoalActor()))
	{
		FinishMove(EAONavigationMoveResult::TargetLost);
		return;
	}
	const double Elapsed = World->GetTimeSeconds() - StartTime;
	if (ActiveRequest.bFinishAfterStep && Elapsed >= StepDuration)
	{
		// 小于一厘米的平面抖动不算迈出一步。
		const bool bMadeProgress = FVector::DistSquared2D(Pawn->GetActorLocation(), StartLocation) > 1.0;
		FinishMove(bMadeProgress ? EAONavigationMoveResult::FinishedStep : EAONavigationMoveResult::PathFailed);
	}
	else if (Elapsed >= MaxMoveDuration)
	{
		FinishMove(EAONavigationMoveResult::TimedOut);
	}
}

// 路径回调先重查受击、丢目标和时间窗。同一移动仍然活跃时才解释引擎的结果。
// 部分路径可能返回成功但离指定点还很远，此时按路径失败交还给行为层。
void UGA_NavigationMove::OnPathFinished(TEnumAsByte<EPathFollowingResult::Type> Result, AAIController* Controller)
{
	const FGuid FinishedMoveId = ActiveMoveId;
	CheckMoveConditions();
	if (ActiveMoveId != FinishedMoveId)
	{
		return;
	}
	const UPathFollowingComponent* Following = Controller ? Controller->GetPathFollowingComponent() : nullptr;
	// 启用目标点投影时，MoveTo 会在任务自己的请求中更新落点。按同一落点和容差验收，避免在树根旁反复判定到达失败。
	const bool bReached = Result == EPathFollowingResult::Success && Following && NavigationTask
		&& Following->HasReached(NavigationTask->GetMoveRequestRef());
	FinishMove(bReached ? EAONavigationMoveResult::ReachedGoal : EAONavigationMoveResult::PathFailed);
}

// 只在这次移动还没结束时写入退出原因。失败和主动取消以取消状态交给 GAS。
void UGA_NavigationMove::FinishMove(EAONavigationMoveResult Result)
{
	if (MoveResult == EAONavigationMoveResult::InProgress)
	{
		MoveResult = Result;
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, false, !IsSuccessfulMove(Result));
	}
}

// GAS 外部取消走同一出口。先撤销计时和路径回调，再结束 GT，避免取消路径时重复完成。
// 停掉路径后释放本次步态和请求标识，再通知行为层，下一段移动可以立即选择自己的步态。
void UGA_NavigationMove::EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (!IsEndAbilityValid(Handle, ActorInfo))
	{
		return;
	}
	if (MoveResult == EAONavigationMoveResult::InProgress)
	{
		MoveResult = EAONavigationMoveResult::Interrupted;
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ConditionTimer);
	}
	if (UAITask_MoveTo* Task = NavigationTask)
	{
		NavigationTask = nullptr;
		Task->OnMoveTaskFinished.RemoveAll(this);
		if (!Task->IsFinished())
		{
			Task->EndTask();
		}
	}
	const EAONavigationMoveResult Result = MoveResult;
	auto Completed = MoveTemp(OnMoveCompleted);
	const AActor* Avatar = GetAvatarActorFromActorInfo();
	UE_LOG(LogAegisOdysseyAbilitySystem, Log, TEXT("[NavigationMove] End %s Id=%s Result=%s Elapsed=%.3f Distance2D=%.1f"),
		*GetNameSafe(Avatar), *ActiveMoveId.ToString(), *UEnum::GetValueAsString(Result),
		GetWorld() ? GetWorld()->GetTimeSeconds() - StartTime : 0.0,
		Avatar ? FVector::Dist2D(Avatar->GetActorLocation(), StartLocation) : 0.0);
	ActiveMoveId.Invalidate();
	if (ActiveRequest.bUseWalkingGait)
	{
		if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
		{
			ASC->RemoveLooseGameplayTag(AOStateTags::State_Movement_Walk, 1, EGameplayTagReplicationState::TagOnly);
		}
	}
	ActiveRequest = FAONavigationMoveRequest();
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
	if (Completed)
	{
		Completed(Result);
	}
	OnNavigationMoveFinished.Broadcast(Result);
}
