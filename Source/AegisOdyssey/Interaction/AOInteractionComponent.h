#pragma once

#include "Components/ActorComponent.h"
#include "InteractableTarget.h"
#include "AOInteractionComponent.generated.h"

class UInputAction;

// 角色只允许同时维持一次交互。玩家按键与 AI 意图都经这里提交，业务状态仍由目标写入。
UCLASS()
class AEGISODYSSEY_API UAOInteractionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	// 开启角色拥有的网络通道，仅在有长按时逐帧核对。
	UAOInteractionComponent();

	// 返回角色在目标上能看到的全部操作，包含暂时不可用的条目。无效、越界或隔墙返回空。
	UFUNCTION(BlueprintCallable, Category="Interaction")
	TArray<FInteractionOption> QueryOptions(UObject* Target) const;

	// 以同一处碰撞表面复核距离与遮挡。玩家选目标时从角色中心检查前方，已开始的工作允许转动镜头。
	static bool IsWithinReach(const APawn& Pawn, const AActor& Actor, const UObject* TargetComponent = nullptr,
		bool bPlayerSelection = false);

	// 本机玩家当前准心下的目标，由扫描任务绑定和解绑。按键和长按到期时重查，避免提交上一帧的旧选项。
	TDelegate<TArray<UObject*>()> FindLocalTargets;

	// 请求指定实例上的指定操作。立即操作在权威端返回提交结果，客户端或长按返回是否已发起。
	// 玩家可传入产生这次按下的输入动作，AI 通过主动取消中断。
	UFUNCTION(BlueprintCallable, Category="Interaction", meta=(AdvancedDisplay="Input"))
	bool RequestInteraction(UObject* Target, FGameplayTag ActionTag, const UInputAction* Input = nullptr);

	// 撤销当前长按。松键、离开范围、失去目标或角色更换控制器时都不提交业务。
	UFUNCTION(BlueprintCallable, Category="Interaction")
	void CancelInteraction();

	// 返回本次长按在本机的显示比例，进度条不参与结算。
	UFUNCTION(BlueprintPure, Category="Interaction")
	float GetHoldProgress() const;

	// 是否仍在等待这一次操作完成。选择期间以此锁定目标。
	bool IsHolding() const { return HeldAction.IsValid(); }

	// 角色可接触目标的最远距离（厘米），扫描和服务端用同一个上限，目标还可进一步收紧。
	static constexpr float MaxRange = 200.f;

private:
	// 同一请求的本地预测与服务器校验分别从各自的当前时刻开始。
	bool BeginInteraction(UObject* Target, FGameplayTag Action);
	// 从本次角色视角复查唯一选项和对象条件，并组装提交给对象的事件。
	bool Resolve(UObject* Target, FGameplayTag Action, FGameplayEventData& Payload, float& Seconds) const;
	// 清理本机的全部等待状态，不会触发目标，也不会产生新的网络请求。
	void ClearHold();
	// 只接收目标、操作和请求编号。时长必须由服务器查询。
	UFUNCTION(Server, Reliable)
	void ServerBeginInteraction(UObject* Target, FGameplayTag Action, uint32 Sequence);
	// 对端松手取消或确认仍按住到期，迟到的通知不能结束下一次长按。
	UFUNCTION(Server, Reliable)
	void ServerFinishHold(uint32 Sequence, bool bCompleted);
	// 拒绝时及时撤回本地进度，保留已经开始的下一次请求。
	UFUNCTION(Client, Reliable)
	void ClientRejectHold(uint32 Sequence);
	// 每帧检查操作与输入是否仍成立，到时交由原对象提交。
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* Tick) override;
	// 角色离场后不再等待发起端或接收端的后续消息。
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	// 客户端递增的请求序号。服务端只在接收远端请求时记录它，本机和 AI 命令不消耗客户端序号。
	uint32 RequestId = 0;
	// 上一次网络请求的控制方。换人接管角色时，新客户端的编号可以从一重新开始。
	TWeakObjectPtr<AController> RemoteSender;
	// 长按开始时的目标实例。弱引用确保建筑销毁不会因交互而延长寿命。
	TWeakObjectPtr<UObject> HeldTarget;
	// 长按的发起者，控制权发生变化时使原请求失效。
	TWeakObjectPtr<AController> StartedBy;
	// 需要持续按住的本地输入，由玩家能力提供，服务器与 AI 不依赖输入设备。
	TWeakObjectPtr<const UInputAction> HeldInput;
	// 原操作的稳定标识。为空时没有长按，目标选项重排不会改变它。
	FGameplayTag HeldAction;
	// 本机开始时间与对象要求的持续秒数。服务器只比较自己的游戏时钟。
	double HoldStart = 0.;
	// 开始时的时长约定，操作要求中途变化时必须重新发起。
	float HoldDuration = 0.f;
	// 远端玩家需要再确认曾持续按到终点。仅收到了开始消息不能完成操作。
	bool bAwaitingConfirmation = false;
};
