#include "AOEquipmentGripAnimInstance.h"

#include "AegisOdyssey/Equipment/AOEquipmentDefinition.h"
#include "AegisOdyssey/Equipment/AOEquipmentInstance.h"
#include "AegisOdyssey/Equipment/AOWeaponManagerComponent.h"
#include "Animation/AnimInstanceProxy.h"
#include "Components/SkeletalMeshComponent.h"
#include "TwoBoneIK.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AOEquipmentGripAnimInstance)

namespace
{
struct FEquipmentGripProxy final : FAnimInstanceProxy
{
	using FAnimInstanceProxy::FAnimInstanceProxy;

	/** 本帧可见网格上需要贴合握柄的指节及父骨局部旋转。游戏线程收集，动画线程只读。 */
	TArray<TPair<FMeshPoseBoneIndex, FQuat>, TInlineAllocator<16>> Fingers;

	/** 本帧主腕需要从原动作移动的局部厘米数；游戏线程读自装备，动画线程据此保持双手与杆身的关系。 */
	FVector WristOffset = FVector::ZeroVector;

	/** 可滑握装备实际挂接的腕部子骨。游戏线程从持有实体读取，空手或普通装备时无效。 */
	FMeshPoseBoneIndex ShaftMount{INDEX_NONE};

	/** 实体杆轴在挂接骨内的位置与朝向。游戏线程读取装备网格的握杆标记，动画线程据此校正混合姿势。 */
	FTransform ShaftInMount = FTransform::Identity;

	// 先让引擎准备本帧动画，再查快捷栏实际挂在此网格上的装备；卸下、换网格或预览空手时清空指形。
	virtual void PreEvaluateAnimation(UAnimInstance* Instance) override
	{
		FAnimInstanceProxy::PreEvaluateAnimation(Instance);
		Fingers.Reset();
		WristOffset = FVector::ZeroVector;
		ShaftMount = FMeshPoseBoneIndex(INDEX_NONE);
		const AActor* Owner = Instance->GetOwningActor();
		const USkeletalMeshComponent* Mesh = Instance->GetSkelMeshComponent();
		const UAOWeaponManagerComponent* Manager = Owner ? Owner->FindComponentByClass<UAOWeaponManagerComponent>() : nullptr;
		const UAOEquipmentInstance* Held = Manager ? Manager->GetCurrentWeaponInstance() : nullptr;
		const UAOEquipmentDefinition* Definition = Held ? Cast<UAOEquipmentDefinition>(Held->GetItemCDO()) : nullptr;
		if (!Mesh || !Definition || Definition->GripFingerRotations.IsEmpty())
		{
			return;
		}
		bool bMounted = false;
		for (const AActor* Item : Held->GetSpawnedActors())
		{
			const USceneComponent* Root = IsValid(Item) ? Item->GetRootComponent() : nullptr;
			if (!Root || Root->GetAttachParent() != Mesh)
			{
				continue;
			}
			bMounted = true;
			if (Definition->SlidingGripAxis.IsNone())
			{
				break;
			}
			const FName Mount = Root->GetAttachSocketName();
			if (Mesh->GetParentBone(Mount) == TEXT("hand_r"))
			{
				TInlineComponentArray<UMeshComponent*> ItemMeshes(Item);
				for (const UMeshComponent* Component : ItemMeshes)
				{
					if (Component->DoesSocketExist(Definition->SlidingGripAxis))
					{
						ShaftInMount = Component->GetSocketTransform(Definition->SlidingGripAxis, RTS_Actor) * Root->GetRelativeTransform();
						ShaftMount = FMeshPoseBoneIndex(Mesh->GetBoneIndex(Mount));
						break;
					}
				}
			}
			if (ShaftMount.IsValid())
			{
				break;
			}
		}
		if (!bMounted)
		{
			return;
		}
		WristOffset = Definition->RightGripWristOffset;
		for (const auto& Finger : Definition->GripFingerRotations)
		{
			const int32 Bone = Mesh->GetBoneIndex(Finger.Key);
			if (Bone != INDEX_NONE)
			{
				Fingers.Emplace(FMeshPoseBoneIndex(Bone), Finger.Value.Quaternion());
			}
		}
	}

	// 原后处理图先完成全身、曲线和属性计算；校准双手武器的主腕，再将当前 LOD 的指节按人偶骨长包住握柄。子图沿用引擎求值路径。
	virtual bool Evaluate_WithRoot(FPoseContext& Output, FAnimNode_Base* InRootNode) override
	{
		if (Fingers.IsEmpty() || InRootNode != GetRootNode())
		{
			return false;
		}
		EvaluateAnimationNode_WithRoot(Output, InRootNode);
		const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
		if (!WristOffset.IsNearlyZero())
		{
			const FCompactPoseBoneIndex Hand = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Bones.GetPoseBoneIndexForBoneName(TEXT("hand_r"))));
			const FCompactPoseBoneIndex Elbow = Hand.IsValid() ? Bones.GetParentBoneIndex(Hand) : FCompactPoseBoneIndex(INDEX_NONE);
			const FCompactPoseBoneIndex Arm = Elbow.IsValid() ? Bones.GetParentBoneIndex(Elbow) : FCompactPoseBoneIndex(INDEX_NONE);
			if (Arm.IsValid())
			{
				// 在上臂父骨空间解算，肘朝原动画弯曲的一侧。够不到时只到自然臂长，不拉长骨骼或改变腕朝向。
				FTransform Upper = Output.Pose[Arm];
				FTransform Lower = Output.Pose[Elbow] * Upper;
				FTransform Wrist = Output.Pose[Hand] * Lower;
				const FVector ElbowTarget = Lower.GetLocation();
				const FVector HandTarget = Wrist.TransformPosition(WristOffset);
				AnimationCore::SolveTwoBoneIK(Upper, Lower, Wrist, ElbowTarget, HandTarget, false, 1., 1.);
				Output.Pose[Arm].SetRotation(Upper.GetRotation());
				Output.Pose[Elbow].SetRotation(Lower.GetRelativeTransform(Upper).GetRotation());
				Output.Pose[Hand].SetRotation(Wrist.GetRelativeTransform(Lower).GetRotation());
			}
		}
		if (ShaftMount.IsValid())
		{
			const FCompactPoseBoneIndex Mount = Bones.MakeCompactPoseIndex(ShaftMount);
			if (Mount.IsValid())
			{
				// 两个姿势都可以握紧杆；分别插值平移和滚转时，带偏心的杆轴却会画弦离掌。
				// 在腕部空间只补垂直杆身的差值，原动画沿杆滑动、杆的朝向和滚转都会保留。
				const FVector Grip = Bones.GetRefPoseTransform(Mount).TransformPosition(ShaftInMount.GetLocation());
				const FTransform Shaft = ShaftInMount * Output.Pose[Mount];
				const FVector Axis = Shaft.GetUnitAxis(EAxis::Z);
				Output.Pose[Mount].AddToTranslation(FVector::VectorPlaneProject(Grip - Shaft.GetLocation(), Axis));
			}
		}
		for (const auto& Finger : Fingers)
		{
			const FCompactPoseBoneIndex Index = Bones.MakeCompactPoseIndex(Finger.Key);
			if (Index.IsValid())
			{
				// 重定向的装备动作会把第一节指骨拉长数厘米，闭合指形使用当前网格真实指长。
				Output.Pose[Index].SetTranslation(Bones.GetRefPoseTransform(Index).GetTranslation());
				Output.Pose[Index].SetRotation(Finger.Value);
			}
		}
		return true;
	}
};
}

FAnimInstanceProxy* UAOEquipmentGripAnimInstance::CreateAnimInstanceProxy()
{
	// 将代理交给 UAnimInstance 随此网格实例创建、同步与释放，角色间不共享当前持握状态。
	return new FEquipmentGripProxy(this);
}
