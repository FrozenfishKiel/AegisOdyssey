#pragma once

#include "GameFramework/Actor.h"
#include "AOBuildingFracture.generated.h"

class UGeometryCollection;

// 一次拆除留下的短时世界表现。建筑可以立即销毁，碎片不持有建筑、角色或库存。
UCLASS(Transient, NotPlaceable)
class AEGISODYSSEY_API AAOBuildingFracture final : public AActor
{
	GENERATED_BODY()

public:
	// 为一次性复制保留模型原来的世界变换，物理模拟不会移动这个网络位置。
	AAOBuildingFracture();

	// 拆除提交后按原建筑的可见距离生成一次表现。缺少资源或生成失败不改变拆除结果。
	static void Spawn(UWorld& World, const FTransform& MeshTransform, UGeometryCollection* Collection, float CullDistanceSquared);

	// 只把预切资源随初始状态发给相关客户端，碎片运动由各端独立模拟。
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	// 原建筑模型的预切碎块。服务器在生成时指定，各端在开始播放时使用同一份资源。
	UPROPERTY(Replicated)
	TObjectPtr<UGeometryCollection> Fragments;

	// 各端分别安排清理，有本地画面的世界才创建并释放碎块。
	virtual void BeginPlay() override;
};
