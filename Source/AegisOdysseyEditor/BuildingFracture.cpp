#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/StaticMesh.h"
#include "FractureEngineFracturing.h"
#include "GeometryCollection/GeometryCollection.h"
#include "GeometryCollection/GeometryCollectionClusteringUtility.h"
#include "GeometryCollection/GeometryCollectionEngineConversion.h"
#include "HAL/IConsoleManager.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"

namespace
{
	// 从建筑模型生成可在破碎模式继续编辑的资产。只创建新资源，保留美术已调整的碎块与建筑蓝图。
	void FractureBuildingMesh(const TArray<FString>& Args)
	{
		// 限定项目内的静态模型，碎块放在原资源旁。控制台调用后由编辑者检查和保存。
		int32 Sites = 0;
		if (Args.Num() != 2 || !Args[0].StartsWith(TEXT("/Game/")) || !LexTryParseString(Sites, *Args[1]) || Sites < 2)
		{
			UE_LOG(LogTemp, Error, TEXT("AO.Building.Fracture <static mesh object path> <site count>"));
			return;
		}
		auto* Mesh = LoadObject<UStaticMesh>(nullptr, *Args[0]);
		if (!Mesh) return;
		FString BaseName = Mesh->GetName();
		BaseName.RemoveFromStart(TEXT("SM_"));
		const FString Name = TEXT("GC_") + BaseName;
		const FString Path = FPackageName::GetLongPackagePath(Mesh->GetPackage()->GetName()) / Name;
		if (FPackageName::DoesPackageExist(Path) || FindPackage(nullptr, *Path))
		{
			UE_LOG(LogTemp, Warning, TEXT("Keeping existing collection %s"), *Path);
			return;
		}

		// 原网格作为一整座建筑切割，保留原材质和局部坐标。避免把每枚钉子当作单独的刚体。
		FManagedArrayCollection Geometry;
		TArray<TObjectPtr<UMaterialInterface>> Materials;
		TArray<FGeometryCollectionAutoInstanceMesh> Instances;
		FGeometryCollectionEngineConversion::ConvertStaticMeshToGeometryCollection(Mesh, Geometry, Materials, Instances, false, false);
		FDataflowTransformSelection Selection;
		if (Geometry.NumElements(FGeometryCollection::TransformGroup) != 1 || !Selection.InitFromArray(Geometry, {0}))
		{
			UE_LOG(LogTemp, Error, TEXT("No single source mesh in %s"), *Args[0]);
			return;
		}
		FUniformFractureSettings Cut{};
		Cut.Transform = FTransform::Identity;
		Cut.MinVoronoiSites = Cut.MaxVoronoiSites = Sites;
		Cut.InternalMaterialID = INDEX_NONE;
		Cut.RandomSeed = 217;
		Cut.ChanceToFracture = 1.f;
		Cut.GroupFracture = true;
		Cut.SplitIslands = false;
		Cut.NoiseSettings.Amplitude = 0;
		if (FFractureEngineFracturing::UniformFracture(Geometry, Selection, Cut) == INDEX_NONE)
		{
			UE_LOG(LogTemp, Error, TEXT("Fracture failed for %s"), *Args[0]);
			return;
		}

		// 离线生成层级、碰撞与渲染数据。碎片落地静止后错开时间缩小，运行时另有最大存活时间。
		FGeometryCollectionClusteringUtility::UpdateHierarchyLevelOfChildren(Geometry, INDEX_NONE);
		UPackage* Package = CreatePackage(*Path);
		auto* Asset = NewObject<UGeometryCollection>(Package, *Name, RF_Public | RF_Standalone | RF_Transactional);
		Asset->ResetFrom(Geometry, Materials, false);
		Asset->GeometrySource.Emplace(FSoftObjectPath(Mesh), FTransform::Identity, Materials);
		Asset->bRemoveOnMaxSleep = true;
		Asset->bSlowMovingAsSleeping = true;
		Asset->MaximumSleepTime = FVector2D(0.45, 0.85);
		Asset->RemovalDuration = FVector2D(0.45, 0.7);
		Asset->InvalidateCollection();
		Asset->UpdateGeometryDependentProperties();
		Asset->CreateSimulationData();
		Asset->RebuildRenderData();
		FAssetRegistryModule::AssetCreated(Asset);
		Asset->MarkPackageDirty();
		UE_LOG(LogTemp, Display, TEXT("Fractured %s into %d pieces"), *Path, Geometry.NumElements(FGeometryCollection::GeometryGroup));
	}

	// 仅在编辑器提供模型预处理入口，游戏模块不会加载切割逻辑。
	FAutoConsoleCommand FractureBuilding(TEXT("AO.Building.Fracture"),
		TEXT("Create an unsaved Geometry Collection from a building mesh: <static mesh object path> <site count>"),
		FConsoleCommandWithArgsDelegate::CreateStatic(&FractureBuildingMesh));
}
