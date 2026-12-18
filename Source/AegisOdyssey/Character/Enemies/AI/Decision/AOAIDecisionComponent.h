// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "AegisOdyssey/Character/Enemies/AI/Decision/AOAIDecisionTypes.h"
#include "AegisOdyssey/Character/Enemies/AI/Decision/Inventory/AOAIInventoryDecisionTypes.h"
#include "Components/PawnComponent.h"
#include "Containers/RingBuffer.h"
#include "AOAIDecisionComponent.generated.h"

class AActor;
class UAbilitySystemComponent;
class UAOAIDecisionProfile;
class UAOHealthAttributeSet;
class UAOAbilitySystem;

struct FGameplayEffectSpec;

// 来自 ASC 的一次技能尝试。评估器仅在短时间窗口内读取这些事实。
struct FAOAISkillAttempt
{
	// 发生尝试的技能实例，用于将相同类别的不同技能分开统计。
	TWeakObjectPtr<const UAOSkillInstance> SkillInstance;

	// 结果产生时的世界时间，技能评分读取它来衰减此次尝试的影响。
	float WorldTimeSeconds = 0.0f;

	// GAS 是否真的完成技能提交。行为接下请求时不写这份记录。
	bool bCommitted = false;

	// GAS 拒绝激活时报告的标签，保留观察时的真实原因。
	FGameplayTagContainer FailureReason;
};

DECLARE_MULTICAST_DELEGATE_OneParam(FOnAISubmittedInventoryDecisionChanged, const FAOAIInventoryDecisionResult&);

USTRUCT(BlueprintType)
struct FAOAIDecisionDebugSnapshot
{
	GENERATED_BODY()

	// 当前调试面板是否已经锁定到一个 AI 决策组件。
	UPROPERTY(VisibleAnywhere, Category = "Runtime")
	bool bIsTrackingAI = false;

	// 当前被观察 AI 的显示名。
	UPROPERTY(VisibleAnywhere, Category = "Runtime")
	FName TrackedActorName = NAME_None;

	// 当前统一决策队列中的条目数量。
	UPROPERTY(VisibleAnywhere, Category = "Runtime")
	int32 DecisionQueueCount = 0;
	UPROPERTY(VisibleAnywhere, Category = "Runtime")
	FGameplayTag SelectedIntentTag;
	UPROPERTY(VisibleAnywhere, Category = "Runtime")
	bool bHasCurrentEvaluationInventoryDecision = false;
	UPROPERTY(VisibleAnywhere, Category = "Runtime")
	FGameplayTag CurrentEvaluationInventoryActionTag;

	// 当前队首待提交决策标签。
	UPROPERTY(VisibleAnywhere, Category = "Runtime")
	FGameplayTag CurrentQueuedDecisionTag;
	UPROPERTY(VisibleAnywhere, Category = "Runtime")
	FGameplayTag CurrentSubmittedDecisionTag;
	UPROPERTY(VisibleAnywhere, Category = "Runtime")
	FGameplayTag LastSubmittedDecisionTag;

	// 当前是否存在已经正式提交给执行层的库存决策结果。
	UPROPERTY(VisibleAnywhere, Category = "Runtime")
	bool bHasCurrentSubmittedInventoryDecision = false;

	// 当前已经正式提交给执行层的库存决策结果快照。
	UPROPERTY(VisibleAnywhere, Category = "Runtime")
	FAOAIInventoryDecisionResult CurrentSubmittedInventoryDecision;
	UPROPERTY(VisibleAnywhere, Category = "Runtime")
	float PendingSubmitDelaySeconds = -1.0f;
};

USTRUCT(BlueprintType)
struct FAOAIDecisionIntentRuntimeState
{
	GENERATED_BODY()

	// 本轮意图的整数欲望，战斗评估器写入并用于计算最终分。
	UPROPERTY(VisibleAnywhere, Category = "Runtime")
	int32 Desire = 0;

#if WITH_EDITOR
	// 最近一段连续防御欲望最后出现的世界时间。只服务于编辑器回看；换目标或重置时丢弃。
	float LastDefenseCueTime = -1.0f;
	// 这一段观察中出现过的最高欲望。短于面板刷新周期的准备动作也能被看见。
	int32 PeakDefenseDesire = 0;
	// 同一段观察中实际进入选优的最高分。与欲望分开记录，使未获得出手资格的准备可辨认。
	int32 PeakDefenseScore = 0;
#endif

	// 本轮交手给普攻欲望带来的点数。评估器写入，连按任务和调试面板读取同一个结果。
	UPROPERTY(VisibleAnywhere, Category = "Runtime")
	int32 HitExchangeDesire = 0;

	// 本轮意图的非负整数分，决策按它选择候选。
	UPROPERTY(VisibleAnywhere, Category = "Runtime")
	int32 Score = 0;

	// 该意图上一次正式进入执行链的时间。
	UPROPERTY(VisibleAnywhere, Category = "Runtime")
	float LastExecutedTime = -1.0f;
};

USTRUCT()
struct FAOAIDecisionRecentDamageEntry
{
	GENERATED_BODY()

	// 这次受击记录发生时的世界时间。
	UPROPERTY()
	float WorldTimeSeconds = -1.0f;

	// 这次受击记录对应的伤害量。
	UPROPERTY()
	float DamageAmount = 0.0f;
};

UCLASS(Blueprintable, Meta = (BlueprintSpawnableComponent))
class AEGISODYSSEY_API UAOAIDecisionComponent : public UPawnComponent
{
	GENERATED_BODY()

public:
	// 随角色建立决策组件，以便该角色拥有自己的意图缓存与观察记录。
	UAOAIDecisionComponent(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	// 从 Actor 或 Controller 反查其实际使用的 AI 决策组件。
	UFUNCTION(BlueprintPure, Category = "AO|AI|Decision")
	static UAOAIDecisionComponent* FindAIDecisionComponent(const AActor* Actor);

	// 确保当前配置已经从 DecisionProfile 同步到组件缓存。
	void EnsureDecisionDefinitionsInitialized();

	// 读取当前战斗意图定义列表，供战斗 Evaluator 自行评估。
	const TArray<FAOAIDecisionIntentDefinition>& GetIntentDefinitions();

	// 读取当前库存动作定义列表，供库存 Evaluator 自行评估。
	const TArray<FAOAIInventoryDesireDefinition>& GetInventoryDesireDefinitions();

	// 读取当前缓存的战斗意图运行时状态。
	const TMap<FGameplayTag, FAOAIDecisionIntentRuntimeState>& GetIntentRuntimeStates() const { return IntentRuntimeStates; }

	// 读取当前缓存的库存动作运行时状态。
	const TMap<FGameplayTag, FAOAIInventoryDecisionRuntimeState>& GetInventoryRuntimeStates() const { return InventoryRuntimeStates; }

	// 每轮评估刷新 ASC 的观察监听，并清理独立的受伤统计数据，供评分读取。
	void RefreshObservationContext();

	// 提交配置选中的技能。在行为侧现有请求数未到上限时交给它持有。
	bool TrySubmitSkillDecision(const FAOAIDecisionIntentDefinition& Definition, UAOSkillInstance& Skill);

	// 评估器读取实际尝试，避免把排队和等待期间误算成重复发动。
	const TRingBuffer<FAOAISkillAttempt>& GetRecentSkillAttempts() const { return RecentSkillAttempts; }

	// 评估技能时读取重复扣分的衰减时长。零表示关闭技能尝试的重复扣分。
	float GetSkillAttemptScoreWindowSeconds() const { return SkillAttemptMemoryWindowSeconds; }

	// 目标的技能系统标签供响应因子判断，目标未就绪时按未命中处理。
	bool HasMatchingTag(const AActor* Actor, const FGameplayTag& Tag, bool bExactMatch) const;

	// 当前是否有空闲的共享防御能力，且角色动作允许举挡。评分和行为在各自的执行时刻复核。
	bool CanStartDefense() const;
	// 汇总短窗内实际打在自己身上的次数和直接损血，压力成立时返回最后一击的记忆位置和来源。
	AActor* GetEscapePressure(float Now, FVector& OutOrigin, int32& OutHits, float& OutLossRatio) const;
	// 选优和按键时检查自己是否还在翻滚或连滚后的休整期。
	bool CanPressRoll(float Now) const;
	// 只有共享能力实际进入翻滚才记下时刻，避免失败的按键吞掉下一次机会。
	void RecordStartedRoll(float Now);

	// 最近被自己实际挡下的这一名对手的打击经过了多少秒。无匹配记录时返回最大值，供持挡判断。
	float GetGuardContactAge(const AActor* Opponent, float Now) const;

	// 读取当前缓存 ASC 上的属性值。
	float GetAttributeValue(const FGameplayAttribute& Attribute) const;

	// 按给定时间窗口读取 RecentDamage 比例。
	float GetRecentDamageRatio(float CurrentWorldTimeSeconds, float WindowSeconds) const;

	// 读取与指定目标的有效交手，返回近期连续命中的加分，或反击后仍未恢复的扣分。
	int32 GetHitExchangeDesire(const AActor* Target, float Now, const FAOAIDecisionIntentDefinition& Definition) const;

	// 读取当前缓存的战斗事实。
	const FAOAIDecisionCombatFacts& GetCombatFacts() const { return CombatFacts; }

	// 缓存战斗 Evaluator 计算出的事实、意图评分和战术态。
	void CacheCombatEvaluation(
		float CurrentWorldTimeSeconds,
		const FAOAIDecisionCombatFacts& InCombatFacts,
		const TMap<FGameplayTag, FAOAIDecisionIntentRuntimeState>& InIntentRuntimeStates,
		const FGameplayTag& InSelectedIntentTag,
		const FAOAIDecisionTacticalState& InTacticalState);

	// 缓存库存 Evaluator 计算出的事实、候选汇总和最新评估结果。
	void CacheInventoryEvaluation(
		float CurrentWorldTimeSeconds,
		const FAOAIInventoryDecisionFacts& InInventoryDecisionFacts,
		const TMap<FGameplayTag, FAOAIInventoryDecisionRuntimeState>& InInventoryRuntimeStates,
		const FAOAIInventoryDecisionResult& InEvaluationInventoryDecisionResult);

	// 回写一个已经进入执行链的主意图，用于节奏与重复惩罚统计。
	UFUNCTION(BlueprintCallable, Category = "AO|AI|Decision")
	bool CommitExecutedIntent(FGameplayTag ExecutedIntentTag, float CurrentWorldTimeSeconds = -1.0f);

	// 回写一个已经正式执行的库存动作，用于库存动作节奏与重复统计。
	UFUNCTION(BlueprintCallable, Category = "AO|AI|Decision")
	bool CommitExecutedInventoryAction(const FAOAIInventoryDecisionResult& ExecutedDecisionResult, float CurrentWorldTimeSeconds = -1.0f);

	// 清除本轮意图、观察记录与等待中的技能请求，解除本轮技能反馈订阅。
	UFUNCTION(BlueprintCallable, Category = "AO|AI|Decision")
	void ResetDecisionState();

	// 读取最近一次正式执行的主意图标签。
	UFUNCTION(BlueprintPure, Category = "AO|AI|Decision")
	FGameplayTag GetLastExecutedIntentTag() const { return LastExecutedIntentTag; }

	// 读取当前连续重复执行同一主意图的次数。
	UFUNCTION(BlueprintPure, Category = "AO|AI|Decision")
	int32 GetRepeatedIntentCount() const { return RepeatedIntentCount; }

	// 决策读取对应队列中仍保留的同类执行次数，作为本轮重复扣分的依据。
	int32 CountRecentActionExecutions(FGameplayTag ActionTag, bool bInventoryAction = false) const;

	// 按意图查询本轮整数欲望和分数。缺少记录时输出零并返回失败。
	UFUNCTION(BlueprintPure, Category = "AO|AI|Decision")
	bool GetIntentRuntimeMetrics(FGameplayTag IntentTag, int32& OutDesire, int32& OutScore) const;

	// 写入待执行动作方向，供后续任务读取。
	UFUNCTION(BlueprintCallable, Category = "AO|AI|Decision")
	void SetPendingActionDirection(FVector InWorldDirection, float ProbeDistance = 0.0f);
	// 上次行为用于检验退路的距离，重试沿用同一角色的配置。
	float GetPendingEscapeProbeDistance() const { return PendingEscapeProbeDistance; }

	// 清空待执行动作方向。
	UFUNCTION(BlueprintCallable, Category = "AO|AI|Decision")
	void ClearPendingActionDirection();

	// 读取待执行动作方向。
	UFUNCTION(BlueprintPure, Category = "AO|AI|Decision")
	bool GetPendingActionDirection(FVector& OutWorldDirection) const;

	// 以简单标签形式创建并入队一个决策条目。
	UFUNCTION(BlueprintCallable, Category = "AO|AI|Decision|Queue")
	bool EnqueueDecisionTag(FGameplayTag DecisionTag, float CurrentWorldTimeSeconds);

	// 将完整决策条目压入统一提交队列。
	UFUNCTION(BlueprintCallable, Category = "AO|AI|Decision|Queue")
	bool EnqueueDecisionItem(const FAOAIDecisionQueueItem& DecisionItem);

	// 把当前评估结果投影为正式队列条目，并尝试按时间窗提交队首。
	UFUNCTION(BlueprintCallable, Category = "AO|AI|Decision|Queue")
	void SubmitCurrentDecisionOutputs(float CurrentWorldTimeSeconds);

	// 在允许提交时弹出并返回队列头部条目。
	UFUNCTION(BlueprintCallable, Category = "AO|AI|Decision|Queue")
	bool TrySubmitNextDecision(float CurrentWorldTimeSeconds, FAOAIDecisionQueueItem& OutSubmittedDecision);

	// 读取当前队列长度。
	UFUNCTION(BlueprintPure, Category = "AO|AI|Decision|Queue")
	int32 GetDecisionQueueCount() const { return DecisionQueue.Num(); }

	// 当前是否存在待提交标签。
	UFUNCTION(BlueprintPure, Category = "AO|AI|Decision|Queue")
	bool HasPendingDecisionTag() const;

	// 读取当前队首标签。
	UFUNCTION(BlueprintPure, Category = "AO|AI|Decision|Queue")
	FGameplayTag GetCurrentQueuedDecisionTag() const;

	// 读取下一次允许提交的时间点。
	UFUNCTION(BlueprintPure, Category = "AO|AI|Decision|Queue")
	float GetNextQueuedDecisionSubmitTimeSeconds() const { return NextDecisionSubmitTimeSeconds; }

	// 行为分支据此选择状态。短时威胁反应读取当前评分，持续行动可以消费排队的意图。
	UFUNCTION(BlueprintPure, Category = "AO|AI|Decision|Queue")
	bool MatchesCurrentDecisionTag(FGameplayTag DecisionTag) const;

	// 读取当前正式提交中的决策标签。
	UFUNCTION(BlueprintPure, Category = "AO|AI|Decision|Queue")
	FGameplayTag GetCurrentSubmittedDecisionTag() const { return CurrentSubmittedDecisionTag; }

	// 读取最近一次正式提交过的决策标签。
	UFUNCTION(BlueprintPure, Category = "AO|AI|Decision|Queue")
	FGameplayTag GetLastSubmittedDecisionTag() const { return LastSubmittedDecisionTag; }

	// 当前是否存在正式提交中的决策标签。
	UFUNCTION(BlueprintPure, Category = "AO|AI|Decision|Queue")
	bool HasCurrentSubmittedDecisionTag() const { return CurrentSubmittedDecisionTag.IsValid(); }

	// 读取当前正式提交中的库存决策结果。
	UFUNCTION(BlueprintPure, Category = "AO|AI|Decision|Queue")
	bool GetCurrentSubmittedInventoryDecisionResult(FAOAIInventoryDecisionResult& OutResult) const;

	// 读取最近一次正式提交过的库存决策结果。
	UFUNCTION(BlueprintPure, Category = "AO|AI|Decision|Queue")
	bool GetLastSubmittedInventoryDecisionResult(FAOAIInventoryDecisionResult& OutResult) const;

	// 读取当前最新的库存评估结果。这是 Evaluator 缓存，不是队列或已提交结果。
	UFUNCTION(BlueprintPure, Category = "AO|AI|InventoryDecision")
	bool GetCurrentEvaluationInventoryDecisionResult(FAOAIInventoryDecisionResult& OutResult) const;

	// 读取当前缓存的库存评估事实。
	UFUNCTION(BlueprintPure, Category = "AO|AI|InventoryDecision")
	const FAOAIInventoryDecisionFacts& GetInventoryDecisionFacts() const { return InventoryDecisionFacts; }

	// 读取库存动作执行记忆。
	UFUNCTION(BlueprintPure, Category = "AO|AI|InventoryDecision")
	const FAOAIInventoryDecisionExecutionRecord& GetInventoryDecisionExecutionRecord() const { return InventoryDecisionExecutionRecord; }

	// 读取当前缓存的战术态。
	UFUNCTION(BlueprintPure, Category = "AO|AI|Decision")
	const FAOAIDecisionTacticalState& GetTacticalState() const { return TacticalState; }

	// 正式提交库存结果变更事件。
	FOnAISubmittedInventoryDecisionChanged& OnSubmittedInventoryDecisionChanged() { return SubmittedInventoryDecisionChangedEvent; }

	// 构建当前 AI 决策组件的调试快照。
	// 这份快照只用于调试观察层，不参与正式执行语义。
	UFUNCTION(BlueprintPure, Category = "AO|AI|Decision|Debug")
	bool BuildDebugSnapshot(FAOAIDecisionDebugSnapshot& OutDebugSnapshot) const;

	// 测试专用：直接写入一份已提交库存决策结果，供 ViewModel / HUD 调试链路验证使用。
	void SetDebugSubmittedInventoryDecisionResultForTests(const FAOAIInventoryDecisionResult& InSubmittedInventoryDecisionResult);

protected:
	// 生命周期开始时绑定自身生命变化，服务器另外观察正式战斗结算。
	void BeginPlay() override;

	// 生命周期结束时解除交手结算、生命变化和技能结果监听，防止实例销毁后继续写入。
	void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	// 从实际攻击接触收集对手、来处与直接掉血；周期跳伤和数值改写不会进入这个入口。
	void ObserveHitExchange(AActor* Attacker, AActor* Victim, float HealthLoss, bool bBlocked);

	// 随角色的 ASC 变化更新监听。传空时撤销当前监听。
	void ObserveSkillAttempts(UAOAbilitySystem* AbilitySystem);

	// 接收实际技能结果，保存它的时刻和结果，供评估器在技能冷却之外评分。
	void HandleSkillAttempt(const UAOSkillInstance& Skill, bool bCommitted, const FGameplayTagContainer& FailureReason);

	// 确保配置定义和运行时状态已经按当前 DecisionProfile 初始化。
	void EnsureIntentDefinitionsInitialized();

	// 按需从 DecisionProfile 同步配置。
	void ApplyDecisionProfileIfNeeded();

	// 按当前意图定义重建运行时状态表。
	void SyncRuntimeStatesWithDefinitions();

	// 按当前库存动作定义重建运行时状态表。
	void SyncInventoryRuntimeStatesWithDefinitions();

	// 服务端负责提交决策，以免客户端也为同一角色添加请求。
	bool HasDecisionQueueAuthority() const;

	// 根据随机时间窗安排下一次队列提交时刻。
	void ScheduleNextDecisionSubmitTime(float CurrentWorldTimeSeconds);

	// 持续行动可以排队。短时反应依赖当前威胁，技能由行为持有，因此两者都跳过常规队列。
	FGameplayTag BuildCurrentIntentDecisionTag() const;

	// 将当前库存决策映射成统一队列条目。
	bool BuildCurrentInventoryDecisionItem(float CurrentWorldTimeSeconds, FAOAIDecisionQueueItem& OutDecisionItem) const;

	// 当队列条目代表库存动作时，回查其对应的库存决策结果。
	bool TryResolveInventoryDecisionResultForQueuedItem(const FAOAIDecisionQueueItem& DecisionItem, FAOAIInventoryDecisionResult& OutResult) const;

	// 判断两个队列条目是否可视为同一决策，避免重复排队。
	bool IsQueuedDecisionEquivalent(const FAOAIDecisionQueueItem& ExistingItem, const FAOAIDecisionQueueItem& CandidateItem) const;

	// 更新最新的库存评估结果缓存。
	void SetCurrentEvaluationInventoryDecisionResult(const FAOAIInventoryDecisionResult& NewResult);

	// 为库存队列条目保存一份结果快照。
	int32 StoreInventoryDecisionPayload(const FAOAIInventoryDecisionResult& InventoryDecisionResult);

	// 读取指定快照编号对应的库存决策结果。
	bool TryGetInventoryDecisionPayload(int32 PayloadId, FAOAIInventoryDecisionResult& OutResult) const;

	// 清理已经不再被引用的库存快照。
	void CompactInventoryDecisionPayloads();

	// 清空最近受击统计缓存。
	void ResetRecentDamageTracking();

	// 绑定自身生命值变化监听，用于 RecentDamage 统计。
	void BindHealthAttributeEventsIfNeeded();

	// 解绑自身生命值变化监听。
	void UnbindHealthAttributeEvents();

	// 记录受击事件，供 RecentDamage 因子评估使用。
	void HandleSelfHealthChanged(AActor* EffectInstigator, AActor* EffectCauser, const FGameplayEffectSpec* EffectSpec, float EffectMagnitude, float OldValue, float NewValue);

	// 从指定 Actor 上解析 AbilitySystemComponent。
	UAbilitySystemComponent* ResolveAbilitySystemComponentFromActor(const AActor* Actor) const;

	// 计算调试显示所使用的最大 RecentDamage 统计窗口。
	float GetRecentDamageDebugWindowSeconds() const;

	// 清理超出调试窗口的旧受击记录。
	void PruneRecentDamageEntries(float CurrentWorldTimeSeconds);

	// 只在回写对应当前库存结果时记账，避免旧动作覆盖新一轮提交。
	bool DoesInventoryDecisionResultMatchSubmitted(const FAOAIInventoryDecisionResult& ExecutedDecisionResult) const;

private:
	// 当前帧用于决策的战斗事实。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "AO|AI|Decision|Facts", meta = (AllowPrivateAccess = true))
	FAOAIDecisionCombatFacts CombatFacts;

	// 统一决策配置资产。
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AO|AI|Decision|Config", meta = (AllowPrivateAccess = true))
	TObjectPtr<const UAOAIDecisionProfile> DecisionProfile = nullptr;

	// 战斗意图定义表。
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AO|AI|Decision|Config", meta = (AllowPrivateAccess = true))
	TArray<FAOAIDecisionIntentDefinition> IntentDefinitions;

	// 库存动作定义表。
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AO|AI|InventoryDecision|Config", meta = (AllowPrivateAccess = true))
	TArray<FAOAIInventoryDesireDefinition> InventoryDesireDefinitions;

	// 战斗意图运行时状态缓存。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "AO|AI|Decision|Runtime", meta = (AllowPrivateAccess = true))
	TMap<FGameplayTag, FAOAIDecisionIntentRuntimeState> IntentRuntimeStates;

	// 库存动作运行时状态缓存。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "AO|AI|InventoryDecision|Runtime", meta = (AllowPrivateAccess = true))
	TMap<FGameplayTag, FAOAIInventoryDecisionRuntimeState> InventoryRuntimeStates;

	// 当前战术态缓存。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "AO|AI|Decision|Runtime", meta = (AllowPrivateAccess = true))
	FAOAIDecisionTacticalState TacticalState;

	// 当前帧评估出的主意图。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "AO|AI|Decision|Runtime", meta = (AllowPrivateAccess = true))
	FGameplayTag SelectedIntentTag;

	// 最近一次正式执行过的主意图。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "AO|AI|Decision|Runtime", meta = (AllowPrivateAccess = true))
	FGameplayTag LastExecutedIntentTag;

	// 连续重复执行同一主意图的次数。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "AO|AI|Decision|Runtime", meta = (AllowPrivateAccess = true))
	int32 RepeatedIntentCount = 0;

	// 库存评估事实缓存。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "AO|AI|InventoryDecision|Runtime", meta = (AllowPrivateAccess = true))
	FAOAIInventoryDecisionFacts InventoryDecisionFacts;


	// 当前最新的库存评估结果缓存。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "AO|AI|InventoryDecision|Runtime", meta = (AllowPrivateAccess = true))
	FAOAIInventoryDecisionResult CurrentEvaluationInventoryDecisionResult;

	// 库存动作执行记忆。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "AO|AI|InventoryDecision|Runtime", meta = (AllowPrivateAccess = true))
	FAOAIInventoryDecisionExecutionRecord InventoryDecisionExecutionRecord;

	// 统一决策提交队列。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "AO|AI|Decision|Queue", meta = (AllowPrivateAccess = true))
	TArray<FAOAIDecisionQueueItem> DecisionQueue;

	// 库存决策条目的快照池，避免入队结果被后续评估覆盖。
	UPROPERTY(Transient)
	TArray<FAOAIInventoryDecisionResult> InventoryDecisionPayloads;

	// 队列下一次允许提交的时间。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "AO|AI|Decision|Queue", meta = (AllowPrivateAccess = true))
	float NextDecisionSubmitTimeSeconds = -1.0f;

	// 当前已经正式提交到主链的决策标签。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "AO|AI|Decision|Queue", meta = (AllowPrivateAccess = true))
	FGameplayTag CurrentSubmittedDecisionTag;

	// 最近一次正式提交过的决策标签。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "AO|AI|Decision|Queue", meta = (AllowPrivateAccess = true))
	FGameplayTag LastSubmittedDecisionTag;

	// 当前正式提交中的库存决策结果。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "AO|AI|Decision|Queue", meta = (AllowPrivateAccess = true))
	FAOAIInventoryDecisionResult CurrentSubmittedInventoryDecisionResult;

	// 最近一次正式提交过的库存决策结果。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "AO|AI|Decision|Queue", meta = (AllowPrivateAccess = true))
	FAOAIInventoryDecisionResult LastSubmittedInventoryDecisionResult;

	// 统一决策队列的随机提交时间窗。
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AO|AI|Decision|Queue", meta = (AllowPrivateAccess = true, ClampMin = "0.0", UIMin = "0.0"))
	FVector2D DecisionSubmitIntervalRangeSeconds = FVector2D(0.2f, 0.4f);

	// 正式提交库存结果变更事件。
	FOnAISubmittedInventoryDecisionChanged SubmittedInventoryDecisionChangedEvent;

	// 缓存的自身 ASC。
	UPROPERTY(Transient)
	TObjectPtr<UAbilitySystemComponent> CachedSelfAbilitySystemComponent = nullptr;

	// 缓存的自身生命属性集。
	UPROPERTY(Transient)
	TObjectPtr<UAOHealthAttributeSet> CachedSelfHealthAttributeSet = nullptr;

	// 最近一次生命值事件发生的世界时间。
	UPROPERTY(Transient)
	float LastHealthEventWorldTimeSeconds = -1.0f;

	// 最近受击记录。
	UPROPERTY(Transient)
	TArray<FAOAIDecisionRecentDamageEntry> RecentDamageEntries;

	// 技能重复扣分衰减至零的游戏秒数。仅评分读取，保留成员名供已有蓝图配置继续加载。
	UPROPERTY(EditDefaultsOnly, Category = "AO|AI|Skill", meta = (ClampMin = "0.0", DisplayName = "Skill Attempt Score Window Seconds"))
	float SkillAttemptMemoryWindowSeconds = 4.0f;

	// 当前观察技能结果的 ASC。更换或结束角色生命周期时用它解绑。
	TWeakObjectPtr<UAOAbilitySystem> ObservedSkillAbilitySystem;

	// 实际技能尝试，按发生顺序留存。结果回调追加，技能评分读取身份与时刻。
	TRingBuffer<FAOAISkillAttempt> RecentSkillAttempts;

	// 普通战斗中实际执行的动作标签。行为回写，决策统计仍在队列里的同类标签。
	TRingBuffer<FGameplayTag> RecentIntentExecutions;

	// 成功执行的库存动作标签。库存行为回写，库存决策单独统计它们的重复次数。
	TRingBuffer<FGameplayTag> RecentInventoryExecutions;

	// 一次有效扣血的对手、方向和时刻。观察层写入，评估器用它区分主动命中和被反打。
	struct FRecentHitExchange
	{
		// 本次交手的对方。弱引用允许目标离开关卡时正常释放。
		TWeakObjectPtr<AActor> Target;
		// 战斗结算发生的游戏秒数，攻击评分读取它来判断反击恢复和连中的影响。
		float WorldTimeSeconds;
		// 当前目标是否打中了自己。反击结束该目标之前的连中记录。
		bool bReceivedHit;
		// 本次直接损失占受击者生命上限的比例，压力读取它来识别短时重创。
		float LossRatio;
		// 被挡下的打击也会形成压迫，但不能作为普攻打穿防御的反馈。
		bool bBlocked;
		// 接触发生时攻击者所在的位置。看不见攻击者时只用当时的来向脱身。
		FVector Origin;
	};

	// 自己与对手的近期真实命中。满额时淘汰最旧记录，战斗重置时清空。
	TRingBuffer<FRecentHitExchange> RecentHitExchanges;

	// 连续攻击的观察时长，单位为秒；超过时间的命中不能累积压力。
	UPROPERTY(EditDefaultsOnly, Category="AI|Escape", meta=(ClampMin="0.1", Units="s"))
	float ImpactWindow = 1.6f;
	// 这段时间内需要承受几次攻击接触，才值得为脱身放弃进攻位置。
	UPROPERTY(EditDefaultsOnly, Category="AI|Escape", meta=(ClampMin="1"))
	int32 EscapeHitCount = 2;
	// 直接命中带走的最大生命比例达到此值时，单次重创也足以触发脱险。
	UPROPERTY(EditDefaultsOnly, Category="AI|Escape", meta=(ClampMin="0.01", ClampMax="1"))
	float EscapeHealthLoss = 0.20f;
	// 两次成功翻滚后，从第二次开始休整的秒数；一次落空的按键不消耗这份预算。
	UPROPERTY(EditDefaultsOnly, Category="AI|Escape", meta=(ClampMin="0.1", Units="s"))
	float RollRecoverySeconds = 2.5f;
	// 最近成功起滚的时间，用于消费旧压力，下一次连按需要更新的威胁。
	float LastRollStart = -1.0f;
	// 从第二次起滚算起，下一次允许补按的世界时刻。重置战斗时清空。
	float RollRestUntil = -1.0f;

	// 最近被本角色格挡的对手。只有结算回报能写入，换对手时这条记忆不能维持防御。
	TWeakObjectPtr<AActor> LastBlockedOpponent;
	// 最近一次真实挡住该对手的世界时刻。用于短暂衔接两次挥动之间的空隙，重置战斗时一并失效。
	float LastBlockTime = -1.0f;

	// 待执行方向对应的净空距离，首次选路写入，补按时按同样距离重新核对。
	float PendingEscapeProbeDistance = 0.0f;
	// 行为选择的世界方向。成功进入共享移动动作后清空，无法启动时留给同一轮重试。
	UPROPERTY(Transient)
	FVector PendingActionDirection = FVector::ZeroVector;

	// 当前是否存在有效的待执行动作方向。
	UPROPERTY(Transient)
	bool bHasPendingActionDirection = false;

	// 最近一次战斗 Evaluator 完成缓存回写的时间。
	UPROPERTY(Transient)
	float LastCombatEvaluationTimeSeconds = -1.0f;

	// 最近一次库存 Evaluator 完成缓存回写的时间。
	UPROPERTY(Transient)
	float LastInventoryEvaluationTimeSeconds = -1.0f;

	// 最近一次已经完成统一提交尝试的评估时间。
	UPROPERTY(Transient)
	float LastSubmissionEvaluationTimeSeconds = -1.0f;
};
