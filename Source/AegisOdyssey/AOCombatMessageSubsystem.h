#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "AOCombatResultMessage.h"
#include "AOCombatMessageSubsystem.generated.h"

DECLARE_MULTICAST_DELEGATE_OneParam(FAOCombatResultMessageNativeDelegate, const FAOCombatResultMessage&);

// 一次普通命中或格挡接触，包含攻击者、受击者、直接损血和格挡结果。弹反与无敌化解的攻击不发布。
DECLARE_MULTICAST_DELEGATE_FourParams(FAOAttackImpactDelegate, AActor*, AActor*, float, bool);

// 世界级战斗结果消息子系统。
// 它只负责把已经完成结算的战斗真相在本地世界里广播；
// 当运行在服务端时，还会把相关结果定向转发给相关客户端，再由客户端在本地世界里复播。
UCLASS()
class AEGISODYSSEY_API UAOCombatMessageSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	// 世界级统一战斗消息入口。
	// 这里只暴露已经完成结算的正式结果，不解释任何战斗真相。
	UFUNCTION(BlueprintPure, Category = "AO|Combat", meta = (WorldContext = "WorldContextObject"))
	static UAOCombatMessageSubsystem* Get(const UObject* WorldContextObject);

	// 向本世界和相关的远端玩家各派送一次正式结果，供 AI、UI 等订阅方共享结算事实。
	void BroadcastCombatResult(const FAOCombatResultMessage& Message);
	void BroadcastCombatResultLocal(const FAOCombatResultMessage& Message);

	// 来自攻击入口的单次接触。多段效果可以产生多条数值消息，AI 按这一次接触记一次受击。
	FAOAttackImpactDelegate OnAttackImpact;
	FAOCombatResultMessageNativeDelegate OnCombatResultMessage;
};
