// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "AegisOdyssey/Inventory/AOInventoryItemDefinition.h"
#include "AOEquipmentDefinition.generated.h"

class UAOAbilitySet;
class AActor;
class UAOEquipmentInstance;
class UAOEquipmentFeatureAction;
/**
 * 
 */
USTRUCT(BlueprintType)
struct FAOEquipmentSpawnedConfig
{
     GENERATED_BODY()
public:
     FAOEquipmentSpawnedConfig() {}
 
     UPROPERTY(EditAnywhere , Category = EquipmentConfig)
     TSubclassOf<AActor> ActorSpawnedClass;  //生成的Actor保存的类引用
 
     /** Socket or bone on the selected character mesh. */
     UPROPERTY(EditAnywhere, Category = EquipmentConfig, meta = (DisplayName = "Character Socket"))
     FName AttachSocketName;

     /** Optional socket on the item's mesh. Place this visually at the center of the grasp. */
     UPROPERTY(EditAnywhere, Category = EquipmentConfig, meta = (DisplayName = "Item Grip Socket"))
     FName ItemGripSocketName = NAME_None;

     /** In character socket space. With an item grip socket, location and rotation place the grip;
      * otherwise they place the actor root. Scale always applies to the actor. */
     UPROPERTY(EditAnywhere, Category = EquipmentConfig, meta = (DisplayName = "Attachment Offset"))
     FTransform SpawnedTransform = FTransform::Identity;

     UPROPERTY(EditAnywhere, Category = EquipmentConfig, meta = (DisplayName = "Character Mesh Tag"))
     FName SpawnedMeshTag;
	
 };
UCLASS(Blueprintable , Const , Abstract , BlueprintType)
class AEGISODYSSEY_API UAOEquipmentDefinition : public UAOInventoryItemDefinition
{
	GENERATED_BODY()

public:
	UAOEquipmentDefinition(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	virtual TSubclassOf<UAOInventoryItemInstance> GetPreferredInstanceType() const override;
public:
	inline const TArray<TObjectPtr<UAOAbilitySet>>& GetAbilitySetsToGrant() const {return AbilitySetsToGrant;}
	inline const TArray<TObjectPtr<UAOEquipmentFeatureAction>>& GetFeatureActionsToGrant() const { return FeatureActions; }
	UPROPERTY(EditDefaultsOnly, Category = EquipmentConfig , meta = (AllowPrivateAccess))
	TArray<FAOEquipmentSpawnedConfig> ActorToSpawn;

	/** 指节包住该装备握柄时相对父骨的旋转。美术在装备定义中标定，角色动画只在模型实际挂到身上时采用这些指节。 */
	UPROPERTY(EditDefaultsOnly, Category = "EquipmentConfig|Grip")
	TMap<FName, FRotator> GripFingerRotations;

	/** 双手持械时，主腕相对原动作握位的校正量（右腕局部厘米）。角色手臂移向此位置，装备挂接作反向补偿，让另一只手继续沿原杆身握持或放开。 */
	UPROPERTY(EditDefaultsOnly, Category = "EquipmentConfig|Grip")
	FVector RightGripWristOffset = FVector::ZeroVector;

	/** 可滑握杆身的轴线，由装备网格上该插槽或骨的原点及局部 Z 轴定义。人偶在混合动作时沿此轴保留滑把和滚转，同时使杆身穿过已标定的握位。 */
	UPROPERTY(EditDefaultsOnly, Category = "EquipmentConfig|Grip")
	FName SlidingGripAxis = NAME_None;
private:
	UPROPERTY(EditDefaultsOnly, Category = EquipmentConfig , meta = (AllowPrivateAccess))
	TArray<TObjectPtr<UAOAbilitySet>> AbilitySetsToGrant;

	UPROPERTY(EditDefaultsOnly, Instanced, Category = EquipmentConfig, meta = (AllowPrivateAccess))
	TArray<TObjectPtr<UAOEquipmentFeatureAction>> FeatureActions;

};
