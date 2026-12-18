// Fill out your copyright notice in the Description page of Project Settings.

#include "AOAIDecisionComponent.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "AegisOdyssey/AOCombatMessageSubsystem.h"
#include "AegisOdyssey/AOGameplayTags.h"
#include "AegisOdyssey/AOLogChannels.h"
#include "AegisOdyssey/AOStateTags.h"
#include "AegisOdyssey/AbilitySystem/Abilities/Attack/Combat/GA_Block.h"
#include "AegisOdyssey/AbilitySystem/AOAbilitySystem.h"
#include "AegisOdyssey/AbilitySystem/Attributes/Core/AOHealthAttributeSet.h"
#include "AegisOdyssey/Character/AOExtPawnComponent.h"
#include "AegisOdyssey/Character/Enemies/AI/Decision/AOAIDecisionProfile.h"
#include "AegisOdyssey/SkillSystem/Core/AOSkillInstance.h"
#include "AegisOdyssey/StateTree/AI/Enemies/AOAILogicStateTreeComponentBase.h"
#include "HAL/PlatformMath.h"
#include "GameFramework/Controller.h"
#include "AIController.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISense_Sight.h"
#include "GameFramework/Pawn.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AOAIDecisionComponent)

namespace
{
constexpr int32 MaxQueuedAIDecisionCount = 5;

// 每个短期记忆队列独立保留的条数。写入结果时用它限制存储，互不挤占。
constexpr int32 MaxRecentExecutions = 16;
// 连中和反击评分所考虑的最长交锋时间，单位为游戏秒。读取时忽略更早的结果，存储不受影响。
constexpr float HitExchangeScoreWindowSeconds = 3.0f;

// 只有新结果到来才推进队列。写入前若已满，先腾出最早一条的位置，再把结果放在队尾。
template <typename EntryType>
void RememberExecution(TRingBuffer<EntryType>& History, EntryType Entry)
{
	if (History.Num() >= MaxRecentExecutions)
	{
		History.PopFront();
	}
	History.Add(MoveTemp(Entry));
}

const AActor* ResolveDecisionOwnerActor(const AActor* Actor)
{
	if (const AController* Controller = Cast<AController>(Actor))
	{
		return Controller->GetPawn();
	}

	return Actor;
}

bool AreInventoryDecisionResultsEqual(const FAOAIInventoryDecisionResult& Left, const FAOAIInventoryDecisionResult& Right)
{
	if (Left.bHasAction != Right.bHasAction)
	{
		return false;
	}

	if (!Left.bHasAction && !Right.bHasAction)
	{
		return true;
	}

	return Left.ActionTag.MatchesTagExact(Right.ActionTag)
		&& Left.Desire == Right.Desire
		&& Left.Score == Right.Score;
}

}

UAOAIDecisionComponent::UAOAIDecisionComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryComponentTick.bCanEverTick = false;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	SyncRuntimeStatesWithDefinitions();
	SyncInventoryRuntimeStatesWithDefinitions();
}

// 组件开始时接入自身生命监听。服务器另外订阅结算消息，客户端复播不会写入 AI 记忆。
void UAOAIDecisionComponent::BeginPlay()
{
	Super::BeginPlay();
	BindHealthAttributeEventsIfNeeded();
	if (GetOwner()->HasAuthority())
	{
		if (UAOCombatMessageSubsystem* CombatMessages = UAOCombatMessageSubsystem::Get(this))
		{
			CombatMessages->OnAttackImpact.AddUObject(this, &ThisClass::ObserveHitExchange);
		}
	}
}

// 停止接收战斗结算和 ASC 事件，再结束组件生命周期，防止已经退场的角色继续积累记忆。
void UAOAIDecisionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UAOCombatMessageSubsystem* CombatMessages = UAOCombatMessageSubsystem::Get(this))
	{
		CombatMessages->OnAttackImpact.RemoveAll(this);
	}
	ObserveSkillAttempts(nullptr);
	UnbindHealthAttributeEvents();
	Super::EndPlay(EndPlayReason);
}

// 先查自身动作占用，再找已授予且空闲的共享格挡能力。已经在持挡的角色不能借此启动另一种防御。
bool UAOAIDecisionComponent::CanStartDefense() const
{
	const UAbilitySystemComponent* ASC = CachedSelfAbilitySystemComponent;
	if (!ASC)
	{
		return false;
	}
	static const FGameplayTagContainer BlockingStates = FGameplayTagContainer::CreateFromArray(TArray<FGameplayTag>{
		AOStateTags::State_Combat_LightAttack, AOStateTags::State_Combat_HeavyAttack, AOStateTags::State_Combat_Roll,
		AOStateTags::State_Combat_HitReact_Light, AOStateTags::State_Combat_HitReact_Heavy, AOStateTags::State_Combat_Broken,
		AOStateTags::State_Combat_Parried, AOStateTags::State_Combat_Block });
	return !ASC->HasAnyMatchingGameplayTags(BlockingStates) && ASC->GetActivatableAbilities().ContainsByPredicate(
		[](const FGameplayAbilitySpec& Spec) { return Spec.Ability && !Spec.IsActive() && Spec.Ability->IsA<UGA_Block>(); });
}

// 查同一对手的结算时刻，空记录或世界时钟回退时不给持挡提供依据。
float UAOAIDecisionComponent::GetGuardContactAge(const AActor* Opponent, float Now) const
{
	return Opponent && LastBlockedOpponent.Get() == Opponent && LastBlockTime >= 0.0f && Now >= LastBlockTime
		? Now - LastBlockTime : TNumericLimits<float>::Max();
}

// 只收角色亲自参与的接触。外来打击不要求攻击者是当前锁定目标，普通攻击反馈仍按对手和是否打穿防御筛选。
void UAOAIDecisionComponent::ObserveHitExchange(AActor* Attacker, AActor* Victim, float HealthLoss, bool bBlocked)
{
	const bool bReceived = Victim == GetOwner();
	AActor* Opponent = bReceived ? Attacker : (Attacker == GetOwner() ? Victim : nullptr);
	if (!IsValid(Opponent) || Attacker == Victim || !GetWorld())
	{
		return;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	if (bReceived && bBlocked)
	{
		LastBlockedOpponent = Opponent;
		LastBlockTime = Now;
	}
	const float MaxHealth = bReceived ? GetAttributeValue(UAOHealthAttributeSet::GetMaxHealthAttribute()) : 0.0f;
	const float Ratio = MaxHealth > 0.0f ? HealthLoss / MaxHealth : 0.0f;
	if (bReceived || (!bBlocked && HealthLoss > 0.0f && Opponent == CombatFacts.CurrentTarget))
	{
		RememberExecution(RecentHitExchanges, FRecentHitExchange{Opponent, Now, bReceived, Ratio, bBlocked, Opponent->GetActorLocation()});
	}
}

// 不同来源的受击共同形成压力。成功起滚后至少要有一记新命中才重新考虑脱身，强度仍按整个观察窗统计。
AActor* UAOAIDecisionComponent::GetEscapePressure(float Now, FVector& OutOrigin, int32& OutHits, float& OutLossRatio) const
{
	OutHits = 0;
	OutLossRatio = 0.0f;
	OutOrigin = FVector::ZeroVector;
	AActor* Source = nullptr;
	for (int32 Index = RecentHitExchanges.Num() - 1; Index >= 0; --Index)
	{
		const auto& Hit = RecentHitExchanges[Index];
		if (Now - Hit.WorldTimeSeconds >= ImpactWindow)
		{
			break;
		}
		if (!Hit.bReceivedHit || Now < Hit.WorldTimeSeconds || !Hit.Target.IsValid())
		{
			continue;
		}
		if (!Source)
		{
			if (Hit.WorldTimeSeconds <= LastRollStart)
			{
				break;
			}
			Source = Hit.Target.Get();
			OutOrigin = Hit.Origin;
		}
		++OutHits;
		OutLossRatio += Hit.LossRatio;
	}
	if (!Source || (OutHits < EscapeHitCount && OutLossRatio < EscapeHealthLoss))
	{
		return nullptr;
	}
	const auto* Pawn = GetPawn<APawn>();
	const auto* Controller = Pawn ? Cast<AAIController>(Pawn->GetController()) : nullptr;
	const auto* Sight = Controller ? Controller->GetAIPerceptionComponent() : nullptr;
	if (Sight && Sight->HasActiveStimulus(*Source, UAISense::GetSenseID<UAISense_Sight>()))
	{
		OutOrigin = Source->GetActorLocation();
		const auto* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Source);
		const auto* Health = ASC ? ASC->GetSet<UAOHealthAttributeSet>() : nullptr;
		const FVector Away = (OutOrigin - Pawn->GetActorLocation()).GetSafeNormal2D();
		// 已经目睹攻击者倒下，或转身背向自己跑远，可以留在原地。看不见时无法获知这些变化。
		if ((Health && Health->GetHealth() <= 0.0f) || (Source->GetVelocity().Dot(Away) > 90.0f && Source->GetActorForwardVector().Dot(Away) > 0.5f))
		{
			return nullptr;
		}
	}
	return Source;
}

// 休整由真正起滚的时刻控制；动作中禁止重启，体力、冷却和硬直仍由角色能力在按键时检查。
bool UAOAIDecisionComponent::CanPressRoll(float Now) const
{
	return (!CachedSelfHealthAttributeSet || CachedSelfHealthAttributeSet->GetHealth() > 0.0f)
		&& Now >= RollRestUntil && !HasMatchingTag(GetOwner(), AOStateTags::State_Combat_Roll, false);
}

// 两次真正起滚相隔很短时，从第二次起滚开始休整；相隔已久则开始新的一轮。
void UAOAIDecisionComponent::RecordStartedRoll(float Now)
{
	if (LastRollStart >= 0.0f && Now - LastRollStart < RollRecoverySeconds)
	{
		RollRestUntil = Now + RollRecoverySeconds;
		UE_LOG(LogAegisOdyssey, Log, TEXT("[EscapeRoll] %s rest=%.2f after second start"), *GetNameSafe(GetOwner()), RollRecoverySeconds);
	}
	LastRollStart = Now;
	CommitExecutedIntent(AOGameplayTags::AI_Intent_Roll, Now);
}

// 从最新记录往回看，只读取评分窗内的同一对手交手。反击恢复期间优先扣分，向上取整使最后不足一点时仍扣一分。
// 恢复后仅统计反击之后的命中，按配置加分并限制上限，避免旧的连中重新生效。
int32 UAOAIDecisionComponent::GetHitExchangeDesire(const AActor* Target, float Now,
	const FAOAIDecisionIntentDefinition& Definition) const
{
	if (!IsValid(Target) || Now < 0.0f)
	{
		return 0;
	}

	int32 ConfirmedHits = 0;
	for (int32 Index = RecentHitExchanges.Num() - 1; Index >= 0; --Index)
	{
		const FRecentHitExchange& Entry = RecentHitExchanges[Index];
		const float Age = Now - Entry.WorldTimeSeconds;
		if (Age >= HitExchangeScoreWindowSeconds)
		{
			break;
		}
		if (Entry.Target.Get() != Target || Age < 0.0f || Entry.bBlocked || (Entry.bReceivedHit && Entry.LossRatio <= 0.0f))
		{
			continue;
		}
		if (Entry.bReceivedHit)
		{
			const float Recovery = FMath::Min(Definition.CounterHitRecoverySeconds, HitExchangeScoreWindowSeconds);
			if (Definition.CounterHitPenalty > 0 && Age < Recovery)
			{
				const double Remaining = 1.0 - static_cast<double>(Age) / Recovery;
				return -FMath::CeilToInt(Definition.CounterHitPenalty * Remaining);
			}
			break;
		}
		++ConfirmedHits;
	}

	return static_cast<int32>(FMath::Min<int64>(FMath::Max(0, Definition.MaxConfirmedHitBonus),
		static_cast<int64>(ConfirmedHits) * FMath::Max(0, Definition.ConfirmedHitBonus)));
}

UAOAIDecisionComponent* UAOAIDecisionComponent::FindAIDecisionComponent(const AActor* Actor)
{
	const AActor* ResolvedActor = ResolveDecisionOwnerActor(Actor);
	return ResolvedActor ? ResolvedActor->FindComponentByClass<UAOAIDecisionComponent>() : nullptr;
}

void UAOAIDecisionComponent::EnsureDecisionDefinitionsInitialized()
{
	EnsureIntentDefinitionsInitialized();
}

const TArray<FAOAIDecisionIntentDefinition>& UAOAIDecisionComponent::GetIntentDefinitions()
{
	EnsureIntentDefinitionsInitialized();
	return IntentDefinitions;
}

const TArray<FAOAIInventoryDesireDefinition>& UAOAIDecisionComponent::GetInventoryDesireDefinitions()
{
	EnsureIntentDefinitionsInitialized();
	return InventoryDesireDefinitions;
}

// 刷新角色关联的 ASC 和观察监听，再清理按配置统计的受伤数据。四个反馈队列由各自的写入入口推进。
void UAOAIDecisionComponent::RefreshObservationContext()
{
	CachedSelfAbilitySystemComponent = ResolveAbilitySystemComponentFromActor(GetOwner());
	BindHealthAttributeEventsIfNeeded();
	const APawn* Pawn = GetPawn<APawn>();
	// 技能组件通过 PawnExtension 获取当前 ASC。它可能与角色对外公开的默认 ASC 不同。
	const UAOExtPawnComponent* Extension = Pawn && Pawn->HasAuthority() && Pawn->FindComponentByClass<UAOAILogicStateTreeComponentBase>()
		? UAOExtPawnComponent::FindAOExtPawnComponent(Pawn) : nullptr;
	ObserveSkillAttempts(Extension ? Extension->GetAOAbilitySystemComponent() : nullptr);

	const UWorld* World = GetWorld();
	const float CurrentWorldTimeSeconds = World ? World->GetTimeSeconds() : -1.0f;
	PruneRecentDamageEntries(CurrentWorldTimeSeconds);
}

// 在服务端先检查意图与配置，再读取行为实际持有的同类请求数量。
// 满额时继续由评估器安排下一轮，成功则传给行为侧持有。
bool UAOAIDecisionComponent::TrySubmitSkillDecision(const FAOAIDecisionIntentDefinition& Definition, UAOSkillInstance& Skill)
{
	if (!HasDecisionQueueAuthority() || !Definition.IntentTag.IsValid() || !Definition.SkillTag.IsValid())
	{
		return false;
	}

	UAOAILogicStateTreeComponentBase* Behavior = GetPawn<APawn>()->FindComponentByClass<UAOAILogicStateTreeComponentBase>();
	if (!Behavior || Behavior->CountSkillRequests(Definition.IntentTag, Skill) >= FMath::Max(1, Definition.MaxOutstandingSkillRequests))
	{
		return false;
	}

	// 容量允许时仍需确认该轮行为没有结束，只有真正收下的请求才算提交成功。
	return Behavior->ReceiveSkillRequest({Definition.IntentTag, &Skill});
}

// 当观察对象变化时先移除旧监听，再订阅当前 ASC 的实际提交和失败通知。
void UAOAIDecisionComponent::ObserveSkillAttempts(UAOAbilitySystem* AbilitySystem)
{
	if (ObservedSkillAbilitySystem.Get() == AbilitySystem)
	{
		return;
	}

	if (UAOAbilitySystem* Previous = ObservedSkillAbilitySystem.Get())
	{
		Previous->OnSkillAttempt().RemoveAll(this);
	}
	ObservedSkillAbilitySystem = AbilitySystem;
	if (AbilitySystem)
	{
		AbilitySystem->OnSkillAttempt().AddUObject(this, &ThisClass::HandleSkillAttempt);
	}
}

// 实际尝试到达时读取世界秒数供评分参考；世界已失效就跳过。容量满时追加会淘汰最旧结果。
void UAOAIDecisionComponent::HandleSkillAttempt(const UAOSkillInstance& Skill, bool bCommitted, const FGameplayTagContainer& FailureReason)
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const float Now = World->GetTimeSeconds();
	RememberExecution(RecentSkillAttempts, FAOAISkillAttempt{&Skill, Now, bCommitted, FailureReason});
}

// 从对应队列读取当前保留的动作，逐条匹配标签。穿插其他动作时同类记录仍然参与扣分，满额挤出后才少算一次。
int32 UAOAIDecisionComponent::CountRecentActionExecutions(FGameplayTag ActionTag, bool bInventoryAction) const
{
	const auto& History = bInventoryAction ? RecentInventoryExecutions : RecentIntentExecutions;
	int32 Count = 0;
	for (const FGameplayTag& Entry : History)
	{
		Count += Entry.MatchesTagExact(ActionTag) ? 1 : 0;
	}
	return Count;
}

// 写入本轮事实、欲望与执行分，给编辑器保留短暂防御提示。两路评估同帧就绪后才尝试提交行为。
void UAOAIDecisionComponent::CacheCombatEvaluation(
	const float CurrentWorldTimeSeconds,
	const FAOAIDecisionCombatFacts& InCombatFacts,
	const TMap<FGameplayTag, FAOAIDecisionIntentRuntimeState>& InIntentRuntimeStates,
	const FGameplayTag& InSelectedIntentTag,
	const FAOAIDecisionTacticalState& InTacticalState)
{
	const bool bSameOpponent = CombatFacts.CurrentTarget == InCombatFacts.CurrentTarget;
	const bool bPreviouslyWindingUp = CombatFacts.WeaponThreat.Windup > 0.0f;
	const bool bPreviouslyTimed = CombatFacts.WeaponThreat.TimingConfidence > 0.0f;
	const auto* PreviousParry = IntentRuntimeStates.Find(AOGameplayTags::AI_Intent_Parry);
	const bool bPreviouslyPrepared = bSameOpponent && PreviousParry && PreviousParry->Desire > 0;
	CombatFacts = InCombatFacts;
	IntentRuntimeStates = InIntentRuntimeStates;
#if WITH_EDITOR
	// 按评估帧而非面板绘制帧留下读数。提示中断四分之一秒后开始新一段，各自记录欲望和可执行分的峰值。
	for (const FGameplayTag& Tag : {FGameplayTag(AOGameplayTags::AI_Intent_Block), FGameplayTag(AOGameplayTags::AI_Intent_Parry)})
	{
		auto* State = IntentRuntimeStates.Find(Tag);
		if (!State)
		{
			continue;
		}
		if (!bSameOpponent || !CombatFacts.bHasTarget || CurrentWorldTimeSeconds < State->LastDefenseCueTime)
		{
			State->LastDefenseCueTime = -1.0f;
		}
		if (State->Desire > 0)
		{
			const bool bNewCue = State->LastDefenseCueTime < 0.0f || CurrentWorldTimeSeconds - State->LastDefenseCueTime > 0.25f;
			State->PeakDefenseDesire = bNewCue ? State->Desire : FMath::Max(State->PeakDefenseDesire, State->Desire);
			State->PeakDefenseScore = bNewCue ? State->Score : FMath::Max(State->PeakDefenseScore, State->Score);
			State->LastDefenseCueTime = CurrentWorldTimeSeconds;
		}
	}
#endif
	const auto& Threat = CombatFacts.WeaponThreat;
	const auto* Parry = IntentRuntimeStates.Find(AOGameplayTags::AI_Intent_Parry);
	if ((Parry && Parry->Desire > 0) != bPreviouslyPrepared || (Threat.Windup > 0.0f) != (bSameOpponent && bPreviouslyWindingUp)
		|| (Threat.TimingConfidence > 0.0f) != (bSameOpponent && bPreviouslyTimed))
	{
		const auto* Guard = IntentRuntimeStates.Find(AOGameplayTags::AI_Intent_Block);
		UE_LOG(LogAegisOdyssey, Verbose, TEXT("[DefenseRead] %s target=%s visible=%d inReach=%d windup=%.2f pressure=%.2f contact=%.3f timing=%.2f guardDesire=%d guardScore=%d parryDesire=%d parryScore=%d"),
			*GetNameSafe(GetOwner()), *GetNameSafe(CombatFacts.CurrentTarget), Threat.bWeaponVisible, Threat.bInGuardReach, Threat.Windup, Threat.Pressure,
			Threat.ContactSeconds, Threat.TimingConfidence, Guard ? Guard->Desire : 0, Guard ? Guard->Score : 0,
			Parry ? Parry->Desire : 0, Parry ? Parry->Score : 0);
	}
	SelectedIntentTag = InSelectedIntentTag;
	TacticalState = InTacticalState;
	LastCombatEvaluationTimeSeconds = CurrentWorldTimeSeconds;

	if (FMath::IsNearlyEqual(LastInventoryEvaluationTimeSeconds, CurrentWorldTimeSeconds)
		&& !FMath::IsNearlyEqual(LastSubmissionEvaluationTimeSeconds, CurrentWorldTimeSeconds))
	{
		SubmitCurrentDecisionOutputs(CurrentWorldTimeSeconds);
		LastSubmissionEvaluationTimeSeconds = CurrentWorldTimeSeconds;
	}
}

// 写入库存评估层本帧观察到的事实、动作运行时分数和最终评估结果。
// 这里保存的仍然是“评估态”，只有后续经过 SubmitCurrentDecisionOutputs 才可能进入正式提交态。
void UAOAIDecisionComponent::CacheInventoryEvaluation(
	const float CurrentWorldTimeSeconds,
	const FAOAIInventoryDecisionFacts& InInventoryDecisionFacts,
	const TMap<FGameplayTag, FAOAIInventoryDecisionRuntimeState>& InInventoryRuntimeStates,
	const FAOAIInventoryDecisionResult& InEvaluationInventoryDecisionResult)
{
	InventoryDecisionFacts = InInventoryDecisionFacts;
	InventoryRuntimeStates = InInventoryRuntimeStates;
	SetCurrentEvaluationInventoryDecisionResult(InEvaluationInventoryDecisionResult);
	LastInventoryEvaluationTimeSeconds = CurrentWorldTimeSeconds;

	if (FMath::IsNearlyEqual(LastCombatEvaluationTimeSeconds, CurrentWorldTimeSeconds)
		&& !FMath::IsNearlyEqual(LastSubmissionEvaluationTimeSeconds, CurrentWorldTimeSeconds))
	{
		SubmitCurrentDecisionOutputs(CurrentWorldTimeSeconds);
		LastSubmissionEvaluationTimeSeconds = CurrentWorldTimeSeconds;
	}
}

// 已注册的动作回报先更新连续执行统计和节奏时刻，再把动作标签追加到固定容量队列。未注册的动作直接拒绝。
bool UAOAIDecisionComponent::CommitExecutedIntent(FGameplayTag ExecutedIntentTag, float CurrentWorldTimeSeconds)
{
	EnsureIntentDefinitionsInitialized();

	if (!ExecutedIntentTag.IsValid() || !IntentRuntimeStates.Contains(ExecutedIntentTag))
	{
		return false;
	}

	if (LastExecutedIntentTag.IsValid() && LastExecutedIntentTag.MatchesTagExact(ExecutedIntentTag))
	{
		++RepeatedIntentCount;
	}
	else
	{
		LastExecutedIntentTag = ExecutedIntentTag;
		RepeatedIntentCount = 1;
	}

	if (FAOAIDecisionIntentRuntimeState* RuntimeState = IntentRuntimeStates.Find(ExecutedIntentTag))
	{
		RuntimeState->LastExecutedTime = CurrentWorldTimeSeconds;
	}

	RememberExecution(RecentIntentExecutions, ExecutedIntentTag);

	return true;
}

// 只接收与当前提交匹配的库存回报。更新连续执行统计及节奏时刻，追加动作标签，再清空提交态并通知订阅方。
bool UAOAIDecisionComponent::CommitExecutedInventoryAction(const FAOAIInventoryDecisionResult& ExecutedDecisionResult, float CurrentWorldTimeSeconds)
{
	if (!ExecutedDecisionResult.bHasAction || !ExecutedDecisionResult.ActionTag.IsValid())
	{
		return false;
	}

	if (!DoesInventoryDecisionResultMatchSubmitted(ExecutedDecisionResult))
	{
		return false;
	}

	if (InventoryDecisionExecutionRecord.LastExecutedActionTag.IsValid()
		&& InventoryDecisionExecutionRecord.LastExecutedActionTag.MatchesTagExact(ExecutedDecisionResult.ActionTag))
	{
		++InventoryDecisionExecutionRecord.RepeatedActionCount;
	}
	else
	{
		InventoryDecisionExecutionRecord.LastExecutedActionTag = ExecutedDecisionResult.ActionTag;
		InventoryDecisionExecutionRecord.RepeatedActionCount = 1;
	}

	if (FAOAIInventoryDecisionRuntimeState* RuntimeState = InventoryRuntimeStates.Find(ExecutedDecisionResult.ActionTag))
	{
		RuntimeState->LastExecutedTime = CurrentWorldTimeSeconds;
	}
	RememberExecution(RecentInventoryExecutions, ExecutedDecisionResult.ActionTag);

	// 只有正式消费了当前 submitted inventory result，才允许把它从执行侧清空。
	CurrentSubmittedInventoryDecisionResult = FAOAIInventoryDecisionResult();
	SubmittedInventoryDecisionChangedEvent.Broadcast(CurrentSubmittedInventoryDecisionResult);

	return true;
}

bool UAOAIDecisionComponent::EnqueueDecisionTag(FGameplayTag DecisionTag, float CurrentWorldTimeSeconds)
{
	FAOAIDecisionQueueItem DecisionItem;
	DecisionItem.DecisionTag = DecisionTag;
	DecisionItem.SourceTag = DecisionTag;
	DecisionItem.EnqueueWorldTimeSeconds = CurrentWorldTimeSeconds;
	return EnqueueDecisionItem(DecisionItem);
}

bool UAOAIDecisionComponent::EnqueueDecisionItem(const FAOAIDecisionQueueItem& DecisionItem)
{
	// 统一提交队列只在服务端维护。
	// 这里同时负责去重和固定容量约束，避免同一帧无限堆积重复条目。
	if (!HasDecisionQueueAuthority())
	{
		return false;
	}

	if (!DecisionItem.DecisionTag.IsValid())
	{
		return false;
	}

	for (const FAOAIDecisionQueueItem& ExistingItem : DecisionQueue)
	{
		if (IsQueuedDecisionEquivalent(ExistingItem, DecisionItem))
		{
			return false;
		}
	}

	if (DecisionQueue.Num() >= MaxQueuedAIDecisionCount)
	{
		return false;
	}

	DecisionQueue.Add(DecisionItem);

	if (NextDecisionSubmitTimeSeconds < 0.0f)
	{
		ScheduleNextDecisionSubmitTime(DecisionItem.EnqueueWorldTimeSeconds);
	}

	return true;
}

void UAOAIDecisionComponent::SubmitCurrentDecisionOutputs(float CurrentWorldTimeSeconds)
{
	// 把“评估结果”投影为“正式主链可消费的队列条目”。
	// 当前会同时尝试产出主战斗意图条目和库存动作条目，再按节流窗口提交一个队首结果。
	if (!HasDecisionQueueAuthority())
	{
		return;
	}

	const FGameplayTag IntentDecisionTag = BuildCurrentIntentDecisionTag();
	if (IntentDecisionTag.IsValid())
	{
		FAOAIDecisionQueueItem IntentDecisionItem;
		IntentDecisionItem.DecisionTag = IntentDecisionTag;
		IntentDecisionItem.SourceTag = SelectedIntentTag;
		IntentDecisionItem.EnqueueWorldTimeSeconds = CurrentWorldTimeSeconds;
		EnqueueDecisionItem(IntentDecisionItem);
	}

	FAOAIDecisionQueueItem InventoryDecisionItem;
	if (BuildCurrentInventoryDecisionItem(CurrentWorldTimeSeconds, InventoryDecisionItem))
	{
		EnqueueDecisionItem(InventoryDecisionItem);
	}

	FAOAIDecisionQueueItem SubmittedDecision;
	if (TrySubmitNextDecision(CurrentWorldTimeSeconds, SubmittedDecision))
	{
		CurrentSubmittedDecisionTag = SubmittedDecision.DecisionTag;
		LastSubmittedDecisionTag = SubmittedDecision.DecisionTag;

		FAOAIInventoryDecisionResult SubmittedInventoryDecisionResult;
		if (TryResolveInventoryDecisionResultForQueuedItem(SubmittedDecision, SubmittedInventoryDecisionResult))
		{
			CurrentSubmittedInventoryDecisionResult = SubmittedInventoryDecisionResult;
			LastSubmittedInventoryDecisionResult = SubmittedInventoryDecisionResult;
			SubmittedInventoryDecisionChangedEvent.Broadcast(CurrentSubmittedInventoryDecisionResult);
		}
	}
	else if (!HasPendingDecisionTag())
	{
		CurrentSubmittedDecisionTag = FGameplayTag();
	}
}

bool UAOAIDecisionComponent::TrySubmitNextDecision(float CurrentWorldTimeSeconds, FAOAIDecisionQueueItem& OutSubmittedDecision)
{
	// 只有到了允许提交的时间点，才真正弹出队首条目。
	// 提交成功后会重新安排下一次时间窗，形成固定速率的逐条出队。
	if (!HasDecisionQueueAuthority() || DecisionQueue.IsEmpty())
	{
		return false;
	}

	if (NextDecisionSubmitTimeSeconds >= 0.0f && CurrentWorldTimeSeconds < NextDecisionSubmitTimeSeconds)
	{
		return false;
	}

	OutSubmittedDecision = DecisionQueue[0];
	DecisionQueue.RemoveAt(0);
	CompactInventoryDecisionPayloads();

	if (DecisionQueue.IsEmpty())
	{
		NextDecisionSubmitTimeSeconds = -1.0f;
	}
	else
	{
		ScheduleNextDecisionSubmitTime(CurrentWorldTimeSeconds);
	}

	return true;
}

bool UAOAIDecisionComponent::HasPendingDecisionTag() const
{
	return !DecisionQueue.IsEmpty() && DecisionQueue[0].DecisionTag.IsValid();
}

FGameplayTag UAOAIDecisionComponent::GetCurrentQueuedDecisionTag() const
{
	return DecisionQueue.IsEmpty() ? FGameplayTag() : DecisionQueue[0].DecisionTag;
}

// 依赖眼前威胁的反应随当前观察失效。其余行动仍先看已提交和队首，技能走自己的请求。
bool UAOAIDecisionComponent::MatchesCurrentDecisionTag(FGameplayTag DecisionTag) const
{
	if (!DecisionTag.IsValid())
	{
		return false;
	}

	// 避开当前挥击的短步也有时限。走位赢得这次比较时只匹配本帧选择，跳过队列里的旧动作。
	if (SelectedIntentTag == AOGameplayTags::AI_Intent_Strafe && !CombatFacts.WeaponThreat.ClearStepOffset.IsNearlyZero()
		&& DecisionTag.MatchesTag(SelectedIntentTag.RequestDirectParent()))
	{
		return SelectedIntentTag.MatchesTag(DecisionTag);
	}
	// 短时反应由这一帧的正式评分选出。一旦武器转向或目标消失，上次选出的反应不能再启动。
	for (const auto& Definition : IntentDefinitions)
	{
		if (Definition.bRequireImmediateMeleeThreat && !Definition.SkillTag.IsValid()
			&& (Definition.IntentTag == DecisionTag || (Definition.IntentTag == SelectedIntentTag
				&& DecisionTag.MatchesTag(Definition.IntentTag.RequestDirectParent()))))
		{
			return SelectedIntentTag == DecisionTag;
		}
	}

	if (CurrentSubmittedDecisionTag.IsValid())
	{
		return CurrentSubmittedDecisionTag.MatchesTag(DecisionTag);
	}

	if (HasPendingDecisionTag())
	{
		return GetCurrentQueuedDecisionTag().MatchesTag(DecisionTag);
	}

	return BuildCurrentIntentDecisionTag().MatchesTag(DecisionTag);
}

// 重置当前战斗的意图、提交缓存和观察记忆，行为侧同时撤销尚未完成的技能请求。
void UAOAIDecisionComponent::ResetDecisionState()
{
	// 决策重置后不再接收旧行为的技能结果。下一次环境收集按当时的角色重新订阅。
	ObserveSkillAttempts(nullptr);
	EnsureIntentDefinitionsInitialized();
	CombatFacts = FAOAIDecisionCombatFacts();
	InventoryDecisionFacts = FAOAIInventoryDecisionFacts();
	TacticalState = FAOAIDecisionTacticalState();
	PendingActionDirection = FVector::ZeroVector;
	bHasPendingActionDirection = false;
	DecisionQueue.Reset();
	NextDecisionSubmitTimeSeconds = -1.0f;
	CurrentSubmittedDecisionTag = FGameplayTag();
	LastSubmittedDecisionTag = FGameplayTag();
	CurrentSubmittedInventoryDecisionResult = FAOAIInventoryDecisionResult();
	LastSubmittedInventoryDecisionResult = FAOAIInventoryDecisionResult();
	CurrentEvaluationInventoryDecisionResult = FAOAIInventoryDecisionResult();
	InventoryDecisionExecutionRecord = FAOAIInventoryDecisionExecutionRecord();
	InventoryDecisionPayloads.Reset();
	SelectedIntentTag = FGameplayTag();
	LastExecutedIntentTag = FGameplayTag();
	RepeatedIntentCount = 0;
	LastCombatEvaluationTimeSeconds = -1.0f;
	LastInventoryEvaluationTimeSeconds = -1.0f;
	LastSubmissionEvaluationTimeSeconds = -1.0f;
	ResetRecentDamageTracking();
	RecentSkillAttempts.Reset();
	RecentIntentExecutions.Reset();
	RecentInventoryExecutions.Reset();
	RecentHitExchanges.Reset();
	LastRollStart = RollRestUntil = -1.0f;
	LastBlockedOpponent.Reset();
	LastBlockTime = -1.0f;
	if (const APawn* Pawn = GetPawn<APawn>())
	{
		if (UAOAILogicStateTreeComponentBase* Behavior = Pawn->FindComponentByClass<UAOAILogicStateTreeComponentBase>())
		{
			Behavior->ClearSkillRequests();
		}
	}

	for (TPair<FGameplayTag, FAOAIDecisionIntentRuntimeState>& Pair : IntentRuntimeStates)
	{
		Pair.Value = FAOAIDecisionIntentRuntimeState();
	}

	for (TPair<FGameplayTag, FAOAIInventoryDecisionRuntimeState>& Pair : InventoryRuntimeStates)
	{
		Pair.Value = FAOAIInventoryDecisionRuntimeState();
	}
}

bool UAOAIDecisionComponent::HasDecisionQueueAuthority() const
{
	const APawn* OwnerPawn = GetPawn<APawn>();
	return OwnerPawn != nullptr && OwnerPawn->HasAuthority();
}

void UAOAIDecisionComponent::ScheduleNextDecisionSubmitTime(float CurrentWorldTimeSeconds)
{
	const float IntervalMin = FMath::Max(0.0f, DecisionSubmitIntervalRangeSeconds.X);
	const float IntervalMax = FMath::Max(IntervalMin, DecisionSubmitIntervalRangeSeconds.Y);
	NextDecisionSubmitTimeSeconds = CurrentWorldTimeSeconds + FMath::FRandRange(IntervalMin, IntervalMax);
}

// 持续意图交给现有队列，短时反应仅在当帧可消费，技能有独立请求。
FGameplayTag UAOAIDecisionComponent::BuildCurrentIntentDecisionTag() const
{
	if (SelectedIntentTag == AOGameplayTags::AI_Intent_Strafe && !CombatFacts.WeaponThreat.ClearStepOffset.IsNearlyZero())
	{
		return {};
	}
	const bool bUsesLiveRequest = IntentDefinitions.ContainsByPredicate([this](const FAOAIDecisionIntentDefinition& Definition)
	{
		return Definition.IntentTag == SelectedIntentTag && (Definition.SkillTag.IsValid() || Definition.bRequireImmediateMeleeThreat);
	});
	return bUsesLiveRequest ? FGameplayTag() : SelectedIntentTag;
}

// 把当前库存评估结果投影成统一决策队列中的库存条目。
// 如果当前评估结果还未形成有效动作，这里必须失败，避免空结果污染提交链。
bool UAOAIDecisionComponent::BuildCurrentInventoryDecisionItem(float CurrentWorldTimeSeconds, FAOAIDecisionQueueItem& OutDecisionItem) const
{
	if (!CurrentEvaluationInventoryDecisionResult.bHasAction || !CurrentEvaluationInventoryDecisionResult.ActionTag.IsValid())
	{
		return false;
	}

	OutDecisionItem = FAOAIDecisionQueueItem();
	OutDecisionItem.DecisionTag = AOGameplayTags::AI_Decision_Inventory_UseItem;
	OutDecisionItem.SourceTag = CurrentEvaluationInventoryDecisionResult.ActionTag;
	OutDecisionItem.EnqueueWorldTimeSeconds = CurrentWorldTimeSeconds;
	OutDecisionItem.PayloadId = const_cast<UAOAIDecisionComponent*>(this)->StoreInventoryDecisionPayload(CurrentEvaluationInventoryDecisionResult);
	return OutDecisionItem.PayloadId != INDEX_NONE;
}

// 当一个统一队列条目代表库存动作时，从快照池里把它对应的库存决策结果还原出来。
// 这样执行层读到的是“入队那一刻的稳定结果”，而不是下一帧可能已经变化的 Evaluator 缓存。
bool UAOAIDecisionComponent::TryResolveInventoryDecisionResultForQueuedItem(
	const FAOAIDecisionQueueItem& DecisionItem,
	FAOAIInventoryDecisionResult& OutResult) const
{
	OutResult = FAOAIInventoryDecisionResult();

	if (!DecisionItem.DecisionTag.MatchesTagExact(AOGameplayTags::AI_Decision_Inventory_UseItem))
	{
		return false;
	}

	if (!TryGetInventoryDecisionPayload(DecisionItem.PayloadId, OutResult))
	{
		return false;
	}

	if (!OutResult.bHasAction || !OutResult.ActionTag.IsValid())
	{
		return false;
	}

	return !DecisionItem.SourceTag.IsValid() || OutResult.ActionTag.MatchesTagExact(DecisionItem.SourceTag);
}

bool UAOAIDecisionComponent::IsQueuedDecisionEquivalent(const FAOAIDecisionQueueItem& ExistingItem, const FAOAIDecisionQueueItem& CandidateItem) const
{
	if (!ExistingItem.DecisionTag.IsValid() || !ExistingItem.DecisionTag.MatchesTagExact(CandidateItem.DecisionTag))
	{
		return false;
	}

	if (ExistingItem.DecisionTag.MatchesTagExact(AOGameplayTags::AI_Decision_Inventory_UseItem))
	{
		FAOAIInventoryDecisionResult ExistingResult;
		FAOAIInventoryDecisionResult CandidateResult;
		if (TryGetInventoryDecisionPayload(ExistingItem.PayloadId, ExistingResult)
			&& TryGetInventoryDecisionPayload(CandidateItem.PayloadId, CandidateResult))
		{
			return AreInventoryDecisionResultsEqual(ExistingResult, CandidateResult);
		}
	}

	return ExistingItem.SourceTag.MatchesTagExact(CandidateItem.SourceTag);
}

bool UAOAIDecisionComponent::GetCurrentSubmittedInventoryDecisionResult(FAOAIInventoryDecisionResult& OutResult) const
{
	OutResult = CurrentSubmittedInventoryDecisionResult;
	return CurrentSubmittedInventoryDecisionResult.bHasAction;
}

bool UAOAIDecisionComponent::BuildDebugSnapshot(FAOAIDecisionDebugSnapshot& OutDebugSnapshot) const
{
	OutDebugSnapshot = FAOAIDecisionDebugSnapshot();

	const AActor* OwnerActor = GetOwner();
	if (OwnerActor == nullptr)
	{
		return false;
	}

	OutDebugSnapshot.bIsTrackingAI = true;
	OutDebugSnapshot.TrackedActorName = OwnerActor->GetFName();
	OutDebugSnapshot.DecisionQueueCount = DecisionQueue.Num();
	OutDebugSnapshot.SelectedIntentTag = SelectedIntentTag;
	OutDebugSnapshot.bHasCurrentEvaluationInventoryDecision = CurrentEvaluationInventoryDecisionResult.bHasAction;
	OutDebugSnapshot.CurrentEvaluationInventoryActionTag = CurrentEvaluationInventoryDecisionResult.ActionTag;
	OutDebugSnapshot.CurrentQueuedDecisionTag = GetCurrentQueuedDecisionTag();
	OutDebugSnapshot.CurrentSubmittedDecisionTag = CurrentSubmittedDecisionTag;
	OutDebugSnapshot.LastSubmittedDecisionTag = LastSubmittedDecisionTag;
	OutDebugSnapshot.CurrentSubmittedInventoryDecision = CurrentSubmittedInventoryDecisionResult;
	OutDebugSnapshot.bHasCurrentSubmittedInventoryDecision = CurrentSubmittedInventoryDecisionResult.bHasAction;
	const UWorld* World = GetWorld();
	if (World != nullptr && NextDecisionSubmitTimeSeconds >= 0.0f)
	{
		OutDebugSnapshot.PendingSubmitDelaySeconds = FMath::Max(0.0f, NextDecisionSubmitTimeSeconds - World->GetTimeSeconds());
	}
	return true;
}

void UAOAIDecisionComponent::SetDebugSubmittedInventoryDecisionResultForTests(
	const FAOAIInventoryDecisionResult& InSubmittedInventoryDecisionResult)
{
	CurrentSubmittedInventoryDecisionResult = InSubmittedInventoryDecisionResult;
	LastSubmittedInventoryDecisionResult = InSubmittedInventoryDecisionResult;
	SubmittedInventoryDecisionChangedEvent.Broadcast(CurrentSubmittedInventoryDecisionResult);
}

bool UAOAIDecisionComponent::GetLastSubmittedInventoryDecisionResult(FAOAIInventoryDecisionResult& OutResult) const
{
	OutResult = LastSubmittedInventoryDecisionResult;
	return LastSubmittedInventoryDecisionResult.bHasAction;
}

// 标签为空时查询当前意图。不存在的记录清空整数输出，让调用方区分未评估与零分。
bool UAOAIDecisionComponent::GetIntentRuntimeMetrics(FGameplayTag IntentTag, int32& OutDesire, int32& OutScore) const
{
	const FGameplayTag ResolvedIntentTag = IntentTag.IsValid() ? IntentTag : SelectedIntentTag;
	const FAOAIDecisionIntentRuntimeState* RuntimeState = IntentRuntimeStates.Find(ResolvedIntentTag);
	if (RuntimeState == nullptr)
	{
		OutDesire = 0;
		OutScore = 0;
		return false;
	}

	OutDesire = RuntimeState->Desire;
	OutScore = RuntimeState->Score;
	return true;
}

// 同时保存方向和此次检查的通道长度，让下一次补按能重新探路。
void UAOAIDecisionComponent::SetPendingActionDirection(FVector InWorldDirection, float ProbeDistance)
{
	PendingEscapeProbeDistance = ProbeDistance;
	const FVector PlanarDirection = FVector(InWorldDirection.X, InWorldDirection.Y, 0.0f).GetSafeNormal();
	PendingActionDirection = PlanarDirection;
	bHasPendingActionDirection = !PlanarDirection.IsNearlyZero();
}

void UAOAIDecisionComponent::ClearPendingActionDirection()
{
	PendingActionDirection = FVector::ZeroVector;
	bHasPendingActionDirection = false;
}

bool UAOAIDecisionComponent::GetPendingActionDirection(FVector& OutWorldDirection) const
{
	OutWorldDirection = PendingActionDirection;
	return bHasPendingActionDirection;
}

bool UAOAIDecisionComponent::GetCurrentEvaluationInventoryDecisionResult(FAOAIInventoryDecisionResult& OutResult) const
{
	OutResult = CurrentEvaluationInventoryDecisionResult;
	return CurrentEvaluationInventoryDecisionResult.bHasAction;
}

void UAOAIDecisionComponent::EnsureIntentDefinitionsInitialized()
{
	ApplyDecisionProfileIfNeeded();
	SyncRuntimeStatesWithDefinitions();
	SyncInventoryRuntimeStatesWithDefinitions();
}

void UAOAIDecisionComponent::ApplyDecisionProfileIfNeeded()
{
	if (DecisionProfile == nullptr)
	{
		return;
	}

	IntentDefinitions = DecisionProfile->IntentDefinitions;
	InventoryDesireDefinitions = DecisionProfile->InventoryDesireDefinitions;
}

void UAOAIDecisionComponent::SyncRuntimeStatesWithDefinitions()
{
	TSet<FGameplayTag> ValidIntentTags;

	for (const FAOAIDecisionIntentDefinition& Definition : IntentDefinitions)
	{
		if (!Definition.IntentTag.IsValid() || ValidIntentTags.Contains(Definition.IntentTag))
		{
			continue;
		}

		ValidIntentTags.Add(Definition.IntentTag);
		IntentRuntimeStates.FindOrAdd(Definition.IntentTag);
	}

	TArray<FGameplayTag> ExistingIntentTags;
	IntentRuntimeStates.GenerateKeyArray(ExistingIntentTags);

	for (const FGameplayTag& ExistingIntentTag : ExistingIntentTags)
	{
		if (!ValidIntentTags.Contains(ExistingIntentTag))
		{
			IntentRuntimeStates.Remove(ExistingIntentTag);
		}
	}
}

void UAOAIDecisionComponent::SyncInventoryRuntimeStatesWithDefinitions()
{
	TSet<FGameplayTag> ValidActionTags;

	for (const FAOAIInventoryDesireDefinition& Definition : InventoryDesireDefinitions)
	{
		if (!Definition.DesiredTag.IsValid() || ValidActionTags.Contains(Definition.DesiredTag))
		{
			continue;
		}

		ValidActionTags.Add(Definition.DesiredTag);
		InventoryRuntimeStates.FindOrAdd(Definition.DesiredTag);
	}

	TArray<FGameplayTag> ExistingActionTags;
	InventoryRuntimeStates.GenerateKeyArray(ExistingActionTags);

	for (const FGameplayTag& ExistingActionTag : ExistingActionTags)
	{
		if (!ValidActionTags.Contains(ExistingActionTag))
		{
			InventoryRuntimeStates.Remove(ExistingActionTag);
		}
	}
}

// 更新“当前帧库存评估结果”缓存。
// 这个缓存只表达 Evaluator 此刻想做什么，不直接代表已经进入统一队列。
void UAOAIDecisionComponent::SetCurrentEvaluationInventoryDecisionResult(const FAOAIInventoryDecisionResult& NewResult)
{
	if (AreInventoryDecisionResultsEqual(CurrentEvaluationInventoryDecisionResult, NewResult))
	{
		return;
	}

	CurrentEvaluationInventoryDecisionResult = NewResult;
}

// 为即将入队的库存动作保存一份稳定快照。
// 队列条目只持有 PayloadId，真正的库存结果内容存放在这个快照池里。
int32 UAOAIDecisionComponent::StoreInventoryDecisionPayload(const FAOAIInventoryDecisionResult& InventoryDecisionResult)
{
	if (!InventoryDecisionResult.bHasAction || !InventoryDecisionResult.ActionTag.IsValid())
	{
		return INDEX_NONE;
	}

	return InventoryDecisionPayloads.Add(InventoryDecisionResult);
}

// 根据快照编号读回库存决策结果。
// 如果编号无效，调用方必须把这次库存提交视为不可恢复的无效条目。
bool UAOAIDecisionComponent::TryGetInventoryDecisionPayload(int32 PayloadId, FAOAIInventoryDecisionResult& OutResult) const
{
	OutResult = FAOAIInventoryDecisionResult();
	if (!InventoryDecisionPayloads.IsValidIndex(PayloadId))
	{
		return false;
	}

	OutResult = InventoryDecisionPayloads[PayloadId];
	return OutResult.bHasAction;
}

// 压缩库存结果快照池，只保留当前队列仍然引用的条目。
// 这样可以避免旧快照随着评估循环无限累积。
void UAOAIDecisionComponent::CompactInventoryDecisionPayloads()
{
	if (InventoryDecisionPayloads.IsEmpty())
	{
		return;
	}

	TArray<FAOAIInventoryDecisionResult> CompactedPayloads;
	CompactedPayloads.Reserve(DecisionQueue.Num());

	TMap<int32, int32> RemappedPayloadIds;
	for (FAOAIDecisionQueueItem& DecisionItem : DecisionQueue)
	{
		if (DecisionItem.PayloadId == INDEX_NONE)
		{
			continue;
		}

		if (const int32* ExistingPayloadId = RemappedPayloadIds.Find(DecisionItem.PayloadId))
		{
			DecisionItem.PayloadId = *ExistingPayloadId;
			continue;
		}

		if (!InventoryDecisionPayloads.IsValidIndex(DecisionItem.PayloadId))
		{
			DecisionItem.PayloadId = INDEX_NONE;
			continue;
		}

		const int32 NewPayloadId = CompactedPayloads.Add(InventoryDecisionPayloads[DecisionItem.PayloadId]);
		RemappedPayloadIds.Add(DecisionItem.PayloadId, NewPayloadId);
		DecisionItem.PayloadId = NewPayloadId;
	}

	InventoryDecisionPayloads = MoveTemp(CompactedPayloads);
}

void UAOAIDecisionComponent::ResetRecentDamageTracking()
{
	LastHealthEventWorldTimeSeconds = -1.0f;
	RecentDamageEntries.Reset();
	CombatFacts.RecentDamageRatio = 0.0f;
}

void UAOAIDecisionComponent::BindHealthAttributeEventsIfNeeded()
{
	UAbilitySystemComponent* AbilitySystemComponent = ResolveAbilitySystemComponentFromActor(GetOwner());
	if (AbilitySystemComponent == nullptr)
	{
		UnbindHealthAttributeEvents();
		return;
	}

	const UAOHealthAttributeSet* HealthAttributeSet = Cast<UAOHealthAttributeSet>(AbilitySystemComponent->GetAttributeSet(UAOHealthAttributeSet::StaticClass()));
	if (CachedSelfAbilitySystemComponent == AbilitySystemComponent && CachedSelfHealthAttributeSet == HealthAttributeSet)
	{
		return;
	}

	UnbindHealthAttributeEvents();

	CachedSelfAbilitySystemComponent = AbilitySystemComponent;
	CachedSelfHealthAttributeSet = const_cast<UAOHealthAttributeSet*>(HealthAttributeSet);
	if (CachedSelfHealthAttributeSet == nullptr)
	{
		return;
	}

	CachedSelfHealthAttributeSet->OnHealthChange.AddUObject(this, &ThisClass::HandleSelfHealthChanged);
}

void UAOAIDecisionComponent::UnbindHealthAttributeEvents()
{
	if (CachedSelfHealthAttributeSet != nullptr)
	{
		CachedSelfHealthAttributeSet->OnHealthChange.RemoveAll(this);
	}

	CachedSelfAbilitySystemComponent = nullptr;
	CachedSelfHealthAttributeSet = nullptr;
}

void UAOAIDecisionComponent::HandleSelfHealthChanged(AActor* EffectInstigator, AActor* EffectCauser, const FGameplayEffectSpec* EffectSpec, float EffectMagnitude, float OldValue, float NewValue)
{
	const float LostHealth = FMath::Max(0.0f, OldValue - NewValue);
	if (LostHealth <= KINDA_SMALL_NUMBER)
	{
		return;
	}

	const UWorld* World = GetWorld();
	const float CurrentWorldTimeSeconds = World ? World->GetTimeSeconds() : -1.0f;
	LastHealthEventWorldTimeSeconds = CurrentWorldTimeSeconds;

	FAOAIDecisionRecentDamageEntry& Entry = RecentDamageEntries.AddDefaulted_GetRef();
	Entry.WorldTimeSeconds = CurrentWorldTimeSeconds;
	Entry.DamageAmount = LostHealth;
}

UAbilitySystemComponent* UAOAIDecisionComponent::ResolveAbilitySystemComponentFromActor(const AActor* Actor) const
{
	const AActor* ResolvedActor = ResolveDecisionOwnerActor(Actor);
	return ResolvedActor ? UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(const_cast<AActor*>(ResolvedActor)) : nullptr;
}

bool UAOAIDecisionComponent::HasMatchingTag(const AActor* Actor, const FGameplayTag& Tag, bool bExactMatch) const
{
	if (!Actor || !Tag.IsValid())
	{
		return false;
	}

	if (UAbilitySystemComponent* AbilitySystemComponent = ResolveAbilitySystemComponentFromActor(Actor))
	{
		if (bExactMatch)
		{
			FGameplayTagContainer OwnedTags;
			AbilitySystemComponent->GetOwnedGameplayTags(OwnedTags);
			return OwnedTags.HasTagExact(Tag);
		}

		return AbilitySystemComponent->HasMatchingGameplayTag(Tag);
	}

	return false;
}

float UAOAIDecisionComponent::GetAttributeValue(const FGameplayAttribute& Attribute) const
{
	if (CachedSelfAbilitySystemComponent == nullptr || !Attribute.IsValid())
	{
		return 0.0f;
	}

	return CachedSelfAbilitySystemComponent->GetNumericAttribute(Attribute);
}

float UAOAIDecisionComponent::GetRecentDamageRatio(float CurrentWorldTimeSeconds, float WindowSeconds) const
{
	if (CachedSelfHealthAttributeSet == nullptr)
	{
		return 0.0f;
	}

	const float MaxHealth = CachedSelfHealthAttributeSet->GetMaxHealth();
	if (MaxHealth <= KINDA_SMALL_NUMBER)
	{
		return 0.0f;
	}

	const float SafeWindowSeconds = FMath::Max(0.0f, WindowSeconds);
	float TotalRecentDamage = 0.0f;

	for (const FAOAIDecisionRecentDamageEntry& Entry : RecentDamageEntries)
	{
		if (Entry.DamageAmount <= 0.0f)
		{
			continue;
		}

		if (SafeWindowSeconds > 0.0f && CurrentWorldTimeSeconds >= 0.0f && Entry.WorldTimeSeconds >= 0.0f)
		{
			if ((CurrentWorldTimeSeconds - Entry.WorldTimeSeconds) > SafeWindowSeconds)
			{
				continue;
			}
		}

		TotalRecentDamage += Entry.DamageAmount;
	}

	return TotalRecentDamage / MaxHealth;
}

float UAOAIDecisionComponent::GetRecentDamageDebugWindowSeconds() const
{
	float MaxWindowSeconds = 0.0f;
	bool bFoundWindowSetting = false;

	for (const FAOAIDecisionIntentDefinition& Definition : IntentDefinitions)
	{
		if (!Definition.IntentTag.IsValid())
		{
			continue;
		}

		if (Definition.RecentDamageWindowSeconds <= 0.0f)
		{
			return 0.0f;
		}

		MaxWindowSeconds = FMath::Max(MaxWindowSeconds, Definition.RecentDamageWindowSeconds);
		bFoundWindowSetting = true;
	}

	for (const FAOAIInventoryDesireDefinition& Definition : InventoryDesireDefinitions)
	{
		if (!Definition.DesiredTag.IsValid())
		{
			continue;
		}

		if (Definition.RecentDamageWindowSeconds <= 0.0f)
		{
			return 0.0f;
		}

		MaxWindowSeconds = FMath::Max(MaxWindowSeconds, Definition.RecentDamageWindowSeconds);
		bFoundWindowSetting = true;
	}

	return bFoundWindowSetting ? MaxWindowSeconds : 0.0f;
}

void UAOAIDecisionComponent::PruneRecentDamageEntries(float CurrentWorldTimeSeconds)
{
	if (RecentDamageEntries.IsEmpty() || CurrentWorldTimeSeconds < 0.0f)
	{
		return;
	}

	const float MaxWindowSeconds = GetRecentDamageDebugWindowSeconds();
	if (MaxWindowSeconds <= 0.0f)
	{
		return;
	}

	for (int32 Index = RecentDamageEntries.Num() - 1; Index >= 0; --Index)
	{
		const FAOAIDecisionRecentDamageEntry& Entry = RecentDamageEntries[Index];
		if (Entry.WorldTimeSeconds < 0.0f || (CurrentWorldTimeSeconds - Entry.WorldTimeSeconds) > MaxWindowSeconds)
		{
			RecentDamageEntries.RemoveAtSwap(Index);
		}
	}
}

bool UAOAIDecisionComponent::DoesInventoryDecisionResultMatchSubmitted(const FAOAIInventoryDecisionResult& ExecutedDecisionResult) const
{
	if (!CurrentSubmittedInventoryDecisionResult.bHasAction || !CurrentSubmittedInventoryDecisionResult.ActionTag.IsValid())
	{
		return false;
	}

	return CurrentSubmittedInventoryDecisionResult.ActionTag.MatchesTagExact(ExecutedDecisionResult.ActionTag);
}
