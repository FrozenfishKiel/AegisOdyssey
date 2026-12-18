# 性能监控与回归

**状态**　现行开发约定，2026-12-17。适用于本地有渲染的开发对局。尚未指定目标硬件、目标帧率或允许回退的幅度。

## 每次开发怎样交接

1. 每个会话的每项开发任务开始时，主 Agent 调用 `performance_monitor`，交给它本次范围和典型操作。监控员只读检查已有基线，指出需要补测的场景。跨系统任务共用同一位监控员，复核后结束，无需会话在后台运行。
2. 主 Agent 在改动前后以相同条件运行。至少记录版本与未提交改动、硬件、构建、地图、出生点和镜头、人数与敌人数、分辨率和渲染比例、画质、限帧、垂直同步、操作和时长。每次分开记录初次触发、反复使用、退出后的恢复。只动工具或文档时，由监控员说明实际受影响的路径。
3. 主 Agent 把改动、触发证据和日志路径交回监控员。监控员独立复核，返回变化、异常发生时间、证据和盲区。交付时报告它的结论。没有可比基线时，保留首份样本并写明无法判断回退。

## 在哪里看

正常开始 PIE 或独立游戏后，在输出日志筛选 `[AOPerf]`。默认保存在 `Saved/Logs/AegisOdyssey.log`，使用 `-abslog` 的验证进程要看指定文件。可在项目根目录运行以下命令。

```powershell
rg -n -F '[AOPerf]' Saved/Logs/AegisOdyssey.log
```

一次对局由 `Begin` 和 `End` 标记。通常每 5 秒输出一条 `Window`，最多保留 4096 帧再结算。切图和正常退出时结算尾段。两个世界之间的间隔不计入任何一张地图，分析切图卡顿时另查 `LogLoad` 和原始 CSV。日志随 UE 轮转，崩溃时最后一段可能丢失。需要复查的运行，在下次复现前将日志、命令和可选的原始 CSV 留在 `Saved/Verification/<任务>/`，不要提交原始日志或上传外部服务。确认可复用的基线要把环境、场景和结果摘要写入对应系统的验收记录。

| 读数 | 判读 |
| --- | --- |
| `Mode Offscreen FixedStep` | PIE 包含编辑器开销。单进程多人 PIE 由主客户端记录进程整体开销。离屏、固定步长和前台实玩分组，不能混算。专用服务器、命令行工具、NullRHI、Shipping 和带 `-NoAOPerf` 的对照进程不注册。 |
| `Map Size MaxFPS VSync End` | 地图、窗口首个有效视口尺寸、窗口结束时的 t.MaxFPS 和 r.VSync 设置。它们不能证明实效限速或内部渲染分辨率。设置改变的窗口单独看。`Interval` 为定期结算，`WorldChange` 和 `Stop` 为尾段。 |
| `Warmup Paused Unfocused` | 每次进图首段标记预热。另两项为暂停和应用失焦帧数。离屏可能全程失焦。对照正常游玩时单列预热、切窗、暂停和加载，仍检查其中的首次卡顿。 |
| `Frames Seconds FPS P95Ms P99Ms MaxMs Long50` | 帧数除以真实秒数得到 FPS，含等待。P95 和 P99 表示分别有至少 95% 和 99% 的间隔不超过该值。`Long50` 统计间隔 ≥ 50 毫秒的帧数，用作长帧排查线索。按总次数除总秒数比较频率。多窗口 FPS 用总帧数除总秒数，全程分位数需原始帧数据。 |
| `GTMs RTMs RHIMs GPUMs GPUFrames IdleMs SyncLoads` | 游戏线程、渲染线程、渲染硬件接口线程、GPU 和引擎空闲等待的平均毫秒数，以及同步加载次数。线程按窗口帧数折算，GPU 只算正读数，`GPUFrames` 为有效帧数。线程或 GPU 没有正读数时记 -1，离屏 PIE 可能缺少 RT 和 RHI 数据。 |
| `WorstFrame Worst…` | 最长间隔的引擎帧号及附近读数。结合日志时间和相邻帧查玩法事件，日志方括号只显示帧号尾数。各线程和 GPU 流水并行，不能相加或据此直接指认责任系统。 |

## 遇到掉帧

先确认是否真实触发，是否存在帧率上限、后台节流、着色器编译或并行构建。低帧率看连续窗口，瞬间卡顿看长帧位置和前后操作。先重放玩家报告的场景，再做一次只改一个条件的对照。

- 游戏线程尖峰优先用 Unreal Insights 查具体任务、同步加载、GC、蓝图、AI 和 UI 更新。渲染线程或 RHI 偏高时查提交和等待。GPU 耗时高时按渲染通道检查阴影、光照、材质和特效。线程等待也会出现在读数里。离屏 PIE 的 RT、RHI 长期接近零时，换有渲染的独立游戏复核。
- 需要逐帧复核时在开发版控制台执行 `csvprofile START`，复现后执行 `csvprofile STOP`，从日志 `Writing CSV to file` 取实际路径。保存场景与帧号。详细采集本身有成本，前后两次保持相同。对局采样器不自动开启全量 CSV 或 Insights。
- 先复查首次与再次打开交互背包、切换武器、打开箱子以及实战。仅有启动、静止或人为限帧样本时，实战掉帧原因仍待验证。

## 验证采样器

先看 [AOGameInstance.cpp](../../Source/AegisOdyssey/System/AOGameInstance.cpp) 的 `Init` 和 `Shutdown` 核对注册与退订，再看 `FAOPerformanceMonitor::ProcessFrame` 和 `WriteWindow` 核对采样与结算。

1. 在 Development Editor 打开 `/Game/Levels/TestMap`，用单人 PIE 开始游戏，保持视口在前台至少 12 秒。应只出现一次 `Begin Mode=PIE`，随后 `Window` 的 `Warmup` 从 1 变成 0。
2. 在控制台输入 `t.MaxFPS` 记下原值。若原帧率稳定高于 20，执行 `t.MaxFPS 15` 并保持 12 秒。跳过切换窗口，下一完整窗口应接近 15 FPS，`Long50` 应接近 `Frames`。
3. 用 `t.MaxFPS 原值` 恢复设置，把“原值”替换成刚才记录的数字。再等 12 秒，确认完整窗口的 FPS 和长帧频率回到原有水平。
4. 停止 PIE，确认出现一次 `[AOPerf] End`，有剩余样本时应先结算尾段。重新开始并重复第 1 步，采样应从预热重新开始，不能重复输出同一窗口。
5. 用同一开发版先后启动两次独立游戏，均带 `/Game/Levels/TestMap -game`，仅第二次追加 `-NoAOPerf`。分别确认进入地图并保留日志，只有第一次应出现 `[AOPerf]`。

正常组无记录时先核对日志路径、构建和渲染模式。限帧结果异常时先核对命令回显、`MaxFPS` 和 `Unfocused`，再检查采样逻辑。

## 事实来源

- [项目工作约定](../../AGENTS.md)与[监控员指令](../../.codex/agents/performance_monitor.toml)规定调用和交接。
- [项目地图配置](../../Config/DefaultEngine.ini)、`/Game/BP_AOGameInstance` 和 [UAOGameInstance](../../Source/AegisOdyssey/System/AOGameInstance.cpp)确定采样入口与日志格式。
- 本机 UE 5.8 的 `Engine/Source/Runtime/Engine/Public/ChartCreation.h`、`Engine/Private/ChartCreation.cpp` 和 `Launch/Private/LaunchEngineLoop.cpp` 定义进程计时、回调顺序和帧号。
