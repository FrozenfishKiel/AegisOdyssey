#include "STT_CalculatePlanarDirection.h"

#include "AegisOdyssey/Character/Enemies/AI/Decision/AOAIDecisionComponent.h"
#include "AIController.h"
#include "NavigationSystem.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/Pawn.h"
#include "StateTreeExecutionContext.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(STT_CalculatePlanarDirection)

FSTT_CalculatePlanarDirection::FSTT_CalculatePlanarDirection()
{
	bShouldCallTick = false;
	bShouldCopyBoundPropertiesOnTick = false;
	bShouldCopyBoundPropertiesOnExitState = false;
}

// 从当前起点和目标点算方向。脱险时使用远离威胁的方向，有效时交给现有决策组件供共享动作读取。
EStateTreeRunStatus FSTT_CalculatePlanarDirection::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& InstanceData = Context.GetInstanceData(*this);
	InstanceData.CalculatedDirection = FVector::ZeroVector;
	InstanceData.CalculatedDistance = 0.0f;
	InstanceData.bHasValidDirection = false;

	AActor* SourceActor = nullptr;
	FVector StartLocation = InstanceData.SourceLocation;
	if (InstanceData.bUseSourceActorLocation)
	{
		SourceActor = ResolveSourceActor(Context, InstanceData);
		if (SourceActor == nullptr)
		{
			return EStateTreeRunStatus::Failed;
		}

		StartLocation = SourceActor->GetActorLocation();
	}

	FVector Direction = InstanceData.TargetLocation - StartLocation;
	if (InstanceData.bMoveAwayFromTarget)
	{
		Direction = -Direction;
	}
	if (InstanceData.bProjectToPlane)
	{
		Direction.Z = 0.0f;
	}

	const float Distance = Direction.Length();
	InstanceData.CalculatedDistance = Distance;

	if (Distance <= InstanceData.NearlyZeroTolerance && !(SourceActor && InstanceData.bMoveAwayFromTarget && InstanceData.EscapeProbeDistance > 0.0f))
	{
		return InstanceData.bFailIfDirectionIsNearlyZero ? EStateTreeRunStatus::Failed : EStateTreeRunStatus::Succeeded;
	}

	if (InstanceData.bNormalizeDirection && Distance > UE_SMALL_NUMBER)
	{
		Direction /= Distance;
	}

	// 优先试沿观察到的武器法向离开；该路被封时再试两条斜退和正后方。没有可达落点就交回行为层。
	if (ACharacter* Character = Cast<ACharacter>(SourceActor); Character && InstanceData.bMoveAwayFromTarget
		&& InstanceData.bProjectToPlane && InstanceData.EscapeProbeDistance > 0.0f)
	{
		if (!FindEscapeDirection(Character, InstanceData.EscapeProbeDistance, Direction))
		{
			if (auto* Decision = UAOAIDecisionComponent::FindAIDecisionComponent(Character))
			{
				Decision->ClearPendingActionDirection();
			}
			return EStateTreeRunStatus::Failed;
		}
	}
	InstanceData.CalculatedDirection = Direction;
	InstanceData.bHasValidDirection = true;

	if (UAOAIDecisionComponent* DecisionComponent = UAOAIDecisionComponent::FindAIDecisionComponent(Cast<AActor>(Context.GetOwner())))
	{
		DecisionComponent->SetPendingActionDirection(Direction, InstanceData.EscapeProbeDistance);
	}

	return EStateTreeRunStatus::Succeeded;
}

// 按当帧来向排列后退或横穿候选。逐条核对导航和胶囊净空；只有找到可直接通过的路线才改写方向。
bool FSTT_CalculatePlanarDirection::FindEscapeDirection(ACharacter* Character, float ProbeDistance, FVector& Direction)
{
	const FVector StartLocation = Character->GetActorLocation();
	const UCapsuleComponent* Capsule = Character->GetCapsuleComponent();
	const FVector Feet = Character->GetNavAgentLocation();
	FVector Away = Direction.GetSafeNormal2D();
	const UAOAIDecisionComponent* Observer = UAOAIDecisionComponent::FindAIDecisionComponent(Character);
	const auto* Facts = Observer ? &Observer->GetCombatFacts() : nullptr;
	const bool bUnderPressure = Facts && Facts->EscapeAttacker;
	if (bUnderPressure)
	{
		Away = (StartLocation - Facts->EscapeOrigin).GetSafeNormal2D();
	}
	if (Away.IsNearlyZero())
	{
		Away = -Character->GetActorForwardVector().GetSafeNormal2D();
	}
	// 威胁来自一侧时先尝试远离武器段；没有明确的来势时沿用当前横向动量。
	const bool bHasBearing = Facts && (!bUnderPressure || Facts->CurrentTarget == Facts->EscapeAttacker) && Facts->WeaponThreat.ContactSeconds >= 0.0f && !Facts->WeaponThreat.SeparationDirection.IsNearlyZero();
	const FVector Preferred = bHasBearing ? Facts->WeaponThreat.SeparationDirection : Character->GetVelocity();
	const double Across = FVector::DotProduct(Preferred, FVector::CrossProduct(FVector::UpVector, Away));
	const double Outward = FVector::DotProduct(Preferred, Away);
	const double Side = Across >= 0.0 ? 1.0 : -1.0;
	TArray<double, TInlineAllocator<6>> Angles;
	// 来源较远时横穿估计的来袭方向；贴身时先拉开，后斜方、后方受阻再试横向。
	const bool bDistant = bUnderPressure && FVector::Dist2D(StartLocation, Facts->EscapeOrigin)
		> FMath::Max(2.0 * Capsule->GetScaledCapsuleRadius(), static_cast<double>(Facts->TargetAIAttackRange));
	if (bDistant)
	{
		Angles.Append({Side * 90.0, -Side * 90.0});
	}
	// 允许贴着来势横穿或斜退；向对方身体内翻的建议不进入候选。所有方向随后接受同样的路面与障碍检查。
	if (bHasBearing && Outward >= 0.0)
	{
		Angles.Add(FMath::RadiansToDegrees(FMath::Atan2(Across, Outward)));
	}
	Angles.Append({Side * 45.0, -Side * 45.0, 0.0});
	if (bUnderPressure && !bDistant)
	{
		Angles.Append({Side * 90.0, -Side * 90.0});
	}
	for (const double Angle : Angles)
	{
		const FVector Axis = Away.RotateAngleAxis(Angle, FVector::UpVector);
		const FVector Offset = Axis * ProbeDistance;
		FVector Hit;
		// 导航直线查悬边，略缩胶囊查临时障碍，避免地面接触被误认为墙。
		if (!UNavigationSystemV1::NavigationRaycast(Character, Feet, Feet + Offset, Hit, {}, Character->GetController())
			&& !Character->GetWorld()->SweepTestByProfile(StartLocation, StartLocation + Offset, FQuat::Identity,
				Capsule->GetCollisionProfileName(), Capsule->GetCollisionShape(-1.0f), FCollisionQueryParams(SCENE_QUERY_STAT(AIEscape), false, Character)))
		{
			Direction = Axis * (Direction.IsNearlyZero() ? 1.0 : Direction.Size());
			UE_LOG(LogStateTree, Verbose, TEXT("Combat evade: %s angle=%.0f clearance=%.0f"), *Character->GetName(), Angle, ProbeDistance);
			return true;
		}
	}
	UE_LOG(LogStateTree, Verbose, TEXT("Combat evade: %s no clear exit"), *Character->GetName());
	return false;
}

AActor* FSTT_CalculatePlanarDirection::ResolveSourceActor(const FStateTreeExecutionContext& Context, const FInstanceDataType& InstanceData) const
{
	if (InstanceData.SourceActor != nullptr)
	{
		return InstanceData.SourceActor;
	}

	AActor* OwnerActor = Cast<AActor>(Context.GetOwner());
	if (OwnerActor == nullptr)
	{
		return nullptr;
	}

	if (AAIController* AIController = Cast<AAIController>(OwnerActor))
	{
		if (APawn* ControlledPawn = AIController->GetPawn())
		{
			return ControlledPawn;
		}
	}

	if (APawn* OwnerPawn = Cast<APawn>(OwnerActor))
	{
		return OwnerPawn;
	}

	return OwnerActor;
}
