// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "AegisOdyssey/Character/Enemies/AI/AOAIInventoryUseTypes.h"
#include "AOAIInventoryRuntimeUseLibrary.generated.h"

class APawn;
class UAOInventoryComponent;

UCLASS()
class AEGISODYSSEY_API UAOAIInventoryRuntimeUseLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	// 在角色现有库存中解析请求。成功时输出可重新校验的槽位和物品实例。
	static bool TryResolveUseCommand(APawn* UserPawn, const FAOAIInventoryUseCommand& Command, FAOAIResolvedInventoryUseTarget& OutResolvedTarget);
	// 通过共享库存入口尝试操作。搜索装备时可要求实际装备成功，并把已装备视为目标已达成。
	static bool TryExecuteResolvedTarget(APawn* UserPawn, const FAOAIResolvedInventoryUseTarget& ResolvedTarget, FAOAIInventoryUseExecutionResult& OutExecutionResult, bool bEnsureWeaponEquipped = false);
	// 解析现有物品，再用角色共享的库存入口执行并返回这一次的结果。
	static bool TryExecuteUseCommand(APawn* UserPawn, const FAOAIInventoryUseCommand& Command, FAOAIInventoryUseExecutionResult& OutExecutionResult);
	static int32 CountMatchingInventoryEntries(APawn* UserPawn, const FAOAIInventoryUseCommand& Command, bool bOnlyCountUsableEntries);
	// 按范围和物品条件列出槽位，可选择过滤当前不可用的物品。供库存观察和动作解析共用。
	static void GatherMatchingInventoryTargets(APawn* UserPawn, const FAOAIInventoryUseCommand& Command, bool bOnlyUsableEntries, TArray<FAOAIResolvedInventoryUseTarget>& OutResolvedTargets);

private:
	static void CollectOwnedInventoryComponents(APawn* UserPawn, const TArray<TSubclassOf<UAOInventoryComponent>>& AllowedInventoryComponentClasses, TArray<UAOInventoryComponent*>& OutInventoryComponents);
	static bool DoesInventoryComponentMatchScope(const UAOInventoryComponent& InventoryComponent, const TArray<TSubclassOf<UAOInventoryComponent>>& AllowedInventoryComponentClasses);
	static void GatherQuickBarCandidateSlotIndices(const FAOAIInventoryUseCommand& Command, TArray<int32>& OutSlotIndices);
	static bool TryResolveInventorySearchCommand(APawn* UserPawn, const FAOAIInventoryUseCommand& Command, FAOAIResolvedInventoryUseTarget& OutResolvedTarget);
	static bool TryResolveQuickBarCommand(APawn* UserPawn, const FAOAIInventoryUseCommand& Command, FAOAIResolvedInventoryUseTarget& OutResolvedTarget);
	static bool DoesInventoryEntryMatchQuery(UAOInventoryComponent& InventoryComponent, int32 SlotIndex, APawn* UserPawn, const FAOAIInventoryItemQuery& Query);
};
