#include "AOMapMarkerComponent.h"

#include "AegisOdyssey/AOLogChannels.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AOMapMarkerComponent)

UAOMapMarkerComponent::UAOMapMarkerComponent()
{
	// 地图沿用所属控制器的网络通道。探索采样只需要角色位置，无需逐帧扫描场景里的地物。
	SetIsReplicatedByDefault(true);
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = .1f;
}

void UAOMapMarkerComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	// 只向所属玩家复制其地点和探索进度。解锁区块不触发标点列表更新，以免打断改名。
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ThisClass, Markers, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(ThisClass, ExploredChunks, COND_OwnerOnly);
}

FIntPoint UAOMapMarkerComponent::ChunkAt(FVector2D Position)
{
	// 向下取整让正负坐标遵守同一规则。零号区块包含 -100 米，不包含 +100 米。
	return FIntPoint(FMath::FloorToInt(Position.X / ChunkSize + .5), FMath::FloorToInt(Position.Y / ChunkSize + .5));
}

void UAOMapMarkerComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	// 客户端只读复制结果，首次运行即停用本地采样。角色切换期间保留控制器已有的记录。
	if (!GetOwner()->HasAuthority())
	{
		SetComponentTickEnabled(false);
		return;
	}
	// 暂按角色实际进入解锁整块。远处选点、移动地图和场景流送都不作为探索依据。
	if (const APawn* Pawn = CastChecked<APlayerController>(GetOwner())->GetPawn())
	{
		ExploredChunks.AddUnique(ChunkAt(FVector2D(Pawn->GetActorLocation())));
	}
}

FVector2D UAOMapMarkerComponent::ClampViewCenter(FVector2D Requested) const
{
	// 相邻区块可以直接穿过。遇到凹形边界时，从已开放的方块逐个投影到最近边缘，保留未探索的缺口。
	if (IsExplored(ChunkAt(Requested))) return Requested;
	// 本地刚进入时可能还没收到探索记录，先停在角色处。连角色也不存在时保留当前请求，等待下次更新。
	const APawn* Pawn = CastChecked<APlayerController>(GetOwner())->GetPawn();
	FVector2D Best = Pawn ? FVector2D(Pawn->GetActorLocation()) : Requested;
	double MinDistance = TNumericLimits<double>::Max();
	for (FIntPoint Chunk : ExploredChunks)
	{
		const FVector2D Origin = FVector2D(Chunk) * ChunkSize;
		const FVector2D Nearest = Origin + (Requested - Origin).ClampAxes(-ChunkSize*.5, ChunkSize*.5);
		const double Distance = (Nearest - Requested).SizeSquared();
		if (Distance < MinDistance)
		{
			Best = Nearest;
			MinDistance = Distance;
		}
	}
	return Best;
}

bool UAOMapMarkerComponent::TryGetMarker(int32 Id, FAOMapMarker& Marker) const
{
	// 拷贝当前值，不向调用方借出会因下次增删失效的元素地址。
	const auto* Found = Markers.FindByPredicate([Id](const auto& Point) { return Point.Id == Id; });
	Marker = Found ? *Found : FAOMapMarker();
	return Found != nullptr;
}

void UAOMapMarkerComponent::ServerSaveMarker_Implementation(int32 Id, FVector2D Position, const FString& Label, FColor Color)
{
	// 编辑不能把已经删除的编号重新创建。标点名称和坐标先做边界检查，失败不消耗新编号。
	const APawn* Pawn = CastChecked<APlayerController>(GetOwner())->GetPawn();
	FAOMapMarker* Point = Markers.FindByPredicate([Id](const auto& Entry) { return Entry.Id == Id; });
	if (!Pawn || Position.ContainsNaN() || Position.GetAbsMax() > HALF_WORLD_MAX || Label.Len() > FAOMapMarker::MaxLabelLength ||
		Label.Contains(TEXT("\n")) || Label.Contains(TEXT("\r")) || (Id ? !Point : LastId == MAX_int32))
	{
		ClientRejectMarker();
		return;
	}

	// 标点记地表，不接受客户端提供的高度。只改显示信息时沿用已有落点，即使玩家已走出该区域。
	FVector Location = Point ? Point->Location : FVector::ZeroVector;
	if (!Point || FVector2D(Location) != Position)
	{
		const FVector Origin(Position, Pawn->GetActorLocation().Z);
		// 在角色上下各一千米内取首个静态表面。多层位置可能落在屋顶，不保证角色能走到该点。
		const FVector Height(0, 0, 100000);
		FHitResult Hit;
		if (!GetWorld()->LineTraceSingleByObjectType(Hit, Origin + Height, Origin - Height,
			FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(MapGround), false, Pawn)))
		{
			ClientRejectMarker();
			return;
		}
		Location = Hit.ImpactPoint;
	}

	// 所有检查完成后才提交。后续工作系统可在服务端通知里立即查到新位置。
	if (!Point)
	{
		Point = &Markers.AddDefaulted_GetRef();
		Point->Id = ++LastId;
	}
	Point->Location = Location;
	// 普通 FString 的网络差异判断会忽略大小写。玩家输入的原文必须按实际拼写同步。
	Point->Label = FText::AsCultureInvariant(Label.TrimStartAndEnd());
	Point->Color = FColor(Color.R, Color.G, Color.B);
	UE_LOG(LogAegisOdyssey, Log, TEXT("[Map] Saved Id=%d Location=%s Color=%s"), Point->Id, *Location.ToString(), *Point->Color.ToHex());
	OnMarkerChanged.Broadcast(Point->Id);
	OnListChanged.Broadcast();
}

void UAOMapMarkerComponent::ServerDeleteMarker_Implementation(int32 Id)
{
	// 保持其余地点的次序。先移除再通知，队列在同一次回调中即可区分删除和移动。
	if (Markers.RemoveAll([Id](const auto& Point) { return Point.Id == Id; }))
	{
		UE_LOG(LogAegisOdyssey, Log, TEXT("[Map] Removed Id=%d Remaining=%d"), Id, Markers.Num());
		OnMarkerChanged.Broadcast(Id);
		OnListChanged.Broadcast();
	}
}

void UAOMapMarkerComponent::OnRep_Markers()
{
	// 复制可能合并多次编辑，客户端只重读最终列表，不在这里重复执行工作变更。
	OnListChanged.Broadcast();
}

void UAOMapMarkerComponent::ClientRejectMarker_Implementation()
{
	// 失败没有列表变化，单独让本地界面恢复编辑。
	OnSaveRejected.Broadcast();
}
