// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "AegisOdyssey/Items/AOEquipmentItem.h"
#include "AOFormalEquipmentItem.generated.h"

class UAOFormalEquipmentDefinition;

/** 正式装备的场景实体。地面拾取沿用装备定义，穿戴后可让骨骼网格跟随角色。 */
UCLASS(Blueprintable, BlueprintType)
class AEGISODYSSEY_API AAOFormalEquipmentItem : public AAOEquipmentItem
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "AO|FormalEquipment")
	void SetFormalEquipmentDefinition(TSubclassOf<UAOFormalEquipmentDefinition> InFormalEquipmentDefinition);

	UFUNCTION(BlueprintPure, Category = "AO|FormalEquipment")
	TSubclassOf<UAOFormalEquipmentDefinition> GetFormalEquipmentDefinition() const;

	/** 从实际挂接点取得穿戴姿势，保留装备网格自身的布料模拟。 */
	virtual void InitializeActorSpawnConfig() override;

protected:
	/** 客户端收到挂接关系后同步穿戴表现，脱离时解除姿势跟随。 */
	virtual void OnRep_AttachmentReplication() override;

	/** 同骨架穿戴物是否共用角色姿势。装备蓝图按网格配置，挂接时读取，独立挂点道具保持关闭。 */
	UPROPERTY(EditDefaultsOnly, Category = "AO|FormalEquipment")
	bool bFollowCharacterPose = false;
};
