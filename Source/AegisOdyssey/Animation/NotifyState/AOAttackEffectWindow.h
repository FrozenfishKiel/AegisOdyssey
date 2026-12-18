#pragma once

#include "CoreMinimal.h"
#include "AOGiveOwnerTagWindow.h"
#include "AOAttackEffectWindow.generated.h"

class UAOAttackEffectWindow;

/** 一次动画伤害窗口的开关通知，引用仅在广播期间有效。 */
struct FAOMeleeWindowNotify
{
	// 资源里配置的判定窗口，攻击任务用它读取窗口标签并区分相邻窗口。
	const UAOAttackEffectWindow& Window;
	// 发出通知的角色网格，判定任务用它确认播放来源。
	const USkeletalMeshComponent& Mesh;
	// 承载通知的动画，在引擎未提供播放实例时用作来源校验。
	const UAnimSequenceBase& Animation;
	// 普通通知包含实例编号及播放上下文，用来区分同一动画的不同播放；分支点通知可能缺少这些信息。
	const FAnimNotifyEventReference& Reference;
	// 窗口边界。开始时创建本段判定记录，结束时只关闭对应的那一段。
	bool bOpening;
};

/**
 * 动画定义的武器伤害窗口。攻击任务接收每次通知的独立身份，标签继续供原有动画逻辑使用。
 */
UCLASS(DisplayName = "AttackEffectWindow")
class AEGISODYSSEY_API UAOAttackEffectWindow : public UAOGiveOwnerTagWindow
{
	GENERATED_BODY()

protected:
	// 保留原有标签通知，并告诉攻击任务当前是哪一个窗口开始。
	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		float TotalDuration, const FAnimNotifyEventReference& EventReference) override;

	// 转发原窗口的结束通知，使相邻或同时活跃的窗口保有各自的命中记录。
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;

private:
	// 通过网格拥有者的能力系统转发本次动画边界，供当前攻击匹配。
	void BroadcastWindow(const USkeletalMeshComponent* MeshComp, const UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference, bool bOpening) const;
};
