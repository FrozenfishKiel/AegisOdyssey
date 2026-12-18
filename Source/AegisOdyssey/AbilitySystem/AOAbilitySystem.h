// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemComponent.h"
#include "NativeGameplayTags.h"
#include "AOAbilitySystem.generated.h"

UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_Gameplay_AbilityInputBlocked);

class UAttributeSet;
class UAOSkillInstance;
struct FAOMeleeWindowNotify;
DECLARE_MULTICAST_DELEGATE(FOnAOAbilitySystemDataChanged);
// 技能结果来自 GAS。bool 为真时已成功提交且标签为空，为假时标签是激活失败原因。
DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnAOSkillAttempt, const UAOSkillInstance&, bool, const FGameplayTagContainer&);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnAOMeleeWindowChanged, const FAOMeleeWindowNotify&);

UCLASS()
class AEGISODYSSEY_API UAOAbilitySystem : public UAbilitySystemComponent
{
	GENERATED_BODY()

public:
	void AbilityInputTagPressed(const FGameplayTag& InputTag);
	void AbilityInputTagReleased(const FGameplayTag& InputTag);
	void AbilityInputTagStarted(const FGameplayTag& InputTag);
	void ProcessAbilityInput(float DeltaTime, bool bGamePaused);
	void ClearAbilityInput();
	virtual void InitAbilityActorInfo(AActor* InOwnerActor, AActor* InAvatarActor) override;
	UAttributeSet* EnsureSpawnedAttributeSet(TSubclassOf<UAttributeSet> AttributeSetClass);
	void TryActivateAbilitiesOnSpawn();
	FOnAOAbilitySystemDataChanged& OnAbilitySystemDataChanged() { return AbilitySystemDataChangedDelegate; }

	// 环境观察订阅此通知，以便按实际技能实例记录提交成功或激活失败。
	FOnAOSkillAttempt& OnSkillAttempt() { return SkillAttemptDelegate; }

	// 让近战能力订阅本角色的各个动画伤害窗口，保留同标签窗口各自的起止。
	FOnAOMeleeWindowChanged& OnMeleeWindowChanged()
	{
		// 动画和能力从同一个 ASC 取得这条通知，消息只在角色本地转发。
		return MeleeWindowChangedDelegate;
	}

protected:
	virtual void OnGiveAbility(FGameplayAbilitySpec& AbilitySpec) override;
	virtual void AbilitySpecInputPressed(FGameplayAbilitySpec& Spec) override;
	virtual void AbilitySpecInputReleased(FGameplayAbilitySpec& Spec) override;
	virtual void OnRep_ActivateAbilities() override;
	// 正常处理 GAS 激活失败，并报告使用技能实例的尝试原因。
	virtual void NotifyAbilityFailed(FGameplayAbilitySpecHandle Handle, UGameplayAbility* Ability, const FGameplayTagContainer& FailureReason) override;
	// 正常处理 GAS 技能提交，并报告已经通过实际提交检查的技能实例。
	virtual void NotifyAbilityCommit(UGameplayAbility* Ability) override;
	void GatherAbilityHandlesForInputTag(const FGameplayTag& InputTag, TArray<FGameplayAbilitySpecHandle>& OutAbilityHandles) const;

protected:
	TArray<FGameplayAbilitySpecHandle> InputStartedSpecHandles;
	TArray<FGameplayAbilitySpecHandle> InputPressedSpecHandles;
	TArray<FGameplayAbilitySpecHandle> InputReleasedSpecHandles;
	TArray<FGameplayAbilitySpecHandle> InputHeldSpecHandles;
	FOnAOAbilitySystemDataChanged AbilitySystemDataChangedDelegate;
	// 供环境观察使用的实际技能结果通知，在 ASC 作出结论后广播。
	FOnAOSkillAttempt SkillAttemptDelegate;
	// 角色的近战窗口通知。动画产生事件，当前攻击任务订阅，ASC 不保存窗口状态。
	FOnAOMeleeWindowChanged MeleeWindowChangedDelegate;
};
