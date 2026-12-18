# 人物生成笔记

**文档状态**　持续更新。2026-12-18 男01 前两版均未通过确认。[按首稿重建头身 03](#男01-按首稿重建头身-03)已在独立工程重开，脸和身材待看稿。保留可编辑源角色和三种概念面貌，尚未确定默认脸、最终体型或游戏内用法。[返回人物生成工作流](WORKFLOW.md)

## 2026-12-17 · 男性主角首轮

> 用户看过三张脸后的决定　“其实这三种都可以作为我们的脸型替换”

![男性主角首轮脸型，左为男01，中为男02，右为男03](MaleFaces01.png)

下表的编号用于找回原图。每个编号指向一张独立的脸，顺序沿用上图。这些描述来自看图观察，发型、发色与胡须是否随预设切换仍待设计。

| 编号与位置 | 图中能认出这个人的地方 | 后续补图重点 |
| --- | --- | --- |
| 男01 · 左 | 眉骨低，眼睛略眯，颧部和下颌都有宽度。棕色卷发、短胡茬。 | 保留眼神和嘴角的松紧关系。补侧面时对照下方首张大肖像。 |
| 男02 · 中 | 脸长，颧骨突出，颊部收进去，下巴较窄。深眉下的目光集中，鼻梁长。 | 正侧面核对鼻梁起伏。保留警觉感，注意下眼睑阴影和瘦削程度是否让他显老。 |
| 男03 · 右 | 面部较宽，下颌方，鼻头宽短，下巴中央有浅凹。浅发、雀斑，神情沉稳。 | 用相同光照复看鼻头、下巴和脸宽。换深色头发后仍应容易辨认。 |

**交接决定**　当时曾建议把左边的轮廓和中间的眼神组合起来，用户选择保留三张脸。混合是当时的个人建议，没有生成第四张脸，也没有指定默认脸。下次提到“中间那张”就取本图男02，补图时不要用男01的全身图替代男02的五官依据。

## 用户怎样描述这个人

| 用户原话节选 | 本轮采用的做法 |
| --- | --- |
| “我并不会画图” | 用口头印象开始。先把人物画出来，再让用户直接指图说喜欢哪里。 |
| “主角的出身我还没想好，就是一个普通人吧，没有什么特殊出身” | 身份留白。用面部、体态和皮肤表现生活经历，暂不补写职业、血统或战史。 |
| “我想要一个二十多岁的男人/女人”“长得帅一点，不要那种精致的偶像脸”“经历过一些事情，眼睛里有股狠劲，身材精壮” | 保留年轻感。用自然不对称的五官、凝视、日晒和劳作感表现阅历与力量。 |
| “男的要有内裤，女的要有内衣和内裤”“我们先做男的” | 基础体型按此着装。本轮只做男性，图中的素色亚麻短衬裤是首轮造型选择。 |
| “中世纪那一边的风格的男人”“比如捷克” | 从中世纪捷克一带取氛围，首轮提示词用了波西米亚。这个参照用于造型，不限定游戏中的出生地。 |
| “我后面要做角色捏脸系统” | 预留多个面貌方向。当前只确定三张脸都保留，可编辑部位和游戏内切换方式尚未定。 |
| “我打算用metahuman去做人物”“先设定人物->出概念图->建模->骨骼->测试”“把主角做出来，然后后面的角色就可以批量生成了” | 先以主角验证制作和测试方法，确认可以复用的部分再用于下一批。 |
| “小黄人也要保留，因为我要做测试用，未来会有新动画啥的用小黄人也方便” | 继续保留人偶制作、测试新动画的用途。正式人物另做动作和装备适配检查。 |

## 首轮怎样生成，哪些做法值得再用

![男性主角首轮大肖像与站姿全身，男01的来源](MaleConcept01.png)

**第一张 · 同一人的脸与身体。** 内置 imagegen 文生图，未使用输入图片。原图 1536 × 1024。左边看脸，右边看全身。26 岁、灰绿色眼睛、栗色卷发、约 7.6 头身是这次提示词中的尝试。图上没有量过头身比例，用户也未指定这些数值。

**第二张 · 同一画法下的三种面貌。** 把第一张原图交给 imagegen，说明大肖像只给左边那个人提供身份，三人共用画法。移除全身，保持灰底、近正面、接近的眼高和柔和侧光。中间和右边分别写脸长、颧宽、鼻梁、下巴。得到页首的 1881 × 836 对照图。

| 想解决的问题 | 这次从图里看到什么 | 下次怎么做 |
| --- | --- | --- |
| 狠劲容易画成发怒 | 男01大肖像的视线集中，嘴角仍放松。男02眉间和眼下的阴影更重，看起来更疲惫。 | 分开描述目光、下眼睑和嘴角。补一张放松表情的对照，看辨识度能否保留。 |
| 好看又有生活感 | 大肖像里鼻头、两颊有日晒后的泛红，胡茬疏密不齐，嘴角略有高低。脸上没有用醒目的伤疤暗示特定身世。 | 先把光线、轮廓和皮肤写清。出现过度磨皮时恢复肤色变化，避免一味加污垢或皱纹。 |
| 精壮程度容易被腹肌抢走注意力 | 自然站姿能一起看肩宽、腰腹、前臂和腿。布料遮住了髋部与部分大腿，正面也看不出背部厚度。 | 继续用自然站姿。定体型前补侧面、背面，核对肩胯关系与重心。 |
| 三张脸容易只剩发色不同 | 男02的长脸、收窄的下巴与男03的宽下颌、短鼻区别最清楚。男01与男03还可以用鼻形、下巴和眼睑开合区分。 | 分别写面部结构。对照时用同样的发型或遮住头发，再看是否仍像三个人。 |
| 换构图时脸会有细微变化 | 两图里的男01可以对应，三人图的眼睑开合和嘴角细节与大肖像略有差别。 | 继续用第一张大肖像校对男01，保留三人图作为横向比较依据。补视图都回到该脸的原始参考，避免逐张沿用上一次生成结果。 |

**后续接手**　男01已按首张大肖像补图，见下方建模参考。男02、男03仍取自三人图各自的位置，需要时单独补图。优先试做的顺序不决定游戏默认脸。

## 首轮提示词存档

以下保留生成时的英文输入原文，供核对和复现构图思路。新人物可从[工作流里的中文模板](WORKFLOW.md)起步，按本次人物设定修改。

<details>
<summary>第一张 · MaleConcept01.png，未使用输入图</summary>

```text
Use case: stylized-concept. Original premium character concept art for a grounded medieval fantasy action RPG. One adult male player-character candidate, depicted twice in one exceptionally beautiful cohesive design sheet. Wide 3:2 landscape canvas. No text anywhere.
Art direction: masterfully painted, tactile realistic digital oil illustration, believable Central European medieval Bohemian atmosphere, fine brushwork and carefully controlled edges, precise human anatomy, natural color, a warm living face in cool daylight. Painterly, not a photograph, not anime, not a generic glossy game render. Restrained warm umber and muted slate-grey on quiet cool stone-grey softly brushed ground with subtle variations in value. No ornaments, panels or scenery.
Left 60 percent: a commanding oversized fully painted portrait from the clavicles up, entire hair silhouette visible with a little headroom, both ears readable, near frontal with just a slight turn, at eye level. It should feel like meeting a specific person in the flesh. He is a handsome 26-year-old commoner of medieval Bohemia, ordinary birth, no special station. Attractive with an unpolished, distinctly human face. Strong natural brows resting low over deep-set grey-green eyes. Direct intensely watchful gaze, quietly dangerous, lived through hard times and will stand his ground. Subtle lower eyelid tension, relaxed brow at rest, quiet mouth, no scowl. Strong moderately broad cheekbones, sturdy jaw, a long nose slightly crooked at the bridge and a gently blunt tip, a slight asymmetry to the mouth. Healthy youthful skin with subtle sun and wind on nose and cheeks, light beard shadow with short irregular stubble. Thick chestnut brown hair cut by hand, slightly wavy, ends around upper ears and nape, unstyled, naturally swept back with a few stray pieces. No fashionable barber cut. No makeup, model pout, obvious scar or artificial grime.
Right side: the exact same man, same face, FULL FIGURE from hair to bare feet, entirely visible, a little air under both feet. Standing naturally nearly square to the viewer, weight balanced, hands relaxed clear of the hips, shoulders at ease, confident quiet stance, long lens, realistic proportions 7.6 heads tall. Physique lean, sinewy, strong from habitual physical work, solid forearms and legs, moderate shoulders, functional core, natural waist and a touch of softness over muscle. No bodybuilding or exaggerated abs. Only wearing simple opaque undyed oatmeal handsewn linen medieval braies, loose short underdrawers with a thin tied drawcord at the waist and hems at mid-thigh, fully covering pelvis, no outerwear. Neutral, matter-of-fact nonsexual character design study. Ground the bare feet with soft contact shadow.
Unify both views with soft overcast window light from upper left, clear catchlights, readable shadows, no dramatic costume or props, no jewelry, no armor, no weapon, no tattoos or magical effects. Exactly two depictions of the same original individual. No writing, symbols, labels, borders or watermark.
```

</details>

<details>
<summary>第二张 · MaleFaces01.png，输入图为 MaleConcept01.png</summary>

```text
Use case: stylized-concept. Create ONE new, exceptionally detailed horizontal character face exploration plate in the rich hand painted realistic digital oil style of the attached image. Three distinct male face candidates seen at exactly the same scale, shoulders up. The reference is the source of portrait A and the overall art treatment. Recompose completely: a wide, panoramic 2.25:1 canvas. Remove the full body entirely. Three evenly spaced, straight-on, eye-level individual head portraits side by side on the SAME seamless, muted neutral cool grey painted background. All three faces evenly and very generously sized, near the same eyeline, entire hair, ears, chin, neck and start of bare shoulders within frame, heads not touching. No text or lettering whatsoever.
All three are adult men in their mid-20s who could be the everyday protagonist in an original medieval Bohemian fantasy RPG. Hard-earned handsomeness, quiet fierce eyes, naturally sun-exposed skin, same soft cool directional daylight with small catchlights. Neutral mouths with real human asymmetry and relaxed foreheads; danger held in the gaze, never a theatrical scowl. Make them recognisably THREE UNRELATED individuals by their distinct FACIAL SKELETONS and features, not cosmetic variations of the same man.
LEFT: faithfully reproduce the identity of the large head in the reference, same face, proportions, eye shape, chestnut curls, stubble, gaze, skin tone and expression. Preserve him as the comparison baseline.
CENTER: a new man, aged 25, a flintier, lean long face, high angular cheekbones with slight hollows below them, a narrower tapering jaw and firm chin, dark deep-set hazel eyes with tight lower lids and slightly uneven, quite straight black eyebrows. Prominent long, slightly bent convex nose with a distinctive bridge, closed thin upper lip, asymmetrical compressed mouth. Olive undertones in a lightly weathered complexion. Straight very dark brown hair roughly cut with a knife around his ears in an irregular short medieval crop, a few strands falling casually forward, sparse black beard shadow on chin. Keen, knowing, guarded, ordinary man who has seen trouble. Handsome in an unconventional and very memorable way.
RIGHT: a different 26-year-old man. Broad, compact squared face, wider lower jaw, strong chin with a slight dimple, shorter wide blunt nose, full lower lip. Candid, calm, steady grey-blue eyes under heavy sandy brows. Pale freckled skin with healthy flush across cheeks and nose, muted dark wheat hair slightly shaggy with uneven side swept fringe and subtle short sandy reddish stubble. Sturdy and quietly resolute. His gaze has a toughness you notice on second look.
Keep them young, tangible and specific, believable faces for casting an ordinary man from medieval Central Europe. No idealized modeling, airbrushing, designer grooming, fades, contemporary cuts, extravagant scars or props. No violence. No clothing visible within these close portrait crops. No scenery, page furniture, border, watermark, writing or typography.
```

</details>

## 2026-12-17 · 男01 建模参考第一版

> 用户指定　“那我们先拿男01走一遍这个工作流吧，先把后面建模需要的脸部和身体的三视图做出来”

男01对应[三人图](MaleFaces01.png)左边。基准沿用[首张概念图](MaleConcept01.png)左侧大肖像和右侧全身。先试做男01，男02、男03仍保留。四张图均为建模参考，待看稿。

| 参考原图 | 从左到右 | 建模时看哪里 |
| --- | --- | --- |
| [脸部三视图](Male01_Face_01.png) · 1923 × 818 | 正面、四分之三侧面、正侧面 | 对照原肖像的低眉、眼睑开合、颧部宽度与方下颌。转面时看鼻尖、上唇与下巴的前后关系。 |
| [头部结构三视图](Male01_Head_01.png) · 1922 × 818 | 正面、正侧面、背面 | 暂时隐去卷发，检查耳根、头顶、后脑与颈部衔接。卷发造型仍以脸部图为准。 |
| [身体三视图](Male01_Body_01.png) · 1536 × 1024 | 正面、正侧面、背面 | 双臂稍向外展，检查肩宽、手腕位置、腿长、脚向和站姿。保留自然发型。 |
| [贴身体型三视图](Male01_Silhouette_01.png) · 1536 × 1024 | 正面、正侧面、背面 | 同站姿换贴身测量服，观察胸背厚度、腰胯转折与大腿轮廓。腰膝缝线只作画面对照。 |

**使用顺序。** 先拿原肖像正面定身份，借头部结构图定颅顶和耳位，再放回卷发，转到四分之三侧面复看眉弓和颧部。两张头图构图略有偏移，叠图以眼线、鼻底和下巴定位。身体先看贴身版，再和原概念图的肩、腰与四肢比例比对。原图看不到的鼻梁侧弧、下巴前突、后脑深度、胸背与髋部厚度是本次推定，三维初模转面时再核对。

**这一轮的偏差。** 只穿短裤的身体图两次未通过内置生图工具的安全检查，未得到可用图片。交付版改穿无袖衫和亚麻短裤，又用同一张图生成贴身测量服版，以减少衣褶对体型判断的影响。两套都只用于看稿，游戏基础着装设定不变。全身图三面足部最低可见位置约差 5～6 像素，叠图前先对齐支撑面，再检查膝、髋和肩高。图中没有实际身高标尺，不能据此确定厘米尺寸。

**本轮经验。** 单独给出头部转面图，可以让全身侧脸沿用鼻梁和下巴轮廓。补后脑时把正侧面从第三列移到第二列，避免误拿四分之三侧面做侧视参考。贴身版与亚麻版同姿对照能看清短裤在大腿两侧的空隙。下一步若进入建模，先对照男01的正侧面和体型做初模，保留原图作为返修依据。

### 男01 的四张参考图生成记录

以下为内置 imagegen 实际产出四张图的输入。各折叠项列出源图，沿同一来源返修时可直接定位。

<details>
<summary>脸部 · Male01_Face_01.png，输入为 MaleConcept01.png</summary>

```text
Use case: identity-preserve. Make the professional HEAD turnaround sheet of THIS EXACT ADULT MALE character for a 3D face sculptor. Work from the LARGE portrait on the LEFT of the supplied image as the sole identity anchor. Preserve this specific face, not a new interpretation. Recompose the canvas completely. Omit the full-body figure. 
Output a wide landscape 2.35:1 image, one row of exactly THREE very detailed large heads of the SAME person rotated in space like three views of one rigid sculpt. Equal head size, consistent framing and lighting. Each head centered in its own third with clear spacing around hair. All heads complete from top of hair to base of neck, with only the beginnings of bare shoulders at the bottom. Use almost the entire height. Single uninterrupted, flat mid-light cool grey studio background without visible seams. No text, guides, lines, graphic decorations, frames, or watermarks.
LEFT THIRD: dead straight frontal elevation, zero yaw, both ears equally visible. It should look like the source large portrait looking directly forward, level pupils and chin. CENTER: true three-quarter view turned 45 degrees toward the RIGHT edge of the picture, both eyes still visible, including the far eye in foreshortening. RIGHT THIRD: true 90-degree profile, nose pointing to the RIGHT edge, exactly one eye, one brow, one ear, absolutely no far lashes or far cheek; show clear silhouettes of brow, nose, lips, chin, occiput and nape. Turn the entire head and neck together. His eyes always face straight ahead relative to his nose. No head tilt. Orthographic viewing, eye-height, negligible perspective, aligned crowns, eye lines, nose bases, ear heights and bottoms of chins across the three views.
Preserve his distinctive low dark brows and deep-set grey-green eyes, compact eyelid opening and watchful calm expression, moderate cheekbone breadth, slightly irregular long nasal bridge with a very subtle convexity and fleshy blunt tip, natural asymmetry of the mouth and broad lower face with a firm, defined chin. Keep his real-looking 26-year-old complexion, light sun redness, scattered freckles, fine uneven short stubble. Mouth lightly closed at rest, jaw relaxed, no exaggerated scowl, smile or beauty retouching. Preserve the same natural chestnut-brown wavy hair, part, hairline, length and volume as the original, tuck side locks just behind the ears so the helix, sideburns and jaw angle can be read. Keep consistent shapes as the head turns.
Match the original fine, restrained naturalistic digital painting with precise edges and subtle skin planes; diffuse studio illumination with broad frontal overhead light and gentle fill into the eye sockets. No theatrical shade. The goal is a faithful, legible studio model sheet for the already designed character, not fresh character exploration.
```

</details>

<details>
<summary>头部结构 · Male01_Head_01.png，输入为 Male01_Face_01.png</summary>

```text
Use case: identity-preserve. A companion reference for a game head sculptor, showing the SAME 26-year-old male character with only the scalp hair layer hidden in the modeling viewport. Use the supplied head turnaround, preserving the facial identity, all proportions and scale of its front and right-facing profile exactly. This is an alternate technical view, no new character design. His face should be instantly identifiable. Keep eyebrows, lashes, light beard shadow, youthful skin, calm attentive expression and the matching eyes exactly. Reconstruct a natural underlying rounded cranial vault beneath the former volume of curls, smooth uncovered scalp, anatomy of both ears and nape easy to see. Do not make his head as large as the outer hair silhouette. Do not change his jaw or face length.
Very wide 2.35:1 sheet. Exactly three precisely aligned orthographic views of the same living character’s head and neck, head-height camera, full head and both ears inside bounds. First on LEFT: exact straight FRONT (like the original's leftmost head with scalp hair layer hidden). CENTER: strict 90 degree SIDE profile, nose pointing to the RIGHT side of the picture (like original's rightmost head with scalp hair layer hidden). RIGHT: true straight REAR VIEW of the back of the head at 180 degrees, two ear outlines seen equally from behind and center of nape visible, no face seen. No three-quarter view this time. The same skull rotation at uniform scale with matching ears and chin heights across the plate. Clear small gutters between views, head tops and upper necks entirely inside the canvas. Keep neck and only a hint of shoulders, tight close portrait crop. Same soft broad studio illumination, flat medium-light neutral grey backdrop and detailed, carefully painted realistic illustration as the reference. No labels, no inscriptions, no lines, no effects or graphic overlays.
```

</details>

<details>
<summary>身体与站姿 · Male01_Body_01.png，输入为 MaleConcept01.png、Male01_Face_01.png</summary>

```text
Use case: stylized-concept. Draw a full-length, fully clothed medieval commoner in a simple outfit for an original fantasy RPG. Character model sheet showing the same adult man three times from different angles. FIRST reference is his original concept, take the facial identity and body proportions from that. SECOND reference is the same man's head turnaround, match the wavy chestnut hair and side profile. Change his clothing. ALL THREE figures must wear the same simple sleeveless, close-cut, waist-length light grey linen work shirt with a small round crew neckline, tucked into loose, natural beige, knee-length medieval linen drawstring shorts. Plain opaque fabric, very few folds. Shirt clearly covers the entire torso front and back. No belts, accessories or armor. Bare feet and bare forearms. Maintain a lean, athletic laborer's physique with realistic proportions, not a bulky weightlifter. He stands upright, expression neutral.
Three carefully detailed full-length drawings in a single row: left is directly FRONT, middle is strictly 90 degree SIDE PROFILE facing the right side of the page, right is directly BACK including the back of the head, shirt and heels. No turn of the head relative to the body. An orthographic turnaround for a game artist, fixed scale and pose, head tops, shoulders, hips, knees, and feet on the same horizontal levels in the three views. In front and rear views make both relaxed arms extend out diagonally by 20 degrees from vertical, hands clear of the hips, fingers pointing down in a low A stance. Feet apart at hip width, balanced, looking straight ahead. From the side show the natural curve of his upright stance.
Landscape 3:2 canvas with all three figures large and entirely on the page from hair to toes with a small margin above and below, no overlap, blank medium light grey studio ground. Meticulously crafted naturalistic hand painted illustration, fine facial details, warm subtle skin tones, diffuse studio illumination, like the brushwork and character of the two references. Only the three clothed figures, no additional portraits, no text, no marks, no guides, no props.
```

</details>

<details>
<summary>贴身轮廓 · Male01_Silhouette_01.png，输入为 Male01_Body_01.png</summary>

```text
Use case: precise-object-edit. Create a single supporting technical costume-fitting plate for a 3D character artist. The attached three illustrated views are already correct. Preserve the man's exact identity and figure, silhouettes of bare head, hands and feet, pose, layout, scale, direction, alignment, painting technique and grey background. Make just one wardrobe change for clean measurements: replace the loose linen outfit on all THREE illustrations with an opaque, solid muted graphite-blue long-sleeved athletic motion capture suit. Fully clothed from base of neck to wrists and ankles. It is a plain professionally tailored, matte, modest, figure-following technical cloth suit worn for proportions and rig testing, like a modern dance rehearsal unitard. Unpadded. Few small fabric creases at the bending joints. Smooth opaque fabric across the entire pelvis. No branding, armor, shoes, straps, belts, bags, sensors, patterning or accessories. No headgear, no gloves. Leave the hands and feet bare as in the reference.
Subtle lighter flatlock seam lines at the shoulders and down the side of the body, and very slim desaturated blue-grey stitched horizontal seams at the natural waist and knee levels, consistent between the views, simple enough to show the anatomical landmarks for garment fitting. Use clear softly shaded volumes on the fabric so the human silhouette, underlying rib cage, waist taper, back, upper legs and joint shapes read. Keep the existing lean, healthy 26-year-old man's original build, no change to muscle mass. Preserve exactly the front, strict right-facing profile, and straight back views and relaxed low A-pose as in the reference. All three silhouettes fully visible from hair to toes. Flat orthographic construction, heels level, same scale, same head, no text or external rulers. This is a wardrobe fitting and modeling reference only.
```

</details>

## 2026-12-17 · 男01 MetaHuman 几何初模 01

> “那我们接下来就开始建模吧，你能直接操作metahuman按照这几张参考图把男01捏出来吗？”

**接手位置**　打开本机独立工程 `D:/workspace/AO-Male01-20261217/Studio/Male01Studio.uproject`，在内容浏览器双击 `/Game/Characters/Male01/MHC_Male01`。同目录的 `Male01.html` 可旋转对照原图，`Male01_Face.png` 和 `Male01_Body.png` 为重开后读回网格的离线三视图。预览用灰模材质，深色短裤区域仅用于展示。上述文件在仓库外。返修从这份源角色另存副本，保留此版和原图。

**制作与观察**　先调身体再调脸，避免体型改变后颈部和头部位置变化干扰比对。原图无身高标尺，暂用身高 181 厘米、腰围 82 厘米。用副本分别测 79 个面部控制点沿三个方向的联动，再分四轮调整眉弓、眼睑、鼻梁鼻尖、嘴唇和下颌。中性脸保留较低的眉弓。对齐头顶和眼线后，正面嘴宽与参考接近，侧面下颌转折偏圆。身体沿用 Creator 的 A 姿势，手臂外展大于图中姿势，比较肩宽时看肩峰位置。

**初模验证**　用另一个 UE 5.8.1 进程重开，79 个面部控制点、1397 个面部系数、30 项身体参数、眼睛设置和头身顶点均与保存时一致。身体三角形返回顺序有差异，逐面核对连接和朝向一致。临时移动鼻尖确认可编辑，退出未保存，磁盘资产哈希未变。制作初模时缺少 MetaHuman Creator Core Data，皮肤编辑被禁用。

## 2026-12-18 · 男01 皮肤编辑验证

按本机 UE 5.8.1（CL 56057345）的 Epic 安装清单补齐 `metahuman_content`，引擎插件的 `Content/Optional` 下共 1,816 个文件，逐个复核了 SHA-256。保留启动器中未完成的 5.8.4 更新，未改变组件勾选状态。引擎升级后需重新核对对应版本的 Core Data。

安装前，切换肤色时缺少 `T_Skin_V1_Body_BC`，独立测试进程触发断言。安装后，重开男01，在内存中切换两组肤色再恢复原始选点，身体颜色参数随之变化，读到九张 1024 × 1024 面部贴图。两次无渲染测试均为零错误、零警告。源资产哈希、面部和身体几何保持一致。

## 2026-12-18 · 男01 全身外观初版

**打开看稿**　在本机 `D:/workspace/AO-Male01-20261217/Studio/` 打开 `Male01_Review.html`，与同级 `Look/` 一起保留。共 43 项对照，用到 40 张重开后的 UE 实渲。可切换部位、放大并分别拖动两侧。总览为 `Male01_Comparison.png`。在 `Male01Studio.uproject` 中双击 `/Game/Characters/Male01/MHC_Male01_01` 继续编辑。旧的 `MHC_Male01` 和 `Male01.html` 对应灰模。

**制作依据**　以[首稿](MaleConcept01.png)的赤膊、浅色短裤和赤脚为准。[脸部](Male01_Face_01.png)定神态，[头部结构](Male01_Head_01.png)定颅形与耳位，[身体](Male01_Body_01.png)定短裤和四肢，[贴身体型](Male01_Silhouette_01.png)只看比例。背心与贴身衣未做成装备。重放灰模的体型与面部调整，再压低眉头、略收眼睑、加宽颌部，保留中性脸。重开后有可编辑皮肤、灰绿色虹膜、分层棕发、浓眉、短睫、唇髭、胡茬与细绒毛。独立工程启用了皮肤缓存与虚拟阴影贴图。

| 对照区域 | 观察与保留项 | 尚有差距 |
| --- | --- | --- |
| 头顶至后颈 | 偏分棕发，鬓角和后颈分层。结构照暂卸发丝，发根底色仍在。 | 发根偏贴、发束更直，遮耳较多，后颈卷度不足。 |
| 眉眼、口鼻、下颌 | 眼线约在颅顶至颏底的 48% 处。保留眉弓、长鼻背、鼻颊泛红和短胡茬。 | 眉心和下眼睑更放松，面颊较满，唇较厚，颏底偏圆。 |
| 肩胸、腰背与四肢 | 身高参数 181 厘米，腰围 82 厘米。对齐头脚后，参考贴身图的两手外缘间距约占身高 46%，模型约 63%。 | 模型手臂外展更大、双脚更近。胸腹、前臂、小腿的体毛、血管和肤色变化少。不要按手腕投影直接缩臂。 |
| 腰胯和裤脚 | 依据身体截面放量，单层亚麻设想，腰头抽绳、绳尾回结、裤口翻边。试穿后抬高后腰、修正绳根和下摆。 | 按图中高度估算，裤脚比身体参考低约 2 厘米，褶皱偏齐，裆下织纹变化明显。 |
| 双手、膝踝与赤脚 | 逐侧查指缝、指甲、髌骨、跟腱、足侧、趾列和趾甲。 | 手指更伸展，关节和筋腱较光滑。原图没有完整头顶、掌心、足底和反侧，不能据此确认被遮挡的细节。 |

**检查结果**　新角色保存前与独立进程重开后，79 个面部控制点、1,397 个面部系数、30 项身体参数与头身顶点一致。重开后临时改鼻尖、脱下再穿回短裤，验证了可编辑性与组件变化，退出未保存。灰模和新角色文件哈希均未因复测而改变。

**短裤边界**　衣橱条目 `Linen/WI_Male01_LinenShorts` 使用 `SK_Male01_LinenShorts` 与 `M_Linen`。网格跟随身体骨架，84,504 个三角面，44,236 个渲染顶点均有归一化权重。重读身体与短裤源网格，双向线段检测在当前 A 姿势下未发现两者相交。结果不覆盖自交、其他体型或运动。绳带与裤身一同蒙皮，未做独立布料模拟。

**后续验证**　图像只覆盖独立工程静态预览。发丝模拟开关出现未启用组件覆盖的警告，不能据此判断物理跟随。还需确认发型、眉眼和体表细节，再做游戏角色装配、动画与装备适配、服装细节层级和实机性能测试。小黄人保持原状。没有运行时换脸或批量生产验证。

## 2026-12-18 · 男01 面部返修 02

**负责人原话**　“这颜值大打折扣啊，这脸完全不一样，这也是教训，你照着一模一样地刻画”

**初版的教训**　初版的直发把额头和耳朵围住，眼裂窄，鼻唇位置偏高，面颊和下颌厚。几处差异叠在一起，人物的神态和辨识度都变了。初版重开时数值完全一致，只能证明那些改动保存了。以后先在正面、斜侧和侧面认人，把眼神、骨相和毛发分别检查，不能凭五官齐全或控制点匹配判定还原。

**看稿与继续编辑**　在本机 `D:/workspace/AO-Male01-20261217/Studio/` 打开 `Male01_FaceReview.html`，旁边保留 `Look/`。43 项可在原画、上版和返修之间对照，用到两版各 40 张 UE 实渲。正脸、斜侧、侧脸和全身总览分别为 `Male01_FaceComparison.png`、`Male01_AngleComparison.png`、`Male01_ProfileComparison.png`、`Male01_BodyComparison.png`。在 `Male01Studio.uproject` 中打开 `/Game/Characters/Male01/MHC_Male01_02`。02 是男01的返修号。灰模、上版 01、短裤和主游戏小黄人都保留。

**制作与取舍**　以[首稿](MaleConcept01.png)看神态，以[脸部三视图](Male01_Face_01.png)看五官比例，卸下发丝后与[头部结构](Male01_Head_01.png)比颅形。以初版网格为起点，做了八轮形体调整，按 MetaHuman 顶点顺序拟合并提交面部状态。收窄颧下和咬肌，调整眼睑、眉弓与鼻根，重排鼻翼、唇缝、下颌和颏部的关系。第六轮侧照发现眉弓折角过硬，又放平眉尾、前推嘴和下巴。对照六种眉形后采用 Unruly。新做 73,342 根偏分棕色卷发，使用 `Waves/WI_Male01_Curls` 衣橱项。发色在预览装配后写入并回读。

**正面复测**　用本机跟踪器提取 16 条曲线。按左右眼睑点的均值确定两眼中心，将眼线摆平，两眼中心距设为 100。以下为相对长度，受画角、表情和自动定位误差影响。

| 量测 | 脸部三视图 | 上版 01 | 返修 02 |
| --- | ---: | ---: | ---: |
| 两内眼角间距 | 55.16 | 52.92 | 55.40 |
| 两外眼角间距 | 145.31 | 144.71 | 141.43 |
| 眼裂最大高度 | 12.81 | 10.40 | 11.51 |
| 眼线至鼻唇沟起点 | 55.29 | 53.19 | 55.44 |
| 眼线至中央唇缝 | 113.32 | 108.54 | 112.91 |
| 嘴宽 | 89.46 | 92.49 | 89.52 |

**仍有差异**　唇线和嘴宽更接近，外眼角间距反而比初版偏得更多。原画眉间纵纹更深，下眼睑收得更紧，目光略抬。模型眉尾较齐，鼻尖转折更锐，唇色偏粉，胡茬更密，额前卷束更厚，耳朵露出更少。下一步优先看眼尾和眉心在中性脸与目标表情中的区别。头顶、耳后和发旋是依据可见轮廓推定的，尚未得到相貌认可。

**验证范围**　新进程重开后，79 个控制点、1,397 个系数、30 项体型参数和头身顶点与保存时一致。30,455 个身体顶点与上版一致。以旧版同索引非退化三角面为对照，头部未发现法线反向，尚未排除局部自交。临时移除发丝、移动鼻尖后未保存，退出后复核文件哈希。独立编辑器预热后同组九视角由 14.08 秒变为 12.14 秒，单次离屏采样不推断游戏性能。动态毛发、表情、动作、近景和多人同屏成本待实机测试。

### 返修 02 看稿结论

负责人反馈“怎么还是和参考图长得一点都不一样”。02 不作为后续人物的相貌样板。保留源文件以便对照，本次复核未修改角色。

将首稿、脸部三视图正面和 02 实渲按眼睑中心连线调平，中心距统一显示为 181 像素。裁去大部分头发后，前两张仍能认出相同的眉眼与下脸。02 的眉头与上眼睑之间露出更多皮肤，眼睛偏平直，鼻尖到鼻翼的转折不同，嘴角更平，颏底在画面里更高、更宽平。画角、表情和光照仍有差别，不按像素差直接推算三维位移。

复查发现，八轮都从初版网格出发，主要形变左右共用。复测的 16 条曲线中，唇缘 8 条、人中 2 条、眼睑 4 条、鼻唇沟 2 条。眉骨、颧骨、鼻尖和下颌轮廓没有直接量到。上面的嘴宽和唇高可以很接近，同时整张脸仍然不像。后续以首稿为准看眉眼、眼窝和颧部怎样衔接，再看鼻尖、嘴角至颏底的形状。用侧面排查纵深，避免把旧脸反复小修当作还原。

## 男01 按首稿重建头身 03

> 2026-12-18，负责人反馈“不行，脸不对，身材也不对，我觉得你就直接一比一照着原图雕刻就行了”。

**看稿和编辑**　在本机 `D:/workspace/AO-Male01-20261217/Studio/` 打开 `Male01_Review03.html`，保留旁边的 `Original/` 和 `Look/`。肖像、全身可以同时拖动或叠看，下面有 28 组局部对照。两张并排图为 `Male01_Portrait03.png` 和 `Male01_Standing03.png`。在 `Male01Studio.uproject` 中打开 `/Game/Characters/Male01/MHC_Male01_03` 继续编辑。03 是男01的版本号。灰模、01、02 和游戏内小黄人都保留。

**这次怎样做**　上次沿用了旧身体。这次从新建 MetaHuman 开始，以[首稿](MaleConcept01.png)左边的肖像、右边的全身为准。身高暂用 181 厘米作为建模尺度，首稿没有绝对标尺。依据原画标点和截面在原拓扑上重塑头身，分别拟合身体和面部。原画可见处的肤色细节按三维表面写入两张独立的 2K 底色贴图。卷发沿用 02，另做短裤网格与衣橱条目。自然站姿只用于预览，保留可编辑的中性姿势。侧后方的纵深、头发和衣物下面的形状有推定成分。

| 检查位置 | 与首稿对照后的观察 |
| --- | --- |
| 眉间、眼睑、鼻唇、下巴 | 眉头向内收，唇缝高度比 02 接近。眼裂偏窄，瞳孔和下眼睑的明暗使视线显得更直，鼻翼下缘更硬，下颌两侧偏直。斜侧颧骨转折明显。 |
| 发顶、鬓角、耳后与颈部 | 发型有中分与外卷。额前卷束比原画厚，头顶分缝和后脑波纹更规整。隐藏卷发后另查正、斜、侧面，头皮底色仍在。肩颈有浅色接线，背面更明显。 |
| 肩胸、腰腹、背部 | 按自然站姿调整肩宽和手臂长度。脐窝原先过低，沿腹前网格上提约 5 厘米后复查腰口。原画上胸更厚，锁骨更清楚。实渲胸腹底色有斑驳，体毛、静脉较淡。背部只能借补充视图核查。 |
| 前臂、双手与衣物 | 分别看手背、掌面、指尖与腰侧间隙。手指弯曲较对称，手背和指节比首稿平滑。腰口和裤脚高度接近，短裤偏黄，腰带偏直，褶皱比原画规则。 |
| 膝、小腿、踝与足 | 双膝、跟腱和脚踝可辨。腿部肤色较深，原画双腿重心更不对称。俯视复查脚背和脚趾，脚尖朝向仍有差别。 |

**量测边界**　按双眼睑中心距为 100，比较首稿与重新拍摄的近正面肖像。两内眼角间距分别为 55.81 和 55.81，眼裂最大高度为 12.34 和 11.38，眼线到唇缝为 115.70 和 116.14，嘴宽为 90.27 和 91.11。这些数值只反映当前投影，不能代替对整张脸的判断。

**验证范围**　保存后另起 UE 进程重开。79 个控制点、1,397 个系数、30 项体型参数及头部 33,845、身体 30,455 个顶点与保存前一致。移动鼻尖后读到位移，未保存，退出后四份角色文件哈希均未改变。中性姿势下，身体与 87,704 个三角面的短裤源网格双向边段检查未检出相交。尚未验证动态穿插、表情、动态毛发、游戏捏脸和多人同屏性能。

重开后共拍摄 52 张检查图。按初始网格的公共边配对，中性姿势下头身交界 92 对顶点的最大间距小于 0.001 毫米。对比新建基础网格，头部皮肤和身体同索引三角面未发现法线反向。肩颈接线的成因仍待排查，不能据此排除材质或动作中的问题。几何与画面量测见 `Original/geometry-check.json`。

试制时遇到纹理导出断言、显存不足和试拍进程关闭 Python 时异常。独立保存及新进程复拍均正常退出。02 与 03 在同一限帧条件下预热后九视角均约 12.14 秒，不能据此推断游戏帧率。

## 事实来源

- 2026-12-18，负责人对男01头身的反馈、[首稿](MaleConcept01.png)及独立工程 `Studio/Original/` 中的 `model6.py`、`form-markers.csv`、`bake.cjs`、`cut.py`、`publish.py`、`opened_0.py` 至 `opened_10.py`、`opened-shape.json`、`opened-reopen.json`、`clearance.json`、`hashes-before.json`、`hashes-after.json`、`track-aligned.json`、`metrics.py`、`test03.cjs` 和各次运行日志。首稿测点和 02 同机位对照在 `Studio/Look/` 下的 `track-concept.json`、`proof2.log` 和 `R2_*.png`。

- 2026-12-18，负责人对 02 的看稿反馈。独立工程 `Studio/Male01_IdentityCheck.png` 并排显示[首稿](MaleConcept01.png)、[脸部三视图](Male01_Face_01.png)和 `Look/R2_Head.png`。对齐依据为 `Look/track-concept.json`、`track-target.json`、`track-R2.json`。形变及测量范围见 `Look/carve8.py` 和 `Look/metrics.py`。

- 2026-12-18，负责人对男01初版的原话，以上五张参考图及本机独立工程 `Look/` 下的 `carve8.py`、`Male01_Curls.py`、`fit2.log`、`edited-shape.json`、`proof2-shape.json`、`proof2-components.json`、`proof2.log`、`proof2-run.json`、`metrics.py`、`track-target.json`、`track-old.json`、`track-R2.json`、`portraitViews.json` 和 `R2_*.png`。只使用最后一次独立预热后的画面。中间试拍出现过取景尺寸错位，未用于对照。

- 2026-12-17，项目负责人关于人物制作顺序、捏脸、主角形象和三张脸用途的对话。项目背景见[游戏背景与核心玩法](../GAME_VISION.md)。
- 同日内置 imagegen 的两次生成记录和原始提示词存档 `MaleConcept01-Prompts.txt`，两段输入已收录在本页。观察依据为[首轮肖像与全身](MaleConcept01.png)及[三种面貌对照](MaleFaces01.png)，结论限于概念图。
- 同日项目负责人指定先做男01的脸部与身体三视图。本节依据四张建模参考图、实际生成记录和原尺寸画面检查，未使用三维扫描或实机数据。
- 同日按负责人要求操作本机 MetaHuman Creator。上述独立工程的 `Proof/Male01.json` 记录体型输入和四轮控制点位移，`Proof/save.log`、`Proof/reopen.log` 和 `Proof/verified.json` 记录保存、重开与数据对照。两次均为无渲染编辑器进程。
- 2026-12-18，本机 `D:/workspace/AO-Male01-20261217/CoreData/` 下的 `reread.json`、`before.log`、`after-open.log`、`after.log` 和 `verified.json` 保留安装与复测证据。组件说明见 [Epic 安装指南](https://dev.epicgames.com/documentation/metahuman/getting-started-with-metahuman-creator-in-unreal-engine?lang=en-US)。
- 同日，本机独立工程 `Look/` 中的 `views.json`、`review.log`、`review-run.json`、`review-components.json`、`finish-shape.json`、`review-shape.json`、`roundtrip.json`、`shorts.json` 和 `mesh-clearance.json`。图上比例按可见轮廓估算，拍摄为 UE 5.8.1 的 D3D12 离屏编辑器，不代表游戏帧率。
