#pragma once

#include "GameFramework/Actor.h"
#include "Chaos/ImplicitObject.h"
#include "Engine/DataTable.h"
#include "AegisOdyssey/Interaction/InteractableTarget.h"
#include "AOPlaceableBuilding.generated.h"

class UStaticMeshComponent;
class UGeometryCollection;
struct FAOInventoryReceiveBatch;
class UAOInventoryItemDefinition;

// 可放置建筑的外形、占位轮廓和最终世界实体共用同一个模型。子类可增加工作台等交互行为。
UCLASS(Blueprintable)
class AEGISODYSSEY_API AAOPlaceableBuilding : public AActor, public IInteractableTarget
{
	GENERATED_BODY()

public:
	// 建立可复制实体及模型挂点，允许模型原点与建筑原点不同。
	AAOPlaceableBuilding();

	// 建筑主体模型。建筑蓝图配置网格和偏移，选址和实际放置都沿用其简单碰撞。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Building")
	TObjectPtr<UStaticMeshComponent> Appearance;

	// 由主体网格预切的碎块。建筑蓝图指定，拆除成功后按模型的实际变换播放，缺省时仍能正常结算。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Building")
	TObjectPtr<UGeometryCollection> FractureCollection;

	// 可制造建筑的单件造价。预置和自建建筑共用同一行，回收查产物，拆除查原料。没有造价的建筑留空。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Building", meta=(RowType="/Script/AegisOdyssey.AOCraftingRecipeRow"))
	FDataTableRowHandle ConstructionRecipe;

	// 无制造配方的建筑对应的物品目录编号。蓝图提供，建筑据此显示名称、图标并回收整件，拆除没有造价返还。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Building")
	int32 UncraftedItemId = INDEX_NONE;

	// 供设施把回收和拆除路由到建筑的同一个结算入口。
	static bool IsRemovalAction(FGameplayTag Action);
	// 移除结算期间禁止再次使用或领取。失败退出后原设施可以重试。
	bool IsRemovalInProgress() const { return bRemoving; }
	// 为玩家提供建筑的两个长按操作，设施可以在此之外追加自己的操作。
	virtual void GatherInteractionOptions(FInteractionOptionBuilder& Builder) override;
	// 复查请求角色、建筑状态及本次回收或拆除需要的物品与造价数据。
	virtual bool CanExecuteInteraction(const FGameplayTag& Action, const FGameplayEventData& EventData) const override;
	// 只把已确认的长按操作转换为建筑的移除请求，拒绝其余操作。
	virtual bool ExecuteInteraction(const FGameplayTag& Action, const FGameplayEventData& EventData) override;

	// 服务端确认命中本建筑时调用。施加者须由玩家控制，返料放不进背包时进袋，返回是否完成拆除。
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="AO|Building")
	bool ApplyDismantleEffect(APawn* Source);

	// 拆除交互碰撞与指定球体相交的建筑。半径单位为厘米，每座独立结算，返回成功拆除的数量。
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="AO|Building")
	static int32 ApplyDismantleInRadius(APawn* Source, FVector Origin, float Radius);

	// 仅供建筑类默认对象调用。返回建筑局部坐标中的简单碰撞和最低点，无可查询的形状时返回空数组并将最低点置零。
	const TArray<Chaos::FImplicitObjectPtr>& GetPlacementShapes(double& OutBottom) const;

protected:
	// 允许已有建筑保留原来的根组件类型和子对象名，沿用蓝图与关卡实例保存的碰撞和外观。
	AAOPlaceableBuilding(FName OriginName, TSubclassOf<USceneComponent> OriginClass, FName MeshName);

	// 让使用、回收和拆除显示同一份建筑物品的名称和图标。
	virtual void DescribeBuilding(FInteractionOption& Option) const;
	// 仅在服务器确认本次移除后通知设施终止生产、会话和占用，卸载关卡不触发结算。
	virtual void OnBuildingRemoved() {}
	// 在组件退出前通知具体设施，此时销毁已被引擎接受。
	virtual void Destroyed() override;

private:
	// 建筑实际采用的移除方式。交互入口负责识别操作标签，技能命中直接选择拆除。
	enum class ERemoval { Recover, Dismantle };

	// 单次移除的重入保护。服务端提交期间写入，阻断同步通知带来的重复操作。
	bool bRemoving = false;
	// 展示和结算均检查目标及操作者，已进入移除流程的建筑不能再次领取。
	bool CanRemove(const APawn* Source) const;
	// 建筑唯一的移除结算。先为物品预留去向，成功销毁后提交并按移除方式决定是否生成碎片。
	bool TryRemove(const APawn* Source, ERemoval Method);
	// 从单件配方或无配方建筑的目录编号查物品，核对建筑片段必须指回当前建筑类型。
	const UAOInventoryItemDefinition* GetBuildingDefinition() const;
	// 回收返还整件，拆除按造价汇总材料。无造价时拆除仍有效，建材清单为空。
	bool BuildReturnBatch(ERemoval Method, FAOInventoryReceiveBatch& Batch) const;

	// 由该类默认模型生成的只读碰撞轮廓，预览和服务器复核共用，避免每帧重建凸包。
	mutable TArray<Chaos::FImplicitObjectPtr> PlacementShapes;
	// 简单碰撞最低点相对建筑原点的高度。首次生成轮廓时缓存，选址用它将底部贴到镜头命中的表面。
	mutable double PlacementBottom = 0;
};
