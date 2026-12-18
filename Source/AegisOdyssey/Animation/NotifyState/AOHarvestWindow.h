// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "AOHarvestWindow.generated.h"

// 采集命中窗是采集动作的正式结算入口。
// 通知界定本次采集的有效时段。挥击任务只在窗内采样，配置了近战命中效果的工具会持续扫过整段轨迹。
UCLASS(DisplayName = "HarvestWindow")
class AEGISODYSSEY_API UAOHarvestWindow : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	UAOHarvestWindow();

protected:
	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
};
