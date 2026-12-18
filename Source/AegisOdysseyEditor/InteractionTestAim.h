#pragma once

#if WITH_DEV_AUTOMATION_TESTS

#include "AegisOdyssey/Interaction/AOInteractionComponent.h"
#include "GameFramework/PlayerController.h"

// 联机验收传送角色后逐帧校准第三人称准心。指定实例进入准心范围后返回成功，操作资格由后续查询和提交核对。
inline bool AimAtInteractionTarget(APawn& Player, AActor& Target)
{
	auto* PC = Cast<APlayerController>(Player.GetController());
	const auto* Action = Player.FindComponentByClass<UAOInteractionComponent>();
	if (!PC || !PC->IsLocalController() || !Action || !Action->FindLocalTargets.IsBound()) return false;
	if (Action->FindLocalTargets.Execute().Contains(&Target)) return true;

	// 目标在背后时先转身。镜头会随角色旋转，下一帧再根据新视点修正肩部偏移，避免瞄到地板。
	FVector Center, Extent, Eye;
	FRotator View;
	Target.GetActorBounds(true, Center, Extent);
	PC->GetPlayerViewPoint(Eye, View);
	const FVector Offset = Center - Player.GetActorLocation();
	const FRotator Correction = ((Center - Eye).Rotation() - View).GetNormalized();
	PC->SetControlRotation(FVector::DotProduct(Offset, View.Vector().GetSafeNormal2D()) < 0.
		? Offset.Rotation() : PC->GetControlRotation() + Correction);
	return false;
}

#endif
