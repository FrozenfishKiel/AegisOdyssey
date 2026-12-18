---
title: Interaction System Project Map
tags:
  - knowledge
  - interaction-system
  - project-map
aliases:
  - Interaction System Project Map
  - 交互系统项目地图
---

# 交互系统项目地图
**状态**　2026-12-17 按当前交互入口更新，容器会话沿用原库存操作规则。

本文覆盖角色查询、选择、执行和中断操作的公共入口，并以玩家开箱说明库存会话。设施占位、生产和接手见[智能对象与工作台](../BuildingSystem/SMART_OBJECTS_AND_WORKSTATIONS.md)。

## 1. 这份文档解决什么问题

这份文档只回答下面几件事：

1. 当前交互系统的正式主链是什么。
2. 交互对象、交互会话、UI、对象数据同步分别落在哪里。
3. 哪些层是“规则与状态真相层”，哪些层只是观察或消费层。
4. 后续继续扩展按钮、拉杆、工作台、容器时，先看哪些代码入口。

## 2. 当前正式主链

**角色公共入口**　玩家与 AI 均可调用 `QueryOptions` 和 `RequestInteraction`。目标决定需要哪些业务状态。拾取、装水直接结算，AI 使用工作台不创建玩家界面。

**玩家开箱**　`GA_BP_Interact → UAOInteractionComponent → IInteractableTarget → ExecuteInteraction → InteractionSessionComponent → SessionModel → Inventory → OwnerOnly Session Snapshot → UI`

箱子和角色背包的查看会话仍由玩家控制器持有。下列会话和 UI 步骤仅适用于这个分支。

1. 玩家通过 `GA_BP_Interact` 查询准心落点附近且角色能触及的对象，滚轮锁定对象和操作。AI 可以直接指定对象，不依赖镜头和 HUD。
2. 交互对象通过 `IInteractableTarget::GatherInteractionOptions` 暴露标准化交互入口。
3. 目标对象在 `ExecuteInteraction(...)` 中创建或切换会话，而不是让 UI 直接决定对象状态。
4. `UAOInteractionSessionComponent` 持有当前会话，并负责会话复制、交互对象 owner 获取、Mutation 排队与放行。
5. `UAOContainerInteractionSessionModel` 负责把容器对象的当前观察数据整理成会话数据快照。
6. `UAOContainerUI` / `UAOContainerSlot` 只消费会话模型和观察快照，不直接成为对象真相层。

## 3. 当前各层职责

### 3.1 交互入口层

定义位置：

- [输入蓝图](../../../Content/Games/Character/PublicAbilities/GA_BP_Interact.uasset) · [附近扫描](../../../Source/AegisOdyssey/Interaction/Task/AT_WaitForInteractable_LineTrace.cpp) · [选择与按键](../../../Source/AegisOdyssey/Interaction/Abilities/AOGameplayAbility_Interact.cpp)
- [对象接口](../../../Source/AegisOdyssey/Interaction/InteractableTarget.h) · [操作定义](../../../Source/AegisOdyssey/Interaction/InteractionOption.h) · [旧容器选项兼容](../../../Source/AegisOdyssey/Interaction/InteractionStatics.cpp)
- [角色查询和权威发起](../../../Source/AegisOdyssey/Interaction/AOInteractionComponent.cpp)
- [HUD 列表绘制](../../../Source/AegisOdyssey/UI/AOInteractionList.cpp)

**准心和角色射线**　玩家端每 0.1 秒沿镜头准心取落点。射程从角色中心算，最远 200 厘米。镜头到角色之间的路人不能成为交互目标，场景墙面仍会遮挡。准心优先取可见的交互碰撞，未命中时取可见场景表面或射程终点。只在落点周围 60 厘米内查交互碰撞，并从角色中心向候选表面查遮挡。准心直指的对象优先，其余按交互表面到落点的距离选取。启用扫描节点调试可查看准心射线、落点范围和角色射线。

**手动选择**　同次发现的单项物件排在多操作组前面，后续新对象只追加，已有组不重排。滚轮和上下键按行选择，禁用行也可以选中。短列表只移动键帽和高亮，长列表到边缘才滚动。手选绑定到对象实例和 `ActionTag`。只要该项仍在落点范围内且可达，前方有物品消失时保留原操作的屏幕位置。

**共用按键的优先级**　[玩家控制器](../../../Source/AegisOdyssey/Player/AOPlayerController.cpp)在角色按键分发之前先询问当前列表。多项可选时，滚轮和上下键归交互，滚到首尾也不会切换快捷格。长按期间锁定两者。仅一项且未长按或列表消失时，滚轮恢复切槽，数字键始终走原映射。新功能复用这些按键时应走同一分发入口，避免在旁路再次轮询。一次滚轮会产生按下、松开和轴值，只根据按下移动一行。

**发起和中断**　玩家和 AI 通过角色的 `RequestInteraction` 提交。玩家按键和长按到期时，本机重查准心下的目标，服务器根据同步的瞄准方向、角色到交互碰撞的距离与遮挡复核玩家请求。AI 直接指定对象，已开始的设施工作也不要求保持准心。服务器按原角色、实例和操作重新查询。短按立即结算，长按独立计时，远端还需确认持续到期。松手、移出落点范围、越界、遮挡、角色或目标失效都终止本次长按。销毁前后即使同一位置出现其他对象，也需新输入。

**界面**　操作行显示已有按键图标。不可用时显示当前直接原因。遵守[项目界面提示规则](../UI/RULES.md#界面只显示当前操作需要的信息)，不追加玩法后果说明。

它不负责：

- 持有具体对象的长期状态。
- 决定容器内容如何同步给谁。
- 直接修改当前交互对象数据。

### 3.2 交互对象层

当前已确认的样板对象：

- `Source/AegisOdyssey/Interaction/Containers/AOChest.*`

这一层负责：

- 作为世界中的可交互对象本体存在。
- 通过 `IInteractableTarget` 暴露交互入口。
- 在对象侧处理 `CanExecuteInteraction(...)` 和 `ExecuteInteraction(...)`。
- 持有对象自己的规则与状态载体，例如容器库存组件。

[储物箱](../../../Source/AegisOdyssey/Interaction/Containers/AOChest.cpp)继承建筑，向玩家提供打开、回收、拆除。关卡在 `InteractionOptions.TargetName` 配置箱子专名，动作文字只填「打开」。未填写专名时沿用建筑物品名称。面板通过 `IInventoryInterface::GetContainerTitle` 读取同一名称，标题不随当前库存变化。

[掉落袋](../../../Source/AegisOdyssey/Interaction/Containers/AODroppedBag.cpp)是临时容器，只提供打开。两种容器都通过 [OpenFor](../../../Source/AegisOdyssey/Interaction/Containers/AOContainerInventoryComponent.cpp) 开启查看会话。原箱移除时关闭指向它的会话，掉落袋需要玩家重新按键打开。

### 3.3 会话组件层

定义位置：

- `Source/AegisOdyssey/Interaction/AOInteractionSessionComponent.*`

这是当前交互系统运行时总入口之一。  
它负责：

- 持有 `CurrentSessionModel`
- 切换/关闭当前交互会话
- `OwnerOnly` 复制当前会话状态
- 申请/释放当前交互对象 owner
- 统一提交、挂起、放行“修改当前交互对象数据”的 Mutation

当前这层已经具备稳定边界，不应再把具体业务逻辑塞回 UI 或单个请求函数里。

### 3.4 会话模型层

定义位置：

- `Source/AegisOdyssey/Interaction/Session/AOInteractionSessionModel.*`
- `Source/AegisOdyssey/Interaction/Session/AOContainerInteractionSessionModel.*`

这层负责把“交互对象当前暴露给某个会话的可观察状态”整理成统一模型。  
对容器会话来说，它当前负责：

- 记录当前被观察的交互对象
- 解析出当前容器库存组件
- 维护 `ObservedContainerSlots`
- 生成供 UI 使用的 `ContainerViewModel`
- 在服务端刷新后，把当前快照同步回 `InteractionSessionComponent`

这说明当前正式结构已经是“对象状态 -> 会话观察模型 -> UI 消费”，而不是“对象状态 -> UI 直读”。

### 3.5 对象数据层

当前容器样板的对象数据层：

- `Source/AegisOdyssey/Interaction/Containers/AOContainerInventoryComponent.*`
- `Source/AegisOdyssey/Inventory/AOInventoryComponent.*`

这里的关键事实是：

- 容器内容没有另起一套临时数组结构。
- 当前容器内容继续复用了正式的 `UAOInventoryComponent` 体系。
- `UAOContainerInventoryComponent` 在库存变更时会反向通知 `AAOChest::RefreshObservers()`

因此当前容器系统是“交互层复用库存系统”，不是“为了交互再发明第二套容器数据结构”。

### 3.6 UI 消费层

定义位置：

- `Source/AegisOdyssey/UI/Common/Inventory/AOContainerUI.*`
- `Source/AegisOdyssey/UI/Common/Inventory/AOContainerSlot.*`
- `Source/AegisOdyssey/UI/Widgets/Inventory/AOInventoryUI.*`

这一层负责：

- 绑定当前玩家的 `InteractionSessionComponent`
- 监听当前会话变化
- 如果当前会话是容器会话，则重绑定 `UAOContainerInteractionSessionModel`
- 用 `ObservedContainerSlots` 重建容器格子
- 在需要修改当前交互对象数据时，通过 `SubmitCurrentInteractableMutation(...)` 提交请求

它不应负责：

- 自己判断何时拥有交互对象写权限
- 自己维护等待队列
- 直接成为容器状态权威层

## 4. 当前真相层与观察层

### 4.1 真相层

当前应视为真相层的有：

- 交互对象本体，例如 `AAOChest`
- 对象持有的正式数据组件，例如 `UAOContainerInventoryComponent`
- 会话运行时控制入口 `UAOInteractionSessionComponent`
- 对象侧 `CanExecuteInteraction(...)` / `ExecuteInteraction(...)`

### 4.2 观察层 / 消费层

当前应视为观察层或消费层的有：

- `UAOContainerInteractionSessionModel`
- `FAOObservedInventorySlot`
- `UMVVM_InventoryMenu`
- `UAOContainerUI`
- `UAOContainerSlot`

这条边界非常重要：

- 会话模型和 UI 可以表达对象当前对这个会话暴露出来的状态。
- 但它们不是第二套容器真相。

## 5. 当前同步模型

当前容器交互链已经明确采用两层同步：

### 5.1 世界对象状态

例如：

- 箱子 Actor 是否存在
- 箱子是否可交互
- 箱子 owner 是否已切到当前交互者

这类状态继续走 Actor / Component 的正常网络模型。

### 5.2 会话级详细内容快照

例如：

- 当前容器格子列表
- 格子中的实例与堆叠数

这部分当前不默认广播给所有相关客户端，而是：

**由服务端会话模型整理成快照，再通过 `UAOInteractionSessionComponent` 以 `OwnerOnly` 方式复制给当前会话拥有者。**

这就是当前容器详细内容同步的正式结构。

## 6. 当前推荐阅读顺序

如果后续继续接交互系统，当前推荐阅读顺序是：

1. `Interaction/Abilities/AOGameplayAbility_Interact.*`
2. `Interaction/InteractableTarget.h`
3. `Interaction/AOInteractionSessionComponent.*`
4. `Interaction/Session/AOInteractionSessionModel.*`
5. `Interaction/Session/AOContainerInteractionSessionModel.*`
6. `Interaction/Containers/AOChest.*`
7. `Interaction/Containers/AOContainerInventoryComponent.*`
8. `UI/Common/Inventory/AOContainerUI.*`
9. `UI/Common/Inventory/AOContainerSlot.*`
10. `UI/Widgets/Inventory/AOInventoryUI.*`

## 7. 第一轮提炼来源

本轮主要从下面三篇历史文档提炼，并与当前代码核对：

- `Notice/HistoryNotice/交互对象系统工作方案与协作基线.md`
- `Notice/HistoryNotice/交互系统Mutation权限等待与统一调度设计说明.md`
- `Notice/HistoryNotice/联机交互箱子设计方案-玩家共享可见-AI可用-UI与同步策略.md`

当前已沉淀出的稳定结果分别落在：

- [[交互系统已锁定设计]]
- [[交互系统Mutation与容器同步]]
- [[交互系统已知边界与历史偏差]]

## 8. 当前已补出的交接 / 长期记忆主题

除了主骨架、Mutation 与容器同步链，当前这一包还应继续关联一条“长期记忆与排查顺序”主题：

- [[交互系统会话交接与避坑记忆]]

它解决的问题不是对象状态真相本身，而是：

1. 后续接手者先要继承哪些硬约束。
2. 哪些错误方向已经被明确否定。
3. 如果再次出现交互/拾取异常，先从哪条输入链和会话链排查。

## 9. 附近交互列表验收

**状态**　2026-12-17。下表列出验收预期，依据[工作台交互规则](../BuildingSystem/SMART_OBJECTS_AND_WORKSTATIONS.md)和[界面提示准则](../UI/RULES.md#界面只显示当前操作需要的信息)。

**准心与角色射线实测**　2026-12-17，证据在本机 `Saved/Verification/InteractionTrace_1217/`。在 TestMap 回放 `beforeRoute` 和 `afterRoute`，朝空地按 E 从能打开身后背包变为无会话，转身对准同一角色后能打开。`boundaryVisual` 验证 NPC 在身后换位、距离边界和列表更新前移走目标。`twins2` 验证同名拾取物切换、遮挡恢复和 AI 指定工作台。`net3` 在监听服验证远端滚轮选择不切快捷栏、移开准心长按中止、两种高度的墙均阻止提交、重新长按只回收一次。`suite1/index.json` 记录 17 项回归，13 项无警告通过，4 项带警告通过。

**性能观测**　同目录 `baseline2.log` 和 `afterPerf.log` 使用同一脚本，在 1920×1080 的 D3D12 离屏单人 TestMap 记录路人经过、工作台长按、转动镜头和离开后的恢复。预热后含尾段平均帧率从 141.19 到 131.39 FPS，游戏线程、渲染线程、RHI、GPU 平均耗时分别从 3.94、7.02、2.91、5.10 毫秒变为 3.99、7.56、3.18、5.64 毫秒。预热期各有 4 帧达到 50 毫秒，之后均为 0 帧。`afterPerf-system.csv` 记录了并行渲染和编译，无法据此判断交互改动的性能影响，不能用作独占运行基线。

**早期列表与容器实测记录**　2026-12-17 在 TestMap 单机和双人监听服中分别验证。记录位于本机 `D:/workspace/AO-Nearby-20261217/`，以下文件可与同名日志对照。

- `chestVerified.json` 回读 6 类建筑物品和 10 个预置建筑，其中 5 个是木箱。`chestPlay1.json` 核对 5 个箱名、取消、带存货回收与拆除、重新放置空箱和空箱拆除。`chestRemote4.json` 记录满负重的远端玩家回收铁匠箱，另一位查看者会话关闭，箱体和 6 堆原有存货同袋，重新按键才能开袋。
- 远端面板关闭必须在游戏帧验证。编辑器 Python 直接调用蓝图函数时，[脚本执行保护](D:/UE_5.8/Engine/Plugins/Experimental/PythonScriptPlugin/Source/PythonScriptPlugin/Private/PyUtil.cpp#L644)会让 [Actor 的远程函数调用在本地执行](D:/UE_5.8/Engine/Source/Runtime/Engine/Private/Actor.cpp#L5467)。对照 `chestRemote3.json` 和 `chestRemote4.json`，后者在下一游戏帧发起相同关闭请求，并分别检查两端会话和袋子所有者。
- 输入优先级用同一脚本对照 `wheelRed.json` 和 `wheelGreenFinal.json`。工作台从「使用」切到「回收」时，修复前快捷栏从第 1 格跳到第 10 格，修复后保持第 1 格。`wheelFinal.json` 与 `wheelRemote.json` 分别核对单机和远端玩家的 HUD 选择与实际快捷栏槽号，槽号从零开始。`wheelDisabled2.json` 覆盖满背包、禁用恢复、连续滚动和光标显示后再隐藏。
- 选中岩石时，`hdBefore-steady.png` 与 `hdFinal-steady.png` 为 1920×1080（DPI 1）同机位实拍，`compactBefore-steady.png` 与 `compactFinal-steady.png` 为 943×530（DPI 0.49025）。`hdIconProof.png` 和 `compactIconProof.png` 对照原图与接入[列表图标材质](../../../Content/Games/UI/MainUI/Slot/Art/M_InteractionIcon.uasset)前后的实机细节。`finalSlots.json` 记录满槽、恢复、合堆和列表清空后保留的按键图标。
- `approved.json` 和 `approved-*.png` 记录 960×540 游戏视口中五项排布、滚轮与上下键切换、长按松开、移走前方岩石和 16 项列表的双向滚动。对照 `approved-take.png` 和 `approved-missing.png`，回收行及 E 键保持原位。
- `v4twins.json` 记录远端锁定第二件同名蘑菇，其他实例进出后仍拾取原物，服务端插入操作后远端仍可继续输入。`v4slots.json` 记录 70 格占满、腾出一格、重新按下拾取、满槽继续合堆。
- `npc2.json` 覆盖 AI 使用工作台、玩家在角色背包和箱子之间切换并开箱。`water2.json` 覆盖远端空手、持杯、装水后恢复禁用和按键打开工作台。活敌人、死亡与恢复后的背包权限由[角色背包自动化](../../../Source/AegisOdyssey/TestProject/CharacterInventoryInteractionTests.cpp)核对。
- `approvedNet.json` 记录超重拒绝、越界及仅服务端出现遮挡时中断长按，移除遮挡后重新回收，松开再按才打开小袋。`smallhud.json` 和 `smallhud-*.png` 记录 DX12 窄视口下多对象、不可用、长按和单个小袋四种画面。拾取通知只在收到物品时添加行，[通知框](../../../Content/Games/UI/MainUI/Notify/WBP_PickUpNotifyBox.uasset)没有预置空行。

**准备**　打开 [TestMap](../../../Content/Levels/TestMap.umap)，分别用单机和双人监听服的远端玩家测试。每组从独立初始状态开始。多目标用例把两件同名拾取物和一张普通工作台放在同一准心落点附近，确认三者均可见、可达且同时入列，记下实例名和库存数量。让游戏视口获得焦点，实际滚动鼠标并按放 E。对照 HUD 截图、服务端目标实例与操作标签、两端库存变化，确认输入确实送达。

| 操作与场景 | 验收预期 | 关联代码与排查入口 |
| --- | --- | --- |
| 对准工作台，让可查看背包的 NPC 从镜头和角色之间经过。再对准前方空地，趁 NPC 仍在身后近处按 E。转身瞄准同一 NPC，重新按 E。 | 路过时不出现「查看背包」，工作台焦点不被抢走。朝空地按 E 不开包。转身对准后才出现该项，按 E 打开该 NPC 的背包。 | [准心落点 FindAimedTargets](../../../Source/AegisOdyssey/Interaction/Task/AT_WaitForInteractable_LineTrace.cpp) · [角色朝向与可达性 IsWithinReach](../../../Source/AegisOdyssey/Interaction/AOInteractionComponent.cpp) |
| 在拾取距离内隔墙对准物品。再用矮墙挡住角色到物品的射线，让镜头越过墙顶看见物品。两次分别按 E。绕开墙角，重新对准并按 E。 | 两种遮挡下均无该物品的拾取项，库存不变。镜头与角色到物品均无遮挡后，出现拾取项，按 E 只拾取一次。 | [双侧遮挡 FindAimedTargets](../../../Source/AegisOdyssey/Interaction/Task/AT_WaitForInteractable_LineTrace.cpp) · [提交复核 Resolve](../../../Source/AegisOdyssey/Interaction/AOInteractionComponent.cpp) |
| 选中工作台「回收」，按住 E 至进度出现。角色站定，把准心移到远处空地，保持按住直到原进度应结束。重新瞄准工作台，松开 E，再选「回收」长按。 | 工作台移出落点范围后进度清空，建筑和库存不变。重新瞄准不续按、不自动执行，重新长按从零计时，完成后只回收一次。 | [选择与中断 UpdateInteractOptions](../../../Source/AegisOdyssey/Interaction/Abilities/AOGameplayAbility_Interact.cpp) · [到期复核 TickComponent](../../../Source/AegisOdyssey/Interaction/AOInteractionComponent.cpp) |
| 对照[回收行示例](../UI/Examples/Interaction/OnlyAction.png)，用滚轮和上下方向键依次切换「使用」「回收」「拆除」。再增加附近物品直至列表超出可见区域，逐行上下切换。 | 选中岩石时应有半透明深色底和细边，右上、左下为小圆角，两侧没有大片白色亮带。同组可见行之间切换时，整列位置不变，E 键图标和高亮一起移到新行。只有选中行或所属标题越过可见边缘时才滚动。只剩一个操作时不显示滚轮和「切换」。 | [输入 SelectAdjacent](../../../Source/AegisOdyssey/Interaction/Abilities/AOGameplayAbility_Interact.cpp) · [布局 PrepareLayout 与 NativePaint](../../../Source/AegisOdyssey/UI/AOInteractionList.cpp) |
| 记下底部快捷栏选中槽。交互有多项时上下滚动滚轮、按上下方向键，在首尾继续向外切换，长按 E 期间再试。仅剩一项且未长按、无交互时分别滚动，再按数字键。 | 多项时每次输入只切换交互项，快捷栏不动。首尾越界或长按锁定时两者都不动。单项未长按或无交互时滚轮照常切槽，数字键始终独立选槽。 | [AAOPlayerController::InputKey](../../../Source/AegisOdyssey/Player/AOPlayerController.cpp) · [UAOGameplayAbility_Interact::SelectAdjacent](../../../Source/AegisOdyssey/Interaction/Abilities/AOGameplayAbility_Interact.cpp) |
| 保持原素材和机位不变，分别以 943×530、1920×1080 对照实机整屏。填满背包使拾取禁用，腾出一格后拾取。 | 正常尺寸下中文、E 键、滚轮和物品图标清晰，无明显异色亮边或斜边锯齿。禁用时图标变灰，恢复可用后还原，物品移除后不残留旧图。 | [绘制 NativePaint 与画刷 MakeIconBrush、PrepareLayout](../../../Source/AegisOdyssey/UI/AOInteractionList.cpp) · [实机对照](../UI/RULES.md#在玩家真正使用的条件下复测) |
| 在 943×530 和 1920×1080 下保持机位不变，滚轮反复选中、移出同一行，对照原尺寸截图。 | 同一行正文选中前后字重一致，无重复描白或重影。选中行保留细边，E 键帽随焦点移动。 | [列表绘制 NativePaint](../../../Source/AegisOdyssey/UI/AOInteractionList.cpp) |
| 逐一核对 TestMap 5 个箱子的专名，选「打开」按 E，对照面板标题和存货。重开两局，分别长按「回收」「拆除」，核对返还物和掉落袋。 | 列表与面板均显示该箱专名。箱体物品与建造造价分开核对，无建造配方的箱子回收返还一件空箱，拆除不返建材。两种操作都将原有存货装袋，袋子只提供「打开」。 | [箱名与操作](../../../Source/AegisOdyssey/Interaction/Containers/AOChest.cpp) · [返还 BuildReturnBatch](../../../Source/AegisOdyssey/Building/AOPlaceableBuilding.cpp) · [掉落袋](../../../Source/AegisOdyssey/Interaction/Containers/AODroppedBag.cpp) |
| 先转镜头对准不同物件，再用滚轮选中第二件同名物。记下高亮行的位置，移走排在前面的第一件。让其他物品进出落点范围，转向工作台时保持第二件仍在范围内，再按 E。 | 默认焦点跟随准星。手选后，原实例和操作保持选中，高亮行留在原屏幕位置。只拾取第二件一次。原目标消失后恢复自动选择。 | [扫描 PerformTrace](../../../Source/AegisOdyssey/Interaction/Task/AT_WaitForInteractable_LineTrace.cpp) · [选择 UpdateInteractOptions](../../../Source/AegisOdyssey/Interaction/Abilities/AOGameplayAbility_Interact.cpp) |
| 负重足够时填满接收库存且无法合堆。选中灰色拾取项并按住 E。在服务端腾出一格，再松开、重新按 E。另测有空格但拾取会超重的情况。 | 无空格且不能合堆时显示「背包已满」，有空格但会超重时显示「容量不足」。禁用行仍可选。条件恢复后原行可用，数量不变，重新按下才入包。 | [拾取预检](../../../Source/AegisOdyssey/Items/AOItem.cpp) · [接收预演 PlanInventoryBatch](../../../Source/AegisOdyssey/Inventory/AOInventoryComponent.cpp) · [选中项快照](../../../Source/AegisOdyssey/UI/ViewModel/MVVM_HUD.cpp) |
| 分别选「回收」「拆除」。按到进度出现后松手，另轮按住走出范围，或让另一名玩家先完成移除。 | 操作按对象展开，使用现有按键图标，无扣料免责声明。中断立即清进度，原请求不结算。返回后重新长按从零开始。目标销毁后旧行和绑定清除。 | [绘制 NativePaint](../../../Source/AegisOdyssey/UI/AOInteractionList.cpp) · [角色计时与取消](../../../Source/AegisOdyssey/Interaction/AOInteractionComponent.cpp) |
| 给工作台存入物品。长按至完成后继续按住 E。核对原地小袋，再试原位重建同名工作台。 | 服务端按原角色、实例和操作复核时长，只移除一次。小袋包含原存货。旧按键和迟到回调都不能打开小袋或作用于新建筑，须松开、选定并再次按下。 | [建筑结算](../../../Source/AegisOdyssey/Building/AOPlaceableBuilding.cpp) · [掉落袋](../../../Source/AegisOdyssey/Interaction/Containers/AODroppedBag.cpp) |
| 在服务端让可达的 AI 通过角色组件查询并请求工作台操作，再尝试回收和拆除。 | 玩家与 AI 共用查询、资格校验和提交入口。AI 无需玩家界面即可使用符合条件的设施，无法回收或拆除。 | [QueryOptions 与 RequestInteraction](../../../Source/AegisOdyssey/Interaction/AOInteractionComponent.cpp) · [工作台校验](../../../Source/AegisOdyssey/Crafting/AOWorkbench.cpp) |
