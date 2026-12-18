// Fill out your copyright notice in the Description page of Project Settings.


#include "AOCharacterMovementComponent.h"

// 保存角色选定的走路速度。退出走路时保存负值，让原上限生效。
void UAOCharacterMovementComponent::SetWalkGaitSpeed(float Speed)
{
	WalkGaitSpeed = Speed;
}

// 先读取当前移动模式的引擎上限，再对站立地面移动应用有效的走路上限。
float UAOCharacterMovementComponent::GetMaxSpeed() const
{
	const float ModeMaxSpeed = Super::GetMaxSpeed();
	return IsMovingOnGround() && !IsCrouching() && WalkGaitSpeed >= 0.0f
		? FMath::Min(ModeMaxSpeed, WalkGaitSpeed)
		: ModeMaxSpeed;
}

