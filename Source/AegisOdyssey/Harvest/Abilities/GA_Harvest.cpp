#include "AegisOdyssey/Harvest/Abilities/GA_Harvest.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Abilities/Tasks/AbilityTask_WaitInputRelease.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AegisOdyssey/Character/CombatInterface.h"
#include "AegisOdyssey/Equipment/AOWeaponManagerComponent.h"
#include "GameplayCueManager.h"
#include "AegisOdyssey/AOLogChannels.h"
#include "AegisOdyssey/AOGameplayTags.h"
#include "AegisOdyssey/AOStateTags.h"
#include "AegisOdyssey/AOHarvestCueTags.h"
#include "AegisOdyssey/Harvest/Core/AOHarvestableComponent.h"
#include "AegisOdyssey/Character/AOAllyWork.h"
#include "AegisOdyssey/Harvest/Core/AOHarvestableActor.h"
#include "AegisOdyssey/Harvest/Cue/AOHarvestGameplayCueNotify_Burst.h"
#include "AegisOdyssey/Harvest/Definition/AOHarvestToolDefinition.h"
#include "AegisOdyssey/Harvest/Definition/AOHarvestableDefinition.h"
#include "AegisOdyssey/Harvest/Fragments/AOHarvestToolFragment.h"
#include "AegisOdyssey/Harvest/Core/AOHarvestableTarget.h"
#include "AegisOdyssey/Harvest/Items/AOHarvestToolInstance.h"
#include "AegisOdyssey/Harvest/System/AOHarvestResolver.h"
#include "AegisOdyssey/Inventory/AOInventoryItemDefinition.h"
#include "AegisOdyssey/Inventory/AOInventoryIteminstance.h"
#include "AegisOdyssey/Inventory/AOInventoryStatics.h"
#include "AegisOdyssey/Items/AOItemCatalogTypes.h"
#include "AegisOdyssey/System/AOGameData.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "GameFramework/Actor.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Components/MeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(GA_Harvest)

namespace
{
	const FAOItemCatalogRow* FindItemCatalogRowById(const UDataTable& ItemCatalogDataTable, int32 ItemId)
	{
		if (ItemCatalogDataTable.GetRowStruct() != FAOItemCatalogRow::StaticStruct())
		{
			return nullptr;
		}

		for (const TPair<FName, uint8*>& Pair : ItemCatalogDataTable.GetRowMap())
		{
			const FAOItemCatalogRow* ItemRow = reinterpret_cast<const FAOItemCatalogRow*>(Pair.Value);
			if (ItemRow != nullptr && ItemRow->ItemId == ItemId)
			{
				return ItemRow;
			}
		}

		return nullptr;
	}
}

UGA_Harvest::UGA_Harvest(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetAssetTags(FGameplayTagContainer(AOGameplayTags::Ability_Behavior_InterruptibleByCombat));
	ActivationPolicy = EAOAbilityActivationPolicy::WhileInputActive;
	HarvestHitWindowTag = AOStateTags::State_Harvest_HitWindow;
	Montage = nullptr;
	PlayRate = 1.0f;
	StartSection = NAME_None;
	StartTime = 0.0f;
	bEnableHarvestDebugDraw = false;
	HarvestDebugDrawDuration = 2.0f;
}

bool UGA_Harvest::CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags,
	FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags))
	{
		return false;
	}

	// 角色仍按住工具时可能自动连挥。上一个目标耗尽或开始赶路后，不再允许旧输入启动新动作。
	const auto* Avatar = GetAvatarActorFromActorInfo();
	if (!Avatar) return false;
	const auto* Work = Avatar->FindComponentByClass<UAOAllyWork>();
	return !Work || (Work->bToolHeld && Work->AllowsHit(Work->Target.Get()));
}

void UGA_Harvest::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

	// 只在取得完整请求和蒙太奇后安装输入与采样任务。缺失时直接取消，不沿用上一次挥击的配置。
	if (!ExtractHarvestTargetData(TriggerEventData, CurrentHarvestTargetData))
	{
		UE_LOG(LogAegisOdysseyAbilitySystem, Warning, TEXT("UGA_Harvest::ActivateAbility: Missing valid harvest target data."));
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
		return;
	}

	Montage = CurrentHarvestTargetData.Montage.Get();
	PlayRate = CurrentHarvestTargetData.PlayRate;
	StartSection = CurrentHarvestTargetData.StartSection;
	StartTime = CurrentHarvestTargetData.StartTime;

	if (Montage == nullptr)
	{
		UE_LOG(LogAegisOdysseyAbilitySystem, Warning, TEXT("UGA_Harvest::ActivateAbility: Harvest montage is missing from target data."));
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
		return;
	}

	if (WaitInputReleaseTask)
	{
		WaitInputReleaseTask->EndTask();
		WaitInputReleaseTask = nullptr;
	}

	WaitInputReleaseTask = UAbilityTask_WaitInputRelease::WaitInputRelease(this);
	if (WaitInputReleaseTask)
	{
		WaitInputReleaseTask->OnRelease.AddDynamic(this, &UGA_Harvest::OnInputReleased);
		WaitInputReleaseTask->ReadyForActivation();
	}

	if (!WaitHarvestHitTask)
	{
		WaitHarvestHitTask = UAT_WaitHarvestHit::WaitHarvestHit(this);
		if (WaitHarvestHitTask)
		{
			WaitHarvestHitTask->ReadyForActivation();
		}
	}

	PlayHarvestMontage();
}

void UGA_Harvest::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	// 动画任务可能在取消通知中先结束能力，GAS 随后还会请求结束。已结束或正在结束时跳过重复清理。
	// 先停掉松手、动画和命中监听，再清空命中窗口与工具快照。
	if (!IsActive() || !IsEndAbilityValid(Handle, ActorInfo))
	{
		return;
	}

	if (WaitInputReleaseTask)
	{
		WaitInputReleaseTask->EndTask();
		WaitInputReleaseTask = nullptr;
	}

	if (HarvestMontageTask)
	{
		HarvestMontageTask->EndTask();
		HarvestMontageTask = nullptr;
	}

	if (WaitHarvestHitTask)
	{
		WaitHarvestHitTask->EndTask();
		WaitHarvestHitTask = nullptr;
	}

	ClearHarvestWindowTag();

	CurrentHarvestTargetData = FAOHarvestTargetData();
	Montage = nullptr;
	PlayRate = 1.0f;
	StartSection = NAME_None;
	StartTime = 0.0f;

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UGA_Harvest::OnInputReleased(float TimeHeld)
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

void UGA_Harvest::OnMontageCompleted()
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

void UGA_Harvest::OnMontageBlendedOut()
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

void UGA_Harvest::OnMontageInterrupted()
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
}

void UGA_Harvest::OnMontageCancelled()
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
}

bool UGA_Harvest::ExtractHarvestTargetData(const FGameplayEventData* TriggerEventData, FAOHarvestTargetData& OutTargetData) const
{
	if (TriggerEventData == nullptr)
	{
		return false;
	}

	for (const TSharedPtr<FGameplayAbilityTargetData>& Data : TriggerEventData->TargetData.Data)
	{
		if (!Data.IsValid() || Data->GetScriptStruct() != FAOHarvestTargetData::StaticStruct())
		{
			continue;
		}

		OutTargetData = *static_cast<FAOHarvestTargetData*>(Data.Get());
		return true;
	}

	return false;
}

bool UGA_Harvest::RebuildToolRuntimeContext(FAOHarvestRuntimeContext& InOutRuntimeContext) const
{
	const UAOHarvestToolInstance* ToolInstance = InOutRuntimeContext.ToolInstance.Get();
	const UAOHarvestToolDefinition* ToolDefinition = ToolInstance != nullptr
		? ToolInstance->GetHarvestToolDefinition()
		: InOutRuntimeContext.ToolDefinition.Get();
	const UAOHarvestToolFragment* ToolFragment = ToolInstance != nullptr
		? ToolInstance->GetHarvestToolFragment()
		: (ToolDefinition != nullptr ? ToolDefinition->FindHarvestToolFragment() : nullptr);
	if (ToolDefinition == nullptr || ToolFragment == nullptr)
	{
		return false;
	}

	InOutRuntimeContext.ToolDefinition = ToolDefinition;
	InOutRuntimeContext.ToolFragment = ToolFragment;
	return true;
}

void UGA_Harvest::PlayHarvestMontage()
{
	if (Montage == nullptr)
	{
		UE_LOG(LogAegisOdysseyAbilitySystem, Warning,
			TEXT("UGA_Harvest::PlayHarvestMontage: Montage is not configured in the current harvest request."));
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
		return;
	}

	const FGameplayAbilityActorInfo* ActorInfo = GetCurrentActorInfo();
	UAnimInstance* AnimInstance = ActorInfo ? ActorInfo->GetAnimInstance() : nullptr;
	if (AnimInstance == nullptr)
	{
		UE_LOG(LogAegisOdysseyAbilitySystem, Warning, TEXT("UGA_Harvest::PlayHarvestMontage: AnimInstance is null."));
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
		return;
	}

	if (HarvestMontageTask)
	{
		HarvestMontageTask->EndTask();
		HarvestMontageTask = nullptr;
	}

	// 播放任务管理这一挥的起止。蒙太奇通知控制采集窗口，命中任务在窗内读取工具插槽。
	// 创建失败、播放结束或中途打断都要结束能力，以便解除帧末采样。
	HarvestMontageTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
		this,
		FName("PlayHarvestMontage"),
		Montage,
		PlayRate,
		StartSection,
		true,
		1.0f,
		StartTime,
		false);

	if (HarvestMontageTask == nullptr)
	{
		UE_LOG(LogAegisOdysseyAbilitySystem, Warning,
			TEXT("UGA_Harvest::PlayHarvestMontage: Failed to create montage task."));
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
		return;
	}

	HarvestMontageTask->OnBlendOut.AddDynamic(this, &UGA_Harvest::OnMontageBlendedOut);
	HarvestMontageTask->OnCompleted.AddDynamic(this, &UGA_Harvest::OnMontageCompleted);
	HarvestMontageTask->OnInterrupted.AddDynamic(this, &UGA_Harvest::OnMontageInterrupted);
	HarvestMontageTask->OnCancelled.AddDynamic(this, &UGA_Harvest::OnMontageCancelled);
	HarvestMontageTask->ReadyForActivation();
}

void UGA_Harvest::ClearHarvestWindowTag()
{
	UAbilitySystemComponent* AbilitySystemComponent = GetAbilitySystemComponentFromActorInfo();
	if (AbilitySystemComponent && HarvestHitWindowTag.IsValid())
	{
		AbilitySystemComponent->RemoveLooseGameplayTag(HarvestHitWindowTag);
	}
}

bool UGA_Harvest::ResolveHarvestTargetFromHitContext(FAOHarvestHitContext& InOutHitContext, bool bDrawTrace) const
{
	// 按工具配置的半径扫过一条路径，忽略挥击者自身。只检查首个阻挡物，避免越过它查找资源。
	const UAOHarvestToolFragment* ToolFragment = InOutHitContext.RuntimeContext.ToolFragment.Get();
	AActor* HarvesterActor = InOutHitContext.HarvesterActor.Get();
	UWorld* World = HarvesterActor ? HarvesterActor->GetWorld() : nullptr;
	if (ToolFragment == nullptr || World == nullptr || HarvesterActor == nullptr)
	{
		return false;
	}

	FHitResult HitResult;
	const FAOHarvestHitCheckConfig& HitCheckConfig = ToolFragment->HitCheckConfig;
	TArray<AActor*> ActorsToIgnore;
	ActorsToIgnore.Add(HarvesterActor);
	const EDrawDebugTrace::Type DrawDebugType = bDrawTrace ? EDrawDebugTrace::ForDuration : EDrawDebugTrace::None;
	const bool bHit = UKismetSystemLibrary::SphereTraceSingle(
		World,
		InOutHitContext.TraceStart,
		InOutHitContext.TraceEnd,
		HitCheckConfig.SweepRadius,
		UEngineTypes::ConvertToTraceType(ECC_Visibility),
		false,
		ActorsToIgnore,
		DrawDebugType,
		HitResult,
		true,
		FLinearColor::Yellow,
		FLinearColor::Green,
		HarvestDebugDrawDuration);

	if (!bHit)
	{
		return false;
	}

	AActor* HitActor = HitResult.GetActor();
	if (HitActor == nullptr)
	{
		return false;
	}

	// 委派作业只能结算当前选中的范围内资源。撤单或扫到旁边的树都视作未命中。
	if (auto* Work = HarvesterActor->FindComponentByClass<UAOAllyWork>(); Work && (!Work->bToolHeld || !Work->AllowsHit(HitActor))) return false;
	UAOHarvestableComponent* HarvestableComponent = nullptr;
	if (const AAOHarvestableActor* HarvestableActor = Cast<AAOHarvestableActor>(HitActor))
	{
		HarvestableComponent = HarvestableActor->GetOwnedHarvestableComponent();
	}

	if (HarvestableComponent == nullptr && HitActor->GetClass()->ImplementsInterface(UAOHarvestableTarget::StaticClass()))
	{
		HarvestableComponent = IAOHarvestableTarget::Execute_GetHarvestableComponent(HitActor);
	}

	if (HarvestableComponent == nullptr)
	{
		HarvestableComponent = HitActor->FindComponentByClass<UAOHarvestableComponent>();
	}

	if (HarvestableComponent == nullptr)
	{
		return false;
	}

	// 只有当命中的对象真的暴露了 HarvestableComponent，
	// 它才会被认定为这次采集动作的正式目标。
	InOutHitContext.RuntimeContext.TargetActor = HitActor;
	InOutHitContext.RuntimeContext.TargetComponent = HarvestableComponent;
	InOutHitContext.HitLocation = HitResult.ImpactPoint;
	InOutHitContext.HitNormal = HitResult.ImpactNormal;
	InOutHitContext.bHasHitData = true;
	return true;
}

bool UGA_Harvest::TryResolveHarvestTraceFromMeshComponent(const UMeshComponent* MeshComponent, const FAOHarvestHitCheckConfig& HitCheckConfig,
	FVector& OutTraceStart, FVector& OutTraceEnd, FVector& OutFacingDirection) const
{
	if (MeshComponent == nullptr)
	{
		return false;
	}

	if (!MeshComponent->DoesSocketExist(HitCheckConfig.TraceStartSocketName) || !MeshComponent->DoesSocketExist(HitCheckConfig.TraceEndSocketName))
	{
		return false;
	}

	OutTraceStart = MeshComponent->GetSocketLocation(HitCheckConfig.TraceStartSocketName);
	OutTraceEnd = MeshComponent->GetSocketLocation(HitCheckConfig.TraceEndSocketName);
	OutFacingDirection = (OutTraceEnd - OutTraceStart).GetSafeNormal();
	return !OutFacingDirection.IsNearlyZero();
}

bool UGA_Harvest::ResolveHarvestTraceFromTool(FAOHarvestHitContext& InOutHitContext) const
{
	const UAOHarvestToolFragment* ToolFragment = InOutHitContext.RuntimeContext.ToolFragment.Get();
	const UAOHarvestToolInstance* ToolInstance = InOutHitContext.RuntimeContext.ToolInstance.Get();
	if (ToolFragment == nullptr || ToolInstance == nullptr)
	{
		return false;
	}

	const FAOHarvestHitCheckConfig& HitCheckConfig = ToolFragment->HitCheckConfig;
	if (HitCheckConfig.TraceStartSocketName.IsNone() || HitCheckConfig.TraceEndSocketName.IsNone())
	{
		return false;
	}

	for (AActor* SpawnedActor : ToolInstance->GetSpawnedActors())
	{
		if (SpawnedActor == nullptr)
		{
			continue;
		}

		for (const UActorComponent* Component : SpawnedActor->GetComponents())
		{
			const UMeshComponent* MeshComponent = Cast<UMeshComponent>(Component);
			if (MeshComponent == nullptr)
			{
				continue;
			}

			FVector TraceStart = FVector::ZeroVector;
			FVector TraceEnd = FVector::ZeroVector;
			FVector FacingDirection = FVector::ZeroVector;
			if (!TryResolveHarvestTraceFromMeshComponent(MeshComponent, HitCheckConfig, TraceStart, TraceEnd, FacingDirection))
			{
				continue;
			}

			InOutHitContext.TraceStart = TraceStart;
			InOutHitContext.TraceEnd = TraceEnd;
			InOutHitContext.FacingDirection = FacingDirection;
			return true;
		}
	}

	return false;
}

void UGA_Harvest::ShowHarvestProgressOnScreen(const FAOHarvestHitContext& HitContext, const FAOHarvestResult& HarvestResult) const
{
	if (!bShowHarvestProgressOnScreen || GEngine == nullptr || HitContext.RuntimeContext.TargetComponent == nullptr)
	{
		return;
	}

	const float TotalProgress = HitContext.RuntimeContext.TargetComponent->GetTotalHarvestProgress();
	const float RemainingProgress = HarvestResult.RemainingProgress;
	const float ProgressPercent = TotalProgress > 0.0f ? ((TotalProgress - RemainingProgress) / TotalProgress) * 100.0f : 0.0f;
	const FString DebugMessage = FString::Printf(
		TEXT("Harvest %s  Progress: %.1f / %.1f  (%.0f%%)"),
		*GetNameSafe(HitContext.RuntimeContext.TargetActor),
		RemainingProgress,
		TotalProgress,
		ProgressPercent);

	GEngine->AddOnScreenDebugMessage(
		reinterpret_cast<uint64>(HitContext.RuntimeContext.TargetActor.Get()),
		1.5f,
		HarvestResult.bDepletedAfterHit ? FColor::Yellow : FColor::Green,
		DebugMessage);
}

FGameplayCueParameters UGA_Harvest::BuildHarvestCueParameters(const FAOHarvestHitContext& HitContext,
	const UAOHarvestableDefinition* HarvestableDefinition) const
{
	FGameplayCueParameters CueParameters;
	// 帧间补扫结束时工具可能已越过资源表面。反馈放在碰撞点，朝向沿用这次扫掠的方向。
	CueParameters.Location = HitContext.HitLocation;
	CueParameters.Normal = HitContext.FacingDirection.GetSafeNormal();
	CueParameters.AbilityLevel = GetAbilityLevel();
	CueParameters.EffectCauser = GetAvatarActorFromActorInfo();
	CueParameters.Instigator = GetAvatarActorFromActorInfo();
	CueParameters.SourceObject = const_cast<UAOHarvestableDefinition*>(HarvestableDefinition);
	return CueParameters;
}

void UGA_Harvest::ExecuteHarvestCue(const FAOHarvestHitContext& HitContext, const FAOHarvestResult& HarvestResult) const
{
	// 节点缺少定义时跳过反馈。根据本次是否采尽选择效果，节点多播和采集者各自使用同一个接触点。
	const UAOHarvestableDefinition* HarvestableDefinition = HitContext.RuntimeContext.TargetComponent != nullptr
		? HitContext.RuntimeContext.TargetComponent->GetHarvestableDefinition()
		: nullptr;
	if (HarvestableDefinition == nullptr)
	{
		return;
	}

	const FGameplayTag CueTag = HarvestResult.bDepletedAfterHit
		? AOHarvestCueTags::GameplayCue_Harvest_Depleted
		: AOHarvestCueTags::GameplayCue_Harvest_Hit;
	const FGameplayCueParameters CueParameters = BuildHarvestCueParameters(HitContext, HarvestableDefinition);
	if (HitContext.RuntimeContext.TargetComponent != nullptr)
	{
		HitContext.RuntimeContext.TargetComponent->MulticastPlayHarvestCue(
			FVector_NetQuantize(HitContext.HitLocation),
			FVector_NetQuantizeNormal(HitContext.FacingDirection.GetSafeNormal()),
			HarvestResult.bDepletedAfterHit);
	}

	if (UAbilitySystemComponent* AbilitySystemComponent = GetAbilitySystemComponentFromActorInfo())
	{
		AbilitySystemComponent->ExecuteGameplayCue(CueTag, CueParameters);
	}
}

void UGA_Harvest::ExecuteHarvestHit(const FAOHarvestHitContext& HitContext, bool bContinuous)
{
	// 任务在权威端取得候选后，节点仍需接受请求。拒绝时既不生成奖励，也不改变节点状态。
	if (!HitContext.RuntimeContext.TargetComponent->CanAcceptHarvestRequest())
	{
		return;
	}
	// 连续工具只在显式打开全局采集调试时显示预览和结果，避免线框在镐头前停留多个挥击周期。
	const bool bForceDraw = !bContinuous && bEnableHarvestDebugDraw;
	UAOHarvestResolver::DrawHarvestDebugPreview(HitContext, HitContext.RuntimeContext.ToolFragment->HitCheckConfig,
		bForceDraw, HarvestDebugDrawDuration);

	FAOHarvestResult HarvestResult;
	if (!UAOHarvestResolver::ResolveHarvestRequest(HitContext, HarvestResult, bForceDraw, HarvestDebugDrawDuration))
	{
		// 已经接触到实体，工具与资源是否匹配仍由采集规则决定。
		UE_LOG(LogAegisOdysseyAbilitySystem, Verbose, TEXT("UGA_Harvest::ExecuteHarvestHit: Request rejected. Reason=%s"),
			*HarvestResult.RejectReason.ToString());
		return;
	}

	// 采集节点自己解析本次请求对应的最终扣减结果。
	// 外部只提供理论请求值，避免别处拿到副本状态再参与进度计算。
	if (!HitContext.RuntimeContext.TargetComponent->ResolveHarvestProgressRequest(HarvestResult.RequestedProgress, HarvestResult))
	{
		UE_LOG(LogAegisOdysseyAbilitySystem, Verbose,
			TEXT("UGA_Harvest::ExecuteHarvestHit: Progress resolve failed. Target=%s RequestedProgress=%.2f"),
			*GetNameSafe(HitContext.RuntimeContext.TargetActor),
			HarvestResult.RequestedProgress);
		return;
	}

	if (!UAOHarvestResolver::FinalizeHarvestRewards(HitContext, HarvestResult))
	{
		UE_LOG(LogAegisOdysseyAbilitySystem, Warning,
			TEXT("UGA_Harvest::ExecuteHarvestHit: Reward finalization failed. Target=%s"),
			*GetNameSafe(HitContext.RuntimeContext.TargetActor));
		return;
	}

	FAOHarvestLifecycleContext LifecycleContext;
	LifecycleContext.HarvestResult = HarvestResult;
	LifecycleContext.HarvesterActor = HitContext.HarvesterActor.Get();
	LifecycleContext.HarvesterForward =
		HitContext.HarvesterActor != nullptr
			? HitContext.HarvesterActor->GetActorForwardVector().GetSafeNormal()
			: HitContext.FacingDirection.GetSafeNormal();
	LifecycleContext.bHasHarvesterForward = !LifecycleContext.HarvesterForward.IsNearlyZero();
	LifecycleContext.HitLocation = HitContext.HitLocation;
	LifecycleContext.HitNormal = HitContext.HitNormal;
	LifecycleContext.HitDirection = (HitContext.TraceEnd - HitContext.TraceStart).GetSafeNormal();
	LifecycleContext.bHasHitData = HitContext.bHasHitData;

	// 先提交奖励，再确认本次采集整体成立。
	// 这样可以保证“背包装不下时，这次采集整体不结算”，不会出现树已经砍空但奖励没进包的问题。
	if (!TryCommitHarvestRewards(HitContext, HarvestResult))
	{
		UE_LOG(LogAegisOdysseyAbilitySystem, Verbose,
			TEXT("UGA_Harvest::ExecuteHarvestHit: Reward commit failed. Target=%s"),
			*GetNameSafe(HitContext.RuntimeContext.TargetActor));
		return;
	}

	if (!HitContext.RuntimeContext.TargetComponent->ApplyHarvestResultWithContext(LifecycleContext))
	{
		UE_LOG(LogAegisOdysseyAbilitySystem, Warning, TEXT("UGA_Harvest::ExecuteHarvestHit: Failed to apply harvest result."));
		return;
	}

	ExecuteHarvestCue(HitContext, HarvestResult);
	ShowHarvestProgressOnScreen(HitContext, HarvestResult);

	UE_LOG(LogAegisOdysseyAbilitySystem, Log,
		TEXT("UGA_Harvest::ExecuteHarvestHit: Success Target=%s AppliedProgress=%.2f RemainingProgress=%.2f RewardCount=%d"),
		*GetNameSafe(HitContext.RuntimeContext.TargetActor),
		HarvestResult.AppliedProgress,
		HarvestResult.RemainingProgress,
		HarvestResult.RewardEntries.Num());

	// 可作武器的工具要完成整次下挥，不能在高矿石耗尽时截掉余下的近战窗口。
	if (HarvestResult.bDepletedAfterHit && !bContinuous)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

bool UGA_Harvest::BuildRewardItemBatch(const FAOHarvestResult& HarvestResult, TArray<FAOItemCatalogRow>& OutItemRows, TArray<int32>& OutItemCounts) const
{
	OutItemRows.Reset();
	OutItemCounts.Reset();

	const UDataTable* ItemCatalogDataTable = UAOGameData::Get().GetItemCatalogDataTable();
	if (ItemCatalogDataTable == nullptr)
	{
		UE_LOG(LogAegisOdysseyAbilitySystem, Warning,
			TEXT("UGA_Harvest::BuildRewardItemBatch: ItemCatalogDataTable is not cached in AOGameData."));
		return false;
	}

	OutItemRows.Reserve(HarvestResult.RewardEntries.Num());
	OutItemCounts.Reserve(HarvestResult.RewardEntries.Num());

	for (const FAOHarvestRewardEntry& RewardEntry : HarvestResult.RewardEntries)
	{
		if (RewardEntry.ItemId == INDEX_NONE || RewardEntry.Count <= 0)
		{
			UE_LOG(LogAegisOdysseyAbilitySystem, Warning,
				TEXT("UGA_Harvest::BuildRewardItemBatch: Invalid reward entry. ItemId=%d Count=%d"),
				RewardEntry.ItemId,
				RewardEntry.Count);
			return false;
		}

		const FAOItemCatalogRow* ItemRow = FindItemCatalogRowById(*ItemCatalogDataTable, RewardEntry.ItemId);
		if (ItemRow == nullptr || ItemRow->ItemDefinitionClass == nullptr)
		{
			UE_LOG(LogAegisOdysseyAbilitySystem, Warning,
				TEXT("UGA_Harvest::BuildRewardItemBatch: Failed to resolve catalog row for ItemId=%d"),
				RewardEntry.ItemId);
			return false;
		}

		if (UAOInventoryItemDefinition::ResolveItemInstanceClass(ItemRow->ItemDefinitionClass) == nullptr)
		{
			UE_LOG(LogAegisOdysseyAbilitySystem, Warning,
				TEXT("UGA_Harvest::BuildRewardItemBatch: Failed to resolve item instance class for ItemId=%d"),
				RewardEntry.ItemId);
			return false;
		}

		OutItemRows.Add(*ItemRow);
		OutItemCounts.Add(RewardEntry.Count);
	}

	return true;
}

bool UGA_Harvest::BuildRewardReceiveBatch(const FAOHarvestResult& HarvestResult, FAOInventoryReceiveBatch& OutReceiveBatch) const
{
	OutReceiveBatch = FAOInventoryReceiveBatch();

	TArray<FAOItemCatalogRow> ItemRows;
	TArray<int32> ItemCounts;
	if (!BuildRewardItemBatch(HarvestResult, ItemRows, ItemCounts))
	{
		return false;
	}

	for (int32 Index = 0; Index < ItemRows.Num(); ++Index)
	{
		const FAOItemCatalogRow& ItemRow = ItemRows[Index];
		const int32 Count = ItemCounts[Index];

		// 这里把采集结果统一翻译成库存系统已经认识的 DefinitionEntry 批次。
		// Harvest 不绕开正式库存入口，避免再自己拼一套旁路入包逻辑。
		if (Count <= 0 || ItemRow.ItemDefinitionClass == nullptr)
		{
			return false;
		}

		FAOInventoryDefinitionEntry& DefinitionEntry = OutReceiveBatch.DefinitionEntries.AddDefaulted_GetRef();
		DefinitionEntry.Count = Count;
		DefinitionEntry.ItemDefinitionClass = ItemRow.ItemDefinitionClass;
	}

	return true;
}

bool UGA_Harvest::TryCommitHarvestRewards(const FAOHarvestHitContext& HitContext, const FAOHarvestResult& HarvestResult)
{
	if (HarvestResult.RewardEntries.IsEmpty())
	{
		UE_LOG(LogAegisOdysseyAbilitySystem, Verbose,
			TEXT("UGA_Harvest::TryCommitHarvestRewards: RewardEntries is empty. Treating as no-op success. Target=%s"),
			*GetNameSafe(HitContext.RuntimeContext.TargetActor));
		return true;
	}

	FAOInventoryReceiveBatch ReceiveBatch;
	if (!BuildRewardReceiveBatch(HarvestResult, ReceiveBatch))
	{
		UE_LOG(LogAegisOdysseyAbilitySystem, Warning,
			TEXT("UGA_Harvest::TryCommitHarvestRewards: BuildRewardReceiveBatch failed. Target=%s RewardEntryCount=%d"),
			*GetNameSafe(HitContext.RuntimeContext.TargetActor),
			HarvestResult.RewardEntries.Num());
		return false;
	}

	if (!UAOInventoryStatics::CanActorFullyAcceptInventoryBatch(HitContext.HarvesterActor, ReceiveBatch))
	{
		// 命中已复核过派工目标。仅保留本次拒收的容量需求，不在能力回调内切换状态树或提前扣除资源。
		if (auto* Work = HitContext.HarvesterActor->FindComponentByClass<UAOAllyWork>())
		{
			Work->RejectedRewards.Add(Work->Current, MoveTemp(ReceiveBatch));
			return false;
		}
		UE_LOG(LogAegisOdysseyAbilitySystem, Warning,
			TEXT("UGA_Harvest::TryCommitHarvestRewards: Harvester cannot fully accept inventory batch. Harvester=%s DefinitionEntryCount=%d"),
			*GetNameSafe(HitContext.HarvesterActor),
			ReceiveBatch.DefinitionEntries.Num());
		return false;
	}

	if (!UAOInventoryStatics::TryAddInventoryBatchToActor(HitContext.HarvesterActor, ReceiveBatch))
	{
		UE_LOG(LogAegisOdysseyAbilitySystem, Warning,
			TEXT("UGA_Harvest::TryCommitHarvestRewards: TryAddInventoryBatchToActor failed after acceptance check. Harvester=%s DefinitionEntryCount=%d"),
			*GetNameSafe(HitContext.HarvesterActor),
			ReceiveBatch.DefinitionEntries.Num());
		return false;
	}

	return true;
}

UAT_WaitHarvestHit* UAT_WaitHarvestHit::WaitHarvestHit(UGA_Harvest* OwningAbility)
{
	UAT_WaitHarvestHit* Task = NewAbilityTask<UAT_WaitHarvestHit>(OwningAbility);
	Task->HarvestAbility = OwningAbility;
	return Task;
}

void UAT_WaitHarvestHit::Activate()
{
	Super::Activate();

	// 客户端保留预测播放，命中任务直接结束。权威端按本次装备重建工具配置，缺失时不绑定帧末回调。
	UGA_Harvest* Harvest = HarvestAbility.Get();
	AActor* Avatar = GetAvatarActor();
	if (!Harvest || !Avatar || !Avatar->HasAuthority() || !Harvest->RebuildToolRuntimeContext(Harvest->CurrentHarvestTargetData.RuntimeContext))
	{
		EndTask();
		return;
	}

	// 复用手持装备授予的命中效果。采矿强度只参与节点结算，不作为对人的攻击力。
	for (const UAOAbilitySet* Set : Harvest->CurrentHarvestTargetData.RuntimeContext.ToolDefinition->GetAbilitySetsToGrant())
	{
		if (!Set)
		{
			continue;
		}
		for (const FAOAbilitySet_MetaGameplayEffect& Meta : Set->MetaGameplayEffects)
		{
			if (Meta.GameplayEffect)
			{
				MeleeEffects.Add(Meta.GameplayEffect);
			}
		}
	}
	FAOMeleeWeaponTrace::BindAfterActorTick(*this, FSimpleDelegate::CreateUObject(this, &UAT_WaitHarvestHit::SampleHitsAfterActorTick));
}

void UAT_WaitHarvestHit::SampleHitsAfterActorTick()
{
	// 帧末读取更新后的手腕和工具位置。检测到窗口关闭时清空轨迹与去重记录，使下一挥可再次命中。
	UGA_Harvest* Harvest = HarvestAbility.Get();
	AActor* Attacker = GetAvatarActor();
	if (!Harvest || !Attacker || !AbilitySystemComponent.IsValid())
	{
		EndTask();
		return;
	}

	if (!AbilitySystemComponent->HasMatchingGameplayTag(Harvest->HarvestHitWindowTag))
	{
		PreviousSegment.Reset();
		HitTargets.Reset();
		return;
	}

	// 未配置近战效果的工具每窗只采样一次，第一次挥空也不在后续帧重试。
	const bool bContinuous = !MeleeEffects.IsEmpty();
	if (!bContinuous && PreviousSegment.IsSet())
	{
		return;
	}

	// 只有挥击开始时的那件工具仍握在手里才允许采样。切换、卸下或网格失效不能从旧位置补扫。
	FAOHarvestHitContext Context;
	Context.HarvesterActor = Attacker;
	Context.RuntimeContext = Harvest->CurrentHarvestTargetData.RuntimeContext;
	const UAOWeaponManagerComponent* Manager = Attacker->FindComponentByClass<UAOWeaponManagerComponent>();
	UAOEquipmentInstance* Tool = Manager ? Manager->GetCurrentWeaponInstance() : nullptr;
	if (!Tool || Tool != Context.RuntimeContext.ToolInstance.Get() || !Harvest->ResolveHarvestTraceFromTool(Context))
	{
		EndTask();
		return;
	}

	const float Radius = Context.RuntimeContext.ToolFragment->HitCheckConfig.SweepRadius;
	const FAOMeleeWeaponTrace::FSegment Segment{Context.TraceStart, Context.TraceEnd};
	const auto Sweeps = FAOMeleeWeaponTrace::BuildSweeps(Segment, PreviousSegment, Radius);
	PreviousSegment = Segment;
	UE_LOG(LogAegisOdysseyAbilitySystem, Verbose,
		TEXT("[HarvestTrace] Tool=%s Start=%s End=%s Sweeps=%d"),
		*GetNameSafe(Tool), *Segment.Start.ToCompactString(), *Segment.End.ToCompactString(), Sweeps.Num());
	if (bContinuous)
	{
		// 人物与翻滚原点沿用武器的碰撞筛选。先登记再结算，格挡或反击若打断本次能力就立即停下。
		TArray<FHitResult> Hits;
		FAOMeleeWeaponTrace::CollectCombatHits(*Harvest, *Attacker, Sweeps, Radius, Hits, false);
		for (const FHitResult& Hit : Hits)
		{
			AActor* Target = Hit.GetActor();
			ICombatInterface* Combat = Cast<ICombatInterface>(Target);
			if (!Combat || HitTargets.Contains(Target))
			{
				continue;
			}

			HitTargets.Add(Target);
			FAttackedInfo Info;
			Info.SourceASC = AbilitySystemComponent.Get();
			Info.TargetASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Target);
			Info.SourceObject = Tool;
			Info.EffectCauser = Attacker;
			Info.MetaGameplayEffects = MeleeEffects;
			Info.HitResult = Hit;
			Combat->ApplyDamageToTarget(Info);
			if (!IsActive())
			{
				return;
			}
		}
	}

	// 用同一组路径逐条查询资源，每条路径只检查可见性通道的第一个阻挡物。
	// 同一节点即使有多个碰撞体也只提交一次，避免背包满时在本窗口内反复抽取奖励。
	// 持续采样时每秒可能产生数百条调试线，只有主动查看采集碰撞时才绘制它们。
	const bool bDrawTrace = bContinuous ? UAOHarvestResolver::ShouldDrawHarvestDebug() : Harvest->bEnableHarvestDebugDraw;
	for (const FAOMeleeWeaponTrace::FSegment& Path : Sweeps)
	{
		Context.TraceStart = Path.Start;
		Context.TraceEnd = Path.End;
		Context.FacingDirection = (Path.End - Path.Start).GetSafeNormal();
		if (Harvest->ResolveHarvestTargetFromHitContext(Context, bDrawTrace) && !HitTargets.Contains(Context.RuntimeContext.TargetActor.Get()))
		{
			HitTargets.Add(Context.RuntimeContext.TargetActor.Get());
			UE_LOG(LogAegisOdysseyAbilitySystem, Verbose,
				TEXT("[HarvestTrace] Target=%s Bridge=%d Impact=%s"),
				*GetNameSafe(Context.RuntimeContext.TargetActor), &Path != &Sweeps[0], *Context.HitLocation.ToCompactString());
			Harvest->ExecuteHarvestHit(Context, bContinuous);
			if (!IsActive())
			{
				return;
			}
		}
	}
}

void UAT_WaitHarvestHit::OnDestroy(bool bInOwnerFinished)
{
	// 能力结束可能由结算同步触发。先解除帧末回调，再释放单挥数据，防止迟到的碰撞跨到下一次输入。
	FWorldDelegates::OnWorldPostActorTick.RemoveAll(this);
	HarvestAbility.Reset();
	PreviousSegment.Reset();
	HitTargets.Reset();
	MeleeEffects.Reset();
	Super::OnDestroy(bInOwnerFinished);
}
