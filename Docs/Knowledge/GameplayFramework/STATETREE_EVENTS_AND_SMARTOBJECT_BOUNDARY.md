---
title: StateTree Events And SmartObject Boundary
tags:
  - knowledge
  - gameplay-framework
  - statetree
  - smartobject
aliases:
  - StateTree Events And SmartObject Boundary
  - StateTree 事件与 SmartObject 接线边界
---

# StateTree 事件与 SmartObject 接线边界

更新时间：2026-12-17 复核工作台操作位，其余章节沿用 2026-05-19 记录。
适用范围：当前项目里 `StateTree` 事件注入链、事件负载边界、以及 `SmartObject` 是否已经进入工程这一层框架事实。  
不适用范围：敌人 AI 决策值、追击/巡逻状态真相、具体 StateTree 资产排布和策划参数。

## 1. 这份文档解决什么问题

这份文档只回答：

1. 当前项目里的 `StateTree` 输入事件到底是怎么被送进去的。
2. `FStateTreeEvent.Tag` 和 `Payload` 在当前项目里分别承载什么。
3. 当前项目有没有真的接入 `SmartObject`。
4. 普通工作台如何使用操作位，当前验证到哪一步。

## 2. 当前 `StateTree` 事件链已经落地

优先看：

- `Source/AegisOdyssey/StateTree/AOStateTreeComponentBase.*`
- `Source/AegisOdyssey/StateTree/CombatStateTree/AOCombatStateTree.*`
- `Source/AegisOdyssey/StateTree/CombatStateTree/AOCombatLocomotionStateTree.*`
- `Source/AegisOdyssey/Character/AOHeroComponent.*`
- `Source/AegisOdyssey/Character/AOInputBufferComponent.*`

当前已经确认的正式链路是：

1. `UAOStateTreeComponentBase` 作为项目基类存在，默认 `bStartLogicAutomatically = false`，并启用复制
2. `UAOCombatStateTree` 和 `UAOCombatLocomotionStateTree` 在 `InitializeComponent()` 里监听 `HeroComponent` 与 `InputBufferComponent` 的输入委托
3. 委托回调统一进入 `CallStateTreeToSentEvent(...)`
4. 组件内部构造 `FStateTreeEvent`
5. 最后通过 `SendStateTreeEvent(Event)` 把事件送进运行中的树

这说明历史文档里的“StateTree 事件系统”在当前项目里不是纯教程，而是已经被用于战斗/输入侧的正式接线。

## 3. 当前事件语义怎么分层

优先看：

- `Source/AegisOdyssey/StateTree/CombatStateTree/AOCombatStateTree.h`
- `Source/AegisOdyssey/StateTree/CombatStateTree/AOCombatStateTree.cpp`

当前代码里，事件语义被拆成两层：

1. `FStateTreeEvent.Tag`
2. `FStateTreeEvent.Payload`

当前实际写法是：

1. `Event.Tag = InTargetTag`
2. `Payload.InitializeAs<FCombatStateTreeInputEvent>(FCombatStateTreeInputEvent(InTargetTag, InInputType))`
3. `Event.Payload = FConstStructView(Payload)`

但要特别注意一个当前事实：

`FCombatStateTreeInputEvent` 现在只真正保存了 `InputType`。  
它的构造函数虽然接收 `InInputTag`，但结构体内部并没有把 Tag 存成成员字段。

因此当前正确理解是：

1. 输入标签语义走 `Event.Tag`
2. 输入类型语义走 `Payload.InputType`

不要把这套当前实现误写成“Payload 里完整复制了一份 Tag + InputType”。

## 4. 当前这套事件链更像“统一注入入口”，不是完整 C++ 事件消费框架

本轮代码核对里，我没有在项目 C++ 层看到这类直接消费：

- `GetCurrentEvent()`
- `Payload.GetPtr<FCombatStateTreeInputEvent>()`

至少在当前代码面上，已经明确存在的是“发送侧”和“负载结构定义”。

这意味着当前稳定结论应写成：

1. 项目已经有正式的 `StateTree` 事件注入入口
2. 但这轮没有证实项目在 C++ 侧普遍用 `GetCurrentEvent()` 直接解析这份负载
3. 事件的实际消费更可能落在 StateTree 资产运行时匹配和现有节点流程里

如果后续要继续查 AI 运行时消费链，应转到 [[StateTree AI 项目地图]]，不要把这份框架笔记当成完整 AI 行为图地图。

## 5. 当前 `StateTree` 相关基础设施已经具备哪些事实

除了事件注入链，本轮还核对到几个和后续框架接线有关的前提：

1. `GameplayStateTreeModule` 和 `StateTreeModule` 已进入 `.uproject` 和 `Build.cs`
2. `UAOAILogicStateTreeComponentBase` 支持 `DefaultStateTree` 自动挂载
3. `AAOAIPlayerBotController::OnPossess()` 里有针对动态添加 `StateTree` 组件的 `RestartLogic()` 补偿链
4. `UAOEquipmentFeatureAction_AddComponents` 里也有对动态加上来的 `StateTree` 组件执行 `RestartLogic()` 的补偿
5. 项目已经有正式的 `FSTT_MoveToLocation` 通用任务，可读取 `GoalLocation` 并驱动 `UAITask_MoveTo`

## 6. 普通工作台的智能对象操作位

[工程插件](../../../AegisOdyssey.uproject)启用了 `SmartObjects`，[运行时模块](../../../Source/AegisOdyssey/AegisOdyssey.Build.cs)依赖 `SmartObjectsModule`。[普通工作台](../../../Source/AegisOdyssey/Crafting/AOWorkbench.cpp)在服务端注册 `USmartObjectComponent`，使用 [SO_ProductionStation](../../../Content/Games/Items/Buildings/SO_ProductionStation.uasset) 中的一个操作位。

## 7. 角色与设施的分工

角色已到达工作台时，玩家和 AI 均可通过共用交互入口使用设施。只有开工或接手才申请并占用操作位。暂停、完工或销毁时释放。队列属于工作台，关闭菜单不释放正在工作的操作位。熔炉无需持续操作。详见[设施分工与验收](../BuildingSystem/SMART_OBJECTS_AND_WORKSTATIONS.md)。

## 8. 验证范围

[操作位与接手测试](../../../Source/AegisOdyssey/TestProject/StationProductionTests.cpp)覆盖两名已到达角色的互斥、学习与交接。历史文档中的自主寻找、移动和使用资源示例属于研究资料。此次未增加自动派工或新的 StateTree 行为。

## 9. 本轮提炼来源

本轮主要从下面两篇历史文档提炼，并结合当前代码核对：

- `Notice/HistoryNotice/StateTree事件系统笔记.md`
- `Notice/HistoryNotice/UE5智能对象SmartObject从介绍到基础案例实现.md`

这轮沉淀后的稳定结论是：

1. `StateTree` 事件注入在当前项目里已经正式存在
2. 当前事件语义边界是 `Event.Tag` 承载输入标签，`Payload.InputType` 承载输入类型
3. `SmartObject` 负责普通工作台的互斥操作，配方、库存与进度分别由各自的玩法组件维护。
