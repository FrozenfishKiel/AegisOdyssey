#include "AODroppedBag.h"

#include "AOContainerInventoryComponent.h"
#include "AegisOdyssey/Interaction/AOInteractionSessionComponent.h"
#include "AegisOdyssey/Interaction/InteractionStatics.h"
#include "AegisOdyssey/Items/AODroppedItem.h"
#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	// 袋底到交互盒中心的高度（厘米）。放置袋子与挂接模型共用同一偏移。
	constexpr double BagHalfHeight = 18.0;
}

AAODroppedBag::AAODroppedBag()
{
	// 袋子是临时世界容器。自行复制库存和物品子对象，避免跟随箱子获得建筑身份和返还操作。
	bReplicates = true;
	bReplicateUsingRegisteredSubObjectList = true;
	ChestInventory = CreateDefaultSubobject<UAOContainerInventoryComponent>(TEXT("ChestInventory"));
	// 默认原地落袋只参与查询。角色扔出的袋子还会开启场景碰撞，两种袋子都允许角色走过。
	auto* InteractionBounds = CreateDefaultSubobject<UBoxComponent>(TEXT("InteractionBounds"));
	SetRootComponent(InteractionBounds);
	InteractionBounds->SetBoxExtent(FVector(20.f, 20.f, BagHalfHeight));
	InteractionBounds->SetCollisionProfileName(TEXT("Interact_BlockAllDynamic"));
	InteractionBounds->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	auto* Pouch = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Pouch"));
	Pouch->SetupAttachment(InteractionBounds);
	Pouch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Pouch->SetRelativeLocation(FVector(0, 0, -BagHalfHeight));
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> Mesh(
		TEXT("/Game/Games/Art/ItemModels/Containers/OverflowPouch/SK_OverflowPouch_V1.SK_OverflowPouch_V1"));
	Pouch->SetSkeletalMeshAsset(Mesh.Object);

	// 与箱子共用打开、会话和按格取物的逻辑，角色按自己的负重和容量决定能取多少。
	Open.ActionTag = UInteractionStatics::GetContainerAction(Open);
	Open.TargetName = NSLOCTEXT("Building", "DropBag", "掉落袋");
	Open.Text = NSLOCTEXT("Building", "OpenDropBag", "打开");
	Open.InteractionWidgetClass = TSoftClassPtr<UCommonActivatableWidget>(FSoftObjectPath(
		TEXT("/Game/Games/Interaction/Container/Chest/UI/WBP_ChestUI.WBP_ChestUI_C")));
}

AAODroppedBag* AAODroppedBag::PrepareDrop(UWorld& World, const FVector& Ground, const FRotator& Rotation,
	const TArray<FAOInventoryEntry>& Contents, const FAOInventoryReceiveBatch& Overflow)
{
	// 沿用来源指定的落地点和朝向，交互盒高度由袋子决定，不继承原物体缩放。
	if (World.IsNetMode(NM_Client)) return nullptr;
	const FVector Center = Ground + Rotation.RotateVector(FVector(0, 0, BagHalfHeight));
	auto* Bag = World.SpawnActorDeferred<AAODroppedBag>(StaticClass(), FTransform(Rotation, Center),
		nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!IsValid(Bag)) return nullptr;

	// 完成生成前不允许取物，也不监听库存。复制任一堆失败就连同已复制的物品一起清理。
	if (Bag->ChestInventory->InitializeDrop(Contents, Overflow)) return Bag;
	Bag->Destroy();
	return nullptr;
}

void AAODroppedBag::GatherInteractionOptions(FInteractionOptionBuilder& Builder)
{
	// 预备中的袋子可能被撤销，完成生成后才能进入交互列表。
	if (HasActorBegunPlay()) Builder.AddInteractionOption(Open);
}

bool AAODroppedBag::CanExecuteInteraction(const FGameplayTag& Action, const FGameplayEventData& EventData) const
{
	// 只有完成生成且仍在场的袋子能响应打开，不能借容器入口转交其他动作。
	return HasAuthority() && HasActorBegunPlay() && !IsActorBeingDestroyed() &&
		Action == Open.ActionTag && IsValid(Cast<APawn>(EventData.Instigator.Get()));
}

bool AAODroppedBag::ExecuteInteraction(const FGameplayTag& Action, const FGameplayEventData& EventData)
{
	// 袋子决定能否打开，查看者的会话组件处理面板和库存观察。
	return CanExecuteInteraction(Action, EventData) && UAOInteractionSessionComponent::OpenContainerFor(
		Cast<APawn>(EventData.Instigator.Get()), ChestInventory, Open);
}

UAOInventoryComponent* AAODroppedBag::GetInventoryComponent()
{
	// 按库存接口返回实际承载掉落物的组件，不创建额外库存。
	return ChestInventory;
}

void AAODroppedBag::PostNetReceive()
{
	// 物理模拟开关随移动复制，通道响应不会自动同步。父类首次启用模拟时碰撞体就须支持物理。
	auto* Body = CastChecked<UBoxComponent>(GetRootComponent());
	if (GetReplicatedMovement().bRepPhysics && !Body->IsPhysicsCollisionEnabled())
	{
		AAODroppedItem::ConfigureThrownBody(*Body);
	}
	Super::PostNetReceive();
}

void AAODroppedBag::BeginPlay()
{
	// 客户端只消费复制的槽位，不能凭初次同步时的空列表判定袋子消失。
	Super::BeginPlay();
	if (HasAuthority())
	{
		ChestInventory->OnInventoryObservedChanged.AddUObject(this, &ThisClass::OnContentsChanged);
	}
}

void AAODroppedBag::OnContentsChanged()
{
	// 在交换双方的回调都结束后再处理生命周期，同帧的多次槽位通知只排一次。
	if (!EmptyCheck.IsValid())
	{
		EmptyCheck = GetWorldTimerManager().SetTimerForNextTick(this, &ThisClass::RemoveIfEmpty);
	}
}

void AAODroppedBag::RemoveIfEmpty()
{
	// 复查时以实际槽位为准，袋内剩一件也不能清除。
	EmptyCheck.Invalidate();
	for (int32 Index = 0; Index < ChestInventory->GetInventorySlotCount(); ++Index)
	{
		if (ChestInventory->HasItemAtSlot(Index))
		{
			return;
		}
	}
	Destroy();
}

void AAODroppedBag::EndPlay(const EEndPlayReason::Type Reason)
{
	// 先断开延迟任务和观察者，防止会话释放时再次入队。换图时由控制器自身结束会话。
	ChestInventory->OnInventoryObservedChanged.RemoveAll(this);
	GetWorldTimerManager().ClearTimer(EmptyCheck);
	if (Reason == EEndPlayReason::Destroyed)
	{
		UAOInteractionSessionComponent::CloseSessionsForActor(this);
	}
	Super::EndPlay(Reason);
}
