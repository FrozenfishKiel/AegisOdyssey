#include "AOWorkbench.h"

#include "AegisOdyssey/AOStateTags.h"
#include "AegisOdyssey/Crafting/Components/AOCraftingComponent.h"
#include "AegisOdyssey/Equipment/AOQuickBarComponent.h"
#include "AegisOdyssey/Interaction/AOInteractionComponent.h"
#include "AegisOdyssey/Interaction/AOInteractionSessionComponent.h"
#include "AegisOdyssey/Inventory/AOBackPackComponent.h"
#include "AegisOdyssey/Inventory/AOInventoryItemInstance.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "SmartObjectComponent.h"
#include "SmartObjectRequestTypes.h"
#include "SmartObjectSubsystem.h"

// 查看设施、接续订单和停止工作是三个独立意图，列表增减时仍按原操作分发。
UE_DEFINE_GAMEPLAY_TAG_STATIC(UseStation, "Interaction.Workbench.Use");
UE_DEFINE_GAMEPLAY_TAG_STATIC(ResumeStation, "Interaction.Workbench.Resume");
UE_DEFINE_GAMEPLAY_TAG_STATIC(StopStation, "Interaction.Workbench.Stop");

void UAOStationInventory::BeginPlay()
{
	// 蓝图参数此时已经生效。先选本区容量，再由容器在权威端补齐格子。
	const auto* Bench = CastChecked<AAOWorkbench>(GetOwner());
	NumSlots = !Bench->bUsesStationInventory ? 0 : (Bench->GetInputInventory() == this ? Bench->InputSlotCount : Bench->OutputSlotCount);
	Super::BeginPlay();
}

bool UAOStationInventory::CanAcceptInventoryEntryAtSlot(const FAOInventoryEntry& Incoming, int32 Index) const
{
	// 即使绕开面板直接提交交换，也不能获得本次授权以外的写入机会。
	return AcceptedItem && Incoming.Instance == AcceptedItem && Super::CanAcceptInventoryEntryAtSlot(Incoming, Index);
}

bool UAOStationInventory::Transfer(UAOInventoryComponent* Source, int32 Index, UAOInventoryComponent* Destination)
{
	// 先查可合并的格子，防止把已有物品反向换回成品区。最终数量、重量和复制仍由统一交换提交。
	const FAOInventoryEntry* From = Source->GetInventoryEntryAtSlot(Index);
	if (!From || !From->Instance || !Destination || AcceptedItem) return false;
	int32 Target = Destination->FindAvaliableSlot(From->Instance, From->StackCount);
	for (int32 Slot = 0; Slot < Destination->GetInventorySlotCount(); ++Slot)
	{
		if (Destination->GetInventoryEntryAtSlot(Slot)->GetFreeStackSpaceFor(From->Instance->GetItemCDO()) > 0)
		{
			Target = Slot;
			break;
		}
	}
	const FAOInventoryEntry* To = Destination->GetInventoryEntryAtSlot(Target);
	if (!To || (To->Instance && To->GetFreeStackSpaceFor(From->Instance->GetItemCDO()) <= 0)) return false;

	// 交换预检也会检查回程槽。只有同类合堆才会检查非空回程，此时原实例留在落点。
	TGuardValue<const UAOInventoryItemInstance*> Allow(AcceptedItem, Source == this ? To->Instance.Get() : From->Instance.Get());
	return ExecuteExchangeRequestOnAuthority(Source, Index, Destination, Target);
}

AAOWorkbench::AAOWorkbench()
{
	// 只在手工操作期间逐帧复核移动和攻击，闲置设施及熔炉均由事件和计时器驱动。
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	InteractionText = NSLOCTEXT("Crafting","UseBench","使用普通工作台");
	Appearance->SetRelativeLocation(FVector(0, 0, -40));
	Input = CreateDefaultSubobject<UAOStationInventory>(TEXT("StationInput"));
	Output = CreateDefaultSubobject<UAOStationInventory>(TEXT("StationOutput"));
	Production = CreateDefaultSubobject<UAOCraftingComponent>(TEXT("StationProduction"));
	UseDefinition = TSoftObjectPtr<USmartObjectDefinition>(FSoftObjectPath(TEXT("/Game/Games/Items/Buildings/SO_ProductionStation.SO_ProductionStation")));
}

void AAOWorkbench::BeginPlay()
{
	// 场景预置和动态放置都从实际成品注册，预览模型没有操作位。客户端只观察服务端结果。
	Super::BeginPlay();
	if (HasAuthority() && bUsesStationInventory && bRequiresOperator)
	{
		USmartObjectDefinition* Definition = UseDefinition.LoadSynchronous();
		if (!Definition)
		{
			UE_LOG(LogTemp, Error, TEXT("No operating position for %s"), *GetName());
			return;
		}
		UsePosition = NewObject<USmartObjectComponent>(this);
		UsePosition->SetDefinition(Definition);
		UsePosition->SetupAttachment(GetRootComponent());
		UsePosition->RegisterComponent();
	}
}

void AAOWorkbench::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	// 操作者与库存归属独立，不能靠切换建筑网络所有者来表示谁在工作。
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AAOWorkbench, Worker);
}

bool AAOWorkbench::CanUse(const APawn* Pawn) const
{
	// 配方表缺失、正在移除或角色已失去控制时，不能建立或维持会话。
	if (!RecipeTable || IsRemovalInProgress() || IsActorBeingDestroyed() || !IsValid(Pawn) || !Pawn->GetController()
		|| Pawn->GetWorld() != GetWorld()) return false;
	// 手工台的列表、开窗、存取和持续操作都按台沿判断，避免站在长桌端部只能回收、拆除。
	if (bUsesStationInventory && bRequiresOperator)
		return UAOInteractionComponent::IsWithinReach(*Pawn, *this);

	// 自动设施和沿用角色队列的设施维持原有的 225 厘米中心距离和视线限制。
	if (GetDistanceTo(Pawn) > 225.f) return false;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(WorkbenchAccess), false, Pawn);
	Query.AddIgnoredActor(this);
	return !GetWorld()->LineTraceTestByChannel(Pawn->GetPawnViewLocation(), GetActorLocation(), ECC_Visibility, Query);
}

bool AAOWorkbench::CanOperate(const APawn* Pawn) const
{
	// 允许小于每秒一厘米的静止抖动。攻击实际生效后用共享战斗标签中止，不依赖玩家按键。
	if (!CanUse(Pawn) || Pawn->GetVelocity().SizeSquared() > 1.f) return false;
	const auto* Craft = Pawn->FindComponentByClass<UAOCraftingComponent>();
	if (!Craft || (Craft->WorkingAt.IsValid() && Craft->WorkingAt.Get() != this)) return false;
	if (const auto* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(const_cast<APawn*>(Pawn)))
	{
		if (ASC->HasMatchingGameplayTag(AOStateTags::State_Combat_LightAttack) ||
			ASC->HasMatchingGameplayTag(AOStateTags::State_Combat_HeavyAttack) ||
			ASC->HasMatchingGameplayTag(AOStateTags::State_Combat_Preparation) ||
			ASC->HasMatchingGameplayTag(AOStateTags::State_Combat_Combating) ||
			(ASC->HasAttributeSetForAttribute(UAOHealthAttributeSet::GetHealthAttribute()) &&
			 ASC->GetNumericAttribute(UAOHealthAttributeSet::GetHealthAttribute()) <= 0.f)) return false;
	}
	return true;
}

bool AAOWorkbench::BeginWork(APawn* Pawn)
{
	// 预约和占用都交给同一个智能对象。只在占用成功后才让两侧知道操作者，失败不扣料。
	if (!HasAuthority() || !bUsesStationInventory || !bRequiresOperator || !UsePosition || !CanOperate(Pawn)) return false;
	auto* Objects = GetWorld()->GetSubsystem<USmartObjectSubsystem>();
	if (!Objects) return false;
	if (Claim.IsValid()) return Worker == Pawn && Objects->IsClaimedSmartObjectValid(Claim);
	const FSmartObjectActorUserData User(Pawn);
	FSmartObjectRequestFilter Filter;
	Filter.BehaviorDefinitionClasses.Add(UAOStationUseDefinition::StaticClass());
	TArray<FSmartObjectSlotHandle> Slots;
	Objects->FindSlots(UsePosition->GetRegisteredHandle(), Filter, Slots, FConstStructView::Make(User));
	if (Slots.IsEmpty()) return false;
	Claim = Objects->MarkSlotAsClaimed(Slots[0], Filter.ClaimPriority, FConstStructView::Make(User));
	if (!Claim.IsValid()) return false;
	if (!Objects->MarkSlotAsOccupied<UAOStationUseDefinition>(Claim))
	{
		Objects->MarkSlotAsFree(Claim);
		Claim.Invalidate();
		return false;
	}
	Worker = Pawn;
	Pawn->FindComponentByClass<UAOCraftingComponent>()->WorkingAt = this;
	SetActorTickEnabled(true);
	OnRep_Worker(nullptr);
	ForceNetUpdate();
	return true;
}

void AAOWorkbench::OnRep_Worker(APawn* Previous)
{
	// 工作动作只负责表现。停止时不能把刚触发的攻击蒙太奇一起打断。
	if (!WorkMontage || GetNetMode() == NM_DedicatedServer) return;
	if (auto* Old = Cast<ACharacter>(Previous)) Old->StopAnimMontage(WorkMontage);
	if (auto* Current = Cast<ACharacter>(Worker)) Current->PlayAnimMontage(WorkMontage);
}

void AAOWorkbench::StopWork()
{
	// 先阻止下一次计时推进，再清除角色关联和操作位。关闭菜单不会走到这里。
	if (!HasAuthority() || (!Claim.IsValid() && !Worker)) return;
	SetActorTickEnabled(false);
	APawn* Previous = Worker;
	Worker = nullptr;
	if (IsValid(Previous))
	{
		if (auto* Craft = Previous->FindComponentByClass<UAOCraftingComponent>(); Craft && Craft->WorkingAt.Get() == this)
			Craft->WorkingAt.Reset();
	}
	if (Claim.IsValid())
	{
		if (auto* Objects = GetWorld()->GetSubsystem<USmartObjectSubsystem>(); Objects && Objects->IsClaimedSmartObjectValid(Claim))
			Objects->MarkSlotAsFree(Claim);
		Claim.Invalidate();
	}
	Production->PauseProduction();
	OnRep_Worker(Previous);
	ForceNetUpdate();
}

void AAOWorkbench::Tick(float DeltaSeconds)
{
	// 只对已开始的手工操作执行，角色离开、失去控制或操作位失效时立即暂停。
	Super::Tick(DeltaSeconds);
	const auto* Objects = GetWorld()->GetSubsystem<USmartObjectSubsystem>();
	if (!CanOperate(Worker) || !Objects || !Objects->IsClaimedSmartObjectValid(Claim)) StopWork();
}

bool AAOWorkbench::CanResume(const APawn* Pawn) const
{
	// 原料已在下单时结算，换人不再次要求原料，只核对当前配方和操作状态。
	return bUsesStationInventory && bRequiresOperator && !Worker && CanOperate(Pawn) && Production->CanContinue(Pawn);
}

void AAOWorkbench::GatherInteractionOptions(FInteractionOptionBuilder& Builder)
{
	// 使用只打开管理界面。继续工作显式接手原订单，未学配方的角色仍能取放库存。
	const auto* Pawn = Cast<APawn>(Builder.GetInstigator());
	if (CanUse(Pawn))
	{
		FInteractionOption Option;
		DescribeBuilding(Option);
		Option.ActionTag = UseStation;
		// 分组标题已经显示设施名称，沿用旧交互的设施仍保留各自的专用动词。
		Option.Text = bUsesStationInventory && !Option.TargetName.IsEmpty() ? FText::FromString(TEXT("使用")) : InteractionText;
		Builder.AddInteractionOption(Option);
		if (bRequiresOperator && bUsesStationInventory && !Production->GetCraftingQueue().IsEmpty())
		{
			if (Worker == Pawn)
			{
				Option.ActionTag = StopStation;
				Option.Text = FText::FromString(TEXT("停止工作"));
			}
			else
			{
				Option.ActionTag = ResumeStation;
				Option.Text = FText::FromString(TEXT("继续制作"));
				if (Worker) Option.DisabledReason = FText::FromString(TEXT("有人操作"));
				else if (!Production->CanContinue(Pawn)) Option.DisabledReason = FText::FromString(TEXT("未掌握配方"));
				else if (!CanOperate(Pawn)) Option.DisabledReason = FText::FromString(TEXT("无法操作"));
			}
			Builder.AddInteractionOption(Option);
		}
	}
	Super::GatherInteractionOptions(Builder);
}

bool AAOWorkbench::CanExecuteInteraction(const FGameplayTag& Action, const FGameplayEventData& Data) const
{
	// 与建筑共用操作标识，未识别的请求不能回退为使用。
	if (IsRemovalAction(Action)) return Super::CanExecuteInteraction(Action, Data);
	const auto* Pawn = Cast<APawn>(Data.Instigator.Get());
	return CanUse(Pawn) && (Action == UseStation || (Action == ResumeStation && CanResume(Pawn)) ||
		(Action == StopStation && Worker == Pawn));
}

bool AAOWorkbench::ExecuteInteraction(const FGameplayTag& Action, const FGameplayEventData& Data)
{
	// 先路由公共建筑操作。角色共用开工和停工，玩家额外建立界面会话。
	if (IsRemovalAction(Action)) return Super::ExecuteInteraction(Action, Data);
	if (!HasAuthority() || !CanExecuteInteraction(Action, Data)) return false;
	APawn* Pawn = const_cast<APawn*>(Cast<APawn>(Data.Instigator.Get()));
	if (Action == StopStation)
	{
		StopWork();
		return true;
	}
	if (Action == ResumeStation)
	{
		if (!BeginWork(Pawn)) return false;
		Production->RefreshActiveCraftingTimer();
		return Worker == Pawn;
	}
	if (auto* Session = Pawn->GetController()->FindComponentByClass<UAOInteractionSessionComponent>())
	{
		if (!MenuClass) return false;
		Session->OpenWorkbench(this);
		return Session->GetCurrentInteractableActor() == this;
	}
	if (auto* Craft = Pawn->FindComponentByClass<UAOCraftingComponent>())
	{
		Craft->SetAIWorkbench(this);
		return true;
	}
	return false;
}

bool AAOWorkbench::TransferItem(APawn* Pawn, UAOInventoryComponent* Source, int32 SlotIndex)
{
	// 服务端只接收本设施和角色自己的背包、快捷栏，绝不接受客户端指定的任意落点。
	if (!HasAuthority() || !bUsesStationInventory || !CanUse(Pawn) || !IsValid(Source)) return false;
	if (Source == Input || Source == Output)
	{
		auto* From = CastChecked<UAOStationInventory>(Source);
		return From->Transfer(Source, SlotIndex, Pawn->FindComponentByClass<UAOBackPackComponent>()) ||
			From->Transfer(Source, SlotIndex, Pawn->FindComponentByClass<UAOQuickBarComponent>());
	}
	return Source->GetOwner() == Pawn && (Source->IsA<UAOBackPackComponent>() || Source->IsA<UAOQuickBarComponent>()) &&
		Input->Transfer(Source, SlotIndex, Input);
}

void AAOWorkbench::OnBuildingRemoved()
{
	// 移除成功才释放操作位、废弃所有未交付订单并关闭本设施的浏览会话，普通暂停和失败不会清退订单。
	if (!HasAuthority()) return;
	StopWork();
	Production->HandleOwnerRuntimeInterrupted();
	UAOInteractionSessionComponent::CloseSessionsForActor(this);
}

void AAOWorkbench::EndPlay(const EEndPlayReason::Type Reason)
{
	// 卸载和动态销毁均释放预约。计时与库存监听由生产组件 EndPlay 清理，不结算返还。
	StopWork();
	Super::EndPlay(Reason);
}
