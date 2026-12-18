#pragma once

#include "AegisOdyssey/Inventory/AOInventoryComponent.h"

// 游戏线程上的一次库存变动，可从权威源格扣量、置换一件物品或接收整批定义。
// 预留会直接改动槽位，期间同步读取能看到新数量。只有提交才发布库存通知，放弃时由析构恢复原格。
class FAOInventoryChange final : private FNoncopyable
{
public:
	// 从同一库存的不同格逐次预留扣量，供整批丢弃、单格扣料和置换共用。
	bool PrepareRemoval(UAOInventoryComponent& Owner, int32 Index, int32 Count);
	// 在权威源格预留扣量，在接收者的库存预留一个产物，并检查净重。返回 false 后应让本次变动退出作用域。
	bool PrepareExchange(const FAOInventoryEntry& Source, int32 Count, AActor& Recipient,
		TSubclassOf<UAOInventoryItemDefinition> Incoming);
	// 按统一容量预演预留默认物品，允许发放方在世界操作失败时撤回整批。特殊实例仍走实例转移。
	bool PrepareReceipt(UAOInventoryComponent& Recipient, const FAOInventoryReceiveBatch& Batch);

	// 仅在预留成功后调用一次。登记实例和槽位的复制变更，通知库存观察者，并在有产物时发布获得物品的消息。
	void Commit();
	// 放弃尚未提交的变动，精确恢复原实例和数量。
	~FAOInventoryChange();

private:
	// 一次槽位写入的落点及写入前的内容。仅在本次同步操作内有效。
	struct FSlot
	{
		// 持有该格的库存。Prepare 设置，提交与回滚据此定位真实槽位。
		UAOInventoryComponent* Inventory = nullptr;
		// 格号区分共用同一物品实例的多格，提交时也用它通知观察者。
		int32 Index = INDEX_NONE;
		// 修改前的实例及堆叠数量，用于回滚和判断复制归属变化。
		FAOInventoryEntry Before;
	};
	// 同一次扣量的原始各格。预留时逐格记录，提交统一通知来源，放弃时完整恢复。单格操作无需堆分配。
	TArray<FSlot, TInlineAllocator<1>> Removed;
	// 本次新增物品占用的各格，置换时可能与扣量格重合。提交前保留原值以便整批撤回。
	TArray<FSlot, TInlineAllocator<1>> Added;
};
