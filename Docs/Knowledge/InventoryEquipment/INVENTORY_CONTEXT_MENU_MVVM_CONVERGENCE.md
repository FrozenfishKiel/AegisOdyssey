---
title: Inventory Context Menu MVVM Convergence
tags:
  - knowledge
  - inventory-equipment
  - ui
  - mvvm
  - context-menu
aliases:
  - Inventory Context Menu MVVM Convergence
  - 库存右键菜单 MVVM 收束说明
---

# 库存右键菜单 MVVM 收束说明
**状态**　2026-12-18 更新物品格动作来源。2026-12-14 复核了库存右键入口和制作菜单共用的动作按钮。各节列出对应源码，按钮以第 9 节的蓝图设置和实测为准。

适用范围：库存右键菜单当前正式主链、唯一 ViewModel 来源、菜单层级与蓝图接线风险。  
不适用范围：具体按钮皮肤、右键菜单美术样式、一次性调试日志。

## 1. 当前这份文档解决什么问题

这份文档只回答：

1. 右键菜单到底从哪进入。
2. 菜单主 ViewModel 现在由谁持有。
3. 为什么现在不能再从 `UMVVM_InventoryMenu` 查菜单来源。
4. 菜单本体和动作项各自应该承接什么职责。
5. 后续再接右键菜单时，先看哪些代码。

## 2. 当前唯一主入口仍是 `AOInventoryUI`

优先看：

- `Source/AegisOdyssey/UI/Widgets/Inventory/AOInventoryUI.cpp`

当前右键菜单主链应理解成：

1. `AOInventoryUI` 恢复这次右键请求命中的物品格子上下文。
2. `UAOInventoryUI` 提供单件使用动作，[物品格父类](../../../Source/AegisOdyssey/UI/Common/Inventory/AOInventorySlotBase.cpp)根据同一库存的选择加入丢弃。多选时只保留适用于整批的操作。
3. `AOInventoryUI` 通过 `SourceInventory->GetOrCreateContextMenuViewModel()` 拿到菜单主 ViewModel。
4. `AOInventoryUI` 把这次完整菜单快照灌入 `UMVVM_InventoryItemContextMenu`。
5. 菜单 Widget 只消费这份 ViewModel。

因此右键菜单到今天为止，唯一主入口仍然是 `AOInventoryUI`，不是库存组件自己弹，也不是 `UMVVM_InventoryMenu` 代发。

## 3. 当前菜单主 ViewModel 唯一来源

优先看：

- `Source/AegisOdyssey/Inventory/AOInventoryComponent.h`
- `Source/AegisOdyssey/Inventory/AOInventoryComponent.cpp`

当前正式来源已经收口到：

- `SourceInventory->GetOrCreateContextMenuViewModel()`

这件事对应的正式边界是：

1. 每个 `UAOInventoryComponent` 只持有属于自己的一份 `ContextMenuViewModel`。
2. `UAOInventoryComponent` 在这条链上只负责存和懒创建。
3. `UAOInventoryComponent` 不再负责统一宿主解析。
4. `UAOInventoryComponent` 不再负责统一背包兜底。

所以后续继续接右键菜单时，不要再往库存组件里加“帮你猜来源是谁”的逻辑。

## 4. 右键谁，就用谁自己的来源

当前已锁定的真实口径是：

1. 右键谁，就以这次右键命中的 `OwnerComponent` 作为真实来源。
2. 菜单上下文、菜单 ViewModel、动作执行回流，都应围绕这次真实来源库存组件展开。

这样收口的意义是：避免“右键的是 A，菜单实际挂在 B，切换一次来源后就残留旧快照”这种问题。

## 5. 当前已不是 `UMVVM_InventoryMenu` 在承接右键菜单

这条边界已经正式变化：

1. `UMVVM_InventoryMenu` 现在已经不是右键菜单来源。
2. 如果继续在 `UMVVM_InventoryMenu` 里找 `ContextMenuViewModel`，方向就错了。

右键菜单当前自己的两层 MVVM 是：

1. `UMVVM_InventoryItemContextMenu`
2. `UMVVM_InventoryItemContextAction`

## 6. 当前两层 MVVM 的职责

优先看：

- `Source/AegisOdyssey/UI/ViewModel/Inventory/MVVM_InventoryItemContextMenu.h`
- `Source/AegisOdyssey/UI/ViewModel/Inventory/MVVM_InventoryItemContextMenu.cpp`
- `Source/AegisOdyssey/UI/ViewModel/Inventory/MVVM_InventoryItemContextAction.h`
- `Source/AegisOdyssey/UI/ViewModel/Inventory/MVVM_InventoryItemContextAction.cpp`

当前职责应理解成：

1. `UMVVM_InventoryItemContextMenu` 负责整份右键菜单快照。
2. `UMVVM_InventoryItemContextAction` 负责单条动作项快照。

也就是：

1. 菜单级别的数据集中收在菜单主 ViewModel。
2. 单动作按钮的数据集中收在动作项 ViewModel。
3. 不要再把一部分状态放 Widget，一部分状态放蓝图临时变量，一部分状态放别的 ViewModel。

## 7. 当前 Widget 层只应消费 ViewModel

优先看：

- `Source/AegisOdyssey/UI/Widgets/Inventory/AOInventoryItemContextMenuWidget.h`
- `Source/AegisOdyssey/UI/Widgets/Inventory/AOInventoryItemContextMenuWidget.cpp`
- `Source/AegisOdyssey/UI/Widgets/Inventory/AOInventoryItemContextActionWidget.h`
- `Source/AegisOdyssey/UI/Widgets/Inventory/AOInventoryItemContextActionWidget.cpp`

当前正确理解是：

1. 菜单 Widget 消费 `UMVVM_InventoryItemContextMenu`。
2. 动作项 Widget 消费 `UMVVM_InventoryItemContextAction`。
3. Widget 层不应继续自己重建菜单决策。
4. Widget 层不应继续自己判断库存逻辑。

## 8. 当前动作决策仍集中在 `AOInventoryUI.cpp`

这条边界现在反而很重要：

1. 动作列表目前仍由 `AOInventoryUI.cpp` 集中构建。
2. 这意味着后续要补 `Use / Drop / Split / Equip / Unequip` 一类动作时，优先沿着这条集中决策链扩，而不是在某个按钮蓝图里偷偷写第二套规则。

## 9. 当前蓝图接线和 MVVM 命名的高风险点

当前已经暴露出两个正式风险：

### 9.1 复用按钮时同步切换动作和文案

菜单宿主是 `WBP_InventoryContext_Action`。每一行使用 [WBP_InventoryContext_Button](../../../Content/Games/UI/InventoryMenu/Information/WBP_InventoryContext_Button.uasset)，保留一个名为 `InventoryItemContextAction` 的手动可空源。[SetActionViewModel](../../../Source/AegisOdyssey/UI/Widgets/Inventory/AOInventoryItemContextActionWidget.cpp) 把同一个动作交给蓝图绑定和点击处理。多余的行清空数据源并隐藏。只在构造时通过属性路径取值，会在菜单保持打开并换目标时留下旧文案。

物品格按[库存接入约定](PROJECT_MAP.md)提供动作。制作列表右键从 [HandleRecipeEntryContextRequested](../../../Source/AegisOdyssey/UI/Widgets/Crafting/AOCraftingRecipeListWidget.cpp) 进入，使用制造组件提供的菜单。两者复用同一个动作行类。[数据源设置](D:/workspace/AO-AllItems-20261214/menu_binding.json) · [菜单保持打开和关闭重开时的对照](D:/workspace/AO-AllItems-20261214/reuse_03.json)

### 9.2 当前代码里仍存在一条临时兜底路径

当前 `AOInventoryUI.cpp` 里仍保留：

- `/Game/Games/UI/InventoryMenu/Information/WBP_InventoryContext_Action.WBP_InventoryContext_Action_C`

它能帮助调试，但它本身也是风险点，因为路径迁移、改名、宿主菜单蓝图与动作项蓝图概念混用时，都可能让排查变乱。

## 10. 当前继续接手时推荐先看什么

推荐先按这个顺序看：

1. `AOInventoryUI.cpp`
2. `AOInventoryComponent.h/.cpp`
3. `MVVM_InventoryItemContextMenu.h/.cpp`
4. `MVVM_InventoryItemContextAction.h/.cpp`
5. `AOInventoryItemContextMenuWidget.h/.cpp`
6. `AOInventoryItemContextActionWidget.h/.cpp`
7. [[制造系统项目地图]]

最后一条不是多余的。因为制造完成后的统一入库存和后续扩展动作项，会直接跨到库存和制造两个知识包。

## 11. 右键菜单按钮复用回归

**覆盖范围**　单机用苹果和水井交替打开菜单，检查了六次切换中全部 15 个动作的绑定对象，以及关闭、使用、制作一个和制作全部的结果。[背包画面](D:/workspace/AO-AllItems-20261214/reuse_03-2food.png) · [制作画面](D:/workspace/AO-AllItems-20261214/reuse_03-3well.png)。下面的饮用返杯另有单机测试，未按下述顺序逐步手动点击。

在 `TestMap` 清空制造队列，确保水分未满、背包有 1 杯饮用水。右键饮用水，核对“使用”“丢弃”“关闭”，点“关闭”后数量不变。靠近水井按 E，右键打水配方，核对“制作一个”“制作十个”“制作全部”。点一次“制作一个”，应关闭菜单且仅新增一笔打水订单。等交付后重新右键背包中的饮用水，确认多余制作按钮已隐藏，点一次“使用”应只喝掉 1 杯并返还 1 个空杯。再次关闭、重开两个菜单，确认文案与可点击状态随当前目标更新。检查本轮日志，`WBP_InventoryContext_Button` 不应再出现 `The new viewmodel MVVM_InventoryItemContextAction… cannot be set` 或其他动作项绑定错误。

## 12. 本次更新的事实来源

- [物品格选择和动作](../../../Source/AegisOdyssey/UI/Common/Inventory/AOInventorySlotBase.cpp)与[装备格单件动作](../../../Source/AegisOdyssey/UI/Widgets/FormalEquipment/AOFormalEquipmentSlotUI.cpp)决定可用操作。
- [菜单执行入口](../../../Source/AegisOdyssey/UI/Widgets/Inventory/AOInventoryUI.cpp)和[会话校验](../../../Source/AegisOdyssey/Interaction/AOInteractionSessionComponent.cpp)负责提交和检查来源。

