#pragma once

#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "AOAnimatedWeaponGripWindow.generated.h"

/** 让一段动画临时用已烘焙的武器骨驱动装备，装备定义仍描述常规握姿。 */
UCLASS(DisplayName = "AO Animated Weapon Grip")
class AEGISODYSSEY_API UAOAnimatedWeaponGripWindow : public UAnimNotifyState
{
	GENERATED_BODY()

protected:
	/** 将挂在指定装备插槽的武器转交给动画骨，保留其模型装配偏移。 */
	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		float TotalDuration, const FAnimNotifyEventReference& EventReference) override;

	/** 窗口结束或蒙太奇被打断时，把仍在动画骨上的武器交回常规插槽。 */
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;

private:
	/** 常规持握时装备所挂的角色插槽，决定此通知可以接管哪件已装备的物品。 */
	UPROPERTY(EditAnywhere, Category = "Equipment")
	FName EquipmentSocket;

	/** 片段中带有握位变化的骨骼，与装备插槽共用腕骨作为父骨。 */
	UPROPERTY(EditAnywhere, Category = "Equipment")
	FName AnimatedGripBone;

	/** 按参考姿势换算同一件武器的装配变换，并且只切换当前由起点持有的挂接。 */
	void SwitchAttachment(USkeletalMeshComponent* MeshComp, bool bUseAnimatedGrip) const;
};
