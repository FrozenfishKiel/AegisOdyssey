// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "AegisOdyssey/AbilitySystem/Abilities/AOGameplayAbility.h"
#include "AegisOdyssey/Character/AOHeroComponent.h"
#include "GameplayAbilitySpec.h"
#include "GA_Block.generated.h"

class UAT_WaitRotateToDirection;
/**
 * 角色格挡/弹反技能
 * 长按激活，自动播放三段动画：
 * - 播放开始格挡动画（抬手防御，可弹反）
 * - 开始格挡动画结束后，自动切换到持续格挡动画（循环播放）
 * - 期间松手，播放取消防御动画并结束能力
 */
class UAbilityTask_PlayMontageAndWait;
class UAbilityTask_WaitGameplayEvent;
class UAbilityTask_WaitInputRelease;
class UGameplayEffect;

USTRUCT(BlueprintType)
struct FBlockTargetData : public FGameplayAbilityTargetData
{
	GENERATED_BODY()

	FBlockTargetData()
		: InputTag(FGameplayTag::EmptyTag)
		, InputType(EInputType::None)
		, PlayRate(1.0f)
		, StartSection(NAME_None)
		, StartTime(0.0f)
	{
	}

	UPROPERTY(BlueprintReadWrite, Category = "Block")
	FGameplayTag InputTag;

	UPROPERTY(BlueprintReadWrite, Category = "Block")
	TEnumAsByte<EInputType> InputType;

	UPROPERTY(BlueprintReadWrite, Category = "Block")
	TSoftObjectPtr<UAnimMontage> StartBlockMontage;

	UPROPERTY(BlueprintReadWrite, Category = "Block")
	TSoftObjectPtr<UAnimMontage> LoopBlockMontage;

	UPROPERTY(BlueprintReadWrite, Category = "Block")
	TSoftObjectPtr<UAnimMontage> EndBlockMontage;

	UPROPERTY(BlueprintReadWrite, Category = "Block")
	float PlayRate;

	UPROPERTY(BlueprintReadWrite, Category = "Block")
	FName StartSection;

	UPROPERTY(BlueprintReadWrite, Category = "Block")
	float StartTime;

	// 能力按载荷的实际类型识别防御动画与输入，避免把其他动作数据解释成格挡。
	virtual UScriptStruct* GetScriptStruct() const override
	{
		return FBlockTargetData::StaticStruct();
	}

	/**
	 * 网络序列化
	 * 用于在客户端和服务器之间传输数据
	 * @param Ar 归档对象
	 * @param Map 包映射
	 * @param bOutSuccess 输出是否成功
	 * @return 是否成功序列化
	 */
	bool NetSerialize(FArchive& Ar, class UPackageMap* Map, bool& bOutSuccess)
	{
		Ar << InputTag;
		Ar << InputType;
		Ar << StartBlockMontage;
		Ar << LoopBlockMontage;
		Ar << EndBlockMontage;
		Ar << PlayRate;
		Ar << StartSection;
		Ar << StartTime;
		bOutSuccess = true;
		return true;
	}
};

/**
 * 轻攻击目标数据的类型特征
 * 启用网络序列化支持
 */
template<>
struct TStructOpsTypeTraits<FBlockTargetData> : public TStructOpsTypeTraitsBase2<FBlockTargetData>
{
	enum
	{
		WithNetSerializer = true,
	};
};
UCLASS()
class AEGISODYSSEY_API UGA_Block : public UAOGameplayAbility
{
	GENERATED_BODY()
	UGA_Block(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());
	// 激活前检查 GAS 限制和本次角色是否有效；支持状态树在能力尚未激活时查询，失败不改变角色状态。
	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags = nullptr, const FGameplayTagContainer* TargetTags = nullptr, FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;
	// 进入格挡时申请走路步态，按动作载荷启动防御，并等待输入释放。
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
public:
	// 行为主动结束按住防御时复用松键的收招。动画退出后仍通过 EndAbility 清理。
	void ReleaseDefense();
private:
	// 本次主动选择的防御方式。只有能力处于活动期时，把它写到角色上供命中结算读取。
	FGameplayTag ActiveDefenseMethod;
	// 松手或被打断后释放格挡持有的走路请求，以及本次防御的任务和效果。
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;
	virtual void ApplyCooldown(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo) const override;
	virtual const FGameplayTagContainer* GetCooldownTags() const override;
protected:
	UFUNCTION()
	void OnMontageCompleted();
	UFUNCTION()
	void OnMontageBlendedOut();
	// 播放权交给别的动作时结束主动防御。
	UFUNCTION()
	void OnMontageInterrupted();
	// 防御播放被取消时释放主动防御的状态。
	UFUNCTION()
	void OnMontageCancelled();
	UFUNCTION()
	void ClearCombatTags();
	UFUNCTION()
	void OnInputReleased(float TimeHeld);

	UFUNCTION()
	void OnParrySuccessEvent(FGameplayEventData Payload);

	UFUNCTION()
	void OnFullBlockSuccessEvent(FGameplayEventData Payload);

	UFUNCTION()
	void OnPartialBlockSuccessEvent(FGameplayEventData Payload);
private:
	void PlayStartBlockAnimation();
	void PlayLoopBlockAnimation();
	// 释放防御后播放收招；没有配置收招动作时立即结束能力。
	void PlayEndBlockAnimation();
	void GetCombatWindowTagsFromMontage(UAnimMontage* InMontage, TArray<FGameplayTag>& OutTags);
	void SetCharacterRotationToBlockDirection();
	void ApplyEffectToSelf(TSubclassOf<UGameplayEffect> EffectClass) const;

private:
	UPROPERTY()
	TObjectPtr<UAT_WaitRotateToDirection> RotationTask;
	UPROPERTY()
	TObjectPtr<UAbilityTask_PlayMontageAndWait> PlayEndBlockMontageTask;
	UPROPERTY()
	TObjectPtr<UAbilityTask_PlayMontageAndWait> PlayLoopBlockMontageTask;
	UPROPERTY()
	TObjectPtr<UAbilityTask_PlayMontageAndWait> PlayStartBlockMontageTask;
	UPROPERTY()
	TObjectPtr<UAbilityTask_WaitGameplayEvent> WaitGameplayEventTask;
	UPROPERTY()
	TObjectPtr<UAbilityTask_WaitInputRelease> WaitInputReleaseTask;
	UPROPERTY()
	TObjectPtr<UAbilityTask_WaitGameplayEvent> WaitParrySuccessEventTask;
	UPROPERTY()
	TObjectPtr<UAbilityTask_WaitGameplayEvent> WaitFullBlockSuccessEventTask;
	UPROPERTY()
	TObjectPtr<UAbilityTask_WaitGameplayEvent> WaitPartialBlockSuccessEventTask;

	FGameplayTag InputTag;
	TEnumAsByte<EInputType> InputType;

	UPROPERTY()
	class UAnimMontage* StartBlockMontage;

	UPROPERTY()
	class UAnimMontage* LoopBlockMontage;

	UPROPERTY()
	class UAnimMontage* EndBlockMontage;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cooldown", meta = (AllowPrivateAccess = "true"))
	float CooldownDuration;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Block|Effects", meta = (AllowPrivateAccess = "true"))
	TSubclassOf<UGameplayEffect> BlockActiveEffectClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Block|Effects", meta = (AllowPrivateAccess = "true"))
	TSubclassOf<UGameplayEffect> ParrySuccessEffectClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Block|Effects", meta = (AllowPrivateAccess = "true"))
	TSubclassOf<UGameplayEffect> FullBlockSuccessEffectClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Block|Effects", meta = (AllowPrivateAccess = "true"))
	TSubclassOf<UGameplayEffect> PartialBlockSuccessEffectClass;

	UPROPERTY()
	class UAnimMontage* Montage;
	float PlayRate = 0.f;
	FName StartSection;
	float StartTime = 0.f;
	FActiveGameplayEffectHandle BlockActiveEffectHandle;
	// 本次格挡是否持有走路请求。结束时只释放自己的计数。
	bool bOwnsWalkRequest = false;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rotation", meta = (AllowPrivateAccess = "true"))
	float RotationInterpSpeed;
};
