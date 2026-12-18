---
title: Inventory Equipment Project Map
tags:
  - knowledge
  - inventory-equipment
  - project-map
aliases:
  - Inventory Equipment Project Map
  - 库存与装备项目地图
---

# 库存与装备项目地图

**状态**　现行类职责与接入约定，2026-12-18 更新物品格继承、选择与丢弃。本文覆盖物品定义、获得、持有、使用、装备和制造的交界处。相邻系统的整体分工见[全工程系统职责](../SYSTEM_RESPONSIBILITIES.md)。

## 1. 按改动内容找负责的类

| 要改变什么 | 负责的类及写入边界 |
| --- | --- |
| 登记新物品、确定物品类型 | `FAOItemCatalogRow` 在总表中关联 ID 与定义。`UAOGameData` 解析目录。`UAOInventoryItemDefinition` 描述名称、标签、片段和默认实例类型，新物品优先配现有定义蓝图。[目录行](../../../Source/AegisOdyssey/Items/AOItemCatalogTypes.h) · [定义](../../../Source/AegisOdyssey/Inventory/AOInventoryItemDefinition.h) |
| 一类物品有哪些能力和配置 | `UAOInventoryItemFragment` 是组合入口。`UAOFragment_SetStats` 配置单重、是否可堆叠和上限；`UAOFragment_InventoryIcon` 提供库存图标；`UAOFragment_Consumable` 定义一次使用的效果、等级和可选返还物；`UAOFragment_SkillSource` 引用技能定义。片段的运行职责按各自语义决定。[现有片段](../../../Source/AegisOdyssey/Inventory/Fragments) |
| 一件物品正在被谁持有、使用时执行什么 | `UAOInventoryItemInstance` 保存物品身份、定义与运行时归属，暴露 `CanUseFromInventory` / `TryUseFromInventory` 及手持生命周期。基类将一次性消耗交给片段，穿戴类可重写使用。实例可被多个槽引用，扣量要以实际源格为准。[实例](../../../Source/AegisOdyssey/Inventory/AOInventoryItemInstance.cpp) |
| 对象在世界中如何被拾取 | `AAOItem` 提供交互选项及拾取内容；`UPickUpableStatics` 把已有实例或定义模板组装成接收批次。世界 Actor 的表现、碰撞和交互生命周期由世界物管理。[世界物](../../../Source/AegisOdyssey/Items/AOItem.cpp) · [拾取转换](../../../Source/AegisOdyssey/Interaction/PickUpable.cpp) |
| 选择和丢弃物品 | [物品格父类](../../../Source/AegisOdyssey/UI/Common/Inventory/AOInventorySlotBase.cpp)记录同一面板、同一库存的选择，菜单保存格号、实例与数量。[控制器会话](../../../Source/AegisOdyssey/Interaction/AOInteractionSessionComponent.cpp)提供操作者和外部访问范围。[来源库存](../../../Source/AegisOdyssey/Inventory/AOInventoryComponent.cpp)在服务器复核并预留整批。[掉落实物](../../../Source/AegisOdyssey/Items/AODroppedItem.cpp)按拾取片段、装备实体、建筑主体的顺序查模型，每堆单独抛出，其余合装一个[掉落袋](../../../Source/AegisOdyssey/Interaction/Containers/AODroppedBag.cpp)。生成受阻时清理整批并还原预留。 |
| 确定发给哪个容器 | `FAOInventoryReceiveBatch` 描述一批待接收的物品。`UAOInventoryStatics` 收集角色开放的库存并选择能收下整批的容器，选中的容器执行写入。`UAOBackPackComponent` 提供角色背包和该容器的观察更新。[统一入包](../../../Source/AegisOdyssey/Inventory/AOInventoryStatics.cpp) |
| 指定一个场景宝箱开局装什么 | 关卡或箱子蓝图填写 `AAOChest::InitialContents`。箱子在服务端开始运行时把清单交给自己的库存。开箱、关箱与再次开箱都读取现有槽位。[箱子初始化](../../../Source/AegisOdyssey/Interaction/Containers/AOChest.cpp) |
| 建筑移除时物品去哪里 | 回收返还建筑物品，拆除按造价返还材料。无配方的木箱可回收整件，拆除没有建材返还。非空返还批次按背包格数、堆叠和负重预留，放不下时整批与箱内或设施两区的实际存货同袋。未完成订单的耗材不进入存货。[建筑移除](../../../Source/AegisOdyssey/Building/AOPlaceableBuilding.cpp) · [预留与回滚](../../../Source/AegisOdyssey/Inventory/AOInventoryChange.cpp) · [掉落袋](../../../Source/AegisOdyssey/Interaction/Containers/AODroppedBag.cpp) |
| 一个格子里有什么、有多少、能否移入 | `FAOInventoryEntry` 的实例和数量构成单格事实；`FAOInventoryList` 负责槽位的 Fast Array 复制。`UAOInventoryComponent` 持有本容器的列表，校验容量、负重、扣量与交换，提交后通知。向它增加通用行为须能说明受影响的库存不变量及现有调用方。[库存组件](../../../Source/AegisOdyssey/Inventory/AOInventoryComponent.h) |
| 使用物品时需要同时扣量、交付产物 | `FAOInventoryChange` 是一次同步操作的临时对象。它预留实际槽位，维护数量、堆叠、净重与复制一致性。提交发布变化，放弃恢复原槽。预留期间同步读取能看到暂存值；调用方在同一作用域内完成。普通扣料也复用其扣量提交。产物类型和提交条件由发起玩法提供。[库存变动](../../../Source/AegisOdyssey/Inventory/AOInventoryChange.cpp) |
| 从谁身上拿、能否操作对方库存 | `UAOInteractionSessionComponent` 和 `UAOContainerInteractionSessionModel` 校验当前会话的使用或交换请求，再调用库存执行。存放东西归目标库存，交互资格归会话。[会话写入入口](../../../Source/AegisOdyssey/Interaction/Session/AOContainerInteractionSessionModel.cpp) |
| 是否能制作、何时交货 | 角色按等级和已学工艺取得资格，设施表限定配方。普通工作台和熔炉各自的制造组件只扣本台原料，只交本台成品区。下单时计入未交货的订单，交付时满格则等腾格。角色只能取出成品，取回时仍检查角色的格数和负重。[设施库存与队列](../BuildingSystem/SMART_OBJECTS_AND_WORKSTATIONS.md) · [配方行](../../../Source/AegisOdyssey/Crafting/Data/AOCraftingRecipeTypes.h) · [制造组件](../../../Source/AegisOdyssey/Crafting/Components/AOCraftingComponent.cpp) |
| 采集什么、掉落多少 | `UGA_Harvest` 驱动采集，`UAOHarvestResolver` 解析工具与目标，`UAOHarvestableComponent` 更新节点状态。工具特性归采集定义及 `UAOHarvestToolFragment`，发放的资源回到统一入包。[采集结算](../../../Source/AegisOdyssey/Harvest/System/AOHarvestResolver.cpp) · [工具片段](../../../Source/AegisOdyssey/Harvest/Fragments/AOHarvestToolFragment.h) |
| 选中并放置建筑物品 | 建筑定义配 `UAOFragment_Building` 并选择 `UAOBuildingItemInstance`。手持实例驱动本机选址，服务器从快捷栏记录的真实来源格预留一份，成功生成才提交。[建筑物品](../../../Source/AegisOdyssey/Building/AOFragment_Building.h) · [放置](../../../Source/AegisOdyssey/Building/AOBuildingPlacementComponent.cpp) |
| 手持、穿戴或装备技能 | `UAOQuickBarComponent` 持有手持实例和来源槽；`UAOWeaponManagerComponent` 管授予句柄，`UAOEquipmentInstance` 管生成和销毁的装备 Actor。[装备附加组件](../../../Source/AegisOdyssey/Equipment/Features/AOEquipmentFeatureAction_AddComponents.cpp)中，由服务器授予且开启复制的组件由权威端创建和移除。客户端收到手持物通知时复用复制结果，避免同一装备重复订阅角色输入。长期穿戴归 `UAOFormalEquipmentManagerComponent`，技能槽与技能授予归 `UAOSkillComponent`。[手持装备实例](../../../Source/AegisOdyssey/Equipment/AOEquipmentInstance.cpp) · [技能槽](../../../Source/AegisOdyssey/SkillSystem/Components/AOSkillComponent.cpp) |
| 生存数值、现有重量 | `UAOSurvivalAttributeSet` 承载角色水分、饱食度与负重属性。恢复条件与幅度由生存效果及其计算决定，`UGA_AOSurvival` 用库存重量汇总刷新角色负重。UI 和 AI 读取这些结果。[生存效果](../../../Source/AegisOdyssey/AbilitySystem/AOEffects/AOSurvivalEffects.cpp) · [生存能力](../../../Source/AegisOdyssey/AbilitySystem/Abilities/GA_AOSurvival.cpp) |
| 显示物品、提示获得、操作菜单 | `UAOInventoryMessageSubsystem` 分发获得消息，`UAOHUDViewModelComponent` 将结果接入 HUD。`UMVVM_InventoryMenu` 持有界面快照，`UAOInventoryUI` 发起操作。按钮可用性只用于反馈，服务端在实际使用时重新校验。[消息](../../../Source/AegisOdyssey/Inventory/AOInventoryMessageSubsystem.cpp) · [菜单](../../../Source/AegisOdyssey/UI/Widgets/Inventory/AOInventoryUI.cpp) |

## 2. 如何判断该改数据还是框架

- **用手中容器装填。** 关卡上的 `AAOFillSource::Product` 配装填产物。来源读取消耗片段的 `ReturnedContainer` 判断需要哪种空容器。快捷栏的 `ReserveHeldUnit` 核对实际手持格，库存的 `PrepareExchange` 按置换后的净重和格数预留，成功才提交。建筑放置不传置换物，仍只扣一份。[场景来源](../../../Source/AegisOdyssey/Interaction/AOFillSource.cpp) · [手持来源](../../../Source/AegisOdyssey/Equipment/AOQuickBarComponent.cpp) · [库存置换](../../../Source/AegisOdyssey/Inventory/AOInventoryChange.cpp)
- **设施自己提供全部原料。** 水井使用 `AAOWorkbench` 的交互会话和专属配方表，仍由角色队列交付。蓝图的 `InteractionText` 只决定提示。`bSuppliesMaterials` 允许该设施接受无材料、耗时为正的配方，一次请求只排一个生产周期。普通配方仍按实际库存计算。[制造入口](../../../Source/AegisOdyssey/Crafting/Components/AOCraftingComponent.cpp) · [设施配置](../../../Source/AegisOdyssey/Crafting/AOWorkbench.h)

- **新增消耗品。** 改名字、重量、堆叠上限、已有效果或返还类型，配物品目录与定义片段。若同类物品需要一种新的消耗行为，在消耗片段或相应实例表达。属性恢复条件或算法由对应的 GE、执行计算与属性集维护。
- **新增配方或来源。** 橡木能加工出几块木板归配方，采集一次能收几份橡木归采集。二者以相同的物品定义交给库存，请求成功后才产生获得提示。
- **修改共享库存。** 一个合法理由是满格时的通用置换需要复用腾出的源格，并在失败时保留原物品。另一个是所有获得入口必须遵守同一种堆叠身份。现有普通入包仍用显示名和单重判断同堆，消耗置换还核对定义类；这是已有兼容行为。以后调整堆叠身份要同时核对预检、按定义发放、实例拾取、交换和置换，新增物品规则按定义或领域标签识别。[堆叠实现](../../../Source/AegisOdyssey/Inventory/AOInventoryComponent.cpp)
- **类名与实际实现。** `UAOInventoryManagerComponent` 当前是只有构造函数的抽象 Pawn 组件。实际槽位位于具体库存组件；新增物品逻辑按上表归属。[现有类](../../../Source/AegisOdyssey/Inventory/AOInventoryManagerComponent.h)

### 现有代码里容易误判的边界

- 库存组件的 `GetOrCreateContextMenuViewModel` 和制造组件的 `GetOrCreateCraftingContextMenuViewModel` 目前负责菜单对象的创建与复用。这个对象挂在哪里，与谁有权决定消耗、穿戴或制作是两件事。新增菜单动作由 UI 发请求，对应玩法检查并提交。[库存菜单](../../../Source/AegisOdyssey/UI/Widgets/Inventory/AOInventoryUI.cpp) · [制造菜单](../../../Source/AegisOdyssey/UI/Widgets/Crafting/AOCraftingRecipeListWidget.cpp)
- `TryUseItemAtSlot` 目前直接把持续手持请求转交快捷栏，也校验一次性使用的源格。新的手持效果沿实例的 `BeginHeldUse` / `EndHeldUse` 接入。当物品移出来源格，快捷栏负责结束手持。[库存入口](../../../Source/AegisOdyssey/Inventory/AOInventoryComponent.cpp) · [手持状态](../../../Source/AegisOdyssey/Equipment/AOQuickBarComponent.cpp)
- `FAOInventoryChange::PrepareExchange` 当前的玩法调用者是消耗片段。它支持从一个源格扣量并交付一件指定产物；多人交易、制造队列和跨帧预留都有不同的生命周期。普通扣料共享 `PrepareRemoval`，制造仍然由制造组件管理多格材料计划及失败恢复。[库存置换](../../../Source/AegisOdyssey/Inventory/AOInventoryChange.cpp) · [材料计划](../../../Source/AegisOdyssey/Crafting/Components/AOCraftingComponent.cpp)

## 3. 统一入包链

优先看：

- `Source/AegisOdyssey/Inventory/AOInventoryStatics.*`
- `Source/AegisOdyssey/Inventory/AOInventoryComponent.*`
- `Source/AegisOdyssey/Inventory/AOBackPackComponent.*`

当前正式语义是：

1. 外部系统先把结果翻译成 `FAOInventoryReceiveBatch`
2. 再统一走 `UAOInventoryStatics::TryAddInventoryBatchToActor(...)`
3. 先尝试角色开放的快捷栏能否接收整批。收不下时，再按接收优先级尝试其他可接收容器，包括背包。
4. 一次普通接收选定一个容器。该容器成功提交后分发获得消息。消耗置换的落点有单独约束，会优先并入已有的同定义物品堆，再选空槽。

**跨持有者的整格转移。** 设施、角色和掉落袋的生命周期彼此独立。跨 Actor 换格与[建筑存货入袋](../../../Source/AegisOdyssey/Interaction/Containers/AOContainerInventoryComponent.cpp)都由 [`CopyStackToOwner`](../../../Source/AegisOdyssey/Inventory/AOInventoryComponent.cpp) 在接收方创建实例和运行时定义副本，复制登记随持有者更新。同一角色换格仍保留原实例。并堆只转数量。取空后由袋子复查内容、结束相关会话并移除自身。[建筑验收](../BuildingSystem/BUILDINGS_BACKLOG.md)

## 4. 库存内右键使用链

优先看：

- `Source/AegisOdyssey/Inventory/AOInventoryComponent.*`
- `Source/AegisOdyssey/Inventory/AOInventoryItemInstance.*`
- `Source/AegisOdyssey/UI/Widgets/Inventory/AOInventoryUI.cpp`
- `Source/AegisOdyssey/UI/Widgets/Inventory/AOInventoryItemContextMenuWidget.cpp`

当前正式链路是：

1. UI 右键菜单先问 `CanUseFromInventory(...)`
2. 点击“使用”后走 `TryUseItemAtSlot(...)`
3. 对持续手持物品，服务端由角色快捷栏记录来源容器、槽号和物品实例。背包右键使用也走这条路径。
4. 对一次性使用，服务端调用 `TryUseFromInventory(...)`。食物效果生效后扣减数量，正式穿戴物品进入定义指定的穿戴槽。

以饮用水和面包为例。面包的消耗片段成功施加效果后返回待扣数量 1，权威库存调用 `ConsumeItemAtSlot`。饮用水的片段先用 `PrepareExchange` 预留一份水和一个空杯的位置，再申请恢复效果。至少一个效果成功才提交，待扣数量为 0，避免再扣一次。所有效果被拒绝则原槽恢复。水分已满是否拒绝恢复归生存效果；能否放下空杯归库存；是否返杯归消耗片段。[消耗片段](../../../Source/AegisOdyssey/Inventory/Fragments/AOFragment_Consumable.cpp) · [单机与双人验收](../CraftingSystem/ITEMS_AND_CRAFTING_BACKLOG.md#空杯子实机验收)

**接入物品格**　新格子继承 `UAOInventorySlotBase`，在同一分区下用 `SetSlotContext` 绑定格号、库存和实例。默认继承范围选择、同类选择、勾选和右键丢弃。子类重写输入或菜单时，调用父类保留通用行为，跳过父类可替换对应行为。确实不允许丢弃的库存可重写 `CanDropFrom` 直接返回 `false`，界面与服务端都会拒绝。计入负重、允许统一入包和允许丢弃分别判断。

**统一物品格多选与丢弃手工验收**　在 `TestMap` 按 `Tab` 打开背包。将两把铁剑、木棍 ×5 和另一堆无模型材料放入背包，中间留一空格。快捷栏另放一把铁剑，记下负重。

1. 在背包中按住 `Shift`，先左键点中间一件物品定起点，再点一端，随后改点另一端。应从原起点正反向选择，跳过空格，勾号和边框随选区更新。按 `Alt + 左键` 点铁剑，应只勾选背包内同一定义的两把剑。右键点未选的木棍应只操作该格。点空格清除勾选。检查 [UAOInventorySlotBase 的输入、绘制和菜单](../../../Source/AegisOdyssey/UI/Common/Inventory/AOInventorySlotBase.cpp)。
2. 选中一把铁剑和两堆材料，右键点已选格，核对“丢弃选中”的格数再执行。铁剑和一个袋子应从角色身前抛出并碰撞落地。仅所选格清空，负重减少。拾回剑，按 `E` 打开袋子，核对木棍 ×5 和另一堆材料。取一堆后袋子保留，取空后面板关闭、袋子消失，负重恢复。检查 [SpawnBatch](../../../Source/AegisOdyssey/Items/AODroppedItem.cpp) 和 [RemoveIfEmpty](../../../Source/AegisOdyssey/Interaction/Containers/AODroppedBag.cpp)。
3. 分别从快捷栏、装备栏和有来源物品的技能槽右键丢弃，检查手持、穿戴和对应技能是否随物品移出而解除。单件装备应保留“卸下”，多选时不提供单件操作。空格和无来源物品的技能不能丢弃。检查 [装备格菜单](../../../Source/AegisOdyssey/UI/Widgets/FormalEquipment/AOFormalEquipmentSlotUI.cpp) 和 [技能槽来源](../../../Source/AegisOdyssey/UI/Widgets/Skill/AOSkillSlotUI.cpp)。
4. 分别打开箱子、掉落袋和有权查看的他人库存，重复多选与右键丢弃。角色物品应从持有者身前抛出，容器及设施物品从操作者身前抛出。在生产设施原料区和成品区分别试单击取出、两次 `Shift + 左键` 选区、`Alt + 左键` 选同类及右键丢弃。选择不得触发取出或跨区。检查 [容器格输入](../../../Source/AegisOdyssey/UI/Common/Inventory/AOContainerSlot.cpp) 和 [ExecuteInventoryItemContextAction](../../../Source/AegisOdyssey/UI/Widgets/Inventory/AOInventoryUI.cpp)。
5. 双人时由远端玩家分别从本人和外部库存丢弃，两端核对来源格、落地物和拾回数量。让另一人换走选中物或改变堆数，再提交旧菜单，或在会话失效后重发旧请求，均应整批拒绝。另试长矛在胸前和回退位置均受阻时连同材料丢弃，原格应保留且地面无残留，移到空地重试只掉一批。检查 [ServerDropInventoryItems 与 CanAccessInventory](../../../Source/AegisOdyssey/Interaction/AOInteractionSessionComponent.cpp)、[DropItemsOnAuthority](../../../Source/AegisOdyssey/Inventory/AOInventoryComponent.cpp) 和 [扣量与回滚](../../../Source/AegisOdyssey/Inventory/AOInventoryChange.cpp)。

## 5. 快捷栏与持续手持

- `Source/AegisOdyssey/Equipment/AOQuickBarComponent.*`
- `Source/AegisOdyssey/Inventory/AOInventoryItemInstance.*`
- `Source/AegisOdyssey/Equipment/AOWeaponManagerComponent.*`

物品实例类的 `QuickBarUse` 决定快捷栏行为。

| 模式 | 选中槽的内容改变 | 玩家主动按下槽键 |
| --- | --- | --- |
| `None`（普通物品默认值） | 只更新库存 | 只选择该槽 |
| `Held`（手持装备默认值） | 开始使用新实例，移出或耗尽时结束 | 切换该实例的手持状态 |
| `OnSelect`（正式穿戴物品默认值） | 只更新库存 | 执行一次库存使用 |

快捷栏的 `GetHeldItem()` 返回当前手持实例。服务端提交库存变化时核对来源槽，客户端通过同一个复制属性接收手持变化。新增非武器手持物品可在实例蓝图中选择 `Held`，通过 `OnHeld` 和 `OnReleased` 设置及清理使用效果。这两个事件也会在客户端收到状态变化时执行，权威玩法修改由服务端处理。

武器管理器授予及回收定义中的能力，并通知装备实例进入或结束装备状态。装备实例负责生成、挂接与销毁装备表现 Actor。穿戴栏独立维护五个正式穿戴槽。

**选中格实机验收**　切槽异常先查 [SetActivateIndex_Implementation](../../../Source/AegisOdyssey/Equipment/AOQuickBarComponent.cpp)，边框错位再对照 [GetActiveSlotIndex](../../../Source/AegisOdyssey/Equipment/AOQuickBarComponent.h) 和 [NativePaint](../../../Source/AegisOdyssey/UI/Common/Inventory/AOQuickBarSlot.cpp)。

1. 在 `/Game/Levels/TestMap` 开始游戏，确认 HUD 只高亮 1 号格。上滚一格向右到 2，下滚回 1，再下滚到最右的 0，上滚回 1。
2. 将铁剑放入 1 号格，留空 3 号格。按 `3` 确认空格高亮，按 `1` 拿起铁剑，再按 `1` 收起，边框仍留在 1 号格。
3. 按 `Tab` 打开背包，关闭后再打开，两次都应看不到物品栏选中框。与其他角色交互时，双方物品栏也应无选中框。每次关闭界面后，确认 HUD 仍高亮原格。

## 6. 正式装备栏长期穿戴链

优先看：

- `Source/AegisOdyssey/Equipment/Formal/AOFormalEquipmentDefinition.*`
- `Source/AegisOdyssey/Equipment/Formal/AOFormalEquipmentInstance.*`
- `Source/AegisOdyssey/Equipment/Formal/AOFormalEquipmentManagerComponent.*`
- `Source/AegisOdyssey/Equipment/Formal/AOFormalEquipmentSlotInventoryComponent.*`
- `Source/AegisOdyssey/Inventory/Fragments/AOFragment_FormalEquipment.*`

当前正式主链可以概括成：

**正式装备定义 → 正式装备实例 → 正式装备槽库存投影 → 正式装备管理器 → 能力授予与穿戴外观**

其中：

- `UAOFormalEquipmentDefinition` 负责静态定义
- `UAOFormalEquipmentInstance` 是库存里真实移动的实例
- `UAOFormalEquipmentSlotInventoryComponent` 是五槽库存投影
- `UAOFormalEquipmentManagerComponent` 才是“角色当前穿了什么”的真相层

库存交换提交后，管理器只处理实例发生变化的槽。旧实例收回装备实体，旧授予按来源回收。新实例沿用 [SpawnEquipmentActors](../../../Source/AegisOdyssey/Equipment/AOEquipmentInstance.cpp) 生成定义中 `ActorToSpawn` 指定的实体。能力集和外观分别可选。角色退出时由管理器清理仍在身上的装备。

可穿戴物品在 `/Game/Games/Equipment/Wearables` 中按系列配置。定义蓝图指定实体类，实体蓝图继承 [AAOFormalEquipmentItem](../../../Source/AegisOdyssey/Items/AOFormalEquipmentItem.h)，用 `EquipmentDefinition` 指回拾取定义。与角色共用骨架的衣物在实体蓝图上配置 `DefaultSkeletalMesh` 并开启 `Follow Character Pose`，挂到角色主网格，不填骨骼插槽。各件的布料由自身网格决定。背包预览沿角色挂接树读取网格和姿势，不再运行一份布料模拟。

**穿戴实机验收**　在 `/Game/Levels/TestMap` 从空装备栏开始。布、皮、铁、银、金、青铜、钢的起始 ID 依次为 104、108、112、116、120、124、128。每组连续四件依次为头部、护甲、手套、裤靴。

1. 控制台逐件执行 `GiveItem 104 1`，将 ID 依次换为 105 至 107。按 `Tab` 确认四件已入库，右键「使用」或拖入对应槽。核对预览和实机各有四件，靴子仍用鞋图标，穿上应连裤腿一起显示。其余六套逐组复测。
2. 布装穿齐后用 `GiveItem 113 1` 取得铁甲。拖到项链槽应被拒绝，铁甲和布衣都留在原位。再拖到护甲槽，布衣应回到铁甲原格，其余三件不变。关闭背包，用 `GiveItem 7 1` 取得铁剑，持剑跑停、转向、轻击，再开背包检查姿势和外观。
3. 背包无空格时右键装备槽选「卸下」，原装备应保留。腾出一格重试，核对同一实例回包，角色和预览同步移除该件。反复换装、卸下后检查旧 Actor、网格组件和布料解算均已释放。穿着装备结束 PIE，复查退出清理。

关联代码位置　[穿戴与回收 · SyncFormalEquipmentFromInventoryProjection、ReleaseSlot、EndPlay](../../../Source/AegisOdyssey/Equipment/Formal/AOFormalEquipmentManagerComponent.cpp) · [骨骼跟随 · InitializeActorSpawnConfig](../../../Source/AegisOdyssey/Items/AOFormalEquipmentItem.cpp) · [预览 · SyncAppearance](../../../Source/AegisOdyssey/UI/Widgets/Inventory/AOInventoryCharacterPreview.cpp)

## 7. 正式装备栏当前固定骨架

当前已经锁定的槽位骨架是五个唯一槽：

1. `Helmet`
2. `Armor`
3. `Gloves`
4. `Necklace`
5. `Boots`

这一槽位顺序当前不只是 UI 排列，也是正式装备库存投影与运行时真相同步的索引基础。

## 8. 当前 ViewModel 与 UI 承接层

优先看：

- `Source/AegisOdyssey/UI/ViewModel/Inventory/MVVM_InventoryMenu.*`
- `Source/AegisOdyssey/UI/Widgets/FormalEquipment/AOFormalEquipmentBarUI.*`
- `Source/AegisOdyssey/UI/Widgets/FormalEquipment/AOFormalEquipmentSlotUI.*`

当前正式装备栏已经不是“UI 直接扒组件状态”。

当前承接方式是：

1. `FormalEquipmentSlotInventoryComponent` 更新 `FormalEquipmentList`
2. `AOFormalEquipmentBarUI` 监听 `OnFormalEquipmentListChangedDynamic`
3. 单槽 Widget 消费槽位快照并负责右键卸下/拖拽判定

所以正式装备栏当前已经进入“库存投影 -> ViewModel -> Widget”这条观察链。

**背包角色预览实机验收**　在 `/Game/Levels/TestMap` 分别用 1280×720、1920×1080 运行以下步骤。

1. 空手时按 `Tab` 打开背包。中央应清晰显示当前玩家正面全身，身体、衣物材质和动作与实机同步。若外观不符，先查 [NativeTick 通过 GetOwningPlayerPawn 取得的角色](../../../Source/AegisOdyssey/UI/Widgets/Inventory/AOInventoryCharacterPreview.cpp)，再查 `SyncAppearance` 读取的可见部件和挂点。
2. 关闭背包，在控制台依次输入 `GiveItem 7 1` 和 `GiveItem 8 1`。若铁剑已自动拿起，直接检查，否则按铁剑所在格的数字键。再按木矛所在格的数字键切换，按同键收起。每个状态下用 `Tab` 开关背包，对照实机核对武器、握姿和挂件。收起后即使格子仍选中，也不应残留已卸下的武器。
3. 在预览区按住左键左右拖动，移出区域后松开，再移动鼠标。只有预览模型应随拖动旋转，松手即停。持剑时，在相同分辨率和界面缩放下按原尺寸对照前后画面，确认肩线平滑、剑刃细节清晰，转动时亮边不闪烁、轮廓无明显阶梯。关窗确认玩家朝向未变，重开应恢复正面。拖动异常查 [NativeOnMouseMove 与鼠标捕获](../../../Source/AegisOdyssey/UI/Widgets/Inventory/AOInventoryCharacterPreview.cpp)。
4. 关闭背包，在普通工作台选择「使用」。中央库存格应可见、可操作，无角色预览遮挡。若两者重叠，查 [BindStationInventories](../../../Source/AegisOdyssey/UI/Layouts/AOLayout_Inventory.cpp) 对 `SetPreviewActive` 的调用。
5. 在明暗两种背景下按原尺寸查看整个背包。图标细线应连贯，底部按键清晰，拖动滚动条时边缘无明显锯齿或闪烁。拖动预览和换装时检查人物、武器有无残影。改变界面缩放后重开背包，复查清晰度和对齐。

## 9. 当前继续排查时的阅读顺序

如果后续继续整理或排查，当前推荐顺序是：

1. `AOInventoryStatics.*`
2. `AOInventoryComponent.*`
3. `AOInventoryItemInstance.*`
4. `AOBackPackComponent.*`
5. `AOFormalEquipmentDefinition.*`
6. `AOFormalEquipmentInstance.*`
7. `AOFormalEquipmentSlotInventoryComponent.*`
8. `AOFormalEquipmentManagerComponent.*`
9. `AOFormalEquipmentBarUI.*`
10. `AOFormalEquipmentSlotUI.*`
11. `AOQuickBarComponent.*`
12. `AOWeaponManagerComponent.*`

## 10. 事实来源

第 1 至 4 节的类定义、权威写入入口和调用方见各行源码链接。空杯制作、实际菜单使用、满格恢复和双人复制的运行证据见上方验收记录。其余系统职责以源码复核为依据。

本轮主要从下面三篇历史文档提炼，并结合当前代码核对：

- `Notice/HistoryNotice/正式装备栏系统方案锁定说明-2026-05-14.md`
- `Notice/HistoryNotice/消耗品与库存右键使用设计方案-现状-方案-实施阶段.md`
- `Notice/HistoryNotice/快捷栏数字键切换导致装备动画不播放-GAS Scope Lock问题排查说明.md`

沉淀后的稳定文档分别是：

- [[库存与装备已锁定设计]]
- [[正式装备栏与库存使用链说明]]
- [[库存与装备已知边界与历史偏差]]
