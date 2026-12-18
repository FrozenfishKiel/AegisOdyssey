// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "AegisOdyssey/AbilitySystem/Abilities/AOGameplayAbility.h"
#include "AegisOdyssey/Character/AOCombatHitPolicy.h"
#include "AegisOdyssey/Character/AOHeroComponent.h"
#include "GameplayAbilitySpec.h"
#include "Abilities/Tasks/AbilityTask.h"
#include "AOMeleeWeaponTrace.h"
#include "GA_LightAttack.generated.h"

class UAOWeaponDefinition;
class UAbilityTask;
class UAOWeaponInstance;
class UAbilityTask_PlayMontageAndWait;
class UAT_WaitMovementInput;
class UAT_WaitRotateToDirection;
class UAT_WaitCombatHit;
/**
 * 轻攻击参数对象
 * 通过GameplayEvent的OptionalObject传递给GA_LightAttack
 */

/**
 * 轻攻击目标数据
 * 用于网络传输轻攻击参数（支持自动复制到服务器）
 */
USTRUCT(BlueprintType)
struct FLightAttackTargetData : public FGameplayAbilityTargetData
{
	GENERATED_BODY()

	FLightAttackTargetData()
		: InputTag(FGameplayTag::EmptyTag)
		, InputType(EInputType::None)
		, PlayRate(1.0f)
		, StartSection(NAME_None)
		, StartTime(0.0f)
	{
	}

	UPROPERTY(BlueprintReadWrite, Category = "LightAttack")
	FGameplayTag InputTag;

	UPROPERTY(BlueprintReadWrite, Category = "LightAttack")
	TEnumAsByte<EInputType> InputType;

	UPROPERTY(BlueprintReadWrite, Category = "LightAttack")
	TSoftObjectPtr<UAnimMontage> Montage;

	UPROPERTY(BlueprintReadWrite, Category = "LightAttack")
	float PlayRate;

	UPROPERTY(BlueprintReadWrite, Category = "LightAttack")
	FName StartSection;

	UPROPERTY(BlueprintReadWrite, Category = "LightAttack")
	float StartTime;
	
	UPROPERTY()
	TObjectPtr<const UAOWeaponInstance> DataWeaponInstance;

	/**
	 * 供 GAS 识别事件负载的实际类型，让轻击能力能在读取参数前确认负载格式。
	 */
	virtual UScriptStruct* GetScriptStruct() const override
	{
		return FLightAttackTargetData::StaticStruct();
	}

	/**
	 * 转换为字符串表示
	 * @return 返回描述性的字符串
	 */
	virtual FString ToString() const override
	{
		return FString::Printf(TEXT("FLightAttackTargetData: InputTag=%s, Montage=%s, PlayRate=%.2f"), 
			*InputTag.ToString(), *Montage.ToString(), PlayRate);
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
		Ar << Montage;
		Ar << PlayRate;
		Ar << StartSection;
		Ar << StartTime;
		Ar << DataWeaponInstance;
		bOutSuccess = true;
		return true;
	}
};

/**
 * 轻攻击目标数据的类型特征
 * 启用网络序列化支持
 */
template<>
struct TStructOpsTypeTraits<FLightAttackTargetData> : public TStructOpsTypeTraitsBase2<FLightAttackTargetData>
{
	enum
	{
		WithNetSerializer = true,
	};
};

/**
 * 
 */
UCLASS()
class AEGISODYSSEY_API UGA_LightAttack : public UAOGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_LightAttack(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());
	// 角色满足通用能力限制并装备了武器时，才允许尝试轻击。
	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags = nullptr, const FGameplayTagContainer* TargetTags = nullptr, FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;
	// 用当前武器执行本次轻击请求。动作数据缺失或武器已变更时取消能力。
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	// 正常结束和取消共用此入口，清理本次输入、转向和命中任务。
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

	// 动画通知写入的伤害窗口标签。命中任务监听它的开关，并在窗口内采样武器。
	UPROPERTY(EditAnywhere , BlueprintReadOnly)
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
	// 起手读取瞄准并尝试武器距离辅助，再让转向任务平滑朝向结果。
	void SetCharacterRotationToAttackDirection();

	// 本次轻击可用的动画位移比例。起手计算，蒙太奇任务播放时应用并负责恢复。
	float AttackRootMotionScale = 1.0f;
	UAOWeaponInstance* GetAOWeaponInstance() const;
	UAOWeaponDefinition* GetAOWeaponDefinition() const;

	UPROPERTY()
	TObjectPtr<UAbilityTask_PlayMontageAndWait> MontageTask;

	UPROPERTY()
	TObjectPtr<UAT_WaitMovementInput> MovementInputTask;

	UPROPERTY()
	TObjectPtr<UAT_WaitRotateToDirection> RotationTask;
	
	UPROPERTY()
	TObjectPtr<UAT_WaitCombatHit> WaitCombatHit;

	UPROPERTY(EditDefaultsOnly , BlueprintReadOnly , meta = (AllowPrivateAccess = "true"))
	FGameplayTag CancelAbilityTag;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rotation", meta = (AllowPrivateAccess = "true"))
	float RotationInterpSpeed;
	



	
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LightAttack",meta = (AllowPrivateAccess = "true"))
	FGameplayTag InputTag;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LightAttack", meta = (AllowPrivateAccess = "true"))
	TEnumAsByte<EInputType> InputType;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LightAttack", meta = (AllowPrivateAccess = "true"))
	class UAnimMontage* Montage;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LightAttack", meta = (AllowPrivateAccess = "true"))
	float PlayRate;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LightAttack", meta = (AllowPrivateAccess = "true"))
	FName StartSection;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LightAttack", meta = (AllowPrivateAccess = "true"))
	float StartTime;
	
};


UCLASS()
class AEGISODYSSEY_API UAT_WaitCombatHit : public UAbilityTask
{
	GENERATED_BODY()
public:
	// 攻击开始时绑定当次武器与动画窗口，让后续采样只追踪这次挥动的网格。
	virtual void Activate() override;
	// 任务结束时同时解除通知与世界帧末采样，确保打断或卸装后不会继续结算。
	virtual void OnDestroy(bool bInOwnerFinished) override;
	
	UAT_WaitCombatHit(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());
	
	UFUNCTION(BlueprintCallable,Category = "Ability|Tasks",meta = (HidePin = "OwningAbility",DefaultToSelf = "OwningAbility" , BlueprintInternalUseOnly = "TRUE"))
	static UAT_WaitCombatHit* WaitCombatHit(UGA_LightAttack* OwningAbility,UAOWeaponInstance* WeaponInstance);
	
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
	TWeakObjectPtr<UGA_LightAttack> LightAttack;
private:
	// 本次挥动的武器网格与窗口采样历史，由任务驱动，命中结果汇入同一批次。
	FAOMeleeWeaponTrace WeaponTrace;

	// 本次攻击在角色能力系统上的动画窗口订阅。任务结束时用它解除监听。
	FDelegateHandle HitWindowChangedHandle;

	// 预分配的命中结果数组，用于批量处理
	TArray<FHitResult> HitResultPool;
	// 预分配的目标数组，用于去重
	TArray<AActor*> UniqueTargetsPool;
	TMap<TObjectKey<AActor>, FHitResult> FirstHitResultByTargetPool;
};
