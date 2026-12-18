#include "AORetargetProfileLibrary.h"

#include "Animation/AnimInstance.h"
#include "Retargeter/RetargetOps/BlendToSourceOp.h"
#include "Retargeter/RetargetOps/OffsetGoalsOp.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AORetargetProfileLibrary)

// UE 5.8 把旧的 IK Goals 拆成多个操作。先复制本次的配置，然后按设置类型访问已有操作。
// 从动画线程可读的属性曲线取 0 到 1 的比例，0 保持原值，1 恢复源端 IK 目标权重并撤去本地微调。
// 本次只写副本中的匹配骨链，避免覆盖其它链及资产默认设置。
FRetargetProfile UAORetargetProfileLibrary::ApplyRetargetChainCurves(
	const FRetargetProfile& InputProfile, const UAnimInstance* AnimInstance, const TMap<FName, FName>& ChainCurveMap)
{
	FRetargetProfile Profile = InputProfile;
	if (AnimInstance == nullptr || ChainCurveMap.IsEmpty())
	{
		return Profile;
	}

	for (FRetargetOpProfile& Op : Profile.RetargetOpProfiles)
	{
		if (auto* Blend = Op.SettingsToApply.GetMutablePtr<FIKRetargetBlendToSourceOpSettings>())
		{
			for (FIKRetargetBlendToSourceChainSettings& Chain : Blend->Chains)
			{
				float Alpha = 0.0f;
				if (const FName* Curve = ChainCurveMap.Find(Chain.TargetChainName);
					Curve && AnimInstance->GetCurveValue(*Curve, Alpha))
				{
					Chain.BlendToSource = FMath::Lerp(Chain.BlendToSource, 1.0, FMath::Clamp<double>(Alpha, 0.0, 1.0));
				}
			}
		}
		else if (auto* Offset = Op.SettingsToApply.GetMutablePtr<FIKRetargetOffsetGoalsOpSettings>())
		{
			for (FIKRetargetOffsetGoalsChainSettings& Chain : Offset->Chains)
			{
				float Alpha = 0.0f;
				if (const FName* Curve = ChainCurveMap.Find(Chain.TargetChainName);
					Curve && AnimInstance->GetCurveValue(*Curve, Alpha))
				{
					// 靠近源骨链对应的 IK 目标位置时，逐渐撤去同一条链的本地平移微调。
					Chain.LocalTranslationOffset *= 1.0 - FMath::Clamp<double>(Alpha, 0.0, 1.0);
				}
			}
		}
	}
	return Profile;
}
