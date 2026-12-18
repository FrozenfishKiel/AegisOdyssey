#pragma once

#include "AegisOdyssey/Building/AOPlaceableBuilding.h"
#include "AegisOdyssey/Interaction/Containers/AOContainerInventoryComponent.h"
#include "SmartObjectDefinition.h"
#include "SmartObjectRuntime.h"
#include "AOWorkbench.generated.h"

class UAOCraftingComponent;
class USmartObjectComponent;
class UAnimMontage;

// 智能对象查询用这个行为类型区分生产操作位和其他世界资源。实际制造仍归制造组件。
UCLASS()
class AEGISODYSSEY_API UAOStationUseDefinition : public USmartObjectBehaviorDefinition
{
	GENERATED_BODY()
};

// 两个区共享容器的堆叠和复制规则。外部换格只能通过角色已获准的设施转移请求。
UCLASS()
class AEGISODYSSEY_API UAOStationInventory : public UAOContainerInventoryComponent
{
	GENERATED_BODY()

public:
	// 按所属设施和分区配置创建槽位，不参与设施制造的建筑没有可用格。
	virtual void BeginPlay() override;
	// 仅允许经过角色校验的换格，避免直接提交拖放绕过成品只取限制。
	virtual bool CanAcceptInventoryEntryAtSlot(const FAOInventoryEntry& Incoming, int32 Index) const override;
	// 在确认不会反向换入物品的情况下，把源格移入可合并堆叠或空格。
	bool Transfer(UAOInventoryComponent* Source, int32 Index, UAOInventoryComponent* Destination);

private:
	// 当前同步转移允许接收的实例。只由 Transfer 在提交期间设置，普通拖放不获得写入资格。
	const UAOInventoryItemInstance* AcceptedItem = nullptr;
};

UCLASS(Blueprintable)
class AEGISODYSSEY_API AAOWorkbench : public AAOPlaceableBuilding
{
	GENERATED_BODY()

public:
	// 装配建筑碰撞、制造队列和两个独立的库存分区。
	AAOWorkbench();
	// 只检查设施配置和角色能否接触，不要求玩家界面，也不将浏览等同于开工。
	bool CanUse(const APawn* Pawn) const;
	// 提供使用、接手或停止工作，并保留建筑的公共操作。
	virtual void GatherInteractionOptions(FInteractionOptionBuilder& Builder) override;
	// 按实际角色复查操作资格，拒绝过时选项。
	virtual bool CanExecuteInteraction(const FGameplayTag& Action, const FGameplayEventData& Data) const override;
	// 使用只打开设施。明确接手或满足队首条件后追加订单，均可恢复生产。
	virtual bool ExecuteInteraction(const FGameplayTag& Action, const FGameplayEventData& Data) override;
	// 返回实际供料区，旧设施没有独立库存。
	UFUNCTION(BlueprintPure, Category="Crafting")
	UAOInventoryComponent* GetInputInventory() const { return bUsesStationInventory ? Input : nullptr; }
	// 返回成品存放区，角色只能取出。
	UFUNCTION(BlueprintPure, Category="Crafting")
	UAOInventoryComponent* GetOutputInventory() const { return bUsesStationInventory ? Output : nullptr; }
	// 工作台持有的唯一生产队列。使用随身队列的旧设施返回空。
	UFUNCTION(BlueprintPure, Category="Crafting")
	UAOCraftingComponent* GetProduction() const { return bUsesStationInventory ? Production : nullptr; }
	// 查询当前实际操作者，自动设施没有常驻操作者。
	UFUNCTION(BlueprintPure, Category="Crafting")
	APawn* GetWorker() const { return Worker; }
	// 让角色在实际开工前占用智能对象操作位，已有同一操作者时可继续追加订单。
	bool BeginWork(APawn* Pawn);
	// 在移动、攻击、放弃或完工时释放操作位，正在加工的进度归设施保留。
	void StopWork();
	// 在计时回调和工作期间复核角色状态，防止中断与交付同帧时额外发物。
	bool CanOperate(const APawn* Pawn) const;
	// 在经过距离和会话校验后，转移一格原料或取出一格成品。
	bool TransferItem(APawn* Pawn, UAOInventoryComponent* Source, int32 SlotIndex);

	// 设施支持的配方集合。蓝图选择，制造组件据此解析行和学习条件。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Crafting")
	TObjectPtr<UDataTable> RecipeTable;
	// 供玩家浏览和提交订单的菜单。仅玩家会话需要，AI 无须创建界面。
	UPROPERTY(EditDefaultsOnly, Category="Crafting")
	TSubclassOf<UCommonActivatableWidget> MenuClass;
	// 设施蓝图配置的使用名称，交互列表展示，不影响配方选择。
	UPROPERTY(EditDefaultsOnly, Category="Crafting")
	FText InteractionText;
	// 设施能否自行供应原料。开启后才接受无材料且耗时为正的配方。
	UPROPERTY(EditDefaultsOnly, Category="Crafting")
	bool bSuppliesMaterials = false;
	// 是否由建筑持有库存和订单。已配置分区的设施开启，未迁移的旧配方入口仍使用角色队列。
	UPROPERTY(EditDefaultsOnly, Category="Crafting")
	bool bUsesStationInventory = false;
	// 生产是否需要角色持续操作。手工台中途离开会暂停，自动设施不依赖操作者存活。
	UPROPERTY(EditDefaultsOnly, Category="Crafting", meta=(EditCondition="bUsesStationInventory"))
	bool bRequiresOperator = true;
	// 原料区的格数。容器初始化读取，限制可存材料，不限制建筑负重。
	UPROPERTY(EditDefaultsOnly, Category="Crafting", meta=(ClampMin="1"))
	int32 InputSlotCount = 24;
	// 成品区的格数。容器初始化读取，决定整单容量和恢复生产的条件。
	UPROPERTY(EditDefaultsOnly, Category="Crafting", meta=(ClampMin="1"))
	int32 OutputSlotCount = 12;

protected:
	// 注册手工设施的操作位，自动设施只进出库存和队列。
	virtual void BeginPlay() override;
	// 仅在操作期间检查实际移动、攻击、失去控制和不可达。
	virtual void Tick(float DeltaSeconds) override;
	// 成功移除时中断生产，撤销使用和观察关系。此处不经手建筑返还。
	virtual void OnBuildingRemoved() override;
	// 场景退出也要释放占用和监听，不触发返还。
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	// 向观察这座设施的客户端同步当前操作者。
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	// 当前角色能否接手已支付的队首配方，供列表和服务端共同判断。
	bool CanResume(const APawn* Pawn) const;
	// 生产操作位的定义资产。只用于智能对象的空间查询和占用。
	UPROPERTY(EditDefaultsOnly, Category="Crafting")
	TSoftObjectPtr<USmartObjectDefinition> UseDefinition;
	// 角色操作期间播放的可选循环动作。由设施配置，工作结束时仅停止这段动作。
	UPROPERTY(EditDefaultsOnly, Category="Crafting")
	TObjectPtr<UAnimMontage> WorkMontage;
	// 服务端确认的实际操作者，复制到客户端用于交互选项和动画。
	UPROPERTY(ReplicatedUsing=OnRep_Worker)
	TObjectPtr<APawn> Worker;
	// 根据操作者变化结束上一个动作，并让新操作者播放本设施配置的工作动作。
	UFUNCTION()
	void OnRep_Worker(APawn* Previous);
	// 操作位的引擎注册组件。只在权威世界注册，避免客户端自行抢占。
	UPROPERTY(Transient)
	TObjectPtr<USmartObjectComponent> UsePosition;
	// 子系统发放的独占凭证。工作开始时取得，停止或建筑销毁时归还。
	FSmartObjectClaimHandle Claim;
	// 两个库存分别拥有原料和成品，制造流程与建筑移除结算读取相同的实物。
	UPROPERTY(VisibleAnywhere, Category="Crafting")
	TObjectPtr<UAOStationInventory> Input;
	// 产物只由制造组件交付到这里，角色通过相同的库存转移入口取出。
	UPROPERTY(VisibleAnywhere, Category="Crafting")
	TObjectPtr<UAOStationInventory> Output;
	// 设施订单与计时的唯一所有者，操作者变化不会替换组件。
	UPROPERTY(VisibleAnywhere, Category="Crafting")
	TObjectPtr<UAOCraftingComponent> Production;
};
