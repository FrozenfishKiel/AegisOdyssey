// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "ModularAIController.h"
#include "AegisOdyssey/Character/Enemies/Interface/AOEnemyPercepInterface.h"
#include "AAOAIPlayerBotController.generated.h"

class AActor;
class APlayerState;
class UAIPerceptionComponent;
class UAOTeamComponent;
class UStateTree;
class UObject;

UENUM(BlueprintType)
enum class EAIBotType : uint8
{
	Permanent UMETA(DisplayName = "Permanent AI"),
	Temporary UMETA(DisplayName = "Temporary AI"),
};

UCLASS(Blueprintable)
class AEGISODYSSEY_API AAOAIPlayerBotController : public AModularAIController
{
	GENERATED_BODY()

public:
	AAOAIPlayerBotController(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	void ServerRestartController();

	UFUNCTION(BlueprintCallable, Category = "AO AI Player Controller")
	void UpdateTeamAttitude(UAIPerceptionComponent* AIPerception);

	// 当前指挥关系决定双方是否可以交战。相同控制器类的角色也可能属于不同队伍。
	virtual ETeamAttitude::Type GetTeamAttitudeTowards(const AActor& Other) const override;

	// 服务器确认征召或敌对后提交。传入空队伍表示恢复敌对，同帧只有最后一次请求生效。
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="AO|AI")
	void RequestTeamChange(UAOTeamComponent* Team, UStateTree* WorkTree, FText DisplayName);

	// 行为退出时撤销目标、导航、待处理输入和决策，中止长按和可打断动作。保留库存与装备，冷却按各能力原有规则结算。
	void ClearBehaviorActions();

	// 对派工路径的起步段检查刚倒下的资源，能安全绕开时补一个转折点，终点和到达条件不变。
	virtual void FindPathForMoveRequest(const FAIMoveRequest& MoveRequest, FPathFindingQuery& Query, FNavPathSharedPtr& OutPath) const override;

	EAIBotType GetBotType() const { return BotType; }
	void SetBotType(EAIBotType InBotType) { BotType = InBotType; }

	UFUNCTION(BlueprintCallable, Category = "AO AI Player Controller")
	void DestroyAI();

	UFUNCTION(BlueprintCallable, Category = "AO AI Target")
	AActor* GetCurrentTarget() const { return CurrentTarget.Get(); }

	// 接收感知或行为树的目标。已入队的工作角色拒绝迟到的敌对目标。
	UFUNCTION(BlueprintCallable, Category = "AO AI Target")
	void SetCurrentTarget(AActor* NewTarget);

	UFUNCTION(BlueprintCallable, Category = "AO AI Target")
	float GetDistanceToCurrentTarget() const;

	UFUNCTION(BlueprintPure, Category = "AO AI Patrol")
	bool HasPatrolAnchorLocation() const { return bHasPatrolAnchorLocation; }

	UFUNCTION(BlueprintPure, Category = "AO AI Patrol")
	FVector GetPatrolAnchorLocation() const { return PatrolAnchorLocation; }

	UFUNCTION(BlueprintCallable, Category = "AO AI Patrol")
	void SetPatrolAnchorLocation(const FVector& NewPatrolAnchorLocation);

	UFUNCTION(BlueprintCallable, Category = "AO AI Patrol")
	void ResetPatrolAnchorLocationToPawn();

	UFUNCTION(BlueprintPure, Category = "AO AI Patrol")
	bool HasPatrolTargetLocation() const { return bHasPatrolTargetLocation; }

	UFUNCTION(BlueprintPure, Category = "AO AI Patrol")
	FVector GetPatrolTargetLocation() const { return PatrolTargetLocation; }

	UFUNCTION(BlueprintCallable, Category = "AO AI Patrol")
	void SetPatrolTargetLocation(const FVector& NewPatrolTargetLocation);

	UFUNCTION(BlueprintCallable, Category = "AO AI Patrol")
	void ClearPatrolTargetLocation();

protected:
	virtual void OnPlayerStateChanged();
	void BroadcastOnPlayerStateChanged();

	UFUNCTION()
	void OnPlayerStateChangedTeam(UObject* TeamAgent, int32 OldTeam, int32 NewTeam);

	// 角色销毁后结束本次接管，仅为仍待处理的控制器安排销毁或重生。
	UFUNCTION()
	void OnPawnDeath(AActor* DestroyedActor);

	void HandleBotDeath();
	void DelayedDestroy();

protected:
	virtual void InitPlayerState() override;
	virtual void CleanupPlayerState() override;
	virtual void OnRep_PlayerState() override;
	// 在旧 Pawn 失去能力上下文前退出行为、撤销待处理切换和目标。
	virtual void OnUnPossess() override;
	// 接管角色时取消旧的延迟销毁或重生，建立本次的死亡监听，再按角色配置启用行为。
	virtual void OnPossess(APawn* InPawn) override;
	virtual void GetLifetimeReplicatedProps(TArray<class FLifetimeProperty>& OutLifetimeProps) const override;

private:
	friend class UAOTeamComponent;

	// 结束本次派工并恢复原敌人树。所属玩家离开时也从此处交还关卡角色。
	void ReturnToHostileBehavior();

	// 尚未执行的身份变更。把切换放在树的更新栈之外，换人或被后续请求覆盖时取消。
	FTimerHandle PendingTeamChange;

	UPROPERTY()
	TObjectPtr<APlayerState> LastSeenPlayerState;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AO AI Config", meta = (AllowPrivateAccess = "true"))
	EAIBotType BotType = EAIBotType::Temporary;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AO AI Config", meta = (AllowPrivateAccess = "true", EditCondition = "BotType == EAIBotType::Permanent"))
	float RespawnDelay = 3.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AO AI Config", meta = (AllowPrivateAccess = "true", EditCondition = "BotType == EAIBotType::Temporary"))
	float DestroyDelay = 3.0f;

	FTimerHandle DeathHandle_Timer;
	bool bDeathHandled = false;

	UPROPERTY(BlueprintReadWrite, Category = "AO AI Target", meta = (AllowPrivateAccess = "true"))
	TWeakObjectPtr<AActor> CurrentTarget;

	// 巡逻锚点用于给 Patrol EQS 提供一个稳定中心，避免脱战后每次都围绕当前瞬时位置乱飘。
	UPROPERTY(BlueprintReadOnly, Category = "AO AI Patrol", Transient, meta = (AllowPrivateAccess = "true"))
	FVector PatrolAnchorLocation = FVector::ZeroVector;

	// 用显式标记区分“合法零向量”和“当前还没有初始化巡逻锚点”这两种情况。
	UPROPERTY(BlueprintReadOnly, Category = "AO AI Patrol", Transient, meta = (AllowPrivateAccess = "true"))
	bool bHasPatrolAnchorLocation = false;

	// 这是“当前这一轮巡逻/走位真正要去的点”，用于跨兄弟状态共享 EQS 结果。
	UPROPERTY(BlueprintReadOnly, Category = "AO AI Patrol", Transient, meta = (AllowPrivateAccess = "true"))
	FVector PatrolTargetLocation = FVector::ZeroVector;

	// 用显式标记区分“没有缓存巡逻目标点”和“缓存点刚好是零向量”。
	UPROPERTY(BlueprintReadOnly, Category = "AO AI Patrol", Transient, meta = (AllowPrivateAccess = "true"))
	bool bHasPatrolTargetLocation = false;
};
