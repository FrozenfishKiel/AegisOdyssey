#include "STT_SendCombatCommand.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "AegisOdyssey/Character/AOExtPawnComponent.h"
#include "AegisOdyssey/Character/AOHeroComponent.h"
#include "AIController.h"
#include "GameFramework/Character.h"
#include "STT_CalculatePlanarDirection.h"
#include "AegisOdyssey/AOGameplayTags.h"
#include "AegisOdyssey/Character/Enemies/AI/Decision/AOAIDecisionComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"
#include "GameplayAbilitySpec.h"
#include "StateTreeExecutionContext.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(STT_SendCombatCommand)

// 重置本次输入状态，按等待方式采集能力句柄，再通过共享入口发送输入。
EStateTreeRunStatus FSTT_SendCombatCommand::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& InstanceData = Context.GetInstanceData(*this);
	InstanceData.RemainingRollPresses = 0;
	InstanceData.bCommandSent = false;
	InstanceData.bTimedOut = false;
	InstanceData.bObservedAbilityActivation = false;
	InstanceData.bFinishedWithoutActivation = false;
	InstanceData.ElapsedWaitTime = 0.0f;
	InstanceData.AbilitySystemComponent = nullptr;
	InstanceData.MatchingAbilitySpecHandles.Reset();
	InstanceData.ActiveAbilitySpecHandlesBeforeCommand.Reset();
	InstanceData.ObservedAbilitySpecHandle = FGameplayAbilitySpecHandle();
	InstanceData.EnterWorldTimeSeconds = GetCurrentWorldTimeSeconds(Context);

	if (!InstanceData.InputTag.IsValid())
	{
		UE_LOG(LogStateTree, Warning, TEXT("FSTT_SendCombatCommand::EnterState: InputTag is invalid."));
		return EStateTreeRunStatus::Failed;
	}

	AActor* CommandTarget = ResolveCommandTarget(Context);
	if (CommandTarget == nullptr)
	{
		UE_LOG(LogStateTree, Warning, TEXT("FSTT_SendCombatCommand::EnterState: Failed to resolve command target."));
		return EStateTreeRunStatus::Failed;
	}

	if (InstanceData.InputTag == AOGameplayTags::Input_Roll && InstanceData.InputType != EInputType::Release)
	{
		const auto* Decision = UAOAIDecisionComponent::FindAIDecisionComponent(CommandTarget);
		if (Decision && Decision->GetIntentRuntimeStates().Contains(AOGameplayTags::AI_Intent_Roll)
			&& (!Decision->CanPressRoll(InstanceData.EnterWorldTimeSeconds) || !Decision->MatchesCurrentDecisionTag(AOGameplayTags::AI_Intent_Roll)))
		{
			return EStateTreeRunStatus::Failed;
		}
		if (Decision && Decision->GetCombatFacts().EscapeAttacker)
		{
			InstanceData.RemainingRollPresses = FMath::Clamp(InstanceData.RollRetryCount, 0, 8);
			InstanceData.NextRollPress = InstanceData.EnterWorldTimeSeconds + FMath::Max(0.05f, InstanceData.RollRetryInterval);
		}
	}
	// 旧的普攻意图可能仍在排队。到了真正按键时已经看见武器压近，就把这次出手机会交回决策。
	if (InstanceData.InputTag == AOGameplayTags::Input_LightAttack && InstanceData.InputType != EInputType::Release)
	{
		const UAOAIDecisionComponent* Decision = UAOAIDecisionComponent::FindAIDecisionComponent(CommandTarget);
		if (Decision && Decision->GetCombatFacts().WeaponThreat.ContactSeconds >= 0.0f)
		{
			UE_LOG(LogStateTree, Verbose, TEXT("Light attack withheld on approaching weapon: %s"), *CommandTarget->GetName());
			return EStateTreeRunStatus::Failed;
		}
	}

	// 只有真的要观察“能力激活/结束状态”的等待模式，才需要依赖 ASC。
	// 新增的 WaitFixedDuration 是给技能输入窗口用的，
	// 它只关心命令是否发出，不应该因为观察不到能力生命周期就失败。
	const bool bRequiresAbilityObservation =
		InstanceData.WaitMode == ESTTCommandWaitMode::WaitForActivation ||
		InstanceData.WaitMode == ESTTCommandWaitMode::WaitForCompletion ||
		InstanceData.WaitMode == ESTTCommandWaitMode::WaitForCompletionIfActivated;

	if (bRequiresAbilityObservation)
	{
		InstanceData.AbilitySystemComponent = ResolveAbilitySystemComponent(CommandTarget);
		if (InstanceData.AbilitySystemComponent == nullptr)
		{
			UE_LOG(LogStateTree, Warning, TEXT("FSTT_SendCombatCommand::EnterState: No AbilitySystemComponent found on %s while waiting for command %s."),
				*GetNameSafe(CommandTarget),
				*InstanceData.InputTag.ToString());
			return EStateTreeRunStatus::Failed;
		}

		GatherMatchingAbilitySpecHandles(*InstanceData.AbilitySystemComponent, InstanceData);
		if (InstanceData.MatchingAbilitySpecHandles.IsEmpty())
		{
			if (InstanceData.WaitMode == ESTTCommandWaitMode::WaitForCompletionIfActivated)
			{
				InstanceData.bFinishedWithoutActivation = true;
				InstanceData.bCommandSent = SendCombatCommand(CommandTarget, InstanceData.InputTag, InstanceData.InputType);
				return InstanceData.bCommandSent ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Failed;
			}

			UE_LOG(LogStateTree, Warning, TEXT("FSTT_SendCombatCommand::EnterState: No ability specs matched input %s on %s."),
				*InstanceData.InputTag.ToString(),
				*GetNameSafe(CommandTarget));
			return EStateTreeRunStatus::Failed;
		}
	}

	InstanceData.bCommandSent = SendCombatCommand(CommandTarget, InstanceData.InputTag, InstanceData.InputType);
	if (!InstanceData.bCommandSent)
	{
		UE_LOG(LogStateTree, Warning, TEXT("FSTT_SendCombatCommand::EnterState: Failed to route combat command %s (%d) on %s."),
			*InstanceData.InputTag.ToString(),
			static_cast<int32>(InstanceData.InputType.GetValue()),
			*GetNameSafe(CommandTarget));
		return EStateTreeRunStatus::Failed;
	}

	UE_LOG(LogStateTree, Log, TEXT("FSTT_SendCombatCommand::EnterState: Injected combat command %s (%d) on %s."),
		*InstanceData.InputTag.ToString(),
		static_cast<int32>(InstanceData.InputType.GetValue()),
		*GetNameSafe(CommandTarget));

	if (InstanceData.RemainingRollPresses > 0)
	{
		return EStateTreeRunStatus::Running;
	}
	if (InstanceData.WaitMode == ESTTCommandWaitMode::None)
	{
		return EStateTreeRunStatus::Succeeded;
	}

	// 这是这次专门补给技能输入链的正式行为：
	// 命令发出后，只固定维持一个短输入窗口，
	// 然后继续往下走，不再关心技能是否仍在执行。
	if (InstanceData.WaitMode == ESTTCommandWaitMode::WaitFixedDuration)
	{
		if (InstanceData.FixedWaitSeconds <= 0.0f)
		{
			return EStateTreeRunStatus::Succeeded;
		}

		return EStateTreeRunStatus::Running;
	}

	if (FGameplayAbilitySpec* ActiveAbilitySpec = FindNewlyActivatedAbility(*InstanceData.AbilitySystemComponent, InstanceData.MatchingAbilitySpecHandles, InstanceData.ActiveAbilitySpecHandlesBeforeCommand))
	{
		InstanceData.ObservedAbilitySpecHandle = ActiveAbilitySpec->Handle;
		InstanceData.bObservedAbilityActivation = true;
		if (InstanceData.WaitMode == ESTTCommandWaitMode::WaitForActivation)
		{
			return EStateTreeRunStatus::Succeeded;
		}
	}

	return EStateTreeRunStatus::Running;
}

// 普通输入沿原等待模式观察能力。受压闪避在有限时间内重新按键，每次复核来袭、动作是否已启动和退路。
EStateTreeRunStatus FSTT_SendCombatCommand::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	FInstanceDataType& InstanceData = Context.GetInstanceData(*this);
	if (InstanceData.RemainingRollPresses > 0)
	{
		auto* Character = Cast<ACharacter>(ResolveCommandTarget(Context));
		auto* Decision = UAOAIDecisionComponent::FindAIDecisionComponent(Character);
		const float Now = GetCurrentWorldTimeSeconds(Context);
		if (!Decision || !Decision->GetCombatFacts().EscapeAttacker || !Decision->CanPressRoll(Now)
			|| !Decision->MatchesCurrentDecisionTag(AOGameplayTags::AI_Intent_Roll))
		{
			return EStateTreeRunStatus::Succeeded;
		}
		if (Now < InstanceData.NextRollPress)
		{
			return EStateTreeRunStatus::Running;
		}
		FVector Direction;
		if (!Decision->GetPendingActionDirection(Direction) ||
			!FSTT_CalculatePlanarDirection::FindEscapeDirection(Character, Decision->GetPendingEscapeProbeDistance(), Direction))
		{
			Decision->ClearPendingActionDirection();
			return EStateTreeRunStatus::Failed;
		}
		Decision->SetPendingActionDirection(Direction, Decision->GetPendingEscapeProbeDistance());
		InstanceData.NextRollPress = Now + FMath::Max(0.05f, InstanceData.RollRetryInterval);
		--InstanceData.RemainingRollPresses;
		SendCombatCommand(Character, InstanceData.InputTag, InstanceData.InputType);
		UE_LOG(LogStateTree, Log, TEXT("[EscapeRoll] %s retry remaining=%d"), *Character->GetName(), InstanceData.RemainingRollPresses);
		return InstanceData.RemainingRollPresses ? EStateTreeRunStatus::Running : EStateTreeRunStatus::Succeeded;
	}
	if (InstanceData.WaitMode == ESTTCommandWaitMode::None)
	{
		return EStateTreeRunStatus::Succeeded;
	}

	if (InstanceData.WaitMode == ESTTCommandWaitMode::WaitFixedDuration)
	{
		const float CurrentWorldTimeSeconds = GetCurrentWorldTimeSeconds(Context);
		if (CurrentWorldTimeSeconds >= 0.0f && InstanceData.EnterWorldTimeSeconds >= 0.0f)
		{
			InstanceData.ElapsedWaitTime = CurrentWorldTimeSeconds - InstanceData.EnterWorldTimeSeconds;
		}
		else
		{
			InstanceData.ElapsedWaitTime += DeltaTime;
		}

		return InstanceData.ElapsedWaitTime >= InstanceData.FixedWaitSeconds
			? EStateTreeRunStatus::Succeeded
			: EStateTreeRunStatus::Running;
	}

	if (InstanceData.AbilitySystemComponent == nullptr)
	{
		return EStateTreeRunStatus::Failed;
	}

	const float CurrentWorldTimeSeconds = GetCurrentWorldTimeSeconds(Context);
	if (CurrentWorldTimeSeconds >= 0.0f && InstanceData.EnterWorldTimeSeconds >= 0.0f)
	{
		InstanceData.ElapsedWaitTime = CurrentWorldTimeSeconds - InstanceData.EnterWorldTimeSeconds;
	}
	else
	{
		InstanceData.ElapsedWaitTime += DeltaTime;
	}

	// 把那些“发送命令前就已经激活，但现在已经结束”的 Spec 从旧快照里剔掉。
	// 这样后面继续找“新激活能力”时，旧快照才能保持准确。
	for (int32 HandleIndex = InstanceData.ActiveAbilitySpecHandlesBeforeCommand.Num() - 1; HandleIndex >= 0; --HandleIndex)
	{
		const FGameplayAbilitySpecHandle Handle = InstanceData.ActiveAbilitySpecHandlesBeforeCommand[HandleIndex];
		const FGameplayAbilitySpec* AbilitySpec = InstanceData.AbilitySystemComponent->FindAbilitySpecFromHandle(Handle);
		if (AbilitySpec == nullptr || !AbilitySpec->IsActive())
		{
			InstanceData.ActiveAbilitySpecHandlesBeforeCommand.RemoveAtSwap(HandleIndex);
		}
	}

	if (!InstanceData.bObservedAbilityActivation)
	{
		if (FGameplayAbilitySpec* ActiveAbilitySpec = FindNewlyActivatedAbility(*InstanceData.AbilitySystemComponent, InstanceData.MatchingAbilitySpecHandles, InstanceData.ActiveAbilitySpecHandlesBeforeCommand))
		{
			InstanceData.ObservedAbilitySpecHandle = ActiveAbilitySpec->Handle;
			InstanceData.bObservedAbilityActivation = true;
			if (InstanceData.WaitMode == ESTTCommandWaitMode::WaitForActivation)
			{
				return EStateTreeRunStatus::Succeeded;
			}
		}
		else
		{
			if (InstanceData.ActivationTimeoutSeconds > 0.0f && InstanceData.ElapsedWaitTime >= InstanceData.ActivationTimeoutSeconds)
			{
				if (InstanceData.WaitMode == ESTTCommandWaitMode::WaitForCompletionIfActivated)
				{
					InstanceData.bFinishedWithoutActivation = true;
					return EStateTreeRunStatus::Succeeded;
				}

				InstanceData.bTimedOut = true;
				return EStateTreeRunStatus::Failed;
			}

			return EStateTreeRunStatus::Running;
		}
	}

	if (InstanceData.WaitMode == ESTTCommandWaitMode::WaitForActivation)
	{
		return EStateTreeRunStatus::Succeeded;
	}

	FGameplayAbilitySpec* ObservedAbilitySpec = InstanceData.AbilitySystemComponent->FindAbilitySpecFromHandle(InstanceData.ObservedAbilitySpecHandle);
	if (ObservedAbilitySpec == nullptr || !ObservedAbilitySpec->IsActive())
	{
		return EStateTreeRunStatus::Succeeded;
	}

	if (InstanceData.CompletionTimeoutSeconds > 0.0f && InstanceData.ElapsedWaitTime >= InstanceData.CompletionTimeoutSeconds)
	{
		InstanceData.bTimedOut = true;
		return EStateTreeRunStatus::Failed;
	}

	return EStateTreeRunStatus::Running;
}

// 配置了释放时，正常完成和被打断都会向当前角色的共享输入入口释放已发送的按键请求。
void FSTT_SendCombatCommand::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (Data.bReleaseInputOnExit && Data.bCommandSent && Data.InputType != EInputType::Release)
	{
		SendCombatCommand(ResolveCommandTarget(Context), Data.InputTag, EInputType::Release);
	}
}

AActor* FSTT_SendCombatCommand::ResolveCommandTarget(const FStateTreeExecutionContext& Context) const
{
	AActor* OwnerActor = Cast<AActor>(Context.GetOwner());
	if (OwnerActor == nullptr)
	{
		return nullptr;
	}

	if (AAIController* AIController = Cast<AAIController>(OwnerActor))
	{
		return AIController->GetPawn();
	}

	if (APawn* OwnerPawn = Cast<APawn>(OwnerActor))
	{
		return OwnerPawn;
	}

	return OwnerActor;
}

bool FSTT_SendCombatCommand::SendCombatCommand(AActor* CommandTarget, const FGameplayTag& InputTag, TEnumAsByte<EInputType> InputType) const
{
	if (CommandTarget == nullptr || !InputTag.IsValid())
	{
		return false;
	}

	// StateTree 这里也坚持只走 HeroComponent 这一条统一分发口。
	// 后面的技能系统或其他监听者自己决定要不要响应这次输入，
	// 不在这里做额外分流。
	if (UAOHeroComponent* HeroComponent = UAOHeroComponent::FindHeroComponent(CommandTarget))
	{
		return HeroComponent->InjectAbilityInputCommand(InputTag, InputType);
	}

	return false;
}

UAbilitySystemComponent* FSTT_SendCombatCommand::ResolveAbilitySystemComponent(AActor* CommandTarget) const
{
	// 这个项目里更稳定、更长期的 ASC 归属通常在 PlayerState 上。
	// Pawn 更多只是 Avatar，真正更持久、更利于复制的拥有者往往是 PlayerState。
	if (const APlayerState* PlayerState = Cast<APlayerState>(CommandTarget))
	{
		if (UAbilitySystemComponent* AbilitySystemComponent = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(const_cast<APlayerState*>(PlayerState)))
		{
			return AbilitySystemComponent;
		}
	}

	if (const APawn* Pawn = Cast<APawn>(CommandTarget))
	{
		if (APlayerState* PlayerState = Pawn->GetPlayerState())
		{
			if (UAbilitySystemComponent* AbilitySystemComponent = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(PlayerState))
			{
				return AbilitySystemComponent;
			}
		}
	}

	if (const AController* Controller = Cast<AController>(CommandTarget))
	{
		if (APlayerState* PlayerState = Controller->PlayerState)
		{
			if (UAbilitySystemComponent* AbilitySystemComponent = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(PlayerState))
			{
				return AbilitySystemComponent;
			}
		}
	}

	if (const UAOExtPawnComponent* PawnExtComponent = UAOExtPawnComponent::FindAOExtPawnComponent(CommandTarget))
	{
		if (UAbilitySystemComponent* AbilitySystemComponent = PawnExtComponent->GetAbilitySystemComponent())
		{
			return AbilitySystemComponent;
		}
	}

	return CommandTarget ? UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(CommandTarget) : nullptr;
}

// 记录符合配置的能力，以及命令送出前就已激活的子集，供后续判断是否实际启动了新动作。
void FSTT_SendCombatCommand::GatherMatchingAbilitySpecHandles(const UAbilitySystemComponent& AbilitySystemComponent, FInstanceDataType& Data) const
{
	for (const FGameplayAbilitySpec& AbilitySpec : AbilitySystemComponent.GetActivatableAbilities())
	{
		if (AbilitySpec.Ability == nullptr)
		{
			continue;
		}

		const bool bMatches = Data.AbilityClassToObserve
			? AbilitySpec.Ability->IsA(Data.AbilityClassToObserve)
			: AbilitySpec.GetDynamicSpecSourceTags().HasTagExact(Data.InputTag);
		if (!bMatches)
		{
			continue;
		}

		Data.MatchingAbilitySpecHandles.Add(AbilitySpec.Handle);
		if (AbilitySpec.IsActive())
		{
			Data.ActiveAbilitySpecHandlesBeforeCommand.Add(AbilitySpec.Handle);
		}
	}
}

FGameplayAbilitySpec* FSTT_SendCombatCommand::FindNewlyActivatedAbility(const UAbilitySystemComponent& AbilitySystemComponent, const TArray<FGameplayAbilitySpecHandle>& MatchingHandles, const TArray<FGameplayAbilitySpecHandle>& PreviouslyActiveHandles) const
{
	// 这里说的“新激活”并不是指新建了一个 Handle，
	// 而是指它现在处于 Active，但发送命令之前并不在旧激活快照里。
	for (const FGameplayAbilitySpecHandle& Handle : MatchingHandles)
	{
		FGameplayAbilitySpec* AbilitySpec = AbilitySystemComponent.FindAbilitySpecFromHandle(Handle);
		if (AbilitySpec == nullptr || !AbilitySpec->IsActive())
		{
			continue;
		}

		if (PreviouslyActiveHandles.Contains(Handle))
		{
			continue;
		}

		return AbilitySpec;
	}

	return nullptr;
}

float FSTT_SendCombatCommand::GetCurrentWorldTimeSeconds(const FStateTreeExecutionContext& Context) const
{
	if (AActor* OwnerActor = Cast<AActor>(Context.GetOwner()))
	{
		if (const UWorld* World = OwnerActor->GetWorld())
		{
			return World->GetTimeSeconds();
		}
	}

	return -1.0f;
}
