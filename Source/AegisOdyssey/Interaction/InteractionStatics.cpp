// Fill out your copyright notice in the Description page of Project Settings.


#include "InteractionStatics.h"
#include "NativeGameplayTags.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(InteractionStatics)

UInteractionStatics::UInteractionStatics()
{
}

AActor* UInteractionStatics::GetActorFromInteractableTarget(TScriptInterface<IInteractableTarget> InteractableTarget)
{
	if (UObject* Object = InteractableTarget.GetObject())
	{
		if (AActor* ActorRef = Cast<AActor>(Object))
		{
			return ActorRef;
		}

		if (UActorComponent* ActorComp = Cast<UActorComponent>(Object))
		{
			return ActorComp->GetOwner();
		}

		unimplemented();
	}

	return nullptr;
}

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_OpenInventory, "Interaction.OpenInventory");

FGameplayTag UInteractionStatics::GetContainerAction(const FInteractionOption& Option)
{
	// 既有蓝图只有打开会话一项。仅补缺省配置，不回写资产或依赖本地化文案。
	return Option.ActionTag.IsValid() ? Option.ActionTag : TAG_OpenInventory.GetTag();
}

const FInteractionOption* UInteractionStatics::FindContainerAction(const TArray<FInteractionOption>& Options, FGameplayTag Action)
{
	// 原配置仍提供会话类，绝不把玩家列表的位置当成对象里的数组下标。
	return Options.FindByPredicate([Action](const auto& Option) { return GetContainerAction(Option) == Action; });
}

TScriptInterface<IInteractableTarget> UInteractionStatics::ResolveInteractableTarget(AActor* TargetActor, FName TargetComponentName)
{
	if (!TargetActor)
	{
		return TScriptInterface<IInteractableTarget>();
	}

	// 请求指明了组件时只认该组件。组件消失后不得把同一条请求改交给它的宿主。
	if (TargetComponentName != NAME_None)
	{
		TArray<UActorComponent*> ActorComponents;
		TargetActor->GetComponents(ActorComponents);
		for (UActorComponent* ActorComponent : ActorComponents)
		{
			if (!ActorComponent || ActorComponent->GetFName() != TargetComponentName)
			{
				continue;
			}

			TScriptInterface<IInteractableTarget> InteractableComponent(ActorComponent);
			if (InteractableComponent)
			{
				return InteractableComponent;
			}
		}
		return {};
	}

	TScriptInterface<IInteractableTarget> InteractableActor(TargetActor);
	return InteractableActor;
}
