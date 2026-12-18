#pragma once

#include "Animation/AnimInstance.h"
#include "AOEquipmentGripAnimInstance.generated.h"

/** 人偶现有后处理图的父类，在图输出时使持械手指包住实际装备。 */
UCLASS()
class AEGISODYSSEY_API UAOEquipmentGripAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

protected:
	/** 为此人偶建立动画代理，在同一帧保留原图姿势并施加装备指形。 */
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
};
