#include "AOAIDecisionTypes.h"

#include "AOAIDecisionComponent.h"

namespace AOAIDecision
{
// 将可能来自曲线的无效输入记为零，再限制范围。负半分与正半分都向离零更远的整数取整。
int32 RoundPoints(double Value)
{
	if (FMath::IsNaN(Value))
	{
		return 0;
	}
	return static_cast<int32>(FMath::RoundHalfFromZero(
		FMath::Clamp(Value, static_cast<double>(MIN_int32), static_cast<double>(MAX_int32))));
}

// 缩放并裁剪观测输入，采样配置曲线，再将单项贡献换成整数。未配置曲线时沿用直接输入。
int32 EvaluateResponsePoints(const FAOAIDecisionResponseCurveFactor& Factor, float RawInput)
{
	if (!Factor.bEnabled || Factor.Weight == 0)
	{
		return 0;
	}

	float Input = RawInput * Factor.InputScale + Factor.InputBias;
	if (Factor.bClampInput)
	{
		const float MinInput = FMath::Min(Factor.InputClampRange.X, Factor.InputClampRange.Y);
		const float MaxInput = FMath::Max(Factor.InputClampRange.X, Factor.InputClampRange.Y);
		Input = FMath::Clamp(Input, MinInput, MaxInput);
	}

	const FRichCurve* Curve = Factor.ResponseCurve.GetRichCurveConst();
	const float Response = Curve && Curve->GetNumKeys() > 0 ? Curve->Eval(Input, 0.0f) : Input;
	return RoundPoints(static_cast<double>(Response) * Factor.Weight);
}

// 从角色属性得到区间内的接近度。曲线只塑造接近度，乘上配置的分值后才取整。
int32 EvaluateAttributePoints(const UAOAIDecisionComponent& Decision, const FAOAIDecisionAttributeIntervalFactor& Factor)
{
	if (!Factor.bEnabled || Factor.Weight == 0 || !Factor.NumeratorAttribute.IsValid())
	{
		return 0;
	}

	const float Numerator = Decision.GetAttributeValue(Factor.NumeratorAttribute);
	float Denominator = Factor.ManualDenominator;
	if (Factor.DenominatorAttribute.IsValid())
	{
		const float AttributeDenominator = Decision.GetAttributeValue(Factor.DenominatorAttribute);
		if (AttributeDenominator > KINDA_SMALL_NUMBER)
		{
			Denominator = AttributeDenominator;
		}
	}

	const float Normalized = Numerator / FMath::Max(KINDA_SMALL_NUMBER, Denominator);
	const float Min = FMath::Min(Factor.RangeMin, Factor.RangeMax);
	const float Max = FMath::Max(Factor.RangeMin, Factor.RangeMax);
	if (Normalized < Min || Normalized > Max)
	{
		return 0;
	}

	const float Alpha = FMath::IsNearlyEqual(Min, Max)
		? 1.0f : FMath::Clamp(FMath::GetRangePct(Min, Max, Normalized), 0.0f, 1.0f);
	const float Proximity = Factor.bHigherScoreNearMin ? 1.0f - Alpha : Alpha;
	const FRichCurve* Curve = Factor.ResponseCurve.GetRichCurveConst();
	const float Response = Curve && Curve->GetNumKeys() > 0 ? Curve->Eval(Proximity, Proximity) : Proximity;
	return RoundPoints(static_cast<double>(Response) * Factor.Weight);
}

// 按仍在短期记忆中的同类动作扣分，叠加本轮切换加分。宽整数保护乘法和加减法。
int32 ScoreAction(int32 Desire, int32 RecentActionCount, int32 RepeatPenalty, int32 SwitchPoints)
{
	const int64 Score = static_cast<int64>(Desire) - static_cast<int64>(RepeatPenalty) * RecentActionCount + SwitchPoints;
	return static_cast<int32>(FMath::Clamp<int64>(Score, 0, MAX_int32));
}
}
