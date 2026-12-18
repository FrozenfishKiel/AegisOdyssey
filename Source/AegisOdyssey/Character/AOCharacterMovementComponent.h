// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "AOCharacterMovementComponent.generated.h"

// 合并角色的步态上限与属性系统的移动上限。
UCLASS()
class AEGISODYSSEY_API UAOCharacterMovementComponent : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:
	// 更新已经计入负重的走路上限。负值表示退出走路档。
	void SetWalkGaitSpeed(float Speed);

	// 地面站立移动使用较低的上限，其他移动模式按引擎规则计算。
	virtual float GetMaxSpeed() const override;

private:
	// 当前走路上限，单位厘米每秒。角色选定步态后写入，地面移动读取。
	float WalkGaitSpeed = -1.0f;
};
