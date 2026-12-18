// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "AegisOdyssey/AbilitySystem/Abilities/AOGameplayAbility.h"
#include "AegisOdyssey/Interaction/InteractionOption.h"
#include "AOGameplayAbility_Interact.generated.h"

class UAOInteractionList;
class UInputAction;
class UAOInteractionComponent;

// 玩家交互能力。原蓝图负责启动扫描和消费按下，角色组件处理同一目标的权威请求。
UCLASS()
class AEGISODYSSEY_API UAOGameplayAbility_Interact : public UAOGameplayAbility
{
	GENERATED_BODY()

public:
	// 为每个角色设置独立的出生交互能力。
	UAOGameplayAbility_Interact(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	// 结束时解除按键、销毁观察和界面，撤销尚未完成的请求。
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

	// 合并新旧候选，保留原对象顺序及玩家主动选中的操作。
	UFUNCTION(BlueprintCallable, Category="AO|Interaction")
	void UpdateInteractOptions(const TArray<FInteractionOption>& InteractionOptions);

	// 由 GA_BP_Interact 的一次按下触发，提交玩家当前看见的操作。
	UFUNCTION(BlueprintCallable, Category="AO|Interaction")
	void TriggerInteraction();

	// 兼容按行发起的蓝图调用，仅在本机解析选项，服务器只接收身份。
	UFUNCTION(BlueprintCallable, Category="AO|Interaction")
	void TriggerInteractionByIndex(int32 OptionIndex);

	// 提供当前已经排稳的列表，供本地观察和实机验证。
	UFUNCTION(BlueprintPure, Category="AO|Interaction")
	const TArray<FInteractionOption>& GetCurrentInteractionOptions() const { return CurrentOptions; }

protected:
	// 角色本地的有序候选。蓝图负责提供扫描结果，焦点通过目标和操作重新定位。
	UPROPERTY(BlueprintReadOnly, Category="AO|Interaction")
	TArray<FInteractionOption> CurrentOptions;

	// 保留现有蓝图任务使用的刷新间隔（秒）。
	UPROPERTY(EditDefaultsOnly, Category="AO|Interaction")
	float InteractionScanRate = 0.1f;

	// 蓝图任务请求的发现距离（厘米），不得放宽服务器可达条件。
	UPROPERTY(EditDefaultsOnly, Category="AO|Interaction")
	float InteractionScanRange = 200.f;

private:
	// 判断本次输入是否归交互列表。到达首尾或长按锁定时仍消费切换键，避免误切快捷栏。
	bool SelectAdjacent(const AAOPlayerController& Player, FKey Key);
	// 从候选和 HUD 移除刚刚销毁的对象，关联长按立即终止。
	UFUNCTION()
	void OnTargetDestroyed(AActor* Target);
	// 向本地 HUD 发布顺序与焦点，并随列表出现和消失接管或释放选择输入。
	void PublishOptions();

	// 本次操作在有序候选中的本地下标。选项变化时按实例与标签重新定位。
	int32 SelectedIndex = INDEX_NONE;
	// 玩家用滚轮或方向键选定操作后，暂停准星自动选择，直到原操作消失。
	bool bManualSelection = false;
	// 和 GA_BP_Interact 的按下来自同一个输入动作，持续读值用于检测松手。
	UPROPERTY()
	TObjectPtr<const UInputAction> InteractInput;
	// 本地玩家角色的交互执行组件。远端能力实例不能代替本地玩家选择操作。
	TWeakObjectPtr<UAOInteractionComponent> Interaction;
	// 本次能力生命周期内复用的提示控件，不为每次扫描或每个操作建立控件。
	UPROPERTY(Transient)
	TObjectPtr<UAOInteractionList> List;
};
