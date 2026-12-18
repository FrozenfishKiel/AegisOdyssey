// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/PawnComponent.h"
#include "GameplayTagContainer.h"
#include "AttributeSet.h"
#include "GameplayEffectTypes.h"
#include "Engine/EngineTypes.h"
#include "AegisOdyssey/AOAbilityTypes.h"
#include "AOCharacterCombatManagerComponent.generated.h"

class UGameplayEffect;
struct FAttackedInfo;
class UAbilitySystemComponent;
class UCharacterMovementComponent;
class AAOCharacter;
class AController;
class UAnimMontage;
class UCapsuleComponent;
struct FAOCombatResultMessage;

UENUM()
enum class EAOHitReactLevel : uint8
{
	Ignore,
	Light,
	Heavy
};

USTRUCT(BlueprintType)
struct FAOCombatMagnetWindowConfig
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat Magnet")
	FName WarpTargetName = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat Magnet", meta = (ClampMin = "0.0"))
	float SearchRadius = 300.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat Magnet", meta = (ClampMin = "0.0", ClampMax = "180.0"))
	float SearchHalfAngleDegrees = 45.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat Magnet")
	bool bDrawDebug = false;
};

// 防御结算默认参数集合。
// 这一组值描述的是当前战斗系统里“格挡 / 弹反 / 受击 / 破韧”这一整套默认数值语义，
// 它们都集中放在这里，避免把关键平衡参数散写进各个攻击实现。
USTRUCT(BlueprintType)
struct FAOCombatDefenseConfig
{
	GENERATED_BODY()

	// 正面格挡允许的半角。
	// 例如 70 度表示总共 140 度的正面防御扇区，超出这个角度就不能按格挡解释。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Defense")
	float BlockHalfAngleDegrees = 70.0f;

	// 弹反允许的半角。
	// 默认比格挡更严格，要求玩家更正面对准攻击来源。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Defense")
	float ParryHalfAngleDegrees = 55.0f;

	// 格挡后仍承受的生命伤害比例。伤害结算对所有格挡窗口使用此值，保留属性名以兼容已有角色配置。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Defense", meta = (DisplayName = "Block Damage Multiplier", ClampMin = "0.01", ClampMax = "0.99"))
	float PartialBlockDamageMultiplier = 0.20f;

	// 正常受击时默认扣除的韧性值。
	// 当前项目中的 Stamina 语义是韧性条，不是动作体力条。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Defense")
	float HitStaminaDamage = 20.0f;

	// 格挡成立时默认扣除的韧性值。
	// 设计要求是“受击就扣韧性，但格挡少扣一点”，这里对应的就是那个较小值。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Defense")
	float BlockStaminaDamage = 12.0f;

	// 部分格挡时扣除的体力值。
	// 当前项目中的 Vigor 语义是动作体力条。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Defense")
	float PartialBlockVigorCost = 12.0f;

	// 完全格挡时扣除的体力值。
	// 动画格挡窗口的成功事件携带这个值，生命减伤由同一命中规则决定。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Defense")
	float FullBlockVigorCost = 8.0f;

	// 弹反成立时防守方支付的体力成本。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Defense")
	float ParryVigorCost = 6.0f;

	// 被弹反一方比防守方额外付出的体力。战斗结算把它加到防守方的标准消耗上。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Defense", meta = (ClampMin = "0"))
	float ParryAttackerExtraVigorCost = 2.0f;

	// 弹反对进攻方造成的韧性损失。命中结算扣至零时由进攻方进入破韧。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Defense", meta = (ClampMin = "0"))
	float ParryAttackerStaminaDamage = 8.0f;

	// 进攻方被成功弹反但尚未破韧时，进入受控硬直状态的时长。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Defense")
	float ParriedDurationSeconds = 0.45f;

	// 破韧成立后，角色被锁定在破韧状态中的持续时间。
	// 时间结束时会按当前方案把韧性条直接回满。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Defense")
	float BrokenDurationSeconds = 1.5f;
};

// 战斗命中统一结算组件。
// 当前所有普攻、重击、技能、投射体、AOE 命中，最终都应该从这里进入正式战斗系统主链。
UCLASS(Blueprintable, meta=(BlueprintSpawnableComponent))
class AEGISODYSSEY_API UAOCharacterCombatManagerComponent : public UPawnComponent
{
	GENERATED_BODY()

public:
	// 构造阶段只负责建立组件自身默认状态。
	UAOCharacterCombatManagerComponent(const FObjectInitializer& OI = FObjectInitializer::Get());

public:
	// 统一战斗结算主入口。对有效接触另行发布一次直接受击反馈，周期跳伤不重复发布。
	// 命中采集层只负责把“谁打到了谁”送进来；真正的敌我过滤、防御解释、资源扣除、结果广播都在这里完成。
	void ApplyDamageToTarget(const FAttackedInfo& AttackedInfo);

	// 让拥有者进入被弹反硬直，并把本击实际扣除的韧性告知反应能力。
	// 这只在尚未被直接打空韧性时使用；如果韧性已经被弹反打空，就会直接转进破韧状态。
	void HandleParriedReaction(float StaminaSpent = 0.0f);

	// 让拥有者进入破韧状态。
	// 这里会统一负责：广播破韧结果、上控制锁、打断能力、开启恢复定时器。
	void HandleBrokenState(AActor* InstigatorActor = nullptr, AActor* EffectCauserActor = nullptr, const UObject* SourceObject = nullptr);

	// 生命伤害成立后判定等级并启动共享受击能力；失败时释放受击来源，其他来源仍可限制移动。
	void HandleConfirmedHitReact(const FAOGameplayEffectContext& EffectContext, float FinalDamage);

	// 受击 GA 结束或被取消时清理自己的标签及移动锁，不释放其他控制来源。
	void EndHitReactState();

	// 受击动画进入允许移动窗口时只释放受击持有的移动锁，保留受击状态直到能力结束。
	void ReleaseHitReactMoveLock();

	// 被弹反动画进入允许移动窗口时只释放自己的移动锁，破韧仍可继续限制移动。
	void ReleaseParriedMoveLock();

	// 被弹反 GA 结束或取消时清理自己的反应状态及移动锁；允许移动事件只释放移动锁。
	void EndParriedReaction();

	// 蒙太奇吸附窗口入口。
	// NotifyState 只负责转发窗口事件，真正的目标搜索和 MotionWarping 目标写入都收口到 CombatManager。
	bool BeginCombatMagnetWindow(const FAOCombatMagnetWindowConfig& WindowConfig);

	// 地面普攻起手选择面前的有效目标，返回本次蒙太奇允许的根运动位移比例及调整后的瞄准朝向。
	float ResolveLightAttackApproach(const UAnimMontage& Montage, float StartTime, FName StartSection, FRotator& InOutFacing) const;

	// 蒙太奇吸附窗口结束时移除本次写入的 WarpTarget。
	void EndCombatMagnetWindow(FName WarpTargetName);

	static bool IsCombatMagnetOpponent(const AActor* SourceActor, const AActor* TargetActor);
	static constexpr ECollisionChannel PerfectDodgeOriginChannel = ECC_GameTraceChannel3;
	void SetPerfectDodgeWindow(bool bOpen);

	// 本角色结算防御所用的角度和消耗。AI 只读同一配置来估算自己能否承受下一击。
	const FAOCombatDefenseConfig& GetDefenseConfig() const { return DefenseConfig; }

	// 受击和 AI 行为切换共用。取消允许打断的角色动作，丢弃尚未消费的输入。
	static void InterruptCombatActions(UAbilitySystemComponent* AbilitySystemComponent);

protected:
	// 生命周期入口，目前主要保留给后续初始化扩展。
	virtual void BeginPlay() override;

	// 角色离开世界时清掉反应定时器，并归还本组件仍持有的控制器输入锁。
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

public:
	// 组件 Tick 当前没有主逻辑，保留是为了兼容后续战斗状态扩展。
	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
	                           FActorComponentTickFunction* ThisTickFunction) override;

private:
	// 结束破韧状态，恢复控制并把韧性条按当前方案直接补满。
	void EndBrokenState();

	// 正面来袭才有机会被防住，侧面攻击按各自的防御角度处理。
	// 格挡和弹反都会复用这个角度判定，只是各自使用不同的半角配置。
	bool IsWithinDefenseAngle(const FVector& DefenderForward, const FVector& IncomingDirection, float HalfAngleDegrees) const;

	// 按来源持有或释放移动锁；首个来源暂停移动，最后一个来源离开才恢复本组件取得的控制权。
	void SetOwnerControlLocked(FName SourceId, bool bLocked);

	// 给拥有者增删一组持久状态标签。
	// 通过 SourceId 做来源隔离，避免破韧和被弹反互相覆盖或清错标签。
	void ApplyPersistentControlState(FName SourceId, const FGameplayTagContainer& Tags, bool bApply) const;

	// 受击反应不直接复用全局输入封锁标签。
	// 第一版只锁移动，技能打断和输入限制优先交给受击 GA 自己配置。
	void ApplyHitReactState(const FGameplayTag& StateTag, bool bApply);

	// 从命中上下文里提取“攻击来自哪边”的世界方向。
	// CombatManager 只负责发送受击语义，不在这里拼动画池键。
	FVector ResolveHitReactSourceDirection(const FAOGameplayEffectContext& EffectContext) const;

	// 根据受击级别解析正式受击状态标签。
	FGameplayTag ResolveHitReactStateTag(EAOHitReactLevel HitReactLevel) const;

	// 已有更强受击时拒绝较弱的结果，避免短动作覆盖仍有效的控制状态。
	bool ShouldRejectHitReactLevel(UAbilitySystemComponent* TargetASC, EAOHitReactLevel NewLevel) const;

	// 把正式伤害执行层已经算好的受击强度解释成 Ignore / Light / Heavy。
	EAOHitReactLevel ResolveHitReactLevel(UAbilitySystemComponent* TargetASC, float ResolvedHitReactStrength) const;

	// 解析吸附搜索朝向。
	// 从玩家或 AI 控制器获取水平瞄准方向，无法取得时沿角色当前朝向查找。
	FVector ResolveCombatMagnetSearchForward(const AAOCharacter& OwnerCharacter) const;

	// 为近战辅助挑选无遮挡的扇形内目标，根据距离和瞄准偏差排序。
	AActor* FindBestCombatMagnetTarget(const AAOCharacter& OwnerCharacter, const FAOCombatMagnetWindowConfig& WindowConfig, const FVector& SearchForward) const;

	// 统一复用战斗系统里的“存活”过滤。
	bool IsCombatMagnetTargetAlive(const AActor& CandidateActor) const;

	// 可选调试绘制，只服务参数调试，不参与正式逻辑。
	void DrawCombatMagnetDebug(const AAOCharacter& OwnerCharacter, const FAOCombatMagnetWindowConfig& WindowConfig, const FVector& SearchForward, const AActor* SelectedTarget) const;

	// 向世界级战斗消息总线广播统一结果。
	// CombatManager 自己只负责发布真相，不负责决定谁来显示或怎么显示。
	void BroadcastCombatResult(const FAOCombatResultMessage& Message) const;

	// 统一 GameplayCue 出口。
	// Cue 在当前架构里只消费已经定稿的战斗结果，不参与任何命中真相判断。
	void ExecuteCombatCue(
		UAbilitySystemComponent* AbilitySystemComponent,
		const FGameplayTag& CueTag,
		const FGameplayEffectContextHandle* EffectContextHandle,
		const FHitResult* HitResult,
		AActor* InstigatorActor,
		AActor* EffectCauserActor,
		UObject* SourceObject,
		float RawMagnitude) const;

	// 某些正式战斗结果不走伤害 GE 上下文，这里统一补一个最小 CombatEffectContext 给 Cue 层分流用。
	FGameplayEffectContextHandle BuildCombatCueEffectContext(
		AActor* InstigatorActor,
		AActor* EffectCauserActor,
		UObject* SourceObject,
		const FHitResult* HitResult,
		const FGameplayTag& AttackTag,
		const FGameplayTag& SkillTag,
		const FGameplayTag& WeaponTag,
		const FGameplayTagContainer& DamageTypeTags,
		bool bIsCritical,
		bool bWasBlocked,
		bool bWasParried,
		bool bHitInvulnerability,
		bool bTargetBroken) const;

private:
	// 当前仍要求禁用移动的战斗来源。反应入口加入、允许移动或结束时移除，同一来源重入不累加。
	TSet<FName> ControlLockSources;

	// 本组件实际加过一次输入锁的控制器。最后一个来源离开时只向它归还一次，保留其他系统的计数。
	TWeakObjectPtr<AController> ControlLockedController;

	// 首次战斗锁介入前的移动模式；解锁仅在仍为 MOVE_None 且存活时恢复，避免把空中受击改成行走。
	EMovementMode MovementModeBeforeControlLock = MOVE_None;

	// 首次锁定前自定义移动模式的子类型，与原移动模式一起保存和恢复。
	uint8 CustomMovementModeBeforeControlLock = 0;

	// 当前战斗系统默认使用的防御语义与数值配置。
	UPROPERTY(EditDefaultsOnly, Category = "AO|Combat Defense")
	FAOCombatDefenseConfig DefenseConfig;

	UPROPERTY(Transient)
	TObjectPtr<UCapsuleComponent> PerfectDodgeOrigin;
	bool bReportedPerfectDodge = false;

	// 拥有者当前是否正处于“被弹反后的短暂硬直”状态。
	// 这是一个控制态，不等于破韧。
	UPROPERTY()
	bool bIsParriedReacting = false;

	// 拥有者当前是否处于破韧状态。
	// 破韧当前只承担“失衡 / 受控”语义，不应阻止后续命中继续进入正式战斗结算。
	UPROPERTY()
	bool bIsBroken = false;

	// 结束破韧并回满韧性的定时器。
	FTimerHandle BrokenStateTimerHandle;
};
