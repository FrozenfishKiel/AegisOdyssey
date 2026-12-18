#pragma once

#include "AegisOdyssey/AbilitySystem/Attributes/Base/AOAttributeSet.h"
#include "AOSurvivalAttributeSet.generated.h"

/** 持有角色的生存资源和负重结算结果。库存提交通过 ASC 写入当前负重，其他数值由 Gameplay Effect 驱动。 */
UCLASS()
class AEGISODYSSEY_API UAOSurvivalAttributeSet : public UAOAttributeSet
{
	GENERATED_BODY()

public:
	// 为满载和耗尽效果移除后提供正常的速度与恢复倍率。
	UAOSurvivalAttributeSet();

	ATTRIBUTE_ACCESSORS(UAOSurvivalAttributeSet, CarryWeight);
	ATTRIBUTE_ACCESSORS(UAOSurvivalAttributeSet, MaxCarryWeight);
	ATTRIBUTE_ACCESSORS(UAOSurvivalAttributeSet, Satiety);
	ATTRIBUTE_ACCESSORS(UAOSurvivalAttributeSet, Hydration);
	ATTRIBUTE_ACCESSORS(UAOSurvivalAttributeSet, CarrySpeedMultiplier);
	ATTRIBUTE_ACCESSORS(UAOSurvivalAttributeSet, NaturalVigorRecoveryMultiplier);

protected:
	// 复制权威库存结算与生存状态，让客户端共用同一套属性观察入口。
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	// 限制基础值，避免周期消耗在零以下积欠，吃喝也不能把资源抬过上限。
	virtual void PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& NewValue) const override;
	// 对聚合后的当前值施加同样的边界，供移动、库存和 HUD 读取。
	virtual void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;

private:
	// 背包和快捷栏内物品的合计重量，单位为克。服务端在库存提交后写入，满载效果和界面读取。
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_CarryWeight, Category = "Survival", meta = (AllowPrivateAccess = "true"))
	FGameplayAttributeData CarryWeight;

	// 当前角色能携带的重量上限，单位为克。由效果授予，库存准入与满载判定共用。
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_MaxCarryWeight, Category = "Survival", meta = (AllowPrivateAccess = "true"))
	FGameplayAttributeData MaxCarryWeight;

	// 饱食储备，范围为 0 到 100。周期效果消耗，食物效果补充，归零时触发耗尽惩罚。
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Satiety, Category = "Survival", meta = (AllowPrivateAccess = "true"))
	FGameplayAttributeData Satiety;

	// 水分储备，范围为 0 到 100。周期效果消耗，饮水效果补充，归零时触发耗尽惩罚。
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Hydration, Category = "Survival", meta = (AllowPrivateAccess = "true"))
	FGameplayAttributeData Hydration;

	// 负重对地面速度的倍率。满载效果写入，现有 MaxSpeed 计算读取，效果撤销后回到 1。
	UPROPERTY()
	FGameplayAttributeData CarrySpeedMultiplier;

	// 饥渴对自然体力恢复的倍率。耗尽效果写入，仅由自然 Vigor 恢复结算读取。
	UPROPERTY()
	FGameplayAttributeData NaturalVigorRecoveryMultiplier;

	// 将服务端重量推到客户端 GAS 聚合器，触发本地 HUD 的属性观察。
	UFUNCTION()
	void OnRep_CarryWeight(const FGameplayAttributeData& OldValue);

	// 将服务端容量推到客户端 GAS 聚合器，触发本地 HUD 的属性观察。
	UFUNCTION()
	void OnRep_MaxCarryWeight(const FGameplayAttributeData& OldValue);

	// 将服务端饱食推到客户端 GAS 聚合器，触发本地 HUD 的属性观察。
	UFUNCTION()
	void OnRep_Satiety(const FGameplayAttributeData& OldValue);

	// 将服务端水分推到客户端 GAS 聚合器，触发本地 HUD 的属性观察。
	UFUNCTION()
	void OnRep_Hydration(const FGameplayAttributeData& OldValue);
};