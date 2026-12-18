// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "AegisOdyssey/Character/Enemies/AI/Decision/Inventory/AOAIInventoryDecisionTypes.h"
#include "AegisOdyssey/StateTree/AOStateTreeComponentBase.h"
#include "Components/StateTreeComponent.h"
#include "Components/StateTreeAIComponentSchema.h"
#include "AOAILogicStateTreeComponentBase.generated.h"

class UStateTree;
class UAOAIDecisionComponent;

UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class AEGISODYSSEY_API UAOAILogicStateTreeComponentBase : public UAOStateTreeComponentBase
{
	GENERATED_BODY()

public:
	UAOAILogicStateTreeComponentBase();

	// 只在本轮行为有效时接收技能请求。停树后的迟到提交返回失败。
	bool ReceiveSkillRequest(const FAOAISkillRequest& Request);

	// 决策用行为当前持有的同类请求数判断共存上限，避免另建一份计数。
	int32 CountSkillRequests(FGameplayTag IntentTag, const UAOSkillInstance& Skill) const;

	// 供 StateTree 分支检查有没有本状态可处理的技能请求。
	bool HasSkillRequest(FGameplayTag IntentTag) const;

	// 在分支开始处理时取出最早的请求并释放名额。实际发动结果由 GAS 观察。
	bool TakeSkillRequest(FGameplayTag IntentTag, FAOAISkillRequest& OutRequest);

	// 清掉旧战斗或旧树生命周期内仍待处理的技能请求。
	void ClearSkillRequests();

	// 只在有 AI 接管且尚未加入工作队时启动，同时订阅这轮库存决策。
	virtual void StartLogic() override;

	// 撤销尚未执行的请求并释放本轮订阅和任务占用的现场。
	virtual void StopLogic(const FString& Reason) override;

	// 与首次启动共用身份检查，已入队或失去控制时拒绝重启敌人树。
	virtual void RestartLogic() override;

protected:
	// 在引擎校验前补齐蓝图提供的默认行为资产。
	virtual void InitializeComponent() override;
	// 卸载行为组件时撤销未处理请求并解除库存监听。
	virtual void UninitializeComponent() override;

	void ApplyDefaultStateTreeIfNeeded();
	void BindInventoryDecisionEvents();
	void UnbindInventoryDecisionEvents();
	void HandleSubmittedInventoryDecisionChanged(const FAOAIInventoryDecisionResult& SubmittedInventoryDecision);
	bool TryDispatchSubmittedInventoryDecisionEvent(const FAOAIInventoryDecisionResult& SubmittedInventoryDecision);

public:
	// 在本轮更新结束后清理自然结束的树，或交付启动期间产生的库存事件。
	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
	                           FActorComponentTickFunction* ThisTickFunction) override;

protected:
	UPROPERTY(EditDefaultsOnly, Category = "AO AI|StateTree")
	TObjectPtr<UStateTree> DefaultStateTree;

	UPROPERTY(Transient)
	TObjectPtr<UAOAIDecisionComponent> CachedDecisionComponent = nullptr;

	FDelegateHandle SubmittedInventoryDecisionChangedHandle;

	UPROPERTY(Transient)
	bool bHasPendingSubmittedInventoryDecisionEvent = false;

	UPROPERTY(Transient)
	FAOAIInventoryDecisionResult PendingSubmittedInventoryDecisionEvent;

	// 已交给本行为组件而尚未开始执行的请求，状态树按编排选择什么时候取用。
	TArray<FAOAISkillRequest> SkillRequests;
};
