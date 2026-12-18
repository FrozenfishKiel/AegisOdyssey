#pragma once

#include "CoreMinimal.h"
#include "AegisOdyssey/AbilitySystem/Abilities/Attack/Combat/AOMeleeWeaponTrace.h"
#include "AegisOdyssey/Character/Enemies/AI/Decision/AOAIDecisionTypes.h"
#include "StateTreeEvaluatorBase.h"
#include "STE_UpdateCurrentTarget.generated.h"

class AActor;

USTRUCT()
struct FUpdateCurrentTargetInstanceData
{
	GENERATED_BODY()

	// 最近看见的装备和对手。任一改变时，旧轨迹不能用作新动作的速度。
	TWeakObjectPtr<UAOWeaponInstance> ObservedWeapon;
	// 上次采样的目标身份，换目标时清空坐标和反应计时。
	TWeakObjectPtr<AActor> ObservedOpponent;
	// 这个装备实际提供的网格。只在换装时重新查找判定段。
	FAOMeleeWeaponTrace ObservedTrace;
	// 同一可见网格的连续姿势。丢失视线就整段舍弃，重新看见时不能跨遮挡推测动作。
	struct FWeaponPose
	{
		// 最近一帧的世界端点。环境用它测运动速度与预测接触。
		FAOMeleeWeaponTrace::FSegment PreviousWorld;
		// 随近期姿势缓慢变化的身体局部端点。比较抬手幅度时排除整个人的移动和转向。
		FAOMeleeWeaponTrace::FSegment ReferenceLocal;
		// 端点连续偏离平常姿势的起点（世界秒）。单帧突变不能立即认作准备攻击。
		double DrawStartTime = -1.0;
	};
	// 各可见网格自己的姿势历史。遮挡、换装或采样中断后从当前姿势重新开始。
	TMap<TWeakObjectPtr<UMeshComponent>, FWeaponPose> PreviousSegments;
	// 相对近期姿势偏移多少厘米才值得留意。继续偏移会增加把握，停在新姿势时信号自然消退。
	UPROPERTY(EditAnywhere, Category="Config", meta=(ClampMin="1", Units="cm"))
	float WindupDeadZone = 9.0f;
	// 对手上次的身体变换。扣掉整个人的转身和平移后，剩余的运动才反映持械动作。
	FTransform PreviousTargetTransform = FTransform::Identity;
	// 自身上次观察的位置。预测接近速度时，用它扣除观察者自己的移动。
	FVector PreviousObserverLocation = FVector::ZeroVector;
	// 最近一次有效观察的游戏时间。过大的采样间隔会让速度失真。
	double SampleTime = -1.0;
	// 这一串明显挥动开始的时刻。决策给角色留出认出动作的时间，同一串动作只尝试一次弹反。
	double MotionStartTime = -1.0;
	// 上次看见明显挥动的时刻。短暂停顿保留第一眼印象，较长停顿重新计时。
	double LastMotionTime = -1.0;
	// 给出当前碰撞预测的武器网格。切换预测段时，另一段的历史不能为这次撞击增加把握。
	TWeakObjectPtr<UMeshComponent> PredictedMesh;
	// 本轮预测最初指向的世界时刻，供后续观察比较累计漂移。无有效预测时由 PredictedMesh 表示失效。
	double ExpectedImpactTime = 0.0;
	// 当前一串相互印证的预测开始于何时。评估按经过的秒数积累把握，避免依赖帧率。
	double PredictionStartTime = 0.0;
	// 连续预测仍可视作同一拍的时间偏差（秒）。偏差越大，把握越低；预测完全一致并持续这段时间后才达到满值。
	UPROPERTY(EditAnywhere, Category="Config", meta=(ClampMin="0.001", Units="s"))
	float ImpactTolerance = 0.045f;
	// 正面逼近首次连续成立的世界时刻。横穿、后撤、遮挡或换装时清空，单帧身体位移不会反复触发举挡。
	double AdvanceStartTime = -1.0;
	// 武器相对身体移动到什么速度才值得留意（厘米/秒）。过滤站姿抖动和走路时的轻微摆手。
	UPROPERTY(EditAnywhere, Category="Config", meta=(ClampMin="1"))
	float MinimumSwingSpeed = 180.0f;
	// 可见动作持续多久后才能参与反应，单位秒。由敌人的行为资产配置。
	UPROPERTY(EditAnywhere, Category = "Config", meta=(ClampMin="0"))
	float ReactionSeconds = 0.075f;
	// 沿当前轨迹向前估算的秒数。预测越远，转向和变速引起的误差越大。
	UPROPERTY(EditAnywhere, Category = "Config", meta=(ClampMin="0.02", ClampMax="0.4"))
	float PredictionSeconds = 0.22f;

	// 目标武器近期轨迹对自己的威胁。每次感知刷新后覆盖，失去可见武器时清空。
	UPROPERTY(EditAnywhere, Category="Output")
	FAOObservedMeleeThreat WeaponThreat;

	// [输出] 当前目标
	UPROPERTY(EditAnywhere, Category = "Output")
	TObjectPtr<AActor> CurrentTarget = nullptr;

	// [输出] 到目标的距离
	UPROPERTY(EditAnywhere, Category = "Output")
	float DistanceToTarget = 0.0f;

	// [输出] 是否在攻击范围内
	UPROPERTY(EditAnywhere, Category = "Output")
	bool bIsInAttackRange = false;

	// [输出] 是否有有效目标
	UPROPERTY(EditAnywhere, Category = "Output")
	bool bHasTarget = false;

	// 是否根据接近趋势和近期交锋区分观察与接战。由角色的行为树配置，旧行为树默认沿用控制器目标。
	UPROPERTY(EditAnywhere, Category = "Config|Engagement")
	bool bAssessEngagement = false;

	// 对方接近到这个距离内才开始交锋，单位厘米。用于区别路过和需要应对的接近。
	UPROPERTY(EditAnywhere, Category = "Config|Engagement", meta = (ClampMin = "0"))
	float EngageDistance = 430.0f;

	// 玩家拉开至此后可以脱战，单位厘米。比接战距离宽，避免近距离进出时反复切换。
	UPROPERTY(EditAnywhere, Category = "Config|Engagement", meta = (ClampMin = "0"))
	float DisengageDistance = 620.0f;

	// 交锋结束后保留对上一名对手的警觉时间，单位秒。只用于重遇时调整接战距离。
	UPROPERTY(EditAnywhere, Category = "Config|Engagement", meta = (ClampMin = "0"))
	float ContactMemorySeconds = 4.0f;

	// 平时第一次看到对手时愿意留意的时长，单位秒。持续交锋由战斗目标接管注视。
	UPROPERTY(EditAnywhere, Category = "Config|Engagement", meta = (ClampMin = "0"))
	float AttentionSeconds = 0.65f;

	// 交锋刚结束后继续留意可见对手的时长，单位秒。短暂回看期间可以继续巡逻。
	UPROPERTY(EditAnywhere, Category = "Config|Engagement", meta = (ClampMin = "0"))
	float PostEngagementAttentionSeconds = 1.4f;

	// 新面孔需要持续朝这里靠近的时长，单位秒。短暂穿过视线时仍可以照常巡逻。
	UPROPERTY(EditAnywhere, Category = "Config|Engagement", meta = (ClampMin = "0"))
	float ApproachSeconds = 0.28f;

	// 当前应留意的可见角色，由感知更新，供状态树控制朝向。
	UPROPERTY(EditAnywhere, Category = "Output")
	TObjectPtr<AActor> AttentionTarget = nullptr;

	// 正在交锋的可见对手所在位置，供方向任务在当前帧计算闪避方向。
	UPROPERTY(EditAnywhere, Category = "Output")
	FVector TargetLocation = FVector::ZeroVector;

	// 当前一直在视线内的对象。用于区分初见与持续路过，失去视线后失效。
	TWeakObjectPtr<AActor> SeenActor;

	// 本次连续看见对象的起点，供短暂的观察反应计时。
	float FirstSeenTime = 0.0f;

	// 可见对手开始持续朝角色靠近的时间。对方转向、停步或丢失视野后重新计时。
	float ApproachStartTime = -1.0f;

	// 最近交锋的对手，脱战后可以短期保留，用弱引用避免影响对手生命周期。
	TWeakObjectPtr<AActor> RecentOpponent;

	// 上次仍可交锋的世界时间，状态评估按它判断短时再次接触。
	float LastEngagementTime = 0.0f;
};

USTRUCT(DisplayName="Update Current Target", Category="AegisOdyssey|AI")
struct AEGISODYSSEY_API FSTE_UpdateCurrentTarget : public FStateTreeEvaluatorCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FUpdateCurrentTargetInstanceData;

	FSTE_UpdateCurrentTarget() = default;

	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }

	// 根据可见目标更新位置、起手区间和武器来势。脱战或视线丢失时回收观测。
	virtual void Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
};
