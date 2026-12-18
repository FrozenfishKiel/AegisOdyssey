#include "AOAttackEffectWindow.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "AegisOdyssey/AbilitySystem/AOAbilitySystem.h"
#include "Components/SkeletalMeshComponent.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AOAttackEffectWindow)

void UAOAttackEffectWindow::NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
	// 先完成蓝图通知和原有标签写入，再转发本次具体窗口。标签计数已非零时同样需要发出这次开窗。
	Super::NotifyBegin(MeshComp, Animation, TotalDuration, EventReference);
	BroadcastWindow(MeshComp, Animation, EventReference, true);
}

void UAOAttackEffectWindow::NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	// 动画打断也会走结束通知。用原通知的身份关闭这一段，避免误清同一角色刚开启的下一段。
	Super::NotifyEnd(MeshComp, Animation, EventReference);
	BroadcastWindow(MeshComp, Animation, EventReference, false);
}

void UAOAttackEffectWindow::BroadcastWindow(const USkeletalMeshComponent* MeshComp, const UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference, bool bOpening) const
{
	// 编辑器预览等环境可能没有可接收判定的角色。只在实际角色的能力系统上广播，不在动画回调里结算伤害。
	if (MeshComp && Animation)
	{
		UAOAbilitySystem* ASC = Cast<UAOAbilitySystem>(
			UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(MeshComp->GetOwner()));
		if (ASC)
		{
			ASC->OnMeleeWindowChanged().Broadcast({ *this, *MeshComp, *Animation, EventReference, bOpening });
		}
	}
}
