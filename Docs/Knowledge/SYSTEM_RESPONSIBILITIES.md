# AegisOdyssey 系统职责

**状态**　现行开发约定，2026-12-11 按本地工程源码核对。覆盖运行时模块、项目插件、编辑器和验证代码。表中的类是各系统的写入或接线入口。物品新增、入库、使用和装备的类级分工见[物品与库存职责](InventoryEquipment/PROJECT_MAP.md)。

## 框架装配与角色

| 系统 | 它决定什么、持有什么 | 交给谁继续处理 |
| --- | --- | --- |
| 资源与目录（System） | `UAOAssetManager` 加载工程资产，`UAOGameData` 提供共享数据入口及物品 ID 与定义的查询。 | 物品的行为由定义和实例解释，制造配方由制造系统解析。[资产管理](../../Source/AegisOdyssey/System/AOAssetManager.cpp) · [全局数据](../../Source/AegisOdyssey/System/AOGameData.cpp) |
| 对局、Experience 与 Game Features | `AAOGameMode` 选择本局 Experience 并协调出生。`UAOExperienceManagerComponent` 持有加载状态，执行 Experience 配置的功能动作。Game Feature 动作挂接能力、输入和界面。 | 接入之后由对应系统管理运行状态。出生点选择归出生管理组件。[对局](../../Source/AegisOdyssey/GameModes/AOGameMode.cpp) · [Experience](../../Source/AegisOdyssey/GameModes/AOExperienceManagerComponent.cpp) · [功能动作](../../Source/AegisOdyssey/GameFeatures) · [出生](../../Source/AegisOdyssey/Player/AOPlayerSpawningManagerComponent.cpp) |
| 玩家与角色（Player、Character） | `AAOPlayerController` 接玩家命令，`AAOPlayerState` 在服务端设置 PawnData 并激活其中的 Actions。角色装配自己的组件和 ASC，`UAOExtPawnComponent` 初始化 ASC 的 Owner、Avatar。结束这次绑定时，它撤销自身的订阅和 PawnData 授予，释放自身持有的 ASC 引用。 | 对局共用的功能动作归 Experience，随角色配置激活的动作归 PawnData。角色的移动、物品、技能和战斗命令分别交给各自的执行者。[玩家状态](../../Source/AegisOdyssey/Player/AOPlayerState.cpp) · [角色](../../Source/AegisOdyssey/Character/AOCharacter.cpp) · [Pawn 初始化](../../Source/AegisOdyssey/Character/AOExtPawnComponent.cpp) |
| 输入、移动与镜头 | InputConfig 和 Enhanced Input 绑定动作，`UAOHeroComponent` 将输入交给移动或能力入口。`UAOCharacterMovementComponent` 执行角色运动，Camera 组件与模式计算视点。 | 输入层表达玩家意图。动作能否执行由能力或对应玩法判断。[输入接线](../../Source/AegisOdyssey/Character/AOHeroComponent.cpp) · [角色移动](../../Source/AegisOdyssey/Character/AOCharacterMovementComponent.cpp) · [镜头](../../Source/AegisOdyssey/Camera/AOCameraComponent.cpp) |
| 地图与标点（Player、UI） | `AAOPlayerController` 持有本局私有的 `UAOMapMarkerComponent`。服务端暂按角色进入记录 200 米见方的已探索区块。地图中心限于已探索区，遮罩内仍可标点，标点不解锁区块。场景准星和地图中键都由服务端校验地表并写入。编号在该控制器内唯一且不复用，名称和颜色只用于识别。 | `GetMarkers` 列出地点，`TryGetMarker` 按编号查询当前世界坐标（厘米）。每项工作独立保存半径，团队组件监听服务端 `OnMarkerChanged` 后重新查询。移动时跟随新位置，删除时移除所有引用该点的工作。[标点簿](../../Source/AegisOdyssey/Player/AOMapMarkerComponent.h) · [地图界面](../../Source/AegisOdyssey/UI/AOMap.cpp) |
| 盟友派工（Player、Character、UI） | 玩家控制器上的 [团队组件](../../Source/AegisOdyssey/Player/AOTeamComponent.cpp) 按入队编号维护本局队员及每人最多十项安排。关卡可配初始队员和物品。完成或受阻后保留该项，整轮结束才重查。 | [背包团队页](../../Source/AegisOdyssey/UI/Layouts/AOLayout_InventoryTeam.cpp) 按入队编号提交工种、标点编号和半径（米）。[盟友工作树](../../Source/AegisOdyssey/Character/AOAllyWork.cpp) 在服务器选择圈内目标，使用角色的导航能力、装备、挥动输入及拾取交互。原采集和库存系统结算，队列不直接发放材料。[验收步骤](AI/PROJECT_MAP.md) |
| 征召与恢复敌对（Player、AI StateTree） | [AI 控制器](../../Source/AegisOdyssey/Player/AAOAIPlayerBotController.cpp) 在服务器接收已确认的关系变化，下一次计时器更新时先让旧树退出，清理目标、输入和可中断动作，再切换行为。角色及库存保持不变。离队时撤销本次派工与编号。 | 蓝图调用 `RequestTeamChange`，传所属团队和工作树表示入队，空团队表示恢复原敌人树。工作完成或受阻只推进队列。[战斗结算](../../Source/AegisOdyssey/Character/AOCharacterCombatManagerComponent.cpp) 在命中时复核队员关系。[复测步骤](AI/PROJECT_MAP.md#12-testmap-征召派工和恢复敌对复测) |
| 能力、效果与属性（AbilitySystem） | ASC 负责能力激活、效果施加和标签。AttributeSet 持有角色属性，GE、MMC 和执行计算定义修改条件及数值。生存能力按库存内容刷新负重，消耗品通过 GE 恢复水分或饱食度。 | 玩法模块提出施加效果的请求。UI、AI 读取实际属性和标签。[ASC](../../Source/AegisOdyssey/AbilitySystem/AOAbilitySystem.cpp) · [生存能力](../../Source/AegisOdyssey/AbilitySystem/Abilities/GA_AOSurvival.cpp) · [生存效果](../../Source/AegisOdyssey/AbilitySystem/AOEffects/AOSurvivalEffects.cpp) |

## 玩法与世界对象

| 系统 | 它决定什么、持有什么 | 交给谁继续处理 |
| --- | --- | --- |
| 物品与库存（Items、Inventory） | 世界物件提供可拾取内容。物品定义与片段描述品类，实例承接使用。库存组件持有槽位与数量，校验并提交入库、扣量和交换。 | 采集与制造决定给什么；使用效果归相应片段或装备行为。具体类和接口见[物品职责](InventoryEquipment/PROJECT_MAP.md)。 |
| 手持与正式装备（Equipment） | 快捷栏记录手持实例及来源，武器管理器按装备定义授予和回收能力。正式穿戴管理器按穿戴槽同步已装备实例和授予句柄。 | 库存负责移物，装备实例负责装备实体，ASC 接收能力或效果。[快捷栏](../../Source/AegisOdyssey/Equipment/AOQuickBarComponent.cpp) · [武器管理](../../Source/AegisOdyssey/Equipment/AOWeaponManagerComponent.cpp) · [正式穿戴](../../Source/AegisOdyssey/Equipment/Formal/AOFormalEquipmentManagerComponent.cpp) |
| 交互与容器会话（Interaction） | 目标提供操作、时长和可用条件。玩家和 AI 都通过角色组件查询和发起。服务端复核角色、目标实例、操作标识和可达性，长按到期再复核，由目标结算。会话组件和容器模型校验跨容器操作。 | 玩家的附近列表按实例和操作保持选择。AI 直接调用角色组件。拾取提交接收批次，容器会话校验通过后调用库存入口。[列表选择](../../Source/AegisOdyssey/Interaction/Abilities/AOGameplayAbility_Interact.cpp) · [角色入口](../../Source/AegisOdyssey/Interaction/AOInteractionComponent.cpp) · [会话](../../Source/AegisOdyssey/Interaction/AOInteractionSessionComponent.cpp) · [容器操作](../../Source/AegisOdyssey/Interaction/Session/AOContainerInteractionSessionModel.cpp) · [拾取](../../Source/AegisOdyssey/Interaction/PickUpable.cpp) |
| 采集（Harvest） | 采集能力确认命中。Resolver 根据工具和目标算出请求进度，节点用自身剩余进度算出实际扣量和耗尽结果，Resolver 据此生成产物。节点负责保存进度和再生状态。 | 采集能力先提交奖励，再让节点应用进度变化。库存负责接收产物。[采集能力](../../Source/AegisOdyssey/Harvest/Abilities/GA_Harvest.cpp) · [采集结算](../../Source/AegisOdyssey/Harvest/System/AOHarvestResolver.cpp) · [采集节点](../../Source/AegisOdyssey/Harvest/Core/AOHarvestableComponent.cpp) |
| 制造与生产设施（Crafting） | 角色持有配方知识和随身队列。普通工作台与熔炉各自持有配方表、原料区、成品区和订单。工作台通过智能对象互斥操作，熔炉自动运转。 | 角色提交请求，设施核对配方、整单容量并扣料。成品区满时暂停等待，角色队列才有落地回退。[制造组件](../../Source/AegisOdyssey/Crafting/Components/AOCraftingComponent.cpp) · [设施分工与验收](BuildingSystem/SMART_OBJECTS_AND_WORKSTATIONS.md) |
| 建造（Building） | 建筑物品片段关联世界实体。角色建造组件处理预览、支撑、占位和放置扣量。服务器只接受玩家控制的角色发起回收和拆除。回收返还整件，拆除按造价返还材料，无配方建筑可直接关联物品，拆除没有建材返还。 | 交互组件确认长按，技能或效果确定命中目标或范围。两种来源共用建筑的拆除结算。库存预留背包，存货与放不下的返还进袋。成功移除后设施结束使用、释放占位并清空未完订单，失败保留原状态。拆除成功才由观察者模拟碎片。[放置](../../Source/AegisOdyssey/Building/AOBuildingPlacementComponent.cpp) · [建筑实体](../../Source/AegisOdyssey/Building/AOPlaceableBuilding.cpp) · [物品去向](InventoryEquipment/PROJECT_MAP.md) · [破碎验收](BuildingSystem/BUILDINGS_BACKLOG.md#建筑破碎验收) |
| 战斗（Character、AbilitySystem、ExecCal、Combat） | 攻击能力执行动作和命中检测，角色战斗组件处理命中上下文、攻防与受击反应；伤害执行计算算出结算量，属性集接收结果。Combat 下的效果配置和 GameplayCue 呈现反馈。 | 战斗消息传达已发生的结果。装备提供攻击所需的实例与能力，动画提供时机。[战斗组件](../../Source/AegisOdyssey/Character/AOCharacterCombatManagerComponent.cpp) · [伤害计算](../../Source/AegisOdyssey/ExecCal/ExecCal_Damage.cpp) · [生命属性](../../Source/AegisOdyssey/AbilitySystem/Attributes/Core/AOHealthAttributeSet.cpp) · [结果消息](../../Source/AegisOdyssey/AOCombatMessageSubsystem.cpp) |
| 技能（SkillSystem） | 技能定义描述技能，技能组件持有技能槽、已装备技能实例及对应能力的授予关系，技能能力执行施放。 | 技能来源物品提供定义引用。玩家和 AI 走角色的技能执行入口，冷却通过能力系统查询。[技能组件](../../Source/AegisOdyssey/SkillSystem/Components/AOSkillComponent.cpp) · [技能能力](../../Source/AegisOdyssey/SkillSystem/Core/AOSkillGameplayAbility.cpp) |
| 动作编排（StateTree） | 角色战斗树接收直接输入与预输入，把事件送给当前状态；条件和任务决定动作如何衔接、何时结束。敌人逻辑树使用相同的 StateTree 机制表达行为。 | 任务通过角色的能力与技能入口执行动作。改连段衔接查战斗树与输入窗口，改一次命中的数值查战斗结算。[角色战斗树](../../Source/AegisOdyssey/StateTree/CombatStateTree/AOCombatStateTree.cpp) · [状态树任务](../../Source/AegisOdyssey/StateTree/Tasks) |
| AI 决策（Character/Enemies、AI StateTree） | 决策组件读取感知、属性、装备等事实，维护已提交的意图和行动记录。AI 树消费这些事实和意图，处理执行受阻与重选。 | AI 调用与玩家共用的移动、库存、技能或战斗入口。敌人使用补给的偏好归 AI，物品消耗和角色恢复仍由原系统结算。[AI 行为规范](AI/BEHAVIOR_ARCHITECTURE.md) · [决策状态](../../Source/AegisOdyssey/Character/Enemies/AI/Decision/AOAIDecisionComponent.h) · [物品执行](../../Source/AegisOdyssey/Character/Enemies/AI/AOAIInventoryRuntimeUseLibrary.cpp) |

## 表现、复制与工程工具

| 系统 | 它拥有的职责和状态 | 接口边界 |
| --- | --- | --- |
| 开发期性能监控 | [UAOGameInstance](../../Source/AegisOdyssey/System/AOGameInstance.cpp) 配对注册和退订引擎帧时，按地图记录进程采样摘要。 | 玩法系统不另建帧时状态。主 Agent 复现，性能监控子智能体只读复核。[采样和交接](PERFORMANCE.md) |
| 动画（Animation） | AnimInstance 组织姿态和表现，蒙太奇通知声明动作窗口与事件时机。 | 改出手时机查蒙太奇和通知；改命中、消耗、伤害规则查消费事件的玩法代码。[动画实例](../../Source/AegisOdyssey/Animation/AOAnimInstance.cpp) · [动作窗口](../../Source/AegisOdyssey/Animation/NotifyState) |
| HUD 与菜单（UI） | HUD 桥接组件订阅玩法变化，ViewModel 持有显示快照、选择和交互反馈，Widget 绘制控件并转发输入。 | 获得提示消费库存消息；属性条订阅属性；制作按钮向制造组件提交请求。UI 可以预判按钮可用，权威入口再次校验。[HUD 桥接](../../Source/AegisOdyssey/UI/AOHUDViewModelComponent.cpp) · [库存面板](../../Source/AegisOdyssey/UI/Widgets/Inventory/AOInventoryUI.cpp) · [制造 ViewModel](../../Source/AegisOdyssey/UI/ViewModel/MVVM_Crafting.cpp) |
| 联机、消息与共享类型 | RPC、复制字段和 OnRep 归拥有该状态的系统。库存 Fast Array 复制槽位，ASC 复制属性。消息子系统分发已经提交的变化。根目录的 GameplayTag、上下文与 Enum 定义供多方传递同一种含义。 | 客户端发出请求与服务端提交结果是两个时点。验证库存、穿戴或制造时分别查看权威状态和客户端观察值。[库存](../../Source/AegisOdyssey/Inventory/AOInventoryComponent.cpp) · [属性复制](../../Source/AegisOdyssey/AbilitySystem/Attributes/Core/AOSurvivalAttributeSet.cpp) · [消息分发](../../Source/AegisOdyssey/Inventory/AOInventoryMessageSubsystem.cpp) |
| 插件与资产 | AOGameCore 承载项目 Game Feature 内容；CommonGame、CommonUser、CommonLoadingScreen、ModularGameplayActors、UIExtension 提供可复用的游戏、用户、加载与 UI 接线。Content、Config 和 Feature 资产配置类、引用和本局组合。 | 单个物品的数值、效果或配方优先使用所属系统已有的资产字段。插件启用与运行时模块依赖查[工程描述](../../AegisOdyssey.uproject)、[模块依赖](../../Source/AegisOdyssey/AegisOdyssey.Build.cs)和[项目功能插件](../../Plugins/GameFeatures/AOGameCore/AOGameCore.uplugin)。 |
| 编辑器、测试与工具 | AegisOdysseyEditor 负责编辑器扩展与编辑器环境验收；TestProject 和项目测试插件放自动化用例，Tools、ue-harness 放外部开发与验证工具，RiderLink 提供 IDE 集成。 | 正式实现落到 Runtime 模块或所属玩法资产，测试经相同入口驱动并观察结果。[编辑器模块](../../Source/AegisOdysseyEditor) · [运行时模块中的测试](../../Source/AegisOdyssey/TestProject) · [测试插件](../../Plugins/Tests/AegisOdysseyTests) |

## 跨系统改动怎样归属

- **新饮品恢复更多水分并留下同一种空杯。** 复用消耗片段，在定义上选择恢复效果和返还物。恢复算法变化归生存效果；新物品沿用原算法时只配数据。
- **角色满载还能否获得物品。** 槽位和净重是否允许由库存回答。采集是否发奖、制造是否把产物放到地上、使用失败是否保留消耗品，分别归相应玩法。
- **NPC 在缺水时主动使用饮品。** 缺水事实来自属性集，何时值得用归决策组件。实际使用仍走物品实例和既有库存入口，玩家与 NPC 产生相同的库存和属性结果。
- **改变所有使用者共有的库存规则。** 改动前指出要维持的库存事实、已有调用方和失败后的可观察状态。例如改堆叠身份，要同时检查按定义发放、拾取实例、槽位交换和消耗置换。某一件物品的新效果不足以推出这项改动。

**事实来源**　每行末尾的链接指向对应写入、调用或装配入口。本文按源码划分职责，具体场景的运行验证范围随对应系统的验收记录维护。
