#pragma once

#include "AegisOdyssey/Interaction/InteractableTarget.h"
#include "AegisOdyssey/Inventory/InventoryInterface.h"
#include "GameFramework/Actor.h"
#include "AODroppedBag.generated.h"

class UAOContainerInventoryComponent;
struct FAOInventoryEntry;
struct FAOInventoryReceiveBatch;

// 复用场景容器的交互、取物和复制。内容取完后关闭仍指向这个袋子的会话，随即清理空袋。
UCLASS()
class AEGISODYSSEY_API AAODroppedBag : public AActor, public IInteractableTarget, public IInventoryInterface
{
	GENERATED_BODY()

public:
	// 配置袋子外观、交互范围和容器面板。
	AAODroppedBag();

	// 在给定地面点准备一个装好物品的袋子。由来源决定何时完成生成，撤销时销毁临时袋。
	static AAODroppedBag* PrepareDrop(UWorld& World, const FVector& Ground, const FRotator& Rotation,
		const TArray<FAOInventoryEntry>& Contents, const FAOInventoryReceiveBatch& Overflow);

	// 提供独立的打开操作，地面掉落物不参与建筑回收和拆除。
	virtual void GatherInteractionOptions(FInteractionOptionBuilder& Builder) override;
	// 仅接受仍在场的角色对本袋发起的打开操作。
	virtual bool CanExecuteInteraction(const FGameplayTag& Action, const FGameplayEventData& EventData) const override;
	// 确认本袋允许打开后，把库存和对应操作交给查看者的会话组件。
	virtual bool ExecuteInteraction(const FGameplayTag& Action, const FGameplayEventData& EventData) override;
	// 返回袋内实际槽位，供容器会话读取和取物。
	virtual UAOInventoryComponent* GetInventoryComponent() override;
	// 交互列表与面板共用掉落袋名称。
	virtual FText GetContainerTitle() const override { return Open.TargetName; }
	// 保留已有蓝图和容器库存测试读取具体组件的入口。
	UFUNCTION(BlueprintPure, Category = "AO|Container")
	UAOContainerInventoryComponent* GetChestInventoryComponent() const { return ChestInventory; }

protected:
	// 在引擎首次同步物理状态前为抛出的袋子启用场景碰撞，原地生成的袋子仍只参与查询。
	virtual void PostNetReceive() override;

	// 只在服务器观察库存，空袋销毁结果随 Actor 同步到各端。
	virtual void BeginPlay() override;
	// 清除观察和待执行的空袋检查，关闭仍在访问本袋的会话。
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	// 掉落时接收的实物库存。服务端填充并监听取空，客户端从该组件接收槽位复制。
	UPROPERTY(VisibleAnywhere, Category="Container")
	TObjectPtr<UAOContainerInventoryComponent> ChestInventory;
	// 掉落袋唯一的交互定义。构造时确定操作和面板，查询与提交共用同一个标识。
	UPROPERTY()
	FInteractionOption Open;

	// 库存变化后延至下一帧再检查是否已取空，避免销毁正在广播的库存。
	void OnContentsChanged();
	// 若又有物品放入则保留袋子，否则请求服务器移除。
	void RemoveIfEmpty();

	// 服务端待执行的空袋检查。库存观察回调用它合并同帧通知，复查后清空，离开世界时取消。
	FTimerHandle EmptyCheck;
};
