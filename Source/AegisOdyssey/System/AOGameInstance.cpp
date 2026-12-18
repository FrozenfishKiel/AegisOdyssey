// Fill out your copyright notice in the Description page of Project Settings.


#include "AOGameInstance.h"

#if !UE_BUILD_SHIPPING
#include "AegisOdyssey/AOLogChannels.h"
#include "Algo/BinarySearch.h"
#include "ChartCreation.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(AOGameInstance)

#if !UE_BUILD_SHIPPING
namespace
{
	/** 复用引擎进程级帧时。只在窗口结束时写一条项目日志，避免逐帧格式化和写盘。 */
	class FAOPerformanceMonitor final : public IPerformanceDataConsumer
	{
	public:
		/** 采样器跟随注册它的对局，跨地图只向该对局询问当前世界。 */
		explicit FAOPerformanceMonitor(const UAOGameInstance& InOwner) : Owner(InOwner) {}

		/** 记录本局的测试方式，便于区分真实窗口、离屏渲染和固定时间步。 */
		virtual void StartCharting() override;
		/** 接收上一帧数据，按世界分开统计并定期输出帧时分布。 */
		virtual void ProcessFrame(const FFrameData& Frame) override;
		/** 退订时保留尚未凑够一个窗口的实测数据。 */
		virtual void StopCharting() override;

	private:
		/** 给非空窗口写入可检索的摘要，随后复用样本空间。 */
		void WriteWindow(const TCHAR* Reason);

		/** 对局和视口的来源。宿主在自身销毁前退订，采样只在游戏线程读取它。 */
		const UAOGameInstance& Owner;
		/** 样本所属的世界。逐帧比较实例身份，即使重进同名地图也会单独计时，且不阻止旧世界回收。 */
		TWeakObjectPtr<UWorld> SampleWorld;
		/** 当前地图的名称。切图前缓存，确保旧世界卸载后仍能标明尾段归属。 */
		FString MapName;
		/** 窗口起始时的游戏视口尺寸。采样时保留，避免停止 PIE 后视口先被移除导致尾段丢失分辨率。 */
		FVector2D Size = FVector2D::ZeroVector;
		/** 进图以来是否还在采集首个窗口。输出时标识预热，供对照时剔除。 */
		bool bWarmup = true;
		/** 当前窗口内的实际帧间隔，单位毫秒。逐帧收集，输出时排序计算分位数，容量封顶。 */
		TArray<float, TInlineAllocator<4096>> FrameTimes;
		/** 窗口累计耗时（秒）和同步加载总次数。输出时耗时折算为每帧毫秒，加载次数直接报告总量。 */
		FFrameData Totals;
		/** GPU 计时大于零的帧数。输出时只用这些帧计算均值，避免把无读数误报成低负载。 */
		int32 GPUFrames = 0;
		/** 游戏暂停的帧数。按世界状态累计，便于识别包含菜单操作的窗口。 */
		int32 PausedFrames = 0;
		/** 应用失焦的帧数。按引擎焦点记录，避免把切出游戏后的限速误判为性能回退。 */
		int32 UnfocusedFrames = 0;
		/** 最长帧附近的引擎读数。出现更长间隔时替换，供对照各线程、GPU 和加载活动。 */
		FFrameData Worst;
		/** 最长间隔对应的上一帧序号。随最长帧更新，方便回查相邻玩法日志。 */
		uint64 WorstFrame = 0;
	};

	void FAOPerformanceMonitor::StartCharting()
	{
		// 启动参数只读一次。PIE 的进程开销也包含编辑器本身，不能同独立游戏混算。
		UE_LOG(LogAegisOdyssey, Log, TEXT("[AOPerf] Begin Mode=%s Offscreen=%d FixedStep=%d"),
			Owner.GetWorldContext()->WorldType == EWorldType::PIE ? TEXT("PIE") : TEXT("Game"),
			FParse::Param(FCommandLine::Get(), TEXT("RenderOffscreen")), FApp::UseFixedTimeStep());
	}

	void FAOPerformanceMonitor::ProcessFrame(const FFrameData& Frame)
	{
		// 引擎在新帧开始时回传上一帧。进图、换图或尚未开始游戏时没有同世界的前一帧。
		UWorld* World = Owner.GetWorld();
		if (!World || !World->HasBegunPlay() || SampleWorld.Get() != World)
		{
			WriteWindow(TEXT("WorldChange"));
			SampleWorld.Reset();
			if (World && World->HasBegunPlay())
			{
				SampleWorld = World;
				MapName = World->GetMapName();
				bWarmup = true;
			}
			return;
		}

		// 真实间隔包含限帧等待，不随游戏时间缩放。引擎各线程和 GPU 可能跨帧并行，不能相加。
		if (Frame.TrueDeltaSeconds <= 0.0)
		{
			return;
		}
		// 退出时视口可能已经拆除，尺寸取本窗口首个可用读数。
		if (FrameTimes.IsEmpty() || Size.IsZero())
		{
			Size = FVector2D::ZeroVector;
			if (const UGameViewportClient* Viewport = Owner.GetGameViewportClient())
			{
				Viewport->GetViewportSize(Size);
			}
		}
		FrameTimes.Add(static_cast<float>(Frame.TrueDeltaSeconds * 1000.0));
		Totals.TrueDeltaSeconds += Frame.TrueDeltaSeconds;
		Totals.GameThreadTimeSeconds += Frame.GameThreadTimeSeconds;
		Totals.RenderThreadTimeSeconds += Frame.RenderThreadTimeSeconds;
		Totals.RHIThreadTimeSeconds += Frame.RHIThreadTimeSeconds;
		Totals.GPUTimeSeconds += Frame.GPUTimeSeconds;
		Totals.IdleSeconds += Frame.IdleSeconds;
		Totals.SyncLoadCount += Frame.SyncLoadCount;
		GPUFrames += Frame.GPUTimeSeconds > 0.0;
		PausedFrames += World->IsPaused();
		UnfocusedFrames += !FApp::HasFocus();
		if (Frame.TrueDeltaSeconds > Worst.TrueDeltaSeconds)
		{
			Worst = Frame;
			WorstFrame = GFrameCounter - 1;
		}

		// 正常每五秒结算，极高帧率下提前结算，保持固定的采样内存上限。
		if (Totals.TrueDeltaSeconds >= 5.0 || FrameTimes.Num() == FrameTimes.Max())
		{
			WriteWindow(TEXT("Interval"));
			bWarmup = false;
		}
	}

	void FAOPerformanceMonitor::WriteWindow(const TCHAR* Reason)
	{
		const int32 Count = FrameTimes.Num();
		if (Count == 0)
		{
			return;
		}

		// 分位取累计样本数达到目标比例的第一帧。短局也保留最大值和实际样本数。
		FrameTimes.Sort();
		const float P95 = FrameTimes[(Count * 95 - 1) / 100];
		const float P99 = FrameTimes[(Count * 99 - 1) / 100];
		// 从第一个达到 50 毫秒的间隔开始计长帧，恰好等于阈值也计入。
		const int32 LongFrames = Count - Algo::LowerBound(FrameTimes, 50.0f);
		// 离屏 PIE 可能整段不提供渲染线程和 RHI 计时。无正读数时统一标为缺测，避免误判为零开销。
		const auto MeanBusyMs = [](double Seconds, int32 Samples)
		{
			return Seconds > 0.0 && Samples > 0 ? Seconds * 1000.0 / Samples : -1.0;
		};

		// 窗口末尾的限帧和同步设置用于识别人为等待。GPU 缺测用 -1，保留有效帧数方便核查。
		const IConsoleVariable* VSync = IConsoleManager::Get().FindConsoleVariable(TEXT("r.VSync"));
		UE_LOG(LogAegisOdyssey, Log,
			TEXT("[AOPerf] Window Map=%s Size=%.0fx%.0f MaxFPS=%.1f VSync=%d End=%s Warmup=%d Paused=%d Unfocused=%d ")
			TEXT("Frames=%d Seconds=%.4f FPS=%.2f P95Ms=%.2f P99Ms=%.2f MaxMs=%.2f Long50=%d ")
			TEXT("GTMs=%.2f RTMs=%.2f RHIMs=%.2f GPUMs=%.2f GPUFrames=%d IdleMs=%.2f SyncLoads=%u ")
			TEXT("WorstFrame=%llu WorstGTMs=%.2f WorstRTMs=%.2f WorstRHIMs=%.2f WorstGPUMs=%.2f WorstIdleMs=%.2f WorstSyncLoads=%u"),
			*MapName, Size.X, Size.Y, Owner.GetEngine()->GetMaxFPS(), VSync ? VSync->GetInt() : -1,
			Reason, bWarmup, PausedFrames, UnfocusedFrames,
			Count, Totals.TrueDeltaSeconds, Count / Totals.TrueDeltaSeconds, P95, P99, FrameTimes.Last(), LongFrames,
			MeanBusyMs(Totals.GameThreadTimeSeconds, Count), MeanBusyMs(Totals.RenderThreadTimeSeconds, Count),
			MeanBusyMs(Totals.RHIThreadTimeSeconds, Count), MeanBusyMs(Totals.GPUTimeSeconds, GPUFrames),
			GPUFrames, Totals.IdleSeconds * 1000.0 / Count, Totals.SyncLoadCount,
			WorstFrame, MeanBusyMs(Worst.GameThreadTimeSeconds, 1), MeanBusyMs(Worst.RenderThreadTimeSeconds, 1),
			MeanBusyMs(Worst.RHIThreadTimeSeconds, 1), MeanBusyMs(Worst.GPUTimeSeconds, 1),
			Worst.IdleSeconds * 1000.0, Worst.SyncLoadCount);

		// 清空已结算区间，地图身份保留到下一次切图。
		FrameTimes.Reset();
		Totals = {};
		Worst = {};
		GPUFrames = PausedFrames = UnfocusedFrames = 0;
	}

	void FAOPerformanceMonitor::StopCharting()
	{
		// 正常退出或停止 PIE 时补齐最后几秒，即使没有有效帧也留下结束标记。
		WriteWindow(TEXT("Stop"));
		UE_LOG(LogAegisOdyssey, Log, TEXT("[AOPerf] End"));
	}
}

void UAOGameInstance::Init()
{
	Super::Init();

	// 一份进程帧时只能记一次。单进程多人 PIE 只在主客户端注册，无渲染和显式对照组跳过。
	const FWorldContext* Context = GetWorldContext();
	if (Context && (Context->WorldType == EWorldType::Game || (Context->WorldType == EWorldType::PIE && Context->bIsPrimaryPIEInstance))
		&& FApp::CanEverRender() && !IsDedicatedServerInstance() && !IsRunningCommandlet()
		&& !FParse::Param(FCommandLine::Get(), TEXT("NoAOPerf")))
	{
		PerformanceMonitor = MakeShared<FAOPerformanceMonitor>(*this);
		GetEngine()->AddPerformanceDataConsumer(PerformanceMonitor);
	}
}

void UAOGameInstance::Shutdown()
{
	// 引擎退订会同步回调 StopCharting，待它结算尾段再放开引用并由父类清理世界上下文。
	if (PerformanceMonitor)
	{
		GetEngine()->RemovePerformanceDataConsumer(PerformanceMonitor);
		PerformanceMonitor.Reset();
	}
	Super::Shutdown();
}
#endif
