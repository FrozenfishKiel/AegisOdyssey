// Fill out your copyright notice in the Description page of Project Settings.


#include "AOItem.h"

#include "AegisOdyssey/Interaction/PickUpable.h"
#include "AegisOdyssey/Inventory/AOInventoryStatics.h"
#include "AegisOdyssey/Inventory/Fragments/AOFragment_InventoryIcon.h"
#include "Engine/Texture2D.h"
#include "NativeGameplayTags.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AOItem)

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_WorldItemPickup, "Interaction.Pickup");

AAOItem::AAOItem()
{
	PrimaryActorTick.bCanEverTick = true;

	PickUpBox = CreateDefaultSubobject<UBoxComponent>("PickUpBox");
	SetRootComponent(PickUpBox);

	DefaultStaticMesh = CreateDefaultSubobject<UStaticMeshComponent>("DefaultStaticMesh");
	DefaultStaticMesh->SetupAttachment(PickUpBox);

	DefaultSkeletalMesh = CreateDefaultSubobject<USkeletalMeshComponent>("DefaultSkeletalMesh");
	DefaultSkeletalMesh->SetupAttachment(PickUpBox);

	bReplicates = true;
}

void AAOItem::BeginPlay()
{
	Super::BeginPlay();
}

void AAOItem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
}

void AAOItem::GatherInteractionOptions(FInteractionOptionBuilder& OptionBuilder)
{
	// 使用和提交一致的接收批次。模板、掉落实例和整批拾取都尊重现有堆叠、槽位及净重预检。
	if (bPickupClaimed) return;
	TScriptInterface<IPickUpable> Pickup(this);
	FAOInventoryReceiveBatch Batch;
	if (!UPickUpableStatics::BuildInventoryReceiveBatchFromPickup(Pickup, Batch) || Batch.IsEmpty()) return;
	FInteractionOption PickupOption = Option;
	PickupOption.ActionTag = TAG_WorldItemPickup;
	PickupOption.TargetName = Option.Text;
	PickupOption.Text = NSLOCTEXT("Interaction", "Pickup", "拾取");
	// 单一物品取定义上的名称和图标。混合批次保留场景作者给整组起的名字。
	if (Batch.DefinitionEntries.Num() + Batch.InstanceEntries.Num() == 1)
	{
		const auto* Definition = Batch.DefinitionEntries.IsEmpty()
			? Batch.InstanceEntries[0].ItemInstance->GetItemCDO()
			: Batch.DefinitionEntries[0].ItemDefinitionClass.GetDefaultObject();
		if (Definition)
		{
			if (!Definition->DisplayName.IsNone()) PickupOption.TargetName = FText::FromName(Definition->DisplayName);
			if (const auto* Art = Definition->FindFragmentByClass<UAOFragment_InventoryIcon>())
				PickupOption.Icon = Cast<UTexture2D>(Art->Brush.GetResourceObject());
		}
	}
	// 整批能合堆且负重允许时，满槽仍可拾取。只因超重被拒时保留容量提示。
	bool bOverweight = false;
	if (!UAOInventoryStatics::CanActorFullyAcceptInventoryBatch(OptionBuilder.GetInstigator(), Batch, &bOverweight))
	{
		PickupOption.DisabledReason = bOverweight ? NSLOCTEXT("Interaction", "NoCapacity", "容量不足")
			: NSLOCTEXT("Interaction", "BackpackFull", "背包已满");
	}
	OptionBuilder.AddInteractionOption(PickupOption);
}

void AAOItem::CustomizeInteractionEventData(const FGameplayTag& InteractionEventTag, FGameplayEventData& InOutEventData)
{
	IInteractableTarget::CustomizeInteractionEventData(InteractionEventTag, InOutEventData);
}

bool AAOItem::ExecuteInteraction(const FGameplayTag& InteractionEventTag, const FGameplayEventData& EventData)
{
	// 只受理原拾取请求。服务器交给库存最终提交，容量在扫描后变化时仍能安全拒绝。
	const AActor* InstigatorActorConst = Cast<AActor>(EventData.Instigator.Get());
	AActor* InstigatorActor = const_cast<AActor*>(InstigatorActorConst);
	if (!HasAuthority() || !InstigatorActor || InteractionEventTag != TAG_WorldItemPickup)
	{
		return false;
	}

	// 入库通知可能在世界物销毁前重入。先标记领取，提交失败时解除以便下一次重试。
	if (bPickupClaimed)
	{
		return true;
	}
	bPickupClaimed = true;

	TScriptInterface<IPickUpable> PickUpable(this);
	bool bAddedToInventory = false;
	UPickUpableStatics::TryAddPickupToActorInventories(InstigatorActor, PickUpable, bAddedToInventory);

	if (bAddedToInventory)
	{
		Destroy();
		return true;
	}

	bPickupClaimed = false;
	return false;
}

FInventoryPickUp AAOItem::GetPickUpInventory() const
{
	return StaticInventory;
}

void AAOItem::DisableEquippedPresentationCollision()
{
	SetActorEnableCollision(false);

	if (PickUpBox != nullptr)
	{
		PickUpBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}

	if (DefaultStaticMesh != nullptr)
	{
		DefaultStaticMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		DefaultStaticMesh->SetGenerateOverlapEvents(false);
	}

	if (DefaultSkeletalMesh != nullptr)
	{
		DefaultSkeletalMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		DefaultSkeletalMesh->SetGenerateOverlapEvents(false);
	}
}
