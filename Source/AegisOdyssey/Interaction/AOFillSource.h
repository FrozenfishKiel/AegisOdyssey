#pragma once

#include "Engine/StaticMeshActor.h"
#include "AegisOdyssey/Interaction/InteractableTarget.h"
#include "AOFillSource.generated.h"

class UAOInventoryItemDefinition;

// 可直接装填手持容器的场景来源。操作当场结算，装不下时原容器仍在手中。
UCLASS()
class AEGISODYSSEY_API AAOFillSource : public AStaticMeshActor, public IInteractableTarget
{
	GENERATED_BODY()

public:
	// 装满后得到的消耗品。关卡指定产物，来源从其消耗片段读取要用的空容器，保证装填与饮用可逆。
	UPROPERTY(EditAnywhere, Category="Interaction")
	TSubclassOf<UAOInventoryItemDefinition> Product;

	// 根据手中物品提供装填操作，缺少容器时告知玩家需要拿起什么。
	virtual void GatherInteractionOptions(FInteractionOptionBuilder& Builder) override;
	// 在服务端用手中一件空容器换一件产物，物品不符或库存拒绝时不提交。
	virtual bool ExecuteInteraction(const FGameplayTag& EventTag, const FGameplayEventData& EventData) override;

private:
	// 返回产物用完后留下的容器类型。缺少对应的消耗配置时不能装填。
	TSubclassOf<UAOInventoryItemDefinition> GetContainerType() const;
};
