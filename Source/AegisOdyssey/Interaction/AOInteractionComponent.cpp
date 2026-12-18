#include "AOInteractionComponent.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "EnhancedPlayerInput.h"
#include "InteractionStatics.h"
#include "AegisOdyssey/AbilitySystem/AOAbilitySystem.h"
#include "AegisOdyssey/AbilitySystem/Attributes/Core/AOHealthAttributeSet.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

// 默认没有持续任务。需要在本帧输入处理结束后检查松键，避免临界帧先结算再取消。
UAOInteractionComponent::UAOInteractionComponent()
{
	SetIsReplicatedByDefault(true);
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

TArray<FInteractionOption> UAOInteractionComponent::QueryOptions(UObject* Target) const
{
	// 先限定同一世界中的存活角色和真实交互对象。失效的组件不能退回到它的宿主执行。
	TArray<FInteractionOption> Options;
	const APawn* Pawn = Cast<APawn>(GetOwner());
	if (!IsValid(Pawn) || !Pawn->GetController() || !IsValid(Target)) return Options;
	TScriptInterface<IInteractableTarget> Interface(Target);
	if (!Interface) return Options;
	AActor* Actor = UInteractionStatics::GetActorFromInteractableTarget(Interface);
	if (!IsValid(Actor) || Actor == Pawn || Actor->IsActorBeingDestroyed()) return Options;

	const auto* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(GetOwner());
	const auto Health = UAOHealthAttributeSet::GetHealthAttribute();
	if (ASC && (ASC->HasMatchingGameplayTag(TAG_Gameplay_AbilityInputBlocked)
		|| (ASC->HasAttributeSetForAttribute(Health) && ASC->GetNumericAttribute(Health) <= 0.f))) return Options;

	// 即使同一对象有多个碰撞体也只收集一次。目标提供操作时可以复用距离判断，不能递归查询列表。
	if (!IsWithinReach(*Pawn, *Actor, Target == Actor ? nullptr : Target, Pawn->IsPlayerControlled())) return Options;
	FInteractionOptionBuilder Builder(Interface, Options, Pawn);
	Interface->GatherInteractionOptions(Builder);
	return Options;
}

bool UAOInteractionComponent::IsWithinReach(const APawn& Pawn, const AActor& Actor, const UObject* TargetComponent,
	bool bPlayerSelection)
{
	// 只查同一世界中已启用的交互碰撞。台沿和角色之间的距离与模型原点的位置无关。
	const UWorld* World = Pawn.GetWorld();
	if (!World || Actor.GetWorld() != World || !Actor.GetActorEnableCollision()) return false;
	const FVector Center = Pawn.GetActorLocation();
	// 服务端没有可靠的第三人称镜头位置。用同步的瞄准朝向排除身后的交互体，避免俯视时把身后地面算成前方。
	const FVector Forward = bPlayerSelection ? Pawn.GetControlRotation().Vector().GetSafeNormal2D() : FVector::ZeroVector;
	// 玩家选取的射线与 GA_BP_Interact 的角色起点一致，避免服务器从眼睛越过矮墙。AI 和持续工作沿用原视线。
	const FVector SightOrigin = bPlayerSelection ? Center : Pawn.GetPawnViewLocation();
	TInlineComponentArray<UPrimitiveComponent*> Shapes(&Actor);
	for (UPrimitiveComponent* Shape : Shapes)
	{
		if (!Shape->IsRegistered() || !Shape->IsQueryCollisionEnabled()
			|| Shape->GetCollisionObjectType() != ECC_GameTraceChannel1
			|| (TargetComponent && TargetComponent != Shape)) continue;
		if (bPlayerSelection && FVector::DotProduct(Shape->Bounds.Origin - Center, Forward) < 0.) continue;
		FVector Point;
		const float Distance = Shape->GetClosestPointOnCollision(Center, Point);
		// 负数表示形体不支持最近点，用包围盒定位。返回零表示已在内部，输出点可能未写入。
		if (Distance < 0.f) Point = Shape->Bounds.GetBox().GetClosestPointTo(Center);
		else if (Distance == 0.f) Point = Center;
		if (FVector::DistSquared(Center, Point) > FMath::Square(MaxRange)) continue;
		// 距离和视线必须落在同一个点。自己和目标本身不算遮挡，墙体仍然阻断操作。
		FCollisionQueryParams Params(SCENE_QUERY_STAT(AOInteractionSight), false, &Pawn);
		Params.AddIgnoredActor(&Actor);
		if (!World->LineTraceTestByChannel(SightOrigin, Point, ECC_Visibility, Params)) return true;
	}
	return false;
}

bool UAOInteractionComponent::Resolve(UObject* Target, FGameplayTag Action, FGameplayEventData& Payload, float& Seconds) const
{
	// 每次都向原对象重新取值。未提供、重复标识和非法时长均拒绝，绝不按可见行号猜测。
	if (!Action.IsValid()) return false;
	// 定时扫描会中断移出准心的长按。开始和到期两个瞬间还需即时复查，不能在两次扫描之间误用旧行。
	const auto* Pawn = CastChecked<APawn>(GetOwner());
	if ((!IsHolding() || GetHoldProgress() >= 1.f) && Pawn->IsLocallyControlled() && Pawn->IsPlayerControlled()
		&& FindLocalTargets.IsBound() && !FindLocalTargets.Execute().Contains(Target)) return false;
	const auto Options = QueryOptions(Target);
	const FInteractionOption* Selected = nullptr;
	for (const auto& Option : Options)
	{
		if (Option.ActionTag != Action) continue;
		if (Selected || !Option.DisabledReason.IsEmpty() || !FMath::IsFinite(Option.HoldSeconds) || Option.HoldSeconds < 0.f)
			return false;
		Selected = &Option;
	}
	if (!Selected) return false;
	Seconds = Selected->HoldSeconds;
	Payload.EventTag = Action;
	Payload.Instigator = GetOwner();
	Payload.Target = UInteractionStatics::GetActorFromInteractableTarget(Selected->InteractableTarget);
	// 本地只预测，容器等对象的 CanExecute 要求权威端。玩家和 AI 最终都必须过这一关。
	if (!GetOwner()->HasAuthority()) return true;
	Selected->InteractableTarget->CustomizeInteractionEventData(Action, Payload);
	return Selected->InteractableTarget->CanExecuteInteraction(Action, Payload);
}

bool UAOInteractionComponent::RequestInteraction(UObject* Target, FGameplayTag ActionTag, const UInputAction* Input)
{
	// 只允许本机控制的角色上送请求。权威端可直接代表 AI 发起，无需先建菜单或玩家控制器。
	const APawn* Pawn = Cast<APawn>(GetOwner());
	if (!Pawn || IsHolding() || (!Pawn->HasAuthority() && !Pawn->IsLocallyControlled())) return false;
	const uint32 Sequence = Pawn->HasAuthority() ? 0 : ++RequestId;
	if (!BeginInteraction(Target, ActionTag)) return false;
	if (IsHolding()) HeldInput = Input;
	if (!Pawn->HasAuthority()) ServerBeginInteraction(Target, ActionTag, Sequence);
	return true;
}

bool UAOInteractionComponent::BeginInteraction(UObject* Target, FGameplayTag Action)
{
	// 立即操作只有一次提交。长按只记下最初的身份、时长和控制方，不在开始时占用库存或扣料。
	FGameplayEventData Payload;
	float Seconds = 0.f;
	if (IsHolding() || !Resolve(Target, Action, Payload, Seconds)) return false;
	if (Seconds == 0.f)
		return !GetOwner()->HasAuthority() || CastChecked<IInteractableTarget>(Target)->ExecuteInteraction(Action, Payload);
	HeldTarget = Target;
	HeldAction = Action;
	StartedBy = CastChecked<APawn>(GetOwner())->GetController();
	HoldStart = GetWorld()->GetTimeSeconds();
	HoldDuration = Seconds;
	SetComponentTickEnabled(true);
	return true;
}

void UAOInteractionComponent::ServerBeginInteraction_Implementation(UObject* Target, FGameplayTag Action, uint32 Sequence)
{
	// 可靠通道保序。迟到或重复的开始消息不能抢占当前请求，也不能重复提交立即操作。
	const APawn* Pawn = CastChecked<APawn>(GetOwner());
	if (!Pawn->IsPlayerControlled()) return;
	// 只在同一控制方内比较。无符号相减再看有符号差，允许序号回绕，可靠通道不会跨半个编号空间乱序。
	if (RemoteSender == Pawn->GetController() && static_cast<int32>(Sequence - RequestId) <= 0) return;
	if (IsHolding())
	{
		ClientRejectHold(Sequence);
		return;
	}
	RemoteSender = Pawn->GetController();
	RequestId = Sequence;
	if (!BeginInteraction(Target, Action))
	{
		ClientRejectHold(Sequence);
		return;
	}
	bAwaitingConfirmation = IsHolding();
}

void UAOInteractionComponent::ServerFinishHold_Implementation(uint32 Sequence, bool bCompleted)
{
	// 确认只解除等待，实际时间仍由服务端下一次 Tick 判断。旧请求不能撤销或确认新请求。
	if (Sequence != RequestId || !IsHolding() || !bAwaitingConfirmation || StartedBy != RemoteSender) return;
	if (!bCompleted) ClearHold();
	else bAwaitingConfirmation = false;
}

void UAOInteractionComponent::ClientRejectHold_Implementation(uint32 Sequence)
{
	// 客户端已经换目标时丢弃原回复。
	if (Sequence == RequestId) ClearHold();
}

float UAOInteractionComponent::GetHoldProgress() const
{
	// 只读本地游戏时间。没有长按时避免除以零，等待确认期间也不超出行宽。
	return IsHolding() ? FMath::Clamp(float((GetWorld()->GetTimeSeconds() - HoldStart) / HoldDuration), 0.f, 1.f) : 0.f;
}

void UAOInteractionComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* Tick)
{
	Super::TickComponent(DeltaTime, TickType, Tick);
	if (!IsHolding()) return;
	const auto* Pawn = CastChecked<APawn>(GetOwner());
	// IA_Interact 在本项目只绑定 Started。读当前动作值还能覆盖松手、切换输入模式和映射移除。
	if (HeldInput.IsValid())
	{
		const auto* PC = Cast<APlayerController>(StartedBy.Get());
		const auto* Input = PC ? Cast<UEnhancedPlayerInput>(PC->PlayerInput) : nullptr;
		if (!Input || PC->ShouldShowMouseCursor() || !Input->GetActionValue(HeldInput.Get()).Get<bool>())
		{
			CancelInteraction();
			return;
		}
	}
	// 任一条件反转立即中断。额外两秒只用于等待网络确认，不会缩短或替代本次长按。
	FGameplayEventData Payload;
	float Seconds = 0.f;
	const double Elapsed = GetWorld()->GetTimeSeconds() - HoldStart;
	if (!StartedBy.IsValid() || Pawn->GetController() != StartedBy.Get()
		|| !Resolve(HeldTarget.Get(), HeldAction, Payload, Seconds) || Seconds != HoldDuration
		|| (bAwaitingConfirmation && Elapsed > HoldDuration + 2.0))
	{
		CancelInteraction();
		return;
	}
	if (Elapsed < HoldDuration || bAwaitingConfirmation) return;

	// 移除建筑会引发销毁回调，先解除本次状态，避免重入再次结算或触发原地生成的小袋。
	UObject* Target = HeldTarget.Get();
	const FGameplayTag Action = HeldAction;
	ClearHold();
	if (Pawn->HasAuthority()) CastChecked<IInteractableTarget>(Target)->ExecuteInteraction(Action, Payload);
	else ServerFinishHold(RequestId, true);
}

void UAOInteractionComponent::CancelInteraction()
{
	// 只通知参与本次长按的另一端。单机、监听服本地角色和 AI 均只需本地清理。
	if (!IsHolding()) return;
	const auto* Pawn = CastChecked<APawn>(GetOwner());
	if (!Pawn->HasAuthority()) ServerFinishHold(RequestId, false);
	else if (Pawn->IsPlayerControlled() && !Pawn->IsLocallyControlled()) ClientRejectHold(RequestId);
	ClearHold();
}

void UAOInteractionComponent::ClearHold()
{
	// 不重用序号。清空弱引用并停止检查，下一次必须由新的操作意图启动。
	SetComponentTickEnabled(false);
	HeldTarget.Reset();
	StartedBy.Reset();
	HeldInput.Reset();
	HeldAction = FGameplayTag();
	bAwaitingConfirmation = false;
}

void UAOInteractionComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	// 销毁阶段通道可能已关闭，不再发 RPC。对端由所属角色的生命周期或超时终止。
	ClearHold();
	Super::EndPlay(Reason);
}
