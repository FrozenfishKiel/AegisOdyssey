// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "AegisOdyssey/Inventory/AOInventoryItemDefinition.h"
#include "AOFragment_Consumable.generated.h"

class UGameplayEffect;
struct FAOInventoryEntry;

// 描述并执行一类一次性消耗行为。片段选择效果和返还物；能力系统判定效果是否生效，库存负责数量。
UCLASS(BlueprintType)
class AEGISODYSSEY_API UAOFragment_Consumable : public UAOInventoryItemFragment
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Consumable")
	bool bAllowUseFromInventory = true;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Consumable", meta = (ClampMin = "0.0"))
	float EffectLevel = 1.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Consumable")
	TArray<TSubclassOf<UGameplayEffect>> EffectsToApply;

	// 用完一份后留下的容器类型。物品定义配置此项，片段在效果生效后提交预留的库存置换。留空时只扣用量。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Consumable")
	TSubclassOf<UAOInventoryItemDefinition> ReturnedContainer;

	bool HasUsableEffect() const;

	// 使用一份消耗品。有容器时连同库存置换一起结算，普通消耗品成功后把待扣的一份交给调用方。
	bool TryUse(FAOInventoryEntry& Source, APawn* UserPawn, int32& OutConsumeCount) const;
};
