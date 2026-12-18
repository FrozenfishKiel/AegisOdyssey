#include "AegisOdyssey/Equipment/Formal/AOFormalEquipmentManagerComponent.h"

#include "AegisOdyssey/AOGameplayTags.h"
#include "AegisOdyssey/AbilitySystem/AOAbilitySet.h"
#include "AegisOdyssey/AbilitySystem/AOAbilitySystem.h"
#include "AegisOdyssey/Character/AOExtPawnComponent.h"
#include "AegisOdyssey/Equipment/Formal/AOFormalEquipmentDefinition.h"
#include "AegisOdyssey/Equipment/Formal/AOFormalEquipmentInstance.h"
#include "AegisOdyssey/Equipment/Formal/AOFormalEquipmentSlotInventoryComponent.h"
#include "AegisOdyssey/Inventory/AOBackPackComponent.h"
#include "AegisOdyssey/Inventory/AOInventoryComponent.h"
#include "Components/GameFrameworkComponentManager.h"
#include "Net/UnrealNetwork.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AOFormalEquipmentManagerComponent)

const FName UAOFormalEquipmentManagerComponent::NAME_ActorFeatureName("FormalEquipment");

UAOFormalEquipmentManagerComponent::UAOFormalEquipmentManagerComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetIsReplicatedByDefault(true);
}

bool UAOFormalEquipmentManagerComponent::EquipInMatchingSlot(UAOFormalEquipmentInstance& Item)
{
	const UAOFormalEquipmentDefinition* Definition = Item.GetFormalEquipmentDefinition();
	if (Definition)
	{
		const int32 Index = FormalEquipmentSlots.IndexOfByPredicate([Definition](const FAOFormalEquipmentSlotEntry& Slot)
		{
			return Slot.SlotType == Definition->GetFormalSlotType();
		});
		return RequestEquipInventoryItemToSlot(&Item, Index);
	}
	return false;
}

bool UAOFormalEquipmentManagerComponent::IsValidFormalSlotIndex(int32 SlotIndex) const
{
	return FormalEquipmentSlots.IsValidIndex(SlotIndex);
}

EAOFormalEquipmentSlotType UAOFormalEquipmentManagerComponent::GetFormalSlotTypeByIndex(int32 SlotIndex) const
{
	if (!IsValidFormalSlotIndex(SlotIndex))
	{
		return EAOFormalEquipmentSlotType::None;
	}

	return FormalEquipmentSlots[SlotIndex].SlotType;
}

bool UAOFormalEquipmentManagerComponent::CanAcceptInventoryItemForFormalSlot(const UAOInventoryItemInstance* InventoryItemInstance, int32 SlotIndex) const
{
	if (!IsValidFormalSlotIndex(SlotIndex))
	{
		return false;
	}

	// 这里只认“正式装备实例”，从根上挡掉武器、消耗品、材料等非正式装备来源物。
	const UAOFormalEquipmentInstance* FormalEquipmentInstance = ResolveFormalEquipmentInstance(InventoryItemInstance);
	if (FormalEquipmentInstance == nullptr)
	{
		return false;
	}

	const UAOFormalEquipmentDefinition* FormalEquipmentDefinition = FormalEquipmentInstance->GetFormalEquipmentDefinition();
	if (FormalEquipmentDefinition == nullptr)
	{
		return false;
	}

	return FormalEquipmentDefinition->GetFormalSlotType() == FormalEquipmentSlots[SlotIndex].SlotType;
}

bool UAOFormalEquipmentManagerComponent::RequestEquipInventoryItemToSlot(UAOInventoryItemInstance* InventoryItemInstance, int32 SlotIndex)
{
	if (!CanAcceptInventoryItemForFormalSlot(InventoryItemInstance, SlotIndex))
	{
		return false;
	}

	// 服务端持权时直接执行；
	// 客户端只负责把已经通过本地基础校验的请求转发给服务端。
	if (GetOwner() && GetOwner()->HasAuthority())
	{
		return EquipInventoryItemToSlot(InventoryItemInstance, SlotIndex);
	}

	ServerRequestEquipInventoryItemToSlot(InventoryItemInstance, SlotIndex);
	return true;
}

bool UAOFormalEquipmentManagerComponent::EquipInventoryItemToSlot(UAOInventoryItemInstance* InventoryItemInstance, int32 SlotIndex)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !CanAcceptInventoryItemForFormalSlot(InventoryItemInstance, SlotIndex))
	{
		return false;
	}

	// 正式装备的来源必须是“库存里当前真实存在的那件实例”。
	// 所以这里先反查它现在到底属于哪个库存容器、哪个槽位，
	// 再统一交给库存交换主链去处理迁移与替换。
	UAOInventoryComponent* OwningInventory = FindOwningInventoryContainingItem(InventoryItemInstance);
	UAOFormalEquipmentSlotInventoryComponent* FormalInventory = GetOwner()->FindComponentByClass<UAOFormalEquipmentSlotInventoryComponent>();
	if (OwningInventory == nullptr || FormalInventory == nullptr)
	{
		return false;
	}

	const int32 InventorySlotIndex = OwningInventory->FindInventorySlotIndexFromInstance(InventoryItemInstance);
	if (InventorySlotIndex == INDEX_NONE)
	{
		return false;
	}

	return UAOInventoryComponent::ExecuteExchangeRequest(OwningInventory, InventorySlotIndex, FormalInventory, SlotIndex);
}

bool UAOFormalEquipmentManagerComponent::RequestUnequipFormalSlot(int32 SlotIndex)
{
	if (!IsValidFormalSlotIndex(SlotIndex))
	{
		return false;
	}

	if (GetOwner() != nullptr && GetOwner()->HasAuthority())
	{
		return UnequipFormalSlot(SlotIndex);
	}

	ServerRequestUnequipFormalSlot(SlotIndex);
	return true;
}

bool UAOFormalEquipmentManagerComponent::UnequipFormalSlot(int32 SlotIndex)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !IsValidFormalSlotIndex(SlotIndex))
	{
		return false;
	}

	FAOFormalEquipmentSlotEntry& SlotEntry = FormalEquipmentSlots[SlotIndex];
	if (SlotEntry.EquippedInstance == nullptr)
	{
		return false;
	}

	UAOFormalEquipmentSlotInventoryComponent* FormalInventory = GetOwner()->FindComponentByClass<UAOFormalEquipmentSlotInventoryComponent>();
	UAOBackPackComponent* BackPackComponent = GetOwner()->FindComponentByClass<UAOBackPackComponent>();
	if (FormalInventory == nullptr || BackPackComponent == nullptr)
	{
		return false;
	}

	// 正式装备槽右键卸下的首版规则很明确：
	// 不是回发到某个历史来源槽，而是回到角色“库存”的主接收容器。
	const int32 TargetInventorySlotIndex = BackPackComponent->FindAvaliableSlot(SlotEntry.EquippedInstance, 1);
	if (TargetInventorySlotIndex == INDEX_NONE)
	{
		return false;
	}

	return UAOInventoryComponent::ExecuteExchangeRequest(FormalInventory, SlotIndex, BackPackComponent, TargetInventorySlotIndex);
}

void UAOFormalEquipmentManagerComponent::SyncFormalEquipmentFromInventoryProjection(const TArray<FAOInventoryEntry>& Slots)
{
	// 只处理服务端已提交的完整快照。客户端直接接收复制的槽位和装备实体。
	if (!GetOwner() || !GetOwner()->HasAuthority() || Slots.Num() < FormalEquipmentSlots.Num())
	{
		return;
	}

	for (int32 SlotIndex = 0; SlotIndex < FormalEquipmentSlots.Num(); ++SlotIndex)
	{
		FAOFormalEquipmentSlotEntry& SlotEntry = FormalEquipmentSlots[SlotIndex];
		UAOInventoryItemInstance* Item = Slots[SlotIndex].Instance;
		// 错槽和重复通知都保留原实例，避免重新授予属性或打断正在模拟的布料。
		if (SlotEntry.EquippedInstance == Item || (Item && !CanAcceptInventoryItemForFormalSlot(Item, SlotIndex)))
		{
			continue;
		}

		ReleaseSlot(SlotEntry);
		if (!Item)
		{
			continue;
		}

		// 校验已确保定义与槽位匹配。先记录穿戴，再按定义生成实体，纯外观装备不依赖能力系统。
		UAOFormalEquipmentInstance* IncomingInstance = CastChecked<UAOFormalEquipmentInstance>(Item);
		SlotEntry.EquippedInstance = IncomingInstance;
		const UAOFormalEquipmentDefinition* Definition = IncomingInstance->GetFormalEquipmentDefinition();
		IncomingInstance->SpawnEquipmentActors(Definition->ActorToSpawn);
		if (UAOAbilitySystem* AbilitySystem = GetAbilitySystemComponent())
		{
			for (const TObjectPtr<UAOAbilitySet>& AbilitySet : Definition->GetAbilitySetsToGrant())
			{
				if (AbilitySet)
				{
					AbilitySet->GiveToAbilitySystem(AbilitySystem, &SlotEntry.GrantedHandles, IncomingInstance);
				}
			}
		}
	}
}

void UAOFormalEquipmentManagerComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// 角色退出可能没有最后一次库存通知。由生成实体的服务端逐槽释放，再交给父类拆除组件。
	if (GetOwner() && GetOwner()->HasAuthority())
	{
		for (FAOFormalEquipmentSlotEntry& SlotEntry : FormalEquipmentSlots)
		{
			ReleaseSlot(SlotEntry);
		}
	}
	Super::EndPlay(EndPlayReason);
}

void UAOFormalEquipmentManagerComponent::BeginPlay()
{
	Super::BeginPlay();
	ensure(TryToChangeInitState(AOGameplayTags::InitState_Spawned));
	CheckDefaultInitialization();
}

void UAOFormalEquipmentManagerComponent::OnRegister()
{
	Super::OnRegister();
	RegisterInitStateFeature();
}

void UAOFormalEquipmentManagerComponent::GetLifetimeReplicatedProps(TArray<class FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ThisClass, FormalEquipmentSlots);
}

void UAOFormalEquipmentManagerComponent::OnActorInitStateChanged(const FActorInitStateChangedParams& Params)
{
	IGameFrameworkInitStateInterface::OnActorInitStateChanged(Params);
}

void UAOFormalEquipmentManagerComponent::HandleChangeInitState(UGameFrameworkComponentManager* Manager, FGameplayTag CurrentState, FGameplayTag DesiredState)
{
	if (CurrentState == AOGameplayTags::InitState_DataInitialized && DesiredState == AOGameplayTags::InitState_GameplayReady)
	{
		// 正式槽是固定五槽，所以初始化时一次性把槽位骨架建好。
		InitializeFormalSlots();
	}
}

void UAOFormalEquipmentManagerComponent::CheckDefaultInitialization()
{
	IGameFrameworkInitStateInterface::CheckDefaultInitialization();

	static const TArray<FGameplayTag> StateChain =
	{
		AOGameplayTags::InitState_Spawned,
		AOGameplayTags::InitState_DataAvailable,
		AOGameplayTags::InitState_DataInitialized,
		AOGameplayTags::InitState_GameplayReady
	};

	ContinueInitStateChain(StateChain);
}

void UAOFormalEquipmentManagerComponent::ServerRequestEquipInventoryItemToSlot_Implementation(UAOInventoryItemInstance* InventoryItemInstance, int32 SlotIndex)
{
	EquipInventoryItemToSlot(InventoryItemInstance, SlotIndex);
}

void UAOFormalEquipmentManagerComponent::ServerRequestUnequipFormalSlot_Implementation(int32 SlotIndex)
{
	UnequipFormalSlot(SlotIndex);
}

void UAOFormalEquipmentManagerComponent::InitializeFormalSlots()
{
	if (!FormalEquipmentSlots.IsEmpty())
	{
		return;
	}

	// 正式装备栏这一轮明确锁成五个唯一槽。
	// 索引顺序后续也会成为 UI 建槽和库存投影对齐的基础，不要随意调整。
	FormalEquipmentSlots.Reserve(5);
	FormalEquipmentSlots.Add(FAOFormalEquipmentSlotEntry(EAOFormalEquipmentSlotType::Helmet, 0));
	FormalEquipmentSlots.Add(FAOFormalEquipmentSlotEntry(EAOFormalEquipmentSlotType::Armor, 1));
	FormalEquipmentSlots.Add(FAOFormalEquipmentSlotEntry(EAOFormalEquipmentSlotType::Gloves, 2));
	FormalEquipmentSlots.Add(FAOFormalEquipmentSlotEntry(EAOFormalEquipmentSlotType::Necklace, 3));
	FormalEquipmentSlots.Add(FAOFormalEquipmentSlotEntry(EAOFormalEquipmentSlotType::Boots, 4));
}

UAOAbilitySystem* UAOFormalEquipmentManagerComponent::GetAbilitySystemComponent() const
{
	const APawn* OwnerPawn = GetPawn<APawn>();
	if (OwnerPawn == nullptr)
	{
		return nullptr;
	}

	if (const UAOExtPawnComponent* ExtPawnComponent = UAOExtPawnComponent::FindAOExtPawnComponent(OwnerPawn))
	{
		return ExtPawnComponent->GetAOAbilitySystemComponent();
	}

	return nullptr;
}

void UAOFormalEquipmentManagerComponent::ReleaseSlot(FAOFormalEquipmentSlotEntry& SlotEntry)
{
	// 先按来源逐层回收属性。即使能力系统已解绑，也要通过原实例销毁场景实体，再清空穿戴记录。
	// 卸下回包时，库存仍持有原物品实例。
	if (UAOAbilitySystem* AbilitySystem = GetAbilitySystemComponent())
	{
		SlotEntry.GrantedHandles.TakeFromAbilitySystemStackAware(AbilitySystem);
	}
	if (IsValid(SlotEntry.EquippedInstance))
	{
		SlotEntry.EquippedInstance->DestoryEquipmentActors();
	}
	SlotEntry.ResetRuntimeState();
}

const UAOFormalEquipmentInstance* UAOFormalEquipmentManagerComponent::ResolveFormalEquipmentInstance(const UAOInventoryItemInstance* InventoryItemInstance) const
{
	return Cast<UAOFormalEquipmentInstance>(InventoryItemInstance);
}

UAOInventoryComponent* UAOFormalEquipmentManagerComponent::FindOwningInventoryContainingItem(const UAOInventoryItemInstance* InventoryItemInstance) const
{
	if (InventoryItemInstance == nullptr || GetOwner() == nullptr)
	{
		return nullptr;
	}

	// 不再使用外层对象推断来源容器，而是显式扫描角色身上的库存组件。
	// 这样来源物无论当前在背包、快捷栏还是别的库存投影里，只要它真属于该角色，
	// 都能被定位到当前真实容器。
	TArray<UAOInventoryComponent*> InventoryComponents;
	GetOwner()->GetComponents(InventoryComponents);

	for (UAOInventoryComponent* InventoryComponent : InventoryComponents)
	{
		if (InventoryComponent != nullptr && InventoryComponent->FindInventorySlotIndexFromInstance(InventoryItemInstance) != INDEX_NONE)
		{
			return InventoryComponent;
		}
	}

	return nullptr;
}
