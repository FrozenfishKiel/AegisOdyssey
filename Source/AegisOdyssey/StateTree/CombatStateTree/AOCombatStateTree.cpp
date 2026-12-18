// Fill out your copyright notice in the Description page of Project Settings.


#include "AOCombatStateTree.h"

#include "AegisOdyssey/Character/AOHeroComponent.h"
#include "AegisOdyssey/Character/AOInputBufferComponent.h"
#include "AegisOdyssey/AOGameplayTags.h"
#include "AegisOdyssey/AOStateTags.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "Abilities/GameplayAbility.h"
#include "StateTreeEvents.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AOCombatStateTree)

UAOCombatStateTree::UAOCombatStateTree()
{
	PrimaryComponentTick.bCanEverTick = true;
	bWantsInitializeComponent = true;
	bStartLogicAutomatically = true;
}

void UAOCombatStateTree::BeginPlay()
{
	Super::BeginPlay();
}

void UAOCombatStateTree::TickComponent(float DeltaTime, ELevelTick TickType,
                                       FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
}

void UAOCombatStateTree::OnRegister()
{
	Super::OnRegister();
}

void UAOCombatStateTree::InitializeComponent()
{
	Super::InitializeComponent();

	if (GetStateTreeAsset() == nullptr)
	{
		UE_LOG(LogStateTree, Warning, TEXT("%s has no StateTree asset configured on the component template."), *GetPathName());
	}

	if (UAOHeroComponent* HeroComponent = UAOHeroComponent::FindHeroComponent(GetOwner()))
	{
		OnPressInputLoadHandle = HeroComponent->OnPressInputLoad.Add(FOnPressInputLoad::FDelegate::CreateUObject(this,&ThisClass::CallStateTreeToSentEvent));
		OnReleaseInputLoadHandle = HeroComponent->OnReleaseInputLoad.Add(FOnReleaseInputLoad::FDelegate::CreateUObject(this,&ThisClass::CallStateTreeToSentEvent));
		OnStartInputLoadHandle = HeroComponent->OnStartInputLoad.Add(FOnStartInputLoad::FDelegate::CreateUObject(this,&ThisClass::CallStateTreeToSentEvent));
	}
	if (UAOInputBufferComponent* InputBufferComponent = UAOInputBufferComponent::FindOInputBufferComponent(GetOwner()))
	{
		OnPressInputBufferHandle = InputBufferComponent->OnPressInputBuffer.Add(FOnPressInputBuffer::FDelegate::CreateUObject(this,&ThisClass::CallStateTreeToSentEvent));
		OnStartInputBufferHandle = InputBufferComponent->OnStartInputBuffer.Add(FOnStartInputBuffer::FDelegate::CreateUObject(this,&ThisClass::CallStateTreeToSentEvent));
		OnReleaseInputBufferHandle = InputBufferComponent->OnReleaseInputBuffer.Add(FOnStartInputBuffer::FDelegate::CreateUObject(this,&ThisClass::CallStateTreeToSentEvent));
	}
}

void UAOCombatStateTree::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Super::EndPlay(EndPlayReason);
	if (UAOHeroComponent* HeroComponent = UAOHeroComponent::FindHeroComponent(GetOwner()))
	{
		if (OnPressInputLoadHandle.IsValid())
		{
			HeroComponent->OnPressInputLoad.Remove(OnPressInputLoadHandle);

		}
		if (OnReleaseInputLoadHandle.IsValid())
		{
			HeroComponent->OnReleaseInputLoad.Remove(OnReleaseInputLoadHandle);

		}
		if (OnStartInputLoadHandle.IsValid())
		{
			HeroComponent->OnStartInputLoad.Remove(OnStartInputLoadHandle);
		}
	}
	if (UAOInputBufferComponent* InputBufferComponent = UAOInputBufferComponent::FindOInputBufferComponent(GetOwner()))
	{
		if (OnPressInputBufferHandle.IsValid())
		{
			InputBufferComponent->OnPressInputBuffer.Remove(OnPressInputBufferHandle);
		}
		if (OnReleaseInputBufferHandle.IsValid())
		{
			InputBufferComponent->OnReleaseInputBuffer.Remove(OnReleaseInputBufferHandle);
		}
		if (OnStartInputBufferHandle.IsValid())
		{
			InputBufferComponent->OnStartInputBuffer.Remove(OnStartInputBufferHandle);
		}
	}
}

void UAOCombatStateTree::FullReset()
{
	Super::FullReset();
	InstanceData.Reset();
}

// 先区分防御意图：松手由 ASC 通知现有能力收招，持续按住在攻击期间不另起格挡。
// 新的举防请求须先通过现有能力的激活条件；不满足时保留当前树状态，避免先丢失连招再启动失败。
// 其余输入保持原标签和载荷发送，仍由武器配置决定连招、取消和输入窗口。
void UAOCombatStateTree::CallStateTreeToSentEvent(const FGameplayTag InTargetTag, const EInputType InInputType)
{
	if (InTargetTag == AOGameplayTags::Input_Block)
	{
		UAbilitySystemComponent* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(GetOwner());
		if (InInputType == EInputType::Release || !ASC
			|| (InInputType == EInputType::Trigger && ASC->HasMatchingGameplayTag(AOStateTags::State_Combat_Combating)))
		{
			return;
		}
		bool bCanStartDefense = false;
		for (const FGameplayAbilitySpec& Spec : ASC->GetActivatableAbilities())
		{
			if (Spec.Ability && Spec.Ability->GetAssetTags().HasTagExact(InTargetTag) && !Spec.IsActive()
				&& Spec.Ability->CanActivateAbility(Spec.Handle, ASC->AbilityActorInfo.Get()))
			{
				bCanStartDefense = true;
				break;
			}
		}
		if (!bCanStartDefense)
		{
			return;
		}
	}
	UE_LOG(LogStateTree, Verbose, TEXT("CallStateTreeToSentEvent: Tag=%s, InputType=%d"), *InTargetTag.ToString(), (int32)InInputType);
	FStateTreeEvent Event;
	
	FInstancedStruct Payload;
	Payload.InitializeAs<FCombatStateTreeInputEvent>(FCombatStateTreeInputEvent(InTargetTag, InInputType));
	Event.Payload = FConstStructView(Payload);
	Event.Tag = InTargetTag;
	
	SendStateTreeEvent(Event);
	return;
}
