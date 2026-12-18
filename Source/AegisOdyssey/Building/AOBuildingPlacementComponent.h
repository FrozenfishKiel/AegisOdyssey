#pragma once

#include "Components/PawnComponent.h"
#include "Engine/NetSerialization.h"
#include "AOBuildingPlacementComponent.generated.h"

class UAOInventoryItemInstance;
class UEnhancedInputComponent;
class UEnhancedInputLocalPlayerSubsystem;
class UInputMappingContext;
class UMaterialInterface;
class UStaticMeshComponent;

// 挂在可操控角色上。本机维护镜头预览，服务器只在收到放置请求时检查并生成建筑。

UCLASS()
class AEGISODYSSEY_API UAOBuildingPlacementComponent : public UPawnComponent
{
	GENERATED_BODY()
public:
	// 建立玩家拥有的放置请求入口，默认关闭选址更新。
	UAOBuildingPlacementComponent(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());
	// 为当前建筑物品创建本机预览并接管放置键。
	void BeginPreview(UAOInventoryItemInstance* Item);
	// 释放本机输入和预览，允许反复切换物品或离开关卡。
	void EndPreview();

protected:
	// 跟随最终镜头更新显示位置和合法性，仅在本地预览期间调用。
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* Tick) override;
	// 角色离开世界时撤销加到 LocalPlayer 的输入映射。
	virtual void EndPlay(EEndPlayReason::Type Reason) override;

private:
	// 每次按下只提交最近一次判为可放置的位置。位置无效时直接结束本次输入。
	void ConfirmPlacement();
	// 使用真实源格、当前世界碰撞复核位置，生成成功后才提交扣量。
	UFUNCTION(Server, Reliable)
	void ServerPlaceBuilding(UAOInventoryItemInstance* Item, FVector_NetQuantize100 Location, float Yaw);

	// 正在选址的手持物品。开始手持时记下实例，用来查模型并标识放置请求，结束手持时清除。
	UPROPERTY(Transient)
	TObjectPtr<UAOInventoryItemInstance> PreviewItem;
	// 本地可视模型，由预览生命周期开关，不参与碰撞或网络复制。
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> PreviewMesh;
	// 最近一次显示的建筑原点及朝向。镜头更新时写入，点击后将位置和水平朝向提交服务器。
	FTransform Candidate;
	// 当前候选位置的放置资格。选址更新按可达、占位和支撑写入，材质和确认输入读取。
	bool bCanPlace = false;
	// 承载预览输入映射的本地玩家子系统。开始选址时记下它，即使角色失去控制器也能撤销映射。
	TWeakObjectPtr<UEnhancedInputLocalPlayerSubsystem> MappingOwner;
	// 接收确认按键的输入组件。退出选址时通过它移除对应绑定。
	TWeakObjectPtr<UEnhancedInputComponent> BoundInput;
	// 确认动作绑定的句柄，用来移除本组件增加的回调。
	uint32 BindingHandle = 0;
	// 建造期间覆盖默认左键动作的映射，其唯一动作负责确认当前候选位置。
	UPROPERTY()
	TObjectPtr<UInputMappingContext> PlacementMapping;
	// 合法位置的透明材质，预览组件在判定通过时使用。
	UPROPERTY()
	TObjectPtr<UMaterialInterface> AllowedMaterial;
	// 不可放置时的透明材质，瞄空、阻挡或无支撑时使用。
	UPROPERTY()
	TObjectPtr<UMaterialInterface> BlockedMaterial;
};
