#include "AOAnimatedWeaponGripWindow.h"

#include "AegisOdyssey/Equipment/AOEquipmentDefinition.h"
#include "AegisOdyssey/Equipment/AOWeaponManagerComponent.h"
#include "AegisOdyssey/Equipment/Weapons/AOWeaponInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AOAnimatedWeaponGripWindow)

void UAOAnimatedWeaponGripWindow::NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
	// 片段在中途开始时也使用参考握位来换算，第一帧即可读到骨上的当前偏移。
	Super::NotifyBegin(MeshComp, Animation, TotalDuration, EventReference);
	SwitchAttachment(MeshComp, true);
}

void UAOAnimatedWeaponGripWindow::NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	// 中断可能发生在杆身仍伸出时。先还原常规挂接，再结束通知。
	SwitchAttachment(MeshComp, false);
	Super::NotifyEnd(MeshComp, Animation, EventReference);
}

void UAOAnimatedWeaponGripWindow::SwitchAttachment(USkeletalMeshComponent* MeshComp, bool bUseAnimatedGrip) const
{
	const USkeletalMesh* Mesh = IsValid(MeshComp) ? MeshComp->GetSkeletalMeshAsset() : nullptr;
	const UAOWeaponInstance* Weapon = Mesh ? UAOWeaponManagerComponent::FindEquippedWeapon(MeshComp->GetOwner()) : nullptr;
	const USkeletalMeshSocket* Socket = Weapon ? MeshComp->GetSocketByName(EquipmentSocket) : nullptr;
	const UAOEquipmentDefinition* Definition = Weapon ? Cast<UAOEquipmentDefinition>(Weapon->GetItemCDO()) : nullptr;
	if (!Socket || !Definition)
	{
		return;
	}

	// 两种握位都相对同一腕骨。用绑定姿态求换基，不把出手中途的伸出量算进装备偏移。
	const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
	const int32 GripIndex = Ref.FindBoneIndex(AnimatedGripBone);
	const int32 WristIndex = Ref.FindBoneIndex(Socket->BoneName);
	if (GripIndex == INDEX_NONE || WristIndex == INDEX_NONE || Ref.GetParentIndex(GripIndex) != WristIndex)
	{
		return;
	}
	const FTransform SocketInGrip = Socket->GetSocketLocalTransform().GetRelativeTransform(Ref.GetRefBonePose()[GripIndex]);
	const FTransform ChangeOfBasis = bUseAnimatedGrip ? SocketInGrip : SocketInGrip.Inverse();
	const FName From = bUseAnimatedGrip ? EquipmentSocket : AnimatedGripBone;
	const FName To = bUseAnimatedGrip ? AnimatedGripBone : EquipmentSocket;
	for (AActor* Item : Weapon->GetSpawnedActors())
	{
		// 卸装、换装或重复收到同一通知时，只有仍挂在本次起点的实体需要切换。
		USceneComponent* Root = IsValid(Item) ? Item->GetRootComponent() : nullptr;
		if (Root && Root->GetAttachParent() == MeshComp && Root->GetAttachSocketName() == From)
		{
			// 原本就装在道具骨上的武器不归旧试作窗口管理；尤其不能在中断回调中把这种武器交还到腕插槽。
			const bool bUsesEquipmentSocket = Definition->ActorToSpawn.ContainsByPredicate([&](const FAOEquipmentSpawnedConfig& Config)
			{
				return Config.AttachSocketName == EquipmentSocket && Config.ActorSpawnedClass == Item->GetClass();
			});
			if (!bUsesEquipmentSocket)
			{
				continue;
			}
			const FTransform Relative = Root->GetRelativeTransform() * ChangeOfBasis;
			if (Root->AttachToComponent(MeshComp, FAttachmentTransformRules::KeepRelativeTransform, To))
			{
				Root->SetRelativeTransform(Relative);
			}
		}
	}
}
