// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "AegisOdyssey/Equipment/AOEquipmentDefinition.h"
#include "AegisOdyssey/Character/AOAnimStateData.h"
#include "GameplayTagContainer.h"
#include "AOWeaponDefinition.generated.h"

class UAOAnimStateData;
class UAOAttackEffectProfile;
/**
 * 
 */
UCLASS()
class AEGISODYSSEY_API UAOWeaponDefinition : public UAOEquipmentDefinition
{
	GENERATED_BODY()
public:
	// 从定义创建库存物品时选择武器实例。自定义实例照常生效，默认实例能提供攻击能力和武器观测使用的判定段。
	virtual TSubclassOf<UAOInventoryItemInstance> GetPreferredInstanceType() const override;
	const virtual UAOAnimStateData* GetWeaponAnimStateData() const {return WeaponAnimStateData;}
	// 读取普攻实测有效的胶囊表面间距，零向量表示交给武器扫掠段估算。
	FVector2D GetLightAttackSpacing() const { return LightAttackSpacing; }
	float GetWeaponAttack() const { return WeaponAttack; }
	float GetWeaponCritChance() const { return WeaponCritChance; }
	float GetWeaponCritDamage() const { return WeaponCritDamage; }
	const FGameplayTag& GetWeaponTag() const { return WeaponTag; }
	const FGameplayTagContainer& GetDamageTypeTags() const { return DamageTypeTags; }
	const UAOAttackEffectProfile* GetDefaultAttackEffectProfile() const { return DefaultAttackEffectProfile; }
protected:
	// 普攻起手时双方胶囊表面之间的有效间距，X 是下限，Y 是上限，单位厘米。
	// 以武器动画和实际扫掠校准。追击、普攻瞄准辅助共同读取，零向量使用判定插槽的长度估算。
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Melee", meta = (ClampMin = "0.0"))
	FVector2D LightAttackSpacing = FVector2D::ZeroVector;

	// 武器在战斗系统中的统一身份标签。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat")
	FGameplayTag WeaponTag;

	// 武器直接提供给总攻击力计算链的攻击值。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat")
	float WeaponAttack = 0.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat")
	float WeaponCritChance = 0.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat")
	float WeaponCritDamage = 0.0f;

	// 武器默认附带的伤害类型标签。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat")
	FGameplayTagContainer DamageTypeTags;

	// 只作为默认攻击表现编排入口，不承载命中/伤害真值。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat|Presentation")
	TObjectPtr<UAOAttackEffectProfile> DefaultAttackEffectProfile = nullptr;

	UPROPERTY(EditDefaultsOnly,BlueprintReadOnly)
	TObjectPtr<UAOAnimStateData> WeaponAnimStateData;  //只读属性
};
