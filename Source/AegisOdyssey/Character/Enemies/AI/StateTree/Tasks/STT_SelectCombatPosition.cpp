#include "STT_SelectCombatPosition.h"

#include "AegisOdyssey/AbilitySystem/Abilities/Attack/Combat/AOMeleeWeaponTrace.h"
#include "AegisOdyssey/AOLogChannels.h"
#include "AegisOdyssey/Character/Enemies/AI/Decision/AOAIDecisionComponent.h"
#include "GameFramework/Pawn.h"
#include "NavFilters/NavigationQueryFilter.h"
#include "NavigationData.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "StateTreeExecutionContext.h"
#include "STT_MoveToLocation.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(STT_SelectCombatPosition)

// 锁定对手和位置。贴身先让出空间；接近和横移时权衡绕向侧面的收益与路长。
// 投影可能移动落点，因此再核对距离。寻路从角色当前位置出发，每段都要避开对手内圈。
// 有合适路径才写入结果，无路时由行为树收尾，避免沿用上次位置。
EStateTreeRunStatus FSTT_SelectCombatPosition::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	const AAIController* Controller = FAOStateTreeNavigationMove::ResolveController(Context);
	const APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	const AActor* Target = Data.TargetActor;
	FVector* Result = Data.Result.GetMutablePtr<FVector>(Context);
	if (!IsValid(Pawn) || !IsValid(Target) || !Result)
	{
		return EStateTreeRunStatus::Failed;
	}
	*Result = FAISystem::InvalidLocation;
	UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(Pawn->GetWorld());
	const ANavigationData* NavData = Nav ? Nav->GetNavDataForProps(Pawn->GetNavAgentPropertiesRef(), Pawn->GetNavAgentLocation()) : nullptr;
	if (!NavData)
	{
		return EStateTreeRunStatus::Failed;
	}

	const FVector Start = Pawn->GetNavAgentLocation();
	const FVector Opponent = Target->GetActorLocation();
	const FVector FlatOpponent(Opponent.X, Opponent.Y, Start.Z);
	const double CurrentDistance = FVector::Dist2D(Start, Opponent);
	const double CollisionClearance = Pawn->GetSimpleCollisionRadius() + Target->GetSimpleCollisionRadius();
	const FVector2D Band = FAOMeleeWeaponTrace::GetAttackDistanceBand(*Pawn, *Target);
	const double HeightSquared = FMath::Square(Pawn->GetActorLocation().Z - Opponent.Z);
	// 出手区间是三维中心距离。当前楼层过高或过低时，仅按可走的地面留出空间。
	const bool bBandUsable = FMath::Square(Band.Y) > HeightSquared && Band.Y > 0.0;
	const double PlanarMin = bBandUsable ? FMath::Sqrt(FMath::Max(0.0, FMath::Square(Band.X) - HeightSquared)) : CollisionClearance;
	const double PlanarMax = bBandUsable ? FMath::Sqrt(FMath::Square(Band.Y) - HeightSquared) : 0.0;
	const bool bHasSpacingBand = PlanarMax > FMath::Max(PlanarMin, CollisionClearance);
	const double Inner = bHasSpacingBand ? FMath::Max(PlanarMin, CollisionClearance) : CollisionClearance;
	const double Desired = bHasSpacingBand ? (Inner + PlanarMax) * 0.5 : CollisionClearance + Data.UnarmedClearance;
	const double StepMin = FMath::Max(0.0, Data.MinStepDistance);
	const double StandMin = bHasSpacingBand ? Inner : FMath::Max(Inner, Desired - StepMin);
	const double StandMax = bHasSpacingBand ? PlanarMax : Desired + StepMin;
	const bool bInsideBand = CurrentDistance >= StandMin && CurrentDistance <= StandMax;
	FVector Away = (Start - FlatOpponent).GetSafeNormal2D();
	if (Away.IsNearlyZero())
	{
		Away = -Pawn->GetActorForwardVector().GetSafeNormal2D();
	}

	// 两侧同分时打散先后顺序。侧面收益由对手朝向决定，退离贴身碰撞时优先径向路径。
	const double Side = FMath::RandBool() ? 1.0 : -1.0;
	const double Angles[] = {0.0, Side * 30.0, -Side * 30.0, Side * 60.0, -Side * 60.0};
	// 一厘米容差吸收投影误差。已经贴近时，路径从当前位置退出即可。
	const double ProtectedRadiusSquared = FMath::Square(FMath::Max(0.0, FMath::Min(CurrentDistance, Inner) - 1.0));
	const FSharedConstNavQueryFilter Filter = UNavigationQueryFilter::GetQueryFilter(*NavData, Controller, Controller->GetDefaultNavigationFilterClass());
	double BestCost = TNumericLimits<double>::Max();
	double BestPathLength = 0.0;
	bool bChoseClearanceStep = false;
	const FVector Facing = Target->GetActorForwardVector().GetSafeNormal2D();
	const UAOAIDecisionComponent* Decision = UAOAIDecisionComponent::FindAIDecisionComponent(Pawn);
	const auto* Facts = Decision ? &Decision->GetCombatFacts() : nullptr;
	const bool bCanKeepRange = Facts && Facts->CurrentTarget == Target && !Facts->WeaponThreat.ClearStepOffset.IsNearlyZero();
	const bool bEvade = Facts && Facts->CurrentTarget == Target && Facts->WeaponThreat.ContactSeconds >= 0.0f
		&& !Facts->WeaponThreat.SeparationDirection.IsNearlyZero();
	// 在预计碰身的一侧腾出短步空间。这一候选允许暂时走出起手距离，但仍需完整可达的路径。
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Angles) + (bEvade ? 1 : 0); ++Index)
	{
		const bool bStepClear = Index == UE_ARRAY_COUNT(Angles);
		const double Angle = bStepClear ? 0.0 : Angles[Index];
		if (!bStepClear && Angle == 0.0 && bInsideBand)
		{
			continue;
		}
		const FVector Candidate = bStepClear ? Start + (bCanKeepRange ? Facts->WeaponThreat.ClearStepOffset
			: Facts->WeaponThreat.SeparationDirection * FMath::Max(2.0 * StepMin, CollisionClearance))
			: FlatOpponent + Away.RotateAngleAxis(Angle, FVector::UpVector) * Desired;
		FNavLocation Projected;
		if (!Nav->ProjectPointToNavigation(Candidate, Projected, INVALID_NAVEXTENT, NavData))
		{
			continue;
		}
		const double EndDistance = FVector::Dist2D(Projected.Location, Opponent);
		// 投影后的微小位移交给下一次选点，避免 Move 节点一激活就报告到达。
		if (FVector::DistSquared2D(Start, Projected.Location) < FMath::Square(StepMin)
			|| EndDistance < Inner || (!bStepClear && bHasSpacingBand && EndDistance > PlanarMax)
			|| (!bHasSpacingBand && CurrentDistance > Desired && EndDistance >= CurrentDistance))
		{
			continue;
		}
		FPathFindingQuery Query(Controller, *NavData, Start, Projected.Location, Filter);
		Query.SetAllowPartialPaths(false);
		const FPathFindingResult Path = Nav->FindPathSync(Query);
		if (!Path.IsSuccessful() || !Path.Path.IsValid() || Path.Path->IsPartial())
		{
			continue;
		}
		FVector Previous = Start;
		bool bCrowdsOpponent = false;
		for (const FNavPathPoint& Point : Path.Path->GetPathPoints())
		{
			const FVector FlatPoint(Point.Location.X, Point.Location.Y, Start.Z);
			const FVector Closest = FMath::ClosestPointOnSegment(FlatOpponent, Previous, FlatPoint);
			if (FVector::DistSquared2D(Closest, FlatOpponent) < ProtectedRadiusSquared)
			{
				bCrowdsOpponent = true;
				break;
			}
			Previous = FlatPoint;
		}
		// 从正面暴露的落点绕向侧面值得多走一些路；到了侧面以后，继续绕背没有额外收益。
		const double Exposure = FMath::Max(0.0, FVector::DotProduct((Projected.Location - FlatOpponent).GetSafeNormal2D(), Facing));
		const double Length = Path.Path->GetLength();
		const double TowardThreat = bEvade ? 1.0 - FVector::DotProduct((Projected.Location - Start).GetSafeNormal2D(),
			Facts->WeaponThreat.SeparationDirection) : 0.0;
		const double Cost = Length + Desired * (Data.FrontExposureCost * Exposure + TowardThreat);
		// 评分已依赖这一短步避开来势，行为应执行同一落点。投影偏离或路径绕行时仍按普通候选重新比较。
		const bool bVerifiedStep = bCanKeepRange && bStepClear && FVector::DistSquared2D(Projected.Location, Candidate) <= 1.0
			&& Length <= Facts->WeaponThreat.ClearStepOffset.Size() + 1.0;
		if (!bCrowdsOpponent && (bVerifiedStep || Cost < BestCost))
		{
			*Result = Projected.Location;
			BestCost = Cost;
			BestPathLength = Length;
			bChoseClearanceStep = bStepClear;
			if (!bEvade && Angle == 0.0 && CurrentDistance < StandMin)
			{
				break;
			}
		}
	}

	UE_LOG(LogAegisOdyssey, Log, TEXT("Combat position: %s start=%.1f goal=%.1f band=[%.1f,%.1f] path=%.1f threatStep=%d keepRange=%d"),
		*GetNameSafe(Pawn), CurrentDistance, FAISystem::IsValidLocation(*Result) ? FVector::Dist2D(*Result, Opponent) : -1.0,
		Inner, PlanarMax, FAISystem::IsValidLocation(*Result) ? BestPathLength : -1.0, bChoseClearanceStep, bChoseClearanceStep && bCanKeepRange);
	return FAISystem::IsValidLocation(*Result) ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Failed;
}
