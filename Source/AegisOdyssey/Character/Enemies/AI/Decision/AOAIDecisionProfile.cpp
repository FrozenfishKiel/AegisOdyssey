// Fill out your copyright notice in the Description page of Project Settings.

#include "AOAIDecisionProfile.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AOAIDecisionProfile)

namespace
{
// 取整资产自己保存的分值关键点。共用的外部曲线由运行评估器在取样时结算成整数。
void NormalizePointCurve(FAOAIDecisionResponseCurveFactor& Factor)
{
	FRichCurve& Curve = Factor.ResponseCurve.EditorCurveData;
	bool bChanged = false;
	for (auto Key = Curve.GetKeyHandleIterator(); Key; ++Key)
	{
		const float Value = Curve.GetKeyValue(*Key);
		const float Points = static_cast<float>(AOAIDecision::RoundPoints(Value));
		if (Value != Points)
		{
			Curve.SetKeyValue(*Key, Points, false);
			bChanged = true;
		}
	}
	if (bChanged)
	{
		Curve.AutoSetTangents();
	}
}
}

// 等反序列化完成后再处理旧曲线，沿用其关键点时间、插值类型和外部资源引用。
void UAOAIDecisionProfile::PostLoad()
{
	Super::PostLoad();
	NormalizePointCurves();
}

#if WITH_EDITOR
// 先收敛本次编辑的分值，再发出标准的属性变更通知。
void UAOAIDecisionProfile::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	NormalizePointCurves();
	Super::PostEditChangeProperty(PropertyChangedEvent);
}
#endif

// 枚举两类意图的计分曲线。属性区间的可选曲线描述接近度倍率，乘权重后才变成分数。
void UAOAIDecisionProfile::NormalizePointCurves()
{
	for (FAOAIDecisionIntentDefinition& Intent : IntentDefinitions)
	{
		NormalizePointCurve(Intent.DistanceFactor);
		NormalizePointCurve(Intent.RecentDamageFactor);
	}
	for (FAOAIInventoryDesireDefinition& Intent : InventoryDesireDefinitions)
	{
		NormalizePointCurve(Intent.HealthRatioFactor);
		NormalizePointCurve(Intent.StaminaRatioFactor);
		NormalizePointCurve(Intent.DistanceFactor);
		NormalizePointCurve(Intent.RecentDamageFactor);
	}
}
