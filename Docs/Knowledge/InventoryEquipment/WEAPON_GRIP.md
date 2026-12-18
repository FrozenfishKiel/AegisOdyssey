# 调整武器持握

**文档状态**　2026-12-10，本地开发工程。TestMap 中玩家和敌人共用 UEFN 人偶。可手持装备有铁剑、简易斧和木矛。

## 从实际握柄定位掌位

先在 TestMap 拾取并装备武器，从掌侧和柄尾两个角度看握持位置。以右腕为坐标基准，用可见握柄的横截面，对照掌肉、指腹和拇指围出的空间。沿柄身至少看食指、中指和小指三层。插槽对齐只能证明装备挂到了设定位置。此次修前铁剑最窄处约 3.6 厘米，持剑待机时中指内侧的空隙只有约 0.7 厘米，柄身同时穿过了手掌和四指。[修前人偶手部截面](../../../Saved/PalmAlignment/Geometry/idle-cross-sections.jpg)

| 装备 | 模型与角色挂点 | 掌位怎么调 |
| --- | --- | --- |
| 铁剑 | 正式风格化铁剑的静态网格以 `Grip_R` 对准人偶的 `R_HAND_SWORD`。模型握点位于本地 `(0, 0, 33)` 厘米。 | 在铁剑定义中调整 `Attachment Offset` 决定握在柄的哪一段，再用 `Grip Finger Rotations` 让手指绕过扁柄。应能看到食指、拇指与护手之间的间隙。 |
| 简易斧 | 斧的 Actor 根挂在 `R_HAND_SWORD`，可见木柄有弯度。 | 在斧定义中调整挂接偏移和自己的指形。以手掌高度处实际木柄的截面为准，核对挥砍和采集时是否穿掌。 |
| 木矛 | 可见的 `Weapom_Spear` 从装备起就挂在人偶的 `weapon_r` 骨上。该骨带动第一、二击的原片杆轨和第四击的纵向滑把。 | `Right Grip Wrist Offset` 按右腕局部厘米校准掌位。装备定义的 `Sliding Grip Axis` 指向木矛网格上的 `weapon` 骨，局部 Z 轴沿杆。两招混合时按这条实体轴补回横向偏差，杆仍可在掌中纵向滑动和滚转。 |

## 装备与动画的分工

`BP_Anny` 与关卡敌人使用的可见网格是 `SKM_UEFN_Mannequin`。装备定义的 `Character Mesh Tag` 选择 `EquipmentMesh`，`Character Socket` 选角色插槽或动画骨。`Item Grip Socket` 指向模型握点，留空的装备以 Actor 根节点挂接。单件武器偏移时先改这一件的定义。修改角色网格的共用插槽会连同其他使用者一起移动。[装备挂接实现](../../../Source/AegisOdyssey/Equipment/AOEquipmentInstance.cpp)

装备定义记录握住实物时各指节相对父骨的旋转。人偶的后处理动画先完成原图，再按当前网格的参考指长与装备指形合成最终姿态。装备实际挂在该网格上时才会应用，收起或切换时跟随当前持有物更新。双手武器需要校正主腕时，按原动画的肘向解算上臂和前臂，尽量让副手和道具沿原轨迹运动。[指形与腕位定义](../../../Source/AegisOdyssey/Equipment/AOEquipmentDefinition.h) · [人偶动画求值](../../../Source/AegisOdyssey/Animation/AOEquipmentGripAnimInstance.cpp)

## 试玩与事实来源

从地面拾取，用快捷栏装备。铁剑连按轻击走完六段，斧对可采集的树按住采集，木矛连续轻击，分别在第四击停手和续按。随后切到另一件、切回、收起。逐帧应对照画面中已经挂载的模型和同帧最终蒙皮，检查掌面和拇指是否在柄的两侧、各指是否包住实体、收起后是否恢复空手。木矛另查第四击两手展开、松开与再次接杆。

- [正式装备清单](../../../Saved/PalmAlignment/Geometry/all-equipment.json)和[修前挂接读数](../../../Saved/PalmAlignment/Release/equipment-before.json)给出模型、角色插槽和原装备偏移。
- [铁剑握持近景](../../../Saved/PalmAlignment/Geometry/sword-3.35-0.05-lift3.0.hand.jpg)和[斧握持近景](../../../Saved/PalmAlignment/Geometry/axe-1.5-0.049.hand.jpg)使用项目实际网格与实机骨姿重建，供调整握柄横截面与指腹接触时使用。
- [铁剑与斧的同机位实机对照](../../../Saved/PalmAlignment/SwordAxe/铁剑与斧-掌部同机位修前修后.jpg)覆盖剑六段、斧头采集和切换。按首个已渲染的持械姿势起算，铁剑 1,130 帧、斧 846 帧的掌指与握柄三角面相交数均为零。[逐帧核验与实际结算](../../../Saved/PalmAlignment/SwordAxe/正式实机核验.json)
- 木矛前两击的杆身按作者原片运动。第一击横扫双手握稳，第二击前段握杆，约 0.63 秒开始松开左手。第三、四击各按原有的接杆、宽握和放手时段调整前手。当前连段由第四击续回第一击，完整循环和停手切回均使用同一根道具骨。[与原片同帧对照](../../../Saved/PalmAlignment/Release/木矛双手逐帧对照.jpg) · [第四击前手近景](../../../Saved/PalmAlignment/Spear/spear-front-hand-before-after.jpg) · [正式包与逐帧读数](../../../Saved/PalmAlignment/Release/正式木矛逐帧核验.json)
- 木矛的 `LightAttackEnd` 位于实际网格的尖端，沿本地 Z 轴为 121.401 厘米。轻、重击在角色和装备更新后采样。逐帧比较时用同一帧的可见矛和扫掠端点；放在新轨、旧轨和打断后重开首击位置的目标分别核对血量。[实物顶点](../../../Saved/PalmAlignment/SpearHits/confirmed_spear_extrema.json) · [正式战斗核验](../../../Saved/PalmAlignment/SpearHits/正式战斗验收.json)
