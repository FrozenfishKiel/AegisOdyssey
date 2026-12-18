#include "AOPlaceableBuilding.h"
#include "AOBuildingFracture.h"
#include "AOFragment_Building.h"
#include "AegisOdyssey/Crafting/Data/AOCraftingRecipeTypes.h"
#include "AegisOdyssey/Interaction/Containers/AODroppedBag.h"
#include "AegisOdyssey/Inventory/AOBackPackComponent.h"
#include "AegisOdyssey/Inventory/AOInventoryChange.h"
#include "AegisOdyssey/Inventory/Fragments/AOFragment_InventoryIcon.h"
#include "AegisOdyssey/Items/AOItemCatalogTypes.h"
#include "AegisOdyssey/System/AOGameData.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GeometryCollection/GeometryCollectionObject.h"
#include "NativeGameplayTags.h"
#include "Physics/Experimental/ChaosInterfaceUtils.h"
#include "Physics/PhysicsInterfaceTypes.h"
#include "PhysicsEngine/BodySetup.h"

namespace
{
	UE_DEFINE_GAMEPLAY_TAG_STATIC(RecoverBuilding, "Interaction.Building.Recover");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(DismantleBuilding, "Interaction.Building.Dismantle");
}

AAOPlaceableBuilding::AAOPlaceableBuilding()
	: AAOPlaceableBuilding(TEXT("BuildingOrigin"), USceneComponent::StaticClass(), TEXT("Appearance"))
{
	// 普通建筑以场景组件定位，模型保留独立偏移。
}

AAOPlaceableBuilding::AAOPlaceableBuilding(FName OriginName, TSubclassOf<USceneComponent> OriginClass, FName MeshName)
{
	// 库存组件复制槽位和物品实例，建筑负责复制这些物品的运行时定义。两层都要启用登记式复制。
	bReplicates = true;
	bReplicateUsingRegisteredSubObjectList = true;
	// 子对象名是蓝图覆写的查找依据。以原有名字创建唯一的根和主体，选址与放置都读取这一份模型。
	SetRootComponent(CastChecked<USceneComponent>(CreateDefaultSubobject(OriginName, USceneComponent::StaticClass(), OriginClass, true, false)));
	Appearance = CreateDefaultSubobject<UStaticMeshComponent>(MeshName);
	Appearance->SetupAttachment(RootComponent);
	// 让交互查询识别建筑，同时保留角色阻挡和放置所需的可见性检测。
	Appearance->SetCollisionProfileName(TEXT("Interact_BlockAllDynamic"));
	Appearance->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	Appearance->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
}

bool AAOPlaceableBuilding::IsRemovalAction(FGameplayTag Action)
{
	// 只匹配明确的两项，使用设施等其他操作仍由子类处理。
	return Action == RecoverBuilding || Action == DismantleBuilding;
}

const UAOInventoryItemDefinition* AAOPlaceableBuilding::GetBuildingDefinition() const
{
	// 只有造价引用完全留空才使用独立物品编号。写错表名、缺行或多个产物不能当作无配方建筑。
	int32 ItemId = UncraftedItemId;
	if (!ConstructionRecipe.IsNull())
	{
		const auto* Recipe = ConstructionRecipe.GetRow<FAOCraftingRecipeRow>(TEXT("Building item"));
		if (!Recipe || Recipe->OutputEntries.Num() != 1 || Recipe->OutputEntries[0].Count != 1) return nullptr;
		ItemId = Recipe->OutputEntries[0].ItemId;
	}
	if (ItemId == INDEX_NONE) return nullptr;
	const auto* Row = UAOGameData::Get().FindItemCatalogRowById(ItemId);
	const auto* Definition = Row ? Row->ItemDefinitionClass.GetDefaultObject() : nullptr;
	const auto* Fragment = Definition ? Definition->FindFragmentByClass<UAOFragment_Building>() : nullptr;
	return Fragment && Fragment->BuildingClass == GetClass() ? Definition : nullptr;
}

void AAOPlaceableBuilding::DescribeBuilding(FInteractionOption& Option) const
{
	// 从建筑物品定义读取名称和背包图标。没有图标时仍可按名称识别建筑。
	if (const auto* Definition = GetBuildingDefinition())
	{
		Option.TargetName = FText::FromName(Definition->DisplayName);
		if (const auto* Icon = Definition->FindFragmentByClass<UAOFragment_InventoryIcon>())
		{
			Option.Icon = Cast<UTexture2D>(Icon->Brush.GetResourceObject());
		}
	}
}

bool AAOPlaceableBuilding::BuildReturnBatch(ERemoval Method, FAOInventoryReceiveBatch& Batch) const
{
	// 回收只要能确定整件物品即可。拆除从建造造价计算，设施内部用于加工的配方不参与返还。
	const auto* Definition = GetBuildingDefinition();
	if (!Definition)
	{
		return false;
	}
	if (Method == ERemoval::Recover)
	{
		auto& Item = Batch.DefinitionEntries.AddDefaulted_GetRef();
		Item.ItemDefinitionClass = Definition->GetClass();
		Item.Count = 1;
		return true;
	}

	// 先合并配方里分行填写的同种材料，再按 4/5 四舍五入。用整数避免在大数量时损失精度。
	// 无造价的建筑没有建材可以返还。空批次仍可完成拆除，库存实物在提交时单独清点。
	if (ConstructionRecipe.IsNull()) return true;
	const auto* Recipe = ConstructionRecipe.GetRow<FAOCraftingRecipeRow>(TEXT("Building cost"));
	TMap<int32, int64> Totals;
	for (const auto& Material : Recipe->MaterialEntries)
	{
		if (Material.Count <= 0)
		{
			return false;
		}
		Totals.FindOrAdd(Material.ItemId) += Material.Count;
	}
	for (const auto& Pair : Totals)
	{
		const auto* Row = UAOGameData::Get().FindItemCatalogRowById(Pair.Key);
		if (!Row || !Row->ItemDefinitionClass || Pair.Value > MAX_int32)
		{
			return false;
		}
		auto& Item = Batch.DefinitionEntries.AddDefaulted_GetRef();
		Item.ItemDefinitionClass = Row->ItemDefinitionClass;
		Item.Count = static_cast<int32>((Pair.Value * 4 + 2) / 5);
	}
	return !Batch.IsEmpty();
}

bool AAOPlaceableBuilding::CanRemove(const APawn* Source) const
{
	// 权限跟随角色当前的控制权。生产是否进行、界面是否打开均不改变本次移除资格。
	return IsValid(this) && !bRemoving && !IsActorBeingDestroyed() && IsValid(Source) &&
		Source->GetWorld() == GetWorld() && Source->IsPlayerControlled();
}

void AAOPlaceableBuilding::GatherInteractionOptions(FInteractionOptionBuilder& Builder)
{
	// 操作位被占或队列有任务不影响玩家移除建筑。列表刷新只读状态，绝不在长按期间提前打断生产。
	if (!CanRemove(Cast<APawn>(Builder.GetInstigator())))
	{
		return;
	}
	FInteractionOption Option;
	DescribeBuilding(Option);
	Option.HoldSeconds = 1.5f;
	for (const ERemoval Method : {ERemoval::Recover, ERemoval::Dismantle})
	{
		Option.ActionTag = Method == ERemoval::Recover ? RecoverBuilding.GetTag() : DismantleBuilding.GetTag();
		Option.Text = Method == ERemoval::Recover ? NSLOCTEXT("Building", "Recover", "回收") : NSLOCTEXT("Building", "Dismantle", "拆除");
		FAOInventoryReceiveBatch Return;
		Option.DisabledReason = BuildReturnBatch(Method, Return) ? FText::GetEmpty() : NSLOCTEXT("Building", "InvalidReturn", "返还配置无效");
		Builder.AddInteractionOption(Option);
	}
}

bool AAOPlaceableBuilding::CanExecuteInteraction(const FGameplayTag& Action, const FGameplayEventData& EventData) const
{
	// 交互组件复核距离、遮挡和长按。此处只检验建筑能否按所选方式结算，不预留物品。
	FAOInventoryReceiveBatch Return;
	return IsRemovalAction(Action) && CanRemove(Cast<APawn>(EventData.Instigator.Get())) &&
		BuildReturnBatch(Action == RecoverBuilding ? ERemoval::Recover : ERemoval::Dismantle, Return);
}

bool AAOPlaceableBuilding::ExecuteInteraction(const FGameplayTag& Action, const FGameplayEventData& EventData)
{
	// 只有本建筑提供的移除操作才能进入结算，子类的使用、开箱等操作不能误入拆除。
	return IsRemovalAction(Action) && TryRemove(Cast<APawn>(EventData.Instigator.Get()),
		Action == RecoverBuilding ? ERemoval::Recover : ERemoval::Dismantle);
}

bool AAOPlaceableBuilding::ApplyDismantleEffect(APawn* Source)
{
	// 命中已由效果确认，建筑直接处理自身拆除，无需借道工作台、箱子等派生类的交互入口。
	return TryRemove(Source, ERemoval::Dismantle);
}

int32 AAOPlaceableBuilding::ApplyDismantleInRadius(APawn* Source, FVector Origin, float Radius)
{
	// 只有服务端的效果可以指定范围。球体与交互碰撞相交即命中，较大的建筑无需把中心点也放进球里。
	if (!IsValid(Source) || !Source->HasAuthority() || !Source->GetWorld() ||
		Origin.ContainsNaN() || !FMath::IsFinite(Radius) || Radius <= 0.f)
	{
		return 0;
	}
	TArray<FOverlapResult> Hits;
	Source->GetWorld()->OverlapMultiByObjectType(Hits, Origin, FQuat::Identity,
		FCollisionObjectQueryParams(ECC_GameTraceChannel1), FCollisionShape::MakeSphere(Radius));

	// 先固定受影响的建筑，避免多块碰撞重复结算。一个目标装袋失败不撤销其他已经完成的拆除。
	TSet<AAOPlaceableBuilding*> Targets;
	for (const auto& Hit : Hits)
	{
		if (auto* Building = Cast<AAOPlaceableBuilding>(Hit.GetActor())) Targets.Add(Building);
	}
	int32 Removed = 0;
	for (auto* Building : Targets)
	{
		if (IsValid(Building) && Building->ApplyDismantleEffect(Source)) ++Removed;
	}
	return Removed;
}

bool AAOPlaceableBuilding::TryRemove(const APawn* Source, ERemoval Method)
{
	// 只有服务端能预留落点。同步执行期间阻止回调或第二名玩家再次领取同一座建筑。
	if (!HasAuthority() || IsNetMode(NM_Client) || !CanRemove(Source))
	{
		return false;
	}
	TGuardValue<bool> Removing(bRemoving, true);
	FAOInventoryReceiveBatch Return;
	if (!BuildReturnBatch(Method, Return))
	{
		return false;
	}
	auto* Pack = Source->FindComponentByClass<UAOBackPackComponent>();
	FAOInventoryChange Receipt;
	// 整批返还只能去一个地方。背包装不下就整批进袋，能放下但预留失败则中止移除。
	const bool bToPack = !Return.IsEmpty() && Pack && Pack->CanFullyAcceptInventoryBatch(Return);
	if (bToPack && !Receipt.PrepareReceipt(*Pack, Return))
	{
		return false;
	}

	// 箱子、原料区和成品区都只按当前实物清点。已经扣进订单的材料不在槽位中，也不会按进度折算回来。
	TArray<FAOInventoryEntry> Stored;
	for (const auto* Inventory : TInlineComponentArray<UAOInventoryComponent*>(this))
	{
		for (int32 Index = 0; Index < Inventory->GetInventorySlotCount(); ++Index)
		{
			const FAOInventoryEntry* Entry = Inventory->GetInventoryEntryAtSlot(Index);
			if (Entry && Entry->Instance)
			{
				Stored.Add(*Entry);
			}
		}
	}

	// 同一座建筑只产生一个袋子。新袋未开放时先填充并核对全部内容，失败只撤掉临时袋，背包由预留对象恢复。
	AAODroppedBag* Bag = nullptr;
	if (!Stored.IsEmpty() || (!Return.IsEmpty() && !bToPack))
	{
		double Bottom;
		GetClass()->GetDefaultObject<AAOPlaceableBuilding>()->GetPlacementShapes(Bottom);
		const FVector Ground = GetActorTransform().TransformPosition(FVector(0, 0, Bottom));
		Bag = AAODroppedBag::PrepareDrop(*GetWorld(), Ground, GetActorRotation(), Stored,
			bToPack ? FAOInventoryReceiveBatch() : Return);
		if (!Bag) return false;
	}

	// 销毁会卸下组件，提前保存生成碎片需要的资源、模型变换和可见距离。
	UGeometryCollection* Fragments = Method == ERemoval::Dismantle ? FractureCollection.Get() : nullptr;
	const FTransform MeshTransform = Appearance->GetComponentTransform();
	const float CullDistanceSquared = GetNetCullDistanceSquared();
	UWorld* World = GetWorld();
	// 只有引擎接受销毁后才对外发布返还。关卡卸载、交互取消及销毁失败都不会发物。
	if (!Destroy())
	{
		if (Bag)
		{
			Bag->Destroy();
		}
		return false;
	}
	if (Bag)
	{
		Bag->FinishSpawning(Bag->GetActorTransform(), true);
	}
	if (bToPack)
	{
		Receipt.Commit();
	}

	// 返还已提交，表现生成失败不影响物品。回收整件和任意失败路径都不产生碎片。
	if (Fragments)
	{
		AAOBuildingFracture::Spawn(*World, MeshTransform, Fragments, CullDistanceSquared);
	}
	return true;
}

void AAOPlaceableBuilding::Destroyed()
{
	// Destroyed 在引擎接受销毁后、组件 EndPlay 之前到达，此时设施还可以主动结束操作并释放自己的资源。
	if (bRemoving && HasAuthority())
	{
		OnBuildingRemoved();
	}
	Super::Destroyed();
}

const TArray<Chaos::FImplicitObjectPtr>& AAOPlaceableBuilding::GetPlacementShapes(double& OutBottom) const
{
	// 在建筑类默认对象上从物理资产读取形状。交互范围、装饰和视觉包围盒都不参与占地。
	check(HasAnyFlags(RF_ClassDefaultObject));
	UBodySetup* Body = Appearance->GetBodySetup();
	if (PlacementShapes.IsEmpty() && Body && Body->AggGeom.GetElementCount() > 0 && Body->GetCollisionTraceFlag() != CTF_UseComplexAsSimple)
	{
		Body->CreatePhysicsMeshes();
		FGeometryAddParams Params{};
		Params.Geometry = &Body->AggGeom;
		Params.Scale = FVector::OneVector;
		Params.LocalTransform = Appearance->GetRelativeTransform();
		Params.WorldTransform = FTransform::Identity;
		Params.CollisionTraceType = CTF_UseSimpleAsComplex;
		Params.CollisionData.CollisionFlags.bEnableQueryCollision = true;
		Chaos::FShapesArray ShapeData;
		ChaosInterface::CreateGeometry(Params, PlacementShapes, ShapeData);
		// 物理资产允许个别碰撞体只做模拟。只保留实际可查询的几何体，并以它们的最低点落地。
		PlacementBottom = TNumericLimits<double>::Max();
		for (int32 Index = PlacementShapes.Num() - 1; Index >= 0; --Index)
		{
			if (!ShapeData[Index]->GetQueryEnabled())
			{
				PlacementShapes.RemoveAtSwap(Index);
				continue;
			}
			PlacementBottom = FMath::Min(PlacementBottom, double(PlacementShapes[Index]->BoundingBox().Min().Z));
		}
	}
	OutBottom = PlacementShapes.IsEmpty() ? 0.0 : PlacementBottom;
	return PlacementShapes;
}
