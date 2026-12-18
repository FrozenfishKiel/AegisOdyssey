#pragma once

#include "AegisOdyssey/AbilitySystem/Abilities/AOGameplayAbility.h"
#include "Abilities/GameplayAbilityTargetTypes.h"
#include "AITypes.h"
#include "Navigation/PathFollowingComponent.h"
#include "TimerManager.h"
#include "GA_NavigationMove.generated.h"

class UAITask_MoveTo;
class AAIController;

// 一次移动的结束原因。成功、主动换招和异常结束都由同一回调报告。
UENUM(BlueprintType)
enum class EAONavigationMoveResult : uint8
{
	InProgress,
	ReachedGoal,
	// 保留原有的蓝图枚举序号。当前移动完成由寻路或短步回调报告。
	EnteredRange UMETA(Hidden),
	FinishedStep,
	BehaviorCanceled,
	Interrupted,
	TargetLost,
	PathFailed,
	TimedOut,
	Unavailable
};

// 把 GA 已经完成清理的结果交给蓝图订阅方。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FAONavigationMoveFinished, EAONavigationMoveResult, Result);

// 行为提交目的地和导航参数。服务器能力启动引擎寻路，并根据本请求判断何时收步。
struct FAONavigationMoveRequest
{
	// 发起这段移动的决策意图。行为写入，评估器用它识别仍在执行的动作；巡逻等非决策移动可留空。
	FGameplayTag IntentTag;

	// 本次异步导航的目标和寻路参数。引擎据此计算并跟随路径。
	FAIMoveRequest Path;

	// 是否允许在短步时间窗到期时成功。导航先到点时仍可正常提前完成。
	bool bFinishAfterStep = false;

	// 发起方是否要求这段导航用角色的走路步态，离开本次导航时释放。
	bool bUseWalkingGait = false;

	// 持续跟随开关。行为打开时，导航任务持续跟踪移动目标。
	bool bKeepFollowing = false;

	// 行为层能否主动撤掉这次移动。受击等强制打断仍由能力系统处理。
	bool bAllowBehaviorCancel = true;
};

// 只在服务器同一次激活调用中传递导航请求。客户端通过角色移动看到结果。
USTRUCT()
struct FAONavigationMoveTargetData : public FGameplayAbilityTargetData
{
	GENERATED_BODY()

	// 这次激活使用的路线和结束条件。GA 激活时复制，调用方随后可以释放载荷。
	FAONavigationMoveRequest Request;

	// 区分同一个 GA 实例上的每次激活，防止旧行为取消新移动。
	FGuid MoveId;

	// 供接收能力识别服务器传入的导航请求类型。
	virtual UScriptStruct* GetScriptStruct() const override { return StaticStruct(); }
};

UCLASS(Blueprintable)
class AEGISODYSSEY_API UGA_NavigationMove : public UAOGameplayAbility
{
	GENERATED_BODY()

public:
	// 建立服务器权威的单实例导航能力，复用角色现有的移动同步。
	UGA_NavigationMove(const FObjectInitializer& ObjectInitializer);

	// 使用角色已授予的移动能力。若请求在激活时就完成，直接返回原因；异步时才交出取消标识并注册回调。
	static EAONavigationMoveResult StartMove(AActor* Avatar, const FAONavigationMoveRequest& Request,
		TFunction<void(EAONavigationMoveResult)> Completed, TWeakObjectPtr<UGA_NavigationMove>& OutAbility, FGuid& OutMoveId);

	// 只在标识仍有效且本次规则允许时接受行为层停止。旧行为无法控制新请求。
	void RequestStop(const FGuid& MoveId);

	// 按到点或走完短步判定成功。GAS 用这个结果发送结束状态。
	static bool IsSuccessfulMove(EAONavigationMoveResult Result);

	// 观察指定意图当前短步尚未执行的时间比例；没有对应的活动短步时返回零，不保存第二份移动状态。
	static float GetRemainingStepFraction(AActor* Avatar, FGameplayTag IntentTag);

protected:
	// 从激活载荷获取路线，按请求创建并启动异步导航并开始检查结束条件。
	virtual void ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

	// 收掉本次导航和检查计时，结束 GAS 能力后通知行为及蓝图观察者。
	virtual void EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

	// 每种角色的短步时间，单位游戏秒。只有选择短步完成的行为读取它。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AO|Movement", meta = (ClampMin = "0.05", Units = "s"))
	float StepDuration = 0.55f;

	// 一次导航可持续的最长游戏秒数。到时以超时结束，给失去进展的行为一次重选机会。
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AO|Movement", meta = (ClampMin = "0.1", Units = "s"))
	float MaxMoveDuration = 12.0f;

	// 能力已收回运动控制权后的结束事件。蓝图可用原因选择表现或继续动作。
	UPROPERTY(BlueprintAssignable, Category = "AO|Movement")
	FAONavigationMoveFinished OnNavigationMoveFinished;

private:
	// 服务器在路径仍在执行时调用，处理打断、丢目标、短步到时和超时。
	void CheckMoveConditions();

	// 引擎报告路径结束时，按实际导航目标与请求容差核对到点并把结果交还行为。
	void OnPathFinished(TEnumAsByte<EPathFollowingResult::Type> Result, AAIController* Controller);

	// 保存具体结果，然后进入 GAS 的统一结束入口。
	void FinishMove(EAONavigationMoveResult Result);

	// 本次导航请求的规则，由激活写入，状态检查和结束回调读取。
	FAONavigationMoveRequest ActiveRequest;

	// 当前激活的唯一标识。行为层持它提出停止，结束时释放。
	FGuid ActiveMoveId;

	// 当前激活的结果。同步调用者能读取立即结束的原因，异步调用者由回调获取。
	EAONavigationMoveResult MoveResult = EAONavigationMoveResult::Unavailable;

	// 开始移动的游戏世界秒数，用于计算本次步幅和超时。
	double StartTime = 0.0;

	// 本次导航开始时的位置。短步时间用完后，能力用它区分迈了一步和一直没动。
	FVector StartLocation = FVector::ZeroVector;

	// 持有实际导航请求的引擎 GameplayTask。能力结束时只停止这一份导航。
	UPROPERTY(Transient)
	TObjectPtr<UAITask_MoveTo> NavigationTask;

	// 当前移动的条件检查计时器。移动结束即清除。
	FTimerHandle ConditionTimer;

	// 当前异步移动的 C++ 回调。收尾时转移并调用一次，下一次激活不会沿用。
	TFunction<void(EAONavigationMoveResult)> OnMoveCompleted;
};
