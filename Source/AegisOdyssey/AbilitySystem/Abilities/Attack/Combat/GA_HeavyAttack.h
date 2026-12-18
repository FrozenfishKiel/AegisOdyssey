// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Abilities/Tasks/AbilityTask.h"
#include "AegisOdyssey/AbilitySystem/Abilities/AOGameplayAbility.h"
#include "AegisOdyssey/Character/AOCombatHitPolicy.h"
#include "AegisOdyssey/Character/AOHeroComponent.h"
#include "GameplayAbilitySpec.h"
#include "AOMeleeWeaponTrace.h"
#include "GA_HeavyAttack.generated.h"

class UAOWeaponDefinition;
class UAbilityTask_PlayMontageAndWait;
class UAT_WaitMovementInput;
class UAT_WaitRotateToDirection;
class UAOWeaponInstance;

USTRUCT(BlueprintType)
struct FHeavyAttackTargetData : public FGameplayAbilityTargetData
{
	GENERATED_BODY()

	FHeavyAttackTargetData()
		: InputTag(FGameplayTag::EmptyTag)
		, InputType(EInputType::None)
		, PlayRate(1.0f)
		, StartSection(NAME_None)
		, StartTime(0.0f)
	{
	}

	UPROPERTY(BlueprintReadWrite, Category = "HeavyAttack")
	FGameplayTag InputTag;

	UPROPERTY(BlueprintReadWrite, Category = "HeavyAttack")
	TEnumAsByte<EInputType> InputType;

	UPROPERTY(BlueprintReadWrite, Category = "HeavyAttack")
	TSoftObjectPtr<UAnimMontage> Montage;

	UPROPERTY(BlueprintReadWrite, Category = "HeavyAttack")
	float PlayRate;

	UPROPERTY(BlueprintReadWrite, Category = "HeavyAttack")
	FName StartSection;

	UPROPERTY(BlueprintReadWrite, Category = "HeavyAttack")
	float StartTime;

	UPROPERTY()
	TObjectPtr<const UAOWeaponInstance> DataWeaponInstance;

	virtual UScriptStruct* GetScriptStruct() const override
	{
		return FHeavyAttackTargetData::StaticStruct();
	}

	virtual FString ToString() const override
	{
		return FString::Printf(TEXT("FHeavyAttackTargetData: InputTag=%s, Montage=%s, PlayRate=%.2f"),
			*InputTag.ToString(), *Montage.ToString(), PlayRate);
	}

	bool NetSerialize(FArchive& Ar, class UPackageMap* Map, bool& bOutSuccess)
	{
		Ar << InputTag;
		Ar << InputType;
		Ar << Montage;
		Ar << PlayRate;
		Ar << StartSection;
		Ar << StartTime;
		Ar << DataWeaponInstance;
		bOutSuccess = true;
		return true;
	}
};

template<>
struct TStructOpsTypeTraits<FHeavyAttackTargetData> : public TStructOpsTypeTraitsBase2<FHeavyAttackTargetData>
{
	enum
	{
		WithNetSerializer = true,
	};
};

UCLASS()
class AEGISODYSSEY_API UGA_HeavyAttack : public UAOGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_HeavyAttack(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	// 角色满足通用能力限制并装备了武器时，才允许尝试重击。
	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayTagContainer* SourceTags = nullptr, const FGameplayTagContainer* TargetTags = nullptr,
		FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;

	// 用当前武器执行本次重击请求。动作数据缺失或武器已变更时取消能力。
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

	// 重击正常结束或被取消时，关闭命中窗口并释放该次攻击持有的任务。
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

	// 动画通知写入的伤害窗口标签。命中任务监听它的开关，并在窗口内采样武器。
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FGameplayTag ListenAttackActionTag;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat")
	FGameplayTag AttackTag;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat")
	FAOCombatHitPolicy HitPolicy;

protected:
	UFUNCTION()
	void PlayMontageAnimation();

	UFUNCTION()
	void OnMontageCompleted();

	UFUNCTION()
	void OnMontageBlendedOut();

	UFUNCTION()
	void OnMontageInterrupted();

	UFUNCTION()
	void OnMontageCancelled();

	UFUNCTION()
	void OnMovementInputDetected();

	UFUNCTION()
	void ClearCombatTags();

private:
	void GetCombatWindowTagsFromMontage(UAnimMontage* InMontage, TArray<FGameplayTag>& OutTags);
	void SetCharacterRotationToAttackDirection();
	UAOWeaponInstance* GetAOWeaponInstance() const;
	UAOWeaponDefinition* GetAOWeaponDefinition() const;

	UPROPERTY()
	TObjectPtr<UAbilityTask_PlayMontageAndWait> MontageTask;

	UPROPERTY()
	TObjectPtr<UAT_WaitMovementInput> MovementInputTask;

	UPROPERTY()
	TObjectPtr<UAT_WaitRotateToDirection> RotationTask;

	UPROPERTY()
	TObjectPtr<class UAT_WaitHeavyAttackCombatHit> WaitCombatHit;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta = (AllowPrivateAccess = "true"))
	FGameplayTag CancelAbilityTag;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rotation", meta = (AllowPrivateAccess = "true"))
	float RotationInterpSpeed;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HeavyAttack", meta = (AllowPrivateAccess = "true"))
	FGameplayTag InputTag;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HeavyAttack", meta = (AllowPrivateAccess = "true"))
	TEnumAsByte<EInputType> InputType;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HeavyAttack", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UAnimMontage> Montage;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HeavyAttack", meta = (AllowPrivateAccess = "true"))
	float PlayRate;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HeavyAttack", meta = (AllowPrivateAccess = "true"))
	FName StartSection;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HeavyAttack", meta = (AllowPrivateAccess = "true"))
	float StartTime;

};

UCLASS()
class AEGISODYSSEY_API UAT_WaitHeavyAttackCombatHit : public UAbilityTask
{
	GENERATED_BODY()

public:
	UAT_WaitHeavyAttackCombatHit(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	// 攻击开始时绑定当次武器与动画窗口，让后续采样只追踪这次挥动的网格。
	virtual void Activate() override;
	// 任务结束时同时解除通知与世界帧末采样，确保打断或卸装后不会继续结算。
	virtual void OnDestroy(bool bInOwnerFinished) override;

	UFUNCTION(BlueprintCallable, Category = "Ability|Tasks", meta = (HidePin = "OwningAbility", DefaultToSelf = "OwningAbility", BlueprintInternalUseOnly = "TRUE"))
	static UAT_WaitHeavyAttackCombatHit* WaitCombatHit(UGA_HeavyAttack* OwningAbility, UAOWeaponInstance* WeaponInstance);

private:
	// 角色和装备完成本帧更新后，按当前打开的伤害窗口收集实体武器覆盖的目标并结算。
	void SampleHitsAfterActorTick();
	// 将单个动画伤害窗口的本帧碰撞汇入战斗结算，并登记该窗口已命中的目标。
	void ProcessHitsBatch(TSet<TObjectKey<AActor>>& WindowTargets);
	// 接收本角色动画的伤害窗口边界，匹配到当前攻击后更新对应伤害段。
	void OnHitWindowChanged(const FAOMeleeWindowNotify& Notification);

protected:
	UPROPERTY()
	TWeakObjectPtr<UAOWeaponInstance> Weapon;

	TWeakObjectPtr<UGA_HeavyAttack> HeavyAttack;

private:
	// 本次挥动的武器网格与窗口采样历史，由任务驱动，命中结果汇入同一批次。
	FAOMeleeWeaponTrace WeaponTrace;

	// 本次攻击在角色能力系统上的动画窗口订阅。任务结束时用它解除监听。
	FDelegateHandle HitWindowChangedHandle;

	TArray<FHitResult> HitResultPool;
	TArray<AActor*> UniqueTargetsPool;
	TMap<TObjectKey<AActor>, FHitResult> FirstHitResultByTargetPool;
};
