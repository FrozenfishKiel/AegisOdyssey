#include "AOSurvivalAttributeSet.h"
#include "Net/UnrealNetwork.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AOSurvivalAttributeSet)

namespace
{
	// 两种资源共用 0 到 100 的边界，重量类属性保持非负，修饰倍率交给 GE 配置。
	void ClampSurvivalAttribute(const FGameplayAttribute& Attribute, float& Value)
	{
		if (Attribute == UAOSurvivalAttributeSet::GetSatietyAttribute() ||
			Attribute == UAOSurvivalAttributeSet::GetHydrationAttribute())
		{
			Value = FMath::Clamp(Value, 0.f, 100.f);
		}
		else
		{
			Value = FMath::Max(0.f, Value);
		}
	}
}

UAOSurvivalAttributeSet::UAOSurvivalAttributeSet()
{
	// 持续效果会覆盖这两个中性倍率。移除效果时，GAS 从这两个基值重新求值。
	InitCarrySpeedMultiplier(1.f);
	InitNaturalVigorRecoveryMultiplier(1.f);
}

void UAOSurvivalAttributeSet::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	// 角色拥有者需要完整读数，旁观者的实际速度由原来的 MaxSpeed 属性负责同步。
	DOREPLIFETIME_CONDITION_NOTIFY(ThisClass, CarryWeight, COND_OwnerOnly, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(ThisClass, MaxCarryWeight, COND_OwnerOnly, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(ThisClass, Satiety, COND_OwnerOnly, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(ThisClass, Hydration, COND_OwnerOnly, REPNOTIFY_Always);
}

void UAOSurvivalAttributeSet::PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& NewValue) const
{
	Super::PreAttributeBaseChange(Attribute, NewValue);
	// 周期 GE 修改基值，先限制基值以免恢复时还要抵消资源的负值。
	ClampSurvivalAttribute(Attribute, NewValue);
}

void UAOSurvivalAttributeSet::PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue)
{
	Super::PreAttributeChange(Attribute, NewValue);
	// 当前值还可能受到持续 GE 修饰，输出给观察方之前再应用边界。
	ClampSurvivalAttribute(Attribute, NewValue);
}

void UAOSurvivalAttributeSet::OnRep_CarryWeight(const FGameplayAttributeData& OldValue)
{
	// 通过聚合器下发变化，HUD 使用和服务端相同的属性委托。
	GAMEPLAYATTRIBUTE_REPNOTIFY(ThisClass, CarryWeight, OldValue);
}

void UAOSurvivalAttributeSet::OnRep_MaxCarryWeight(const FGameplayAttributeData& OldValue)
{
	// 将复制后的容量与之前的值交给聚合器，刷新负重读数。
	GAMEPLAYATTRIBUTE_REPNOTIFY(ThisClass, MaxCarryWeight, OldValue);
}

void UAOSurvivalAttributeSet::OnRep_Satiety(const FGameplayAttributeData& OldValue)
{
	// 让 HUD 的属性委托收到饱食跨过零的变化。
	GAMEPLAYATTRIBUTE_REPNOTIFY(ThisClass, Satiety, OldValue);
}

void UAOSurvivalAttributeSet::OnRep_Hydration(const FGameplayAttributeData& OldValue)
{
	// 让 HUD 的属性委托收到水分跨过零的变化。
	GAMEPLAYATTRIBUTE_REPNOTIFY(ThisClass, Hydration, OldValue);
}