// Fill out your copyright notice in the Description page of Project Settings.


#include "AOWeaponDefinition.h"
#include "AOWeaponInstance.h"
#include UE_INLINE_GENERATED_CPP_BY_NAME(AOWeaponDefinition)

// 有实例配置时遵循装备定义的选择；只靠武器定义发放或拾取时也保留武器身份。
TSubclassOf<UAOInventoryItemInstance> UAOWeaponDefinition::GetPreferredInstanceType() const
{
	return PreferredInstanceType ? PreferredInstanceType : TSubclassOf<UAOInventoryItemInstance>(UAOWeaponInstance::StaticClass());
}
