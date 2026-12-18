#include "STE_UpdateCombatDecision.h"

#include "AegisOdyssey/AbilitySystem/Abilities/Attack/Combat/AOMeleeWeaponTrace.h"

#include "AbilitySystemComponent.h"
#include "AegisOdyssey/AbilitySystem/Attributes/Combat/AOCombatAttributeSet.h"
#include "AegisOdyssey/Character/AOCharacterCombatManagerComponent.h"
#include "AegisOdyssey/AOGameplayTags.h"
#include "AegisOdyssey/AOStateTags.h"
#include "AegisOdyssey/AbilitySystem/Abilities/Attack/Locomotion/GA_NavigationMove.h"
#include "AegisOdyssey/Character/Enemies/AI/Decision/AOAIDecisionComponent.h"
#include "AegisOdyssey/Equipment/AOWeaponManagerComponent.h"
#include "AegisOdyssey/SkillSystem/Components/AOSkillComponent.h"
#include "AegisOdyssey/SkillSystem/Core/AOSkillDefinition.h"
#include "AegisOdyssey/SkillSystem/Core/AOSkillInstance.h"
#include "AegisOdyssey/StateTree/AI/Enemies/AOAILogicStateTreeComponentBase.h"
#include "AIController.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISense_Sight.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "StateTreeExecutionContext.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(STE_UpdateCombatDecision)

namespace
{
void ResetDecisionOutputs(FUpdateCombatDecisionInstanceData& InstanceData)
{
	InstanceData.SelectedIntentTag = FGameplayTag();
	InstanceData.SelectedIntentDesire = 0;
	InstanceData.SelectedIntentScore = 0;
	InstanceData.ResolvedObservedIntentTag = FGameplayTag();
	InstanceData.ObservedIntentDesire = 0;
	InstanceData.ObservedIntentScore = 0;
	InstanceData.bHasObservedIntentMetrics = false;
	InstanceData.LastExecutedIntentTag = FGameplayTag();
	InstanceData.RepeatedIntentCount = 0;
	InstanceData.TacticalState = FAOAIDecisionTacticalState();
}

APawn* ResolveCombatDecisionOwnerPawn(const FStateTreeExecutionContext& Context)
{
	if (AActor* OwnerActor = Cast<AActor>(Context.GetOwner()))
	{
		if (APawn* OwnerPawn = Cast<APawn>(OwnerActor))
		{
			return OwnerPawn;
		}

		if (AController* OwnerController = Cast<AController>(OwnerActor))
		{
			return OwnerController->GetPawn();
		}
	}

	return nullptr;
}

bool DoesCombatDecisionCurrentIntentMatchAnyTag(const FGameplayTag& CurrentIntentTag, const FGameplayTagContainer& IntentTags)
{
	return CurrentIntentTag.IsValid() && !IntentTags.IsEmpty() && IntentTags.HasTag(CurrentIntentTag);
}

bool ShouldOpenAdditiveInventoryWindow(const FGameplayTag& CurrentIntentTag)
{
	if (!CurrentIntentTag.IsValid())
	{
		return true;
	}

	if (CurrentIntentTag.MatchesTag(AOGameplayTags::AI_Intent_Strafe))
	{
		return true;
	}

	if (CurrentIntentTag.MatchesTag(AOGameplayTags::AI_Intent_Attack)
		|| CurrentIntentTag.MatchesTag(AOGameplayTags::AI_Intent_Roll))
	{
		return false;
	}

	return false;
}

// 从基础欲望出发，累加交手、节奏、距离、受伤、属性和目标标签的整数贡献。
// 跳过未配置的标签，最后限制整数范围，保留负分供行为和调试读取。
int32 ComputeIntentDesire(
	const UAOAIDecisionComponent& DecisionComponent,
	const FAOAIDecisionCombatFacts& CombatFacts,
	const FAOAIDecisionIntentDefinition& Definition,
	const float TimeSinceLastExecution,
	const float DistanceRatio,
	const float CurrentWorldTimeSeconds,
	const int32 HitExchangeDesire,
	const float DirectLossRatio)
{
	const float SafeCadenceSeconds = FMath::Max(KINDA_SMALL_NUMBER, Definition.CadenceSeconds);
	const float CadenceAlpha = FMath::Clamp(TimeSinceLastExecution / SafeCadenceSeconds, 0.0f, 1.0f);
	// 库存和其他意图仍可关心所有掉血；闪避只读取本轮独立结算的命中损失。
	const float RecentDamageRatio = Definition.IntentTag == AOGameplayTags::AI_Intent_Roll ? DirectLossRatio
		: DecisionComponent.GetRecentDamageRatio(CurrentWorldTimeSeconds, Definition.RecentDamageWindowSeconds);

	int64 Desire = Definition.BaseDesire;
	Desire += HitExchangeDesire;
	Desire += AOAIDecision::RoundPoints(static_cast<double>(CadenceAlpha) * Definition.CadenceWeight);
	Desire += AOAIDecision::EvaluateResponsePoints(Definition.DistanceFactor, DistanceRatio);
	Desire += AOAIDecision::EvaluateResponsePoints(Definition.RecentDamageFactor, RecentDamageRatio);

	for (const FAOAIDecisionAttributeIntervalFactor& AttributeFactor : Definition.AttributeIntervalFactors)
	{
		Desire += AOAIDecision::EvaluateAttributePoints(DecisionComponent, AttributeFactor);
	}

	for (const FAOAIDecisionTagScoreFactor& TagFactor : Definition.TargetStateTagFactors)
	{
		if (!TagFactor.Tag.IsValid())
		{
			continue;
		}

		if (DecisionComponent.HasMatchingTag(CombatFacts.CurrentTarget, TagFactor.Tag, TagFactor.bExactMatch))
		{
			Desire += TagFactor.ScoreDelta;
		}
	}

	return static_cast<int32>(FMath::Clamp<int64>(Desire, MIN_int32, MAX_int32));
}

// 先读取真实冷却。若配置了尝试衰减，再按同一技能实例和结果时刻统计影响，最后各自取整扣分。
// 冷却只改变技能得分，行为实际发动时仍由 GAS 重新检查。
int32 ComputeSkillIntentScore(const UAOAIDecisionComponent& DecisionComponent, const UAOSkillComponent& Skills,
	const UAOSkillInstance& Skill, const FAOAIDecisionIntentDefinition& Definition, int32 Desire, float Now)
{
	float Remaining = 0.0f;
	float Duration = 0.0f;
	const bool bHasCooldown = Skills.GetSkillInstanceCooldownState(&Skill, Remaining, Duration);
	const float CooldownRatio = bHasCooldown && Duration > 0.0f ? FMath::Clamp(Remaining / Duration, 0.0f, 1.0f) : 0.0f;

	float RecentAttempts = 0.0f;
	const float Window = DecisionComponent.GetSkillAttemptScoreWindowSeconds();
	if (Window > 0.0f)
	{
		for (const FAOAISkillAttempt& Attempt : DecisionComponent.GetRecentSkillAttempts())
		{
			if (Attempt.SkillInstance.Get() == &Skill)
			{
				const float Age = Now - Attempt.WorldTimeSeconds;
				RecentAttempts += FMath::Clamp(1.0f - Age / Window, 0.0f, 1.0f);
			}
		}
	}

	const int32 CooldownPoints = AOAIDecision::RoundPoints(static_cast<double>(CooldownRatio) * Definition.SkillCooldownPenalty);
	const int32 RepeatPoints = AOAIDecision::RoundPoints(static_cast<double>(RecentAttempts) * Definition.RepeatPenalty);
	return static_cast<int32>(FMath::Clamp<int64>(static_cast<int64>(Desire) - CooldownPoints - RepeatPoints, 0, MAX_int32));
}

// 让正常选优和兜底使用相同的候选资格。
bool CanEvaluateIntent(const FAOAIDecisionCombatFacts& CombatFacts, const FAOAIDecisionIntentDefinition& Definition, bool bImmediateThreat, bool bCanParry)
{
	if (Definition.IntentTag == AOGameplayTags::AI_Intent_Parry && !bCanParry)
	{
		return false;
	}
	const bool bHasThreat = Definition.IntentTag == AOGameplayTags::AI_Intent_Block
		? CombatFacts.GuardValue > 0.0f
		: bImmediateThreat || (Definition.IntentTag == AOGameplayTags::AI_Intent_Roll && CombatFacts.EscapeAttacker);
	if (Definition.bRequireImmediateMeleeThreat && !bHasThreat)
	{
		return false;
	}
	if (Definition.bRequireTarget && !CombatFacts.bHasTarget)
	{
		return false;
	}

	// 普通攻击输入对应武器连招。装配技能仍由各自的条件和冷却决定。
	return CombatFacts.bHasEquippedWeapon || Definition.SkillTag.IsValid() || !Definition.IntentTag.MatchesTag(AOGameplayTags::AI_Intent_Attack);
}

// 普通行动在无正分时可走现有兜底权重。技能需要有一个已评估的装配实例才能提交。
FGameplayTag ResolveFallbackIntentTag(
	const FAOAIDecisionCombatFacts& CombatFacts,
	const TArray<FAOAIDecisionIntentDefinition>& IntentDefinitions, bool bImmediateThreat, bool bCanParry)
{
	int32 BestFallbackWeight = -1;
	FGameplayTag FallbackIntentTag;

	for (const FAOAIDecisionIntentDefinition& Definition : IntentDefinitions)
	{
		if (Definition.bRequireImmediateMeleeThreat || Definition.SkillTag.IsValid() || !Definition.IntentTag.IsValid() || !CanEvaluateIntent(CombatFacts, Definition, bImmediateThreat, bCanParry))
		{
			continue;
		}

		if (Definition.FallbackSelectionWeight > BestFallbackWeight)
		{
			BestFallbackWeight = Definition.FallbackSelectionWeight;
			FallbackIntentTag = Definition.IntentTag;
		}
	}

	return FallbackIntentTag;
}

// 汇总供库存行为参考的武器、目标与主行动状态。
FAOAIDecisionTacticalState BuildTacticalState(
	const FAOAIDecisionCombatFacts& CombatFacts,
	const FGameplayTag& SelectedIntentTag)
{
	FAOAIDecisionTacticalState TacticalState;
	TacticalState.CurrentMainIntentTag = SelectedIntentTag;

	if (CombatFacts.bHasTarget)
	{
		TacticalState.TacticalTags.AddTag(AOGameplayTags::AI_Tactical_HasTarget);
	}
	else
	{
		TacticalState.TacticalTags.AddTag(AOGameplayTags::AI_Tactical_NoTarget);
	}

	if (CombatFacts.bIsInAttackRange)
	{
		TacticalState.TacticalTags.AddTag(AOGameplayTags::AI_Tactical_Target_InRange);
	}
	else
	{
		TacticalState.TacticalTags.AddTag(AOGameplayTags::AI_Tactical_Target_OutOfRange);
	}

	if (CombatFacts.bTargetInPreparation)
	{
		TacticalState.TacticalTags.AddTag(AOGameplayTags::AI_Tactical_Target_Preparation);
	}

	if (CombatFacts.bTargetInCombatWindow)
	{
		TacticalState.TacticalTags.AddTag(AOGameplayTags::AI_Tactical_Target_CombatWindow);
	}

	if (CombatFacts.bTargetCombating)
	{
		TacticalState.TacticalTags.AddTag(AOGameplayTags::AI_Tactical_Target_Combating);
	}

	if (CombatFacts.bTargetInRecovery)
	{
		TacticalState.TacticalTags.AddTag(AOGameplayTags::AI_Tactical_Target_Recovery);
	}

	// 贴得太近时应换位置，当前武器仍然适用。没有武器或超过实际外沿时保留换武器信号。
	if (CombatFacts.bHasEquippedWeapon && (!CombatFacts.bHasTarget
		|| (CombatFacts.SelfAIAttackRange > 0.0f && CombatFacts.TargetDistance <= CombatFacts.SelfAIAttackRange)))
	{
		TacticalState.TacticalTags.AddTag(AOGameplayTags::AI_Tactical_Self_WeaponFitsCombatDistance);
	}
	else if (CombatFacts.bHasTarget)
	{
		TacticalState.TacticalTags.AddTag(AOGameplayTags::AI_Tactical_Self_NeedWeaponSwap);
	}

	TacticalState.bHasAdditiveInventoryWindow = ShouldOpenAdditiveInventoryWindow(SelectedIntentTag);
	if (TacticalState.bHasAdditiveInventoryWindow)
	{
		TacticalState.TacticalTags.AddTag(AOGameplayTags::AI_Tactical_Inventory_AdditiveWindow);
	}

	return TacticalState;
}
}

// 收集战斗和技能事实，为各候选打分后在可提交的候选中选优。只有武器普攻读取交手反馈。
// 已开始的短步按真实剩余时间获得配置加分；可见近身威胁或反击机会出现时撤掉这项收益。
// 短期记忆继续参与比较，胜出结果仍沿原提交路径交给行为，评分不阻止任何更优反应接管。
void FSTE_UpdateCombatDecision::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	FInstanceDataType& InstanceData = Context.GetInstanceData(*this);
	APawn* OwnerPawn = ResolveCombatDecisionOwnerPawn(Context);
	UAOAIDecisionComponent* DecisionComponent = OwnerPawn ? UAOAIDecisionComponent::FindAIDecisionComponent(OwnerPawn) : nullptr;

	if (DecisionComponent == nullptr)
	{
		ResetDecisionOutputs(InstanceData);
		return;
	}

	DecisionComponent->EnsureDecisionDefinitionsInitialized();
	DecisionComponent->RefreshObservationContext();

	const float CurrentWorldTimeSeconds = OwnerPawn && OwnerPawn->GetWorld() ? OwnerPawn->GetWorld()->GetTimeSeconds() : -1.0f;

	FAOAIDecisionCombatFacts CombatFacts;
	CombatFacts.CurrentTarget = InstanceData.CurrentTarget;
	CombatFacts.bHasTarget = InstanceData.bHasTarget && InstanceData.CurrentTarget != nullptr;
	CombatFacts.TargetDistance = CombatFacts.bHasTarget ? FMath::Max(0.0f, InstanceData.DistanceToTarget) : 0.0f;
	CombatFacts.bIsInAttackRange = CombatFacts.bHasTarget && InstanceData.bIsInAttackRange;
	CombatFacts.bHasEquippedWeapon = UAOWeaponManagerComponent::FindEquippedWeapon(OwnerPawn) != nullptr;
	if (CombatFacts.bHasTarget)
	{
		// 两个方向都从同一套间距规则读取。外沿只用于距离比例和威胁，起手条件保留感知评估得到的完整区间。
		CombatFacts.SelfAIAttackRange = FAOMeleeWeaponTrace::GetAttackDistanceBand(*OwnerPawn, *InstanceData.CurrentTarget).Y;
		CombatFacts.TargetAIAttackRange = FAOMeleeWeaponTrace::GetAttackDistanceBand(*InstanceData.CurrentTarget, *OwnerPawn).Y;
	}
	CombatFacts.RecentDamageRatio = DecisionComponent->GetRecentDamageRatio(CurrentWorldTimeSeconds, 0.0f);
	CombatFacts.bTargetInPreparation = DecisionComponent->HasMatchingTag(InstanceData.CurrentTarget, AOStateTags::State_Combat_Preparation, false);
	CombatFacts.bTargetInCombatWindow = DecisionComponent->HasMatchingTag(InstanceData.CurrentTarget, AOStateTags::State_Combat_CombatWindow, false);
	CombatFacts.bTargetCombating = DecisionComponent->HasMatchingTag(InstanceData.CurrentTarget, AOStateTags::State_Combat_Combating, false);
	CombatFacts.bTargetInRecovery = DecisionComponent->HasMatchingTag(InstanceData.CurrentTarget, AOStateTags::State_Combat_Recovery, false);

	// 当前朝向影响绕侧收益；防御读取环境层的来势估计，互不代替。
	AActor* Opponent = CombatFacts.CurrentTarget;
	const double FacingSelf = CombatFacts.bHasTarget ? FVector::DotProduct(Opponent->GetActorForwardVector().GetSafeNormal2D(),
		(OwnerPawn->GetActorLocation() - Opponent->GetActorLocation()).GetSafeNormal2D()) : 0.0;
	CombatFacts.WeaponThreat = CombatFacts.bHasTarget ? InstanceData.WeaponThreat : FAOObservedMeleeThreat();
	int32 ReceivedHits;
	float ImpactLossRatio;
	CombatFacts.EscapeAttacker = DecisionComponent->GetEscapePressure(CurrentWorldTimeSeconds, CombatFacts.EscapeOrigin, ReceivedHits, ImpactLossRatio);
	const auto* Controller = Cast<AAIController>(OwnerPawn->GetController());
	const auto* Perception = Controller ? Controller->GetAIPerceptionComponent() : nullptr;
	const bool bSeesAttacker = CombatFacts.EscapeAttacker && Perception && Perception->HasActiveStimulus(
		*CombatFacts.EscapeAttacker, UAISense::GetSenseID<UAISense_Sight>());
	const bool bOnlyImpactBearing = CombatFacts.EscapeAttacker && CombatFacts.EscapeAttacker == Opponent && !bSeesAttacker;
	const bool bCanPressRoll = DecisionComponent->CanPressRoll(CurrentWorldTimeSeconds);
	const bool bImmediateThreat = CombatFacts.WeaponThreat.ContactSeconds >= 0.0f;
	const auto* LastParry = DecisionComponent->GetIntentRuntimeStates().Find(AOGameplayTags::AI_Intent_Parry);
	const bool bHoldingGuard = DecisionComponent->HasMatchingTag(OwnerPawn, AOStateTags::Defense_GuardOnly, true);
	const bool bCanStartDefense = (bImmediateThreat || CombatFacts.WeaponThreat.Pressure > 0.0f) && DecisionComponent->CanStartDefense();
	const auto* Manager = OwnerPawn->FindComponentByClass<UAOCharacterCombatManagerComponent>();
	const double ToOpponent = Opponent ? FVector::DotProduct(OwnerPawn->GetActorForwardVector().GetSafeNormal2D(),
		(Opponent->GetActorLocation() - OwnerPawn->GetActorLocation()).GetSafeNormal2D()) : -1.0;
	const auto WithinAngle = [ToOpponent](float Degrees) { return ToOpponent >= FMath::Cos(FMath::DegreesToRadians(FMath::Clamp(Degrees, 0.0f, 180.0f))); };
	const bool bCanFaceParry = CombatFacts.bHasTarget && CombatFacts.bHasEquippedWeapon && Manager
		&& WithinAngle(Manager->GetDefenseConfig().ParryHalfAngleDegrees);
	const float ParryReadiness = bCanFaceParry ? FMath::Max(CombatFacts.WeaponThreat.bInGuardReach ? 0.5f * CombatFacts.WeaponThreat.Windup : 0.0f,
		CombatFacts.WeaponThreat.TimingConfidence) : 0.0f;
	const bool bCanParry = bCanStartDefense && bCanFaceParry && CombatFacts.WeaponThreat.TimingConfidence > 0.0f
		&& CombatFacts.WeaponThreat.TimingConfidence >= InstanceData.MinimumParryConfidence
		&& CombatFacts.WeaponThreat.ContactSeconds > 0.0f && CombatFacts.WeaponThreat.ContactSeconds <= InstanceData.ParryLeadSeconds
		&& (!LastParry || LastParry->LastExecutedTime < CombatFacts.WeaponThreat.MotionStartTime);

	// 真实接触只在仍持挡、同一对手仍能打到时延续。防御预算按本角色配置的动作体力与架势开销估算。
	if (Manager && CombatFacts.bHasTarget && (CombatFacts.WeaponThreat.Pressure > 0.0f || bHoldingGuard) && WithinAngle(Manager->GetDefenseConfig().BlockHalfAngleDegrees))
	{
		const auto& Costs = Manager->GetDefenseConfig();
		const float Vigor = DecisionComponent->GetAttributeValue(UAOCombatAttributeSet::GetVigorAttribute());
		const float Stamina = DecisionComponent->GetAttributeValue(UAOCombatAttributeSet::GetStaminaAttribute());
		const float GuardCost = bHoldingGuard ? Costs.FullBlockVigorCost : Costs.PartialBlockVigorCost;
		const float VigorReserve = GuardCost > 0.0f ? FMath::Clamp(Vigor / (2.0f * GuardCost), 0.0f, 1.0f) : 1.0f;
		const float StaminaReserve = Costs.BlockStaminaDamage > 0.0f ? FMath::Clamp(Stamina / (2.0f * Costs.BlockStaminaDamage), 0.0f, 1.0f) : 1.0f;
		const bool bExpectFollowup = bHoldingGuard && CombatFacts.WeaponThreat.bInGuardReach
			&& DecisionComponent->GetGuardContactAge(Opponent, CurrentWorldTimeSeconds) < InstanceData.GuardFollowupSeconds;
		// 只有姿势或逼近时仍愿意提防，但这种模糊证据不足以频繁压过位移；已经挡实或预测到接触时保留全额收益。
		const float Pressure = bExpectFollowup ? 1.0f : (bImmediateThreat ? CombatFacts.WeaponThreat.Pressure : FMath::Square(CombatFacts.WeaponThreat.Pressure));
		// 能站在自己的出手距离内就有守位收益；时机越明确，尚未举挡的角色越有理由考虑主动弹反。
		const float PositionValue = CombatFacts.bIsInAttackRange || bHoldingGuard ? 1.0f : 0.8f;
		const float TimingCost = bCanParry ? 0.5f * CombatFacts.WeaponThreat.TimingConfidence : 0.0f;
		CombatFacts.GuardValue = Pressure * FMath::Min(VigorReserve, StaminaReserve) * PositionValue * (1.0f - TimingCost);
	}
	if (bImmediateThreat != (DecisionComponent->GetCombatFacts().WeaponThreat.ContactSeconds >= 0.0f))
	{
		UE_LOG(LogStateTree, Verbose, TEXT("[WeaponObservation] %s target=%s contact=%.3f"), *OwnerPawn->GetName(),
			*GetNameSafe(Opponent), CombatFacts.WeaponThreat.ContactSeconds);
	}
	TMap<FGameplayTag, FAOAIDecisionIntentRuntimeState> IntentRuntimeStates = DecisionComponent->GetIntentRuntimeStates();

	const float DistanceRatio = CombatFacts.SelfAIAttackRange > 0.0f ? CombatFacts.TargetDistance / CombatFacts.SelfAIAttackRange : 1.0f;
	int32 BestScore = -1;
	int32 BestFallbackWeight = -1;
	FGameplayTag BestIntentTag;
	UAOSkillInstance* BestSkill = nullptr;
	const FAOAIDecisionIntentDefinition* BestSkillDefinition = nullptr;
	const UAOSkillComponent* Skills = UAOSkillComponent::FindSkillComponent(OwnerPawn);
	const UAOAILogicStateTreeComponentBase* Behavior = OwnerPawn->FindComponentByClass<UAOAILogicStateTreeComponentBase>();

	const auto ConsiderCandidate = [&](const FAOAIDecisionIntentDefinition& Definition, int32 Score, UAOSkillInstance* Skill)
	{
		if (Score > BestScore || (Score == BestScore && Definition.FallbackSelectionWeight > BestFallbackWeight))
		{
			BestScore = Score;
			BestFallbackWeight = Definition.FallbackSelectionWeight;
			BestIntentTag = Definition.IntentTag;
			BestSkill = Skill;
			BestSkillDefinition = Skill ? &Definition : nullptr;
		}
	};

	const TArray<FAOAIDecisionIntentDefinition>& IntentDefinitions = DecisionComponent->GetIntentDefinitions();
	for (const FAOAIDecisionIntentDefinition& Definition : IntentDefinitions)
	{
		if (!Definition.IntentTag.IsValid())
		{
			continue;
		}

		FAOAIDecisionIntentRuntimeState& RuntimeState = IntentRuntimeStates.FindOrAdd(Definition.IntentTag);
		RuntimeState.Desire = 0;
		RuntimeState.Score = 0;
		RuntimeState.HitExchangeDesire = 0;

		const bool bRoll = Definition.IntentTag == AOGameplayTags::AI_Intent_Roll;
		if ((bOnlyImpactBearing && !bRoll) || (bRoll && !bCanPressRoll))
		{
			continue;
		}
		const bool bObservedGuard = Definition.bRequireImmediateMeleeThreat && Definition.IntentTag == AOGameplayTags::AI_Intent_Block;
		const bool bObservedParry = Definition.IntentTag == AOGameplayTags::AI_Intent_Parry;
		const bool bCanAct = CanEvaluateIntent(CombatFacts, Definition, bImmediateThreat, bCanParry)
			&& (!bObservedGuard || bCanStartDefense || bHoldingGuard);
		// 自身收招或已经举挡时，仍能看见对手抬手。先保留防御欲望，可执行分和提交仍须通过当帧资格。
		if (!bCanAct && !(bObservedGuard && CombatFacts.GuardValue > 0.0f) && !(bObservedParry && ParryReadiness > 0.0f))
		{
			continue;
		}

		if (Definition.IntentTag == AOGameplayTags::AI_Intent_Attack && !Definition.SkillTag.IsValid())
		{
			RuntimeState.HitExchangeDesire = DecisionComponent->GetHitExchangeDesire(
				CombatFacts.CurrentTarget, CurrentWorldTimeSeconds, Definition);
		}

		const float TimeSinceLastExecution = (RuntimeState.LastExecutedTime < 0.0f || CurrentWorldTimeSeconds < 0.0f)
			? TNumericLimits<float>::Max()
			: FMath::Max(0.0f, CurrentWorldTimeSeconds - RuntimeState.LastExecutedTime);
		int32 Desire = ComputeIntentDesire(
			*DecisionComponent,
			CombatFacts,
			Definition,
			TimeSinceLastExecution,
			DistanceRatio,
			CurrentWorldTimeSeconds,
			RuntimeState.HitExchangeDesire, ImpactLossRatio);
		// 正面争取侧位，走到侧面后失去这项收益，普攻和其他意图可在同一轮比较中接管。
		Desire = static_cast<int32>(FMath::Clamp<int64>(static_cast<int64>(Desire)
			+ AOAIDecision::RoundPoints(FMath::Clamp(FacingSelf, 0.0, 1.0) * Definition.TargetFacingBonus), MIN_int32, MAX_int32));
		const bool bAttackOpening = CombatFacts.bIsInAttackRange && CombatFacts.bTargetInRecovery;
		if (Definition.MovementContinuationBonus > 0 && !bImmediateThreat && !bAttackOpening)
		{
			const int32 ContinuationPoints = AOAIDecision::RoundPoints(static_cast<double>(Definition.MovementContinuationBonus)
				* UGA_NavigationMove::GetRemainingStepFraction(OwnerPawn, Definition.IntentTag));
			Desire = static_cast<int32>(FMath::Clamp<int64>(static_cast<int64>(Desire) + ContinuationPoints, MIN_int32, MAX_int32));
		}
		// 按现场证据折算配置分。普通格挡允许为尚未打实的正面压力预备，弹反则必须挣到足够的时机把握。
		int32 TimedParryDesire = 0;
		if (bObservedGuard)
		{
			Desire = AOAIDecision::RoundPoints(Desire * CombatFacts.GuardValue);
		}
		else if (bObservedParry)
		{
			// 有抬手迹象时可以准备弹反；只有稳定的碰撞时刻能为实际出手加分，准备分不能进入行为队列。
			TimedParryDesire = AOAIDecision::RoundPoints(Desire * CombatFacts.WeaponThreat.TimingConfidence);
			Desire = AOAIDecision::RoundPoints(Desire * ParryReadiness);
		}
		if (Definition.IntentTag == AOGameplayTags::AI_Intent_Strafe && !CombatFacts.WeaponThreat.ClearStepOffset.IsNearlyZero())
		{
			Desire = static_cast<int32>(FMath::Min<int64>(MAX_int32, static_cast<int64>(Desire) + InstanceData.ClearStepBonus));
		}
		if (bRoll && CombatFacts.EscapeAttacker)
		{
			Desire = static_cast<int32>(FMath::Clamp<int64>(static_cast<int64>(Desire) + InstanceData.ImpactEscapeBonus, 0, MAX_int32));
		}
		RuntimeState.Desire = Desire;
		if (!bCanAct)
		{
			continue;
		}

		if (Definition.SkillTag.IsValid())
		{
			if (!Skills || !Behavior)
			{
				continue;
			}

			for (const FAOSkillSlotEntry& Slot : Skills->GetSkillSlots())
			{
				UAOSkillInstance* Skill = Slot.SkillInstance;
				const UAOSkillDefinition* SkillDefinition = Skill ? Skill->GetSkillDefinition() : nullptr;
				if (!SkillDefinition || !SkillDefinition->PrimarySkillTag.MatchesTagExact(Definition.SkillTag))
				{
					continue;
				}

				const int32 Score = ComputeSkillIntentScore(*DecisionComponent, *Skills, *Skill, Definition, Desire, CurrentWorldTimeSeconds);
				RuntimeState.Score = FMath::Max(RuntimeState.Score, Score);
				if (Behavior->CountSkillRequests(Definition.IntentTag, *Skill) < FMath::Max(1, Definition.MaxOutstandingSkillRequests))
				{
					ConsiderCandidate(Definition, Score, Skill);
				}
			}
			continue;
		}

		// 普通动作只按同类执行记忆扣分，持续走位也会按实际发生的动作写入记录。
		const FGameplayTag LastAction = DecisionComponent->GetLastExecutedIntentTag();
		const int32 SwitchPoints = LastAction.IsValid() && !LastAction.MatchesTagExact(Definition.IntentTag) ? Definition.SwitchBonus : 0;
		// 还在举着的普通格挡是同一次行动，持挡期间不按重新举挡扣分。
		const int32 RecentStarts = bHoldingGuard && Definition.IntentTag == AOGameplayTags::AI_Intent_Block
			? 0 : DecisionComponent->CountRecentActionExecutions(Definition.IntentTag);
		const int32 Score = AOAIDecision::ScoreAction(bObservedParry ? TimedParryDesire : Desire, RecentStarts,
			Definition.RepeatPenalty, SwitchPoints);
		RuntimeState.Score = Score;
		ConsiderCandidate(Definition, Score, nullptr);
	}

	if (BestIntentTag == AOGameplayTags::AI_Intent_Strafe && !CombatFacts.WeaponThreat.ClearStepOffset.IsNearlyZero()
		&& DecisionComponent->GetCombatFacts().WeaponThreat.ClearStepOffset.IsNearlyZero())
	{
		UE_LOG(LogStateTree, Verbose, TEXT("[DefenseSpacing] %s step=%.0f contact=%.3f score=%d"),
			*OwnerPawn->GetName(), CombatFacts.WeaponThreat.ClearStepOffset.Size(), CombatFacts.WeaponThreat.ContactSeconds, BestScore);
	}
	const bool bSubmittedSkill = BestSkill && BestSkillDefinition && DecisionComponent->TrySubmitSkillDecision(*BestSkillDefinition, *BestSkill);
	const FGameplayTag SelectedIntentTag = bSubmittedSkill || (!BestSkill && BestScore > 0)
		? BestIntentTag
		: (bOnlyImpactBearing ? FGameplayTag() : ResolveFallbackIntentTag(CombatFacts, IntentDefinitions, bImmediateThreat, bCanParry));
	if (CombatFacts.EscapeAttacker != DecisionComponent->GetCombatFacts().EscapeAttacker)
	{
		UE_LOG(LogStateTree, Log, TEXT("[ImpactPressure] %s attacker=%s hits=%d lost=%.3f seen=%d selected=%s"),
			*OwnerPawn->GetName(), *GetNameSafe(CombatFacts.EscapeAttacker), ReceivedHits, ImpactLossRatio, bSeesAttacker, *SelectedIntentTag.ToString());
	}
	const FAOAIDecisionTacticalState TacticalState = BuildTacticalState(CombatFacts, SelectedIntentTag);

	DecisionComponent->CacheCombatEvaluation(
		CurrentWorldTimeSeconds,
		CombatFacts,
		IntentRuntimeStates,
		SelectedIntentTag,
		TacticalState);

	InstanceData.SelectedIntentTag = SelectedIntentTag;
	if (const FAOAIDecisionIntentRuntimeState* SelectedRuntimeState = IntentRuntimeStates.Find(SelectedIntentTag))
	{
		InstanceData.SelectedIntentDesire = SelectedRuntimeState->Desire;
		InstanceData.SelectedIntentScore = SelectedRuntimeState->Score;
	}
	else
	{
		InstanceData.SelectedIntentDesire = 0;
		InstanceData.SelectedIntentScore = 0;
	}

	InstanceData.LastExecutedIntentTag = DecisionComponent->GetLastExecutedIntentTag();
	InstanceData.RepeatedIntentCount = DecisionComponent->GetRepeatedIntentCount();
	InstanceData.TacticalState = TacticalState;

	const FGameplayTag ObservedIntentTag = InstanceData.ObservedIntentTag.IsValid()
		? InstanceData.ObservedIntentTag
		: SelectedIntentTag;
	InstanceData.ResolvedObservedIntentTag = ObservedIntentTag;

	if (const FAOAIDecisionIntentRuntimeState* ObservedRuntimeState = IntentRuntimeStates.Find(ObservedIntentTag))
	{
		InstanceData.bHasObservedIntentMetrics = true;
		InstanceData.ObservedIntentDesire = ObservedRuntimeState->Desire;
		InstanceData.ObservedIntentScore = ObservedRuntimeState->Score;
	}
	else
	{
		InstanceData.bHasObservedIntentMetrics = false;
		InstanceData.ObservedIntentDesire = 0;
		InstanceData.ObservedIntentScore = 0;
	}
}
