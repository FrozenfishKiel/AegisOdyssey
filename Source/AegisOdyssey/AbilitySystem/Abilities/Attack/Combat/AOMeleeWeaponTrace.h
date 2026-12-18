#pragma once

#include "CoreMinimal.h"
#include "Engine/HitResult.h"
#include "UObject/ObjectKey.h"

class UAOAttackEffectWindow;
class UAOWeaponInstance;
class UGameplayAbility;
class UGameplayTask;
class UMeshComponent;
struct FAOMeleeWindowNotify;

/** 轻击、重击与采集工具共用的轨迹补扫和角色碰撞查询。各自的挥击任务维护窗口和命中记录。 */
class FAOMeleeWeaponTrace
{
public:
	/** 两个判定插槽在世界空间的位置，分别界定武器判定段的起点和终点。 */
	struct FSegment
	{
		// 靠近握持端的判定边界，由网格插槽采样得到。
		FVector Start;
		// 靠近武器末端的判定边界，和 Start 一起决定可命中的长度。
		FVector End;
	};

	// 武器实际判定的厚度（厘米）。碰撞扫掠和旁观者的接触估计共用同一半径。
	static constexpr float TraceRadius = 12.0f;

	// 可见几何与碰撞都使用同一对端点；调用者从 Initialize 找到的网格按索引取样。
	const auto& GetTraceMeshes() const { return TraceMeshes; }
	// 读取网格当前姿势的世界坐标，仅表示此刻的位置。
	static FSegment ReadSegment(const UMeshComponent& Mesh);

	// 同一姿势的实体段和上一姿势到本帧的补扫路径。短工具通常只有三条，不必每帧分配堆内存。
	using FSweeps = TArray<FSegment, TInlineAllocator<12>>;

	/** 根据同一窗口的相邻姿势生成扫掠路径，第一条始终是当前实体段。 */
	static FSweeps BuildSweeps(const FSegment& Current, const TOptional<FSegment>& Previous, float Radius);

	/** 按近战的角色与翻滚原点规则追加碰撞结果，返回当前实体段直接命中的次数。 */
	static int32 CollectCombatHits(const UObject& WorldContext, AActor& Attacker, TConstArrayView<FSegment> Sweeps,
		float Radius, TArray<FHitResult>& OutHits, bool bDrawCurrent);

	/** 从当前武器、判定插槽和双方胶囊计算普攻的中心距离区间。无可用武器时返回零。 */
	static FVector2D GetAttackDistanceBand(const AActor& Attacker, const AActor& Target);

	/** 按当前武器的距离区间检查能否起手。实际命中仍由动画窗口扫掠判定。 */
	static bool IsInAttackDistance(const AActor& Attacker, const AActor& Target);

	/** 一次动画通知触发的伤害段。相邻窗口共存时，各自保留自己的采样和结算记录。 */
	struct FHitWindow
	{
		// 这次窗口已送入战斗结算的目标，由攻击任务登记，窗口结束后释放。
		TSet<TObjectKey<AActor>> HitTargets;

	private:
		friend class FAOMeleeWeaponTrace;

		// 资源内的通知对象。引擎未给出通知实例编号时，仍可区分同一动画内的不同窗口。
		TObjectKey<UAOAttackEffectWindow> Source;
		// 引擎给本次通知分配的编号，开窗记录它，关窗用它匹配同一次播放中的窗口。
		int32 NotifyInstanceID = INDEX_NONE;
		// 按武器网格顺序保存本窗口上一帧的两个插槽。未采样的网格只检测当前姿势。
		TArray<TOptional<FSegment>> PreviousSegments;
	};

	/** 从当前攻击的武器中找出配置了两个判定插槽的网格，供本次攻击使用。 */
	void Initialize(const UAOWeaponInstance& Weapon);

	/** 在任务所属世界完成角色移动、骨姿和装备挂接之后，调用本次攻击的采样与结算。 */
	static void BindAfterActorTick(UGameplayTask& Task, FSimpleDelegate Sample);

	/** 解除本攻击的帧末采样并清空碰撞窗口，供动作正常结束、打断和卸装共用。 */
	void StopSampling(UGameplayTask& Task);

	/** 应用当前攻击动画的窗口边界，返回是否实际打开或关闭了一个窗口。 */
	bool UpdateWindow(const UGameplayAbility& Ability, const FAOMeleeWindowNotify& Notification);

	/** 按开窗顺序返回当前窗口的引用副本，供这一帧采样与结算。 */
	TArray<TSharedPtr<FHitWindow>, TInlineAllocator<2>> GetActiveWindows() const
	{
		// 伤害或反击可能打断动画，副本让正在处理的窗口保有有效记录。
		return ActiveWindows;
	}

	/** 在指定窗口内采集完整武器段和帧间扫掠碰撞，将结果加到调用者的批次。 */
	void CollectHits(const UObject& WorldContext, AActor& Attacker, const TCHAR* AttackType, FHitWindow& Window,
		TArray<FHitResult>& OutHits);

private:
	// 当前装备生成的判定网格。卸下武器时，弱引用让采样可以跳过已销毁的网格。
	TArray<TWeakObjectPtr<UMeshComponent>> TraceMeshes;
	// 本次攻击播放中仍活跃的窗口，按实际通知的开关顺序更新，决定每帧要处理哪些伤害段。
	TArray<TSharedPtr<FHitWindow>, TInlineAllocator<2>> ActiveWindows;
};
