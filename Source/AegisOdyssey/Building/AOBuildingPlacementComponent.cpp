#include "AOBuildingPlacementComponent.h"
#include "AOFragment_Building.h"
#include "AOPlaceableBuilding.h"
#include "AegisOdyssey/Equipment/AOQuickBarComponent.h"
#include "AegisOdyssey/Inventory/AOInventoryChange.h"
#include "Components/StaticMeshComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/PlayerController.h"
#include "InputMappingContext.h"
#include "Materials/MaterialInterface.h"
#include "Physics/GenericPhysicsInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	// 从角色视点到落点允许的最远距离，单位为厘米。客户端据此计算瞄准距离，服务器也据此检查请求。
	constexpr double PlacementReach = 350.0;
	// 轮廓底部与瞄准面的间隙（厘米），让接触面不会因浮点误差被当作穿透。
	constexpr double GroundClearance = 0.5;
	// 轮廓下方寻找支撑面的最大距离（厘米），需要覆盖预览抬高的间隙。
	constexpr double SupportDistance = 2.0;

	// 沿物品定义取出建筑默认对象。实例定义的网络引用尚未到达时，本帧暂时无法预览。
	const AAOPlaceableBuilding* ResolveBuilding(const UAOInventoryItemInstance* Item)
	{
		const auto* Definition = Item ? Item->ItemDef.GetDefaultObject() : nullptr;
		const auto* Fragment = Definition ? Definition->FindFragmentByClass<UAOFragment_Building>() : nullptr;
		return Fragment ? Fragment->BuildingClass.GetDefaultObject() : nullptr;
	}

	// 在两端对同一姿态测试可达、占位与支撑。向下的一次短扫同时报告起点穿透和其下方的接触面。
	bool CanPlace(const APawn& Pawn, const AAOPlaceableBuilding& Building, const FTransform& Pose)
	{
		double Bottom;
		const auto& Shapes = Building.GetPlacementShapes(Bottom);
		const FVector Origin = Pose.GetLocation();
		const FVector Base = Origin + FVector::UpVector * Bottom;
		const FVector Eye = Pawn.GetPawnViewLocation();
		const UWorld* World = Pawn.GetWorld();
		if (Shapes.IsEmpty() || FVector::DistSquared(Eye, Base) > FMath::Square(PlacementReach) ||
			World->LineTraceTestByChannel(Eye, Base, ECC_Visibility, FCollisionQueryParams(SCENE_QUERY_STAT(BuildingReach), false, &Pawn)))
		{
			return false;
		}

		FCollisionQueryParams Query(SCENE_QUERY_STAT(BuildingFootprint));
		Query.bFindInitialOverlaps = true;
		Query.bIgnoreTouches = true;
		bool bSupported = false;
		TArray<FHitResult> Hits;
		for (const auto& Shape : Shapes)
		{
			Hits.Reset();
			FGenericPhysicsInterface::GeomSweepMulti(World, *Shape, Pose.GetRotation(), Hits, Origin,
				Origin - FVector::UpVector * SupportDistance, ECC_Pawn, Query, FCollisionResponseParams::DefaultResponseParam);
			for (const FHitResult& Hit : Hits)
			{
				if (Hit.bStartPenetrating && Hit.PenetrationDepth > KINDA_SMALL_NUMBER)
				{
					return false;
				}
				// 侧面相切不会托住建筑。任何一片向上的接触面都足够，不要求其他部位也着地。
				bSupported |= Hit.bBlockingHit && Hit.ImpactNormal.Z > KINDA_SMALL_NUMBER;
			}
		}
		return bSupported;
	}
}

UAOBuildingPlacementComponent::UAOBuildingPlacementComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// 组件提供玩家拥有的 RPC；只有本机选中建筑后才开始逐帧查询。
	SetIsReplicatedByDefault(true);
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
	static ConstructorHelpers::FObjectFinderOptional<UInputMappingContext> Mapping(TEXT("/Game/Games/Building/IMC_BuildingPlacement"));
	static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> Allowed(TEXT("/Game/Games/Building/MI_BuildingAllowed"));
	static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> Blocked(TEXT("/Game/Games/Building/MI_BuildingBlocked"));
	PlacementMapping = Mapping.Get();
	AllowedMaterial = Allowed.Get();
	BlockedMaterial = Blocked.Get();
}

void UAOBuildingPlacementComponent::BeginPreview(UAOInventoryItemInstance* Item)
{
	// 先撤销旧物品的映射与显示，再接管本机左键。模型配置可以晚于手持实例复制，在 Tick 中解析。
	EndPreview();
	const APawn* Pawn = GetPawn<APawn>();
	auto* PC = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	auto* Input = Pawn ? Cast<UEnhancedInputComponent>(Pawn->InputComponent) : nullptr;
	auto* Subsystem = PC ? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()) : nullptr;
	if (!Item || !Subsystem || !Input || !PlacementMapping || PlacementMapping->GetMappings().IsEmpty())
	{
		return;
	}
	PreviewItem = Item;
	PreviewMesh = NewObject<UStaticMeshComponent>(GetOwner(), MakeUniqueObjectName(GetOwner(), UStaticMeshComponent::StaticClass(), TEXT("BuildingPreview")), RF_Transient);
	PreviewMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PreviewMesh->SetGenerateOverlapEvents(false);
	PreviewMesh->SetCanEverAffectNavigation(false);
	PreviewMesh->SetOnlyOwnerSee(true);
	PreviewMesh->SetCastShadow(false);
	PreviewMesh->RegisterComponent();
	MappingOwner = Subsystem;
	BoundInput = Input;
	BindingHandle = Input->BindAction(PlacementMapping->GetMappings()[0].Action, ETriggerEvent::Started, this, &ThisClass::ConfirmPlacement).GetHandle();
	Subsystem->AddMappingContext(PlacementMapping, 100);
	SetComponentTickEnabled(true);
}

void UAOBuildingPlacementComponent::EndPreview()
{
	// 释放具体玩家的绑定，由增强输入恢复原有动作。失去控制器后也能通过原引用清理。
	SetComponentTickEnabled(false);
	if (BoundInput.IsValid())
	{
		BoundInput->RemoveBindingByHandle(BindingHandle);
	}
	if (MappingOwner.IsValid())
	{
		MappingOwner->RemoveMappingContext(PlacementMapping);
	}
	BoundInput.Reset();
	MappingOwner.Reset();
	if (PreviewMesh)
	{
		PreviewMesh->DestroyComponent();
		PreviewMesh = nullptr;
	}
	PreviewItem = nullptr;
	bCanPlace = false;
}

void UAOBuildingPlacementComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* Tick)
{
	Super::TickComponent(DeltaTime, TickType, Tick);
	// 失去本地控制就交还输入。仍在手持但物品定义尚未复制到本机时，停用确认并等下一帧。
	APawn* Pawn = GetPawn<APawn>();
	auto* PC = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	if (!PC || !PC->IsLocalController())
	{
		EndPreview();
		return;
	}
	const AAOPlaceableBuilding* Building = ResolveBuilding(PreviewItem);
	if (!Building || !Building->Appearance->GetStaticMesh())
	{
		bCanPlace = false;
		return;
	}
	FVector Camera;
	FRotator View;
	PC->GetPlayerViewPoint(Camera, View);
	const FVector Direction = View.Vector();
	const FVector ToEye = Pawn->GetPawnViewLocation() - Camera;
	const double Along = ToEye.Dot(Direction);
	// 以角色视点为球心和可放距离为半径。镜头从球外看向角色时，射线仍可穿过球面。
	const double Discriminant = FMath::Square(PlacementReach) - (ToEye.SizeSquared() - Along * Along);
	const double Length = Discriminant >= 0.0 ? FMath::Max(0.0, Along + FMath::Sqrt(Discriminant)) : PlacementReach;
	const FVector End = Camera + Direction * Length;
	FHitResult Hit;
	const bool bHasSurface = GetWorld()->LineTraceSingleByChannel(Hit, Camera, End, ECC_Visibility,
		FCollisionQueryParams(SCENE_QUERY_STAT(BuildingAim), false, Pawn));
	double Bottom;
	Building->GetPlacementShapes(Bottom);
	// 射线只定位参考面。按轮廓最低点换算建筑原点，再用全部简单碰撞检查实际摆放姿态。
	const FVector Origin = (bHasSurface ? Hit.ImpactPoint : End) + FVector::UpVector * (GroundClearance - Bottom);
	Candidate = FTransform(FRotator(0, View.Yaw, 0), Origin);
	bCanPlace = bHasSurface && CanPlace(*Pawn, *Building, Candidate);
	PreviewMesh->SetStaticMesh(Building->Appearance->GetStaticMesh());
	PreviewMesh->SetWorldTransform(Building->Appearance->GetRelativeTransform() * Candidate);
	UMaterialInterface* Material = bCanPlace ? AllowedMaterial : BlockedMaterial;
	for (int32 Index = 0; Index < PreviewMesh->GetNumMaterials(); ++Index)
	{
		if (PreviewMesh->GetMaterial(Index) != Material)
		{
			PreviewMesh->SetMaterial(Index, Material);
		}
	}
}

void UAOBuildingPlacementComponent::ConfirmPlacement()
{
	// 按下时取这次预览的姿态发给服务器。之后玩家可以继续移动准星，库存数量等服务器成功放置后更新。
	if (PreviewItem && bCanPlace)
	{
		ServerPlaceBuilding(PreviewItem, Candidate.GetLocation(), Candidate.Rotator().Yaw);
	}
}

void UAOBuildingPlacementComponent::ServerPlaceBuilding_Implementation(UAOInventoryItemInstance* Item, FVector_NetQuantize100 Location, float Yaw)
{
	// 只接受当前手持实例，模型、碰撞和最终类型均由服务器自己的定义决定。
	APawn* Pawn = GetPawn<APawn>();
	auto* Bar = Pawn ? Pawn->FindComponentByClass<UAOQuickBarComponent>() : nullptr;
	if (!Bar || !Item || Bar->GetHeldItem() != Item || Location.ContainsNaN() || !FMath::IsFinite(Yaw))
	{
		return;
	}
	const AAOPlaceableBuilding* Building = ResolveBuilding(Item);
	const FTransform Pose(FRotator(0, Yaw, 0), Location);
	if (!Building || !CanPlace(*Pawn, *Building, Pose))
	{
		return;
	}
	// 在同一个游戏线程调用中预留源格并生成。占位已按建筑实际轮廓复核，生成时保持提交的位置，避免引擎再将建筑挪开。失败时预留自动恢复。
	FAOInventoryChange Cost;
	if (Bar->ReserveHeldUnit(*Item, Cost))
	{
		FActorSpawnParameters Spawn;
		Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (IsValid(GetWorld()->SpawnActor<AAOPlaceableBuilding>(Building->GetClass(), Pose, Spawn)))
		{
			Cost.Commit();
		}
	}
}

void UAOBuildingPlacementComponent::EndPlay(EEndPlayReason::Type Reason)
{
	// 先撤销挂在本地玩家上的映射，再交给父类释放组件。
	EndPreview();
	Super::EndPlay(Reason);
}
