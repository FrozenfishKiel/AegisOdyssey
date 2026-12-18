#include "AODroppedItem.h"

#include "AegisOdyssey/AOLogChannels.h"
#include "AegisOdyssey/Building/AOFragment_Building.h"
#include "AegisOdyssey/Building/AOPlaceableBuilding.h"
#include "AegisOdyssey/Equipment/AOEquipmentDefinition.h"
#include "AegisOdyssey/Interaction/Containers/AODroppedBag.h"
#include "AegisOdyssey/Inventory/AOInventoryComponent.h"
#include "AegisOdyssey/Inventory/Fragments/AOFragment_PickUpIcon.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Misc/ScopeExit.h"
#include "Net/UnrealNetwork.h"

namespace
{
	// 从拾取片段取专用模型。未配置时读取装备或建筑默认实体的网格，不运行其装备、生产或建造逻辑。
	// 有原组件时一并保留材质覆盖和尺寸，挂点与选址偏移不属于掉落姿势。
	bool ConfigureModel(const UAOInventoryItemDefinition& Definition, AAODroppedItem* Drop)
	{
		USkeletalMesh* Skeletal = nullptr;
		UStaticMesh* Rigid = nullptr;
		FVector Scale = FVector::OneVector;
		const UMeshComponent* Source = nullptr;
		if (const auto* Pickup = Definition.FindFragmentByClass<UAOFragment_PickUpIcon>())
		{
			Skeletal = Pickup->SkeletalMesh;
			Rigid = Pickup->StaticMesh;
		}
		if (const auto* Equipment = Cast<UAOEquipmentDefinition>(&Definition); !Skeletal && !Rigid && Equipment)
		{
			for (const auto& Config : Equipment->ActorToSpawn)
			{
				const auto* Actor = Cast<AAOItem>(Config.ActorSpawnedClass.GetDefaultObject());
				if (!Actor) continue;
				Skeletal = Actor->DefaultSkeletalMesh->GetSkeletalMeshAsset();
				Rigid = Actor->DefaultStaticMesh->GetStaticMesh();
				if (!Skeletal && !Rigid) continue;
				Source = Skeletal ? static_cast<UMeshComponent*>(Actor->DefaultSkeletalMesh)
					: static_cast<UMeshComponent*>(Actor->DefaultStaticMesh);
				Scale = Source->GetRelativeScale3D() * Config.SpawnedTransform.GetScale3D();
				break;
			}
		}
		if (const auto* Building = Definition.FindFragmentByClass<UAOFragment_Building>(); !Skeletal && !Rigid && Building)
		{
			if (const auto* Actor = Building->BuildingClass.GetDefaultObject())
			{
				Rigid = Actor->Appearance->GetStaticMesh();
				Scale = Actor->Appearance->GetRelativeScale3D();
				Source = Actor->Appearance;
			}
		}
		// 预检时没有目标，缺少模型直接归入同一只袋子，不为每份材料创建临时实体。
		if (!Skeletal && !Rigid) return false;
		if (!Drop) return true;
		Drop->DefaultSkeletalMesh->SetSkeletalMeshAsset(Skeletal);
		Drop->DefaultStaticMesh->SetStaticMesh(Skeletal ? nullptr : Rigid);
		UMeshComponent* Model = Skeletal ? static_cast<UMeshComponent*>(Drop->DefaultSkeletalMesh)
			: static_cast<UMeshComponent*>(Drop->DefaultStaticMesh);
		if (Source)
		{
			for (int32 Index = 0; Index < Source->GetNumMaterials(); ++Index)
			{
				Model->SetMaterial(Index, Source->GetMaterial(Index));
			}
		}
		// 原点可能在剑柄、脚底或建筑底面。将网格中心对齐刚体中心，细长刀刃至少保留两厘米碰撞半厚度。
		const FBoxSphereBounds Bounds = Skeletal ? Skeletal->GetBounds() : Rigid->GetBounds();
		Model->SetRelativeScale3D(Scale);
		Model->SetRelativeLocation(-Bounds.Origin * Scale);
		Drop->PickUpBox->SetBoxExtent((Bounds.BoxExtent * Scale.GetAbs()).ComponentMax(FVector(2.0)));
		return true;
	}
}

AAODroppedItem::AAODroppedItem()
{
	// 刚体休眠后无需逐帧更新。外观不参与碰撞，避免武器网格的原始碰撞或骨骼资产把物品弹飞。
	PrimaryActorTick.bCanEverTick = false;
	bReplicateUsingRegisteredSubObjectList = true;
	SetReplicateMovement(true);
	DefaultStaticMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	DefaultSkeletalMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	DefaultSkeletalMesh->SetComponentTickEnabled(false);
	PickUpBox->SetCollisionProfileName(TEXT("Interact_BlockAllDynamic"));
}

void AAODroppedItem::ConfigureThrownBody(UBoxComponent& Body)
{
	// 交互射线和掉落物共用 InteractObject 通道。刚体必须忽略彼此，否则同批出手时会炸开；
	// 准心却必须命中物品表面。单独的查询盒跟随刚体，不挡视线，也不会顶开角色。
	if (Body.GetCollisionEnabled() == ECollisionEnabled::PhysicsOnly) return;
	Body.SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
	Body.SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	Body.SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	Body.SetCollisionResponseToChannel(ECC_GameTraceChannel1, ECR_Ignore);
	// 连续检测避免薄刃漏过地板。略微增加转动阻尼，避免袋子落地后连续翻滚出拾取范围。
	Body.SetUseCCD(true);
	Body.SetAngularDamping(1.f);

	auto* Target = NewObject<UBoxComponent>(Body.GetOwner());
	Target->SetupAttachment(&Body);
	Target->SetBoxExtent(Body.GetUnscaledBoxExtent());
	Target->SetCollisionProfileName(TEXT("Interact_BlockAllDynamic"));
	Target->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Target->SetGenerateOverlapEvents(false);
	Target->RegisterComponent();
}

void AAODroppedItem::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	// 父类先注册移动和挂接信息。物品只在出生时确定，成功拾取直接销毁整个 Actor。
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ThisClass, Stack, COND_InitialOnly);
}

FInventoryPickUp AAODroppedItem::GetPickUpInventory() const
{
	// 客户端尚未解析实例时不显示虚假的拾取选项，下一次交互扫描会再次读取。
	FInventoryPickUp Result;
	if (Stack.Item && Stack.Item->GetItemCDO()) Result.Instances.Add(Stack);
	return Result;
}

void AAODroppedItem::ApplyAppearance()
{
	// 收到实例后和服务器共用定义解析。物品网格不用另行复制或加载另一份配置。
	const auto* Definition = Stack.Item ? Stack.Item->GetItemCDO() : nullptr;
	if (Definition && ConfigureModel(*Definition, this)) ConfigureThrownBody(*PickUpBox);
}

bool AAODroppedItem::SpawnBatch(APawn& Carrier, const TArray<FAOInventoryEntry>& Contents)
{
	// 先准备独立的世界物。任何一件无法生成、碰撞受阻或无法启动物理时，调用方会撤回所有源格。
	UWorld* World = Carrier.GetWorld();
	if (!World || !Carrier.HasAuthority() || Contents.IsEmpty()) return false;
	TArray<AActor*> Drops;
	ON_SCOPE_EXIT
	{
		for (AActor* Drop : Drops) if (IsValid(Drop)) Drop->Destroy();
	};

	const FVector Chest = Carrier.GetActorLocation() + FVector(0, 0, 30);
	TArray<FAOInventoryEntry> BagContents;
	for (const FAOInventoryEntry& Entry : Contents)
	{
		const auto* Definition = Entry.Instance ? Entry.Instance->GetItemCDO() : nullptr;
		if (!Definition || Entry.StackCount <= 0) return false;
		if (!ConfigureModel(*Definition, nullptr))
		{
			BagContents.Add(Entry);
			continue;
		}
		auto* Drop = World->SpawnActorDeferred<AAODroppedItem>(StaticClass(), FTransform(Chest),
			nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!IsValid(Drop)) return false;
		Drops.Add(Drop);
		Drop->Stack.Item = UAOInventoryComponent::CopyStackToOwner(Entry, *Drop);
		if (!Drop->Stack.Item) return false;
		Drop->Stack.StackCount = Entry.StackCount;
		Drop->AddReplicatedSubObject(Drop->Stack.Item);
		Drop->ApplyAppearance();
	}

	// 未提供三维模型的整堆合装一袋。原有容器负责逐格转移、关会话和空袋清理。
	if (!BagContents.IsEmpty())
	{
		AAODroppedBag* Bag = AAODroppedBag::PrepareDrop(*World, Chest, FRotator::ZeroRotator, BagContents, {});
		if (!Bag) return false;
		Bag->SetReplicateMovement(true);
		ConfigureThrownBody(*CastChecked<UBoxComponent>(Bag->GetRootComponent()));
		Drops.Add(Bag);
	}

	// 以胸前为释放点，让同一批的出射方向在正前方呈扇形分布。只与场景碰撞，不顶开角色或同批物品。
	for (int32 Index = 0; Index < Drops.Num(); ++Index)
	{
		AActor* Drop = Drops[Index];
		auto* Body = CastChecked<UBoxComponent>(Drop->GetRootComponent());
		const float Spread = Drops.Num() == 1 ? 0.f : 2.f * Index / (Drops.Num() - 1) - 1.f;
		const float Yaw = Carrier.GetActorRotation().Yaw + Spread * 32.f;
		const FVector Direction = FRotator(0, Yaw, 0).Vector();
		const FVector Extent = Body->GetUnscaledBoxExtent();
		// 长杆从横向出手，避免矛尖一开始就插地。碰墙先缩回胸口，仍放不下则取消整批。
		const FQuat Rotation = FRotator(0, Yaw, Extent.Z > 2 * FMath::Max(Extent.X, Extent.Y) ? 82.f : 0.f).Quaternion();
		FVector Start = Chest + Direction * 36;
		const FCollisionShape Shape = FCollisionShape::MakeBox(Extent);
		const FCollisionQueryParams Params(SCENE_QUERY_STAT(AOInventoryDrop), false, &Carrier);
		// 预检沿用物理盒的双向通道响应，否则旁边的队友或已经扔出的物品会被当成墙。
		const FCollisionResponseParams Responses(Body->GetCollisionResponseToChannels());
		const auto Channel = Body->GetCollisionObjectType();
		if (World->SweepTestByChannel(Chest, Start, Rotation, Channel, Shape, Params, Responses))
		{
			Start = Chest;
			if (World->OverlapBlockingTestByChannel(Start, Rotation, Channel, Shape, Params, Responses))
			{
				UE_LOG(LogAegisOdysseyInventory, Verbose, TEXT("Drop blocked at %s for %s"), *Start.ToString(), *GetNameSafe(Drop));
				return false;
			}
		}
		Drop->FinishSpawning(FTransform(Rotation, Start));
		if (!IsValid(Drop)) return false;
		Body->SetSimulatePhysics(true);
		if (!Body->IsSimulatingPhysics()) return false;
		// 继承角色移动，轻微上抛并赋予翻转。线速度用厘米/秒，角速度用度/秒，之后由 Chaos 处理碰撞与休眠。
		Body->SetPhysicsLinearVelocity(Carrier.GetVelocity() + Direction * 135.f + FVector(0, 0, 95));
		Body->SetPhysicsAngularVelocityInDegrees(Direction * 105.f + FVector(0, 0, 65.f + 50.f * Spread));
	}
	Drops.Reset();
	return true;
}
