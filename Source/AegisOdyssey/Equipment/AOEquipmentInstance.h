// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "AegisOdyssey/Equipment/Features/AOEquipmentFeatureAction.h"
#include "AegisOdyssey/Inventory/AOInventoryItemInstance.h"
#include "AOEquipmentInstance.generated.h"

struct FAOEquipmentSpawnedConfig;
class UAOInventoryItemDefinition;
class UAnimMontage;
struct FGameplayTag;

UCLASS(BlueprintType, Blueprintable, DefaultToInstanced)
class AEGISODYSSEY_API UAOEquipmentInstance : public UAOInventoryItemInstance
{
	GENERATED_BODY()

public:
	UAOEquipmentInstance(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	virtual UWorld* GetWorld() const override final;

	UFUNCTION(BlueprintPure, Category = Equipment)
	UObject* GetInstigator() const { return Instigator; }

	void SetInstigator(UObject* InInstigator) { Instigator = InInstigator; }

	UFUNCTION(BlueprintPure, Category = Equipment)
	APawn* GetPawn() const;

	UFUNCTION(BlueprintPure, Category = Equipment, meta = (DeterminesOutputType = PawnType))
	APawn* GetTypedPawn(TSubclassOf<APawn> PawnType) const;

	UFUNCTION(BlueprintPure, Category = Equipment)
	inline TArray<AActor*> GetSpawnedActors() const { return SpawnedActors; }

	/** 在持有者的目标网格上生成并挂接装备实体，使其模型握点与装备定义的掌位对齐。 */
	virtual void SpawnEquipmentActors(const TArray<FAOEquipmentSpawnedConfig> SpawnConfigList);
	virtual void DestoryEquipmentActors();

	virtual void OnEquiped(APawn* OwnerPawn);
	virtual void OnUnEquiped(APawn* OwnerPawn);

	virtual void BeginHeldUse(APawn* UserPawn) override;
	virtual void EndHeldUse(APawn* UserPawn) override;
	virtual bool CanUseFromInventory(const FAOInventoryEntry& InventoryEntry, APawn* UserPawn) const override;

private:
	UFUNCTION()
	void OnRep_Instigator();

	UFUNCTION()
	void OnRep_SpawnedActors();

protected:
	void ApplyEquipmentFeatureActions(APawn* OwnerPawn);
	void RemoveEquipmentFeatureActions(APawn* OwnerPawn);
	void PlayEquipAnimation(APawn* OwnerPawn);
	void PlayUnEquipAnimation(APawn* OwnerPawn);
	void TryPlayEquipmentAnimation(APawn* OwnerPawn, UAnimMontage* MontageToPlay, const FGameplayTag& AbilityInputTag) const;

protected:
	// 本次装备的可选发起者。调用方可通过 SetInstigator 指定，蓝图可以查询，物品转给其他持有者时不沿用。
	UPROPERTY(NonPIEDuplicateTransient, ReplicatedUsing = OnRep_Instigator)
	TObjectPtr<UObject> Instigator;

	// 当前角色身上的装备实体。装备与卸下负责维护，存入容器的物品不再持有这些场景引用。
	UPROPERTY(NonPIEDuplicateTransient, ReplicatedUsing = OnRep_SpawnedActors)
	TArray<TObjectPtr<AActor>> SpawnedActors;

	// 当前装备期间已应用的功能及释放信息。原角色卸下时处理，交给其他角色时必须能够重新应用。
	UPROPERTY(Transient, NonPIEDuplicateTransient)
	TArray<FAOEquipmentFeatureActionRuntimeData> ActiveFeatureActionRuntimeData;

protected:
	UFUNCTION(BlueprintImplementableEvent, Category = Equipment, meta = (DisplayName = "OnEquipped"))
	void K2_OnEquipped();

	UFUNCTION(BlueprintImplementableEvent, Category = Equipment, meta = (DisplayName = "OnUnEquipped"))
	void K2_OnUnEquipped();
};
