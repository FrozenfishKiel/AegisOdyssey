#pragma once

#include "Components/ActorComponent.h"
#include "AOTeamComponent.generated.h"

class AAOCharacter;
class UStateTree;

// 玩家可安排的工作。类别决定搜寻的资源，工具由工作树配置。
UENUM(BlueprintType)
enum class EAOJob : uint8 { Logging, Mining, Foraging };

// 一次轮询得到的最近结果。只有 Working 占用队员。接收失败时区分超过负重和没有合适的空位。
UENUM(BlueprintType)
enum class EAOJobStatus : uint8 { Waiting, Working, Cleared, Blocked, MissingTool, Overweight, NoSpace };

USTRUCT(BlueprintType)
struct FAOWorkOrder
{
	GENERATED_BODY()

	// 工作允许的距离范围，单位米。服务端校验与界面调节共用上下界。
	static constexpr int32 MinRadius = 1, MaxRadius = 100;

	// 本局工作编号。服务器递增分配，删除或同步延迟不会让按钮误删后面的工作。
	UPROPERTY(BlueprintReadOnly)
	int32 Id = 0;

	// 委派的工作种类，队员据此筛选节点和工具。
	UPROPERTY(BlueprintReadOnly)
	EAOJob Job = EAOJob::Logging;

	// 所属玩家的标点编号。地点名称、颜色、中心始终从玩家的标点簿查询。
	UPROPERTY(BlueprintReadOnly)
	int32 MarkerId = 0;

	// 该项工作的水平半径，单位米。多项工作可以共用标点，各自的半径互不影响。
	UPROPERTY(BlueprintReadOnly)
	int32 Radius = 0;

	// 队员最近一次执行此项的结果。行为树写入，界面只读，受阻项留到下一轮。
	UPROPERTY(BlueprintReadOnly)
	EAOJobStatus Status = EAOJobStatus::Waiting;
};

USTRUCT(BlueprintType)
struct FAOTeamMember
{
	GENERATED_BODY()

	// 单个队员最多保留的工作数，客户端与服务器共用。
	static constexpr int32 Capacity = 10;

	// 本次入队的编号。服务器单调分配，离队后旧菜单发来的指令不能落到新队员身上。
	UPROPERTY(BlueprintReadOnly)
	int32 Id = INDEX_NONE;

	// 本角色是否随玩家入场生成。仅服务器在玩家离线时据此区分要回收的同伴与要交还的关卡角色。
	UPROPERTY(NotReplicated)
	bool bSpawnedForPlayer = false;

	// 队员的称呼，由关卡或征召请求提供，玩家在团队页据此选人。
	UPROPERTY(BlueprintReadOnly)
	FText DisplayName;

	// 实际执行工作的角色。服务器按本队员定位独立行为树，不接受客户端提供的角色引用。
	UPROPERTY(BlueprintReadOnly)
	TObjectPtr<AAOCharacter> Pawn;

	// 本次入队期间保留的完整安排，离队时连同派工权限一起撤销。
	UPROPERTY(BlueprintReadOnly)
	TArray<FAOWorkOrder> Orders;
};

// 所属玩家本局的队伍和工作安排。只在服务器写入，按玩家控制器的所有权同步。
UCLASS()
class AEGISODYSSEY_API UAOTeamComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	// 开启队伍同步，不启用组件逐帧轮询。
	UAOTeamComponent();

	// 菜单和行为树读取同一份队伍，界面不缓存工作结果。
	UFUNCTION(BlueprintPure, Category="AO|Team")
	const TArray<FAOTeamMember>& GetMembers() const { return Members; }

	// 按入队编号查当前队员，已离队的旧编号返回空。
	const FAOTeamMember* FindMember(int32 Id) const;

	// Member 是本次入队的 Id，不能传列表位置。仅为仍在队的成员追加合法安排。
	UFUNCTION(Server, Reliable, BlueprintCallable, Category="AO|Team")
	void ServerAddOrder(int32 Member, EAOJob Job, int32 MarkerId, int32 Radius);

	// 用本次入队编号 Member 和工作编号 Id 撤单，只有撤销当前项才中断动作。
	UFUNCTION(Server, Reliable, BlueprintCallable, Category="AO|Team")
	void ServerRemoveOrder(int32 Member, int32 Id);

	// 将工作树报告的结果写回所属队员。相同结果无需反复通知菜单。
	void Report(int32 Member, int32 Id, EAOJobStatus Status);

	// 仅在当前玩家有菜单打开时订阅，用于刷新成员与安排。
	FSimpleMulticastDelegate OnChanged;

	// 限制个人队伍数据的复制范围。
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Props) const override;
protected:
	// 服务器等待玩家首次拥有角色，再按场景配置生成队员。
	virtual void BeginPlay() override;
	// 玩家离开时解除标点监听并回收本局建立的角色。
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
	friend class AAOAIPlayerBotController;
	friend class UAOAllyWork;

	// 为已由服务器确认加入的角色建立独立派工记录。初始队员和临时征召共用此入口。
	void AddMember(AAOCharacter* Pawn, UStateTree* Tree, const FText& Name, bool bSpawnedForPlayer);

	// 工作组件离场时撤销本次入队的全部安排，并通知已经打开的队伍界面。
	void RemoveMember(int32 Id);

	// 按同一入队编号定位服务器要改的记录，找不到时放弃写入。
	FAOTeamMember* FindMutableMember(int32 Id);

	// 当前受本玩家指挥的角色。服务器按入队编号校验请求，所属玩家通过复制刷新。
	UPROPERTY(ReplicatedUsing=OnRep_Members)
	TArray<FAOTeamMember> Members;

	// 下一次入队使用的编号。只在服务器分配，初始成员仍从零开始。
	int32 NextMemberId = 0;

	// 本玩家发出的最后一个工作编号。移除工作不回收编号。
	int32 LastId = 0;

	// 初次占有角色时读取关卡提供的队伍，后续换人保留原队。
	UFUNCTION()
	void SpawnAllies(APawn* Previous, APawn* Player);

	// 位置变化时重选目标，地点删除时一并清理重复引用。
	void MarkerChanged(int32 Id);

	// 同步完成后让本地界面重新读取当前队伍。
	UFUNCTION()
	void OnRep_Members();
};
