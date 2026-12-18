#include "STE_UpdateCurrentTarget.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "AegisOdyssey/AOStateTags.h"
#include "AegisOdyssey/Character/Enemies/AI/Decision/AOAIDecisionComponent.h"
#include "AegisOdyssey/AbilitySystem/Abilities/Attack/Combat/AOMeleeWeaponTrace.h"
#include "AegisOdyssey/AbilitySystem/Attributes/Core/AOHealthAttributeSet.h"
#include "AegisOdyssey/Character/Enemies/Interface/AOEnemyPercepInterface.h"
#include "AegisOdyssey/Player/AAOAIPlayerBotController.h"
#include "AegisOdyssey/Equipment/AOWeaponManagerComponent.h"
#include "AegisOdyssey/Equipment/Weapons/AOWeaponInstance.h"
#include "Components/MeshComponent.h"
#include "GameFramework/Actor.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "NavigationSystem.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISense_Sight.h"
#include "StateTreeExecutionContext.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(STE_UpdateCurrentTarget)

namespace
{
// 试算走出武器路线的一步。先检查落点仍在自己的出手距离，再按当前速度和加速度在预测窗内逐点检查这段武器；
// 各采样点都能避开胶囊、脚下直达且通道无阻时才把水平位移交给决策。预测期间武器仍可能改变方向。
FVector FindClearCombatStep(const APawn& Self, const AActor& Target, const FAOMeleeWeaponTrace::FSegment& Weapon,
	const FVector& StartVelocity, const FVector& EndVelocity, const FVector& Away, float Horizon)
{
	const auto* Movement = Cast<UCharacterMovementComponent>(Self.GetMovementComponent());
	if (!Movement || !Movement->IsMovingOnGround() || Movement->HasAnimRootMotion() || Away.IsNearlyZero() || Horizon <= 0.0f)
	{
		return FVector::ZeroVector;
	}
	float Radius, HalfHeight;
	Self.GetSimpleCollisionCylinder(Radius, HalfHeight);
	const FVector Center = Self.GetActorLocation();
	const FVector Offset = Away * (2.0f * Radius);
	const FVector2D Band = FAOMeleeWeaponTrace::GetAttackDistanceBand(Self, Target);
	const double EndRange = FVector::Dist(Center + Offset, Target.GetActorLocation());
	if (EndRange < Band.X || EndRange > Band.Y)
	{
		return FVector::ZeroVector;
	}
	const double SpeedLimit = Movement->GetMaxSpeed();
	const double Acceleration = Movement->GetMaxAcceleration();
	// 正横穿或反向移动时也需要刹住。这里按整段初速度和可用加速度估算转向过程。
	FVector Travel = FVector::ZeroVector;
	FVector Velocity = Self.GetVelocity();
	Velocity.Z = 0.0;
	const FVector Axis = FVector::UpVector * FMath::Max(0.0f, HalfHeight - Radius);
	const int32 Steps = FMath::Max(1, FMath::CeilToInt(Horizon * 90.0f));
	const double Dt = Horizon / Steps;
	for (int32 Index = 0; Index <= Steps; ++Index)
	{
		const double Time = Index * Dt;
		FVector NearWeapon, NearSelf;
		FMath::SegmentDistToSegmentSafe(Weapon.Start + StartVelocity * Time, Weapon.End + EndVelocity * Time,
			Center + Travel - Axis, Center + Travel + Axis, NearWeapon, NearSelf);
		if (FVector::DistSquared(NearWeapon, NearSelf) <= FMath::Square(Radius + FAOMeleeWeaponTrace::TraceRadius))
		{
			return FVector::ZeroVector;
		}
		const FVector NextVelocity = Velocity + (Away * SpeedLimit - Velocity).GetClampedToMaxSize(Acceleration * Dt);
		const FVector NextTravel = Travel + (Velocity + NextVelocity) * (0.5 * Dt);
		Travel = FVector::DotProduct(NextTravel, Away) < Offset.Size() ? NextTravel : Offset;
		Velocity = NextVelocity;
	}
	const AAIController* Controller = Cast<AAIController>(Self.GetController());
	const FVector Feet = Self.GetNavAgentLocation();
	FVector Hit;
	if (!Controller || UNavigationSystemV1::NavigationRaycast(Self.GetWorld(), Feet, Feet + Offset, Hit,
		Controller->GetDefaultNavigationFilterClass(), Self.GetController())
		|| Self.GetWorld()->SweepTestByChannel(Center, Center + Offset, FQuat::Identity, ECC_Pawn,
			FCollisionShape::MakeCapsule(Radius, HalfHeight), FCollisionQueryParams(SCENE_QUERY_STAT(AIClearStep), false, &Self)))
	{
		return FVector::ZeroVector;
	}
	return Offset;
}

// 对可见武器分别记录近身逼近、预测接触和时间把握。丢失视线或换装时先清历史，再靠新的连续姿势重建判断。
void ObserveWeaponContact(FUpdateCurrentTargetInstanceData& Data, const APawn& Self, AActor* Target, double Now)
{
	const AAIController* Controller = Cast<AAIController>(Self.GetController());
	const UAIPerceptionComponent* Sight = Controller ? Controller->GetAIPerceptionComponent() : nullptr;
	const bool bVisible = Target && Sight && Sight->HasActiveStimulus(*Target, UAISense::GetSenseID<UAISense_Sight>());
	UAOWeaponInstance* Weapon = bVisible ? UAOWeaponManagerComponent::FindEquippedWeapon(Target) : nullptr;
	const double Dt = Now - Data.SampleTime;
	if (!Weapon || Data.ObservedOpponent.Get() != Target || Data.ObservedWeapon.Get() != Weapon || Dt > 0.18 || Dt < 0.0)
	{
		Data.PreviousSegments.Reset();
		Data.MotionStartTime = Data.LastMotionTime = -1.0;
		Data.ObservedOpponent = Target;
		Data.ObservedWeapon = Weapon;
		Data.PredictedMesh.Reset();
		Data.AdvanceStartTime = -1.0;
		Data.ObservedTrace = {};
		if (!Weapon)
		{
			Data.WeaponThreat = {};
			Data.SampleTime = -1.0;
			return;
		}
	}
	if (Dt <= UE_SMALL_NUMBER && !Data.PreviousSegments.IsEmpty())
	{
		return;
	}
	Data.WeaponThreat = {};
	// 装备实例可早于它的表现 Actor 就绪；首次没有有效插槽时，后续仍有机会取得真正的武器段。
	if (!Data.ObservedTrace.GetTraceMeshes().ContainsByPredicate([](const auto& Entry) { return Entry.IsValid(); }))
	{
		Data.PreviousSegments.Reset();
		Data.MotionStartTime = Data.LastMotionTime = -1.0;
		Data.PredictedMesh.Reset();
		Data.AdvanceStartTime = -1.0;
		Data.ObservedTrace.Initialize(*Weapon);
	}
	const FVector Center = Self.GetActorLocation();
	const FTransform TargetTransform = Target->GetActorTransform();
	const FVector SelfTravel = Center - Data.PreviousObserverLocation;
	const FVector TargetTravel = TargetTransform.GetLocation() - Data.PreviousTargetTransform.GetLocation();
	float Radius, HalfHeight;
	Self.GetSimpleCollisionCylinder(Radius, HalfHeight);
	const FVector Axis = FVector::UpVector * FMath::Max(0.0f, HalfHeight - Radius);
	const double ContactRadius = Radius + FAOMeleeWeaponTrace::TraceRadius;
	double FirstContact = -1.0;
	TWeakObjectPtr<UMeshComponent> ImpactMesh;
	FVector StartVelocity, EndVelocity;
	int32 IncomingSegments = 0;
	auto& Threat = Data.WeaponThreat;
	bool bSawMotion = false;
	float SwingPressure = 0.0f;
	float DrawStrength = 0.0f;
	const FVector AwayLocal = TargetTransform.InverseTransformVectorNoScale(TargetTransform.GetLocation() - Center).GetSafeNormal2D();
	const FVector SideLocal = FVector::CrossProduct(FVector::UpVector, AwayLocal);
	const double DeadZone = FMath::Max(1.0f, Data.WindupDeadZone);
	for (const auto& Entry : Data.ObservedTrace.GetTraceMeshes())
	{
		const UMeshComponent* Mesh = Entry.Get();
		if (!Mesh || !Mesh->IsVisible() || Mesh->GetOwner()->IsHidden())
		{
			Data.PreviousSegments.Remove(Entry);
			continue;
		}
		const auto Current = FAOMeleeWeaponTrace::ReadSegment(*Mesh);
		// 角色上半身露出掩体时，武器仍可能被墙遮住。用两端独立核对视线，任一端被挡就等下一次完整姿势。
		FCollisionQueryParams Visibility(SCENE_QUERY_STAT(AIWeaponSight), false, &Self);
		Visibility.AddIgnoredActor(Target);
		Visibility.AddIgnoredActor(Mesh->GetOwner());
		const FVector Eye = Self.GetPawnViewLocation();
		if (Self.GetWorld()->LineTraceTestByChannel(Eye, Current.Start, ECC_Visibility, Visibility)
			|| Self.GetWorld()->LineTraceTestByChannel(Eye, Current.End, ECC_Visibility, Visibility))
		{
			Data.PreviousSegments.Remove(Entry);
			continue;
		}
		const FAOMeleeWeaponTrace::FSegment Local{TargetTransform.InverseTransformPositionNoScale(Current.Start),
			TargetTransform.InverseTransformPositionNoScale(Current.End)};
		auto* Pose = Data.PreviousSegments.Find(Entry);
		if (!Pose || Dt <= UE_SMALL_NUMBER || SelfTravel.Size() >= 120.0 || TargetTravel.Size() >= 120.0)
		{
			Data.PreviousSegments.Add(Entry, {Current, Local, -1.0});
			continue;
		}
		const auto& Previous = Pose->PreviousWorld;
		const FVector StartTravel = Current.Start - Previous.Start;
		const FVector EndTravel = Current.End - Previous.End;
		// 端点必须相对持有者有明显运动（厘米/秒）。奔跑的平移以及跨帧瞬移都不应被识别为挥击。
		const FVector CarriedStart = TargetTransform.TransformPosition(Data.PreviousTargetTransform.InverseTransformPosition(Previous.Start));
		const FVector CarriedEnd = TargetTransform.TransformPosition(Data.PreviousTargetTransform.InverseTransformPosition(Previous.End));
		const double MotionSpeed = FMath::Max(FVector::Dist(Current.Start, CarriedStart), FVector::Dist(Current.End, CarriedEnd)) / Dt;
		if (MotionSpeed > 7000.0)
		{
			*Pose = {Current, Local, -1.0};
			continue;
		}
		// 回拉和抬起经常朝远离观察者的方向运动，向前做碰撞预测会漏掉它们。以近期身体局部姿势为参照，
		// 只计向上、向后和向身体外侧的偏移。停住后参照逐渐追上，普通持械站姿不会永久抬高分数。
		const auto DrawDistance = [&](const FVector& Point, const FVector& Reference)
		{
			const FVector Delta = Point - Reference;
			const double Outward = FMath::Abs(Point.Dot(SideLocal)) - FMath::Abs(Reference.Dot(SideLocal));
			return FMath::Max3(Delta.Z, Delta.Dot(AwayLocal), Outward);
		};
		const double Draw = FMath::Max(DrawDistance(Local.Start, Pose->ReferenceLocal.Start), DrawDistance(Local.End, Pose->ReferenceLocal.End));
		const double Blend = 1.0 - FMath::Exp(-Dt / 0.35);
		Pose->ReferenceLocal.Start = FMath::Lerp(Pose->ReferenceLocal.Start, Local.Start, Blend);
		Pose->ReferenceLocal.End = FMath::Lerp(Pose->ReferenceLocal.End, Local.End, Blend);
		if (Draw > DeadZone)
		{
			if (Pose->DrawStartTime < 0.0)
			{
				Pose->DrawStartTime = Now;
			}
			if (Now - Pose->DrawStartTime >= Data.ReactionSeconds)
			{
				DrawStrength = FMath::Max(DrawStrength, static_cast<float>(FMath::Clamp((Draw - DeadZone) / (2.0 * DeadZone), 0.0, 1.0)));
			}
		}
		else
		{
			Pose->DrawStartTime = -1.0;
		}
		if (MotionSpeed >= Data.MinimumSwingSpeed)
		{
			bSawMotion = true;
			const FVector V0 = (StartTravel - SelfTravel) / Dt;
			const FVector V1 = (EndTravel - SelfTravel) / Dt;
			const int32 Steps = FMath::Max(1, FMath::CeilToInt(Data.PredictionSeconds * 90.0f));
			double InitialDistance = 0.0;
			for (int32 Index = 0; Index <= Steps; ++Index)
			{
				const double Time = Data.PredictionSeconds * Index / Steps;
				FVector NearWeapon, NearSelf;
				FMath::SegmentDistToSegmentSafe(Current.Start - Center + V0 * Time, Current.End - Center + V1 * Time,
					-Axis, Axis, NearWeapon, NearSelf);
				const double Distance = FVector::Dist(NearWeapon, NearSelf);
				if (Index == 0)
				{
					InitialDistance = Distance;
				}
				if (Index == 0 || Distance >= InitialDistance - 0.5)
				{
					continue;
				}
				// 向内擦过一侧身体也值得防，预测中心线必须真正碰到胶囊才有弹反的时间依据。
				SwingPressure = FMath::Max(SwingPressure, static_cast<float>(FMath::Clamp(
					1.0 - (Distance - ContactRadius) / FMath::Max(1.0f, Radius), 0.0, 1.0)));
				if (Distance <= ContactRadius)
				{
					++IncomingSegments;
					const double Arrival = InitialDistance <= ContactRadius ? 0.0 : Time;
					if (FirstContact < 0.0 || Arrival < FirstContact)
					{
						FirstContact = Arrival;
						ImpactMesh = Entry;
						StartVelocity = StartTravel / Dt;
						EndVelocity = EndTravel / Dt;
						Threat.SeparationDirection = (NearSelf - NearWeapon).GetSafeNormal2D();
					}
					break;
				}
			}
		}
		Pose->PreviousWorld = Current;
	}
	if (Data.PreviousSegments.IsEmpty())
	{
		Data.MotionStartTime = Data.LastMotionTime = -1.0;
	}
	if (bSawMotion)
	{
		if (Data.LastMotionTime < 0.0 || Now - Data.LastMotionTime > 0.12)
		{
			Data.MotionStartTime = Now;
		}
		Data.LastMotionTime = Now;
	}
	Data.PreviousObserverLocation = Center;
	Data.PreviousTargetTransform = TargetTransform;
	Data.SampleTime = Now;
	Threat.MotionStartTime = Data.MotionStartTime;
	const bool bRecognizedSwing = bSawMotion && Now - Data.MotionStartTime >= Data.ReactionSeconds;
	bool bAdvancing = false;
	Threat.bWeaponVisible = !Data.PreviousSegments.IsEmpty();
	if (Threat.bWeaponVisible)
	{
		const FVector ToSelf = Center - TargetTransform.GetLocation();
		const FVector Direction = ToSelf.GetSafeNormal2D();
		const double Closing = FVector::DotProduct(Target->GetVelocity(), Direction);
		const double Reach = FAOMeleeWeaponTrace::GetAttackDistanceBand(*Target, Self).Y;
		// 进入对手可出手范围后才考虑整个人的正面逼近。自身走向静止目标不会凭空制造这份压力。
		Threat.bInGuardReach = Reach > 0.0 && ToSelf.SizeSquared() <= FMath::Square(Reach)
			&& FVector::DotProduct(Target->GetActorForwardVector(), Direction) > 0.25 && Closing >= -45.0;
		// 胶囊重叠时，两人中心稍动就能让“正在逼近”反向。这里只接受碰撞体外持续的踏步，贴身仍可观察真实挥击。
		bAdvancing = Threat.bInGuardReach && ToSelf.Size2D() >= Radius + Target->GetSimpleCollisionRadius()
			&& Closing > 45.0 && Closing > Target->GetVelocity().Size2D() * 0.68;
	}
	Data.AdvanceStartTime = bAdvancing ? (Data.AdvanceStartTime >= 0.0 ? Data.AdvanceStartTime : Now) : -1.0;
	const bool bSawApproach = bAdvancing && Now - Data.AdvanceStartTime >= Data.ReactionSeconds;
	// 距离与朝向影响这次抬手有没有威胁，不抹掉已经看见的姿势变化。
	Threat.Windup = DrawStrength;
	Threat.Pressure = FMath::Max3(bSawApproach ? 0.8f : 0.0f, bRecognizedSwing ? SwingPressure : 0.0f,
		Threat.bInGuardReach ? 0.7f * DrawStrength : 0.0f);
	Threat.ContactSeconds = bRecognizedSwing ? FirstContact : -1.0f;
	if (FirstContact <= 0.0 || !ImpactMesh.IsValid())
	{
		Data.PredictedMesh.Reset();
		return;
	}
	// 同时有多段武器切入时，移开一段并不能说明已经脱险。只在来势足够单一时给短步加分。
	if (Threat.ContactSeconds > 0.0f && IncomingSegments == 1)
	{
		Threat.ClearStepOffset = FindClearCombatStep(Self, *Target, Data.PreviousSegments.FindChecked(ImpactMesh).PreviousWorld,
			StartVelocity, EndVelocity, Threat.SeparationDirection, Data.PredictionSeconds);
	}
	const double ArrivalTime = Now + FirstContact;
	const double Drift = FMath::Abs(ArrivalTime - Data.ExpectedImpactTime);
	const double Tolerance = FMath::Max(0.001, static_cast<double>(Data.ImpactTolerance));
	if (Data.PredictedMesh != ImpactMesh || Drift >= Tolerance)
	{
		Data.PredictedMesh = ImpactMesh;
		Data.ExpectedImpactTime = ArrivalTime;
		Data.PredictionStartTime = Now;
		return;
	}
	// 始终和这一串的第一眼比较，否则慢慢漂移的碰撞点会被相邻两帧误判为稳定。未认出挥动前只积累观察。
	if (bRecognizedSwing)
	{
		Threat.TimingConfidence = FMath::Clamp((Now - Data.PredictionStartTime) / Tolerance, 0.0, 1.0) * (1.0 - Drift / Tolerance);
	}
}

APawn* ResolveCurrentTargetOwnerPawn(const FStateTreeExecutionContext& Context)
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

// 从当前视觉刺激识别接近或威胁。连续接战与短时重遇使用各自的距离，普通路过只产生短暂的注视。
AActor* ObserveEngagement(FUpdateCurrentTargetInstanceData& Data, AAOAIPlayerBotController& Controller, const APawn& Pawn)
{
	Data.AttentionTarget = nullptr;
	AActor* Observed = Controller.Implements<UAOEnemyPercepInterface>()
		? IAOEnemyPercepInterface::Execute_GetSenseResultActor(&Controller) : Controller.GetCurrentTarget();
	const UAIPerceptionComponent* Perception = Controller.GetPerceptionComponent();
	const float Now = Pawn.GetWorld()->GetTimeSeconds();
	const bool bRecentEncounter = Data.RecentOpponent.IsValid() && Now - Data.LastEngagementTime <= Data.ContactMemorySeconds;
	if (!bRecentEncounter)
	{
		Data.RecentOpponent.Reset();
	}

	// 视觉失效或对方不再敌对时放开实时目标。短期交锋记录不能绕过当前敌我关系。
	if (!IsValid(Observed) || Controller.GetTeamAttitudeTowards(*Observed) != ETeamAttitude::Hostile ||
		!Perception || !Perception->HasActiveStimulus(*Observed, UAISense::GetSenseID<UAISense_Sight>()))
	{
		Data.SeenActor.Reset();
		Data.ApproachStartTime = -1.0f;
		if (Data.bHasTarget)
		{
			UE_LOG(LogStateTree, Log, TEXT("[AIEngagement] %s lost sight; returning to patrol"), *Pawn.GetName());
		}
		return nullptr;
	}

	if (Data.SeenActor.Get() != Observed)
	{
		Data.SeenActor = Observed;
		Data.FirstSeenTime = Now;
		Data.ApproachStartTime = -1.0f;
	}

	const FVector FromOpponent = Pawn.GetActorLocation() - Observed->GetActorLocation();
	const float Distance = FromOpponent.Size2D();
	const FVector TowardPawn = FromOpponent.GetSafeNormal2D();
	const FVector OpponentVelocity = Observed->GetVelocity();
	const float ClosingSpeed = FVector::DotProduct(OpponentVelocity, TowardPawn);
	const bool bWasFighting = Data.CurrentTarget == Observed && Data.bHasTarget;
	const bool bRecognized = Data.RecentOpponent.Get() == Observed;
	const UAbilitySystemComponent* OpponentASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Observed);
	// 对手已经倒下时结束交锋，允许已有死亡处理继续完成。
	if (const UAOHealthAttributeSet* Health = OpponentASC ? OpponentASC->GetSet<UAOHealthAttributeSet>() : nullptr;
		Health && Health->GetHealth() <= 0.0f)
	{
		return nullptr;
	}
	const bool bAttackVisible = OpponentASC && FVector::DotProduct(Observed->GetActorForwardVector(), TowardPawn) > 0.25f
		&& (OpponentASC->HasMatchingGameplayTag(AOStateTags::State_Combat_Preparation)
			|| OpponentASC->HasMatchingGameplayTag(AOStateTags::State_Combat_Combating));
	const float RecentRange = (Data.EngageDistance + Data.DisengageDistance) * 0.5f;
	// 接近分量要达到 45 厘米每秒及移动速度的 68%，排除微小抖动和横穿视线。
	const bool bApproaching = ClosingSpeed > 45.0f && ClosingSpeed > OpponentVelocity.Size2D() * 0.68f;
	if (!bApproaching)
	{
		Data.ApproachStartTime = -1.0f;
	}
	else if (Data.ApproachStartTime < 0.0f)
	{
		Data.ApproachStartTime = Now;
	}
	const bool bSustainedApproach = bApproaching && Now - Data.ApproachStartTime >= Data.ApproachSeconds;
	const bool bKeepsPressure = bWasFighting && Distance <= Data.DisengageDistance
		&& (ClosingSpeed >= -45.0f || Distance <= RecentRange);
	const bool bNewThreat = Distance <= Data.EngageDistance && (bAttackVisible || bSustainedApproach);
	const bool bReturningThreat = bRecognized && bApproaching && Distance <= RecentRange;

	if (bKeepsPressure || bNewThreat || bReturningThreat)
	{
		if (!bWasFighting)
		{
			UE_LOG(LogStateTree, Log, TEXT("[AIEngagement] %s engaged %s distance=%.0f recognized=%d"),
				*Pawn.GetName(), *Observed->GetName(), Distance, bRecognized);
		}
		Data.RecentOpponent = Observed;
		Data.LastEngagementTime = Now;
		Data.AttentionTarget = Observed;
		return Observed;
	}

	if (bWasFighting)
	{
		UE_LOG(LogStateTree, Log, TEXT("[AIEngagement] %s disengaged from %s distance=%.0f"),
			*Pawn.GetName(), *Observed->GetName(), Distance);
	}
	if (Now - Data.FirstSeenTime < Data.AttentionSeconds
		|| (bRecognized && Now - Data.LastEngagementTime < Data.PostEngagementAttentionSeconds))
	{
		Data.AttentionTarget = Observed;
	}
	return nullptr;
}
}

// 定位 Pawn 与控制器并观察接触。有效目标给出实际距离和是否落在当前武器的起手区间；失去目标时清掉旧数据。
void FSTE_UpdateCurrentTarget::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	FInstanceDataType& InstanceData = Context.GetInstanceData(*this);
	APawn* OwnerPawn = ResolveCurrentTargetOwnerPawn(Context);
	AAOAIPlayerBotController* AIController = OwnerPawn ? Cast<AAOAIPlayerBotController>(OwnerPawn->GetController()) : nullptr;

	if (AIController == nullptr)
	{
		InstanceData.WeaponThreat = {};
		InstanceData.CurrentTarget = nullptr;
		InstanceData.DistanceToTarget = 0.0f;
		InstanceData.TargetLocation = FVector::ZeroVector;
		InstanceData.bIsInAttackRange = false;
		InstanceData.bHasTarget = false;
		InstanceData.AttentionTarget = nullptr;
		InstanceData.PreviousSegments.Reset();
		InstanceData.PredictedMesh.Reset();
		InstanceData.AdvanceStartTime = -1.0;
		InstanceData.SampleTime = InstanceData.MotionStartTime = InstanceData.LastMotionTime = -1.0;
		return;
	}

	AActor* Target = InstanceData.bAssessEngagement
		? ObserveEngagement(InstanceData, *AIController, *OwnerPawn) : AIController->GetCurrentTarget();
	// 远处或背后连续中招时也要能从巡逻进入脱身。失去正常视觉目标时，只发布命中时记住的位置。
	FVector ContactOrigin = FVector::ZeroVector;
	bool bImpactOnly = false;
	if (!Target && InstanceData.bAssessEngagement)
	{
		int32 Hits;
		float Loss;
		const auto* Decision = UAOAIDecisionComponent::FindAIDecisionComponent(OwnerPawn);
		const float Now = OwnerPawn->GetWorld()->GetTimeSeconds();
		if (Decision && Decision->CanPressRoll(Now))
		{
			Target = Decision->GetEscapePressure(Now, ContactOrigin, Hits, Loss);
			bImpactOnly = Target != nullptr;
		}
	}
	ObserveWeaponContact(InstanceData, *OwnerPawn, Target, OwnerPawn->GetWorld()->GetTimeSeconds());
	InstanceData.CurrentTarget = Target;
	InstanceData.bHasTarget = (Target != nullptr);
	InstanceData.TargetLocation = bImpactOnly ? ContactOrigin : (Target ? Target->GetActorLocation() : FVector::ZeroVector);

	if (OwnerPawn != nullptr && Target != nullptr)
	{
		InstanceData.DistanceToTarget = FVector::Dist(OwnerPawn->GetActorLocation(), InstanceData.TargetLocation);
		InstanceData.bIsInAttackRange = !bImpactOnly && FAOMeleeWeaponTrace::IsInAttackDistance(*OwnerPawn, *Target);
		return;
	}

	InstanceData.DistanceToTarget = 0.0f;
	InstanceData.bIsInAttackRange = false;
}
