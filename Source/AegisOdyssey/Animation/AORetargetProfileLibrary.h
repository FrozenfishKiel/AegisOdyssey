#pragma once

#include "Kismet/BlueprintFunctionLibrary.h"
#include "Retargeter/IKRetargetProfile.h"
#include "AORetargetProfileLibrary.generated.h"

class UAnimInstance;

// 为角色动画蓝图把当前动画曲线投影到本次使用的 IK 重定向配置。
UCLASS()
class AEGISODYSSEY_API UAORetargetProfileLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	// 用“目标骨链名 → 曲线名”查表，返回本次播放的配置副本。
	// 输入配置没有匹配操作、骨链或动画曲线时，沿用原值。
	UFUNCTION(BlueprintPure, Category = "Animation|Retarget", meta = (BlueprintThreadSafe, DefaultToSelf = "AnimInstance", HidePin = "AnimInstance"))
	static FRetargetProfile ApplyRetargetChainCurves(
		const FRetargetProfile& InputProfile, const UAnimInstance* AnimInstance, const TMap<FName, FName>& ChainCurveMap);
};
