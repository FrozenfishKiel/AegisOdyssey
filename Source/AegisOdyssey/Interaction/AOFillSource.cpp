#include "AOFillSource.h"

#include "AegisOdyssey/Equipment/AOQuickBarComponent.h"
#include "AegisOdyssey/Inventory/AOInventoryChange.h"
#include "AegisOdyssey/Inventory/AOInventoryItemInstance.h"
#include "AegisOdyssey/Inventory/Fragments/AOFragment_Consumable.h"
#include "NativeGameplayTags.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_FillContainer, "Interaction.FillContainer");

TSubclassOf<UAOInventoryItemDefinition> AAOFillSource::GetContainerType() const
{
	// 直接读取定义，不在水面另配一份空杯类型。没有返还物的消耗品不能反向装填。
	const auto* Definition = Product.GetDefaultObject();
	const auto* Use = Definition ? Definition->FindFragmentByClass<UAOFragment_Consumable>() : nullptr;
	return Use ? Use->ReturnedContainer : nullptr;
}

void AAOFillSource::GatherInteractionOptions(FInteractionOptionBuilder& Builder)
{
	// 先排除配置不全的来源，再用当前手持物决定提示。显示提示不会消耗物品。
	const auto Container = GetContainerType();
	const AActor* User = Builder.GetInstigator();
	const auto* Bar = User ? User->FindComponentByClass<UAOQuickBarComponent>() : nullptr;
	if (!Container || !Bar) return;

	const auto* Held = Bar->GetHeldItem();
	FInteractionOption Option;
	Option.ActionTag = TAG_FillContainer;
	Option.Text = FText::Format(NSLOCTEXT("Interaction", "FillContainer", "装取{0}"), FText::FromName(Product.GetDefaultObject()->DisplayName));
	if (!Held || Held->ItemDef != Container)
		Option.DisabledReason = FText::Format(NSLOCTEXT("Interaction", "NeedContainer", "请拿起{0}"), FText::FromName(Container.GetDefaultObject()->DisplayName));
	Builder.AddInteractionOption(Option);
}

bool AAOFillSource::ExecuteInteraction(const FGameplayTag& Action, const FGameplayEventData& EventData)
{
	// 角色已选定具体来源。到执行时重新核对服务端手持物，避免换格后仍使用旧提示。
	const AActor* User = EventData.Instigator.Get();
	if (!HasAuthority() || !User || Action != TAG_FillContainer) return false;
	const auto* Bar = User->FindComponentByClass<UAOQuickBarComponent>();
	const auto* Held = Bar ? Bar->GetHeldItem() : nullptr;
	const auto Container = GetContainerType();
	if (!Held || !Container || Held->ItemDef != Container) return false;

	// 同时预留扣杯和入包。净重超限或没有目标格时撤回，成功才让两端看到结果。
	FAOInventoryChange Change;
	if (!Bar->ReserveHeldUnit(*Held, Change, Product)) return false;
	Change.Commit();
	return true;
}
