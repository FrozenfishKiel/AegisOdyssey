#pragma once

#include "CoreMinimal.h"
#include "AegisOdyssey/Character/AOHeroComponent.h"
#include "AegisOdyssey/Character/Enemies/AI/StateTree/Tasks/STT_SendCombatCommand.h"
#include "AegisOdyssey/SkillSystem/Components/AOSkillComponent.h"
#include "StateTreeTaskBase.h"
#include "STT_TriggerSkillSlotCommand.generated.h"

USTRUCT()
struct FSTT_TriggerSkillSlotCommandInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Config", meta = (ToolTip = "固定命令的技能槽索引。未配置决策意图且索引大于等于 0 时使用。"))
	int32 SlotIndex = INDEX_NONE;

	UPROPERTY(EditAnywhere, Category = "Config", meta = (Categories = "InputTag", ToolTip = "固定命令的技能槽输入标签。未配置决策意图及槽索引时使用。"))
	FGameplayTag SkillSlotInputTag;

	// AI 分支负责处理的意图。配置后，从行为侧取该意图的技能实例并查找当前槽位。
	UPROPERTY(EditAnywhere, Category = "Config")
	FGameplayTag DecisionIntentTag;

	UPROPERTY(EditAnywhere, Category = "Config", meta = (ToolTip = "本次要向技能槽执行层注入的输入语义。"))
	TEnumAsByte<EInputType> InputType = EInputType::Trigger;

	UPROPERTY(EditAnywhere, Category = "Config", meta = (ToolTip = "这里只支持 None 和 WaitFixedDuration。技能是否激活、何时结束由技能自身决定。"))
	ESTTCommandWaitMode WaitMode = ESTTCommandWaitMode::None;

	UPROPERTY(EditAnywhere, Category = "Config", meta = (ToolTip = "仅用于 WaitFixedDuration。Task 只在固定时长后结束，不观察技能生命周期。", ClampMin = "0.0", UIMin = "0.0"))
	float FixedWaitSeconds = 0.25f;

	// 是否把输入交给技能执行入口，供树判断任务本身是否完成交接。
	UPROPERTY(EditAnywhere, Category = "Output")
	bool bCommandAccepted = false;

	UPROPERTY(EditAnywhere, Category = "Output")
	float ElapsedWaitTime = 0.0f;

	UPROPERTY(Transient)
	TObjectPtr<UAOSkillComponent> SkillComponent = nullptr;

	UPROPERTY(Transient)
	float EnterWorldTimeSeconds = -1.0f;
};

USTRUCT(DisplayName = "Trigger Skill Slot Command", Category = "AegisOdyssey|Skill")
struct AEGISODYSSEY_API FSTT_TriggerSkillSlotCommand : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FSTT_TriggerSkillSlotCommandInstanceData;

	FSTT_TriggerSkillSlotCommand() = default;

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	// 状态获准运行后转交槽位输入。AI 分支会从收件数据解析该次技能的槽位。
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;

private:
	AActor* ResolveCommandTarget(const FStateTreeExecutionContext& Context) const;
	UAOSkillComponent* ResolveSkillComponent(AActor* CommandTarget) const;
	// 解析配置槽位，或者根据收到的技能实例找到当前仍然装配的槽位。
	int32 ResolveSlotIndex(AActor& CommandTarget, const UAOSkillComponent& SkillComponent, const FInstanceDataType& InstanceData) const;
	float GetCurrentWorldTimeSeconds(const FStateTreeExecutionContext& Context) const;
};
