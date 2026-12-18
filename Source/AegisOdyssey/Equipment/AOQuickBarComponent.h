// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "AegisOdyssey/Inventory/AOInventoryComponent.h"
#include "Components/GameFrameworkInitStateInterface.h"
#include "AOQuickBarComponent.generated.h"

class UMVVM_InventoryMenu;
class FAOInventoryChange;

UCLASS(BlueprintType)
class AEGISODYSSEY_API UAOQuickBarComponent : public UAOInventoryComponent, public IGameFrameworkInitStateInterface
{
	GENERATED_BODY()

public:
	UAOQuickBarComponent(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	// 选中一个快捷格并结束依赖旧选择的手持用途，再执行新格的使用规则。
	UFUNCTION(BlueprintCallable, Server, Reliable)
	void SetActivateIndex(int32 NewIndex);

	// 返回本地已同步的选中槽号。空格和收起手持物的格子也能保持选中。
	int32 GetActiveSlotIndex() const { return ActivateSlotIndex; }

	virtual UAOInventoryComponent* GetInventoryComponent() override { return this; }
	virtual void BroadCastInventoryChange(int32 ChangedIndex) override;

	// The pawn has one active hand use, including items used directly from its backpack.
	UFUNCTION(BlueprintPure, Category = "Inventory")
	UAOInventoryItemInstance* GetHeldItem() const { return HeldItem; }

	// 从真实手持格预留一份，可一并预留置换产物。调用者成功后提交，失败时离开作用域即可恢复。
	bool ReserveHeldUnit(const UAOInventoryItemInstance& Expected, FAOInventoryChange& Change,
		TSubclassOf<UAOInventoryItemDefinition> Replacement = nullptr) const;

	bool UseHeldSlot(UAOInventoryComponent& Source, int32 SlotIndex, bool bToggle);
	void ValidateHeldSlotFrom(const UAOInventoryComponent& Source);

	static const FName NAME_ActorFeatureName;
	virtual FName GetFeatureName() const override { return NAME_ActorFeatureName; }

	UFUNCTION(BlueprintCallable, Category = "QuickBar")
	void CycleActiveSlotForward();

	UFUNCTION(BlueprintCallable, Category = "QuickBar")
	void CycleActiveSlotBackward();

public:
	virtual void BroadCastInventoryAddOnClient(const TArrayView<int32> AddIndices, int32 FinalSize, const TArray<FAOInventoryEntry>& TargetList) override;
	virtual void BroadCastInventoryChangeOnClient(const TArrayView<int32> ChangedIndices, int32 FinalSize) override;
	virtual void BroadCastInventoryRemoveOnClient(const TArrayView<int32> RemovedIndices, int32 FinalSize) override;
	UMVVM_InventoryMenu* GetQuickBarViewModel() const { return QuickBarViewModel; }

protected:
	virtual void RefreshSlotUseAfterCommit() override;
	virtual void OnActorInitStateChanged(const FActorInitStateChangedParams& Params) override;
	virtual void HandleChangeInitState(UGameFrameworkComponentManager* Manager, FGameplayTag CurrentState, FGameplayTag DesiredState) override;
	virtual void CheckDefaultInitialization() override;
	virtual void OnRegister() override;
	virtual void InitializeParams() override;
	virtual void InitializeOrRefreshInventorySlots() override;
	virtual void GetLifetimeReplicatedProps(TArray<class FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;

	UFUNCTION()
	void OnRep_QuickBarViewModel();

	// 单机或监听服本地玩家也需要主动收到一次 ViewModel 刷新广播。
	void NotifyLocalQuickBarViewModelChanged() const;

private:
	void RefreshSelectedItem(bool bExplicitUse);
	void ReleaseHeldItem();

	UFUNCTION()
	void OnRep_HeldItem(UAOInventoryItemInstance* Previous);

	UPROPERTY(ReplicatedUsing = OnRep_HeldItem)
	TObjectPtr<UAOInventoryItemInstance> HeldItem;
	TWeakObjectPtr<UAOInventoryComponent> HeldSource;
	int32 HeldSlot = INDEX_NONE;

	TWeakObjectPtr<UAOInventoryItemInstance> SelectedItem;

	// 角色当前选中的快捷格，从左到右由零开始。服务端确认切槽后写入，滚轮和界面共用这个位置。
	UPROPERTY(Replicated)
	int32 ActivateSlotIndex = 0;

	UPROPERTY(ReplicatedUsing = OnRep_QuickBarViewModel)
	TObjectPtr<UMVVM_InventoryMenu> QuickBarViewModel = nullptr;
};
