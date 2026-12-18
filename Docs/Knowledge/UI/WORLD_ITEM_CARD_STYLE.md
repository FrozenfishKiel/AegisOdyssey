# 物品信息卡的配色与操作提示

**状态**　2026-12-17，已接入背包、物品栏和制造列表。第三版是用户确认的静态样板。TestMap 单人独立游戏已检查 1920×1080 和 1280×720 下的悬停、右键菜单、使用与关闭恢复。

## 前两版铁剑样稿

| 第一版 | 第二版候选 |
| --- | --- |
| ![第一版铁剑卡，亮色包边、带厚度的键帽与底栏](Examples/WorldItemCard/IronSword-V1.png) | ![第二版铁剑卡，灰蓝切角细边，卡片收在物品说明下方](Examples/WorldItemCard/IronSword-V2.png) |

第一版沿用了用户参考图的阅读顺序。左侧看物品轮廓，右侧读名称，再往下读说明。两张整稿都缩到 420 像素宽对照时，第一版两个亮铜色倒角和凸起的 E 键仍很显眼，按钮还占了完整一行。第二版保留了剑刃的亮面，两行正文也都能读清。420 像素是本次离线对照的宽度，实机占屏待验。

第二版保留剑身的明暗和卡头的大块笔触，把框线收成低对比的灰蓝细边，说明结束处就是卡片底部。用户指出“颜色有点单一了”，并明确“本质是：要有层次感”。下一轮沿用第一版边框的暖色，让卡头、正文和操作区通过冷暖与明度区分。边框和按钮都可以保留色相，减少倒角高光和投影厚度。

## 第三版定稿 · 背包物品悬停

![铁剑第三版，暖铜细边与青灰卡头，下方为鼠标右键提示](Examples/WorldItemCard/IronSword-V3.png)

这版以第二版的图标位置、名称和正文排版为底，从第一版取回旧铜色，把它收在细边和切角上。卡头用青灰色大笔触衬出剑刃，物品名称用暖象牙白。正文落在纹理更少、明度更低的深棕灰底上，底部再用稍亮的褐色窄带托住操作提示。整稿缩到 420 像素宽时，仍能先认出铁剑，再读说明，最后找到操作。以后复用这一画风，先拉开这三块底色的冷暖和明度，把最清晰的材质高光留给物品。

### 游戏内的悬停卡和右键菜单

[三个控件蓝图](../../../Content/Games/UI/InventoryMenu/Information)按区域取用[卡片底图](../../../Content/Games/UI/InventoryMenu/Art/T_ItemCard.png)。名称、说明和物品图标来自当前物品定义。卡片宽 420 个布局单位，正文换行时向下扩展。卡片从所在格或列表行的边缘向屏幕中间展开，右键菜单从点击位置展开。

有操作时，底栏显示项目已有的鼠标右键图标和「查看更多操作」。库存格沿用右键操作列表，制造列表只在已接入菜单的配方行提示。只读材料没有操作提示。打开菜单时收起悬停卡，执行动作仍由原有库存或制造入口处理。

## 下次出图时怎样取材

1. **先核对触发场景和文字。** 地面铁剑通过 `AAOItem::GatherInteractionOptions` 提供交互选项，选项有主标题和补充提示。库存悬停则从物品定义取名称、说明和图标。起稿前分清正在画哪个入口，分别确认能显示哪些信息、玩家此时能做什么。按键写进画稿前，还要核对该入口是否实际展示按键提示。
2. **排版和画风各有依据。** 用户的护甲卡参考图用来确定阅读顺序。项目物品图标决定物品轮廓、光向和笔触。卡头可借《暗铸古遗长矛》的低饱和中间调与归并明暗，把局部刃光留给物品本身。参考图里的等级、耐久和操作栏只有在本项目入口有相应内容时才安排位置。
3. **以物品为视觉重心。** 将候选缩到预计的游戏显示宽度，先看视线是否落在物品和名称，再读正文。如果最先看到一圈反光，先收去厚倒角和连续高光，同时保留边框与相邻底色的冷暖差。有操作时，低矮的底色条承托按键和动词；没有对应操作时，卡片随正文收短。接入后再在实际明暗背景上检查占屏和可读性。

## 实机验收

在开发版单人运行 `/Game/Levels/TestMap`，打开控制台，依次执行 `GiveItem 7 1` 和 `GiveItem 10 3`。关掉控制台，按 Tab 打开背包，先确认右下物品栏有一把铁剑和三块木板。以同一分辨率和 UI 缩放保留各步骤的整屏截图。

| 操作 | 应看到的结果 | 异常时先查 |
| --- | --- | --- |
| 悬停铁剑，再移到木板，最后移到空格 | 铁剑卡显示当前名称、图标和说明，底栏用[鼠标右键图标](../../../Content/Games/UI/Input/Art/Glyphs/Mouse/T_Input_RightMouseButton.png)配「查看更多操作」。木板只显示信息，空格不留卡片。 | [AOInventoryUI.cpp](../../../Source/AegisOdyssey/UI/Widgets/Inventory/AOInventoryUI.cpp) 的 `ShowHoverTooltip` 和 `BuildInventoryItemContextActions`，再看[悬停卡](../../../Source/AegisOdyssey/UI/Widgets/HUD/AOItemHoverTooltipWidget.cpp)的 `RefreshHeaderFromViewModel`。 |
| 右键木板，再右键铁剑，点「关闭」 | 木板不弹菜单。铁剑的「使用」「关闭」可见，悬停卡不挡按钮，菜单不越过屏幕底边。点「关闭」后菜单消失。 | [菜单控件](../../../Source/AegisOdyssey/UI/Widgets/Inventory/AOInventoryItemContextMenuWidget.cpp)的 `OpenMenu`、`RefreshActionEntries` 和库存界面的 `PositionItemPopup`。 |
| 悬停左侧「木棍」配方，右键打开菜单，点空白处，再移到「需求材料」旁的原木图标 | 配方有右键提示，菜单列出「制作一个」「制作十个」「制作全部」。点空白处后菜单关闭。原木有说明，无操作栏。 | [制造列表](../../../Source/AegisOdyssey/UI/Widgets/Crafting/AOCraftingRecipeListWidget.cpp)的 `ShowHoverTooltip` 和 `HandleRecipeEntryContextRequested`，确认命中材料图标。 |
| 快速在木板与铁剑间切换，停在铁剑上，按 Tab 关闭再打开背包 | 停下后只显示铁剑卡。关闭背包后卡片收起，重开后可再次悬停和右键。 | [悬停快照](../../../Source/AegisOdyssey/UI/ViewModel/MVVM_ItemHoverTooltip.cpp)的 `HideTooltip` 和 `ForceHideTooltip`，检查旧来源是否误关新卡。 |

## 事实来源

- 用户在本轮提供的护甲信息卡截图，以及对第一版的反馈：“边框金属感太重了，可以稍微2D风格化一点，包括按钮也是”。
- 用户在第三版审稿时确认定稿，并要求“生成一批按键提示的UI来表达按键”，“需要覆盖所有的按键”。
- 铁剑样稿制作时的名称 `IronSword`、中文说明与图标来自[铁剑定义](../../../Content/Games/Items/Weapons/Sword/IronSword/BP_IronSwordDefinition.uasset)和[铁剑图标](../../../Content/Games/UI/InventoryMenu/Art/ItemIcons/T_ItemIcon_IronSword.png)。本次实机显示名为「铁剑」，说明也随物品定义更新。
- 本地实机证据在 `Saved/Verification/ItemCards_1217/` 下。`before`、`after` 和 `scaled` 分别保留改前、改后和缩放截图，对应同名日志。自动验证通过 CommonUI 打开背包并向 Slate 发送指针输入。上表的 Tab 是手动复测入口。
- 用 UE 命令行读取地面铁剑的蓝图类默认值，交互选项的主标题为 `IronSword`，补充提示为 `A Sword.`。图中的长中文说明取自物品定义。可核对[铁剑 Actor](../../../Content/Games/Items/Weapons/Sword/IronSword/BP_IronSword.uasset)、[物品交互入口](../../../Source/AegisOdyssey/Items/AOItem.cpp)、[交互选项结构](../../../Source/AegisOdyssey/Interaction/InteractionOption.h)及[库存悬停的字段读取](../../../Source/AegisOdyssey/UI/ViewModel/MVVM_ItemHoverTooltip.cpp)。
- “查看更多操作”是用户指定的提示文案。背包物品格在 `NativeOnMouseEnter` 显示悬停说明，在 `NativeOnMouseButtonDown` 收到 `EKeys::RightMouseButton` 后解析物品格；有可列出的动作时才打开菜单。地面铁剑在 TestMap 按 E 执行拾取，两处分别使用各自的输入提示。[背包物品格的输入处理](../../../Source/AegisOdyssey/UI/Widgets/Inventory/AOInventoryUI.cpp) · [地面铁剑试玩入口](../../AnimationWorkflow/IRON_SWORD_MONTAGES.md)
- 项目统一画风的样板与笔触记录见[物品图标工作流](ITEM_ICONS.md)和[画风笔记](ITEM_ICON_STYLE_NOTES.md)。
