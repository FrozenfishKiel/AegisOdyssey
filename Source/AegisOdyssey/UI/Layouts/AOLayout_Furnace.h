#pragma once

#include "CoreMinimal.h"
#include "AegisOdyssey/UI/AOInteractionSessionWidget.h"
#include "AOLayout_Furnace.generated.h"

class AAOWorkbench;
class UAOContainerSlot;
class UAOInventoryUI;
class UWrapBox;

// 熔炉菜单只接入两区存取。背包、快捷栏和配方列表由各自的 UMG 控件观察原有数据。
UCLASS()
class AEGISODYSSEY_API UAOLayout_Furnace : public UAOInteractionSessionWidget
{
	GENERATED_BODY()

public:
	// 让 CommonUI 在开炉时接管菜单输入。
	UAOLayout_Furnace(const FObjectInitializer& Initializer = FObjectInitializer::Get());

protected:
	// 每个菜单实例只注册一次背包键和返回键。
	virtual void NativeOnInitialized() override;
	// 菜单复用时按当前会话重新接入炉内库存。
	virtual void NativeOnActivated() override;
	// 切换目标后解除上一台炉子的观察并显示新炉子的物品。
	virtual void HandleInteractionSessionChanged(UAOInteractionSessionModel* NewSessionModel) override;
	// 关闭菜单时结束观察，保留炉次。
	virtual void NativeOnDeactivated() override;
	// 从本人的背包或快捷栏拖到炉料区时提交存入请求。
	virtual bool NativeOnDrop(const FGeometry& Geometry, const FDragDropEvent& Event, UDragDropOperation* Operation) override;

private:
	// 让两区监听与当前熔炉配对，传空会清除所有炉内格子。
	void BindFurnace(AAOWorkbench* Furnace);
	// 按收到变更的库存刷新对应区域，格子数量跟随实际容量。
	void RefreshStore(bool bInput);
	// 核对会话和随身来源，只提交投料。取出和选择由工作台与熔炉共用的容器格处理。
	bool Deposit(const UAOInventoryUI* ItemSlot);

	// 炉料存放区由菜单蓝图布置，同时界定背包拖入的范围。
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UWrapBox> FurnaceInput;
	// 成品存放区由菜单蓝图布置，仅从该炉的成品库存读取。
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UWrapBox> FurnaceOutput;
	// 两区共用的容器格样式由菜单蓝图指定，库存容量变化时按需创建。
	UPROPERTY(EditDefaultsOnly, Category = "Furnace")
	TSubclassOf<UAOContainerSlot> SlotClass;
	// 当前订阅的炉子供换炉时退订，菜单不延长建筑寿命。
	TWeakObjectPtr<AAOWorkbench> BoundFurnace;
};
