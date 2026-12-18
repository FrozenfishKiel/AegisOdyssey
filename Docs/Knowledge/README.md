# AegisOdyssey 项目知识库

[游戏背景与核心玩法](GAME_VISION.md)记录世界观基调、玩家与 AI 同伴的协作方式，以及两部参考作品各自的参考范围。

[人物生成工作流](Characters/WORKFLOW.md)从角色设定、概念图走到 MetaHuman、骨架适配与实机测试。[人物生成笔记](Characters/GENERATION_NOTES.md)保留各批原图、用户意见、提示词和对照经验。

## 代码职责

- [全工程系统职责](SYSTEM_RESPONSIBILITIES.md)说明各系统决定哪些规则、持有哪些状态、跨系统调用走哪里。
- [物品与库存职责](InventoryEquipment/PROJECT_MAP.md)细到定义、片段、实例、槽位、获得、消耗、手持、穿戴和制造的具体类。

## 玩法设计与待办

| 类别 | 查什么、往哪里补 |
| --- | --- |
| [物品、配方与武器稀有度](CraftingSystem/ITEMS_AND_CRAFTING_BACKLOG.md) | 单件物品从哪里获得、在哪里制作、需要哪些材料，以及现有配方的实测基线 |
| [开局制造配方与数值表（Excel）](CraftingSystem/CRAFTING_BALANCE_V1.xlsx) | 可编辑的首测用料、产量、耗时和负重建议，以及从空手到工作台和铁剑的路线测算 |
| [玩法系统](GAMEPLAY_SYSTEMS_BACKLOG.md) | 多种物品共用的交互与结算规则，包括徒手拾取、采集、制造、背包溢出、搜刮和偷窃 |
| [建筑与生产设施](BuildingSystem/BUILDINGS_BACKLOG.md) | 逐项记录建筑或设施从哪里来、玩家怎样使用，以及游戏内验收条件 |
| [智能对象与工作台制造](BuildingSystem/SMART_OBJECTS_AND_WORKSTATIONS.md) | 玩家与 AI 共用交互、建筑回收与拆除、设施配方和库存的已确认规则、工程现状与待定问题 |

## 相关工程资料

- [采集对象与产量结算](HarvestSystem/OBJECTS_AND_RESOLUTION.md)
- [制造队列与配方现状](CraftingSystem/CURRENT_IMPLEMENTED_STATE_2026-05-28.md)
- [角色和容器的库存交互](InteractionSystem/TARGET_INVENTORY_SESSION_RULES_2026-05-29.md)
- [知识库整理方案](KNOWLEDGE_BASE_PLAN.md) · [历史资料索引](HISTORY_NOTICE_INDEX.md)
