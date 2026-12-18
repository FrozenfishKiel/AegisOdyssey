#include "AT_WaitForInteractableTargets.h"

#include "AegisOdyssey/Interaction/AOInteractionComponent.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AT_WaitForInteractableTargets)

void UAT_WaitForInteractableTargets::UpdateInteractableOptions(const TArray<UObject*>& Targets)
{
	// 首个有效组代表准星优先选择。对象层只查询一次，旧拾取能力不再决定哪些对象能显示。
	TArray<FInteractionOption> Options;
	if (const auto* Interaction = GetAvatarActor()->FindComponentByClass<UAOInteractionComponent>())
	{
		for (UObject* Target : Targets)
			Options.Append(Interaction->QueryOptions(Target));
	}
	if (CurrentOptions != Options)
	{
		CurrentOptions = MoveTemp(Options);
		InteractableObjectsChanged.Broadcast(CurrentOptions);
	}
}
