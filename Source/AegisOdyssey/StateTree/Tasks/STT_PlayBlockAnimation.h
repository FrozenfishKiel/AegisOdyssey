#pragma once
#include "CoreMinimal.h"
#include "AegisOdyssey/Character/AOHeroComponent.h"
#include "GameplayAbilitySpecHandle.h"
#include "StateTreeTaskBase.h"
#include "STT_PlayBlockAnimation.generated.h"

class UGameplayAbility;
class UAbilitySystemComponent;

USTRUCT()
struct FPlayBlockAnimationMontageInstanceData
{
	GENERATED_BODY()

	// 请求能力时使用的输入标签。共享格挡动作由角色已经授予的能力处理。
	UPROPERTY(EditAnywhere, Category = "Config")
	FGameplayTag InputTag;

	// 本动作承诺的防御结果。留空供手动输入使用，明确选择后由任务负责释放。
	UPROPERTY(EditAnywhere, Category = "Config", meta=(Categories="Defense"))
	FGameplayTag DefenseMethod;
	// 弹反承诺出手的秒数；对普通格挡表示短暂看不清来势时最多再等多久。来势消失且对手不在可防范围时立即松手。
	UPROPERTY(EditAnywhere, Category = "Config", meta=(ClampMin="0.01"))
	float HoldSeconds = 0.16f;
	// 本次动作剩余的按住时间。持挡有据时续期，弹反只倒计时一次；负值表示已经松手。
	float RemainingHold = -1.0f;
	// 本次举挡应对的目标。换人后行为立即松手，避免用上一名对手的接触延长守势。
	TWeakObjectPtr<AActor> GuardedOpponent;

	// 传给格挡能力的输入阶段，None 表示本节点未指定输入阶段。
	UPROPERTY()
	TEnumAsByte<EInputType> InputType = EInputType::None;
	
	// 格挡动画节点的可选角色网格绑定，空值表示节点未配置网格。
	UPROPERTY(EditAnywhere, Category = "Config")
	USkeletalMeshComponent* SkeletalMesh = nullptr;

	// 格挡起手的蒙太奇，空值使能力直接进入持续格挡。
	UPROPERTY(EditAnywhere, Category = "Config")
	UAnimMontage* StartBlockMontage = nullptr;
	
	// 持续格挡的蒙太奇，空值使能力结束格挡。
	UPROPERTY(EditAnywhere, Category = "Config")
	UAnimMontage* LoopBlockMontage = nullptr;

	// 格挡收尾的蒙太奇，空值时能力会请求结束。
	UPROPERTY(EditAnywhere, Category = "Config")
	UAnimMontage* EndBlockMontage = nullptr;

	UPROPERTY(EditAnywhere, Category = "Config")
	float PlayRate = 1.0f;

	UPROPERTY(EditAnywhere, Category = "Config")
	FName StartSection = NAME_None;

	UPROPERTY(EditAnywhere, Category = "Config")
	float StartTime = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Config")
	bool bStopAllMontages = true;

	UPROPERTY(EditAnywhere, Category = "Config")
	float InBlendOutTime = 0.0f;

	UPROPERTY()
	TObjectPtr<UAbilitySystemComponent> AbilitySystemComponent;

	bool bActivated = false;

	UPROPERTY()
	FGameplayAbilitySpecHandle AbilitySpecHandle;
};

USTRUCT(DisplayName="Play Block Animation Montage", Category="AegisOdyssey")
struct FSTT_PlayBlockAnimation:public FStateTreeTaskCommonBase
{
	GENERATED_BODY()
	using FInstanceDataType = FPlayBlockAnimationMontageInstanceData;

	FSTT_PlayBlockAnimation() = default;

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	// 从角色已有能力启动配置的防御，启动失败则交回状态树。
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	// 主动防御提前离场时取消本次能力，释放动作持有的窗口。
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual void StateCompleted(FStateTreeExecutionContext& Context, const EStateTreeRunStatus CompletionStatus, const FStateTreeActiveStates& CompletedActiveStates) const override;
	// 普通格挡随压力续期或松手，弹反按既定时机收招；等待共享能力真正结束后退出。
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
};
