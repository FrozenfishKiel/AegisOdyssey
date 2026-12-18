#include "AOGameplayAbility_Interact.h"

#include "AegisOdyssey/Interaction/AOInteractionComponent.h"
#include "AegisOdyssey/Interaction/InteractionStatics.h"
#include "AegisOdyssey/UI/AOHUD.h"
#include "AegisOdyssey/UI/AOHUDViewModelComponent.h"
#include "AegisOdyssey/UI/AOInteractionList.h"
#include "AegisOdyssey/UI/ViewModel/MVVM_HUD.h"
#include "AegisOdyssey/Player/AOPlayerController.h"
#include "InputAction.h"
#include "AegisOdyssey/AOGameplayTags.h"
#include "AegisOdyssey/Character/AOExtPawnComponent.h"
#include "AegisOdyssey/Character/AOPawnData.h"
#include "AegisOdyssey/Input/AOInputConfig.h"
#include "NativeGameplayTags.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AOGameplayAbility_Interact)

// 原有 GA_BP_Interact_Collect 资产仍序列化此标签。新请求没有旧能力回退路径。
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_Ability_Interaction_Activate, "Ability.Interaction.Activate");

UAOGameplayAbility_Interact::UAOGameplayAbility_Interact(const FObjectInitializer& Initializer)
	: Super(Initializer)
{
	// 继续由原蓝图启动任务和等待按下，避免为一个键再挂第二条执行路径。
	ActivationPolicy = EAOAbilityActivationPolicy::OnSpawn;
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;
}

void UAOGameplayAbility_Interact::UpdateInteractOptions(const TArray<FInteractionOption>& InteractionOptions)
{
	APawn* Avatar = Cast<APawn>(GetAvatarActorFromActorInfo());
	if (!IsValid(Avatar) || !Avatar->IsLocallyControlled() || !Avatar->IsPlayerControlled()) return;
	Interaction = Avatar->FindComponentByClass<UAOInteractionComponent>();
	if (!Interaction.IsValid()) return;

	// 首次发现时把单行物件排在展开组之前。后续只对新对象做这个排序，原有行不因镜头移动换位。
	TArray<UObject*> Order;
	for (const auto& Old : CurrentOptions) Order.AddUnique(Old.InteractableTarget.GetObject());
	TMap<UObject*, int32> Counts;
	for (const auto& Fresh : InteractionOptions) ++Counts.FindOrAdd(Fresh.InteractableTarget.GetObject());
	for (const auto& Fresh : InteractionOptions)
	{
		UObject* Target = Fresh.InteractableTarget.GetObject();
		if (Counts.FindChecked(Target) == 1) Order.AddUnique(Target);
	}
	for (const auto& Fresh : InteractionOptions) Order.AddUnique(Fresh.InteractableTarget.GetObject());
	TArray<FInteractionOption> Sorted;
	Sorted.Reserve(InteractionOptions.Num());
	for (UObject* Target : Order)
	{
		if (!IsValid(Target)) continue;
		const int32 Before = Sorted.Num();
		for (const auto& Option : InteractionOptions)
			if (Option.InteractableTarget.GetObject() == Target && Option.ActionTag.IsValid()) Sorted.Add(Option);
		AActor* Owner = UInteractionStatics::GetActorFromInteractableTarget(TScriptInterface<IInteractableTarget>(Target));
		if (!IsValid(Owner)) continue;
		if (Sorted.Num() > Before)
			Owner->OnDestroyed.AddUniqueDynamic(this, &ThisClass::OnTargetDestroyed);
		else
			Owner->OnDestroyed.RemoveDynamic(this, &ThisClass::OnTargetDestroyed);
	}

	// 目标或操作消失才释放手动选择。禁用原因和显示名变化不影响焦点。
	int32 Next = INDEX_NONE;
	if (CurrentOptions.IsValidIndex(SelectedIndex) && (bManualSelection || Interaction->IsHolding()))
	{
		const auto& Selected = CurrentOptions[SelectedIndex];
		Next = Sorted.IndexOfByPredicate([&Selected](const auto& Option){ return Option.IsSameAction(Selected); });
		if (Next == INDEX_NONE || !Sorted[Next].DisabledReason.IsEmpty()) Interaction->CancelInteraction();
	}
	if (Next == INDEX_NONE)
	{
		bManualSelection = false;
		if (!InteractionOptions.IsEmpty())
			Next = Sorted.IndexOfByPredicate([&](const auto& Option){ return Option.IsSameAction(InteractionOptions[0]); });
	}
	if (Next == SelectedIndex && Sorted == CurrentOptions && List) return;
	SelectedIndex = Next;
	CurrentOptions = MoveTemp(Sorted);
	PublishOptions();
}

bool UAOGameplayAbility_Interact::SelectAdjacent(const AAOPlayerController& Player, FKey Key)
{
	// 只处理当前受控角色的切换键。长按期间锁住选择，其余时候不足两项就交还角色原有映射。
	const bool bNext = Key == EKeys::MouseScrollDown || Key == EKeys::Down;
	if (!bNext && Key != EKeys::MouseScrollUp && Key != EKeys::Up && Key != EKeys::MouseWheelAxis) return false;
	const APawn* Avatar = Player.GetPawn();
	if (!Avatar || !Avatar->InputEnabled() || !Interaction.IsValid() || Interaction->GetOwner() != Avatar
		|| !CurrentOptions.IsValidIndex(SelectedIndex)) return false;
	if (Interaction->IsHolding()) return true;
	if (CurrentOptions.Num() < 2) return false;

	// 同一格滚轮先发滚轮上或下的按下和松开，再发轴值。只在按下时移动一次，轴值也要拦住。
	if (Key == EKeys::MouseWheelAxis) return true;
	// 主动切换即锁定当前选择，允许停在禁用行，首尾继续向外滚动也不交给快捷栏。
	SelectedIndex = FMath::Clamp(SelectedIndex + (bNext ? 1 : -1), 0, CurrentOptions.Num()-1);
	bManualSelection = true;
	PublishOptions();
	return true;
}

void UAOGameplayAbility_Interact::TriggerInteraction()
{
	// 只解析本次选中行，空列表不回退。
	TriggerInteractionByIndex(SelectedIndex);
}

void UAOGameplayAbility_Interact::TriggerInteractionByIndex(int32 OptionIndex)
{
	// 蓝图的等待任务也可能在服务器收到复制事件，远端选择必须由发起客户端明确上送。
	const auto* PC = GetCurrentActorInfo()->PlayerController.Get();
	if (!PC || !PC->IsLocalController() || PC->ShouldShowMouseCursor() || !Interaction.IsValid()
		|| !CurrentOptions.IsValidIndex(OptionIndex)) return;
	const auto& Option = CurrentOptions[OptionIndex];
	if (!Option.DisabledReason.IsEmpty() || Interaction->IsHolding() || (Option.HoldSeconds > 0.f && !InteractInput)) return;
	// 请求可能同步销毁目标并修改列表。调用之后不再使用对数组元素的引用。
	Interaction->RequestInteraction(Option.InteractableTarget.GetObject(), Option.ActionTag, InteractInput);
}

void UAOGameplayAbility_Interact::OnTargetDestroyed(AActor* Target)
{
	// 立即撤销该目标的按住状态和 HUD 引用。后续扫描发现的新袋子需要另一次按下。
	TArray<FInteractionOption> Remaining = CurrentOptions;
	Remaining.RemoveAll([Target](const auto& Option){
		return !IsValid(Option.InteractableTarget.GetObject())
			|| UInteractionStatics::GetActorFromInteractableTarget(Option.InteractableTarget) == Target;
	});
	UpdateInteractOptions(Remaining);
}

void UAOGameplayAbility_Interact::PublishOptions()
{
	// 清空或结束能力时先交还选择输入。只移除本实例的绑定，避免旧角色解绑新角色的列表。
	AAOPlayerController* PC = GetAOPlayerControllerFromActorInfo();
	if (!PC || !PC->IsLocalController()) return;
	if (CurrentOptions.IsEmpty() && PC->TryHandleSelectionInput.IsBoundToObject(this))
	{
		PC->TryHandleSelectionInput.Unbind();
	}
	auto* HUD = AAOHUD::FindHUDOwnedComponent<UAOHUDViewModelComponent>(PC);
	auto* Model = HUD ? HUD->GetHUDMVVM() : nullptr;
	if (!Model) return;
	// 仅在本地列表可用时接入。实际长按仍查询当前角色的交互动作，数字键和其他输入保留原有映射。
	if (!CurrentOptions.IsEmpty() && !PC->TryHandleSelectionInput.IsBoundToObject(this))
	{
		const auto* Extension = UAOExtPawnComponent::FindAOExtPawnComponent(GetAvatarActorFromActorInfo());
		const auto* Data = Extension ? Extension->GetPawnData<UAOPawnData>() : nullptr;
		InteractInput = Data && Data->InputConfig ? Data->InputConfig->FindInputActionForTag(AOGameplayTags::Input_Interact) : nullptr;
		PC->TryHandleSelectionInput.BindUObject(this, &ThisClass::SelectAdjacent);
	}
	// 只有手选或长按的原操作还在时才保留其屏幕位置。用户主动换行时只移动高亮。
	const bool bKeepRow = (bManualSelection || (Interaction.IsValid() && Interaction->IsHolding()))
		&& CurrentOptions.IsValidIndex(SelectedIndex)
		&& CurrentOptions[SelectedIndex].IsSameAction(Model->GetPrimaryInteractionOption());
	Model->SetInteractionOptions(CurrentOptions, SelectedIndex);
	if (!List && !CurrentOptions.IsEmpty())
	{
		List = CreateWidget<UAOInteractionList>(PC, UAOInteractionList::StaticClass());
		List->Observe(Model, Interaction.Get());
		List->AddToPlayerScreen();
	}
	if (List)
	{
		// 先发布完整快照再更新画刷，包括第一次创建和最后一次清空，避免图标落后一帧。
		List->PrepareLayout(bKeepRow, CurrentOptions.IsEmpty() || !bManualSelection);
		List->SetVisibility(CurrentOptions.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}
}

void UAOGameplayAbility_Interact::EndAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility, bool bWasCancelled)
{
	// 先撤销长按和目标监听，再发布空列表交还选择输入，最后移除本次能力创建的控件。
	if (Interaction.IsValid()) Interaction->CancelInteraction();
	Interaction.Reset();
	InteractInput = nullptr;
	for (const auto& Option : CurrentOptions)
		if (AActor* Target = UInteractionStatics::GetActorFromInteractableTarget(Option.InteractableTarget))
			Target->OnDestroyed.RemoveDynamic(this, &ThisClass::OnTargetDestroyed);
	CurrentOptions.Reset();
	SelectedIndex = INDEX_NONE;
	bManualSelection = false;
	PublishOptions();
	if (List) List->RemoveFromParent();
	List = nullptr;
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
