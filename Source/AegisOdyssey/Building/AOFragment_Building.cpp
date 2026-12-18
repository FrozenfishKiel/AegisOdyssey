#include "AOFragment_Building.h"
#include "AOBuildingPlacementComponent.h"
#include "GameFramework/Pawn.h"

UAOBuildingItemInstance::UAOBuildingItemInstance()
{
	// 快捷栏和背包的使用入口都按手持生命周期通知同一个实例。
	QuickBarUse = EAOQuickBarUse::Held;
}

void UAOBuildingItemInstance::BeginHeldUse(APawn* UserPawn)
{
	// 先派发原有手持通知，再只为拥有本地输入的玩家启动预览。
	Super::BeginHeldUse(UserPawn);
	if (UserPawn && UserPawn->IsLocallyControlled() && UserPawn->IsPlayerControlled())
	{
		if (auto* Placement = UserPawn->FindComponentByClass<UAOBuildingPlacementComponent>())
		{
			Placement->BeginPreview(this);
		}
	}
}

void UAOBuildingItemInstance::EndHeldUse(APawn* UserPawn)
{
	// 复制通知也会在观察者执行；没有创建预览的组件无需清理。
	if (UserPawn)
	{
		if (auto* Placement = UserPawn->FindComponentByClass<UAOBuildingPlacementComponent>())
		{
			Placement->EndPreview();
		}
	}
	Super::EndHeldUse(UserPawn);
}
