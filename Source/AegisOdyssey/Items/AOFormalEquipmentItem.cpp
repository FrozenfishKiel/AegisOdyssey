// Fill out your copyright notice in the Description page of Project Settings.

#include "AOFormalEquipmentItem.h"

#include "AegisOdyssey/Equipment/Formal/AOFormalEquipmentDefinition.h"
#include "Components/SkeletalMeshComponent.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AOFormalEquipmentItem)

void AAOFormalEquipmentItem::SetFormalEquipmentDefinition(TSubclassOf<UAOFormalEquipmentDefinition> InFormalEquipmentDefinition)
{
	// 正式装备仍然复用通用世界装备物的底层拾取翻译逻辑。
	SetEquipmentDefinition(InFormalEquipmentDefinition);
}

TSubclassOf<UAOFormalEquipmentDefinition> AAOFormalEquipmentItem::GetFormalEquipmentDefinition() const
{
	return TSubclassOf<UAOFormalEquipmentDefinition>(GetEquipmentDefinition());
}

void AAOFormalEquipmentItem::InitializeActorSpawnConfig()
{
	// 先关闭拾取碰撞。只共享骨骼姿势，衣片仍由各自网格的衣物资产驱动。
	Super::InitializeActorSpawnConfig();
	if (bFollowCharacterPose && DefaultSkeletalMesh)
	{
		DefaultSkeletalMesh->SetLeaderPoseComponent(Cast<USkeletalMeshComponent>(GetRootComponent()->GetAttachParent()));
	}
}

void AAOFormalEquipmentItem::OnRep_AttachmentReplication()
{
	// 父类先还原挂接关系。姿势来源不会随 Actor 自动复制，也不能假设库存实例先于实体到达。
	Super::OnRep_AttachmentReplication();
	if (GetRootComponent() && GetRootComponent()->GetAttachParent())
	{
		InitializeActorSpawnConfig();
	}
	else if (bFollowCharacterPose && DefaultSkeletalMesh)
	{
		DefaultSkeletalMesh->SetLeaderPoseComponent(nullptr);
	}
}
