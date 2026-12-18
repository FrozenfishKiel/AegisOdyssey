#pragma once

#include "Components/StateTreeComponent.h"
#include "StateTreeTaskBase.h"
#include "AegisOdyssey/Inventory/AOInventoryStatics.h"
#include "AegisOdyssey/Player/AOTeamComponent.h"
#include "AegisOdyssey/Character/Enemies/AI/StateTree/Tasks/STT_MoveToLocation.h"
#include "AOAllyWork.generated.h"

class UAOHarvestToolProfile;

// 队员只保存执行中的现场。队列归团队，地点归玩家标点簿，产出与消耗归角色能力。
UCLASS()
class UAOAllyWork : public UStateTreeComponent
{
	GENERATED_BODY()
public:
	// 绑定所属队伍和行为资产。在收到玩家安排前不运行工作树。
	void Initialize(UAOTeamComponent* OwnerTeam, int32 Id, UStateTree* Tree);

	// 完成、中断和离队都释放本次作业占用的现场，不在旧目标上继续挥动。
	virtual void StopLogic(const FString& Reason) override;

	// 树自行结束时在引擎退出执行上下文后回收现场。
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* Tick) override;

	// 离队或角色被销毁时，从所属队伍移除本次派工记录。
	virtual void EndPlay(EEndPlayReason::Type Reason) override;

	// 按最新队列和标点复核当前项，必要时停止旧动作并指向下一项。
	void Refresh();

	// 起手和接触时核实当前目标、范围与可用性，已经受阻或耗尽的节点不能续挥。
	bool AllowsHit(const AActor* Hit) const;

	// 当前队伍的弱引用。退场期间不能继续提交行为结果。
	TWeakObjectPtr<UAOTeamComponent> Team;
	// 此次入队的编号。其他队员离队不会改变工作归属。
	int32 Member = INDEX_NONE;
	// 正在检查或执行的工作编号，只有该项结束或撤销时才推进。
	int32 Current = 0;
	// 本次导航使用的地点，标点变化时与新坐标比较，改名和改色不打断工作。
	FVector Center = FVector::ZeroVector;
	// 当前一次作业的目标，由寻路节点选中，作业节点和工具命中时复核。
	TWeakObjectPtr<AActor> Target;
	// 当前目标要求的工具类别，采集植物时留空。工作树在导航前选定，到位后复查实装，避免用错工具。
	TWeakObjectPtr<UAOHarvestToolProfile> RequiredTool;
	// 作业状态对工具输入的占用。只在到位后按下，退出前撤销，能力据此拒绝导航期间的连挥。
	bool bToolHeld = false;
	// 各项工作最近装不下的那批产物。服务器再次搜索时据此复查容量，仍装不下才换项，撤单或停树时丢弃。
	UPROPERTY(Transient)
	TMap<int32, FAOInventoryReceiveBatch> RejectedRewards;
	// 本项本轮已尝试且未完成的目标，导航失败或无法交互时跳过，换项后清空。
	TSet<TWeakObjectPtr<AActor>> Failed;
	// 全部安排走完后的下次检查时间，单位世界秒，避免无可做工作时循环搜寻。
	double ResumeAt = 0;

	// 结束本轮的当前工作并顺序前进。仅当到达队尾时等待下一轮。
	void Advance(EAOJobStatus Result, float RetrySeconds);
};

USTRUCT()
struct FAOApproachWorkData
{
	GENERATED_BODY()

	// 伐木所需的工具类别，由状态树配置，任一同类工具均可。
	UPROPERTY(EditAnywhere, Category="Config")
	TObjectPtr<UAOHarvestToolProfile> LoggingTool;

	// 采矿所需的工具类别，与物品定义引用相同的机械身份。
	UPROPERTY(EditAnywhere, Category="Config")
	TObjectPtr<UAOHarvestToolProfile> MiningTool;

	// 一轮后的休息时间，单位秒，树作者可按资源恢复节奏调节。
	UPROPERTY(EditAnywhere, Category="Config", meta=(ClampMin="0.1"))
	float RetrySeconds = 3.f;

	// 本状态发出的导航请求，退出时只取消本次移动。
	FAOStateTreeNavigationMove Move;
};

USTRUCT(DisplayName="寻找工作目标并靠近", Category="AegisOdyssey|AI")
struct FSTT_ApproachWork : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()
	using FInstanceDataType = FAOApproachWorkData;
	// 每位队员保存独立的工具配置与导航请求。
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	// 检查轮次、资源、上次受阻的容量和工具，确认能工作才移动，到达后进入作业状态。
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, float DeltaTime) const override;
	// 撤销还没完成的移动，保留已选目标交给下一状态。
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

USTRUCT()
struct FAOPerformWorkData
{
	GENERATED_BODY()
	// 持续未产生进度时允许尝试的时间，单位秒，包含停稳、转身和第一下挥动。
	UPROPERTY(EditAnywhere, Category="Config", meta=(ClampMin="1"))
	float Timeout = 5.f;
	// 上一次看到的剩余采集进度。包括同一节点上其他角色带来的变化。
	float Progress = 0;
	// 未观察到进度变化的累计秒数。首次读到非零进度或节点进度变化时重新计时。
	float Elapsed = 0;
};

USTRUCT(DisplayName="操作工具或采集", Category="AegisOdyssey|AI")
struct FSTT_PerformWork : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()
	using FInstanceDataType = FAOPerformWorkData;
	// 每次作业单独记录等待时间和进度。
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	// 等角色停稳并面向目标后通过交互或工具输入工作，完成和受阻均返回搜索状态。
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, float DeltaTime) const override;
	// 松开工具并清除朝向要求，避免删除工作后仍向旧目标挥动。
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};
