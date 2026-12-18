#include "AOBuildingFracture.h"

#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "GeometryCollection/GeometryCollectionComponent.h"
#include "GeometryCollection/GeometryCollectionObject.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

AAOBuildingFracture::AAOBuildingFracture()
{
	// 临时 Actor 只发送一次生成数据。固定的根组件保留位置、旋转和缩放，专用服也能按距离筛选观察者。
	bReplicates = true;
	bNetTemporary = true;
	InitialLifeSpan = 3.f;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("FractureOrigin")));
}

void AAOBuildingFracture::Spawn(UWorld& World, const FTransform& MeshTransform, UGeometryCollection* Collection, float CullDistanceSquared)
{
	// 监听服本地的 BeginPlay 也必须看到完整的初始数据，先填好资源与可见距离再结束生成。
	if (!IsValid(Collection) || World.IsNetMode(NM_Client)) return;
	auto* Effect = World.SpawnActorDeferred<AAOBuildingFracture>(StaticClass(), MeshTransform, nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Effect) return;
	Effect->Fragments = Collection;
	Effect->SetNetCullDistanceSquared(CullDistanceSquared);
	Effect->FinishSpawning(MeshTransform);
}

void AAOBuildingFracture::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	// 引擎负责传递生成变换，建筑只需额外指定这次使用哪一份碎块。
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(AAOBuildingFracture, Fragments, COND_InitialOnly);
}

void AAOBuildingFracture::BeginPlay()
{
	// 父类只在权威端启动寿命计时。一次性复制随生成就关闭通道，客户端不会收到销毁通知，必须自行到期清理。
	Super::BeginPlay();
	if (!HasAuthority())
	{
		GetWorldTimerManager().SetTimer(TimerHandle_LifeSpanExpired, this, &ThisClass::LifeSpanExpired, InitialLifeSpan);
	}
	if (IsNetMode(NM_DedicatedServer) || !IsValid(Fragments)) return;

	// 表现组件只在本地注册。碎块与静态场景碰撞，不参与交互射线、放置检测、导航或角色移动。
	auto* Pieces = NewObject<UGeometryCollectionComponent>(this);
	Pieces->SetupAttachment(GetRootComponent());
	Pieces->SetRestCollection(Fragments);
	Pieces->SetEnableReplication(false);
	Pieces->SetCanEverAffectNavigation(false);
	Pieces->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
	Pieces->SetCollisionObjectType(ECC_Destructible);
	Pieces->SetCollisionResponseToAllChannels(ECR_Ignore);
	Pieces->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	Pieces->RegisterComponent();

	// 用注册后的实际包围盒从下方向外推开碎块。直接改变速度，避免质量小的碎片飞得过远。
	const auto& Bounds = Pieces->Bounds;
	const FVector Origin = Bounds.Origin - FVector::UpVector * Bounds.BoxExtent.Z * 0.65;
	Pieces->CrumbleActiveClusters();
	Pieces->AddRadialImpulse(Origin, Bounds.SphereRadius * 2.f, 165.f, RIF_Constant, true);
}
