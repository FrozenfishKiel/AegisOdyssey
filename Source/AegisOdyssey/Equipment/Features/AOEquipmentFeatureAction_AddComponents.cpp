#include "AegisOdyssey/Equipment/Features/AOEquipmentFeatureAction_AddComponents.h"

#include "AegisOdyssey/Equipment/AOEquipmentInstance.h"
#include "AegisOdyssey/StateTree/AOStateTreeComponentBase.h"
#include "Components/ActorComponent.h"
#include "GameFramework/Actor.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AOEquipmentFeatureAction_AddComponents)

void UAOEquipmentFeatureAction_AddComponents::ActivateForEquipment(UAOEquipmentInstance* EquipmentInstance, AActor* TargetActor, FAOEquipmentFeatureActionRuntimeData& RuntimeData) const
{
	// 装备与角色都在场时，先按定义筛选本端要授予的组件，跳过无法加载的配置。
	if (EquipmentInstance == nullptr || TargetActor == nullptr)
	{
		return;
	}

	for (const FAOEquipmentFeatureComponentEntry& Entry : ComponentList)
	{
		if (!ShouldApplyToActor(TargetActor, Entry.bClientComponent, Entry.bServerComponent))
		{
			continue;
		}

		UClass* ComponentClass = Entry.ComponentClass.LoadSynchronous();
		if (ComponentClass == nullptr)
		{
			continue;
		}

		// 手持物通知和组件复制到达的先后顺序不固定。由服务器授予且会复制的组件只在权威端创建，
		// 否则客户端会多出一棵订阅输入的动作树。仅客户端授予的组件仍按定义在本地创建。
		if (!TargetActor->HasAuthority() && Entry.bServerComponent && ComponentClass->GetDefaultObject<UActorComponent>()->GetIsReplicated())
		{
			continue;
		}

		const EGameFrameworkAddComponentFlags AdditionFlags = static_cast<EGameFrameworkAddComponentFlags>(Entry.AdditionFlags);
		if (!CanAddComponent(TargetActor, ComponentClass, AdditionFlags))
		{
			continue;
		}

		// 通过重复检查后只记录本次实际添加的组件。已经开局的角色需要补启动尚未运行的装备树。
		if (UActorComponent* AddedComponent = TargetActor->AddComponentByClass(ComponentClass, false, FTransform::Identity, false))
		{
			RuntimeData.AddedComponents.Add(AddedComponent);

			if (TargetActor->HasActorBegunPlay())
			{
				if (UAOStateTreeComponentBase* AddedStateTreeComponent = Cast<UAOStateTreeComponentBase>(AddedComponent))
				{
					if (!AddedStateTreeComponent->IsRunning() && AddedStateTreeComponent->GetStateTreeAsset() != nullptr)
					{
						AddedStateTreeComponent->RestartLogic();
					}
				}
			}
		}
	}
}

void UAOEquipmentFeatureAction_AddComponents::DeactivateForEquipment(UAOEquipmentInstance* EquipmentInstance, AActor* TargetActor, FAOEquipmentFeatureActionRuntimeData& RuntimeData) const
{
	if (EquipmentInstance == nullptr || TargetActor == nullptr)
	{
		RuntimeData.Reset();
		return;
	}

	for (UActorComponent* AddedComponent : RuntimeData.AddedComponents)
	{
		if (AddedComponent != nullptr)
		{
			AddedComponent->DestroyComponent();
		}
	}

	RuntimeData.Reset();
}

bool UAOEquipmentFeatureAction_AddComponents::CanAddComponent(AActor* TargetActor, UClass* ComponentClass, EGameFrameworkAddComponentFlags AdditionFlags) const
{
	if (TargetActor == nullptr || ComponentClass == nullptr)
	{
		return false;
	}

	TInlineComponentArray<UActorComponent*> ExistingComponents(TargetActor);
	for (UActorComponent* ExistingComponent : ExistingComponents)
	{
		if (ExistingComponent == nullptr)
		{
			continue;
		}

		if (EnumHasAnyFlags(AdditionFlags, EGameFrameworkAddComponentFlags::AddUnique) && ExistingComponent->GetClass() == ComponentClass)
		{
			return false;
		}

		if (EnumHasAnyFlags(AdditionFlags, EGameFrameworkAddComponentFlags::AddIfNotChild) && ExistingComponent->IsA(ComponentClass))
		{
			return false;
		}
	}

	return true;
}
