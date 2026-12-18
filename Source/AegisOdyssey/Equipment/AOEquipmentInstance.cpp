// Fill out your copyright notice in the Description page of Project Settings.

#include "AOEquipmentInstance.h"

#include "AOEquipmentDefinition.h"
#include "AOWeaponManagerComponent.h"
#include "NativeGameplayTags.h"
#include "Abilities/GameplayAbility.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "GameplayPrediction.h"
#include "AegisOdyssey/AbilitySystem/Abilities/GA_PlayAnimationMontage.h"
#include "AegisOdyssey/Character/AOCharacter.h"
#include "AegisOdyssey/Character/AOExtPawnComponent.h"
#include "AegisOdyssey/Equipment/Features/AOEquipmentFeatureAction.h"
#include "AegisOdyssey/Inventory/AOInventoryComponent.h"
#include "AegisOdyssey/Inventory/Fragments/AOFragment_EquipAnimation.h"
#include "AegisOdyssey/Items/AOItem.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AOEquipmentInstance)

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_Ability_Input_PlayEquipMontage, "Ability.Input.PlayEquipMontage");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_Ability_Input_PlayUnEquipMontage, "Ability.Input.PlayUnEquipMontage");

UAOEquipmentInstance::UAOEquipmentInstance(const FObjectInitializer& ObjectInitializer)
{
	QuickBarUse = EAOQuickBarUse::Held;
}

void UAOEquipmentInstance::GetLifetimeReplicatedProps(TArray<class FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ThisClass, Instigator);
	DOREPLIFETIME(ThisClass, SpawnedActors);
}

UWorld* UAOEquipmentInstance::GetWorld() const
{
	if (APawn* OwningPawn = GetPawn())
	{
		return OwningPawn->GetWorld();
	}

	return nullptr;
}

APawn* UAOEquipmentInstance::GetPawn() const
{
	return Cast<APawn>(GetRuntimeOwnerActor());
}

APawn* UAOEquipmentInstance::GetTypedPawn(TSubclassOf<APawn> PawnType) const
{
	if (UClass* ActualPawnType = PawnType)
	{
		if (AActor* ResolvedRuntimeOwnerActor = GetRuntimeOwnerActor())
		{
			if (ResolvedRuntimeOwnerActor->IsA(ActualPawnType))
			{
				return Cast<APawn>(ResolvedRuntimeOwnerActor);
			}
		}
	}

	return nullptr;
}

void UAOEquipmentInstance::SpawnEquipmentActors(const TArray<FAOEquipmentSpawnedConfig> SpawnConfigList)
{
	// 由权威角色逐件生成装备并关闭拾取碰撞；找到实际显示网格后换算握点和腕位。挂点无效则清理该实体，成功的实体加入复制列表。
	if (APawn* OwningPawn = GetPawn())
	{
		if (!OwningPawn->HasAuthority())
		{
			return;
		}

		AAOCharacter* AOCharacter = Cast<AAOCharacter>(OwningPawn);
		if (AOCharacter == nullptr)
		{
			return;
		}

		for (const FAOEquipmentSpawnedConfig& SpawnConfig : SpawnConfigList)
		{
			AAOItem* NewActor = GetWorld()->SpawnActorDeferred<AAOItem>(SpawnConfig.ActorSpawnedClass, FTransform::Identity, OwningPawn);
			if (NewActor == nullptr)
			{
				continue;
			}

			UGameplayStatics::FinishSpawningActor(NewActor, FTransform::Identity);
			NewActor->SetActorEnableCollision(false);

			USceneComponent* AttachTarget = AOCharacter->GetEquipmentAttachTargetByTag(SpawnConfig.SpawnedMeshTag);
			if (AttachTarget == nullptr)
			{
				NewActor->Destroy();
				continue;
			}

			FTransform Attachment = SpawnConfig.SpawnedTransform;
			const UAOEquipmentDefinition* Definition = Cast<UAOEquipmentDefinition>(GetItemCDO());
			if (Definition && !Definition->RightGripWristOffset.IsNearlyZero())
			{
				// 装备偏移按静止握位标定。将腕部位移反算到挂点，随后动画仍可独立转动或纵向滑动道具骨。
				const USkeletalMeshComponent* CharacterMesh = Cast<USkeletalMeshComponent>(AttachTarget);
				if (const USkeletalMesh* Mesh = CharacterMesh ? CharacterMesh->GetSkeletalMeshAsset() : nullptr)
				{
					const USkeletalMeshSocket* Socket = CharacterMesh->GetSocketByName(SpawnConfig.AttachSocketName);
					const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
					const int32 Wrist = Ref.FindBoneIndex(TEXT("hand_r"));
					const int32 Bone = Ref.FindBoneIndex(Socket ? Socket->BoneName : SpawnConfig.AttachSocketName);
					if (Wrist != INDEX_NONE && Bone != INDEX_NONE && (Bone == Wrist || Ref.GetParentIndex(Bone) == Wrist))
					{
						FTransform MountInWrist = Socket ? Socket->GetSocketLocalTransform() : FTransform::Identity;
						if (Bone != Wrist)
						{
							MountInWrist *= Ref.GetRefBonePose()[Bone];
						}
						Attachment.AddToTranslation(MountInWrist.InverseTransformVector(-Definition->RightGripWristOffset));
					}
				}
			}
			const FName GripName = SpawnConfig.ItemGripSocketName;
			if (!GripName.IsNone())
			{
				UMeshComponent* GripMesh = NewActor->DefaultStaticMesh;
				if (!GripMesh || !GripMesh->DoesSocketExist(GripName))
				{
					GripMesh = NewActor->DefaultSkeletalMesh;
				}
				if (!GripMesh || !GripMesh->DoesSocketExist(GripName) ||
					!AttachTarget->DoesSocketExist(SpawnConfig.AttachSocketName))
				{
					UE_LOG(LogTemp, Warning, TEXT("Cannot align %s grip '%s' to %s socket '%s'. Check the equipment definition and mesh sockets."),
						*GetNameSafe(NewActor), *GripName.ToString(), *GetNameSafe(AttachTarget), *SpawnConfig.AttachSocketName.ToString());
					NewActor->Destroy();
					continue;
				}

				// Include the mesh component's placement inside the pickup actor. The authored
				// offset places the grip, while its scale still controls the whole equipped item.
				const FTransform GripInActor = GripMesh->GetSocketTransform(GripName).GetRelativeTransform(NewActor->GetActorTransform());
				const FQuat RootRotation = Attachment.GetRotation() * GripInActor.GetRotation().Inverse();
				Attachment.AddToTranslation(-RootRotation.RotateVector(Attachment.GetScale3D() * GripInActor.GetLocation()));
				Attachment.SetRotation(RootRotation);
			}

			NewActor->SetActorRelativeTransform(Attachment);
			// 穿戴物从实际挂接点取得姿势来源。挂接失败时回收实体，避免留下脱离角色的模型。
			if (!NewActor->AttachToComponent(AttachTarget, FAttachmentTransformRules::KeepRelativeTransform, SpawnConfig.AttachSocketName))
			{
				NewActor->Destroy();
				continue;
			}
			NewActor->InitializeActorSpawnConfig();
			SpawnedActors.AddUnique(NewActor);
		}
	}
}

void UAOEquipmentInstance::DestoryEquipmentActors()
{
	for (AActor* Actor : SpawnedActors)
	{
		if (Actor != nullptr)
		{
			Actor->Destroy();
		}
	}

	SpawnedActors.Reset();
}

void UAOEquipmentInstance::OnEquiped(APawn* OwnerPawn)
{
	ApplyEquipmentFeatureActions(OwnerPawn);
	PlayEquipAnimation(OwnerPawn);
}

void UAOEquipmentInstance::OnUnEquiped(APawn* OwnerPawn)
{
	PlayUnEquipAnimation(OwnerPawn);
	RemoveEquipmentFeatureActions(OwnerPawn);
}

bool UAOEquipmentInstance::CanUseFromInventory(const FAOInventoryEntry& InventoryEntry, APawn* UserPawn) const
{
	return Super::CanUseFromInventory(InventoryEntry, UserPawn) && GetPawn() == UserPawn &&
		Cast<UAOEquipmentDefinition>(GetItemCDO()) && UserPawn->FindComponentByClass<UAOWeaponManagerComponent>();
}

void UAOEquipmentInstance::BeginHeldUse(APawn* UserPawn)
{
	if (UserPawn->HasAuthority())
	{
		UserPawn->FindComponentByClass<UAOWeaponManagerComponent>()->Equip(*this);
	}
	else
	{
		OnEquiped(UserPawn);
	}
	Super::BeginHeldUse(UserPawn);
}

void UAOEquipmentInstance::EndHeldUse(APawn* UserPawn)
{
	if (UserPawn->HasAuthority())
	{
		if (UAOWeaponManagerComponent* Weapons = UserPawn->FindComponentByClass<UAOWeaponManagerComponent>())
		{
			Weapons->Unequip(*this);
		}
	}
	else
	{
		OnUnEquiped(UserPawn);
	}
	Super::EndHeldUse(UserPawn);
}

void UAOEquipmentInstance::OnRep_Instigator()
{
}

void UAOEquipmentInstance::OnRep_SpawnedActors()
{
	for (AActor* SpawnedActor : SpawnedActors)
	{
		AAOItem* ItemActor = Cast<AAOItem>(SpawnedActor);
		if (ItemActor == nullptr)
		{
			continue;
		}

		ItemActor->DisableEquippedPresentationCollision();
		ItemActor->SetActorEnableCollision(false);
	}
}

void UAOEquipmentInstance::ApplyEquipmentFeatureActions(APawn* OwnerPawn)
{
	if (!ActiveFeatureActionRuntimeData.IsEmpty())
	{
		return;
	}

	UAOEquipmentDefinition* EquipmentDefinition = Cast<UAOEquipmentDefinition>(GetItemCDO());
	if (OwnerPawn == nullptr || EquipmentDefinition == nullptr)
	{
		return;
	}

	const TArray<TObjectPtr<UAOEquipmentFeatureAction>>& FeatureActions = EquipmentDefinition->GetFeatureActionsToGrant();
	ActiveFeatureActionRuntimeData.SetNum(FeatureActions.Num());

	for (int32 ActionIndex = 0; ActionIndex < FeatureActions.Num(); ++ActionIndex)
	{
		if (const UAOEquipmentFeatureAction* FeatureAction = FeatureActions[ActionIndex])
		{
			FeatureAction->ActivateForEquipment(this, OwnerPawn, ActiveFeatureActionRuntimeData[ActionIndex]);
		}
	}
}

void UAOEquipmentInstance::RemoveEquipmentFeatureActions(APawn* OwnerPawn)
{
	UAOEquipmentDefinition* EquipmentDefinition = Cast<UAOEquipmentDefinition>(GetItemCDO());
	if (OwnerPawn == nullptr || EquipmentDefinition == nullptr || ActiveFeatureActionRuntimeData.IsEmpty())
	{
		ActiveFeatureActionRuntimeData.Reset();
		return;
	}

	const TArray<TObjectPtr<UAOEquipmentFeatureAction>>& FeatureActions = EquipmentDefinition->GetFeatureActionsToGrant();
	const int32 ActionCount = FMath::Min(FeatureActions.Num(), ActiveFeatureActionRuntimeData.Num());

	for (int32 ActionIndex = 0; ActionIndex < ActionCount; ++ActionIndex)
	{
		if (const UAOEquipmentFeatureAction* FeatureAction = FeatureActions[ActionIndex])
		{
			FeatureAction->DeactivateForEquipment(this, OwnerPawn, ActiveFeatureActionRuntimeData[ActionIndex]);
		}
	}

	ActiveFeatureActionRuntimeData.Reset();
}

void UAOEquipmentInstance::PlayEquipAnimation(APawn* OwnerPawn)
{
	const UAOEquipmentDefinition* EquipmentDefinition = Cast<UAOEquipmentDefinition>(GetItemCDO());
	if (EquipmentDefinition == nullptr)
	{
		return;
	}

	const UAOFragment_EquipAnimation* EquipAnimation = EquipmentDefinition->FindFragmentByClass<UAOFragment_EquipAnimation>();
	if (EquipAnimation == nullptr || EquipAnimation->EquipMontage == nullptr)
	{
		return;
	}

	TryPlayEquipmentAnimation(OwnerPawn, EquipAnimation->EquipMontage, TAG_Ability_Input_PlayEquipMontage);
}

void UAOEquipmentInstance::PlayUnEquipAnimation(APawn* OwnerPawn)
{
	const UAOEquipmentDefinition* EquipmentDefinition = Cast<UAOEquipmentDefinition>(GetItemCDO());
	if (EquipmentDefinition == nullptr)
	{
		return;
	}

	const UAOFragment_EquipAnimation* EquipAnimation = EquipmentDefinition->FindFragmentByClass<UAOFragment_EquipAnimation>();
	if (EquipAnimation == nullptr || EquipAnimation->UnEquipMontage == nullptr)
	{
		return;
	}

	TryPlayEquipmentAnimation(OwnerPawn, EquipAnimation->UnEquipMontage, TAG_Ability_Input_PlayUnEquipMontage);
}

void UAOEquipmentInstance::TryPlayEquipmentAnimation(APawn* OwnerPawn, UAnimMontage* MontageToPlay, const FGameplayTag& AbilityInputTag) const
{
	if (MontageToPlay == nullptr || !AbilityInputTag.IsValid())
	{
		return;
	}

	AAOCharacter* AOCharacter = Cast<AAOCharacter>(OwnerPawn);
	if (AOCharacter == nullptr)
	{
		return;
	}

	UAOExtPawnComponent* ExtPawnComponent = AOCharacter->FindComponentByClass<UAOExtPawnComponent>();
	UAbilitySystemComponent* ASC = ExtPawnComponent ? ExtPawnComponent->GetAbilitySystemComponent() : nullptr;
	if (ASC == nullptr)
	{
		return;
	}

	FPlayAnimationMontageTargetData* TargetData = new FPlayAnimationMontageTargetData();
	TargetData->DataMontage = MontageToPlay;

	FGameplayAbilityTargetDataHandle TargetDataHandle;
	TargetDataHandle.Data.Add(TSharedPtr<FGameplayAbilityTargetData>(TargetData));

	FGameplayEventData EventData;
	EventData.EventTag = AbilityInputTag;
	EventData.TargetData = TargetDataHandle;

	UAbilitySystemBlueprintLibrary::SendGameplayEventToActor(AOCharacter, AbilityInputTag, EventData);
}
