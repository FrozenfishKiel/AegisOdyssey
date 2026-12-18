// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "AegisOdyssey/AbilitySystem/AOAbilitySet.h"
#include "AegisOdyssey/Inventory/AOInventoryManagerComponent.h"
#include "AOWeaponManagerComponent.generated.h"


/**
 * 
 */
class UAOEquipmentInstance;
class UAOWeaponInstance;
UCLASS(BlueprintType)
class AEGISODYSSEY_API UAOWeaponManagerComponent : public UAOInventoryManagerComponent
{
	GENERATED_BODY()

public:
	UAOWeaponManagerComponent(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());
	UFUNCTION(BlueprintCallable)
	UAOEquipmentInstance* GetCurrentWeaponInstance() const;

	// 返回角色当前可用于近战的武器。服务器还要求武器实体已经挂到角色身上。
	static UAOWeaponInstance* FindEquippedWeapon(const AActor* Actor);
	
private:
	friend class UAOEquipmentInstance;
	void Equip(UAOEquipmentInstance& Equipment);
	void Unequip(UAOEquipmentInstance& Equipment);

	UPROPERTY(Transient)
	FAOAbilitySet_GrantedHandles GrantedHandles;
};
