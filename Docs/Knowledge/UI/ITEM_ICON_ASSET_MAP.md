# 已入库的物品与设施 UI 素材

2026-12-09，分支 `v2.0`。第 01–48 批已选 101 个物品或设施的 103 张原图作为 Texture2D 入库。两种猪皮和两种牛皮外观分别保存。

内容浏览器根目录为 `/Game/Games/UI/InventoryMenu/Art`。各表列出相对资产路径，原始 PNG 在工程 Content 下同名同目录。已有铁剑（ID 7）和木矛（ID 8）位于 `ItemIcons/T_ItemIcon_IronSword` 和 `ItemIcons/T_ItemIcon_WoodenSpear`。

**接入状态（2026-12-14）**　表中 101 个对象均有物品 ID。牛皮用大斑纹版，猪皮用摊开版，另两张仍作备选。铁剑、木矛和头盔沿用表外的 3 个既有 ID。按下表“已知对应”查名称和编号，获取位置见[物品与配方](../CraftingSystem/ITEMS_AND_CRAFTING_BACKLOG.md)。

**事实来源**　[物品总表](../../../Content/Games/Items/DT_ItemData.uasset)、各定义的库存图标片段与[冷启动回读](D:/workspace/AO-AllItems-20261214/audit_final.json)。

版本取自 D 盘美术目录各批的 `approved-icons/APPROVED.md`，牛皮横铺版按原始文件名保留来源。

## 材料（46 张）

| 名称 | 批次 | 选中版本 | 纹理路径（相对根目录） | 已知对应 |
| --- | --- | --- | --- | --- |
| 曼陀罗 | 03 | V1 | `ItemIcons/Materials/Foraging/T_ItemIcon_Datura` | 19／曼陀罗 |
| 通用动物皮 | 06 | V1 | `ItemIcons/Materials/HidesAndAntlers/T_ItemIcon_AnimalHide` | 22／通用动物皮 |
| 牛皮（大斑纹） | 39 | V1 | `ItemIcons/Materials/HidesAndAntlers/T_ItemIcon_CowHide_Spotted` | 23／牛皮 |
| 牛皮（横铺） | 39 | 横铺原稿 | `ItemIcons/Materials/HidesAndAntlers/T_ItemIcon_CowHide_Wide` | — |
| 猪皮（对折） | 39 | V2 | `ItemIcons/Materials/HidesAndAntlers/T_ItemIcon_PigHide_Folded` | — |
| 猪皮（摊开） | 39 | V1 | `ItemIcons/Materials/HidesAndAntlers/T_ItemIcon_PigHide_Spread` | 24／猪皮 |
| 成熟鹿角 | 41 | V1 | `ItemIcons/Materials/HidesAndAntlers/T_ItemIcon_DeerAntler` | 25／成熟鹿角 |
| 金锭 | 04 | V1 | `ItemIcons/Materials/StoneAndMetal/T_ItemIcon_GoldIngot` | 26／金锭 |
| 金矿 | 04 | V1 | `ItemIcons/Materials/StoneAndMetal/T_ItemIcon_GoldOre` | 27／金矿 |
| 铁锭 | 04 | V2 | `ItemIcons/Materials/StoneAndMetal/T_ItemIcon_IronIngot` | 28／铁锭 |
| 铁矿 | 08 | V1 | `ItemIcons/Materials/StoneAndMetal/T_ItemIcon_IronOre` | 5／铁矿 |
| 岩石 | 08 | V1 | `ItemIcons/Materials/StoneAndMetal/T_ItemIcon_Rock` | 4／岩石 |
| 煤矿 | 37 | V1 | `ItemIcons/Materials/StoneAndMetal/T_ItemIcon_CoalOre` | 29／煤矿 |
| 银锭 | 37 | V1 | `ItemIcons/Materials/StoneAndMetal/T_ItemIcon_SilverIngot` | 30／银锭 |
| 银矿 | 37 | V1 | `ItemIcons/Materials/StoneAndMetal/T_ItemIcon_SilverOre` | 31／银矿 |
| 青铜锭 | 38 | V2 | `ItemIcons/Materials/StoneAndMetal/T_ItemIcon_BronzeIngot` | 32／青铜锭 |
| 煤炭 | 38 | V1 | `ItemIcons/Materials/StoneAndMetal/T_ItemIcon_Coal` | 33／煤炭 |
| 钢锭 | 38 | V1 | `ItemIcons/Materials/StoneAndMetal/T_ItemIcon_SteelIngot` | 34／钢锭 |
| 普通布料 | 02 | V1 | `ItemIcons/Materials/TextilesAndRope/T_ItemIcon_CommonCloth` | 35／普通布料 |
| 良布 | 02 | V1 | `ItemIcons/Materials/TextilesAndRope/T_ItemIcon_FineCloth` | 36／良布 |
| 烂布 | 02 | V1 | `ItemIcons/Materials/TextilesAndRope/T_ItemIcon_Rag` | 37／烂布 |
| 羊毛 | 02 | V1 | `ItemIcons/Materials/TextilesAndRope/T_ItemIcon_RawWool` | 38／羊毛 |
| 上乘布料 | 02 | V1 | `ItemIcons/Materials/TextilesAndRope/T_ItemIcon_SuperiorCloth` | 39／上乘布料 |
| 绳子 | 07 | V1 | `ItemIcons/Materials/TextilesAndRope/T_ItemIcon_Rope` | 6／绳子 |
| 粗绳 | 40 | V1 | `ItemIcons/Materials/TextilesAndRope/T_ItemIcon_CoarseRope` | 40／粗绳 |
| 良好绳 | 40 | V1 | `ItemIcons/Materials/TextilesAndRope/T_ItemIcon_FineRope` | 41／良好绳 |
| 草绳 | 40 | V1 | `ItemIcons/Materials/TextilesAndRope/T_ItemIcon_GrassRope` | 42／草绳 |
| 上乘绳 | 40 | V1 | `ItemIcons/Materials/TextilesAndRope/T_ItemIcon_SuperiorRope` | 43／上乘绳 |
| 木板 | 01 | V1 | `ItemIcons/Materials/Wood/T_ItemIcon_WoodPlank` | 10／木板 |
| 木棍 | 01 | V1 | `ItemIcons/Materials/Wood/T_ItemIcon_WoodStick` | 9／木棍 |
| 橡树叶 | 07 | V2 | `ItemIcons/Materials/Wood/T_ItemIcon_OakLeaves` | 1／橡树叶 |
| 橡木 | 07 | V1 | `ItemIcons/Materials/Wood/T_ItemIcon_OakWood` | 2／橡木 |
| 桦树叶 | 32 | V1 | `ItemIcons/Materials/Wood/T_ItemIcon_BirchLeaves` | 44／桦树叶 |
| 枫树叶 | 32 | V1 | `ItemIcons/Materials/Wood/T_ItemIcon_MapleLeaves` | 45／枫树叶 |
| 云杉针叶 | 32 | V2 | `ItemIcons/Materials/Wood/T_ItemIcon_SpruceNeedles` | 46／云杉针叶 |
| 桦木 | 33 | V2 | `ItemIcons/Materials/Wood/T_ItemIcon_BirchWood` | 47／桦木 |
| 枫木 | 33 | V2 | `ItemIcons/Materials/Wood/T_ItemIcon_MapleWood` | 48／枫木 |
| 云杉木 | 33 | V1 | `ItemIcons/Materials/Wood/T_ItemIcon_SpruceWood` | 49／云杉木 |
| 桦木板 | 34 | V1 | `ItemIcons/Materials/Wood/T_ItemIcon_BirchPlank` | 50／桦木板 |
| 枫木板 | 34 | V1 | `ItemIcons/Materials/Wood/T_ItemIcon_MaplePlank` | 51／枫木板 |
| 云杉木板 | 34 | V1 | `ItemIcons/Materials/Wood/T_ItemIcon_SprucePlank` | 52／云杉木板 |
| 桦木棍 | 35 | V1 | `ItemIcons/Materials/Wood/T_ItemIcon_BirchStick` | 53／桦木棍 |
| 枫木棍 | 35 | V1 | `ItemIcons/Materials/Wood/T_ItemIcon_MapleStick` | 54／枫木棍 |
| 云杉木棍 | 35 | V1 | `ItemIcons/Materials/Wood/T_ItemIcon_SpruceStick` | 55／云杉木棍 |
| 橡木板 | 36 | V2 | `ItemIcons/Materials/Wood/T_ItemIcon_OakPlank` | 56／橡木板 |
| 橡木棍 | 36 | V1 | `ItemIcons/Materials/Wood/T_ItemIcon_OakStick` | 57／橡木棍 |

## 食物与饮品（37 张）

| 名称 | 批次 | 选中版本 | 纹理路径（相对根目录） | 已知对应 |
| --- | --- | --- | --- | --- |
| 水杯 | 05 | V2 | `ItemIcons/FoodDrink/Drinks/T_ItemIcon_WaterCup` | 1002／饮用水 |
| 浆果 | 03 | V1 | `ItemIcons/FoodDrink/Foraging/T_ItemIcon_Berries` | 21／浆果 |
| 普通蘑菇 | 03 | V1 | `ItemIcons/FoodDrink/Foraging/T_ItemIcon_CommonMushroom` | 20／普通蘑菇 |
| 毒蘑菇 | 03 | V1 | `ItemIcons/FoodDrink/Foraging/T_ItemIcon_PoisonMushroom` | 18／毒蘑菇 |
| 通用生肉 | 05 | V3 | `ItemIcons/FoodDrink/MeatAndFish/T_ItemIcon_RawMeat` | 58／通用生肉 |
| 猪里脊 | 23 | V2 | `ItemIcons/FoodDrink/MeatAndFish/T_ItemIcon_PorkTenderloin` | 59／猪里脊 |
| 鸡肉 | 24 | V1 | `ItemIcons/FoodDrink/MeatAndFish/T_ItemIcon_ChickenMeat` | 60／鸡肉 |
| 猪五花肉 | 24 | V1 | `ItemIcons/FoodDrink/MeatAndFish/T_ItemIcon_PorkBelly` | 61／猪五花肉 |
| 猪前腿 | 24 | V1 | `ItemIcons/FoodDrink/MeatAndFish/T_ItemIcon_PorkForeleg` | 62／猪前腿 |
| 羊肉 | 26 | V1 | `ItemIcons/FoodDrink/MeatAndFish/T_ItemIcon_LambMeat` | 63／羊肉 |
| 鹿茸 | 26 | V1 | `ItemIcons/FoodDrink/MeatAndFish/T_ItemIcon_VelvetAntler` | 64／鹿茸 |
| 鹿肉 | 26 | V1 | `ItemIcons/FoodDrink/MeatAndFish/T_ItemIcon_Venison` | 65／鹿肉 |
| 烤猪肉 | 28 | V1 | `ItemIcons/FoodDrink/MeatAndFish/T_ItemIcon_RoastPork` | 66／烤猪肉 |
| 烤猪前腿 | 28 | V1 | `ItemIcons/FoodDrink/MeatAndFish/T_ItemIcon_RoastPorkForeleg` | 67／烤猪前腿 |
| 烤猪里脊 | 28 | V1 | `ItemIcons/FoodDrink/MeatAndFish/T_ItemIcon_RoastPorkTenderloin` | 68／烤猪里脊 |
| 烤鸡腿 | 29 | V1 | `ItemIcons/FoodDrink/MeatAndFish/T_ItemIcon_RoastChickenLeg` | 69／烤鸡腿 |
| 烤五花肉 | 29 | V1 | `ItemIcons/FoodDrink/MeatAndFish/T_ItemIcon_RoastPorkBelly` | 70／烤五花肉 |
| 烤整鸡 | 29 | V1 | `ItemIcons/FoodDrink/MeatAndFish/T_ItemIcon_RoastWholeChicken` | 71／烤整鸡 |
| 烤鸡胸肉 | 30 | V1 | `ItemIcons/FoodDrink/MeatAndFish/T_ItemIcon_RoastChickenBreast` | 72／烤鸡胸肉 |
| 面包 | 05 | V1 | `ItemIcons/FoodDrink/Pantry/T_ItemIcon_Bread` | 1001／面包 |
| 鸡蛋 | 12 | V1 | `ItemIcons/FoodDrink/Pantry/T_ItemIcon_Egg` | 73／鸡蛋 |
| 豆腐 | 13 | V1 | `ItemIcons/FoodDrink/Pantry/T_ItemIcon_Tofu` | 74／豆腐 |
| 香蕉 | 10 | V1 | `ItemIcons/FoodDrink/Produce/T_ItemIcon_Banana` | 75／香蕉 |
| 红薯 | 10 | V1 | `ItemIcons/FoodDrink/Produce/T_ItemIcon_SweetPotato` | 76／红薯 |
| 西瓜 | 10 | V1 | `ItemIcons/FoodDrink/Produce/T_ItemIcon_Watermelon` | 77／西瓜 |
| 苹果 | 11 | V1 | `ItemIcons/FoodDrink/Produce/T_ItemIcon_Apple` | 78／苹果 |
| 番石榴 | 11 | V1 | `ItemIcons/FoodDrink/Produce/T_ItemIcon_Guava` | 79／番石榴 |
| 桃子 | 11 | V2 | `ItemIcons/FoodDrink/Produce/T_ItemIcon_Peach` | 80／桃子 |
| 青苹果 | 12 | V1 | `ItemIcons/FoodDrink/Produce/T_ItemIcon_GreenApple` | 81／青苹果 |
| 青菜 | 13 | V1 | `ItemIcons/FoodDrink/Produce/T_ItemIcon_BokChoy` | 82／青菜 |
| 白菜 | 13 | V1 | `ItemIcons/FoodDrink/Produce/T_ItemIcon_NapaCabbage` | 83／白菜 |
| 玉米 | 15 | V1 | `ItemIcons/FoodDrink/Produce/T_ItemIcon_Corn` | 84／玉米 |
| 石榴 | 15 | V1 | `ItemIcons/FoodDrink/Produce/T_ItemIcon_Pomegranate` | 85／石榴 |
| 冬瓜 | 15 | V1 | `ItemIcons/FoodDrink/Produce/T_ItemIcon_WinterMelon` | 86／冬瓜 |
| 辣椒 | 17 | V1 | `ItemIcons/FoodDrink/Produce/T_ItemIcon_ChiliPepper` | 87／辣椒 |
| 生姜 | 17 | V1 | `ItemIcons/FoodDrink/Produce/T_ItemIcon_Ginger` | 88／生姜 |
| 红枣 | 17 | V1 | `ItemIcons/FoodDrink/Produce/T_ItemIcon_RedJujube` | 89／红枣 |

## 工具与器具（5 张）

| 名称 | 批次 | 选中版本 | 纹理路径（相对根目录） | 已知对应 |
| --- | --- | --- | --- | --- |
| 空木杯 | 01 | V1 | `ItemIcons/Tools/T_ItemIcon_EmptyCup` | 17／空杯子 |
| 简易镐 | 01 | V2 | `ItemIcons/Tools/T_ItemIcon_SimplePickaxe` | 14／简易镐 |
| 简易斧 | 09 | V2 | `ItemIcons/Tools/T_ItemIcon_SimpleAxe` | 11／简易斧 |
| 加固斧 | 44 | V1 | `ItemIcons/Tools/T_ItemIcon_ReinforcedAxe` | 13／加固斧 |
| 加固镐 | 44 | V2 | `ItemIcons/Tools/T_ItemIcon_ReinforcedPickaxe` | 15／加固镐 |

## 武器（10 张）

| 名称 | 批次 | 选中版本 | 纹理路径（相对根目录） | 已知对应 |
| --- | --- | --- | --- | --- |
| 青铜矛 | 43 | V1 | `ItemIcons/Weapons/Spears/T_ItemIcon_BronzeSpear` | 90／青铜矛 |
| 金矛 | 43 | V1 | `ItemIcons/Weapons/Spears/T_ItemIcon_GoldSpear` | 91／金矛 |
| 铁矛 | 43 | V1 | `ItemIcons/Weapons/Spears/T_ItemIcon_IronSpear` | 92／铁矛 |
| 银矛 | 43 | V1 | `ItemIcons/Weapons/Spears/T_ItemIcon_SilverSpear` | 93／银矛 |
| 钢矛 | 43 | V1 | `ItemIcons/Weapons/Spears/T_ItemIcon_SteelSpear` | 94／钢矛 |
| 木剑 | 01 | V1 | `ItemIcons/Weapons/Swords/T_ItemIcon_WoodSword` | 16／木剑 |
| 青铜剑 | 42 | V1 | `ItemIcons/Weapons/Swords/T_ItemIcon_BronzeSword` | 95／青铜剑 |
| 金剑 | 42 | V1 | `ItemIcons/Weapons/Swords/T_ItemIcon_GoldSword` | 96／金剑 |
| 银剑 | 42 | V1 | `ItemIcons/Weapons/Swords/T_ItemIcon_SilverSword` | 97／银剑 |
| 钢剑 | 42 | V2 | `ItemIcons/Weapons/Swords/T_ItemIcon_SteelSword` | 98／钢剑 |

## 生产与建造设施（5 张）

| 名称 | 批次 | 选中版本 | 纹理路径（相对根目录） | 已知对应 |
| --- | --- | --- | --- | --- |
| 水井 | 45 | V1 | `BuildIcons/T_BuildIcon_WaterWell` | 99／水井 |
| 普通工作台 | 45 | V1 | `BuildIcons/T_BuildIcon_Workbench` | 12／普通工作台 |
| 铁砧 | 46 | V1 | `BuildIcons/T_BuildIcon_Anvil` | 100／铁砧 |
| 熔炉 | 46 | V1 | `BuildIcons/T_BuildIcon_Furnace` | 101／熔炉 |
| 烹饪锅 | 47 | V2 | `BuildIcons/T_BuildIcon_CookingPot` | 102／烹饪锅 |

## 留在项目外的条目

| 批次 | 条目 | 选稿记录 |
| --- | --- | --- |
| 04 | 冰块 | 暂定 V8 |
| 12 | 葡萄 | 暂定 V3 |
| 14 | 油麦菜、黄瓜 | 待逐项确认 |
| 14 | 油菜花 | 暂定 V2 |
| 16 | 胡萝卜、大蒜、洋葱 | 待逐项确认 |
| 18 | 牛奶、羊奶、甜浆果 | 暂定 V1 |
| 19 | 黑面包、软面包、甜面包 | 待逐项确认 |
| 20 | 火腿、硬面包、蜂蜜 | 待逐项确认 |
| 21 | 鲇鱼、鲑鱼、鲷鱼 | 待逐项确认 |
| 22 | 土豆、草莓、番茄 | 待逐项确认 |
| 23 | 生菜、猪肉 | 待逐项确认 |
| 25 | 鸡胸肉、怪物肉 | 待逐项确认 |
| 25 | 鸡腿 | 暂留 V4 |
| 27 | 牛肉 | 留存 V1 |
| 30 | 烤怪物肉、烤鹿肉 | 返修 V2 待选 |
| 31 | 烤牛肉、烤羊肉 | 待逐项确认 |
| 39 | 鹿皮 | 本批选稿只指定猪皮和牛皮 |
| 48 | 通用掉落袋 | 两款仅供三维造型参考 |

通用掉落袋的两张图仅用于选三维造型。普通掉落或溢出共用一个容器模型。
