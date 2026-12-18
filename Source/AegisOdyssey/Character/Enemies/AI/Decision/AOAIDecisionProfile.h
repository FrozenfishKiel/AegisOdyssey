// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "AegisOdyssey/Character/Enemies/AI/Decision/AOAIDecisionTypes.h"
#include "AegisOdyssey/Character/Enemies/AI/Decision/Inventory/AOAIInventoryDecisionTypes.h"
#include "AOAIDecisionProfile.generated.h"

UCLASS(BlueprintType, Const, Meta = (DisplayName = "AO AI Decision Profile"))
class AEGISODYSSEY_API UAOAIDecisionProfile : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	// 载入旧配置时将本资产拥有的计分曲线关键点统一为整数分。
	virtual void PostLoad() override;

#if WITH_EDITOR
	// 配置改动后让计分曲线以整数分保存并刷新到编辑器。
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

	// 主战斗意图配置表。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AO|AI|Decision")
	TArray<FAOAIDecisionIntentDefinition> IntentDefinitions;

	// STE 只从这里读取“想要什么”的语义标签配置，不读取库存位置或候选物。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AO|AI|InventoryDecision")
	TArray<FAOAIInventoryDesireDefinition> InventoryDesireDefinitions;

private:
	// 统一处理战斗和库存的计分曲线纵轴。继续允许小数的距离、比例和时间输入。
	void NormalizePointCurves();
};
