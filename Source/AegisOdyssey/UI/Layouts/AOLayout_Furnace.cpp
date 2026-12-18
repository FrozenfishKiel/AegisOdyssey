#include "AOLayout_Furnace.h"

#include "AegisOdyssey/AOGameplayTags.h"
#include "AegisOdyssey/Crafting/AOWorkbench.h"
#include "AegisOdyssey/Crafting/Components/AOCraftingComponent.h"
#include "AegisOdyssey/Equipment/AOQuickBarComponent.h"
#include "AegisOdyssey/Interaction/AOInteractionSessionComponent.h"
#include "AegisOdyssey/Interaction/Session/AOInteractionSessionModel.h"
#include "AegisOdyssey/Inventory/AOBackPackComponent.h"
#include "AegisOdyssey/Inventory/AOInventoryItemInstance.h"
#include "AegisOdyssey/UI/Common/Inventory/AOContainerSlot.h"
#include "AegisOdyssey/UI/ViewModel/AOCombatFeedbackBlueprintLibrary.h"
#include "AegisOdyssey/UI/ViewModel/MVVM_Crafting.h"
#include "Blueprint/DragDropOperation.h"
#include "Components/WrapBox.h"
#include "GameFramework/Pawn.h"
#include "Input/CommonUIInputTypes.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AOLayout_Furnace)

UAOLayout_Furnace::UAOLayout_Furnace(const FObjectInitializer& Initializer)
	: Super(Initializer)
{
	// 允许菜单接收焦点，由 CommonUI 在激活时切换输入模式，避免同时触发角色动作。
	InputConfig = EAOWidgetInputMode::Menu;
	bIsBackHandler = true;
	SetIsFocusable(true);
}

void UAOLayout_Furnace::NativeOnInitialized()
{
	// 两个按键都走会话基类的关闭流程，不向生产组件发送停工请求。
	Super::NativeOnInitialized();
	const auto Close = FSimpleDelegate::CreateUObject(this, &ThisClass::DeactivateWidget);
	RegisterUIActionBinding(FBindUIActionArgs(FUIActionTag::ConvertChecked(AOGameplayTags::UI_ACTION_INVENTORY), false, Close));
	RegisterUIActionBinding(FBindUIActionArgs(FUIActionTag::ConvertChecked(AOGameplayTags::UI_ACTION_ESCAPE), false, Close));
}

void UAOLayout_Furnace::NativeOnActivated()
{
	// 会话可能早于激活到达。此时直接读取目标，否则等待会话通知。
	Super::NativeOnActivated();
	if (InteractionSessionModel)
		BindFurnace(Cast<AAOWorkbench>(InteractionSessionModel->GetInteractableActor()));
}

void UAOLayout_Furnace::HandleInteractionSessionChanged(UAOInteractionSessionModel* NewSessionModel)
{
	// 只让前台菜单接收新库存，后台或已结束的会话立即断开。
	Super::HandleInteractionSessionChanged(NewSessionModel);
	BindFurnace(IsActivated() && NewSessionModel ? Cast<AAOWorkbench>(NewSessionModel->GetInteractableActor()) : nullptr);
}

void UAOLayout_Furnace::NativeOnDeactivated()
{
	// 先退订并移除两区格子，会话仍匹配时基类才请求关闭。
	BindFurnace(nullptr);
	Super::NativeOnDeactivated();
}

void UAOLayout_Furnace::BindFurnace(AAOWorkbench* Furnace)
{
	// 先退订旧炉，再清空两区。即使建筑已销毁也不能留下可点击的旧物品。
	if (AAOWorkbench* Previous = BoundFurnace.Get())
	{
		Previous->GetInputInventory()->OnInventoryObservedChanged.RemoveAll(this);
		Previous->GetOutputInventory()->OnInventoryObservedChanged.RemoveAll(this);
	}
	BoundFurnace.Reset();
	if (!FurnaceInput || !FurnaceOutput) return;
	FurnaceInput->ClearChildren();
	FurnaceOutput->ClearChildren();
	if (!IsValid(Furnace) || !Furnace->GetInputInventory() || !Furnace->GetOutputInventory() || !SlotClass) return;

	// 两个库存独立复制，首次取快照后只刷新发生变化的区域。
	BoundFurnace = Furnace;
	Furnace->GetInputInventory()->OnInventoryObservedChanged.AddUObject(this, &ThisClass::RefreshStore, true);
	Furnace->GetOutputInventory()->OnInventoryObservedChanged.AddUObject(this, &ThisClass::RefreshStore, false);
	RefreshStore(true);
	RefreshStore(false);

	// 初次打开时展示首个可见配方的用料。只有视图已切到本炉且玩家尚未选择时才设默认值。
	auto* View = UAOCombatFeedbackBlueprintLibrary::GetCraftingViewModel(this);
	auto* Crafting = View ? View->GetObservedCraftingComponent() : nullptr;
	if (Crafting && Crafting->GetCurrentWorkbench() == Furnace && View->GetSelectedRecipeRowName().IsNone())
	{
		const auto Recipes = View->GetRecipeList();
		if (!Recipes.IsEmpty()) View->SetSelectedRecipeRowName(Recipes[0].RecipeRowName);
	}
}

void UAOLayout_Furnace::RefreshStore(bool bInput)
{
	// 只在容量变化时增减控件。鼠标交给容器格处理，炉料和成品各自选择。
	AAOWorkbench* Furnace = BoundFurnace.Get();
	if (!Furnace) return;
	auto* Store = bInput ? Furnace->GetInputInventory() : Furnace->GetOutputInventory();
	UWrapBox* Panel = bInput ? FurnaceInput.Get() : FurnaceOutput.Get();
	UAOContainerSlot::RefreshStationSlots(*Panel, *Store, SlotClass);
}

bool UAOLayout_Furnace::Deposit(const UAOInventoryUI* ItemSlot)
{
	// 会话被替换或拖拽途中换物时丢弃旧输入，存取权限由服务端再次检查。
	AAOWorkbench* Furnace = BoundFurnace.Get();
	APawn* Pawn = GetOwningPlayerPawn();
	auto* Owner = InteractionSessionModel ? InteractionSessionModel->GetOwnerSessionComponent() : nullptr;
	if (!Furnace || !Pawn || !Owner || Owner->GetCurrentSessionModel() != InteractionSessionModel ||
		InteractionSessionModel->GetInteractableActor() != Furnace) return false;

	UAOInventoryComponent* Store = nullptr;
	UAOInventoryItemInstance* Item = nullptr;
	int32 Index = INDEX_NONE;
	if (!ItemSlot || !ItemSlot->TryResolveInventorySlotContext(Store, Index, Item) || !IsValid(Store) || !IsValid(Item)) return false;
	const auto* Entry = Store->GetInventoryEntryAtSlot(Index);
	if (!Entry || Entry->Instance != Item) return false;

	// 生产存入仍只接受操作者本人的随身库存，不能从旁边的箱子或成品区直接转入。
	if (Store->GetOwner() != Pawn || !(Store->IsA<UAOBackPackComponent>() || Store->IsA<UAOQuickBarComponent>())) return false;
	auto* Crafting = Pawn->FindComponentByClass<UAOCraftingComponent>();
	return Crafting && Crafting->RequestStationTransfer(Furnace, Store, Index);
}

bool UAOLayout_Furnace::NativeOnDrop(const FGeometry& Geometry, const FDragDropEvent& Event, UDragDropOperation* Operation)
{
	// 用缩放后的炉料区判定落点。成品区和其余区域不接受投料。
	if (Operation && FurnaceInput && FurnaceInput->GetCachedGeometry().IsUnderLocation(Event.GetScreenSpacePosition()))
		return Deposit(Cast<UAOInventoryUI>(Operation->Payload));
	return Super::NativeOnDrop(Geometry, Event, Operation);
}
