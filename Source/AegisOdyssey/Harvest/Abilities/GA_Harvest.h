#pragma once

#include "CoreMinimal.h"
#include "Abilities/Tasks/AbilityTask.h"
#include "AegisOdyssey/AbilitySystem/Abilities/Attack/Combat/AOMeleeWeaponTrace.h"
#include "AegisOdyssey/AbilitySystem/Abilities/AOGameplayAbility.h"
#include "AegisOdyssey/Harvest/Core/AOHarvestTypes.h"
#include "GA_Harvest.generated.h"

class UAbilityTask_PlayMontageAndWait;
class UAbilityTask_WaitInputRelease;
class UAnimMontage;
class UMeshComponent;
class UAOHarvestableDefinition;
struct FGameplayCueParameters;
struct FAOInventoryReceiveBatch;
struct FAOItemCatalogRow;

UCLASS()
class AEGISODYSSEY_API UGA_Harvest : public UAOGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_Harvest(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	// 按原能力规则检查起手。执行派工的角色还需要有效目标及作业状态发出的工具输入。
	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayTagContainer* SourceTags = nullptr, const FGameplayTagContainer* TargetTags = nullptr,
		FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;
	// 消费状态树传入的工具和动作，建立本次挥击的输入、命中及播放任务。
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	// 结束所有本次动作的任务并清除命中窗和工具快照，避免影响下一次装备或出手。
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

protected:
	UFUNCTION()
	void OnInputReleased(float TimeHeld);

	UFUNCTION()
	void OnMontageCompleted();

	UFUNCTION()
	void OnMontageBlendedOut();

	UFUNCTION()
	void OnMontageInterrupted();

	UFUNCTION()
	void OnMontageCancelled();

private:
	bool ExtractHarvestTargetData(const FGameplayEventData* TriggerEventData, FAOHarvestTargetData& OutTargetData) const;
	bool RebuildToolRuntimeContext(FAOHarvestRuntimeContext& InOutRuntimeContext) const;
	// 播放请求中的采集动作，播放失败或动画退出时结束本次能力。
	void PlayHarvestMontage();
	void ClearHarvestWindowTag();
	// 检查路径首个阻挡物的采集组件，委派作业还需核对目标及范围。通过后写回目标、接触点与法线。
	bool ResolveHarvestTargetFromHitContext(FAOHarvestHitContext& InOutHitContext, bool bDrawTrace) const;
	bool ResolveHarvestTraceFromTool(FAOHarvestHitContext& InOutHitContext) const;
	bool TryResolveHarvestTraceFromMeshComponent(const UMeshComponent* MeshComponent, const FAOHarvestHitCheckConfig& HitCheckConfig, FVector& OutTraceStart, FVector& OutTraceEnd, FVector& OutFacingDirection) const;
	void ShowHarvestProgressOnScreen(const FAOHarvestHitContext& HitContext, const FAOHarvestResult& HarvestResult) const;
	// 为采集者的命中反馈提供本次接触点和扫掠方向。
	FGameplayCueParameters BuildHarvestCueParameters(const FAOHarvestHitContext& HitContext, const UAOHarvestableDefinition* HarvestableDefinition) const;
	// 把同一接触位置交给节点多播和采集者自身的反馈。
	void ExecuteHarvestCue(const FAOHarvestHitContext& HitContext, const FAOHarvestResult& HarvestResult) const;
	// 结算权威端已经确认的节点接触，奖励提交成功后才扣进度并播放反馈。
	void ExecuteHarvestHit(const FAOHarvestHitContext& HitContext, bool bContinuous);
	bool BuildRewardItemBatch(const FAOHarvestResult& HarvestResult, TArray<FAOItemCatalogRow>& OutItemRows, TArray<int32>& OutItemCounts) const;
	bool BuildRewardReceiveBatch(const FAOHarvestResult& HarvestResult, FAOInventoryReceiveBatch& OutReceiveBatch) const;
	// 只在整批产物可接收时入库，容量不足时通知派工停止继续挥动，返回失败以保留节点进度。
	bool TryCommitHarvestRewards(const FAOHarvestHitContext& HitContext, const FAOHarvestResult& HarvestResult);

protected:
	// 当前这次采集动作的运行时快照。
	// Ability 只在本次挥击生命周期内持有它，不要求角色常驻一个采集组件。
	UPROPERTY(Transient)
	FAOHarvestTargetData CurrentHarvestTargetData;

	UPROPERTY(Transient)
	TObjectPtr<UAbilityTask_WaitInputRelease> WaitInputReleaseTask = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UAbilityTask_PlayMontageAndWait> HarvestMontageTask = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<class UAT_WaitHarvestHit> WaitHarvestHitTask = nullptr;

	// 这些是状态树随本次激活一起下发的动作参数。
	// GA 不自己决定播哪段采集动画，只消费这次请求给出的动作配置。
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> Montage = nullptr;

	UPROPERTY(Transient)
	float PlayRate = 1.0f;

	UPROPERTY(Transient)
	FName StartSection = NAME_None;

	UPROPERTY(Transient)
	float StartTime = 0.0f;

	// 单次采样工具的调试开关，由采集能力读取以显示命中路径和结果。
	// 连续挥击会在一帧内补扫多条路径，改用 ao.Harvest.DebugDraw 按需查看。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Harvest|Debug", meta = (AllowPrivateAccess = "true"))
	bool bEnableHarvestDebugDraw = false;

	// 调试图保留多久。
	// 数值越大越容易看清每次挥击的轨迹和最终判定结果，但也更容易让多次挥击的图叠在一起。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Harvest|Debug", meta = (AllowPrivateAccess = "true", ClampMin = "0.0", UIMin = "0.0"))
	float HarvestDebugDrawDuration = 2.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Harvest|Debug", meta = (AllowPrivateAccess = "true"))
	bool bShowHarvestProgressOnScreen = true;

	// 这条 Tag 只表示“当前挥击是否进入采集命中窗”。
	// 它和战斗窗口概念平行，但刻意独立，避免拳头战斗与采集两套判定互相串窗。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Harvest", meta = (AllowPrivateAccess = "true"))
	FGameplayTag HarvestHitWindowTag;

	friend class UAT_WaitHarvestHit;
};

UCLASS()
class AEGISODYSSEY_API UAT_WaitHarvestHit : public UAbilityTask
{
	GENERATED_BODY()

public:
	// 仅在权威端读取装备声明的近战命中效果，绑定工具的帧末采样。
	virtual void Activate() override;
	// 解除采样并释放本次挥击的目标记录，打断和卸装也会走这里。
	virtual void OnDestroy(bool bInOwnerFinished) override;

	UFUNCTION(BlueprintCallable, Category = "Ability|Tasks", meta = (HidePin = "OwningAbility", DefaultToSelf = "OwningAbility", BlueprintInternalUseOnly = "TRUE"))
	static UAT_WaitHarvestHit* WaitHarvestHit(UGA_Harvest* OwningAbility);

private:
	UPROPERTY()
	TWeakObjectPtr<UGA_Harvest> HarvestAbility;

	// 角色和装备更新完毕后，在动画有效期内采样并分别提交战斗与采集接触。
	void SampleHitsAfterActorTick();

	// 前一次有效采样的两个工具插槽位置。任务用它补扫帧间路径，关窗或结束时清空。
	TOptional<FAOMeleeWeaponTrace::FSegment> PreviousSegment;

	// 本窗口已提交的目标。任务在调用战斗或采集结算前登记，随后各帧和补扫都跳过这些目标。
	TSet<TObjectKey<AActor>> HitTargets;

	// 本次挥击对角色施加的效果。激活时从工具能力集读取，决定是否持续扫掠以及交给战斗组件的效果。
	UPROPERTY(Transient)
	TArray<TSubclassOf<UGameplayEffect>> MeleeEffects;
};
