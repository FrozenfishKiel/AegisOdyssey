// Fill out your copyright notice in the Description page of Project Settings.

#include "AOChest.h"

#include "AOContainerInventoryComponent.h"
#include "AegisOdyssey/AOLogChannels.h"
#include "AegisOdyssey/Interaction/AOInteractionSessionComponent.h"
#include "AegisOdyssey/Interaction/InteractionStatics.h"
#include "AegisOdyssey/Interaction/Session/AOContainerInteractionSessionModel.h"
#include "AegisOdyssey/Inventory/AOInventoryComponent.h"
#include "AegisOdyssey/Inventory/AOInventoryStatics.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/PlayerController.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AOChest)

AAOChest::AAOChest()
	: Super(TEXT("InteractionBounds"), UBoxComponent::StaticClass(), TEXT("ChestMesh"))
{
	// 原箱子的子对象名和类型都不变，已有蓝图与场景实例的偏移、碰撞和库存设置继续生效。
	InteractionBounds = CastChecked<UBoxComponent>(GetRootComponent());
	ChestMesh = Appearance;
	ChestInventory = CreateDefaultSubobject<UAOContainerInventoryComponent>(TEXT("ChestInventory"));
}

void AAOChest::BeginPlay()
{
	// 等容器组件按 NumSlots 建好服务端槽位，并完成箱子蓝图的 BeginPlay，再向槽位投放物资。
	Super::BeginPlay();
	// 未配置时沿用箱中原有的内容。客户端从库存复制取得最终数量。
	if (!HasAuthority() || InitialContents.IsEmpty())
	{
		return;
	}

	// 移出清单后，本实例只尝试一次。即使库存拒绝条目，重新开箱或再次进入场景也不会触发补发。
	// 记录失败箱子的路径，便于关卡作者检查条目和槽位数。
	FAOInventoryReceiveBatch Batch;
	Batch.DefinitionEntries = MoveTemp(InitialContents);
	if (!ChestInventory->TryAddInventoryBatch(Batch))
	{
		UE_LOG(LogAegisOdysseyInventory, Warning, TEXT("Chest %s could not receive its initial contents."), *GetPathName());
	}
}

FText AAOChest::GetContainerTitle() const
{
	// 面板读取同一份对象描述。未配置专名时使用建筑物品名，库存增减不会改变标题。
	FInteractionOption Description;
	DescribeBuilding(Description);
	return Description.TargetName;
}

void AAOChest::DescribeBuilding(FInteractionOption& Option) const
{
	// 建筑定义提供物品图标和通用名称。单个场景箱可覆写名称，操作动词不参与名称解析。
	Super::DescribeBuilding(Option);
	for (const auto& Entry : InteractionOptions)
	{
		if (!Entry.TargetName.IsEmpty())
		{
			Option.TargetName = Entry.TargetName;
			break;
		}
	}
	if (Option.TargetName.IsEmpty()) Option.TargetName = NSLOCTEXT("Inventory", "Chest", "箱子");
}

void AAOChest::GatherInteractionOptions(FInteractionOptionBuilder& OptionBuilder)
{
	// 销毁中不再开放旧库存。打开操作保留蓝图的面板，移除操作沿用建筑的权限和长按时长。
	if (IsRemovalInProgress() || IsActorBeingDestroyed()) return;
	for (FInteractionOption Option : InteractionOptions)
	{
		if (Option.InteractionWidgetClass.IsNull()) continue;
		DescribeBuilding(Option);
		if (Option.Text.IsEmpty()) Option.Text = NSLOCTEXT("Interaction", "Open", "打开");
		Option.ActionTag = UInteractionStatics::GetContainerAction(Option);
		OptionBuilder.AddInteractionOption(Option);
	}
	Super::GatherInteractionOptions(OptionBuilder);
}

bool AAOChest::CanExecuteInteraction(const FGameplayTag& Action, const FGameplayEventData& EventData) const
{
	// 移除资格与其他建筑一致。查看库存只接受本箱配置的操作，不能按列表行号打开别的面板。
	if (IsRemovalAction(Action)) return Super::CanExecuteInteraction(Action, EventData);
	return HasAuthority() && !IsRemovalInProgress() && !IsActorBeingDestroyed() && ChestInventory
		&& IsValid(Cast<APawn>(EventData.Instigator.Get()))
		&& UInteractionStatics::FindContainerAction(InteractionOptions, Action) != nullptr;
}

bool AAOChest::ExecuteInteraction(const FGameplayTag& Action, const FGameplayEventData& EventData)
{
	// 移除由建筑结算。开箱先复查本箱状态，再把库存和选中的操作交给查看者的会话。
	if (IsRemovalAction(Action)) return Super::ExecuteInteraction(Action, EventData);
	if (!CanExecuteInteraction(Action, EventData)) return false;
	const auto* Option = UInteractionStatics::FindContainerAction(InteractionOptions, Action);
	return Option && UAOInteractionSessionComponent::OpenContainerFor(
		Cast<APawn>(EventData.Instigator.Get()), ChestInventory, *Option);
}

void AAOChest::OnBuildingRemoved()
{
	// 按当前目标关闭所有查看者的会话，已经换到其他箱子的人不受影响。
	UAOInteractionSessionComponent::CloseSessionsForActor(this);
}

bool AAOChest::CanInventoryAccessChest(const UAOInventoryComponent* InventoryComponent) const
{
	if (InventoryComponent == nullptr)
	{
		return false;
	}

	return IsInventoryOwnedByActiveSessionParticipant(InventoryComponent);
}

bool AAOChest::IsInventoryOwnedByActiveSessionParticipant(const UAOInventoryComponent* InventoryComponent) const
{
	// 跨容器转移必须来自仍在查看本箱的玩家。与开箱相同，只读控制器上实际安装的会话组件。
	const auto* Pawn = IsValid(InventoryComponent) ? Cast<APawn>(InventoryComponent->GetOwner()) : nullptr;
	const auto* Player = IsValid(Pawn) ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	const auto* SessionComponent = Player ? Player->FindComponentByClass<UAOInteractionSessionComponent>() : nullptr;
	const UAOContainerInteractionSessionModel* ContainerSessionModel =
		SessionComponent != nullptr ? SessionComponent->GetCurrentContainerSessionModel() : nullptr;
	return ContainerSessionModel != nullptr && ContainerSessionModel->GetInteractableActor() == this;
}

bool AAOChest::TransferChestSlotToInventorySlot(UAOInventoryComponent* ExternalInventory, int32 ChestSlotIndex, int32 ExternalSlotIndex)
{
	if (!ChestInventory || !ExternalInventory)
	{
		return false;
	}

	if (!CanInventoryAccessChest(ExternalInventory))
	{
		return false;
	}

	return UAOInventoryComponent::ExecuteExchangeRequest(ChestInventory, ChestSlotIndex, ExternalInventory, ExternalSlotIndex);
}

bool AAOChest::TransferInventorySlotToChestSlot(UAOInventoryComponent* ExternalInventory, int32 ExternalSlotIndex, int32 ChestSlotIndex)
{
	if (!ChestInventory || !ExternalInventory)
	{
		return false;
	}

	if (!CanInventoryAccessChest(ExternalInventory))
	{
		return false;
	}

	return UAOInventoryComponent::ExecuteExchangeRequest(ExternalInventory, ExternalSlotIndex, ChestInventory, ChestSlotIndex);
}

bool AAOChest::TransferChestSlotToInventoryComponent(
	UAOInventoryComponent* TargetInventoryComponent,
	int32 ChestSlotIndex,
	int32 TargetSlotIndex)
{
	if (!ChestInventory || !TargetInventoryComponent)
	{
		return false;
	}

	return UAOInventoryComponent::ExecuteExchangeRequest(ChestInventory, ChestSlotIndex, TargetInventoryComponent, TargetSlotIndex);
}

bool AAOChest::TransferItemToInteractorInventory(APawn* InteractingPawn, int32 ChestSlotIndex, int32 TargetSlotIndex)
{
	if (!HasAuthority() || !InteractingPawn || !ChestInventory)
	{
		return false;
	}

	const FAOInventoryEntry* ChestEntry = ChestInventory->GetInventoryEntryAtSlot(ChestSlotIndex);
	if (ChestEntry == nullptr || ChestEntry->Instance == nullptr || ChestEntry->StackCount <= 0)
	{
		return false;
	}

	TArray<UAOInventoryComponent*> InventoryComponents;
	UAOInventoryStatics::AppendInventoryComponentsFromActor(InteractingPawn, InventoryComponents);
	if (InventoryComponents.IsEmpty())
	{
		return false;
	}

	FAOInventoryReceiveBatch ReceiveBatch;
	FAOInventoryInstanceEntry& InstanceEntry = ReceiveBatch.InstanceEntries.AddDefaulted_GetRef();
	InstanceEntry.Count = 1;
	InstanceEntry.ItemInstance = ChestEntry->Instance;

	for (UAOInventoryComponent* InventoryComponent : InventoryComponents)
	{
		if (InventoryComponent == nullptr || !InventoryComponent->CanFullyAcceptInventoryBatch(ReceiveBatch))
		{
			continue;
		}

		const int32 ResolvedTargetSlotIndex = InventoryComponent->FindAvaliableSlot(ChestEntry->Instance, 1);
		if (ResolvedTargetSlotIndex == INDEX_NONE)
		{
			continue;
		}

		return TransferChestSlotToInventoryComponent(InventoryComponent, ChestSlotIndex, ResolvedTargetSlotIndex);
	}

	return false;
}

UAOInventoryComponent* AAOChest::GetInventoryComponent()
{
	return ChestInventory;
}
