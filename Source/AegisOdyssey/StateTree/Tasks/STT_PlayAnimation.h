// STT_PlayAnimation.h
#pragma once

#include "CoreMinimal.h"
#include "GameplayAbilitySpecHandle.h"
#include "StateTreeTaskBase.h"
#include "STT_PlayAnimation.generated.h"

class UAOWeaponInstance;
class UGameplayAbility;
class UAbilitySystemComponent;

USTRUCT()
struct FPlayAnimationMontageInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Config")
	FGameplayTag InputTag;

	// 连击动画节点的可选角色网格绑定，空值表示节点未配置网格。
	UPROPERTY(EditAnywhere, Category = "Config")
	USkeletalMeshComponent* SkeletalMesh = nullptr;

	// 本次连击播放的蒙太奇，由节点传给能力，空值表示无显式动画。
	UPROPERTY(EditAnywhere, Category = "Config")
	UAnimMontage* Montage = nullptr;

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
	
	UPROPERTY()
	TObjectPtr<const UAOWeaponInstance> OwningWeaponInstance;
};

USTRUCT(DisplayName="Play Chain Combo Animation Montage", Category="AegisOdyssey")
struct AEGISODYSSEY_API FSTT_PlayAnimation : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FPlayAnimationMontageInstanceData;

	FSTT_PlayAnimation() = default;

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	// 用当前装备的武器请求连招轻击。装备缺失或能力未启动时，向状态树报告失败。
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual void StateCompleted(FStateTreeExecutionContext& Context, const EStateTreeRunStatus CompletionStatus, const FStateTreeActiveStates& CompletedActiveStates) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
};
