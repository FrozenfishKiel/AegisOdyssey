# 智能对象与工作台制造

**文档状态**　2026-12-18，本地开发版。设施队列和分区库存只接入普通工作台与熔炉。铁砧、烹饪锅和水井维持原有制造行为，未确定的玩法不在本次范围内。

[知识库目录](../README.md) · [建筑清单与放置验收](BUILDINGS_BACKLOG.md) · [物品与配方清单](../CraftingSystem/ITEMS_AND_CRAFTING_BACKLOG.md)

## 已确认的玩法

**玩家和 AI 只是控制器不同。** 玩家用输入选择操作，AI 根据目标选择操作。两者共用角色能力、制造资格检查和物品结算。AI 使用工作台无需打开玩家界面。建筑回收与拆除另有明确的玩家权限限制。

### 选择对象和操作

交互列表按附近的对象分组，组内操作全部展开。玩家选中具体对象的操作，再按交互键执行。例如地上有木材，旁边有一张工作台，玩家可以选「拾取木材」，也可以选这张工作台的「使用」「回收」或「拆除」。

默认选择跟随准星。玩家主动滚动选择后，保持手动选择，直到选中的对象离开交互范围或消失。附近物品增减时，只更新变化的条目，不能让玩家选中的操作跳到别的对象上。暂时不可用的操作保留在原位置，置灰并显示原因。滚轮仍可选中该项，但不能执行。条件恢复不会自动触发操作。

列表样式可以调整。交互键和滚轮提示沿用项目已有按键图标。

### 回收与拆除

工作台、熔炉等都属于建筑物品。建筑提供回收和拆除两种公共操作，使用、制造等功能由具体建筑提供。**目前只有玩家控制的角色可以回收或拆除建筑。** 有人使用、有订单或正在生产，本身均不阻止回收或拆除。两项目前都需长按 1.5 秒。

| 长按完成的操作 | 建筑本体 | 建筑内实际存放的物品 |
| --- | --- | --- |
| 回收 | 整件建筑物品进入背包，放不下时落入地面小袋 | 全数放入原地的掉落小袋 |
| 拆除 | 建筑消失，每种建造材料的数量分别乘以 80%，再四舍五入取整返还 | 全数放入原地的掉落小袋 |

- 拆除**普通工作台**时，按造价 4 块木板、2 根木棍和 1 根绳子，返还 3 块木板、2 根木棍和 1 根绳子。
- 拆除**存有 20 块木板的熔炉**时，20 块存货全部进袋。另按制造熔炉所需的 6 块岩石和 2 块木板，返还 5 块岩石和 2 块木板。熔炉自身的冶炼配方不参与计算。

**成功回收或拆除时，清空该设施的全部未完成订单，已扣材料一律不退。** 这包括正在制作、暂停和排队未开工的部分。原料区剩余的材料和成品区尚未取走的产物都属于现存物品，全数进袋。取消长按或返还交付失败时，保留建筑、库存和任务，不触发惩罚。

例如已扣除 10 件的用料，3 件已入成品区且尚未取走，第 4 件正在制作，后面还有 6 件排队。成功移除后，3 件成品进袋，其余 7 件的用料全部损失。

### 工作台、库存与配方解锁

工作台需要具备制造和存放物品的能力。设施的制造表限定可以加工的配方，配方规定投入、产物和耗时。未来解锁新配方后，仍须在支持它的设施上制作。例如解锁一条仅限熔炉的冶炼配方，普通工作台仍不能接这笔订单。

**设施库存按原料区和成品区分开，两区各有独立的格子。** 玩家和 AI 遵守相同的存取规则。

普通工作台和熔炉共用[容器格](../../../Source/AegisOdyssey/UI/Common/Inventory/AOContainerSlot.cpp)。单击仍取出，按住 Shift 点击起止格可选择区间，Alt 点击可选择该区全部同类，再右键丢弃。操作只作用于当前分区内仍在库存中的物品，已扣给订单的材料不在其中。参见[物品格接入与验收](../InventoryEquipment/PROJECT_MAP.md)。

**建筑库存不设负重上限。** 原料区和成品区各自按可用格数和物品堆叠上限判断容量。物品保留自身重量。角色取走物品时，接收方仍按角色库存的格数和负重规则结算，未能取走的物品留在原区。

- **原料区**供角色放入材料。普通工作台直接接收从背包或快捷栏拖入的物品，点击原料格可取回。设施制造只从当前这座设施的原料区取料。显示材料数量、计算可制作次数和服务端扣料时均只看这里。角色背包、成品区、其他设施和附近箱子里的物品不参与补足。随身制造仍从角色库存取料。
- **成品区**由本设施的制造系统放入产物。角色可以取出或丢弃，不能存入，也不能通过交换把其他物品放回成品区。

例如制作 1 份良布需要 2 份羊毛。原料区和角色背包各有 1 份时，工作台可制作 0 份，尝试下单不会消耗羊毛。将背包里的羊毛存入原料区后，掌握配方的角色即可制作 1 份良布。做好的良布进入这张工作台的成品区，换人操作也不会改变它的存放位置。

**配方知识归角色，谁学谁能做。** 对需要学习的配方，发起制作和接手未完成订单都要检查当前角色本人是否掌握。角色换到另一座支持该配方的设施仍然会做。其他角色不会因共用设施、查看订单或提供材料而获得制作资格。

例如玩家做完一半后离开，没学过这条配方的 AI 无法接手。原订单保持暂停，进度和材料不变。该 AI 学会后，或换成已掌握配方的角色，就可以从原进度继续。熔炉已启动的自动冶炼不需要角色在旁接手。

### 设施制造队列与换人接手

**每座生产设施持有自己的制造队列。** 角色离开后，订单和进度留在这座设施。换到另一张同类工作台，看到的是另一张台自己的队列。随身制造仍使用角色队列。

- **普通工作台需要角色操作。** 下单开工或接手后，角色进入工作状态。关闭菜单继续工作，单纯站在台前或查看菜单不会开工。移动、攻击、离开或选择「停止工作」时暂停并释放操作位。原角色回来或其他具备制作资格的角色选择「继续制作」时，从暂停处继续同一笔订单。玩家与 AI 可以互相接手。换人不会重复扣除已支付的材料，也不会再次发放已完成的成品。
- **熔炉可以自行运转。** 冶炼开始后，操作者可以离开。只要其他生产条件仍满足，熔炉就继续加工。熔炉有正在进行的订单时，操作位置可以是空闲的。

以普通工作台的橡木板配方为例，每份橡木制成 2 块橡木板。玩家下单 5 次，完成 2 次后离开，工作台保留剩余 3 次。AI 接手后只需继续这 3 次。整笔订单合计消耗 5 份橡木，产出 10 块橡木板。反过来由 AI 开工、玩家接手，结果相同。

### 成品区容量与暂停生产

1. **下单时检查整笔订单。** 按成品区现有物品、可合并的堆叠和空格，先计入本设施队列中尚未交付的产物，再判断新订单的全部产物能否放下。空间不足时拒绝新订单，不扣料、不入队。已入库的成品只算一次。
2. **生产时复查下一批。** 若下一批产物实际放不下，暂停队列并保留进度，不把产物丢到地上。腾出足够空间后，熔炉满足其他生产条件即可继续，普通工作台还需要具备资格的角色操作。恢复时不重复扣料或交付。

例如成品区还能容纳 10 块橡木板，已有订单尚需交付 6 块。每次加工产出 2 块，新订单做 2 次恰好能放下，做 3 次则超出容量。等待交付的数量仅用于核对空间，不能提前取走或作为存货掉落。

## 系统对接约定

| 职责 | 由谁决定和执行 |
| --- | --- |
| 选择与长按 | 交互系统收集对象提供的操作，以目标实例和操作标识保持选择。长按结束时服务端复核原角色、原目标和原操作。目标失效就取消，本次按键不能转去打开新掉落的小袋。 |
| 使用设施 | 智能对象（Smart Object）负责查找、预约、占用和释放操作位置。玩家与 AI 使用同一套资格检查。操作位的占用、制造队列的进度和界面的开关分别表示不同事实。 |
| 制造与物品转移 | 制造系统校验配方、组织扣料、推进订单和交付。每个库存负责自己的槽位、数量与接收条件。玩家界面和 AI 都通过相同的角色能力请求操作。 |
| 移除建筑 | 建筑系统在查询选项和服务端提交时都检查操作权限，核对占用、订单和库存并结算返还与掉落，重复请求只能结算一次。成功移除时，设施结束操作、释放占位，阻止被中断任务随后交付成品。 |

### 设施销毁与清理验收

- 成功移除只结算一次。设施停止生产计时和交付重试，解除库存订阅，结束使用会话和待处理请求，释放智能对象的预约与占位。关卡卸载或 `EndPlay` 兜底清理时不发放物品。
- [库存转移](../../../Source/AegisOdyssey/Inventory/AOInventoryComponent.cpp)中的 `CopyStackToOwner` 将跨建筑的实例和运行时定义复制给接收者。物品进袋后分别核对[实例](../../../Source/AegisOdyssey/Inventory/AOInventoryItemInstance.cpp)的 `RuntimeOwnerActor`、`Outer` 和复制归属，确保原建筑销毁后物品状态仍完整。
- 反复放置、使用、移除并触发垃圾回收，检查旧设施没有残留回调、占位或引用。远端客户端应仍能取走袋内物品，数量和实例状态与移除前一致。

## 工程现状

- **操作入口。** 玩家和 AI 都向角色的 `UAOInteractionComponent` 查询并提交目标与操作标签。选择「使用」时玩家打开设施界面，AI 在服务端记录弱引用，后续操作重新校验目标。菜单关闭和停工分开处理。
- **普通工作台的可达范围。** 使用、回收和拆除共用[交互距离和视线判断](../../../Source/AegisOdyssey/Interaction/AOInteractionComponent.cpp)。从角色位置到最近的交互碰撞表面不超过 200 厘米，且视点至该点无遮挡。普通工作台开窗、存取和操作期间也遵守此规则。
- **操作位。** 普通工作台在服务端注册 [SO_ProductionStation](../../../Content/Games/Items/Buildings/SO_ProductionStation.uasset) 的一个操作位。开工或接手才预约并占用，停工、完工或销毁时释放。熔炉不需要占位。本轮验证的是已到达设施的角色共用操作，未接入 NPC 自主选工或寻路。
- **配方和学习。** 沿用普通工作台 33 条、熔炉 6 条、随身 9 条的制造表。要增加需学习的配方，将配方行放进支持它的设施表并填写 `RequiredKnowledge`。角色在服务端通过 `LearnRecipe` 学会对应工艺，等级要求仍需满足。留空时沿用等级条件。本轮未给现有配方增加学习门槛，未设置学习道具或跨存档保存。
- **订单与库存。** `bUsesStationInventory` 决定是否使用该设施的原料区、成品区和制造组件，`bRequiresOperator` 决定是否需要持续操作。角色组件提交请求，设施组件持有订单。普通工作台和熔炉均从原料区扣料，成品由设施保管。随身制造与未迁移的设施沿用角色队列。
- **移除。** 背包装不下返还物时，当前实现将返还物和原有存货放在同一个小袋。普通停工保留订单，成功移除才清空该设施的订单。服务端结束操作和会话，组件销毁时拆除监听，迟到的请求须重新通过目标和来源检查。
- **表现。** 工作状态由占位和订单决定。可在设施配置工作蒙太奇，当前未绑定专用动作。

### AI 制作加固斧的现有能力

按[现有配方](../CraftingSystem/ITEMS_AND_CRAFTING_BACKLOG.md)，简易斧可以随身制作，工作台用简易斧 1 把、木板 2 块、绳子 1 根制作加固斧。AI 到台后能请求使用、转移物品、提交配方、停工和接手。当前没有把这些操作串成一项能自主选台、走到台前、投料、等待并取货的任务。已有接手测试由脚本安排位置和操作顺序，不能作为自主制斧的证据。

## 待讨论

1. **接手后的速度。** 试玩时保留完成比例，剩余部分按新操作者的制造速度推进，待确认。
2. **库存容量。** 原料区和成品区的格数由设施配置。普通工作台暂用 24 格和 12 格，熔炉暂用 12 格和 6 格，均为试玩值。
3. **怎样获得配方？** 哪些配方默认掌握，哪些需要学习？玩家和 AI 通过什么途径学习？
4. **同时掉落时是否合袋？** 目前同袋，作为试玩处理。

## 工作台实机验收

**复测方法。** 在编辑器打开 `/Game/Levels/TestMap`。先单机，再以监听服务器和一个远端客户端复测。沿橡树旁 Y 约 −500 的设施列，从 X 约 −1500 向负方向依次找到普通工作台和熔炉。每组重新开局，确认两区为空、队列为空、无人操作。

**排查入口。** 找不到操作先查[角色交互](../../../Source/AegisOdyssey/Interaction/AOInteractionComponent.cpp)的 `QueryOptions`。操作位异常查[工作台](../../../Source/AegisOdyssey/Crafting/AOWorkbench.cpp)的 `BeginWork` 和 `StopWork`。存取查[设施面板](../../../Source/AegisOdyssey/UI/Layouts/AOLayout_Inventory.cpp)的 `TransferStationSlot`。扣料、进度和交付查[制造组件](../../../Source/AegisOdyssey/Crafting/Components/AOCraftingComponent.cpp)的 `TryRequestCraftRecipeOnAuthority`、`PauseProduction` 和 `HandleActiveCraftingFinished`。

### 手工步骤

1. 在操作端控制台执行 `GiveItem 2 5`，确认随身有 5 份橡木。站定后滚轮选「普通工作台」组下的「使用」，按 E。原料区为空时，橡木板应缺料，尝试制作不会消耗背包物品。
2. 从背包或快捷栏把橡木拖进「原料」格，确认原料区有 5 份。右键「橡木板」选「制作全部」，核对原料清空、队列有 5 次。关菜单后站定，等首批完成再移动。重开应看见 2 块橡木板、剩余 4 次，等待超过单次基础时长 3 秒仍不增长。
3. 关菜单，选「继续制作」按 E。分别在下一批完成前用实际攻击和「停止工作」打断，确认每次都释放操作位并保留进度。再次接手做到结束，合计只得 10 块橡木板。试向成品区放入物品应被拒绝，点击成品应能取出。
4. 双端由远端下单，主机在同一台尝试接手，确认操作位只属于一人。远端停工后主机接手，两端核对同一队列和成品数。再交换下单人与接手人，确认没有二次扣料或重复交付。
5. 另开一局重复第 1、2 步，停工后先取消一次回收长按，再完成长按。取消时库存和订单保留，成功时按移除前实物核对小袋，超过原订单耗时也不能再出货。另起一局改用拆除，核对造价返还与存货分开结算。

### 熔炉独立界面与计时

[熔炉蓝图](../../../Content/Games/Items/Buildings/Furnace/BP_Furnace.uasset)的 `MenuClass` 指向 [WBP_FurnaceMenu](../../../Content/Games/UI/InventoryMenu/WBP_FurnaceMenu.uasset)。在 UMG 设计器中调整三栏和底部快捷栏的位置。左侧是背包，右侧是 12 格炉料。中间从上到下是配方及其用料、炉次和 6 格成品。配方、用料和队列的排列在 [WBP_FurnaceRecipes](../../../Content/Games/UI/InventoryMenu/Crafting/WBP_FurnaceRecipes.uasset) 中调整。半透明底、标题条、背包、快捷栏、容器格、配方条目、进度条和右键菜单沿用现有界面。

[菜单代码](../../../Source/AegisOdyssey/UI/Layouts/AOLayout_Furnace.cpp)在激活时观察当前炉子的库存。首次打开且没有选择时，默认展示第一条可见配方的需求。换炉和关闭时解除原库存监听。存取通过角色的 `RequestStationTransfer` 提交，配方和炉次由[共用制造控件](../../../Source/AegisOdyssey/UI/Widgets/Crafting/AOCraftingRecipeListWidget.cpp)读取[制造视图](../../../Source/AegisOdyssey/UI/ViewModel/MVVM_Crafting.cpp)。切换来源时，只在当前可见列表中查询选中配方的详情。

每个熔炉实例在 [AAOWorkbench 构造函数](../../../Source/AegisOdyssey/Crafting/AOWorkbench.cpp)里创建自己的 `StationProduction`。[制造组件](../../../Source/AegisOdyssey/Crafting/Components/AOCraftingComponent.cpp)持有订单和 `ActiveCraftingTimerHandle`。服务端的 `RefreshActiveCraftingTimer` 只为队首当前一轮向世界计时器注册回调。`HandleActiveCraftingFinished` 交付成功后推进下一轮，成品区满时等待腾格。炉次的进度条按服务端时间显示进度。关闭窗口、换配方和操作者离开都不会重置生产计时。设施移除或组件结束时清理计时器。

**复测步骤**

1. 在 TestMap 用 `GiveItem 5 4`、`GiveItem 9 1`、`GiveItem 33 1` 准备铁矿、木棍和煤炭，靠近熔炉 A 按 E。物品只在角色身上时，尝试制作铁锭应保持队列为空且不扣料。从背包或快捷栏拖进右侧炉料，点一格取回再投入。拖到成品区时库存不变。
2. 两条铁锭配方使用同一产物图标和名字，选中后看「需求材料」区分木棍和煤炭。右键木棍配方选「制作一个」，再右键煤炭配方选「制作全部」。两单各扣 2 份铁矿和 1 份对应燃料。无加成时依次用时 6 秒和 4 秒。按 Q 或 Tab 关闭，重新打开后点击成品取出 2 个铁锭。另投入 3 份煤矿，右键煤炭选「制作十个」，应按可用材料制作 3 次，共得 6 份煤炭。
3. 用 `GiveItem 101 1` 另放一座熔炉 B。关闭 A 后离开，检查 B 没有 A 的订单。两台炉子先后下单，移除 B 后 A 应继续生产且只交付一次。远端操作时同步检查两端库存、订单和角色所得。
4. 另开一局，成品区只剩 1 个铁锭的空间时，备足两次用料。提交第一笔后立即再提交一次，第二笔应被拒绝且不扣料。腾出空间后再试。

**排查入口**　菜单不对先查 [OpenWorkbench](../../../Source/AegisOdyssey/Interaction/AOInteractionSessionComponent.cpp) 传递的菜单类与会话目标。两条工艺在 [DT_FurnaceRecipes](../../../Content/Games/Character/CraftingMoudle/DT_FurnaceRecipes.uasset) 中分别是 `IronIngot` 和 `CoalSmeltIron`。串炉先查 `GetOrderOwner` 和 `RequestStationTransfer`，重复扣料查 `TryRequestCraftRecipeOnAuthority`。

**实机记录**　2026-12-17，[独立回读](../../../Saved/Verification/FurnaceUI/readumg.log)确认熔炉菜单、两区容量、原配方表、自动生产和破碎资产。[独立游戏实测](../../../Saved/Verification/FurnaceUI/umg_final.json)用实际控件的拖放与按钮事件核对两种投料来源、取回、拒绝向成品区投料、六条配方、三种制作数量、关窗重开和取货。[制作中](../../../Saved/Verification/FurnaceUI/umg_final-second.png) · [右键菜单](../../../Saved/Verification/FurnaceUI/umg_final-menu.png) · [首轮出货](../../../Saved/Verification/FurnaceUI/umg_final-active.png)

[双人监听服远端](../../../Saved/Verification/FurnaceUI/netumg_drawn.json)通过 E 进入熔炉，投入两份铁矿与一根木棍，右键下单后关闭并离开，再进入取回一个铁锭。各阶段的客户端与服务端库存和炉次相符。[双炉实测](../../../Saved/Verification/FurnaceUI/dual_render.json)确认两台炉子有不同的生产组件。先开工的炉子已交付一件时，后开工的炉子仍在第一轮。移除后者并执行垃圾回收，前者仍交付满两件。重新使用普通工作台时仍打开原菜单。带鼠标落点的界面用例在开启渲染的游戏或 PIE 下复测。

[落点诊断](../../../Saved/Verification/FurnaceUI/geometry_check.log)中，无渲染模式已经创建 12 个炉料格，炉料区和来源格的屏幕尺寸却都是 0×0，拖放未命中且没有转移物品。[带渲染复测](../../../Saved/Verification/FurnaceUI/netumg_drawn.log)中，炉料区为 428×312 个布局单位，拖放成功。无渲染诊断另有退出菜单 `MVVM_Escape` 绑定错误，带渲染的熔炉用例中未出现。

[联合自动化](../../../Saved/Verification/FurnaceUI/suite_umg/index.json)首次通过 14 项。建筑移除和工作台远端存取用例补上准心瞄准、关窗后等待游戏视角恢复，随后[两项复测](../../../Saved/Verification/InteractionTrace_1217/suiteFocus2/index.json)均成功。随后[最终联编](../../../Saved/Verification/InteractionTrace_1217/build5.log)成功。[同一构建的完整回归](../../../Saved/Verification/InteractionTrace_1217/suite1/index.json)保留原 16 项并加入战斗控制恢复，17 项全部通过，其中 4 项有警告，包括快捷栏能力实例缺失、导航数据和 UI 扩展的引用收集。

**性能记录**　同一 TestMap 单人 PIE，D3D11，1274×790，预热后按五秒完整窗口统计。平均帧率按总帧数除以总秒数。渲染线程和 RHI 的 PIE 读数接近零，不能据此比较。[统计与采样条件](../../../Saved/Verification/FurnaceUI/performance-summary.json)

| 界面 | 时长 | 平均 FPS | 游戏线程 | GPU | ≥50 毫秒的帧 | 最长帧 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| [此前的自绘版](../../../Saved/Verification/FurnaceUI/perf_slate2.log) | 55.06 秒 | 114.40 | 6.86 毫秒 | 8.68 毫秒 | 1 | 63.34 毫秒 |
| [UMG 首轮](../../../Saved/Verification/FurnaceUI/perf_umg.log) | 55.04 秒 | 112.13 | 6.67 毫秒 | 8.62 毫秒 | 2 | 1692.72 毫秒 |
| [UMG 复测](../../../Saved/Verification/FurnaceUI/perf_umg2.log) | 50.05 秒 | 115.01 | 7.38 毫秒 | 8.58 毫秒 | 1 | 53.56 毫秒 |

两次 UMG 采样期间同机均有编译，期间项目也有联编。首轮两次超过一秒的间隔发生在交付完成和第二次关窗后，复测没有重现，原因未确定。复测第 4244 帧在重开时耗时 53.56 毫秒，其中游戏线程 51.77 毫秒。以输入和 CommonUI 接管日志的间距估计，新版首次打开和重开约 36、51 毫秒，[原背包菜单](../../../Saved/Verification/FurnaceUI/perf_before.log)约 37、50 毫秒，自绘版约 8、9 毫秒。该间距不能当作画面呈现时间。

### 换人、容量和销毁复测

- 在 [TestMap 换人用例](D:/workspace/AO-Stations-20261217/station.py)中，玩家和 AI 各开工一次，另一方通过 `RequestInteraction` 请求接手。核对占用期间被拒、释放后成功，两次加工共扣 2 份橡木并交付 4 块橡木板。此用例单独控制 AI 行动，只验证共用能力。
- 在编辑器自动化测试中运行 [AegisOdyssey.Crafting.Station.HandoffAndCapacity](../../../Source/AegisOdyssey/TestProject/StationProductionTests.cpp)。检查未学角色不能开工或接手、学习后能继续、成品区恰好够与再多一批的边界、生产中满格后腾格只交付一次。失败时核对 `KnowsRecipe` 和 `HasOutputSpace`。
- 运行 [AegisOdyssey.Building.Removal.Network](../../../Source/AegisOdysseyEditor/BuildingRemovalNetworkTest.cpp)，按上文清理验收核对两端建筑消失、旧会话失效、垃圾回收后小袋仍可取物。若有迟到交付，先检查 `OnBuildingRemoved` 和计时器。

### 只看到回收、拆除时怎样复测

2026-12-17 在 TestMap 普通工作台长边端部复现。角色中心离台心约 235 厘米，已能接触台沿，旧的 `CanUse` 仍因中心距离超过 225 厘米拒绝使用。改后同一位置显示三个操作。8 次不同站位的探测中，原有 6 次能回收却没有使用，改后为 0 次。超出台沿范围时三个操作一起消失。

- [同位置修复前](../../../Saved/Verification/WorkbenchReach_1217/range_before-edge.png) · [修复后](../../../Saved/Verification/WorkbenchReach_1217/range_after-edge.png) · [按 E 进入工作台](../../../Saved/Verification/WorkbenchReach_1217/range_after-open.png)
- [站位与遮挡复测](../../../Saved/Verification/WorkbenchReach_1217/range_after.json)覆盖近处反复开窗、站在台沿开窗、隔墙关闭、移除遮挡后重新按 E 以及离场关闭。移除遮挡不会自动开窗。
- [远端用例](../../../Source/AegisOdysseyEditor/StationTransferNetworkTest.cpp)让远端角色站在旧上限外，验证三项同时可见、存料、制作、停工、接手和取货。[本次制造与交互回归](../../../Saved/Verification/WorkbenchReach_1217/index.json)共 10 项，全部通过。证据保存在本机，复测命令见[运行记录](../../../Saved/Verification/WorkbenchReach_1217/运行命令.txt)。

**性能样本。** [改前](../../../Saved/Verification/WorkbenchReach_1217/range_before.log)和[改后](../../../Saved/Verification/WorkbenchReach_1217/range_after.log)均为 TestMap 单机离屏 PIE、D3D11、视口 968×550。排除预热、截图和尾段后，第 3 至 8 个完整窗口的总帧数除以总秒数为 118.82 和 115.78 FPS。两组各有 2 帧达到 50 毫秒，最慢分别为 58.34 和 72.20 毫秒。改后慢帧在再次开窗时出现，另有并行编译，无法单独归因。两次拍照耗时另计，未验证前台独占运行的帧率。

### 实测记录

2026-12-17，[开发编辑器构建](D:/workspace/AO-Stations-20261217/build8.txt)通过。[联合报告](D:/workspace/AO-Stations-20261217/suite3/index.json)中建筑 2 项、制造 5 项、交互 5 项、库存 4 项全部成功。初轮活体敌人用例未正确初始化生命值，改为回读角色的实际生命值，复测覆盖满血、1 → 0 → 1 和相应的背包访问权限。

- **交互与长按。** TestMap [单机](D:/workspace/AO-Nearby-20261217/flow1.json)和[远端](D:/workspace/AO-Nearby-20261217/net1.json)覆盖滚轮切换、按 E 取消与完成、目标消失和原地重建。[同名物品](D:/workspace/AO-Nearby-20261217/twins.json)、[满槽合堆](D:/workspace/AO-Nearby-20261217/slots.json)、[空杯条件恢复](D:/workspace/AO-Nearby-20261217/water2.json)与[远端遮挡、重新开袋](D:/workspace/AO-Nearby-20261217/netfinal.json)另测。回收后继续按住不会打开新袋。[小袋与空行复测](D:/workspace/AO-Nearby-20261217/finalui.json)
- **拾取通知。** 清除通知容器的设计样例后，[重新加载](D:/workspace/AO-Nearby-20261217/readnotice.log)未报错。[同屏实拍](D:/workspace/AO-Nearby-20261217/finalui-list.png)只出现已获得的岩石图标、名称和数量，旁边的工作台操作与地面蘑菇仍可分别选择。
- **工作台与熔炉。** [单机记录](D:/workspace/AO-Stations-20261217/station_4.json)覆盖背包不补料、停工后恢复、移动打断、双向交接、不能抢占、取货、离开熔炉后自动交付。两次木板加工共用 2 份橡木，产出 4 块板。AI 到达位置由脚本控制。
- **移除和垃圾回收。** [反复生成和移除](D:/workspace/AO-BuildingRemoval-20261217/lifetime_1.json)共 8 轮。每轮回收垃圾后，关卡内设施、掉落袋、容器库存和制造组件都恢复到初始的 5、0、15、7 个。该结果只验证这些对象的数量，不能证明进程绝无泄漏。[满包回收与取消](D:/workspace/AO-BuildingRemoval-20261217/solo_1.json) · [暂停订单和实物](D:/workspace/AO-BuildingRemoval-20261217/orders_pausefullimage3.json) · [装备跨容器后取回](D:/workspace/AO-BuildingRemoval-20261217/gear_1.json)
- **实际输入。** [D3D11](D:/workspace/AO-Stations-20261217/visible_2.json) 和 [D3D12](D:/workspace/AO-Stations-20261217/visible_3.json) 均在 TestMap 中按 E 打开，关菜单仍在工作，挥剑后暂停，继续制作后[成品入库](D:/workspace/AO-Stations-20261217/visible_2-finished.png)。[实际槽位拖放](D:/workspace/AO-Stations-20261217/dragtest_1.json)将 5 份橡木从快捷栏拖到成品区被拒，拖到原料区成功，随后完整取回。
- **普通工作台只显示原料、成品两个区。** [新版实机录像](../../../Saved/Verification/WorkbenchDemo_1217/DirectInput/工作台-原料直接拖入.mp4)从快捷栏直接拖入简易斧、木板和绳子，制作并装备加固斧。录制时脚本通过角色交互请求开窗。[背包拖入与取回](../../../Saved/Verification/WorkbenchDemo_1217/DirectInput/source_check2.json)另验成品区拒绝放入。[回归报告](../../../Saved/Verification/WorkbenchDemo_1217/DirectInput/index.json)共 10 项通过。[改前](../../../Saved/Verification/WorkbenchDemo_1217/DirectInput/drag_before.log)和[改后](../../../Saved/Verification/WorkbenchDemo_1217/DirectInput/drag_after.log)均执行相同拖放流程，未见明显性能回退，受主机并行负载影响，不能据此量化收益。
- **联机存取。** [RemoteTransfer](../../../Source/AegisOdysseyEditor/StationTransferNetworkTest.cpp)在远端客户端通过角色组件提交背包源格和订单，点击成品格取出。核对服务端和客户端都只消耗 1 份橡木、剩 1 份原料、取回 2 块木板，重复取货无效。[建筑联机测试](../../../Source/AegisOdysseyEditor/BuildingRemovalNetworkTest.cpp)另验证装袋失败保留原状态、恢复后重试和两人争抢只结算一次。

**验证边界。** 自动化使用同进程监听服与客户端。多人存取和停工已双端核对，玩家与 AI 的双向接手另在单机核对。未覆盖两台物理机器的延迟与断线重连。[联合日志](D:/workspace/AO-Stations-20261217/suite3.log)仍有公共 UI 扩展引用收集、技能键位和 EQS 等警告。

## 事实来源

- 2026-12-18 库存操作统一到[物品格父类](../../../Source/AegisOdyssey/UI/Common/Inventory/AOInventorySlotBase.cpp)与[容器格](../../../Source/AegisOdyssey/UI/Common/Inventory/AOContainerSlot.cpp)。[远端存取测试](../../../Source/AegisOdysseyEditor/StationTransferNetworkTest.cpp)覆盖关闭后拒绝、重开后丢弃及重复请求只生成一袋。

- 2026-12-17 主会话确认玩家与 AI 共用能力、设施制造只从本设施原料区取料、独立成品区只允许角色取出、制造表限制和「谁学谁能做」。队列归设施，普通工作台离开暂停，符合资格的角色可以接手，熔炉无需持续操作。
- 同日主会话确认建筑库存不限制负重，下单时检查整单容量，生产时空间不足则暂停。交互讨论确认按对象分组展开、手动选择保持、不可用项可选和复用现有按键图标。
- 同日建筑讨论确认存货进小袋、建造材料逐种四舍五入返还、仅玩家可回收和拆除。成功移除时全部未完订单的已扣耗材不退，销毁设施须清理关联状态和引用。
- [系统职责](../SYSTEM_RESPONSIBILITIES.md) · [AI 行为架构](../AI/BEHAVIOR_ARCHITECTURE.md) · [物品与库存职责](../InventoryEquipment/PROJECT_MAP.md)
- [交互能力](../../../Source/AegisOdyssey/Interaction/Abilities/AOGameplayAbility_Interact.cpp) · [工作台](../../../Source/AegisOdyssey/Crafting/AOWorkbench.cpp) · [设施会话](../../../Source/AegisOdyssey/Interaction/AOInteractionSessionComponent.cpp) · [容器库存](../../../Source/AegisOdyssey/Interaction/Containers/AOContainerInventoryComponent.cpp)
- [配方行](../../../Source/AegisOdyssey/Crafting/Data/AOCraftingRecipeTypes.h) · [制造组件](../../../Source/AegisOdyssey/Crafting/Components/AOCraftingComponent.cpp) · [本机配方回读](D:/workspace/AO-AllItems-20261214/audit_final.json) · [自建工作台实测](D:/workspace/AO-AllItems-20261214/start_01.json)
- [生产设施资产回读](D:/workspace/AO-Stations-20261217/asset.json) · [工作台和熔炉的实现](../../../Source/AegisOdyssey/Crafting/AOWorkbench.cpp) · [建筑返还](../../../Source/AegisOdyssey/Building/AOPlaceableBuilding.cpp)
- 早期箱子互斥试验供对照，设施结果见上文。[智能对象操作位测试](../../../Plugins/Tests/AegisOdysseyTests/Source/AegisOdysseyTests/Private/SmartChestSlotTests.cpp) · [箱子场景脚本](../../../Plugins/Tests/AegisOdysseyTests/Tests/SmartChestScene.py) · [本机 TestMap 结果](D:/workspace/AO-SmartChest-20261210/Scene/results.json)
