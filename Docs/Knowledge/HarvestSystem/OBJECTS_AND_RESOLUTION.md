---
title: Harvest Objects And Resolution
tags:
  - knowledge
  - harvest-system
  - objects
  - resolution
aliases:
  - Harvest Objects And Resolution
  - 采集系统对象定义与结算链说明
---

# 采集系统对象定义与结算链说明

更新时间：2026-05-19  
适用范围：当前采集系统对象定义层、工具层、节点运行时层、命中结算层、入包链。  
不适用范围：所有具体资源 BP、美术参数、未落地的更多节点子类。

## 1. 当前采集不是“树自己掉木头”

当前主链里，节点对象不直接改背包，也不直接做完整系统结算。

当前分层已经很明确：

1. 状态树负责发起采集动作
2. Ability 负责消费动作快照并在命中窗内提交一次采集命中
3. Resolver 负责统一结算
4. 节点组件负责当前运行时状态
5. 正式库存入口负责入包

## 2. 采集工具当前怎么组织

优先看：

- `AOHarvestToolDefinition`
- `AOHarvestToolFragment`
- `AOHarvestToolProfile`
- `AOHarvestToolInstance`

当前层次语义是：

1. `HarvestToolDefinition`
   - 回答“这件可装备物作为采集工具时是什么”
   - 当前默认实例类型已指向 `HarvestToolInstance`

2. `HarvestToolFragment`
   - 回答“这把工具怎么采”
   - 当前至少承载 `BaseHarvestPower` 和 `HitCheckConfig`

3. `HarvestToolProfile`
   - 回答“这类工具在采集规则里的机械身份是什么”
   - 当前是对象响应规则的 key

4. `HarvestToolInstance`
   - 回答“这把具体工具是谁”
   - 当前主链已经允许优先带实例快照，不再只回头读 Definition

## 3. 采集对象当前怎么组织

优先看：

- `AOHarvestableDefinition`
- `AOHarvestableComponent`
- `AOHarvestableTarget`
- `AOHarvestableActor`

当前语义是：

1. `HarvestableDefinition`
   - 回答“这个节点本身是什么”
   - 当前放静态定义：总进度、重生配置、默认工具响应、差异化工具响应、掉落条目、命中/耗尽表现配置

2. `HarvestableComponent`
   - 回答“这个节点现在是什么状态”
   - 当前维护：`CurrentProgress`、`bDepleted`、`bRespawnPending`

3. `HarvestableTarget`
   - 回答“外部怎么拿到这个对象的采集组件，以及 depleted/respawn 后怎么分发对象侧反应”

4. `HarvestableActor`
   - 是默认公共基类
   - 默认公共 depleted/respawn 反应是开关碰撞

## 4. 树节点当前怎么特殊化

优先看：

- `Harvest/Nodes/Tree/AOHarvestableTree.*`

当前树子类已经落地的方向是：

1. 树耗尽后先退出采集 Trace 命中链
2. 再按配置决定是隐藏、保留倒地树、还是直接销毁
3. 可选开启物理并施加倒地方向冲量
4. respawn 时恢复可见、碰撞和可采状态

这说明“树节点原生基类”当前已经不是纯设计稿，而是正式结构的一部分。

## 5. 当前命中上下文怎么传

优先看：

- `AOHarvestTypes.h`

当前正式结构至少包括：

1. `FAOHarvestRuntimeContext`
2. `FAOHarvestHitContext`
3. `FAOHarvestTargetData`
4. `FAOHarvestResult`
5. `FAOHarvestRewardEntry`
6. `FAOHarvestLifecycleContext`

其中最关键的边界是：

1. `ToolDefinition / ToolInstance` 是这次动作开始时的稳定工具快照
2. `ToolFragment` 只是进程内便捷缓存，不是稳定网络字段
3. `TargetActor / TargetComponent` 是命中后才出现的上下文，不参与激活数据稳定快照

## 6. 当前动作发起到命中提交流程

当前正式链路是：

1. `STT_PlayHarvest` 读取当前已装备工具
2. 找到匹配输入标签的已授予采集 Ability
3. 组装 `FAOHarvestTargetData`
4. 下发蒙太奇、播放速率、工具快照
5. `GA_Harvest` 激活并播放蒙太奇
6. `AOHarvestWindow` 打开 `State_Harvest_HitWindow`
7. `UAT_WaitHarvestHit` 在每个命中窗只提交一次采集命中
8. 权威端进入 `ExecuteHarvestHit()`

## 7. 当前 Resolver 结算做什么，不做什么

优先看：

- `AOHarvestResolver::ResolveHarvestRequest(...)`
- `AOHarvestResolver::FinalizeHarvestRewards(...)`

当前 Resolver 做的事：

1. 验证上下文是否合法
2. 验证目标当前还能否接受采集
3. 根据对象 `ToolProfileResponses` 或 `DefaultToolResponse` 解析工具调参
4. 计算 `RequestedProgress`
5. 构建奖励条目

当前 Resolver 不做的事：

1. 不直接扣节点当前进度
2. 不直接切 depleted
3. 不直接改背包

## 8. 当前节点进度谁来扣

当前这一步已经明确收口到：

- `HarvestableComponent::ResolveHarvestProgressRequest(...)`

也就是说：

1. Resolver 给出这次理论请求进度
2. 节点组件结合当前 `CurrentProgress` 算出真正 `AppliedProgress`
3. 节点组件决定 `RemainingProgress` 和 `bDepletedAfterHit`

这保证了“当前进度真相”仍然在节点组件，不在 Resolver 副本里。

## 9. 当前奖励什么时候真正提交

当前顺序已经明确：

1. Resolver 生成奖励条目
2. `GA_Harvest` 把奖励翻译成 `FAOInventoryReceiveBatch`
3. 先检查能否完整接收
4. 完整接收成功后，才调用 `ApplyHarvestResultWithContext(...)`

这条顺序很关键，因为它保证：

**背包装不下时，这次采集整体不成立，不会出现节点已扣进度但奖励没进包。**

## 10. 当前节点生命周期怎么分发

当前正式链路是：

1. `ApplyHarvestResultWithContext(...)`
2. 组件切 `CurrentProgress / bDepleted`
3. depleted 时分发 `HandleHarvestNodeDepleted(...)`
4. 如可重生则启动 respawn timer
5. timer 到时 `ResetHarvestNodeState()`
6. 再分发 `HandleHarvestNodeRespawned()`

这说明 depleted / respawn 当前已经是一套正式生命周期，不是仅靠蓝图临时写法维持。

## 11. 当前目录治理结果

这一轮核对后确认，Harvest 当前已经明确分成：

1. `Core`
2. `Definition`
3. `Fragments`
4. `Items`
5. `Abilities`
6. `StateTree`
7. `System`
8. `Cue`
9. `Nodes`

因此后续继续加 `Rock / Bush / Ore` 时，正确方向是继续扩 `Nodes/`，而不是回到技术类型平铺。

## 12. 挥镐下砸与近战命中验收

**状态**　2026-12-17，以下是验收步骤与预期结果。实际覆盖范围以各次运行记录为准。

### 阅读导航和起点

1. 在内容浏览器打开 `/Game/Games/Animations/Characters/Harvest/AM_MinePick_Strike`。记下“采集判定”轨的起止时刻，从正前方逐帧看胸口、双手、镐柄和工作端，再从侧面看下挥和回收。若只有最后落底的一刻能接触目标，先检查开窗时刻。
2. 打开 `/Game/Games/Items/Tools/Pickaxe/` 下的 `BP_SimplePickaxe_Definition` 和 `BP_ReinforcedPickaxe_Definition`。核对工具片段的判定插槽、扫掠半径和装备能力集里的命中效果。沿 [采集任务](../../../Source/AegisOdyssey/Harvest/Abilities/GA_Harvest.cpp) 的 `UAT_WaitHarvestHit::Activate`、`SampleHitsAfterActorTick` 读到 [近战轨迹](../../../Source/AegisOdyssey/AbilitySystem/Abilities/Attack/Combat/AOMeleeWeaponTrace.cpp) 的 `FAOMeleeWeaponTrace::BuildSweeps`。
3. 打开 `/Game/Levels/TestMap`，启动单人 PIE。控制台逐条执行 `GiveItem 14 1`、`GiveItem 15 1`、`GiveItem 11 1`，分别获得简易镐、加固镐和斧头。按快捷栏对应数字键，确认角色手里确实换成所选工具。
4. 各组重开 PIE，记录目标名称、初始进度或生命值、蒙太奇位置、命中路径和结算结果。输出日志筛选 `UGA_Harvest::ExecuteHarvestHit` 和 `[CombatTrace]`。需要区分直接命中与帧间命中时，在权威端的 `SampleHitsAfterActorTick` 查看本帧扫掠路径和已命中目标。仅看到动画或特效不能证明结算。

### 12.1 下挥全程、帧间补扫与边界

1. 正对初始铁矿 `StarterMine.IronOre_A`，左键挥一次。记录首次接触时的镐头位置和进度。用另一把镐在未采过的 `StarterMine.IronOre_B` 重复。
2. 在 PIE 按 F8 脱离角色，选中测试世界里的铁矿，分别调整碰撞体的高度、宽度和前后位置。每次只留一个目标，按 F8 返回角色再挥镐。用碰撞视图确认高矿在下挥途中接触、矮矿到低位才接触。两者均应在首次有效接触时扣一次进度。将目标横移到整段扫掠半径外再试，进度应不变。结束 PIE 丢弃临时布置。
3. 记下原 `t.MaxFPS`，临时执行 `t.MaxFPS 30`。将小矿放在下挥最快的相邻两帧之间，确认两帧的实体段都没碰到，只有补扫路径碰到。预期仍扣一次。若实体段已经命中，调整小矿后再测。恢复原限帧值。
4. 分别让目标只在上抡、收镐时进入轨迹。窗外应无扣量。再对空挥一次，下一挥转向矿石，应能正常采集，开窗首帧不应连到上次收势位置。

**关联代码**　[UAOHarvestWindow 的 NotifyBegin、NotifyEnd](../../../Source/AegisOdyssey/Animation/NotifyState/AOHarvestWindow.cpp) 定位开关窗。[BuildSweeps](../../../Source/AegisOdyssey/AbilitySystem/Abilities/Attack/Combat/AOMeleeWeaponTrace.cpp) 的第一条是当帧实体段，后续是帧间补扫。[ResolveHarvestTargetFromHitContext](../../../Source/AegisOdyssey/Harvest/Abilities/GA_Harvest.cpp) 用于查工具是否碰到可采目标。

### 12.2 同窗去重、松手与中断

1. 让同一铁矿连续多帧留在镐头范围内。初始进度为 60 时，简易镐首击应剩 50，加固镐首击应剩 45。松手等待 2.35 秒，进度应保持。重按至采尽，分别共需 6 击和 4 击。继续按住不能重复发奖。
2. 将两处未耗尽铁矿临时放在同一挥先后经过的高低位置，确认各自有一条未受遮挡的命中路径。同一窗口应对每个节点各结算一次。将先接触的矿预先采到仅余一击，复测耗尽后能否继续命中第二处。
3. 重新开局，在起手后约 0.1 秒松开左键。核实松手已生效，当前动作应只完成一挥。另测受击打断和切换到斧头，先确认蒙太奇确实中断或装备实例已更换，再检查旧镐没有继续结算。重新装备镐并挥击，应恢复正常。
4. 用镐敲树、斧头砸矿，确认对应节点进度均不变。再用斧头砍树，检查树进度与木材入包。把背包装到无法完整接收末击奖励，采尽应失败且进度保留，腾空后重挥应可完成。

**关联代码**　[UAT_WaitHarvestHit 的 SampleHitsAfterActorTick、OnDestroy 和 UGA_Harvest 的 ExecuteHarvestHit](../../../Source/AegisOdyssey/Harvest/Abilities/GA_Harvest.cpp) 核对去重、卸装和奖励提交。[ResolveHarvestRequest](../../../Source/AegisOdyssey/Harvest/System/AOHarvestResolver.cpp) 核对工具响应，[ApplyHarvestResultWithContext](../../../Source/AegisOdyssey/Harvest/Core/AOHarvestableComponent.cpp) 核对实际扣量。

### 12.3 镐击中角色

1. 从 TestMap 初始状态开始，记录敌人巡逻、持物和目标。只操作玩家接近，观察敌人自行选中玩家、选择装备并执行攻击。保留敌人的实际选择，不提前给敌人指定目标或装备。
2. 分别用两把镐对正前方无防御的敌人挥击。按来源、目标和窗口核对战斗结算及生命变化。即使身体连续多帧被扫到，同一角色同一窗口也只处理一次。下一挥仍能命中。让敌人移出轨迹再挥，生命应保持。
3. 在独立测试局让两个敌人先后进入同一挥的有效路径，检查各自仅收到一次接触。另测格挡和翻滚，按战斗日志核对防御结果。只扫到翻滚留下的原点不能扣生命。最后切回常规武器复测轻击和重击。

**关联代码**　[CollectCombatHits](../../../Source/AegisOdyssey/AbilitySystem/Abilities/Attack/Combat/AOMeleeWeaponTrace.cpp) 检查角色和翻滚原点。[UAOCharacterCombatManagerComponent::ApplyDamageToTarget](../../../Source/AegisOdyssey/Character/AOCharacterCombatManagerComponent.cpp) 检查敌我、防御和命中效果。[UExecCal_Damage::Execute_Implementation](../../../Source/AegisOdyssey/ExecCal/ExecCal_Damage.cpp) 检查实际伤害。
