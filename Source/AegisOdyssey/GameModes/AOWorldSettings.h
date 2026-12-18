// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "AOExperienceDefinition.h"
#include "AOExperienceDefinition.h"
#include "GameFramework/WorldSettings.h"
#include "AOWorldSettings.generated.h"

/**
 * 
 */
class UAOExperienceDefinition;
class AAOCharacter;
class UAOInventoryItemDefinition;
class UStateTree;

// 关卡为每名玩家准备的同伴。初始物品仅用于本场景，不参与工作所需工具的判断。
USTRUCT(BlueprintType)
struct FAOStartingAlly
{
	GENERATED_BODY()

	// 队员的显示名，由关卡作者填写，团队页按队员位置区分同名角色。
	UPROPERTY(EditAnywhere, Category="Team")
	FText DisplayName;

	// 同伴角色蓝图，由服务器在玩家首次进入时生成，沿用角色自身的能力配置。
	UPROPERTY(EditAnywhere, Category="Team")
	TSubclassOf<AAOCharacter> PawnClass;

	// 本角色响应派工的行为树，接到第一项安排时启动。
	UPROPERTY(EditAnywhere, Category="Team")
	TObjectPtr<UStateTree> WorkTree;

	// 相对玩家出生点的偏移，单位厘米。关卡作者给不同队员留出可站立的位置。
	UPROPERTY(EditAnywhere, Category="Team")
	FVector Offset = FVector::ZeroVector;

	// 关卡额外提供的随身物品，服务器按普通入包规则尝试放入，每项一份，允许留空。
	UPROPERTY(EditAnywhere, Category="Team")
	TArray<TSubclassOf<UAOInventoryItemDefinition>> Items;
};
UCLASS()
class AEGISODYSSEY_API AAOWorldSettings : public AWorldSettings
{
	GENERATED_BODY()
public:
	AAOWorldSettings(const FObjectInitializer& ObjectInitializer);

	// 本场景初始队伍由服务器读取。其他关卡默认没有同伴，也不会额外生成工具。
	UPROPERTY(EditAnywhere, Category="Team")
	TArray<FAOStartingAlly> StartingAllies;

	// Returns the default experience to use when a server opens this map if it is not overridden by the user-facing experience
	FPrimaryAssetId GetDefaultGameplayExperience() const;
	TSubclassOf<UAOExperienceDefinition> GetFeatureDefinitionClass() const;
protected:
	// The default experience to use when a server opens this map if it is not overridden by the user-facing experience
	UPROPERTY(EditDefaultsOnly, Category=GameMode)
	TSoftClassPtr<UAOExperienceDefinition> DefaultGameplayDefinition;
};
