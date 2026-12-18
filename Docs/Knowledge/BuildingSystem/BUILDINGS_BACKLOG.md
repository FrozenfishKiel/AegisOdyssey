# 建筑待办

**状态**　2026-12-17 开发版。普通工作台、熔炉、铁砧、烹饪锅和水井均有预置、自建、回收和拆除入口。木箱是没有制造配方的储物建筑。普通工作台和熔炉启用设施库存与订单，其余三类生产设施保留原有制造行为。试玩数值依据[首测配方与数值表](../CraftingSystem/CRAFTING_BALANCE_V1.xlsx)，实际输入输出见[配方表与验证记录](../CraftingSystem/ITEMS_AND_CRAFTING_BACKLOG.md)。

## 取水建筑

- [x] **水井基础产水。** 普通工作台消耗岩石 ×8、木板 ×4、绳子 ×2，基础 15 秒制成一口井。预置井与自建井都能在没有空杯时打水，基础 12 秒产出 4 杯饮用水。采集产量加成和溢出袋仍待接入。
  - 玩家可以反复打水、饮用来积攒空杯子。这是有意保留的获取方式：手工做杯子消耗少量材料，井边打水则花费时间。
  - 验收时从 0 个空杯子开始，分别使用自建井和场景井。无加成时每次应得 4 个水杯，喝完其中 1 杯应剩 3 个水杯、得到 1 个空杯子。另测采集产量加成及[背包溢出](../GAMEPLAY_SYSTEMS_BACKLOG.md)。

## 生产设施

| 设施 | 用途与验收 | 来源 |
| --- | --- | --- |
| 普通工作台 | 从空手开局到造出并使用第一张工作台，再在台上完成一条进阶配方 | 随身消耗木板 ×4、木棍 ×2、绳子 ×1，基础制作时间 10 秒。选中做好的工作台，瞄准有支撑且轮廓未穿入阻挡物的位置，左键放置。交互后可制作加固斧 |
| 熔炉 | 冶铁、金、银，炼钢和加工煤炭 | 普通工作台消耗岩石 ×6、木板 ×2，基础 12 秒 |
| 铁砧 | 使用金属锭打造剑与矛 | 普通工作台消耗铁锭 ×3、木板 ×2，基础 12 秒 |
| 烹饪锅 | 用生肉和木棍制作烤制品 | 普通工作台消耗铁锭 ×1、木棍 ×3、绳子 ×1，基础 10 秒 |

具体原料与成品登记在[物品与配方待办](../CraftingSystem/ITEMS_AND_CRAFTING_BACKLOG.md)。[返回知识库目录](../README.md)

## 接入新的建筑物品

从 `AAOPlaceableBuilding` 派生建筑蓝图，在 `Appearance` 设置主体模型。模型的简单碰撞同时决定占位与支撑，凹形轮廓可由多个凸包组成。建筑物品定义的 `PreferredInstanceType` 选择 `AOBuildingItemInstance`，添加 `AOFragment_Building` 并将 `BuildingClass` 指向建筑蓝图。需要制作获取时，在对应配方表把产物配置为该物品。工作台蓝图另配已有的专属配方表和交互菜单。[建筑主体](../../../Source/AegisOdyssey/Building/AOPlaceableBuilding.h) · [建筑物品](../../../Source/AegisOdyssey/Building/AOFragment_Building.h)

可制造建筑的 `ConstructionRecipe` 指向制造一件建筑的配方行。该行须只有一个产物，数量为 1，物品目录中该产物的建筑片段须指回本蓝图。普通工作台取 `DT_CraftItemData.Workbench`，其余四项取 `DT_WorkbenchRecipes` 的对应行。工作台用来加工物品的 `RecipeTable` 独立配置。[五种建筑的蓝图与造价回读](D:/workspace/AO-BuildingRemoval-20261217/verify.json)

没有制造配方的建筑将造价表和行名都留空，直接在 `UncraftedItemId` 填建筑物品编号。已填写但无法解析的造价仍按配置错误处理，不能借此跳过校验。[木箱](../../../Content/Games/Interaction/Container/Chest/BP_Chest.uasset)对应[物品 103](../../../Content/Games/Items/Buildings/Chest/BP_Chest_Definition.uasset)，回收得到可重新放置的空箱，拆除没有建材返还。两种操作都把原有实物放入掉落袋，空箱拆除不产生空袋。开局物资和专名只配在关卡实例上。[建筑查询与结算](../../../Source/AegisOdyssey/Building/AOPlaceableBuilding.cpp) · [箱子与列表验收](../InteractionSystem/PROJECT_MAP.md#9-附近交互列表验收)

### 接入拆除效果

在建筑蓝图的「类默认值」给 `FractureCollection` 选择与 `Appearance` 同一模型制作的 Geometry Collection。切割时使用模型局部原点，保留原材质并为父材质开启 `Used with Geometry Collections`。破碎时会应用本体组件当时的偏移、旋转和缩放。派生蓝图换模型后，核对该属性没有沿用父类的旧模型。

在 UE 破碎模式中可以手工切割。批量接入时可在编辑器「输出日志」运行 `AO.Building.Fracture /Game/Games/Items/Buildings/Workbench/SM_Workbench_V1.SM_Workbench_V1 24`，把路径替换为新网格，最后一个数指定切割点数。工具在网格旁创建 `GC_` 资产，已有同名资产时跳过。检查碎块并保存，再把资产指定给建筑蓝图。[编辑器切割入口](../../../Source/AegisOdysseyEditor/BuildingFracture.cpp)

长按由角色交互组件计时。若技能或其他效果带有拆除能力，在服务端确认命中后才调用以下入口，施加者传入玩家控制的角色。普通伤害没有自动拆除能力。两种调用都沿用手动拆除的建材、存货、订单和失败恢复规则，直接命中即完成，无额外耐久值。

| 命中方式 | 服务端调用和结果 |
| --- | --- |
| 指定一座建筑 | 在目标上调用 `ApplyDismantleEffect(Source)`，返回该建筑是否成功拆除。 |
| 效果指定范围 | 调用 `AAOPlaceableBuilding::ApplyDismantleInRadius(Source, Origin, Radius)`，世界坐标球心与正半径以厘米为单位。球体与建筑交互碰撞相交即命中，按建筑去重。返回成功拆除的座数，个别装袋失败只保留对应建筑。 |

拆除结算确认后，附近玩家的[控制器](../../../Source/AegisOdyssey/Player/AOPlayerController.cpp)收到一次性表现消息。碎块只在本地模拟、只与静态场景物体碰撞，静止后缩小，临时载体至多存在 3 秒。视觉消息使用不可靠传输，漏播不改变服务器的[结算结果](../../../Source/AegisOdyssey/Building/AOPlaceableBuilding.cpp)。回收不生成碎片。

## 工作台放置验收

**正式模型（2026-12-11）**　工作台的美术源是骨骼网格 `SK_Workbench_V1`。`BP_Workbench` 的预览与落地实体共用其参考姿势静态网格 `SM_Workbench_V1`，成品沿用原材质 `MI_Workbench_Facility`。静态网格有 32 个简单碰撞凸包。通用放置判定检查这些形状是否穿入阻挡物、是否至少有一处受下方支撑，各类建筑共用这条规则。[资产回读](D:/workspace/AO-WorkbenchModel-20261211/readback.json)

**正式模型实测**　在 `TestMap` 单机中，8 厘米宽的立柱托住一只桌脚、其余三脚悬空时，预览为绿色。同一根立柱移到四脚间的空隙后变红，点击保留物品。立柱托住一脚时，让障碍物穿入桌面也会变红，移开后恢复绿色。成功放下的工作台与预览位置、朝向和尺寸一致，可打开加固斧和加固镐配方。四人监听服和六客户端专服分别争放同一处，都只生成一座；其余玩家保留物品并在其他位置放置成功，各端分别同步到五座和六座正式工作台。[单机支撑与交互](D:/workspace/AO-WorkbenchModel-20261211/final-single/final01.json) · [四人监听服](D:/workspace/AO-WorkbenchModel-20261211/network4/net-model4.json) · [六客户端专服](D:/workspace/AO-WorkbenchModel-20261211/network-keys/net-final6.json)

**旧圆桌模型记录**　2026-12-11 在 `TestMap` 单机和监听服务器双人 PIE 验证。工作台配方实测 10.01 游戏秒后交付一张物品。45 厘米宽的平台承托的是当时的圆桌模型。侧面有阻挡时变红，移除后恢复绿色。放置后按 E 可访问加固斧和加固镐配方。双人争同一位置只落下一座，另一方保留物品并能换位置重试。

**事实来源**　下表链接为当前源码。实机记录来自本机的[单机流程](D:/workspace/AO-BuildPlacement-20261211/verification/single01.json)、[双人争位](D:/workspace/AO-BuildPlacement-20261211/verification/net01.json)、[背包与长按](D:/workspace/AO-BuildPlacement-20261211/verification/netpack03.json)和[距离、角色阻挡与隔墙](D:/workspace/AO-BuildPlacement-20261211/verification/reach03.json)。

**旧圆桌模型多人复测（2026-12-11）**　四人监听服中，四人同点争放只消耗一份并生成一座。随后四人分别放置，各端均同步到五座；开启 80 毫秒发包延迟、2% 模拟丢包后重复通过。另一轮使用无本地玩家的 PIE 专服和六个客户端，专服在同一帧收到六个同点请求，只生成一座，其余五人保留物品并在不同位置重试成功。最终专服和六个客户端的六座建筑位置一致。三轮均使用同机、同进程的 PIE 世界。[四人记录](D:/workspace/AO-BuildPlacement-20261211/four-player/net-four-01.json) · [模拟弱网](D:/workspace/AO-BuildPlacement-20261211/four-player/net-four-lag-01.json) · [六人专服](D:/workspace/AO-BuildPlacement-20261211/dedicated-six/net6_03.json)

在编辑器打开 `/Game/Levels/TestMap`。单人用例预留一个库存空格，准备木板 ×4、木棍 ×2、绳子 ×1。双人用例另开监听服务器与一个远端玩家的 PIE，每人准备一张工作台，记录点击前的源格数量和场内工作台数量。

| 用例 | 操作与预期 | 关联代码 |
| --- | --- | --- |
| 制作和选中 | 从随身制造菜单制作普通工作台。基础制作时间 10 秒，到时库存增加一张，场内数量不变。将成品放入快捷栏并选中，只转动镜头，预览应跟随瞄点。切换到其他格时预览消失。 | [制造交付 `HandleActiveCraftingFinished`](../../../Source/AegisOdyssey/Crafting/Components/AOCraftingComponent.cpp) · [手持生命周期 `BeginHeldUse`、`EndHeldUse`](../../../Source/AegisOdyssey/Building/AOFragment_Building.cpp) |
| 支撑和阻挡 | 从空地移到平台边缘，让一部分底面伸出边缘，其余部分仍有支撑，预览应保持绿色。瞄向空中应变红，点左键时数量不变。回到空地后让另一名角色进入建筑轮廓，应变红；让其走开，应恢复绿色。 | [模型简单碰撞 `GetPlacementShapes`](../../../Source/AegisOdyssey/Building/AOPlaceableBuilding.cpp) · [镜头选点与支撑判定 `TickComponent`、`CanPlace`](../../../Source/AegisOdyssey/Building/AOBuildingPlacementComponent.cpp) |
| 确认放置 | 在绿色位置按住左键再松开。该处只增加一张实体工作台，源格只少一张，靠近后按交互键能看到工作台专属配方。放下最后一张后预览应消失。 | [确认与服务器复核 `ConfirmPlacement`、`ServerPlaceBuilding_Implementation`](../../../Source/AegisOdyssey/Building/AOBuildingPlacementComponent.cpp) · [源格预留 `ReserveHeldUnit`](../../../Source/AegisOdyssey/Equipment/AOQuickBarComponent.cpp) |
| 双人争同一处 | 先让一人选中，另一窗口应看不到预览。再让两人瞄准同一空位，确认双方都显示绿色后同时点击。两边都只应新增一张工作台，合计消耗一张；保留物品的一方移至另一处空地，应能再次放置。 | [放置请求与实体生成](../../../Source/AegisOdyssey/Building/AOBuildingPlacementComponent.cpp) · [建筑实体复制](../../../Source/AegisOdyssey/Building/AOPlaceableBuilding.cpp) |

## 取水与设施配方验收

**事实来源**　[五种设施的放置与打开](D:/workspace/AO-AllItems-20261214/construct_after.json) · [单机取水与回滚](D:/workspace/AO-AllItems-20261214/water_final.json) · [双人采摘与两种取水](D:/workspace/AO-AllItems-20261214/net_menu.json)。下列满格、重量边界和返杯用例按单机执行，双人验证的是远端玩家采摘、装填和向场景水井下单。

在 `TestMap` 逐项重置初始库存，确认按 E 命中目标。记录操作前后的队列、快捷栏和背包合计数量及负重。双人复测由远端玩家操作，对照服务端结果。

| 场景 | 操作与预期 |
| --- | --- |
| 预置井与自建井 | 两种井各从空手、无杯、无加成、空队列开始。靠近按 E 提交一次打水，确认只排一个周期，基础耗时 12 秒，到时得到 4 杯饮用水。水分未满时喝 1 杯，应剩 3 杯水和 1 个空杯。 |
| 水面装填 | 空手或换成其他物品再按 E，数量不变。手持空杯按 E，应从手持格扣 1 个空杯并得到 1 杯水，负重净增 350 克。水分未满时喝掉它，应返还 1 个空杯，负重回到装填前。 |
| 满格与负重 | 无同类水堆且两处库存全满，手持同格 2 个空杯时装填应失败，原格和负重不变。腾一格重试应成功。另测满格只剩最后 1 个空杯时可原格置换。有空格时，剩余负重低于 350 克应拒绝，腾至恰好 350 克后可重试成功。 |
| 分表与切换 | 依次打开工作台、熔炉、铁砧、烹饪锅和水井，核对提示及各自的配方。先在熔炉烧铁锭，再到铁砧做铁剑。离开设施后应恢复随身列表，旧随身铁剑配方不可见，向错误设施提交铁剑也不得扣料或入队。 |

**核对入口**　[设施交互与可达性](../../../Source/AegisOdyssey/Crafting/AOWorkbench.cpp) · [配方选择与入队](../../../Source/AegisOdyssey/Crafting/Components/AOCraftingComponent.cpp) · [水面装填](../../../Source/AegisOdyssey/Interaction/AOFillSource.cpp) · [库存置换与回滚](../../../Source/AegisOdyssey/Inventory/AOInventoryChange.cpp) · [杯重与饮用返杯](../CraftingSystem/ITEMS_AND_CRAFTING_BACKLOG.md#空杯子实机验收)

## 建筑回收与拆除验收

**验收状态**　2026-12-17，按下列记录区分角色交互、玩家输入和双端验证。反复移除与垃圾回收只能证明当轮观察到的对象和库存行为，未进行长时间堆内存跟踪。

- [单机 PIE](D:/workspace/AO-BuildingRemoval-20261217/solo_1.json)覆盖越界取消、预置工作台回收、四轮自建后移除、满背包回收熔炉和垃圾回收后查询袋子。
- [其他三种建筑与满负重](D:/workspace/AO-BuildingRemoval-20261217/matrix_a.json)覆盖铁砧、烹饪锅和水井逐项返料。另在 60 个背包空格、负重达到 30 千克时回收熔炉、拆除普通工作台，两次均整批进袋。
- 交互侧用实际滚轮和 E 键验证了[单机](D:/workspace/AO-Nearby-20261217/flow1.json)、[双人远端](D:/workspace/AO-Nearby-20261217/net1.json)的选择、松手取消、目标替换、持续按住不误触新物体及[满负重开袋](D:/workspace/AO-Nearby-20261217/edgenet3.json)。
- [铁剑跨容器](D:/workspace/AO-BuildingRemoval-20261217/gear_1.json)覆盖手持铁剑存入工作台、回收入袋、垃圾回收后取出、空袋移除后再装备与轻击。装备只挂接一个模型，触发 `AM_SwordAttack_01`。
- [八轮垃圾回收复查](D:/workspace/AO-BuildingRemoval-20261217/lifetime_1.json)中，每轮生成熔炉、打开会话、存入两份橡木、拆除、取空袋子、清空所得并执行 `obj gc`。本局有效对象数量每次回到初始的 5 个设施、0 个掉落袋、15 个容器库存组件、7 个制造组件。退出后剩余 PIE 世界为 0。
- [原始关卡接战](D:/workspace/AO-BuildingRemoval-20261217/approach-default.json)从敌人无目标、无武器开始。玩家移动、攻击后敌人自行选中玩家，保持空手。另开局仅将铁剑放在[未选中的快捷格](D:/workspace/AO-BuildingRemoval-20261217/approach-inactive-slot.json)，敌人自行装备并打出首段轻击。[仅背包有剑](D:/workspace/AO-BuildingRemoval-20261217/approach-backpack.json)时未主动换剑，与[原有测试](D:/workspace/AO-AllItems-20261214/encounter-backpack.json)一致。
- [工作台订单测试](D:/workspace/AO-BuildingRemoval-20261217/orders.py)中，近处 AI 能使用工作台，两种移除请求均被拒绝。玩家在 [AI 接手生产时拆除](D:/workspace/AO-BuildingRemoval-20261217/orders_active.json)，袋中只剩橡木 ×4。另测[停工后满包回收](D:/workspace/AO-BuildingRemoval-20261217/orders_pausefullimage3.json)，[打开掉落袋](D:/workspace/AO-BuildingRemoval-20261217/orders_pausefullimage3-bag-ui.png)可见工作台 ×1 和橡木 ×4。两轮原会话均关闭，垃圾回收后等 6.5 秒未见额外交付。
- 双端自动化[首轮](D:/workspace/AO-BuildingRemoval-20261217/tests1/index.json)超时。改由远端发起后，[复测](D:/workspace/AO-BuildingRemoval-20261217/tests2/index.json)中 Network、Receipt、StackDrop 均成功。[首次联合测试](D:/workspace/AO-Stations-20261217/suite1/index.json)增加装袋失败重试和双人争抢，建筑、库存用例均成功，`AliveEnemyDenied` 失败。修正测试场景并[重新编译](D:/workspace/AO-Stations-20261217/build8.txt)后，[第二轮](D:/workspace/AO-Stations-20261217/suite2/index.json)及[第三轮](D:/workspace/AO-Stations-20261217/suite3/index.json)均为 16 项通过，其中 4 项带警告。
- 垃圾回收时仍会报告 [UIExtensionSubsystem](../../../Plugins/UIExtension/Source/Private/UIExtensionSystem.cpp) 未调用父类引用收集方法。[12 月 14 日的日志](D:/workspace/AO-AllItems-20261214/construct_after.log)中已出现相同警告。本轮只核对建筑与掉落袋关联的对象数量和会话，未改动这个插件。

### 运行入口与排查顺序

在编辑器结束当前 PIE，打开「输出日志」，执行 `Automation RunTests AegisOdyssey.Building.+AegisOdyssey.Inventory.StackDrop`。逐项检查 `Test Completed` 结果。Network 会加载 `/Game/Levels/TestMap`，启动同进程双人监听服，由远端角色发起操作。

| 用例 | 关键检查 | 失败时先查 |
| --- | --- | --- |
| Network | 取消拆除后等 2 秒，熔炉仍在。原料区放铁矿 ×21、木棍 ×10，成品区预置铁锭 ×3。下单冶炼 10 次，确认只剩铁矿 ×1，再关菜单拆除。两端核对远端玩家背包新增岩石 ×5、木板 ×2，袋内只有铁矿 ×1、铁锭 ×3。 | [双端测试 `FCheckBuildingRemoval::Update`](../../../Source/AegisOdysseyEditor/BuildingRemovalNetworkTest.cpp)。按 `EStep` 定位超时阶段，阶段 4 先查客户端熔炉会话和原料区是否同步到 21 份铁矿。 |
| Network 后半程 | 强制垃圾回收后等 7 秒，旧熔炉弱引用应失效，铁锭数不再增加。核对袋内实例的 `Outer`、`RuntimeOwnerActor` 和运行时定义的 `Outer` 均指向袋子。远端逐格取空后两端袋子消失、会话关闭，再回收工作台只得一张。 | [装袋 `InitializeDrop`](../../../Source/AegisOdyssey/Interaction/Containers/AOContainerInventoryComponent.cpp) · [清空 `RemoveIfEmpty`、`EndPlay`](../../../Source/AegisOdyssey/Interaction/Containers/AODroppedBag.cpp) |
| Receipt、StackDrop | 预留返还后不提交，原堆恢复到 63，两个空格恢复，无通知或临时复制登记残留。另查装袋不能重复初始化、满堆拒绝重复拖入、移出物品改归接收方。 | [库存测试](../../../Source/AegisOdyssey/TestProject/InventoryStackExchangeTests.cpp) · [`FAOInventoryChange::PrepareReceipt`、析构与 `Commit`](../../../Source/AegisOdyssey/Inventory/AOInventoryChange.cpp) |

### 手工复测与待验证边界

每组重开 `/Game/Levels/TestMap`。先记下建筑、背包、原料区、成品区、订单和地面袋子的初始状态。靠近目标，滚轮选中对应操作，长按 E 满 1.5 秒。双人用例将 PIE 设为监听服务器，玩家数设为 2。

| 用例 | 操作与验收 | 关联代码 |
| --- | --- | --- |
| 权限与取消 | 玩家分别在读条途中松键、走出范围，等 2 秒应无返还，回到原处需重新长按。让 AI 在同一可达位置查询，先确认能看到使用选项，再核对没有回收和拆除，直接请求这两项也应被拒绝。 | [`QueryOptions`、`RequestInteraction`、`TickComponent`](../../../Source/AegisOdyssey/Interaction/AOInteractionComponent.cpp) · [建筑权限 `CanExecuteInteraction`](../../../Source/AegisOdyssey/Building/AOPlaceableBuilding.cpp) |
| 返还与满背包 | 空背包回收普通工作台，应得一张。重新放置后拆除，应得木板 ×3、木棍 ×2、绳子 ×1。背包装满且无可合并堆时回收空熔炉，背包不变，原地袋内应有一座熔炉。原按键不能顺带开袋，腾出空间后再开袋取走。 | [建造配方回读](D:/workspace/AO-BuildingRemoval-20261217/verify.json) · [`ConstructionRecipe`、`BuildReturnBatch`](../../../Source/AegisOdyssey/Building/AOPlaceableBuilding.cpp) · [容量 `PlanInventoryBatch`](../../../Source/AegisOdyssey/Inventory/AOInventoryComponent.cpp) |
| 占用与订单 | 甲按[工作台步骤](SMART_OBJECTS_AND_WORKSTATIONS.md#手工步骤)开工，留一批成品和额外原料。分两局测甲操作中和停工后，乙先取消一次再完成移除。取消不应清空订单或打断生产。成功后按提交时实物核对两区存货全数进袋，未完订单已扣材料不退。检查操作位释放、相关会话关闭，等过原周期不再交付。 | [`OnBuildingRemoved`、`StopWork`](../../../Source/AegisOdyssey/Crafting/AOWorkbench.cpp) · [`HandleOwnerRuntimeInterrupted`、`EndPlay`](../../../Source/AegisOdyssey/Crafting/Components/AOCraftingComponent.cpp) |
| 双人争抢 | 甲乙同时对同一张台分别长按回收和拆除。两名玩家合计只得一种返还，存货仅一份。两端原建筑都应消失。 | [服务端 `ExecuteInteraction`、`Destroyed`](../../../Source/AegisOdyssey/Building/AOPlaceableBuilding.cpp) |
| 失败恢复 | Network 在已扣料的熔炉上临时清空成品的运行时定义，模拟背包预留后装袋失败。确认建筑、两区、订单及背包均保留，无临时袋。还原成品定义后，远端正常长按重试，只结算一次。 | [装袋失败分支](../../../Source/AegisOdyssey/Interaction/Containers/AOContainerInventoryComponent.cpp) · [返还回滚](../../../Source/AegisOdyssey/Inventory/AOInventoryChange.cpp) |

**事实来源**　[工作台与建筑移除约定](SMART_OBJECTS_AND_WORKSTATIONS.md#回收与拆除)、[单机操作脚本](D:/workspace/AO-BuildingRemoval-20261217/solo.py)、[双端复测日志](D:/workspace/AO-BuildingRemoval-20261217/tests2.log)及表内源码、资产回读与测试报告。

## 建筑破碎验收

**实测状态**　2026-12-17 开发版。[联编](../../../Saved/Verification/FurnaceUI/build5.txt)成功，[联合测试](../../../Saved/Verification/FurnaceUI/suite/index.json)16 项通过，其中 4 项带警告。网络用例覆盖两端各播一次、取消与装袋失败不播、回收不播、球体命中去重、范围外保留及远端无法直接结算。

- [蓝图回读](D:/workspace/AO-Destruction-20261217/verify.json)逐项核对六种建筑的原模型、破碎资源、偏移和造价来源。铁砧等工作台派生蓝图显式选择自己的碎块。原有父材质开启 Geometry Collection 支持，木箱的父材质来自外部插件，碎片用项目内的材质副本。[材质记录](D:/workspace/AO-Destruction-20261217/setmaterials1.json)
- [单机 PIE](D:/workspace/AO-Destruction-20261217/shards_image2.json)按顺序拆除六种建筑，逐个观察到根簇破裂、碎块位移、清理后无残留。首轮编辑器热编着色器期间曾出现灰色碎片。[独立游戏](D:/workspace/AO-Destruction-20261217/demo1.json)复核原材质及同时拆除三个目标，最终碎片数为 0。[工作台拆前](D:/workspace/AO-Destruction-20261217/demo1-Workbench-before.png) · [工作台拆后](D:/workspace/AO-Destruction-20261217/demo1-Workbench-burst.png) · [熔炉](D:/workspace/AO-Destruction-20261217/demo1-Furnace-burst.png) · [三座铁砧](D:/workspace/AO-Destruction-20261217/demo1-range-burst.png)

**性能观察**　没有改动前的旧版本基线。使用相同 DLL 在 `TestMap` 单人独立游戏内对比临时清空破碎资产引用和正常启用。两局都是 D3D11 离屏 1280 × 720、未限帧、垂直同步关闭，i9-14900KF、RTX 5070。对照角色位置、镜头、在场角色数和操作见[采样脚本](D:/workspace/AO-Destruction-20261217/measure.py)。只测首次长按开始至三座铁砧同时拆除并清理的约 19.45 秒，进图、停止采样和截图另计。

| 首轮 | 平均 FPS | P95 / P99 帧时 | 首拆最慢帧 | 再拆两次最慢帧 | 三座同时拆最慢帧 | ≥ 50 毫秒帧数 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| [关闭碎片](D:/workspace/AO-Destruction-20261217/off1.csv) | 338.62 | 3.82 / 4.81 毫秒 | 6.50 毫秒 | 6.31 毫秒 | 6.23 毫秒 | 0 |
| [开启碎片](D:/workspace/AO-Destruction-20261217/on1.csv) | 324.31 | 4.21 / 5.14 毫秒 | 25.80 毫秒 | 6.29 毫秒 | 9.19 毫秒 | 0 |

[首拆](D:/workspace/AO-Destruction-20261217/on1.log#L2114)附近有一次同步加载。[逆序复测](D:/workspace/AO-Destruction-20261217/on2.log#L2109)首拆最慢 14.57 毫秒，同帧有一次同步加载。逆序组与其他 UE 测试重叠，不能据此确定稳定开销或尖峰原因。六个预切资源在磁盘上合计约 80 MiB，未对照新旧版本的进图内存和前台帧耗。

**复测口径**　以下均为预期。先在 `/Game/Levels/TestMap` 用单机 PIE 核对画面，再用双端自动化分别检查服务端结算、破碎效果的可见范围及两端清理。每组碎片指一座建筑生成的一个 `AAOBuildingFracture` 及其本地物理组件。

### 长按拆除与回收

1. 空背包靠近普通工作台，将准心移到台面上。滚轮选中「拆除」，按 E 不满 1.5 秒就松开。等 2 秒，工作台应完整，背包和地面均无新增物品或碎片。
2. 再长按 E 满 1.5 秒。桌面和桌腿应从原位散开、落地，保留木材纹理。背包应只增加木板 ×3、木棍 ×2、绳子 ×1。
3. 立即从碎片间走过。碎块应能落在静态地面上，角色可以通过，准心对着碎块时应无交互选项。静止的碎块应陆续缩小。生成满 3 秒后，在 PIE 世界的「大纲」搜索 `AOBuildingFracture`，对应的临时 Actor 应已消失。
4. 重新开局，选「回收」并长按 E 满 1.5 秒。应只得到工作台 ×1，全程没有碎片。
5. 分局复测熔炉、铁砧、烹饪锅和水井。碎块应与各自原模型的外形、位置、朝向和大小吻合。
6. 另开一局，先打开有存货的木箱，记下物品数量。关掉箱子后长按拆除。原地应只留一个小袋，无造价的木箱不返建材。
7. 松开 E，瞄准小袋再按 E。碎块应不妨碍开袋。等碎片消失后，袋内物品应仍可按原数取走，取空后袋子和会话都应关闭。

**画面排查**　打开 [BP_Workbench](../../../Content/Games/Items/Buildings/Workbench/BP_Workbench.uasset) 的「类默认值」，核对 `FractureCollection` 是否指向 [GC_Workbench_V1](../../../Content/Games/Items/Buildings/Workbench/GC_Workbench_V1.uasset)。派生蓝图应指向各自模型的预切资源。切割和材质来源见 [FractureBuildingMesh](../../../Source/AegisOdysseyEditor/BuildingFracture.cpp)。位置、可见距离先查 [AAOBuildingFracture::Spawn](../../../Source/AegisOdyssey/Building/AOBuildingFracture.cpp)，物理碰撞和客户端到期清理再查同文件的 `BeginPlay`。

### 范围与单体拆除

结束 PIE，在「输出日志」执行 `Automation RunTests AegisOdyssey.Building.Removal.Network`。该用例自动启动双人监听服，在服务端调用建筑的单体与范围效果入口，无需配置具体技能。按[双端测试](../../../Source/AegisOdysseyEditor/BuildingRemovalNetworkTest.cpp)的阶段核对断言和 `Test Completed` 结果。

| 阶段 | 输入和预期 |
| --- | --- |
| Cancel、Use | 客户端直接施加单体效果或服务端未传入施加者都应失败。远端开始长按后取消，等 2 秒应保留熔炉，两端均无返料和碎片。 |
| Paid、Dismantle、Open | 模拟成品装袋失败，应保留熔炉、两区库存及订单，无返料、残留袋或碎片。恢复后重新长按，主机和远端各应出现一组碎片。袋子、返料、碎片可分帧到达。强制垃圾回收后等 7 秒，两端均无碎片，原袋仍可打开。 |
| Recover、Compete | 两人分别瞄准同一张工作台。远端先长按回收，主机随后抢拆。远端应只得到一张工作台，主机没有建材，两端均无碎片。 |
| Effects | 三座铁砧沿 X 轴相对球心偏移 −110、110、650 厘米。客户端直接调用或服务器传入零半径应返回 0。服务器以 200 厘米半径施加效果应返回 2，最远一座保留。原处再施加一次应返回 0。 |
| Effects、Replicated | 服务端对最远铁砧施加单体效果，应立即拆除。三座铁砧均在生成当帧移除，即使远端未见原建筑，也应收到三组碎片。三座合计新增铁锭 ×6、木板 ×6，加上前序存量，两端应读到铁锭 ×9、木板 ×8。 |
| Cull、Cleanup | 确认前三组碎片在两端均已清理，再生成两座铁砧。第一座清空破碎资源，拆除后应正常返料且无碎片。第二座将网络可见距离缩至 100 厘米，远端在此距离外仍应收到返料。连续观察 3.5 秒，远端应始终无碎片，最后主机也无残留，两端累计铁锭 ×13、木板 ×12。 |

**结算排查**　先看[建筑基类](../../../Source/AegisOdyssey/Building/AOPlaceableBuilding.cpp)。长按由 `ExecuteInteraction` 识别操作，范围效果由 `ApplyDismantleInRadius` 按交互碰撞筛选建筑并去重，单体效果由 `ApplyDismantleEffect` 直接提交。三者汇入 `TryRemove` 核对控制权、预留返还并移除建筑。物品异常再查[掉落袋的 PrepareDrop](../../../Source/AegisOdyssey/Interaction/Containers/AODroppedBag.cpp)，预备中的袋子应禁止打开，原建筑移除成功后才开放。

**双端排查**　检查[破碎效果](../../../Source/AegisOdyssey/Building/AOBuildingFracture.cpp)的初始复制和测试内的 `DebrisCount`。每组只同步生成变换和碎块资源。监听服和相关客户端应各有一个本地 `GeometryCollectionComponent`，只做物理碰撞，独立模拟和到期清理。核对各端效果组数和残留 Actor 数，碎块轨迹无需逐帧一致。
