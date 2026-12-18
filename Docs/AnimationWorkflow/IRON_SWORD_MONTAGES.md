# 铁剑攻击蒙太奇与通知分轨

**文档状态**　2026-12-10，本地开发版。第四击完整使用卡赞单招 #015，首剑在蒙太奇中以原速的 1.60 倍播放。第三击已修正出刺中的折返，第五击起手承接第四击。

## 当前试玩与调整

在 TestMap 对准地面铁剑按 E 拾取，用对应快捷栏数字键装备。左键起手，再点五次依次接到第六段。第四次输入会连续斩两剑。中途停按能看到单招收势，第六段在连段窗内再点可接回第一段。

下表按 **120 帧/秒** 记录。第三列给出所用动作的起点。第四击从独立单招的第 0 帧开始，其余段列出原六连的剪辑起点。第五击的开头在同一时间轴上接入自己的抬手。各通知均从本段第 0 帧起算，第四击第二剑的判定在开始后 0.692–0.783 秒。[当前第四击分段、通知与标签](../../Saved/IronSwordFourthTempo60/Release/disk.json) · [第五击蒙太奇回读](../../Saved/IronSwordSourceRepair/Fifth/Montage/cold-read.json) · [其余段通知与标签](../../Saved/IronSwordTailFix/montages-verified.json)

| 输入 | 正式蒙太奇 | 源片起始帧 | 出手判定 | 连段开放 | 预输入回放帧 | 后摇 |
| --- | --- | ---: | --- | --- | ---: | --- |
| 1 · 进步斜斩 | [AM_SwordAttack_01](../../Content/Games/Animations/Characters/Combat/Sword/AM_SwordAttack_01.uasset) | 0 | 47–61 | 77–98 | 80 | 94–224 |
| 2 · 换向回斩 | [Combo02_02_Sword_Montage](../../Content/Games/Animations/Characters/Combat/Sword/02/Combo02_02_Sword_Montage.uasset) | 80 | 29–43 | 65–86 | 68 | 82–240 |
| 3 · 踏步直刺 | [Combo02_03_Sword_Montage](../../Content/Games/Animations/Characters/Combat/Sword/02/Combo02_03_Sword_Montage.uasset) | 148 | 32–52 | 63–84 | 66 | 80–252 |
| 4 · 进步双斩 | [Combo02_04_Sword_Montage](../../Content/Games/Animations/Characters/Combat/Sword/02/Combo02_04_Sword_Montage.uasset) | #015 单招 0 | 41.875–50.625、83–94 | 111–132 | 114 | 128–315 |
| 5 · 高位斜斩 | [Combo01_04_Sword_Montage](../../Content/Games/Animations/Characters/Combat/Sword/02/Combo01_04_Sword_Montage.uasset) | 329 | 28–44 | 61–82 | 64 | 78–234 |
| 6 · 低身扫斩 | [Combo01_05_Sword_Montage](../../Content/Games/Animations/Characters/Combat/Sword/02/Combo01_05_Sword_Montage.uasset) | 393 | 37–55 | 252–273 | 255 | 269–279 |

六段均使用 DefaultSlot。第四击在同一序列上分两段播放，首段为 1.60 倍速，第二段为原速。其余五击沿用各自的原速序列。六条轨道分别控制前摇、出手判定、连段、预输入、后摇、剑轨迹。提前输入会在表列回放帧送给状态树，连段放行比它早三帧。第四段两次剑击各有独立的判定和拖尾。调手感时，命中偏早或偏晚先看出手轨，剑光起止看剑轨迹，续按时机看连段和预输入。每次调接点后，都应分别试提前点、窗口里点、完全停手。

### 第四击首剑 1.60 倍速（2026-12-10，当前试玩版）

在 TestMap 装备铁剑并连续轻击四下。原动作 F0–88 以 1.60 倍速播放，第一剑的判定从上一版的 0.508 秒提前到 0.349 秒。蒙太奇到达 F55 时接回原动作 F88，第二剑和收势按 1.00 倍速播放。整招时长为 2.625 秒，比 1.10 倍版短 0.208 秒。[播放分段、通知与根位移](../../Saved/IronSwordFourthTempo60/Animation/cold-read.json)

主工程 TestMap 实测两剑分别造成 38.5 点伤害。第四击中提前按（0.833 秒）和窗口末尾按（1.100 秒）都接出了第五击。停手收势后再按，从第一击重新起手。第二剑和收势按源帧对齐上一版，248 个采样中剑尖位置最大差异为 0.0017 厘米。[同起手实机视频](../../Saved/IronSwordFourthTempo60/Game/第四击首剑1.10倍与1.60倍-同起手实机对照.mp4) · [正式工程验证记录](../../Saved/IronSwordFourthTempo60/Game/formal-verification.json)

本次修改第四击蒙太奇。若要恢复 1.10 倍速，关闭占用此包的编辑器，按清单核对并还原修前蒙太奇。[修前蒙太奇](../../Saved/IronSwordFourthTempo60/Before/Combo02_04_Sword_Montage.uasset) · [正式包清单](../../Saved/IronSwordFourthTempo60/Release/installed.json)

### 上一版第四击首剑 1.10 倍速（2026-12-10）

装备铁剑，连续点四下后停手。第四击从起手到第一剑剑光消退后的源 F88 以 1.10 倍速播放，蒙太奇走到 F80 时接回同一动作的 F88，此后为 1.00 倍速。第一剑的判定从开始后 0.558 秒提前至 0.508 秒，第二剑、举剑和收势整段提前 8 帧。动作序列仍是完整的 2.90 秒，蒙太奇播放时长为 2.833 秒。变速前后的总根位移均为 240.29 厘米。[同一机位原速对照](../../Saved/IronSwordFourthTempo/Game/第四击首剑提速-同机位实机对照.mp4) · [源动作、双段时钟与根位移](../../Saved/IronSwordFourthTempo/Animation/cold-read.json)

三局主工程 TestMap 分别验证第四击停手再起、提前按接五、窗尾按接五。相同资产在定靶局的两剑各扣 38.5 点生命。按同一源帧对齐第二剑和收势的 248 个实机采样，可见剑尖最大位置差约 0.002 厘米。[主工程三局验证](../../Saved/IronSwordFourthTempo/Game/formal-verification.json) · [双命中和接战记录](../../Saved/IronSwordFourthTempo/Game/candidate-verification.json)

正式改动只有第四击蒙太奇。若要恢复全段原速，关闭占用该包的编辑器，用修前副本和清单核对后还原到正式位置。[修前蒙太奇](../../Saved/IronSwordFourthTempo/Before/Combo02_04_Sword_Montage.uasset) · [正式资产清单](../../Saved/IronSwordFourthTempo/Release/installed.json)

### 上一版第三击出刺和第四击完整原速（2026-12-10）

玩家指出第四下持剑手的位置错了，要求「跟原片走，第四击完整原速」，并指出第三击刺出时抖动。旧六连在第四击扬剑时已经混入第五招，还另外偏移了右腕。上一轮局部修腕只改善了手腕折角，玩家指出的整条手臂位置仍然不对。现直接用本地单招 #015（Def_AnkleBreaker）适配人偶骨架后的完整 2.90 秒，从原始 F0 播至 F87（工程采样 F0–348）。保留原招的躯干、双手、双腿和根运动。两次剑光分别在 F64–83 和 F113–129。第五击自身接管抬手，进入后混合 15 帧，到 F28 首次命中前已满权。[第四击原单招与项目人偶同速对照](../../Saved/IronSwordSourceRepair/FourthFull/OriginalRate/第四击原速-项目铁剑与卡赞原单招.mp4) · [第四击全段及停手实机](../../Saved/IronSwordSourceRepair/Game/第四击-完整实机与停手-candidate-stop4.mp4)

第三击的问题集中在刺出的九帧。只调整 F35–43 的持剑臂和随手的辅助骨，让剑尖沿原来的出刺方向通过。角色空间实测 F40、42、44 的可见剑尖高度由 102.0、70.7、91.2 厘米变为 100.8、93.8、91.2 厘米。按 960 Hz 核对，出刺时剑尖向上折返的总量由 23.90 厘米降至 1.13 厘米，同段仍向前推进约 127.8 厘米。定靶实测第三击命中一次，第四击命中两次，第五击命中一次。[第三击同机位实机慢放](../../Saved/IronSwordSourceRepair/Game/第三击出刺-同机位实机对照.mp4) · [剑尖轨迹和输入](../../Saved/IronSwordSourceRepair/Game/candidate-thrust-review.json) · [第三击帧间回读](../../Saved/IronSwordSourceRepair/Third/verified.json) · [战斗实测](../../Saved/IronSwordSourceRepair/Game/candidate-verification.json)

试玩时先站定轻击四下，停手看第四击落回待机；另起一局提前按或在连段窗末尾按第五下。第四击进入满权后，实机人物的头和右腕相对骨盆的位置与单招数据最大差为 0.006 厘米。接点仍有两处滑步，第三接第四时右前脚掌沿地面移动约 68–69 厘米，第四接第五时约 41–44 厘米。第四击的第二剑在 F121–122 切入地形，实物剑尖在 F122 低于地面 32.9 厘米。原骨轨配示意剑按人偶比例换算后同帧约为 10.7 厘米。玩家选择保留原速整招，此处记录的是两种模型在相同剑路上的差别。[接战、停手及两处接点](../../Saved/IronSwordSourceRepair/Game/candidate-verification.json) · [第三接第四实机脚步](../../Saved/IronSwordSourceRepair/Game/第三接第四-实机脚步-candidate.mp4) · [地面与实际剑尖核对](../../Saved/IronSwordSourceRepair/Game/source-vs-real-sword-ground.json)

主工程新开三局 TestMap，分别验证了第三击停手后重新起手，以及提前、窗尾从第四击接第五击。两局实际交接分别在第四击 F147 和 F165。五个正式包在验证前后均与安装清单一致。[主工程三局复验](../../Saved/IronSwordSourceRepair/Game/formal-verification.json) · [主工程第三击剑尖回读](../../Saved/IronSwordSourceRepair/Game/formal-thrust-review.json)

正式改动为第三至第五击的三个序列和第四、第五击的两个蒙太奇。要恢复上一个本地版本，退出占用这五个包的编辑器，按清单核对 Before 下的五份修前文件，放回各自正式路径。旧的局部修腕试验 F4805B84 已结束，仅作误判复盘。[正式包与恢复清单](../../Saved/IronSwordSourceRepair/Release/plan.json) · [修腕试验的同帧记录](../../Saved/IronSwordPauseReview/Game/第四击举剑实机对照.json)

### 上一轮第四击放低剑时的末段微调（2026-12-09）

站定只打四下，从第二剑结束看到右手落在腿旁。上一版在这半秒里，右手一路下落，剑尖却先转向镜头，再快速甩回身前。此次以该版为基准，只在 F245–302 收小持剑臂的水平折返。沿用肩、肘、腕原有的上下起落与相互关系，两端接回上一版的姿势。支撑脚、前面两剑和续接第五下的时机保留。[TestMap 同机位原速及半速对照，左侧调整前、右侧调整后](../../Saved/IronSwordLastFrames/Visual/铁剑第四击-末段微调对照.mp4)

在同一人偶、同一把铁剑上按相同的提前输入分别打到第四下。F240–299 剑尖两端的净位移均约为 71 厘米，实际弧长由 186 厘米减至 151 厘米。完全回到待机仍在 F355。复开 UE 核对过正式第四击、三四五段接点与蒙太奇通知。若要只撤回这次微调，关闭占用第四击的编辑器，按清单恢复第四击序列。[逐帧实机及正式回读](../../Saved/IronSwordLastFrames/Release/正式微调核对.json) · [恢复清单](../../Saved/IronSwordLastFrames/Release/plan.json)

### 上一轮第四击停手与按方向起跑（2026-12-09）

用户指出「他就是最后会这样抽一下」，并确认一起修持剑起跑。在 TestMap 拾取并装备铁剑，连续轻击四下即可复查。第一局松开所有输入，看到右手放低、剑进入待机。第二局在第四下第二剑挥过后按住前进，观察起步时剑是否又从身后翻到头顶。[同机位移动取消对照，左修前、右正式](../../Saved/IronSwordFourthStop/Game/第四击按住前进-修前与正式并排.mp4)

第四击两次出手和第四接五沿用到 F115。从 F116 起，胸、肩和双臂接回所选单招 #015 的末段。F200–253 的压缩骨轨与已适配人偶的单招对照，上身骨骼最大位置差为 0.74 厘米、最大转角差为 0.13°。从 F253 到 F312，随原剑下落逐渐接到人偶持剑待机，保留正式连招原有的根位移、骨盆和脚步。原单招最终剑尖偏向持剑侧，游戏里则是右手在腿旁、剑身斜向身前。[修前与正式站定实机](../../Saved/IronSwordFourthStop/Visual/第四下停手-最后一下抽动修前修后.mp4) · [正式实机与原单招](../../Saved/IronSwordFourthStop/Visual/第四击-正式停手与原单招.mp4)。F0–115 的原始键与修前相同，正式包复开后，第三接四和第四接五的骨骼位置差均在 0.01 厘米以内。[正式骨轨及两侧接点](../../Saved/IronSwordStopActual/Release/installed-verified.json) · [单招与人偶骨轨对照](../../Saved/IronSwordFourthStop/Animation/compressed-check.json)

ABP_SandboxCharacter 原先在全身攻击之后叠持剑握姿，攻击淡出时先露出空手前臂，随后又叠回持剑手。现在先在当前移动姿势上合成原有的持剑前臂和右手，再由全身攻击覆盖。松手回待机和按住方向起步都随同一个攻击权重过渡。旧装备层只保留长矛、斧和原来的默认分支。普通持剑起跑继续使用实际运动搜索选到的左右脚动作。[正式蓝图连线回读](../../Saved/IronSwordStopActual/RunStart/verified-wiring.json)

每个用例从冷启动的正式游戏重测。站定时，F312→355 的剑尖净位移从 131.49 厘米降至 6.88 厘米，F355→410 从 48.55 厘米降至 6.78 厘米。按住前进时，第四击在 F130 取消，F172 攻击完全淡出。此时修前剑尖高过头顶 91.60 厘米，修后低于头顶 109.44 厘米。普通持剑前进、侧移、后退和反向起步的根轨与修前一致。[三版逐帧实机对照](../../Saved/IronSwordStopActual/Release/站定和起跑三版实测.json)

TestMap 还实测了第四击停手后重新起手、提前按与窗口尾端接第五击。第四下双斩使同一靶的生命依次由 400 降至 361.5、323。收起铁剑后点按、重装再起、跑动中打出第一击，以及空手、铁剑、长矛和斧的移动均分局验证。默认敌人从巡逻自行接战；另局提供未激活的铁剑后，敌人自行装备并打出首击。连续六击用例通过玩家角色的轻击输入入口送入；本次离屏运行没有送达物理鼠标点击。[最终实机验收](../../Saved/IronSwordFourthStop/Game/持剑起跑与第四击最终实机验收.json)

本轮正式改动为第四击序列与玩家动画蓝图。若要回到本轮开始时的版本，关闭占用这两个包的编辑器，按两份清单核对哈希并恢复各自的备份，再重开 TestMap。蒙太奇的通知、时长和武器模型均沿用既有配置。[第四击恢复清单](../../Saved/IronSwordStopActual/Release/plan.json) · [蓝图恢复清单](../../Saved/IronSwordStopActual/RunStart/plan.json)

### 上一轮第四击举剑、落剑和持械待机（2026-12-09）

第四下停手后，先看第二剑扬起时两肘怎样展开，再看剑放低后肘和手腕是否仍连着。旧版右肘绕到头侧时，手已经向内扣。现在 F145 的实机前臂与手背折角由 52.3° 减至 11.7°，落剑 F270 由 32.3° 减至 9.6°。左臂随身体展开，剑仍从原来的低位收回。F0–115 含两次出手，沿用原始骨骼键。第三接四、第四接五用正式 UE 骨轨对齐，最大接点位差均小于 0.01 厘米。较早的接点 F114–120 左腕仍明显向内折，F130 约 91°，F145 约 21°。[举剑实机对照](../../Saved/IronSwordFourthArmEnd/Visual/第四击举剑-实机双臂对照.mp4) · [落剑至待机实机对照](../../Saved/IronSwordFourthArmEnd/Visual/第四击落剑回待机-实机双臂对照.mp4) · [正式骨轨](../../Saved/IronSwordFourthArmEnd/Release/checked.json) · [实机双臂逐帧读数](../../Saved/IronSwordFourthArmEnd/Game/release-arm-motion.json)

人偶空站持剑时也能复现修前的肘腕断缝。`CHT_CombatPoseSearch` 的剑和斧两行曾选中骑士骨架的 `SwordShield_Idle_Seq`，把右上臂和前臂拉长至 30.34、26.98 厘米。两行现共同使用人偶的 `AS_OneHandedWeapon_Idle`。重新拾取铁剑、斧头各测一局，运行时两段骨长稳定在 26.65、22.35 厘米。第四击停手后约 2.96 秒攻击权重归零，继续观察到 3.75 秒，肘腕连接、手掌握柄都能在近景辨认。[修前实机骨长](../../Saved/IronSwordFourthArmEnd/Game/baseline-idle-check.json) · [待机掌肘近景](../../Saved/IronSwordFourthArmEnd/Visual/第四击停手后持剑待机-掌肘近景.jpg) · [持斧近景](../../Saved/IronSwordFourthArmEnd/Game/release-axe-idle/holding-palm.png)

TestMap 分局实测，第四下停手能收完再从第一下起手，第四击 0.842 秒提前按和 1.100 秒窗口末尾按均进入第五击。第四下的两剑各扣 38.5 点生命。骑士资源移出后，另起进程复测了停四重起和默认敌人从巡逻到接战。[输入、两次命中和回待机记录](../../Saved/IronSwordFourthArmEnd/Game/release-verification.json)

按用户要求，骑士目录的 122 个包及 7 个关联的旧待机、试验与重定向包移到工程外。冷启动扫描工程与游戏插件的 6343 个资产包，指向这 129 包的登记依赖为零。仅撤回第四击手臂修正，可关闭占用该资产的编辑器，恢复[修前第四击](../../Saved/IronSwordFourthArmEnd/Before/AS_IronSword_Light_04.uasset)。若要连同旧待机一起恢复，先将[迁出清单](../../../AegisOdyssey_ArchivedAssets/2026-12-09_GKnight/moved.json)的文件从归档的 `Moved` 目录按相对路径放回，再从归档 `Content` 恢复旧选表和通用重定向蓝图，移出新待机并重开 TestMap 核对装备。归档还保留了变更前的文件校验值。[冷启动验证](../../Saved/IronSwordFourthArmEnd/Release/retirement-verified.json) · [修前校验清单](../../../AegisOdyssey_ArchivedAssets/2026-12-09_GKnight/before.json)

### 上一轮第四击双斩与停手（2026-12-09）

第四击第二剑从头侧扫到膝前，身体还在下沉，剑已向后上方扬起。原单招 `#015 Def_AnkleBreaker` 的第 30、31 帧都在地面以上，弧底在两帧之间。单招只带武器挂骨，预览使用长 89 厘米的示意剑。按源骨架的父子关系插值后，这把示意剑最低到预览地面下约 15.0 厘米，约 0.015 秒后已走完整个切地段。这里能对照的是所选动作的挥向、相位和示意尖端，不掌握源游戏所装备钢剑的尺寸。[原单招与选定连续版的录像对照](../../Saved/IronSwordFourthReview/Visual/第二剑-原单招与连续版同相位.mp4)

项目铁剑从模型握点到尖端长 108.42 厘米，原来的第二剑还把握点放低了约 6 厘米。沿用同一刃向会让它扎得更深。此次只在第四击 F85–98 调整持剑臂和对应手部 IK，让长剑在同一拍浅切后扬起。按 UE 正式包每秒 960 次采样，修前弧底在 F90.375，低于地面 34.7 厘米；修后和参考都在 F90.25，分别低于地面 14.8、15.0 厘米。两次出手的速度峰仍在各自原帧。长剑相对修前在两个水平方向的覆盖跨度分别多约 4、12 厘米。[正式铁剑与原单招同一时刻的双视角回放](../../Saved/IronSwordFourthReview/Visual/第四击-正式铁剑与原骨轨准确同相位.mp4) · [正式包与两份参考的子帧回读](../../Saved/IronSwordFourthReview/Release/Readback/arc-960.json) · [剑路及蒙皮核对](../../Saved/IronSwordFourthReview/Animation/Arc/verified.json)

剑柄走得平稳时，肘仍可能翻到肩腕连线的另一侧。修前右肘在 F104→105 和停手 F146→147 分别单帧移动约 26、31 厘米，左前臂也有突转。现在过了第二次出手，双肘连续转向，持剑手沿原有收势回落。这两帧正式骨轨的右肘位移约为 2.6、1.5 厘米。第三接四、第四接五按根位移对齐，88 骨最大接点位差均小于 0.01 厘米。原始局部键中，髋、脊柱和脚步保持原样。[修改帧和骨轨](../../Saved/IronSwordFourthReview/Release/raw-keys.json) · [正式骨架回读](../../Saved/IronSwordFourthReview/Release/Readback/checked.json)

以最终包重开 TestMap，第四下停手并等到约 2.96 秒，角色完全回到待机，再点一次从首击开始。另起两局，分别在第四击 0.842 秒预输入、1.067 秒晚按，均进入第五击。静止靶在第四击 0.358 秒和 0.750 秒各扣 38.5 点生命，由 400 降至 361.5，再降至 323。各局的初始装备、输入与实际播放段位均已回读。[TestMap 修前修后同帧录像](../../Saved/IronSwordFourthReview/Game/final-stop4/第四击-实机同帧对照.mp4) · [最终输入、骨姿和两次扣血](../../Saved/IronSwordFourthReview/Game/final-stop4/game-verification.json)

再调第四击时，从第三刺实际送入第四下。用双视角看两次出手的肩、肘、腕、剑和支撑脚，从出手前看到停手回待机，再晚按一次试接第五。持剑手平稳而肘仍急转时，看肘部蒙皮的相邻帧；剑尖贴近地面时，用实际剑模型和关卡地面核对最低点及它两侧的子帧。需要仅撤回本次第四击修改时，关闭正在使用该包的编辑器，把[修前序列](../../Saved/IronSwordFourthReview/Before/AS_IronSword_Light_04.uasset)放回 `Content/Games/Animations/Characters/Combat/Sword/Light` 原位置，再打开 TestMap 试玩。

### 上一轮六段停手收剑的修正

用户在 TestMap 里只点一下，发现每招收尾都抽动。修前，前五段过了续招接点仍取下一招的准备姿势，再混回当前招。首击右腕一度偏离原单招约 51 厘米，双斩后剑刃一度偏离约 169°。六个动画序列的最后两帧都没有共同跳变。六段共有的另一处问题出现在游戏回待机时，旧蒙太奇用约 0.10 秒切换到项目持剑待机，60 帧/秒下剑尖最高一帧走近 30 厘米。[修前逐帧数据](../../Saved/IronSwordTailFix/Animation/baseline.json) · [修前六段停按实机骨姿、正式序列与原单招](../../Saved/IronSwordTailFix/Comparison/before-six-stops.mp4)

首击和回斩从原单招取收剑。第三至五段的连招切点与单招同帧姿势不同，停手时从玩家眼前的姿势接回该招自己的收势。第三刺 F67–79 和双斩 F116–128 增加了约 0.11 秒的右臂减速过渡，让腕和剑能沿上一帧的方向收住，再接回单招原轨。这 13 帧减速只涉及右臂、右手和手部 IK，未改变此前已核对的腿脚支撑和根位移；两招各自出手至分叉的所有骨骼键也已逐键复核。第四段分叉时，两份源素材本就相差约 39° 的刃向。[切点与前后帧核对](../../Saved/IronSwordTailFix/Junction/report.json)第六段沿用原来的完整末招。按键连到下一段之前，原有出手重音、根位移和接点姿势是制作基准。[分段与原收势来源](../../Saved/IronSwordSource/layout.json)

六段蒙太奇现在用 0.35 秒平滑回到游戏持剑待机。前五段在距结尾 0.10 秒开始这个过渡，第六段在距结尾 0.025 秒开始，保留 F273 前的回首击窗口。交叉播放两招时，进场和出场都用 Cubic 曲线。只改出场曲线曾让连按交接短暂露出待机姿势。复查时，每个段位都要各试一次停手和一次续按，并看过完全回到待机后的几帧。[参数与通知回读](../../Saved/IronSwordTailFix/montages-verified.json)

最终版在 TestMap 逐段停按，持续记录到角色完全回到待机后 0.4 秒。同一把铁剑按 60 帧/秒实测，六次回待机时剑尖的单帧最大位移，修前为 26.77–29.64 厘米，修后为 10.10–10.34 厘米。第三刺切点过后，剑尖每帧移动 6.62、3.43、1.22、0.92 厘米，随后右腕在不足 1 厘米的移动中换向。双斩原先近 96 厘米的单帧回甩已消失。提前续按与窗口内续按都能打完六段，提前续按的五个接点没有混入待机。第六段局部 2.267 秒再按可回首击，第四段仍分别结算两次命中。默认关卡巡逻接战、敌人自主装备并播放剑首击另以新进程复测。[首击停手实机录像](../../Saved/IronSwordTailFix/Playtest/首击停手-实机对照.mp4) · [六段停手与原单招对照](../../Saved/IronSwordTailFix/Comparison/IronSwordSix-Stops-After-Before-Source.mp4) · [实机逐段与七窗结算](../../Saved/IronSwordTailFix/verified.json) · [第三、四段接点](../../Saved/IronSwordTailFix/Playtest/final-join3-4.json)

### 动作基准与骨架适配

用户指出上一版实机与选片不同，要求“直接用我们之前看到动作”，并确认项目可以使用源动画。本版以当时那份 5.60 秒的连续 GLB 为基准。连按取的是同一条 673 姿势时间轴，前五段分别在源 F80、148、214、329、393 交接。停在其中任意一段，会从当前姿势平滑接回该招在源库里的收势。末段保留源片到 F672 的完整结尾。[选定的连续 GLB](../../Saved/KhazanSingleSword/ContinuousStudy/SingleSwordSix.glb) · [原速预览](../../Saved/KhazanSingleSword/ContinuousStudy/SingleSwordSix.mp4) · [源帧与收势来源](../../Saved/IronSwordSource/layout.json)

逐帧回看正式序列，第三刺伸到位后腕开始回带，双斩第二剑上扬后直接接高斩。按髋部相对剑尖速度测量，七个重音仍是源 F57、115、188、254、303、363、441。用正式铁剑和项目挂点核对，剑刃方向最大相差 0.044° 以内，五个接点按根位移对齐后全骨最大位置差小于 0.008 厘米。[双视角原速对照](../../Saved/IronSwordSource/Comparison/IronSwordSix-UE-vs-selected.mp4) · [逐帧复核数据](../../Saved/IronSwordSource/Comparison/comparison.json)

项目角色的根位移按两副骨架的腿长比例 0.8582 换算。项目上臂和前臂比源角色短，抬剑时肘角可见差异。第六段伸展到最远时，握柄相对骨盆比按比例换算的源姿偏了 14.43 厘米。按项目骨长、该帧肩位和刃向计算，可达范围的最小差为 14.32 厘米。[各段握点误差](../../Saved/IronSwordSource/metrics-native.json) · [伸展范围核对](../../Saved/IronSwordSource/reach-limits.json)

### 首次接入的实机记录

在 TestMap 通过拾取和库存接口装备关卡铁剑，沿鼠标左键绑定的角色轻击入口逐次送入按下事件。60 帧/秒提前续按时，第三刺到双斩第一剑的速度峰间隔为 0.550 秒，双斩第二剑到高斩为 0.500 秒，与源片相同。七次峰相对源片的最大时间差是 0.0125 秒。30 帧/秒另起一局，等连段窗口打开后再按也能打完六段。起手从游戏待机混入，最后收剑时混回待机，这两个过渡的姿势受游戏动画系统影响。[TestMap 原速实机录像](../../Saved/IronSwordSource/Playtest/铁剑六连-TestMap.mp4) · [实机与原片同相位比较](../../Saved/IronSwordSource/Playtest/full_game/source-motion.json)

13 局玩家验证覆盖六段续按、各段停按后重启、第三击前进被墙挡住、判定中卸剑再装备，以及第六段接回第一段。七次出剑逐窗把静止靶放在实测剑路上，六段扣血次数依次为 1、1、1、2、1、1。把靶放远则七窗均无伤害。首击剑尖接触边界内外各 4 厘米分别有一次、零次扣血。另一次保留敌人防御决策时，第五击触发完美闪避，该剑不扣血。[输入、出招与逐窗扣血记录](../../Saved/IronSwordSource/Playtest/verified.json)

另开两局验证敌人。默认关卡库存为空，敌人从巡逻自行选中接近的玩家。给未激活快捷栏放入关卡铁剑的那局，敌人起初空手，受玩家接近后自行选敌并装备，在约 133 厘米处播放正式首击。该局记录的是自主出招，命中结算见前述玩家靶测。[默认关卡](../../Saved/IronSwordSource/Playtest/ai-default.json) · [敌人自主装备与出剑](../../Saved/IronSwordSource/Playtest/ai-inactive-slot.json)

### 版本恢复

要恢复本次停手修正前的版本，请关闭占用铁剑包的编辑器，根据本轮备份的相对路径放回六个正式蒙太奇、六个序列与当时的说明，重开工程复查。[修正前的正式资产](../../Saved/IronSwordTailFix/Before/Content) · [本轮恢复清单](../../Saved/IronSwordTailFix/Before/assets.json)

要回到更早独立制作的六连，先关闭打开这些资产的编辑器，按相对路径放回本轮备份中的六个动画序列、六个蒙太奇及当时的说明，再重开工程检查六槽。更早的原始剑攻击与 37 条通知在文末另有备份。[上一版资产](../../Saved/IronSwordSource/Before/Content) · [上一版说明](../../Saved/IronSwordSource/Before/Docs/AnimationWorkflow/IRON_SWORD_MONTAGES.md) · [备份校验值](../../Saved/IronSwordSource/Before/hashes.json)

## 替换前的输入与蒙太奇

铁剑定义 `BP_IronSwordDefinition` 配置了 `DA_SwordAnimState`，其中的状态树是 `ST_SwordCombat`。根状态响应轻击和格挡。六次轻击依次进入 `Combat-1` 到 `Combat-6`，每个任务各播一份蒙太奇。六段均从 0 秒按 1 倍速播放，未指定起始 Section。替换前另有一个名为 `AM_SowrdHeavyAttack` 的旧文件，铁剑状态树没有重击入口。

| 轻击 | 状态树实际播放的蒙太奇 | 旧动画序列 | 全长（秒） |
| --- | --- | --- | ---: |
| 1 | `AM_SwordAttack_01` | `Attack_01_Seq` | 1.667 |
| 2 | `02/Combo02_02_Sword_Montage` | `Combo02_02_Sword` | 1.667 |
| 3 | `02/Combo02_03_Sword_Montage` | `Combo02_03_Sword` | 1.733 |
| 4 | `02/Combo02_04_Sword_Montage` | `Combo02_04_Sword` | 1.733 |
| 5 | `02/Combo01_04_Sword_Montage` | `Combo01_04_Sword` | 2.200 |
| 6 | `02/Combo01_05_Sword_Montage` | `Combo01_05_Sword` | 2.100 |

资产目录为 `/Game/Games/Animations/Characters/Combat/Sword`。例如，改第二击要打开 `02/Combo02_02_Sword_Montage`。同目录原有的 `AM_SwordAttack_02` 属于旧备用动作。

## 旧配置的通知与分轨理由

一次出剑同时有几个独立的时刻。剑锋接触目标时要能命中，剑已经带开时才适合接下一击，玩家提前按下的键要在允许续击时生效，脚步收稳后还要能用移动取消。把它们分开，调命中时可以看清连段是否过早截掉挥剑，调输入时可以保留已对齐的伤害窗口。轨道行号组织编辑器画面，运行时由通知类、标签、起止时间和状态树条件决定行为。

| 编辑职责 | 旧通知实例 | 起止边界与实际用途 |
| --- | --- | --- |
| 前摇 | `NS_CombatPreparation` | 开始时给角色加 `State.Combat.Preparation`，结束时移除。敌人决策可据此读到对手正在准备出手，HUD 也能观察到这一阶段。旧首击的前摇覆盖了部分有效剑路，因此要分别检查这两条轨。 |
| 出手／伤害 | `NS_CombatTriggerWindow` | 继承 `AOAttackEffectWindow`，给出 `State.Combat.TriggerWindow` 并把这次开关窗转给攻击任务。任务沿装备的 `LightAttackStart`、`LightAttackEnd` 扫掠剑身。同一窗有独立的采样和命中记录。双斩需要两个通知实例，各包住一剑的有效轨迹。 |
| 连段放行 | `NS_CombatWindow` | 进入时添加 `State.Combat.CombatWindow`，退出时移除。状态树收到有效轻击事件，会在这个窗口转到下一段，第六段转回第一段。实例还配置 `State.Combat.Combating`，当前通知开关只直接写前一个标签，轻击能力结束时另行收回相关战斗标签。 |
| 预输入回放 | `NS_InputBufferWindow` | 当前轻击映射仅在按下起始时触发，由 `AOHeroComponent` 写入角色输入缓存。铁剑轻击松键不重写这份缓存。时间轴走到本通知**起点**时，回放缓存中仍保留的一次输入，按输入类型发送给状态树。通知终点没有再次回放的逻辑。调整提前按键的手感要关注这个起点与连段放行的先后；缓存有效期由组件管理。 |
| 后摇／恢复 | `NS_CombatRecovery` | 添加和移除 `State.Combat.Recovery`。轻击能力把它配为移动取消条件。此时再按轻击，树可重开首击；若连段放行仍开着，则优先续击。停按时，当前任务正常结束后回根状态。 |
| 剑迹表现 | `AOAttackTrailWindow` | 开始和结束分别向当前装备效果配置派发 `CombatWindowBegin` 和 `CombatWindowEnd`。拖尾可以从剑锋加速前开始，扫出后渐收；调拖尾长度时要独立保留命中窗口。 |

预输入的两种失败方向不同。回放太早时，树收到事件，但下一段的条件还没满足。回放太晚时，舞完再按才有反应，或之前的输入已经过期。现有缓存回放后也不会立即清空，调快节奏后要单独试“一次短按后完全松手”，避免把起手输入当成续击。连段和后摇重叠时，树明确给续段高优先级，给重开首段中优先级。

## 旧六段的实际通知时间

单元格中的数字表示编辑器轨道名，后面是本段时间轴上的开始和结束秒数，四舍五入到毫秒。取保存的时间轴位置，0 秒处的引擎触发微调没有计入。六个蒙太奇共 37 个状态通知，均为 Queued。按职责横向观察可看出，旧段间的轨号并不统一。

| 段 | 前摇 | 出手／伤害 | 连段放行 | 预输入回放 | 后摇／恢复 | 剑迹 |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | 4 · 0–0.655 | 5 · 0.455–0.569 | 2 · 0.659–1.136 | 3 · 0.679–1.635 | 1 · 0.733–1.667 | 6 · 0.260–0.913 |
| 2 | 1 · 0–0.399 | 2 · 0.412–0.627 | 4 · 0.633–1.169 | 3 · 0.616–1.414 | 5 · 1.019–1.667 | 6 · 0–1.124 |
| 3 | 1 · 0–0.508 | 2 · 0.498–0.884 | 4 · 0.860–1.438 | 3 · 0.677–1.509 | 5 · 0.893–1.733 | 6 · 0–1.056 |
| 4 | 1 · 0–0.215 | 2 · 0.209–0.455 | 3 · 0.459–0.984 | 4 · 0.353–1.027 | 5 · 0.864–1.733 | 6 · 0–0.927 |
| 5 | 1 · 0–0.511 | 2 · 0.511–0.875 | 4 · 0.851–1.337 | 3 · 0.756–1.203 | 5 · 1.321–2.200 | 6 · 0–1.308 |
| 6 | 1 · 0–0.344 | 2 · 0.349–0.519、0.519–0.773 | 4 · 0.792–1.299 | 3 · 0.610–1.382 | 5 · 1.089–2.100 | 6 · 0–1.075 |

旧第六段有两个出手通知，两者在约 0.519 秒交接。新版选定把双斩放在第四段，窗口应随两次新剑路重新定位。旧第二至六段的预输入起点都早于连段放行。旧表如实保留这个差异，以便解释旧手感。

## 旧动作清点与共享边界

替换前，剑攻击目录有 **29 个资产**，其中 14 个蒙太奇、15 个序列。六个正式蒙太奇的路径是状态树入口。与它们配对的六个旧序列只被各自蒙太奇引用。其余 17 个备用资产在已保存的工程包中无外部使用者，下面列出配对，便于复原。

| 备用蒙太奇 | 旧序列 |
| --- | --- |
| `AM_SwordAttack_02`、`03`、`04`、`05` | 顺序为 `Attack_02_Seq`、`Attack_04_Seq`、`Attack_03_Seq`、`Attack_05_Seq` |
| `AM_SwordAttack_06` | `Combo_Attack_04_04_Seq` |
| `AM_SowrdHeavyAttack`（原拼写） | `Combo_Attack_01_02_Seq`。全长 1.75 秒，唯一轨道为空，无通知、无引用。 |
| `02/Combo02_01_Sword_Montage`、`02/Combo02_05_Sword_Montage` | 分别是同目录的 `Combo02_01_Sword`、`Combo02_05_Sword` |
| 无蒙太奇引用 | `Combo_Attack_02_02_Seq` |

| 其他动作 | 实际使用者 |
| --- | --- |
| 装备动作 `Equip_02_Seq_Montage` | 同时由铁剑、木矛、斧的定义引用。 |
| 格挡循环 `Shield_Idle_Seq_Montage`、收招 `Block_Out_Anim_Montage` | 铁剑状态树的格挡起手蒙太奇为空，循环和收招两项还被木矛状态树、敌人 AI 状态树引用。 |
| 四向受击 `Hit_B/F/L/R_Sword_Montage` | 公共受击能力 `GA_BP_HitReact` 读取，能力授予 Anny 与测试角色。 |
| `SwordShield_Idle_Seq` | 替换前，角色姿势搜索表 `CHT_CombatPoseSearch` 用这个序列。该序列及同名待机蒙太奇、`Static_SwordShield_Idle_Seq1` 现已随骑士归档。 |

### 旧包退役结果（2026-12-09）

六段新动作通过 TestMap 实机检查后，已从剑攻击目录移除上述六个旧正式底片和 17 个备用包。六个正式蒙太奇沿用原路径，各自改用一个新序列。删除前逐包校验原字节与备份相同，并确认旧包的所有引用者都在退役名单内。[删除前引用与校验](../../Saved/SwordMontageBaseline/retirement-precheck.json)

重新启动 UE 后，状态树能加载全部六个蒙太奇与六个新序列，剑攻击目录内共余 12 个资产。注册表和磁盘中都已查不到退役的 23 包。正向扫描全工程 6470 个 `/Game` 包，指向这 23 个旧包的依赖为零。八项装备、格挡、受击和待机共享资产仍可加载，引用者与删除前相同；全部 29 份备份的 SHA-256 也已复核。[冷启动读回与扫描结果](../../Saved/SwordMontageBaseline/retirement-verified.json)

## 事实来源与恢复

- [替换前的 UE 读取结果](../../Saved/SwordMontageBaseline/assets.json)包含 44 个包的引用者、依赖、轨道、通知类型、精确时间与实例属性。[状态树任务与转换](../../Saved/SwordMontageBaseline/sword-tree.json)展示实际播放次序与优先级。[补充读数](../../Saved/SwordMontageBaseline/support.json)逐段记录连段标签，并记录能力取消条件与公共动画的引用者。
- [通知状态实现](../../Source/AegisOdyssey/Animation/NotifyState)、[角色输入缓存](../../Source/AegisOdyssey/Character/AOInputBufferComponent.cpp)、[战斗状态树输入入口](../../Source/AegisOdyssey/StateTree/CombatStateTree/AOCombatStateTree.cpp)、[轻击能力](../../Source/AegisOdyssey/AbilitySystem/Abilities/Attack/Combat/GA_LightAttack.cpp)及[武器扫掠](../../Source/AegisOdyssey/AbilitySystem/Abilities/Attack/Combat/AOMeleeWeaponTrace.cpp)说明通知怎样影响输入、命中与恢复。
- [原目录备份](../../Saved/SwordMontageBaseline/Before/Content/Games/Animations/Characters/Combat/Sword)保存替换前 29 个包及相对路径。[SHA-256 清单](../../Saved/SwordMontageBaseline/before-sha256.json)可核对原字节。需要恢复整套旧攻击时，先关闭正在编辑这些资产的编辑器，按备份里的 Content 相对路径放回全部 29 包，重新打开工程，复查状态树六槽和真实轻击输入。
