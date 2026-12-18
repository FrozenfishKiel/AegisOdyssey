---
title: AI Combat Decision Tuning
tags:
  - knowledge
  - ai
  - tuning
  - combat-decision
aliases:
  - AI Combat Decision Tuning
  - AI战斗决策调参与算分说明
---

# AI 战斗决策调参与算分说明

更新时间：2026-05-19  
适用范围：当前 `UAOAIDecisionComponent` 的算分逻辑、参数语义、调参顺序。  
不适用范围：未来未落地的新公式、具体某个敌人最终手感值。

## 1. 当前总流程

当前每轮评估的真实流程是：

1. `STE_UpdateCurrentTarget` 先输出目标事实
2. `STE_UpdateCombatDecision` 把事实喂给 `UAOAIDecisionComponent`
3. `UAOAIDecisionComponent::EvaluateIntent()` 遍历每个 `IntentDefinition`
4. 分别计算 `Desire` 和 `Score`
5. `Score` 最高者成为 `SelectedIntentTag`
6. 如果最高分 `<= 0`，则走 `ResolveFallbackIntentTag()`

## 2. 当前硬条件

当前 `CanEvaluateIntent()` 只保留一个硬条件：

- `bRequireTarget = true` 且当前没有目标时，该意图不参与评估

当前没有把“距离不够”当作硬排除条件。

## 3. 当前真实输入

当前参与决策的输入已经不只距离。

### 3.1 目标和距离

- `CurrentTarget`
- `TargetDistance`
- `SelfAIAttackRange`
- `TargetAIAttackRange`
- `bHasTarget`
- `bIsInAttackRange`

### 3.2 最近受伤

- `RecentDamageRatio`
- `RecentDamageWindowSeconds`
- `RecentDamageFactor`

### 3.3 目标战斗状态标签

通过 `TargetStateTagFactors` 可以直接对目标身上的战斗状态标签加减分。

### 3.4 自身属性区间

通过 `AttributeIntervalFactors` 可以基于属性归一化结果只在特定区间内加分。

## 4. 当前 Desire 计算

当前 `ComputeIntentDesire()` 的核心结构是：

```text
Desire = BaseDesire
       + Cadence 部分
       + DistanceFactor
       + RecentDamageFactor
       + AttributeIntervalFactors 累加
       + TargetStateTagFactors 累加
```

这里最重要的几点是：

1. `Desire` 不是最终选择结果，只是该意图本轮“有多想做”。
2. 距离、最近受伤、属性区间、目标标签都先进入 `Desire`。
3. 基础欲望、加分、扣分、优先权重，以及计分曲线的纵轴关键点均使用整数分。距离、时间、属性比例和倍率以原单位计算。每项贡献在累加前取最近整数，正负半分都向远离零的方向取整。

## 5. 当前 Score 计算

战斗和库存的普通行动按短期记忆评分。最终分数等于欲望减去每次重复扣分乘以队列里的同类动作数，再加上适用的切换奖励，最低为 0。两个队列各自保留最近 16 条执行记录。穿插其他动作时仍会计入同类记录，旧记录被挤出或决策状态重置后停止计分。

技能用真实剩余冷却和短期实际尝试计算两项扣分，分别取整后再从欲望中减去。尝试扣分随时间衰减，尝试记录仍按队列容量淘汰。

## 6. 保底选择逻辑

当前实现存在显式保底逻辑：

- 正常评估阶段先比 `Score`
- 如果所有分数最终都 `<= 0`
- 则由 `FallbackSelectionWeight` 决定保底意图

并且：

- 正常同分比较时，也会优先取 `FallbackSelectionWeight` 更高者

所以 `FallbackSelectionWeight` 不是主评分参数，但也不是完全只在极端情况下才有意义。

## 7. 距离语义

当前距离不是直接用世界距离裸算，而是先归一化：

```text
DistanceRatio = TargetDistance / SelfAIAttackRange（没有有效近战区间时取 1）
```

这意味着：

- `1.0` 表示处于当前目标的普攻起手区间外沿
- `< 1.0` 表示更近
- `> 1.0` 表示更远

武器使用 `LightAttackSpacing` 记录动画和命中实测得到的起手间距。未校准的武器用判定插槽距离估算。战斗评估和轻击起手辅助用双方胶囊把间距换算为中心距离。追击按行为配置的目标和导航容差执行，走位由行为发出各自的移动请求。命中由动画窗口里的武器扫掠结算。

TestMap 的追击节点使用 135 厘米的导航到点容差。引擎按节点设置叠加胶囊，提前交给战斗行为处理制动和站位。普攻分支读取当前的起手距离事实。需要走位时，从角色当前位置查找同侧的路径，过近就拉开，过远就靠近，区间内优先横移。落点会向武器起手区间中部靠拢，途经位置须避开对手内圈。

走位节点等短步完成后再响应普通意图变化，仍由角色能力和状态树处理高优先级打断。没有可用路径时，行为短暂停留后重新判断。

## 8. ResponseCurveFactor 统一语义

当前 `DistanceFactor` 和 `RecentDamageFactor` 共用同一套响应结构：

- `bEnabled`
- `Weight`
- `InputScale`
- `InputBias`
- `bClampInput`
- `InputClampRange`
- `ResponseCurve`

统一公式是：

```text
EvaluatedInput = RawInput * InputScale + InputBias
可选 Clamp
CurveValue = ResponseCurve(EvaluatedInput)
Contribution = CurveValue * Weight
```

调参时要严格区分：

- 曲线负责“趋势形状”
- `Weight` 负责“影响力度”
- `InputScale / InputBias` 负责“输入空间变形”

## 9. 当前最重要参数语义

### 9.1 `BaseDesire`

表示意图的先天底色，不表示冷却，也不表示距离。

### 9.2 `CadenceWeight` / `CadenceSeconds`

表示这个意图“隔多久又会重新想做”的节奏恢复。

### 9.3 重复扣分

重复扣分是每条有效同类执行记录贡献的整数分值。

### 9.4 `SwitchBonus`

表示这次若和上次执行意图不同，额外奖励多少切换分。

### 9.5 `FallbackSelectionWeight`

表示当所有意图都没分，或者同分时，系统更偏向谁。

## 10. 推荐调参顺序

当前推荐顺序不是同时乱调所有参数，而是：

1. 先确认武器的普攻起手区间和实际动画命中距离
2. 再画 `DistanceFactor` 的曲线形状
3. 再用 `Weight` 调强弱
4. 再调节奏权重、重复扣分、切换奖励
5. 最后才处理复杂的最近受伤因子、属性区间因子、目标标签因子

## 11. 当前最常见误区

### 11.1 趋势不对却只改 `Weight`

如果曲线形状错了，单调力度只会把错误放大。

### 11.2 武器攻击距离不准却怪曲线不准

评分曲线以当前近战区间外沿作为距离比例的参考。

### 11.3 想让行为更活就把 `SwitchBonus` 拉得很高

这样容易让动作过度抖动，尤其在评分接近时更明显。

## 12. 当前调试入口

调当前分数时优先看：

- `SelectedIntentTag`
- `SelectedIntentDesire`
- `SelectedIntentScore`
- `ObservedIntentDesire`
- `ObservedIntentScore`
- `LastExecutedIntentTag`
- `RepeatedIntentCount`

如果要看某个没赢的意图，优先填 `ObservedIntentTag`，不要只盯主意图。

## 13. 第一轮提炼来源

这份文档主要从：

- `Notice/HistoryNotice/AI战斗决策参数调参与计算说明.md`

提炼而来，并已和当前 `AOAIDecisionComponent.*`、`AOAIDecisionTypes.h`、`STE_UpdateCombatDecision.cpp` 核对。  
与当前代码不一致的历史说法，已经转移到 [[AI 已知问题与历史偏差]]。

## 14. 2026-11-26 受击与走位验证入口

本节状态：**测试中；待人工验收**。这里只补充本轮测试与阅读入口，不替代前文设计说明，也不把机器运行结果视为手感验收。

事实来源：本轮用户要求的受击后移动恢复、残血攻防倾向与走位持续性；`Saved/CombatRecovery_20261126/runtime.ps1`、`runtime.py`、`encounter.py`；同目录 `runtime_before.json`、`runtime_after.json`；下列源码与资产。证据目录保存的是本地运行材料，重跑时使用新名称，保留原始记录。

### 14.1 程序员阅读导航

所有源码路径均以 `Source/AegisOdyssey/` 为根，按下面顺序定位，不要仅凭能力 Activated/Ended 的打印顺序判断输入是否被锁住。

| 顺序 | 入口 | 核对内容 |
| --- | --- | --- |
| 1 | `Character/AOCharacterCombatManagerComponent.h`、`.cpp` | 受击和破韧控制状态的取得、释放，以及控制器忽略移动输入的最终状态；重叠反应结束后是否仍有合法持有者 |
| 2 | `AbilitySystem/Abilities/Combat/GA_HitReact.cpp`、`GA_ParriedReact.cpp` | 正常结束、重入、取消、缺失蒙太奇与播放失败时的清理路径；再核对 `/Game/Games/Character/PublicAbilities/GA_BP_HitReact` |
| 3 | `Character/Enemies/AI/StateTree/Evaluator/STE_UpdateCombatDecision.cpp` | 当前局势如何参与继续移动或提交新意图；核对整数评分和短期记忆，不以硬性锁住全部移动作为通过标准 |
| 4 | `Character/Enemies/AI/StateTree/Tasks/STT_MoveToLocation.cpp`、`AbilitySystem/Abilities/Attack/Locomotion/GA_NavigationMove.cpp` | 行为请求如何启动、结束和取消；按同一角色、同一请求 Id 串起 Start/End，而不是混合统计全部结束原因 |
| 5 | `/Game/Games/Character/AI/Enemy/DA_CharacterTestDecisionProfile`、`/Game/Games/Character/AI/Enemy/StateTree/ST_CharacterTestAIStateTree` | 当前敌人实际使用的配置与行为接线，确认测试使用的是同一敌人与当前资产 |
| 6 | `TestProject/CombatControlRecoveryTests.cpp` | `AegisOdyssey.Combat.ControlRecovery` 自动化覆盖范围；结果必须取本次重跑日志，不预先标为全通过 |

### 14.2 可重复运行与已有证据

前置条件：本地 UE 5.8 编辑器目标已编译；先结束当前 PIE，确认没有另一个进程正在修改这些资产。以下命令从项目根目录运行。脚本在真实 `TestMap` 上启动 PIE，临时输出留在 D 盘，不打包、不保存运行态资产，也不使用 Computer Use。

```powershell
pwsh -File Saved/CombatRecovery_20261126/runtime.ps1 -Name recovery_recheck_01
pwsh -File Saved/CombatRecovery_20261126/runtime.ps1 -Name encounter_recheck_01 -Script encounter
```

第一个脚本持续输入移动，依次注入普通受击、连续受击、取消、允许移动、破韧与受击重叠、连续破韧和再次受击。第二个脚本让同一敌人经历正常、低体力、残血三个阶段，并尝试在实际走位中注入一次受击。每次检查同名 `.log` 和 `.json`，确认脚本结束原因、采样是否覆盖全部阶段；退出码为 0 不足以证明功能正确。若要验证走位打断，必须确认该次注入条件实际命中。

已读取的受击前后证据如下；时间是各自运行的近似采样点，不是帧级一一对应：

| 时刻 | `runtime_before.json` | `runtime_after.json` |
| --- | --- | --- |
| 约 10.6 秒 | `ignore=true`，速度 0 | `ignore=false`，速度约 224.5 |
| 约 13.2 秒 | `ignore=true`，速度 0 | `ignore=false`，速度约 470.5 |
| 约 16.8 秒 | `ignore=true`，速度 0 | `ignore=false`，速度约 500 |

修改前这三个点的位置相同，修改后位置持续变化。这支持上述注入时序下的移动恢复，证据强度为脚本驱动 PIE 的运行采样；它没有证明所有蒙太奇失败边界、所有真实玩家输入时序或人工手感均通过。自动化与遭遇重跑的最终结果仍以本轮实际日志为准。

### 14.3 冷启动人工验收步骤

1. 用 UE 5.8 打开 `D:/UnreaProjects/AegisOdyssey/AegisOdyssey.uproject`，确认最新编辑器目标已编译；打开 `/Game/Levels/TestMap`，保持地图现有 GameMode、Pawn 和敌人配置。打开 Output Log，再启动 PIE。若玩家不是正常受控角色，先停止验收并记录地图或占有异常，不临时换角色来制造通过结果。
2. 使用当前玩家移动操作确认未受击时能够移动，再靠近地图中的测试敌人让其攻击。分别观察一次受击、短时间连续受击、破韧过程中再次受击；每次反应结束后持续尝试移动。通过标准是合法反应期间受限、反应结束后恢复位移；反应与蒙太奇结束后仍不能移动即失败。记录时间点及日志，并回查 14.1 的控制状态入口。当前物理按键映射未在本节核实：若不知道移动键，在项目现有输入映射中确认后记录，不猜测默认按键；可先用 14.2 的持续移动脚本核对状态路径。
3. 若自然战斗难以稳定制造重叠，在 PIE 的 Output Log 控制台执行 `AO.TestCombatRecovery Broken`，紧接着执行 `AO.TestCombatRecovery Hit`，再观察恢复；连续受击可连续执行两次 `AO.TestCombatRecovery Hit`。人工命令间隔无法稳定复现时，以 14.2 的固定时序重跑补充。命令未触发反应应记作测试入口失败，不能记作功能通过。
4. 在同一敌人、同一武器和相近起始距离下比较正常生命与残血遭遇。需要固定状态时，执行 `AO.AIDebug Pick <日志中敌人的实际名称>`、`AO.AIDebug Start`，再用 `AO.AIDebug Set Health 80` 设置本轮脚本使用的残血样本；此数值是否为残血必须同时核对该角色最大生命，不能用于任意敌人。确认残血仍有攻击机会，近身可拉开、远处可接近攻击；在玩家攻击威胁下观察是否仍可翻滚。只看一次随机选择不能证明倾向降低或提高，应保存多次同条件样本与实际评分。没有危险输入的样本不能证明危险翻滚保留。
5. 观察敌人主动走位，按角色和请求 `Id` 配对 `NavigationMove` 的 Start/End，分别标记追击和 Step。结合 `Elapsed`、`Distance2D` 与画面判断是否迈出有效步幅。分别记录 `ReachedGoal`、`FinishedStep`、`BehaviorCanceled`、`Interrupted`，并回查取消前后的决策与受击日志。通过标准是合理走位确有位移，同时受击或高优先级反应仍能让位；每次尚未迈步就被替换、或受到威胁仍完全不能打断，均需定位。

### 14.4 覆盖边界与反馈

本组合用固定时序定位控制状态泄漏，用实际遭遇观察评分、执行与导航的连接，再由人工确认操作与走位观感。它不能由编译或混合日志计数替代。反向检查应覆盖“合法受击期间没有提前解锁”“移动没有全部变成不可打断”“远近距离规则和短期记忆仍参与决策”；本节没有将这些待查项写成已通过。

- **中等缺口**：人工操作、危险翻滚倾向、全部蒙太奇失败边界尚未在本节形成完整验收证据；分别用以上人工步骤、同条件多次遭遇和自动化重跑补齐。
- **中等缺口**：实体输入按键映射尚未在本节核实；需从当前输入资产确认，脚本驱动移动不替代键盘输入链路验收。
- **范围外**：联网复制、打包版本和其他角色配置；本轮没有打包授权，不能据此扩大结论。
- **文档自查**：已核对脚本参数、地图、采样文件和源码入口；未实际执行本节人工步骤。保留上述断点，不标记人工通过。

人工反馈回填：验收人／时间；执行步骤编号；通过或失败；异常出现时的角色、生命、体力与距离；日志或录像路径；是否需要继续修复。未填写前，本节保持待人工验收。

### 14.5 本轮最终证据补充

状态：存在测试缺口，待人工验收。以下事实来自 `Saved/CombatRecovery_20261126` 中的原始运行产物，不覆盖前面的失败记录。

- `build.log`：UE 5.8 Development Editor 构建成功；没有打包。`control_verified.log`：`AegisOdyssey.Combat.ControlRecovery` 成功，覆盖重复破韧、受击与破韧重叠、缺动画、缺动画实例、外部输入锁和移动模式恢复。此前 `control_final.log` 因测试世界未注册生命属性失败；补齐测试前置条件后通过，没有放宽断言。
- `runtime_final.json`：真实 TestMap PIE 完整运行七组恢复窗口，1.8、3.8、5.8、7.8、10.6、13.2、16.8 秒附近均未残留输入锁、受击或破韧状态，速度均大于 100 cm/s。普通结束、重入、取消、允许移动、破韧叠加及连续破韧均有采样。
- `encounter_maintained.log/json`：真实同一敌人正常、持续低体力、残血三阶段遭遇。按请求 ID 配对的 15 次 Step 中，11 次到点、1 次完成短步、2 次行为取消、1 次被中断。完整短步 `066FEF5442BE03491ACBD8910E542F89` 持续 0.555 秒、位移 71.9 cm；`FBDD1A6849E259861A6B039A938B83C2` 在玩家真实伤害结算后中断，紧接受击能力激活。
- 原始用户日志按 ID 配对后，128 次 EnteredRange 全为追击；Step 本身有 37 次到点、20 次完成短步、4 次中断。不能将混合统计解释成所有走位都失败。
- 调参：攻击基础欲望 5→7；攻击距离比 1.35、2.0 的曲线值由 -2、-6 改为 +2、+4，近距离关键点保留；残血翻滚权重 12→9；短步剩余比例乘以最多 4 点的持续奖励。近身威胁或攻击窗口出现时不加持续奖励，短期记忆仍参与评分。移动开始后只写一次执行记录，清除了该走位状态内旧的重复提交节点。
- 受击清理：移除 `GA_BP_HitReact` 的旧激活即结束事件接线，动画与结束由原生能力管理；控制锁按受击、被弹反、破韧来源配对，不再让重复取得和交错释放破坏控制器计数。删除无启动调用的旧被弹反计时器，一次性资产修改入口移出编译源码并保存在证据目录。
- 注释语义复核：本轮新增属性已说明概念、用途和读写者；修改方法的声明有职责说明，实现有流程及主要副作用说明。13 个文件的整文件机械检查仍被原有战斗关系注释代码及两处旧声明注释拦截，见 `comment_review.log`；这些位置不在本轮修改范围，未借机清理用户旧改动，不能宣称全量注释门禁通过。
- 局限：脚本注入移动和攻击不等于真人键盘手感验收；蒙太奇播放中途的全部引擎异常、联网及其他角色未穷尽。遭遇样本支持当前行为，但不构成翻滚概率的统计结论。`verify.ps1` 只核对上述已运行证据，不会重新启动游戏；复跑使用 14.2 的命令并检查新产物。
