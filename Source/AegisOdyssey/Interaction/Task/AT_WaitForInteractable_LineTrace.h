// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "AT_WaitForInteractableTargets.h"
#include "AT_WaitForInteractable_LineTrace.generated.h"

// 本机准心负责选区域，角色到目标的射线负责排除够不到的对象。
UCLASS()
class AEGISODYSSEY_API UAT_WaitForInteractable_LineTrace : public UAT_WaitForInteractableTargets
{
	GENERATED_BODY()

	// 仅在控制本角色的玩家端启动扫描。
	virtual void Activate() override;
public:
	// 使用 GA_BP_Interact 提供的角色起点、碰撞配置和距离，定期查询准心落点附近的操作。
	UFUNCTION(BlueprintCallable , Category = "Ability|Task" , meta = (HidePin = "OwingAbility" , DefaultToSelf = "OwingAbility" ,
		BlueprintInternalUseOnly = "TRUE"))
	static UAT_WaitForInteractable_LineTrace* WaitForInteractableTarget_SingleLineTrace(UGameplayAbility* OwingAbility ,
		FCollisionProfileName TraceProfile , FGameplayAbilityTargetingLocationInfo StartLocation ,
		float InteractionScanRange = 100.f , float InteractionScanRate = 0.100 , bool bShowDebug = false);
private:
	// 终止扫描和目标观察，避免旧角色继续影响新 HUD。
	virtual void OnDestroy(bool bInOwnerFinished) override;

	// 定时刷新本地列表。没有候选也要发布空结果，撤销旧选择和长按。
	void PerformTrace();

	// 由当前准心确定落点，返回角色射线可达的目标，直指的对象排在最前面。
	TArray<UObject*> FindAimedTargets() const;

	// 角色射线的起点由蓝图指定。每次查询重新取变换，跟随角色移动。
	UPROPERTY()
	FGameplayAbilityTargetingLocationInfo StartLocation;

	// 准心射线的交互碰撞配置，由蓝图提供，能识别不阻挡普通视线的拾取物。
	FCollisionProfileName TraceProfile;

	// 角色到准心落点的距离上限（厘米）。它限制伸手距离，不决定多选区域大小。
	float InteractionScanRange = 100.f;
	// 列表刷新间隔（秒），也决定何时发现长按目标移出落点。按键和到期时另行即时复查。
	float InteractionScanRate = 0.1f;

	// 蓝图调试开关。开启时在开发环境画出准心射线、落点范围和各条角色射线。
	bool bShowDebug = false;

	// 本角色扫描的定时器，能力结束时按此句柄撤销。
	FTimerHandle TimerHandle;
};
