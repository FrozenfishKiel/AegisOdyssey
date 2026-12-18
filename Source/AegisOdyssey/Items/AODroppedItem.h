#pragma once

#include "AOItem.h"
#include "AODroppedItem.generated.h"

struct FAOInventoryEntry;

// 随身库存扔出的单堆实物。复用场景物拾取，物理根跟随模型大小，不生成装备或可用建筑。
UCLASS()
class AEGISODYSSEY_API AAODroppedItem : public AAOItem
{
	GENERATED_BODY()

public:
	// 关闭模型本身的碰撞，保留可复制运动的物理根。
	AAODroppedItem();

	// 在角色身边为每堆实物和共用物品袋准备落点并抛出。中途受阻时清理已生成的整批实体。
	static bool SpawnBatch(APawn& Carrier, const TArray<FAOInventoryEntry>& Contents);

	// 以最终模型尺寸配置物理根和随动的交互盒，供服务端发射和客户端接收刚体时使用。
	static void ConfigureThrownBody(UBoxComponent& Body);

	// 返回这堆的实际实例及数量，拾取时沿用整批入包检查。
	virtual FInventoryPickUp GetPickUpInventory() const override;
	// 同步本堆物品，运动由 Actor 自带的刚体复制处理。
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	// 这一堆独立持有的物品。生成时由服务器复制，拾取和各端外观均读同一份内容。
	UPROPERTY(ReplicatedUsing=ApplyAppearance)
	FPickUpInstance Stack;

	// 根据物品定义恢复网格、材质与物理盒，供生成和客户端收到物品时使用。
	UFUNCTION()
	void ApplyAppearance();
};
