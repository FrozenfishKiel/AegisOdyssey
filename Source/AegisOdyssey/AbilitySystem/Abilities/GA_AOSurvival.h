#pragma once

#include "AOGameplayAbility.h"
#include "GA_AOSurvival.generated.h"

class UAOBackPackComponent;
class UAOQuickBarComponent;
struct FOnAttributeChangeData;

/** 按库存、角色控制权和属性状态维护玩家的生存效果。效果参数由各自的 GE 资产配置。 */
UCLASS()
class AEGISODYSSEY_API UGA_AOSurvival : public UAOGameplayAbility
{
	GENERATED_BODY()
public:
	// 通过角色的 AbilitySet 在服务器自动启动一次，并选择默认的生存效果类型。
	UGA_AOSurvival();

protected:
	// 连接库存、ASC 与控制权变化，接手一个已有角色时立即按当前状态施加效果。
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	// 释放能力注册的委托及持续效果，确保切换角色时不会留下旧周期和惩罚。
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

private:
	// 将两处库存提交的真实重量写到 ASC，容量或负重改变后由同一条效果判定路径处理。
	void RefreshCarryWeight();
	// 资源、生命或容量实时变化时，根据 GAS 当前值刷新需要保留的效果。
	void OnAttributeChanged(const FOnAttributeChangeData& Change);
	// 控制权改变后重新判断角色是否继续消耗，保留已有饱食和水分。
	UFUNCTION()
	void OnControllerChanged(APawn* Pawn, AController* OldController, AController* NewController);
	// 从 ASC 与角色状态判断满载、消耗和耗尽的效果组合。
	void RefreshEffects();

	// 角色正常消耗的周期 GE。通过效果资产配置饱食和水分的衰减速度。
	UPROPERTY(EditDefaultsOnly, Category = "Survival")
	TSubclassOf<UGameplayEffect> DecayEffect;

	// 满载效果类型。携带过量时由能力施加，管理移速乘数和冲刺限制。
	UPROPERTY(EditDefaultsOnly, Category = "Survival")
	TSubclassOf<UGameplayEffect> CarryLimitEffect;

	// 耗尽期间的自然体力恢复效果。饱食或水分至少一项为零时施加。
	UPROPERTY(EditDefaultsOnly, Category = "Survival")
	TSubclassOf<UGameplayEffect> VigorPenaltyEffect;

	// 耗尽期间的周期扣血效果。两项都恢复后由能力撤销。
	UPROPERTY(EditDefaultsOnly, Category = "Survival")
	TSubclassOf<UGameplayEffect> HealthLossEffect;

	// 角色用于携带物品的背包。能力读取库存并对称管理观察委托。
	TWeakObjectPtr<UAOBackPackComponent> BackPack;

	// 角色用于携带物品的快捷栏。能力读取库存并对称管理观察委托。
	TWeakObjectPtr<UAOQuickBarComponent> QuickBar;

	// 当前正常消耗周期的 GAS 句柄，失去控制权或死亡时停止周期。
	FActiveGameplayEffectHandle ActiveDecay;
	// 当前满载效果的 GAS 句柄，减到上限以下时移除。
	FActiveGameplayEffectHandle ActiveCarryLimit;
	// 当前饥渴恢复惩罚的 GAS 句柄，两个资源都回到正值后恢复正常。
	FActiveGameplayEffectHandle ActiveVigorPenalty;
	// 当前饥渴扣血的 GAS 句柄，双重耗尽也只维持一个周期。
	FActiveGameplayEffectHandle ActiveHealthLoss;
};