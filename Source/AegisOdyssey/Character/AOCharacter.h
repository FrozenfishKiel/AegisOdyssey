// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "AOExtPawnComponent.h"
#include "AbilitySystemInterface.h"
#include "CombatInterface.h"
#include "ModularCharacter.h"
#include "AegisOdyssey/Enum/EquipState.h"
#include "AegisOdyssey/Interaction/InteractableTarget.h"
#include "AegisOdyssey/Inventory/AOBackPackComponent.h"
#include "AegisOdyssey/Inventory/InventoryInterface.h"
#include "Interfaces/AOBotInterface.h"
#include "AOCharacter.generated.h"

class UAOCharacterCombatManagerComponent;
class ICombatInterface;
class UAOQuickBarComponent;
class UAOWeaponManagerComponent;
class UAOFormalEquipmentManagerComponent;
class UAOFormalEquipmentSlotInventoryComponent;
class UAOInventoryComponent;
class UAOSkillSlotInventoryComponent;
class UAOPersistentStateTagComponent;
class UAOAIDecisionComponent;
class UAOHealthAttributeSet;
class USpringArmComponent;
class UAOCameraComponent;
class UAOSkillComponent;
class UAOCraftingComponent;
class UBoxComponent;
class UMotionWarpingComponent;
/**
 * 
 */
UCLASS()
class AEGISODYSSEY_API AAOCharacter : public AModularCharacter,public IAbilitySystemInterface,public ICombatInterface,public IAOBotInterface, public IInteractableTarget, public IInventoryInterface
{
	GENERATED_BODY()
public:
	static const FName NAME_AOAbilityReady;
	// 构建玩家与 AI 共用的角色组件，包括负责合成步态上限的移动组件。
	AAOCharacter(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());
	UFUNCTION(BlueprintCallable)
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	virtual UAOAbilitySystem* GetSourceASC() const {return AOSourceASC ? AOSourceASC : nullptr;}

	UFUNCTION(BlueprintCallable, Category = "AOCharacter")
	USceneComponent* GetEquipmentAttachTargetByTag(const FName Tag) const;
	
	UFUNCTION(BlueprintCallable, Category = "AOCharacter")
	EEquipState FindEquipState() const;

	UFUNCTION(BlueprintPure, Category = "AOCharacter")
	UAOCraftingComponent* GetCraftingComponent() const { return CharacterCraftingComponent; }

	UFUNCTION(BlueprintPure, Category = "AOCharacter")
	UMotionWarpingComponent* GetMotionWarpingComponent() const { return MotionWarpingComponent; }

	// 选择步态时读取能力的走路请求。远端玩家也采用其同步过来的输入选择。
	UFUNCTION(BlueprintPure, Category = "AO|Movement")
	bool ShouldUseSharedWalkGait() const;

	// 应用角色蓝图已选定的走路速度，并在玩家主动切换走路档时同步输入选择。
	UFUNCTION(BlueprintCallable, Category = "AO|Movement")
	void ApplyWalkGaitSpeed(double AuthoredSpeed, bool bWalking);

	// 提供当前交互者能看到的库存操作，兼容只有打开入口的已有蓝图。
	virtual void GatherInteractionOptions(FInteractionOptionBuilder& OptionBuilder) override;
	// 在服务端核对查看者身份和库存操作标识。
	virtual bool CanExecuteInteraction(const FGameplayTag& InteractionEventTag, const FGameplayEventData& EventData) const override;
	// 根据本角色的查看资格和操作配置，请求查看者的会话组件打开本角色背包。
	virtual bool ExecuteInteraction(const FGameplayTag& InteractionEventTag, const FGameplayEventData& EventData) override;
	virtual UAOInventoryComponent* GetInventoryComponent() override;
	const UAOInventoryComponent* GetInventoryComponent() const;

	// 判断本角色能否作为外部库存目标，活着的玩家或敌人不开放背包。
	bool CanOpenInventoryAsContainer() const;
	// 调试查看背包时，返回第一个配置了可加载面板的库存操作，找不到则返回空。
	const FInteractionOption* GetDefaultInventoryInteractionOption() const;
private:
	// 玩家主动选择的走路档。拥有者从本地输入更新，服务端和模拟代理用同步值。
	UPROPERTY(Replicated)
	bool bPlayerWalkRequested = false;

	// 服务端接收拥有者切换步态的请求，再独立计算当前能走多快。
	UFUNCTION(Server, Reliable)
	void ServerSetPlayerWalkRequested(bool bRequested);

	UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="AOCharacterConfig",meta=(AllowPrivateAccess=true))
	TObjectPtr<UAOExtPawnComponent> AOExtPawnComp;
	UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="AOCharacterConfig",meta=(AllowPrivateAccess=true))
	TObjectPtr<UAOAbilitySystem> AOSourceASC;
	UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="AOCharacterConfig",meta=(AllowPrivateAccess=true))
	TObjectPtr<UAOCameraComponent> AOCameraComponent;
	UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category="AOCharacterConfig",meta=(AllowPrivateAccess=true))
	TObjectPtr<USpringArmComponent> SpringArmComponent;
	UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category="AOCharacterConfig",meta=(AllowPrivateAccess=true))
	TObjectPtr<UAOWeaponManagerComponent> WeaponInventoryManager;
	UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category="AOCharacterConfig",meta=(AllowPrivateAccess=true))
	TObjectPtr<UAOBackPackComponent> CharacterBackPackComponent;
	UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category="AOCharacterConfig",meta=(AllowPrivateAccess=true))
	TObjectPtr<UAOQuickBarComponent> CharacterQuickBar;
	// 角色技能系统的运行时总入口。
	// 后续技能来源接入、槽位管理、输入触发、AI 命令和 UI 请求都会尽量收口到这个组件。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AOCharacterConfig", meta = (AllowPrivateAccess = true))
	TObjectPtr<UAOSkillComponent> CharacterSkillComponent;
	// 技能槽库存适配层。
	// 它让技能槽可以复用现有库存拖拽/交换语义，但不替代 SkillComponent 的运行时真相职责。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AOCharacterConfig", meta = (AllowPrivateAccess = true))
	TObjectPtr<UAOSkillSlotInventoryComponent> CharacterSkillSlotInventoryComponent;
	UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category="AOCharacterConfig",meta=(AllowPrivateAccess=true))
	TObjectPtr<UAOCraftingComponent> CharacterCraftingComponent;
	// 正式装备管理组件只负责头盔/盔甲/手部/项链/鞋子的长期穿戴真相。
	// 武器继续走 WeaponManager，这里不和当前武器激活态混用。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AOCharacterConfig", meta = (AllowPrivateAccess = true))
	TObjectPtr<UAOFormalEquipmentManagerComponent> CharacterFormalEquipmentManagerComponent;
	// 正式装备栏库存外壳。
	// 它只给 UI 和库存交换链一个正式容器入口，运行时真相仍由 FormalEquipmentManager 持有。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AOCharacterConfig", meta = (AllowPrivateAccess = true))
	TObjectPtr<UAOFormalEquipmentSlotInventoryComponent> CharacterFormalEquipmentSlotInventoryComponent;
	UPROPERTY(EditDefaultsOnly,BlueprintReadOnly,Category="AOCharacterConfig",meta=(AllowPrivateAccess=true))
	TObjectPtr<UAOCharacterCombatManagerComponent> CharacterCombatManagerComponent;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="AOCharacterConfig", meta=(AllowPrivateAccess=true))
	TObjectPtr<UAOPersistentStateTagComponent> PersistentStateTagComponent;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="AOCharacterConfig", meta=(AllowPrivateAccess=true))
	TObjectPtr<UAOAIDecisionComponent> AIDecisionComponent;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="AOCharacterConfig", meta=(AllowPrivateAccess=true))
	TObjectPtr<UMotionWarpingComponent> MotionWarpingComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "AO|Interaction", meta = (AllowPrivateAccess = true))
	TObjectPtr<UBoxComponent> InteractionBounds = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "AO|Interaction", meta = (AllowPrivateAccess = true))
	TArray<FInteractionOption> InventoryInteractionOptions;

protected:
	void DisableMovementAndCollision();
	void HandleStateTreeChange();
	// 核对访问者和本角色的外部库存资格，查询和执行使用同一结果。
	bool CanOpenInventoryForInteractor(const APawn* InteractingPawn) const;
	bool IsDeadForInventoryInteraction() const;
protected:
	virtual void PossessedBy(AController* NewController) override;
	virtual void UnPossessed() override;

	virtual void Reset() override;
	virtual void OnRep_Controller() override;
	virtual void OnRep_PlayerState() override;
	virtual void PostInitializeComponents() override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	//UFUNCTION(BlueprintCallable, Category="AOCharacter")
	//void TestFunc(UPARAM(ref) int32& InOutValue , bool Testbool);
protected:
	UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="AOCharacterConfig")
	TMap<FGameplayTag, EEquipState> TagToEquipState;
private:
	UPROPERTY()
	TObjectPtr<const UAOHealthAttributeSet> HealthAttributes;
	
	EEquipState EquipState;
	
	
	/*等级系统*/
public:
	UFUNCTION(BlueprintCallable, Category = "AO|Level")
	int32 GetCharacterLevel() const { return CharacterLevel; }
	
	UFUNCTION(BlueprintCallable, Category = "AO|Level")
	int32 GetCharacterXP() const { return CharacterXP; }
	
	UFUNCTION(BlueprintCallable, Category = "AO|Level")
	int32 GetAvailableAttributePoints() const { return AvailableAttributePoints; }
	
	void SetCharacterLevel(int32 NewLevel);
	void AddToCharacterLevel(int32 DeltaLevel);
	
	void SetCharacterXP(int32 NewXP);
	void AddToCharacterXP(int32 DeltaXP);
	
	void SetAvailableAttributePoints(int32 NewPoints);
	void AddToAvailableAttributePoints(int32 DeltaPoints);
	
	bool TryLevelUp();
	int32 GetXPRequiredForLevel(int32 Level) const;
	int32 GetAttributePointsForLevel(int32 Level) const;
	
	DECLARE_MULTICAST_DELEGATE_TwoParams(FOnCharacterLevelChanged, int32, int32);
	FOnCharacterLevelChanged OnCharacterLevelChangedDelegate;
	
	DECLARE_MULTICAST_DELEGATE_TwoParams(FOnCharacterXPChanged, int32, int32);
	FOnCharacterXPChanged OnCharacterXPChangedDelegate;
	
	DECLARE_MULTICAST_DELEGATE_TwoParams(FOnAttributePointsChanged, int32, int32);
	FOnAttributePointsChanged OnAttributePointsChangedDelegate;
	
	virtual const UAOPawnData* GetPawnData() const override {return BotPawnData;}
protected:
	// 注册角色属性与主动走路选择的复制范围。
	virtual void GetLifetimeReplicatedProps(TArray<class FLifetimeProperty>& OutLifetimeProps) const override;

	UFUNCTION()
	void OnRep_CharacterLevel(int32 OldLevel);
	
	UFUNCTION()
	void OnRep_CharacterXP(int32 OldXP);
	
	UFUNCTION()
	void OnRep_AvailableAttributePoints(int32 OldPoints);
	
	UPROPERTY(VisibleAnywhere, ReplicatedUsing = OnRep_CharacterLevel, Category = "AO|Level")
	int32 CharacterLevel = 1;
	
	UPROPERTY(VisibleAnywhere, ReplicatedUsing = OnRep_CharacterXP, Category = "AO|Level")
	int32 CharacterXP = 0;
	
	UPROPERTY(VisibleAnywhere, ReplicatedUsing = OnRep_AvailableAttributePoints, Category = "AO|Level")
	int32 AvailableAttributePoints = 0;
	
	/*Interface*/
protected:
	virtual void ApplyDamageToTarget(const FAttackedInfo& AttackedInfo) override;
private:
	UPROPERTY(EditDefaultsOnly , meta = (AllowPrivateAccessor) , Category = "AI|PawnData")
	TObjectPtr<const UAOPawnData> BotPawnData;
};
