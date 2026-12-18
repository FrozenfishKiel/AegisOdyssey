// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "NativeGameplayTags.h"
#include "AegisOdyssey/AbilitySystem/Attributes/Base/AOAttributeSet.h"
#include "AOCombatAttributeSet.generated.h"

UCLASS()
class AEGISODYSSEY_API UAOCombatAttributeSet : public UAOAttributeSet
{
	GENERATED_BODY()

public:
	UAOCombatAttributeSet();

	// 从角色现有资源中扣除本击的消耗，返回实际减少值，供弹反、格挡及普通命中共用。
	static float SpendAvailable(UAbilitySystemComponent& ASC, const FGameplayAttribute& Resource, float Cost);

	// 这里保留角色常驻战斗属性与最终汇总属性。
	// 武器、正式装备等外部来源属性现在各自放在独立的专用 AttributeSet 上，
	// 最终再通过派生属性链汇总到 Attack / Defense / Resistance / CritChance / CritDamage。
	ATTRIBUTE_ACCESSORS(UAOCombatAttributeSet, Vigor);
	ATTRIBUTE_ACCESSORS(UAOCombatAttributeSet, MaxVigor);
	ATTRIBUTE_ACCESSORS(UAOCombatAttributeSet, Stamina);
	ATTRIBUTE_ACCESSORS(UAOCombatAttributeSet, MaxStamina);

	ATTRIBUTE_ACCESSORS(UAOCombatAttributeSet, Attack);
	ATTRIBUTE_ACCESSORS(UAOCombatAttributeSet, Defense);
	ATTRIBUTE_ACCESSORS(UAOCombatAttributeSet, Resistance);
	ATTRIBUTE_ACCESSORS(UAOCombatAttributeSet, CritChance);
	ATTRIBUTE_ACCESSORS(UAOCombatAttributeSet, CritDamage);
	ATTRIBUTE_ACCESSORS(UAOCombatAttributeSet, HitReactTotalThreshold);

	ATTRIBUTE_ACCESSORS(UAOCombatAttributeSet, MaxSpeed);
	ATTRIBUTE_ACCESSORS(UAOCombatAttributeSet, StaminaBonus);
	ATTRIBUTE_ACCESSORS(UAOCombatAttributeSet, SprintSpeedBonus);
	ATTRIBUTE_ACCESSORS(UAOCombatAttributeSet, VigorBonus);
	ATTRIBUTE_ACCESSORS(UAOCombatAttributeSet, CraftingSpeedBonus);

	mutable FAOAttributeEvent OnVigorChanged;
	mutable FAOAttributeEvent OnMaxVigorChanged;
	mutable FAOAttributeEvent OnStaminaChanged;
	mutable FAOAttributeEvent OnMaxStaminaChanged;
	mutable FAOAttributeEvent OnCritChanceChanged;
	mutable FAOAttributeEvent OnCritDamageChanged;
	mutable FAOAttributeEvent OnAttackChanged;
	mutable FAOAttributeEvent OnDefenseChanged;
	mutable FAOAttributeEvent OnResistanceChanged;
	mutable FAOAttributeEvent OnHitReactTotalThresholdChanged;

protected:
	void GetLifetimeReplicatedProps(TArray<class FLifetimeProperty>& OutLifetimeProps) const override;
	// 将效果中的体力、韧性增量结算到资源；自然体力恢复受饥渴影响，自然韧性恢复须等损失后的冷却结束。
	virtual bool PreGameplayEffectExecute(struct FGameplayEffectModCallbackData& Data) override;
	virtual void PostGameplayEffectExecute(const struct FGameplayEffectModCallbackData& Data) override;
	virtual void PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& NewValue) const override;
	virtual void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;
	// 属性结算后记录韧性下降的恢复期限，并将最终 MaxSpeed 同步到角色移动组件。
	virtual void PostAttributeChange(const FGameplayAttribute& Attribute, float OldValue, float NewValue) override;

	// 每次实际损失韧性后暂停自然恢复的游戏时间，单位秒；属性结算读取，后续损失会重新等待完整时长。
	UPROPERTY(EditDefaultsOnly, Category = "AO|Stamina", meta = (ClampMin = "0", Units = "s"))
	float StaminaRecoveryDelay = 12.0f;

	// 最近一次韧性下降后允许自然恢复的世界时间；下降回调重置、恢复效果读取，初始零表示尚未受损。
	double StaminaRecoveryAllowedTime = 0.0;

public:
	UPROPERTY(BlueprintReadOnly, Category = "AO|Stamina", meta = (AllowPrivateAccess = true))
	FGameplayAttributeData StaminaBonus;

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Stamina, Category = "AO|Stamina", meta = (AllowPrivateAccess = true))
	FGameplayAttributeData Stamina;
	UFUNCTION()
	void OnRep_Stamina(const FGameplayAttributeData& OldValue);

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_MaxStamina, Category = "AO|Stamina", meta = (AllowPrivateAccess = true))
	FGameplayAttributeData MaxStamina;
	UFUNCTION()
	void OnRep_MaxStamina(const FGameplayAttributeData& OldValue);

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Vigor, Category = "AO|Vigor", meta = (AllowPrivateAccess = true))
	FGameplayAttributeData Vigor;
	UFUNCTION()
	void OnRep_Vigor(const FGameplayAttributeData& OldValue);

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_MaxVigor, Category = "AO|Vigor", meta = (AllowPrivateAccess = true))
	FGameplayAttributeData MaxVigor;
	UFUNCTION()
	void OnRep_MaxVigor(const FGameplayAttributeData& OldValue);

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Attack, Category = "AO|Attack", meta = (AllowPrivateAccess = true))
	FGameplayAttributeData Attack;
	UFUNCTION()
	void OnRep_Attack(const FGameplayAttributeData& OldValue);

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Defense, Category = "AO|Defense", meta = (AllowPrivateAccess = true))
	FGameplayAttributeData Defense;
	UFUNCTION()
	void OnRep_Defense(const FGameplayAttributeData& OldValue);

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Resistance, Category = "AO|Resistance", meta = (AllowPrivateAccess = true))
	FGameplayAttributeData Resistance;
	UFUNCTION()
	void OnRep_Resistance(const FGameplayAttributeData& OldValue);

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_CritChance, Category = "AO|CritChance", meta = (AllowPrivateAccess = true))
	FGameplayAttributeData CritChance;
	UFUNCTION()
	void OnRep_CritChance(const FGameplayAttributeData& OldValue);

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_CritDamage, Category = "AO|CritDamage", meta = (AllowPrivateAccess = true))
	FGameplayAttributeData CritDamage;
	UFUNCTION()
	void OnRep_CritDamage(const FGameplayAttributeData& OldValue);

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_HitReactTotalThreshold, Category = "AO|HitReact", meta = (AllowPrivateAccess = true, ClampMin = "0.0"))
	FGameplayAttributeData HitReactTotalThreshold;
	UFUNCTION()
	void OnRep_HitReactTotalThreshold(const FGameplayAttributeData& OldValue);

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_MaxSpeed, Category = "AO|Speed", meta = (AllowPrivateAccess = true))
	FGameplayAttributeData MaxSpeed;
	UFUNCTION()
	// 将服务端最终速度同步到本地预测使用的移动组件。
	void OnRep_MaxSpeed(const FGameplayAttributeData& OldValue);
	// 将已结算的 GAS 速度投递给当前 Avatar，启动或换人时允许 Avatar 尚未到位。
	void ApplyMaxSpeedToAvatar() const;

	// Bonus 属性只做中间承接，避免把临时加成直接写进本体属性后丢失来源边界。
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_SprintSpeedBonus, Category = "AO|SprintSpeedBonus", meta = (AllowPrivateAccess = true))
	FGameplayAttributeData SprintSpeedBonus;
	UFUNCTION()
	void OnRep_SprintSpeedBonus();

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_VigorBonus, Category = "AO|VigorBonus", meta = (AllowPrivateAccess = true))
	FGameplayAttributeData VigorBonus;
	UFUNCTION()
	void OnRep_VigorBonus();

	// 统一制造总加成。
	// 角色制造先直接读取这个总属性，后续如果工作台、Buff 或装备也要并入，
	// 仍然优先汇总到这里，而不是让制造组件自己散读多个来源。
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_CraftingSpeedBonus, Category = "AO|Crafting", meta = (AllowPrivateAccess = true))
	FGameplayAttributeData CraftingSpeedBonus;
	UFUNCTION()
	void OnRep_CraftingSpeedBonus(const FGameplayAttributeData& OldValue);

};
