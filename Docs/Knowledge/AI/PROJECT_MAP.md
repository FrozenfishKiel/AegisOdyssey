---
title: AI Project Map
tags:
  - knowledge
  - ai
  - project-map
aliases:
  - AI Project Map
  - AI项目地图
---

# AI 项目地图

更新时间：2026-05-19  
适用范围：当前项目中基于 `UAOAIDecisionComponent + StateTree` 的战斗决策链路。  
不适用范围：具体某棵 `.uasset` StateTree 资源的编辑器排布、未来尚未落地的新意图方案、历史阶段性假设。

## 1. 这份文档解决什么问题

这份文档不解释某个参数怎么调，也不复述某一篇历史笔记。

它只回答四个问题：

1. 当前 AI 战斗决策的真实运行时结构是什么。
2. 决策事实从哪里来，分数在哪里算，StateTree 消费什么。
3. 如果后续要扩新意图，应该沿哪条链路扩。
4. 如果表现异常，先查哪些代码入口。

## 1.1 当前文档入口怎么读

设计或调整 NPC 与敌人行为时，先读 [AI 行为架构规范](BEHAVIOR_ARCHITECTURE.md)，再按下列入口核对现有实现。

如果只是想按当前实现快速接手，建议优先顺序固定为：

1. [[AI 项目地图]]
2. [[AI 战斗决策调参与算分说明]]
3. [[AI 决策已锁定设计]]
4. [[AI 已知问题与历史偏差]]
5. [[AI 战斗输入旋转与翻滚执行链]]
6. [[AI Reposition与Patrol框架]]
7. [[任务卡与短回合排查协议]]

其中：

- `AI当前进度与新会话交接说明.md` 更接近阶段性交接文档。
- `AI战斗决策系统现行文档说明.md` 更接近历史导航文档。
- 它们对“先看什么”的整理仍然有价值，但其中的稳定结论现在已经拆进本知识包，不应继续当成最终规格正文。

## 2. 当前真实结构

当前战斗 AI 已经不是“Attack / Strafe 两个 if 加随机子节点”的临时结构。

当前真实结构是三层：

1. 事实层  
   负责整理目标、距离、攻击距离、受伤窗口、目标战斗标签等事实。
2. 决策层  
   由 `UAOAIDecisionComponent` 持有运行时状态，并根据 `IntentDefinitions` 计算每个意图的 `Desire` 和 `Score`。
3. 执行层  
   `StateTree` 只消费决策结果，用条件进入状态，用任务回写“本次已执行哪个意图”。

## 3. 运行时主链路

### 3.1 目标事实入口

先看：

- `Source/AegisOdyssey/Character/Enemies/AI/StateTree/Evaluator/STE_UpdateCurrentTarget.cpp`
- `Source/AegisOdyssey/Player/AAOAIPlayerBotController.*`

当前 `STE_UpdateCurrentTarget` 每帧负责输出：

- `CurrentTarget`
- `DistanceToTarget`
- `bIsInAttackRange`
- `bHasTarget`

其中：

- `CurrentTarget` 来自 `AAOAIPlayerBotController::GetCurrentTarget()`
- `DistanceToTarget` 是 Pawn 到目标的真实世界距离
- `bIsInAttackRange` 表示双方处于当前武器的普攻起手区间。距离由武器校准值或实际判定插槽，以及双方胶囊共同决定。

### 3.2 决策入口

再看：

- `Source/AegisOdyssey/Character/Enemies/AI/StateTree/Evaluator/STE_UpdateCombatDecision.cpp`
- `Source/AegisOdyssey/Character/Enemies/AI/Decision/AOAIDecisionComponent.*`

`STE_UpdateCombatDecision` 的职责是：

1. 把 `UpdateCurrentTarget` 的输出喂给 `UAOAIDecisionComponent::UpdateCombatFacts()`
2. 调用 `EvaluateIntent()`
3. 把结果同步回 StateTree 输出

当前同步出的核心结果包括：

- `SelectedIntentTag`
- `SelectedIntentDesire`
- `SelectedIntentScore`
- `ObservedIntentDesire`
- `ObservedIntentScore`
- `LastExecutedIntentTag`
- `RepeatedIntentCount`

### 3.3 执行层入口

最后看：

- `Source/AegisOdyssey/Character/Enemies/AI/StateTree/Conditions/STC_AIDecisionIntentMatches.*`
- `Source/AegisOdyssey/Character/Enemies/AI/StateTree/Conditions/STC_AIDecisionValueInRange.*`
- `Source/AegisOdyssey/Character/Enemies/AI/StateTree/Tasks/STT_CommitAIDecisionIntent.*`
- `Source/AegisOdyssey/Character/Enemies/AI/StateTree/Tasks/STT_ResetAIDecisionState.*`

这些节点的边界已经比较清楚：

- `IntentMatches`：只判断当前主意图标签，不自己算分
- `ValueInRange`：只读取意图 `Desire / Score` 或 `RepeatedIntentCount`
- `CommitAIDecisionIntent`：状态进入时回写“本次开始执行的是哪个意图”
- `ResetAIDecisionState`：显式清掉上一轮战斗记忆

## 4. 运行时真相存放在哪里

### 4.1 事实层真相

事实层真相主要在 `FAOAIDecisionCombatFacts`：

- 当前目标
- 当前目标距离
- 自己的 AI 攻击距离
- 目标的 AI 攻击距离
- 最近受伤比例
- 是否在攻击距离内
- 目标是否处于 Preparation / CombatWindow / Combating / Recovery

定义位置：

- `Source/AegisOdyssey/Character/Enemies/AI/Decision/AOAIDecisionTypes.h`

### 4.2 决策运行时真相

决策运行时真相主要在 `UAOAIDecisionComponent`：

- `IntentRuntimeStates`
- `SelectedIntentTag`
- `LastExecutedIntentTag`
- `RepeatedIntentCount`
- `PendingActionDirection`

这里才是当前每个意图真实的 `Desire / Score / LastExecutedTime` 持有者。

### 4.3 配置真相

当前配置真相在 `UAOAIDecisionProfile::IntentDefinitions`：

- `DecisionProfile` 是 `UPrimaryDataAsset`
- `IntentDefinitions` 是每个角色真正参与评估的意图表

定义位置：

- `Source/AegisOdyssey/Character/Enemies/AI/Decision/AOAIDecisionProfile.h`

## 5. 当前扩展路径

如果要增加新的战斗意图，正确顺序是：

1. 先新增 `GameplayTag`
2. 再在 `DecisionProfile` 里新增一条 `IntentDefinition`
3. 再在 StateTree 里接对应状态和 `IntentMatches`
4. 状态开始执行时接 `CommitAIDecisionIntent`
5. 必要时再加 `ValueInRange` 做细门槛

也就是说，当前扩展主线已经是：

**Tag -> IntentDefinition -> StateTree 状态 -> Commit 回写**

而不是：

**往某个 Evaluator 里继续加 Attack / Strafe 特判**

## 6. 当前优先排查顺序

遇到“AI 不按预期决策”时，排查顺序固定为三层。

### 6.1 第一层：事实有没有进来

先查：

- `CurrentTarget` 是否有效
- `DistanceToTarget` 是否正常
- `bHasTarget` / `bIsInAttackRange` 是否符合当前场景

### 6.2 第二层：决策有没有算出来

再查：

- `SelectedIntentTag`
- `SelectedIntentDesire`
- `SelectedIntentScore`
- `ObservedIntentDesire`
- `ObservedIntentScore`

### 6.3 第三层：StateTree 有没有正确消费

最后查：

- `ExpectedIntentTag` 是否配对
- `CommitAIDecisionIntent` 是否真正进入执行状态时触发
- `ResetAIDecisionState` 是否放在正确的脱战/回巡逻节点

## 7. 第一轮提炼来源

这份地图当前主要从下面三篇历史笔记提炼，并已用当前代码核对：

- `Notice/HistoryNotice/AI第四阶段战斗决策系统使用与实现说明.md`
- `Notice/HistoryNotice/AI第四阶段战斗决策与攻击欲望设计方案.md`
- `Notice/HistoryNotice/AI战斗决策参数调参与计算说明.md`
- `Notice/HistoryNotice/AI当前进度与新会话交接说明.md`
- `Notice/HistoryNotice/AI战斗决策系统现行文档说明.md`

其中更偏“当前真实实现”的部分，已经并入 [[AI 决策已锁定设计]] 和 [[AI 战斗决策调参与算分说明]]。  
其中更偏“当前读图顺序”和“历史说法清理”的部分，已经并入本页与 [[AI 已知问题与历史偏差]]。  
历史文档里与当前代码不一致的地方，单独记录在 [[AI 已知问题与历史偏差]]。

## 8. 当前已补齐的两条执行侧主题

除了战斗意图算分主链，当前 AI 包里还应明确再分出两条执行侧主题：

1. [[AI 战斗输入旋转与翻滚执行链]]
2. [[AI Reposition与Patrol框架]]

它们解决的问题不是“哪个意图分更高”，而是：

1. 当前 AI 如何像玩家一样发输入、持续发输入、持续调整控制朝向。
2. 当前走位/巡逻底层执行件已经落到什么程度，哪些高层行为仍需继续核资产与运行时链。

## 9. 当前已从历史过程文中拆出的协作侧主题

除了运行时结构和执行链，当前 AI 包里还关联一条“怎么稳定协作排查”的方法侧主题：

1. [[任务卡与短回合排查协议]]

它解决的不是运行时算分，而是：

1. 中等复杂度以上、跨消息/观察/消费链的问题，第一轮该怎样喂给 AI。
2. 后续回合怎样按“分析 -> 收窄 -> 实施 -> 验证 -> 沉淀”短回合推进，避免重新滑回自然聊天。
## 10. 2026-06-16 补充笔记

1. [[AI 库存决策运行时调试与当前阻塞点 2026-06-16]]
2. [[Item Semantic Tags Shared By AI And Player 2026-06-16]]

## 11. 盟友派工阅读导航与 TestMap 手动验收

以下步骤用于复测单机派工。先看关卡怎样生成队员，再沿背包提交、队列推进、标点变更查到角色动作。各组末尾列出源码依据和排查入口。

### 11.1 选人和保存工作

1. 打开 `/Game/Levels/TestMap`，在世界设置的 `Team → Starting Allies` 核对队员的角色类和工作树。测试用的斧和镐放在该队员的 `Items` 中，不据此推定正式开局装备。
2. 单人运行，按 `M` 打开地图。在树木附近按中键立旗，再分别在矿脉和野生植物附近立旗。记下各旗编号，关闭地图。
3. 按 `Tab` 打开背包。点顶部「团队管理」，再点左侧队员。首次派工前应看到空队列。
4. 点「伐木」，选树木附近的旗。确认选点后才出现「工作半径」，调到能覆盖一棵树且排除另一棵树的距离。
5. 点「保存工作」，核对首行的类别、旗号和米数。依次用另外两面旗保存「采矿」和「采集」。关闭再打开背包，重新选人，核对三项顺序。

逐帧回看点击「团队管理」页签、队员、工种、标点和「保存工作」前后的画面，各步应直接显示对应内容，不闪空白或旧选项，单击保存只新增一行。拖动半径滑块时让服务端更新所选标点的名称，保持按住并继续拖动，米数应持续跟随指针，松手后核对新名称和最终米数，保存并关窗重开后再核对一次。

队员缺失先查 [AAOWorldSettings::StartingAllies](../../../Source/AegisOdyssey/GameModes/AOWorldSettings.h) 和 [UAOTeamComponent::SpawnAllies](../../../Source/AegisOdyssey/Player/AOTeamComponent.cpp)。保存异常从 [UAOLayout_Inventory::RefreshTeam](../../../Source/AegisOdyssey/UI/Layouts/AOLayout_InventoryTeam.cpp) 跟到 [ServerAddOrder_Implementation](../../../Source/AegisOdyssey/Player/AOTeamComponent.cpp)。

### 11.2 执行、受阻和下一轮

**文档状态**　单机复测步骤，2026-12-18。以下为预期结果，源码依据见本节末尾。

1. 将首项伐木半径调到覆盖多棵树，留一棵在圈外。关闭背包，观察队员砍倒一棵后收斧，再走向下一棵，途中不续挥。倒木挡住起步路线且侧面有安全通路时，应绕开倒木。圈外的树不扣进度。圈内清空后应依次采矿、拾取野生植物。核对各节点进度、植物消失和队员库存变化。
2. 在独立测试局把首项标点放到无树处，第二项指向可采的矿脉，第三项指向野生植物。首项应保留，队员转去采矿。
3. 采矿期间把首项的旗移动到有树处。当前项应继续，余项也应按顺序处理，整轮结束后才回头伐木。重开团队页核对原安排仍在。
4. 单独测缺工具时，开局前临时从测试队员的 `Items` 中取出斧，保留镐。重跑有树、有矿的前两项。伐木应显示「缺工具」并保留，队员应转去采矿。结束后恢复原配置。
5. 分局让队员有空位但剩余负重不足，或负重充足但没有可用空位及可合并的堆叠。产出随机，以实际装不下整批材料的那一击为准。对比命中前后，树的剩余进度和队员库存应不变。队员应停斧，保留伐木项并显示「负重不足」或「空间不足」，依次检查后项。
6. 保持受阻一轮，确认不再空砍。在后项执行期间通过测试场景的库存接口转走材料，核实已能接收整批产物。队员应等到下一轮才重新伐木。另测受阻时撤单或按第 12.2 节恢复敌对，再腾出空间，旧动作不应重启。
7. 玩家和队员使用相同装备、持同款斧，分别从同一起点沿平地跑向同一棵树。玩家对准路线按住 `W`，队员通过伐木派工前往。逐帧记录实际水平速度（厘米/秒）、`GetLastMovementInputVector()` 和 `GetCurrentAcceleration()`，对比起跑、稳定跑动和刹车。在相近实速下从侧面核对抬腿、步幅和落脚，检查是否碎步或滑脚。
8. 改走有转弯的路线，观察队员转向后能否在树前刹住、对准再挥斧。按第 12 节让巡逻员在赶路时恢复敌对，再征召并重新派工，检查旧路线和挥斧输入未残留。移动异常时对照 [UAOHeroComponent::Input_Move](../../../Source/AegisOdyssey/Character/AOHeroComponent.cpp)、[AAOCharacter 构造时的 bUseAccelerationForPaths](../../../Source/AegisOdyssey/Character/AOCharacter.cpp) 和 [AAOAIPlayerBotController::OnPossess](../../../Source/AegisOdyssey/Player/AAOAIPlayerBotController.cpp)。

收斧、换项和容量复查先看 [AOAllyWork.cpp](../../../Source/AegisOdyssey/Character/AOAllyWork.cpp) 的 `FSTT_ApproachWork::Tick`、`FSTT_PerformWork::Tick` 和 `UAOAllyWork::Advance`，再对照 [UAOTeamComponent::Report](../../../Source/AegisOdyssey/Player/AOTeamComponent.cpp) 的工作编号与状态。起步卡住查 [AAOAIPlayerBotController::FindPathForMoveRequest](../../../Source/AegisOdyssey/Player/AAOAIPlayerBotController.cpp)，拒收后仍扣进度或发物品查 [UGA_Harvest::ExecuteHarvestHit 和 TryCommitHarvestRewards](../../../Source/AegisOdyssey/Harvest/Abilities/GA_Harvest.cpp)。

### 11.3 同一标点和队列上限

1. 另开一局，给同一队员保存两项引用同一面旗、半径不同的工作，再加一项引用另一面旗的工作。
2. 按 `M`，点共用的旗，选「移动标点」，中键选新位置，点「保存」。复查两项应跟随新位置并各自保留原半径，旧位置不再结算。
3. 点同一面旗，选「删除标点」。共用该旗的两项都应移除，另一面旗的工作应保留。
4. 连续追加到第 10 项。确认队列已满，无法再加第 11 项。删除中间一行后应能补入一项，其余行保持相对顺序。

标点变更先查 [UAOTeamComponent::MarkerChanged](../../../Source/AegisOdyssey/Player/AOTeamComponent.cpp) 和 [UAOAllyWork::Refresh](../../../Source/AegisOdyssey/Character/AOAllyWork.cpp)。数量或删除异常核对 [FAOTeamMember::Capacity](../../../Source/AegisOdyssey/Player/AOTeamComponent.h) 和 [ServerRemoveOrder_Implementation](../../../Source/AegisOdyssey/Player/AOTeamComponent.cpp)。

## 12. TestMap 征召、派工和恢复敌对复测

**文档状态**　单机开发版验收步骤，2026-12-17。以下为预期结果，各组末尾列出源码依据和排查入口。

### 12.1 从巡逻和出招中征召

1. 用 Development Editor 在 `/Game/Levels/TestMap` 开单机局。核对 `BP_Character_test`、`BP_CharacterTestPC`、`ST_CharacterTestAIStateTree`，以及世界设置 `Team → Starting Allies[0] → Work Tree` 的 `ST_AllyWork`。控制台命令每次选离玩家最近且带敌人树的角色，用日志中的角色名确认前后是同一人。
2. 保持默认库存，让敌人先巡逻。玩家走到其正面接近、轻击，检查它自行选敌和应对。另开一局将铁剑放进敌人未选中的快捷栏槽，确认手上无剑，再用相同输入观察它自行装备并出招。
3. 分别在巡逻途中和敌人起手后执行 `AO.AI.Recruit 1`。等日志出现 `[AIChange]` 和 `recruited; enemy=0`。旧移动或攻击应结束，目标和焦点清空，后续挥击不再伤到队友。按 `Tab → 团队管理`，应新增一名待命的「巡逻员」，原库存和装备仍在，队列为空。

无切换日志先查 [TestRecruitment](../../../Source/AegisOdyssey/System/AOGlobalConsoleCommands.cpp) 和服务器蓝图入口 [RequestTeamChange](../../../Source/AegisOdyssey/Player/AAOAIPlayerBotController.cpp)。仍在追击或命中时查同文件的 `ClearBehaviorActions` 和 [ApplyDamageToTarget](../../../Source/AegisOdyssey/Character/AOCharacterCombatManagerComponent.cpp)。

### 12.2 工作中断和完成后恢复敌对

1. 按第 11.1 节给巡逻员派工。空手局检查缺工具时能转到采集。工具局在派工前用测试库存的 [WhenItemExchange](../../../Source/AegisOdyssey/Inventory/AOInventoryComponent.cpp) 将斧、镐移入巡逻员空槽，核对来源和接收方的物品。
2. 分局在赶路时、挥斧命中前、三项工作完成后执行 `AO.AI.Recruit 0`。看到 `hostile; enemy=1` 后，队员行应消失，原工作停止，旧目标不能再扣进度或发奖励，已入包的产物应保留。再次靠近并轻击，确认它能重新接战。
3. 移动旧旗，确认不会唤醒工作。重新征召后核对新入队编号和空队列，用旧编号调用 `ServerAddOrder` 不应写入。用新编号正常派工，确认仍可执行。
4. 复测树根附近的站位时，从 TestMap 的平面坐标（-1568，50）向（-780，-900）的树派工，单位为厘米。检查导航按投影到可走地面的实际目标验收到点，随后开始挥斧。到点本身不产生材料。若角色已经停在树旁却反复报受阻，查 [UGA_NavigationMove::OnPathFinished](../../../Source/AegisOdyssey/AbilitySystem/Abilities/Attack/Locomotion/GA_NavigationMove.cpp)。

若旧工作继续，沿 [ReturnToHostileBehavior](../../../Source/AegisOdyssey/Player/AAOAIPlayerBotController.cpp)、[UAOAllyWork::StopLogic 和 EndPlay](../../../Source/AegisOdyssey/Character/AOAllyWork.cpp)、[RemoveMember 和 ServerAddOrder_Implementation](../../../Source/AegisOdyssey/Player/AOTeamComponent.cpp) 检查退出和入队编号。

### 12.3 重复切换和卸载

1. 重复征召、派工、恢复敌对。每次检查敌人树与工作树未同时运行，入队时只有一个工作组件，离队后为零。空闲后执行 `obj gc`，复核旧组件、导航回调和库存决策订阅没有逐轮累积。
2. 在测试蓝图同帧连续提交相反的 `RequestTeamChange`，交换顺序重测，应以最后一次有效请求为准。另测提交后立即 `UnPossess`，下一帧不得执行旧请求。工作中退出并重开关卡，检查无旧队员、重复回调、断言或崩溃。
3. 对仍在场的角色主动解除控制，再由原控制器接管。检查角色的 `OnDestroyed` 在交还后不含旧控制器的 `OnPawnDeath`，重新接管后只有一份。再次征召后销毁角色，团队行应消失，临时控制器按原配置延时销毁。日志中不应再有 `InvocationList[ CurFunctionIndex ] != InDelegate` 断言。

残留先查 [敌人树 StopLogic 和 TickComponent](../../../Source/AegisOdyssey/StateTree/AI/Enemies/AOAILogicStateTreeComponentBase.cpp)、[OnUnPossess](../../../Source/AegisOdyssey/Player/AAOAIPlayerBotController.cpp) 和 [团队 EndPlay](../../../Source/AegisOdyssey/Player/AOTeamComponent.cpp)。

### 12.4 监听服与两个远端客户端回归

1. 用 Development Editor 独立进程启动 `/Game/Levels/TestMap?listen -game -port=7777`。再分别用 `127.0.0.1:7777 -game` 启动两个客户端 A、B。确认三名玩家均已进入，A 负责指挥，B 在现场观察。
2. 在监听服测试蓝图对巡逻员的 AI 控制器调用 `RequestTeamChange`，传入远端 A 的 `UAOTeamComponent`、`ST_AllyWork` 和「巡逻员」。`AO.AI.Recruit` 仅供单机使用。只有 A 的团队页应新增该角色。
3. 服务端按第 12.2 节备好斧和镐。A 给巡逻员依次派伐木和采矿，等树耗尽。A、B 都应看到同一角色从挥斧切到挥镐，资源进度和奖励只在服务器结算一次。
4. 对照三端同一角色的组件和运行状态。服务端巡逻时只运行敌人树，征召待命时两树均停，派工时只运行工作树。两个客户端均不运行这两棵上层树。换装同步完成后，各端同一装备动作树至多一份，旧工具的动作树应退出。
5. 采矿时断开 A，保留 B。核对服务器收回 A 的初始队员、撤销工作和旧订阅，原关卡巡逻员仍在且恢复敌对，B 能看到变化。执行 `obj gc` 后复查旧工作组件，A 重连后应无旧派工。

名单或断线异常查 [UAOTeamComponent 的复制与 EndPlay](../../../Source/AegisOdyssey/Player/AOTeamComponent.cpp)，重复动作树查 [装备组件的创建和移除](../../../Source/AegisOdyssey/Equipment/Features/AOEquipmentFeatureAction_AddComponents.cpp)。
