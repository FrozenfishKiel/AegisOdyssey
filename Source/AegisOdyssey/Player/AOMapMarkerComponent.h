#pragma once

#include "Components/ActorComponent.h"
#include "AOMapMarkerComponent.generated.h"

// 同一玩家本局可反复引用的地点。后续工作各自保存半径，按该玩家标点簿中的标点编号重查位置。
USTRUCT(BlueprintType)
struct AEGISODYSSEY_API FAOMapMarker
{
	GENERATED_BODY()

	// 单行名称的长度上限。地图输入和服务器用同一限制，避免向所属玩家复制任意长度的名称。
	static constexpr int32 MaxLabelLength = 24;

	// 本控制器生命周期内的永久编号。服务器从 1 递增，移动和改名不换号，删除也不回收。
	UPROPERTY(BlueprintReadOnly)
	int32 Id = 0;

	// 服务器按玩家选定的水平坐标找到的地表点，单位厘米。导航能否到达由实际使用者判断。
	UPROPERTY(BlueprintReadOnly)
	FVector Location = FVector::ZeroVector;

	// 玩家给地点起的名字，允许留空或重名。用不随语言翻译的文本复制，保留只改大小写的编辑。
	UPROPERTY(BlueprintReadOnly)
	FText Label;

	// 玩家选择的标记颜色。仅用于地图和列表识别，不决定工作种类、顺序或范围。
	UPROPERTY(BlueprintReadOnly)
	FColor Color = FColor(255, 196, 87);
};

DECLARE_MULTICAST_DELEGATE_OneParam(FAOMapMarkerChanged, int32);

// 每名玩家本局的地点和探索记录。由服务器写入并复制给本人，关闭地图和切换 Pawn 都不丢失。
UCLASS()
class AEGISODYSSEY_API UAOMapMarkerComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	// 配置本人的地图复制和低频探索采样。
	UAOMapMarkerComponent();

	// 探索区块的边长，单位厘米。服务器记录走过的区块，客户端按相同尺寸绘制遮罩并限制浏览中心。
	static constexpr double ChunkSize = 20000.;

	// 将世界平面位置换成区块编号，世界原点位于零号区块中心。
	static FIntPoint ChunkAt(FVector2D Position);

	// 只读查询本局已经探索的区块。读取地形或放置标点不会解锁区块。
	bool IsExplored(FIntPoint Chunk) const { return ExploredChunks.Contains(Chunk); }

	// 将浏览中心限制在已探索区块内或边线上。首个区块还没同步时优先回到角色，地图标点不受此限制。
	FVector2D ClampViewCenter(FVector2D Requested) const;

	// 按创建顺序列出仍有效的标点。调用方保存编号，不能把数组下标当成标点身份。
	UFUNCTION(BlueprintPure, Category="AO|Map")
	const TArray<FAOMapMarker>& GetMarkers() const { return Markers; }

	// 按编号读取当前地点。不存在时返回 false 并清空结果，避免沿用已删除的位置。
	UFUNCTION(BlueprintPure, Category="AO|Map")
	bool TryGetMarker(int32 Id, FAOMapMarker& Marker) const;

	// 两种选点共用的提交入口。编号 0 表示新建，非零只允许修改仍存在的同一地点。
	UFUNCTION(Server, Reliable)
	void ServerSaveMarker(int32 Id, FVector2D Position, const FString& Label, FColor Color);

	// 删除仍存在的地点。重复请求和过期编号不会影响其他标点。
	UFUNCTION(Server, Reliable)
	void ServerDeleteMarker(int32 Id);

	// 服务端变更结果。后续工作系统应订阅并按编号重查，找不到则移除所有引用该编号的工作。
	FAOMapMarkerChanged OnMarkerChanged;

	// 本地地图的列表刷新信号。服务器写完或本人收齐复制后触发，界面从 GetMarkers 读取最新内容。
	FSimpleMulticastDelegate OnListChanged;

	// 只向发起人报告落点失败，界面可保留草稿供再次选择。
	FSimpleMulticastDelegate OnSaveRejected;

	// 限制标点的网络可见范围，其他玩家不能通过复制看到这份地点簿。
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	// 服务器按当前受控角色所在位置扩展探索范围，角色未生成或离开后暂停。
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// 本控制器生命周期内已经开放的区块编号。服务器只追加，所属玩家用它判断地图边界，不随标点增删变化。
	UPROPERTY(Replicated)
	TArray<FIntPoint> ExploredChunks;

	// 本玩家尚未删除的地点，是工作查询和地图显示的唯一来源。只由服务器增删改。
	UPROPERTY(ReplicatedUsing=OnRep_Markers)
	TArray<FAOMapMarker> Markers;

	// 已经分配过的最大编号。只在服务器成功新建后推进，保证旧引用永远不会指向新地点。
	int32 LastId = 0;

	// 玩家收到最新列表后让打开的菜单退出编辑并刷新列表。
	UFUNCTION()
	void OnRep_Markers();

	// 通知本次编辑未写入，服务器保留原有记录。
	UFUNCTION(Client, Reliable)
	void ClientRejectMarker();
};
