#include "AOAIDebugSettings.h"
#include "AegisOdyssey/AOCombatMessageSubsystem.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "AIController.h"
#include "AegisOdyssey/AbilitySystem/AOAbilitySet.h"
#include "AegisOdyssey/Character/AOExtPawnComponent.h"
#include "AegisOdyssey/Character/AOPawnData.h"
#include "AegisOdyssey/AOGameplayTags.h"
#include "AegisOdyssey/Character/Enemies/AI/Decision/AOAIDecisionComponent.h"
#include "AegisOdyssey/Character/Enemies/AI/Decision/AOAIDecisionProfile.h"
#include "AegisOdyssey/Character/Interfaces/AOBotInterface.h"
#include "AegisOdyssey/Equipment/AOQuickBarComponent.h"
#include "AegisOdyssey/Inventory/AOBackPackComponent.h"
#include "AegisOdyssey/Inventory/AOInventoryItemDefinition.h"
#include "AegisOdyssey/Inventory/AOInventoryItemInstance.h"
#include "AegisOdyssey/Inventory/AOInventoryStatics.h"
#include "Containers/Ticker.h"
#include "DrawDebugHelpers.h"
#include "Editor.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Selection.h"
#include "EngineUtils.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Docking/TabManager.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "HAL/IConsoleManager.h"
#include "Input/Events.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Modules/ModuleManager.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationPath.h"
#include "PropertyCustomizationHelpers.h"
#include "ToolMenus.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SViewport.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "AegisOdysseyAIDebug"

namespace
{
// 标识可从编辑器工具菜单重新打开的同一面板。
const FName DebugTabId(TEXT("AOAIDebug"));

// 暂停状态由播放世界持有。编辑器内没有可用的播放世界时返回空。
UWorld* GetDebugPlayWorld()
{
	return GEditor && GEditor->IsPlayingSessionInEditor() ? GEditor->PlayWorld : nullptr;
}

// 反转编辑器的原生暂停状态，同进程播放世界一起切换，成功后通知编辑器。
bool ToggleDebugPause()
{
	UWorld* World = GetDebugPlayWorld();
	if (!World)
	{
		return false;
	}
	const bool bPause = !World->bDebugPauseExecution;
	if (!GEditor->SetPIEWorldsPaused(bPause))
	{
		return false;
	}
	if (bPause)
	{
		GEditor->PlaySessionPaused();
	}
	else
	{
		GEditor->PlaySessionResumed();
	}
	return true;
}

// 在游戏输入之前接收暂停键，使暂停后也能用同一个键继续。
class FAODebugPauseInput final : public IInputProcessor
{
public:
	// 暂停键仅响应输入事件，无需每帧维护按键状态。
	virtual void Tick(float, FSlateApplication&, TSharedRef<ICursor>) override {}

	// 只处理播放视口或调试页里的裸 P。文本录入、组合键和其它编辑器工作区由正常输入路由处理。
	virtual bool HandleKeyDownEvent(FSlateApplication& Slate, const FKeyEvent& Event) override
	{
		UWorld* World = GetDebugPlayWorld();
		if (!World || Event.GetKey() != EKeys::P || Event.IsControlDown() || Event.IsAltDown()
			|| Event.IsShiftDown() || Event.IsCommandDown())
		{
			return false;
		}
		const TSharedPtr<SWidget> Focus = Slate.GetKeyboardFocusedWidget();
		if (!Focus || Focus->GetTypeAsString().Contains(TEXT("EditableText")))
		{
			return false;
		}
		const UGameViewportClient* GameViewport = World->GetGameViewport();
		const TSharedPtr<SViewport> Viewport = GameViewport ? GameViewport->GetGameViewportWidget() : nullptr;
		const TSharedPtr<SDockTab> Tab = FGlobalTabmanager::Get()->FindExistingLiveTab(DebugTabId);
		const bool bInGameViewport = Viewport && (Viewport->HasKeyboardFocus() || Viewport->HasFocusedDescendants());
		const bool bInDebugTab = Tab && (Tab->HasKeyboardFocus() || Tab->HasFocusedDescendants());
		// 消费长按产生的重复事件，保持第一次按下时切换的状态。
		return (bInGameViewport || bInDebugTab) && (Event.IsRepeat() || ToggleDebugPause());
	}
};

// 一次会话的对象引用只从已加载世界解析。PIE 对原路径进行引擎标准重映射，避免读写编辑副本。
AActor* ResolveActor(const FSoftObjectPath& Path, const FWorldContext& Context)
{
	FSoftObjectPath WorldPath = Path;
	if (Context.WorldType == EWorldType::PIE)
	{
		WorldPath.FixupForPIE(Context.PIEInstance);
	}
	AActor* Actor = Cast<AActor>(WorldPath.ResolveObject());
	return IsValid(Actor) && Actor->GetWorld() == Context.World() ? Actor : nullptr;
}

// 工具支持快捷栏和背包两个普通物品入口。给定角色没有对应组件时，调用方显示原因。
UAOInventoryComponent* FindInventory(AActor& Actor, bool bQuickBar)
{
	return bQuickBar
		? static_cast<UAOInventoryComponent*>(Actor.FindComponentByClass<UAOQuickBarComponent>())
		: Actor.FindComponentByClass<UAOBackPackComponent>();
}

// 把配置转换成共享库存请求。不可加载的资源和非法数量留给调用方报告，避免发放不完整的批次。
bool AppendItem(FAOInventoryReceiveBatch& Batch, const FAOAIDebugStartingItem& Item)
{
	UClass* Definition = Item.Item.TryLoadClass<UAOInventoryItemDefinition>();
	if (!Definition || Definition->HasAnyClassFlags(CLASS_Abstract) || Item.Count <= 0)
	{
		return false;
	}
	FAOInventoryDefinitionEntry& Entry = Batch.DefinitionEntries.AddDefaulted_GetRef();
	Entry.Count = Item.Count;
	Entry.ItemDefinitionClass = Definition;
	return true;
}

// 全空快捷栏只有一件待发物品时，先选空槽 1，使首个物品进入未激活的槽 0。
// 已经有物品的快捷栏保持当前选择，避免工具误收起手里的装备。
void KeepEmptyQuickBarInactive(UAOInventoryComponent& Inventory, const FAOInventoryReceiveBatch& Batch)
{
	auto* QuickBar = Cast<UAOQuickBarComponent>(&Inventory);
	if (QuickBar && Batch.DefinitionEntries.Num() == 1 && Batch.DefinitionEntries[0].Count == 1
		&& QuickBar->GetInventorySlotCount() > 1
		&& !QuickBar->GetInventoryContainer().ContainsByPredicate([](const FAOInventoryEntry& Entry) { return Entry.Instance != nullptr; }))
	{
		QuickBar->SetActivateIndex(1);
	}
}

// 读取可编辑角色的真实属性。编辑态还没有 ASC 属性集时，从角色已配置的授予包取可选字段。
TArray<FGameplayAttribute> CollectAttributes(AActor& Actor)
{
	TArray<FGameplayAttribute> Result;
	if (UAbilitySystemComponent* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(&Actor))
	{
		ASC->GetAllAttributes(Result);
	}
	if (Actor.GetWorld()->WorldType == EWorldType::Editor)
	{
		const UAOExtPawnComponent* Extension = Actor.FindComponentByClass<UAOExtPawnComponent>();
		const UAOPawnData* PawnData = Extension ? Extension->GetPawnData<UAOPawnData>() : nullptr;
		// AI 控制器在接管时才把 BotPawnData 注入扩展组件。编辑态复用它读取的原始配置。
		if (!PawnData)
		{
			const auto* Bot = Cast<IAOBotInterface>(&Actor);
			PawnData = Bot ? Bot->GetPawnData() : nullptr;
		}
		if (PawnData)
		{
			for (const UAOAbilitySet* AbilitySet : PawnData->AbilitySets)
			{
				if (!AbilitySet)
				{
					continue;
				}
				for (const FAOAbilitySet_AttributeSet& Set : AbilitySet->AttributeSets)
				{
					for (TFieldIterator<FProperty> Property(Set.AttributeSet.Get()); Property; ++Property)
					{
						if (FGameplayAttribute::IsGameplayAttributeDataProperty(*Property))
						{
							Result.AddUnique(FGameplayAttribute(*Property));
						}
					}
				}
			}
		}
	}
	Result.RemoveAll([](const FGameplayAttribute& Attribute) { return !Attribute.IsValid(); });
	Result.Sort([](const FGameplayAttribute& Left, const FGameplayAttribute& Right) { return Left.GetName() < Right.GetName(); });
	return Result;
}
}

// 编辑器内同一组选中对象、调试状态和会话下发逻辑。入口可由面板和编辑器控制台共用。
class FAegisOdysseyEditorModule : public IModuleInterface
{
public:
	// 安装编辑器入口和轻量观察回调，编辑器模块卸载时成对移除。
	virtual void StartupModule() override
	{
		if (IsRunningCommandlet())
		{
			return;
		}
		FGlobalTabmanager::Get()->RegisterNomadTabSpawner(DebugTabId, FOnSpawnTab::CreateRaw(this, &FAegisOdysseyEditorModule::SpawnTab))
			.SetDisplayName(LOCTEXT("Title", "AI 调试工具"));
		UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FAegisOdysseyEditorModule::RegisterMenu));
		TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(this, &FAegisOdysseyEditorModule::Tick), 0.2f);
		PauseInput = MakeShared<FAODebugPauseInput>();
		FSlateApplication::Get().RegisterInputPreProcessor(PauseInput);
		DodgeDebugCommand = IConsoleManager::Get().RegisterConsoleCommand(
			TEXT("AO.Debug.PerfectDodge"), TEXT("1: show confirmed perfect dodges over the character in this play world. 0: stop."),
			FConsoleCommandWithWorldAndArgsDelegate::CreateRaw(this, &FAegisOdysseyEditorModule::SetDodgeDebug));
		ConsoleCommand = IConsoleManager::Get().RegisterConsoleCommand(
			TEXT("AO.AIDebug"), TEXT("Open | Select | Pick <actor object name> | Start | Stop | Pause | Inspect | Add <item class path> <count> [backpack] | Set <attribute> <value>"),
			FConsoleCommandWithArgsDelegate::CreateRaw(this, &FAegisOdysseyEditorModule::RunCommand));
	}

	// 先停止回调，再撤销外部入口并关闭面板，避免 Slate 控件继续访问已卸载模块。
	virtual void ShutdownModule() override
	{
		if (IsRunningCommandlet())
		{
			return;
		}
		ClearDodgeDebug();
		IConsoleManager::Get().UnregisterConsoleObject(DodgeDebugCommand);
		FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
		if (FSlateApplication::IsInitialized())
		{
			FSlateApplication::Get().UnregisterInputPreProcessor(PauseInput);
		}
		PauseInput.Reset();
		if (ConsoleCommand)
		{
			IConsoleManager::Get().UnregisterConsoleObject(ConsoleCommand);
		}
		UToolMenus::UnRegisterStartupCallback(this);
		UToolMenus::UnregisterOwner(this);
		if (const TSharedPtr<SDockTab> Tab = FGlobalTabmanager::Get()->FindExistingLiveTab(DebugTabId))
		{
			Tab->RequestCloseTab();
		}
		FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(DebugTabId);
	}

private:
	// 为该面板注册同一打开动作，菜单不维护对象选择。
	void RegisterMenu()
	{
		FToolMenuOwnerScoped Owner(this);
		UToolMenu* Menu = UToolMenus::Get()->ExtendMenu(TEXT("LevelEditor.MainMenu.Tools"));
		Menu->FindOrAddSection(TEXT("AegisOdyssey")).AddMenuEntry(
			DebugTabId, LOCTEXT("Title", "AI 调试工具"), LOCTEXT("MenuHint", "观察选中对象，调试 AI、属性和库存。"), FSlateIcon(),
			FUIAction(FExecuteAction::CreateLambda([] { FGlobalTabmanager::Get()->TryInvokeTab(DebugTabId); })));
	}

	// 直接从 PIE 选取的对象优先读同一运行实例，写入入口另验权威。编辑态路径只映射到非客户端 PIE 世界，
	// 世界已运行但副本未就绪时返回空，防止写入落到编辑副本。
	AActor* GetActor() const
	{
		if (RuntimeSelection.IsValid())
		{
			return RuntimeSelection.Get();
		}
		bool bHasPlayWorld = false;
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			if (Context.WorldType == EWorldType::PIE && Context.World())
			{
				bHasPlayWorld = true;
				if (Context.World()->GetNetMode() != NM_Client)
				{
					if (AActor* Actor = ResolveActor(Selection, Context))
					{
						return Actor;
					}
				}
			}
		}
		return bHasPlayWorld ? nullptr : Cast<AActor>(Selection.ResolveObject());
	}

	// 用稳定编辑路径找档案。只在明确编辑时创建新档案，观察和选择不会改动配置。
	FAOAIDebugTarget* GetConfig(bool bCreate = false) const
	{
		if (Selection.IsNull())
		{
			return nullptr;
		}
		auto& Targets = GetMutableDefault<UAOAIDebugSettings>()->Targets;
		if (FAOAIDebugTarget* Existing = Targets.FindByPredicate([this](const FAOAIDebugTarget& Target) { return Target.Actor == Selection; }))
		{
			return Existing;
		}
		if (!bCreate)
		{
			return nullptr;
		}
		auto& NewTarget = Targets.AddDefaulted_GetRef();
		NewTarget.Actor = Selection;
		return &NewTarget;
	}

	// 大纲选择仍可用于已有工作流，只接收单个对象。
	bool SelectActor()
	{
		return GEditor && GEditor->GetSelectedActorCount() == 1
			&& SelectActor(Cast<AActor>(GEditor->GetSelectedActors()->GetTop(AActor::StaticClass())));
	}

	// 大纲和面板共用追踪入口。切换时重置上个对象的草稿选项，等待选择的调试会随有效对象启动。
	// 从 PIE 选取时立即追踪该实例，有编辑副本时另记跨 PIE 的路径。
	bool SelectActor(AActor* Actor)
	{
		if (!IsValid(Actor) || !Actor->GetWorld() || Actor->IsActorBeingDestroyed())
		{
			return false;
		}
		RuntimeSelection.Reset();
		RouteOverride.Reset();
		ScoresOverride.Reset();
		AttributeToEdit = FGameplayAttribute();
		if (Actor->GetWorld()->WorldType == EWorldType::PIE)
		{
			RuntimeSelection = Actor;
			Selection = FSoftObjectPath(EditorUtilities::GetEditorWorldCounterpartActor(Actor));
		}
		else
		{
			Selection = FSoftObjectPath(Actor);
		}
		if (bWaitingForActor)
		{
			bDebugEnabled = true;
			bWaitingForActor = false;
		}
		Status = LOCTEXT("Selected", "已选择对象。");
		return true;
	}

	// 运行时优先枚举本编辑器进程的权威 PIE 对象。仅有客户端时可观察副本，写入仍由权限检查控制。
	TArray<AActor*> GetPickerActors() const
	{
		UWorld* ClientWorld = nullptr;
		UWorld* PickWorld = nullptr;
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			if (Context.WorldType == EWorldType::PIE && Context.World())
			{
				if (Context.World()->GetNetMode() != NM_Client)
				{
					PickWorld = Context.World();
					break;
				}
				ClientWorld = Context.World();
			}
		}
		if (!PickWorld)
		{
			PickWorld = ClientWorld ? ClientWorld : GEditor->GetEditorWorldContext().World();
		}
		TArray<AActor*> Actors;
		if (PickWorld)
		{
			for (TActorIterator<AActor> It(PickWorld); It; ++It)
			{
				if (It->IsListedInSceneOutliner())
				{
					Actors.Add(*It);
				}
			}
		}
		Actors.Sort([](const AActor& Left, const AActor& Right) { return Left.GetActorLabel() < Right.GetActorLabel(); });
		return Actors;
	}

	// 打开菜单时枚举当前世界。菜单只保留弱引用，结束 PIE 后点击旧项不会写到已销毁对象。
	TSharedRef<SWidget> BuildActorPicker()
	{
		FMenuBuilder Menu(true, nullptr, nullptr, true);
		const auto Actors = GetPickerActors();
		if (Actors.IsEmpty())
		{
			Menu.AddWidget(SNew(STextBlock).Text(LOCTEXT("NoActors", "当前场景没有可选对象。")), FText::GetEmpty());
		}
		for (AActor* Actor : Actors)
		{
			Menu.AddMenuEntry(FText::FromString(Actor->GetActorLabel()), FText::FromString(Actor->GetPathName()), FSlateIcon(),
				FUIAction(FExecuteAction::CreateLambda([this, Target = TWeakObjectPtr<AActor>(Actor)]
				{
					if (!SelectActor(Target.Get()))
					{
						Status = LOCTEXT("InvalidSelection", "对象已离开当前场景，请重新选择。");
					}
				})));
		}
		return Menu.MakeWidget();
	}

	// 开始后才能写入和绘制。没有场景对象时进入等待状态，下一次选择会完成启动。
	void StartDebug()
	{
		bDebugEnabled = GetActor() != nullptr;
		bWaitingForActor = !bDebugEnabled;
		Status = bDebugEnabled ? LOCTEXT("Started", "正在调试选中的对象。") : LOCTEXT("Pick", "请在场景或大纲中选择一个对象，也可从面板直接选取。");
	}

	// 结束观察和写入权限，保留选择方便对照静态信息。
	void StopDebug()
	{
		bDebugEnabled = false;
		bWaitingForActor = false;
		Status = LOCTEXT("Stopped", "调试已停止。");
	}

	// 将编辑态改动写进工具自己的配置。保存失败时恢复旧内容，避免界面给出虚假的成功反馈。
	bool ChangeConfig(TFunctionRef<void(FAOAIDebugTarget&)> Edit)
	{
		const TCHAR* CommandLine = FCommandLine::Get();
		// 引擎在这两类进程会跳过物理写入，TryUpdateDefaultConfigFile 仍可能返回成功。
		if (FParse::Param(CommandLine, TEXT("NoWrite"))
			|| (FParse::Param(CommandLine, TEXT("Multiprocess")) && !FParse::Param(CommandLine, TEXT("MultiprocessSaveConfig"))))
		{
			return false;
		}
		auto* Settings = GetMutableDefault<UAOAIDebugSettings>();
		const auto PreviousTargets = Settings->Targets;
		if (FAOAIDebugTarget* Target = GetConfig(true))
		{
			Edit(*Target);
			if (Settings->TryUpdateDefaultConfigFile())
			{
				return true;
			}
		}
		Settings->Targets = PreviousTargets;
		return false;
	}

	// 共享写入入口。编辑态保存开局清单，运行态只改变权威角色的实际库存。
	bool AddItem(const FAOAIDebugStartingItem& Item)
	{
		AActor* Actor = GetActor();
		if (!bDebugEnabled || !Actor || !FindInventory(*Actor, Item.bQuickBar))
		{
			Status = LOCTEXT("InventoryMissing", "请开启调试并选择有对应库存的对象。");
			return false;
		}
		FAOInventoryReceiveBatch Batch;
		if (!AppendItem(Batch, Item))
		{
			Status = LOCTEXT("InvalidItem", "请选择有效的物品定义和数量。");
			return false;
		}
		if (Actor->GetWorld()->WorldType == EWorldType::Editor)
		{
			const bool bSaved = ChangeConfig([&Item](FAOAIDebugTarget& Target) { Target.Items.Add(Item); });
			Status = bSaved ? LOCTEXT("ItemStaged", "已保存到下一次 PIE/SIE 的开局库存。") : LOCTEXT("SaveFailed", "工具配置保存失败。");
			return bSaved;
		}
		UAOInventoryComponent* Inventory = FindInventory(*Actor, Item.bQuickBar);
		if (!Actor->HasAuthority() || !Inventory->CanFullyAcceptInventoryBatch(Batch))
		{
			Status = LOCTEXT("NoRoom", "所选库存不可写，或容纳不下这批物品。");
			return false;
		}
		KeepEmptyQuickBarInactive(*Inventory, Batch);
		const bool bAdded = Inventory->TryAddInventoryBatch(Batch);
		Status = bAdded ? LOCTEXT("ItemLive", "已添加到当前运行实例。") : LOCTEXT("GrantFailed", "共享库存拒绝了这批物品。");
		return bAdded;
	}

	// 修改当前目标的属性基值。编辑态只保存入场覆盖，运行态确认属性集存在后交给 GAS 写入。
	bool SetAttribute(const FGameplayAttribute& Attribute, float Value)
	{
		AActor* Actor = GetActor();
		if (!bDebugEnabled || !Actor || !Attribute.IsValid() || !FMath::IsFinite(Value)
			|| !CollectAttributes(*Actor).Contains(Attribute))
		{
			Status = LOCTEXT("InvalidAttribute", "请开启调试并选择这个对象具备的属性与有效数值。");
			return false;
		}
		if (Actor->GetWorld()->WorldType == EWorldType::Editor)
		{
			const bool bSaved = ChangeConfig([&Attribute, Value](FAOAIDebugTarget& Target)
			{
				auto* Existing = Target.Attributes.FindByPredicate([&Attribute](const FAOAIDebugStartingAttribute& Entry) { return Entry.Attribute == Attribute; });
				(Existing ? *Existing : Target.Attributes.AddDefaulted_GetRef()) = {Attribute, Value};
			});
			Status = bSaved ? LOCTEXT("AttributeStaged", "已保存到下一次 PIE/SIE 的开局属性。") : LOCTEXT("SaveFailed", "工具配置保存失败。");
			return bSaved;
		}
		UAbilitySystemComponent* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Actor);
		if (!Actor->HasAuthority() || !ASC || !ASC->HasAttributeSetForAttribute(Attribute))
		{
			Status = LOCTEXT("AttributeUnavailable", "当前对象没有可写的属性集。");
			return false;
		}
		ASC->SetNumericAttributeBase(Attribute, Value);
		Status = LOCTEXT("AttributeChanged", "已通过 GAS 修改当前实例的属性基值。");
		return true;
	}

	// 等待目标开始播放、目标库存建槽以及属性系统取得角色后才发放。false 表示下个 tick 重试。
	// 已就绪后先校验库存容量再写入，缺失属性单独报告。true 表示本运行副本处理结束。
	bool ApplyStartup(AActor& Actor, const FAOAIDebugTarget& Target)
	{
		if (!Actor.HasActorBegunPlay())
		{
			return false;
		}
		UAOInventoryComponent* Inventories[] = {FindInventory(Actor, false), FindInventory(Actor, true)};
		FAOInventoryReceiveBatch Batches[2];
		for (const FAOAIDebugStartingItem& Item : Target.Items)
		{
			if (!AppendItem(Batches[Item.bQuickBar ? 1 : 0], Item))
			{
				UE_LOG(LogTemp, Warning, TEXT("[AOAIDebug] Invalid startup item for %s"), *Actor.GetPathName());
				return true;
			}
		}
		UAbilitySystemComponent* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(&Actor);
		if (!Target.Attributes.IsEmpty() && ASC && ASC->GetAvatarActor() != &Actor)
		{
			return false;
		}
		for (int32 Index = 0; Index < 2; ++Index)
		{
			if (!Batches[Index].IsEmpty())
			{
				if (!Inventories[Index])
				{
					UE_LOG(LogTemp, Warning, TEXT("[AOAIDebug] Missing startup inventory %d for %s"), Index, *Actor.GetPathName());
					return true;
				}
				if (!Inventories[Index]->GetInventorySlotCount())
				{
					return false;
				}
				if (!Inventories[Index]->CanFullyAcceptInventoryBatch(Batches[Index]))
				{
					UE_LOG(LogTemp, Warning, TEXT("[AOAIDebug] Startup inventory full for %s"), *Actor.GetPathName());
					return true;
				}
			}
		}
		for (int32 Index = 0; Index < 2; ++Index)
		{
			if (!Batches[Index].IsEmpty())
			{
				KeepEmptyQuickBarInactive(*Inventories[Index], Batches[Index]);
				if (!Inventories[Index]->TryAddInventoryBatch(Batches[Index]))
				{
					UE_LOG(LogTemp, Warning, TEXT("[AOAIDebug] Shared inventory refused startup contents for %s"), *Actor.GetPathName());
					return true;
				}
			}
		}
		for (const FAOAIDebugStartingAttribute& Entry : Target.Attributes)
		{
			if (Entry.Attribute.IsValid() && FMath::IsFinite(Entry.Value) && ASC && ASC->HasAttributeSetForAttribute(Entry.Attribute))
			{
				ASC->SetNumericAttributeBase(Entry.Attribute, Entry.Value);
			}
			else
			{
				UE_LOG(LogTemp, Warning, TEXT("[AOAIDebug] Startup attribute %s unavailable on %s"),
					*Entry.Attribute.GetName(), *Actor.GetPathName());
			}
		}
		UE_LOG(LogTemp, Display, TEXT("[AOAIDebug] Applied startup inventory and attributes to %s"), *Actor.GetPathName());
		return true;
	}

	// 每个新运行副本独立加载开局档案。开启观察并启用路线后才绘制选中对象的实际导航路径。
	bool Tick(float)
	{
		for (auto It = AppliedTargets.CreateIterator(); It; ++It)
		{
			if (!It->IsValid())
			{
				It.RemoveCurrent();
			}
		}
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			if (Context.WorldType != EWorldType::PIE || !Context.World() || Context.World()->GetNetMode() == NM_Client)
			{
				continue;
			}
			for (const FAOAIDebugTarget& Target : GetDefault<UAOAIDebugSettings>()->Targets)
			{
				AActor* Actor = ResolveActor(Target.Actor, Context);
				if (Actor && Actor->HasAuthority() && !AppliedTargets.Contains(Actor)
					&& (!Target.Items.IsEmpty() || !Target.Attributes.IsEmpty()) && ApplyStartup(*Actor, Target))
				{
					AppliedTargets.Add(Actor);
				}
			}
		}
		if (bWaitingForActor)
		{
			SelectActor();
		}
		if ((RouteOverride.IsSet() || ScoresOverride.IsSet())
			&& !GEditor->IsPlayingSessionInEditor())
		{
			RouteOverride.Reset();
			ScoresOverride.Reset();
		}
		if (bDebugEnabled && IsDisplayEnabled(true))
		{
			APawn* Pawn = Cast<APawn>(GetActor());
			const AAIController* Controller = Pawn ? Cast<AAIController>(Pawn->GetController()) : nullptr;
			if (const auto* Following = Controller ? Controller->GetPathFollowingComponent() : nullptr)
			{
				if (const auto Path = Following->GetPath(); Path.IsValid() && Path->IsValid())
				{
					const auto& Points = Path->GetPathPoints();
					for (int32 Index = 1; Index < Points.Num(); ++Index)
					{
						DrawDebugLine(Pawn->GetWorld(), Points[Index - 1].Location + FVector(0, 0, 18),
							Points[Index].Location + FVector(0, 0, 18), FColor::Cyan, false, 0.23f, 0, 3.0f);
					}
				}
			}
		}
		if (const auto Widget = ObjectDescription.Pin())
		{
			Widget->SetText(FText::FromString(DescribeActor()));
		}
		return true;
	}

	// 读取当前对象的显示选项。运行中临时开关覆盖档案，切换对象后重新使用其配置。
	bool IsDisplayEnabled(bool bRoute) const
	{
		const auto& Override = bRoute ? RouteOverride : ScoresOverride;
		const auto* Config = GetConfig();
		return Override.Get(Config ? (bRoute ? Config->bShowRoute : Config->bShowScores) : true);
	}

	// 停止运行时修改对象档案，运行中则只调整此次观察的显示内容。
	void SetDisplayEnabled(bool bRoute, bool bEnabled)
	{
		if (const AActor* Actor = GetActor(); Actor && Actor->GetWorld()->WorldType == EWorldType::Editor)
		{
			if (!ChangeConfig([bRoute, bEnabled](FAOAIDebugTarget& Target) { (bRoute ? Target.bShowRoute : Target.bShowScores) = bEnabled; }))
			{
				Status = LOCTEXT("SaveFailed", "工具配置保存失败。");
			}
		}
		else if (GetActor())
		{
			(bRoute ? RouteOverride : ScoresOverride) = bEnabled;
		}
	}

	// 读取对象信息和真实库存。编辑态展示稍后生效的配置，并把可配置属性单独标出。
	FString DescribeActor() const
	{
		AActor* Actor = GetActor();
		if (!Actor)
		{
			return TEXT("请先选择关卡中的一个对象。");
		}
		const bool bLive = Actor->GetWorld()->WorldType == EWorldType::PIE;
		const auto* Config = GetConfig();
		const FGuid ActorGuid = Actor->GetActorGuid();
		const FString Id = ActorGuid.IsValid() ? ActorGuid.ToString() : FString::Printf(TEXT("运行实例 %u"), Actor->GetUniqueID());
		FString Text = FString::Printf(TEXT("%s  ·  %s\n对象名 %s\nID %s\n路径 %s\n\n属性\n"),
			*Actor->GetActorLabel(), bLive ? TEXT("运行实例") : TEXT("编辑态"),
			*Actor->GetName(), *Id, *Actor->GetPathName());
		UAbilitySystemComponent* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Actor);
		for (const FGameplayAttribute& Attribute : CollectAttributes(*Actor))
		{
			const auto* Override = !bLive && Config ? Config->Attributes.FindByPredicate(
				[&Attribute](const FAOAIDebugStartingAttribute& Entry) { return Entry.Attribute == Attribute; }) : nullptr;
			if (Override)
			{
				Text += FString::Printf(TEXT("  %s  开局基值 %.2f\n"), *Attribute.GetName(), Override->Value);
			}
			else if (ASC && ASC->HasAttributeSetForAttribute(Attribute))
			{
				Text += FString::Printf(TEXT("  %s  %.2f  |  基值 %.2f\n"), *Attribute.GetName(), ASC->GetNumericAttribute(Attribute), ASC->GetNumericAttributeBase(Attribute));
			}
			else
			{
				Text += FString::Printf(TEXT("  %s  入场后初始化\n"), *Attribute.GetName());
			}
		}
		Text += bLive ? TEXT("\n当前库存\n") : TEXT("\n开局库存（PIE/SIE）\n");
		for (const bool bQuickBar : {true, false})
		{
			const UAOInventoryComponent* Inventory = FindInventory(*Actor, bQuickBar);
			Text += bQuickBar ? TEXT("  快捷栏\n") : TEXT("  背包\n");
			bool bHasItems = false;
			if (bLive && Inventory)
			{
				const auto Entries = Inventory->GetInventoryContainer();
				for (int32 Slot = 0; Slot < Entries.Num(); ++Slot)
				{
					if (const auto* Definition = Entries[Slot].Instance ? Entries[Slot].Instance->GetItemCDO() : nullptr)
					{
						Text += FString::Printf(TEXT("    槽 %d  %s × %d\n"), Slot, *Definition->DisplayName.ToString(), Entries[Slot].StackCount);
						bHasItems = true;
					}
				}
			}
			else if (Inventory && Config)
			{
				for (const auto& Item : Config->Items)
				{
					if (Item.bQuickBar == bQuickBar)
					{
						Text += FString::Printf(TEXT("    %s × %d\n"), *Item.Item.GetAssetName(), Item.Count);
						bHasItems = true;
					}
				}
			}
			if (!bHasItems)
			{
				Text += Inventory ? TEXT("    空\n") : TEXT("    无该组件\n");
			}
		}
		return Text;
	}

	// 按调试选项读取选中实例。编辑态展示配置，PIE 从服务器实例读取路线、评估时点和分数。
	// 交手反馈使用评估器写入的贡献，暂停时与同一轮欲望一起保留。
	FString DescribeAI() const
	{
		if (!bDebugEnabled || (!IsDisplayEnabled(false) && !IsDisplayEnabled(true)))
		{
			return FString();
		}
		const AActor* Actor = GetActor();
		const auto* Decision = Actor ? UAOAIDecisionComponent::FindAIDecisionComponent(Actor) : nullptr;
		if (!Decision)
		{
			return TEXT("该对象没有 AI 决策组件。");
		}
		const auto* ProfileField = FindFProperty<FObjectPropertyBase>(Decision->GetClass(), TEXT("DecisionProfile"));
		const auto* Profile = ProfileField ? Cast<UAOAIDecisionProfile>(ProfileField->GetObjectPropertyValue_InContainer(Decision)) : nullptr;
		FString Text;
		if (IsDisplayEnabled(true))
		{
			const APawn* Pawn = Cast<APawn>(Actor);
			const auto* Controller = Pawn ? Cast<AAIController>(Pawn->GetController()) : nullptr;
			const auto* Following = Controller ? Controller->GetPathFollowingComponent() : nullptr;
			const auto Path = Following ? Following->GetPath() : nullptr;
			Text += Path.IsValid() && Path->IsValid()
				? FString::Printf(TEXT("当前导航路线  %d 个路径点\n"), Path->GetPathPoints().Num())
				: TEXT("当前没有活动导航路线。\n");
		}
		if (!IsDisplayEnabled(false))
		{
			return Text;
		}
		Text += FString::Printf(TEXT("AI 决策配置 %s\n"), *GetNameSafe(Profile));
		if (Actor->GetWorld()->WorldType == EWorldType::Editor)
		{
			Text += TEXT("动态导航路线和评分将在 PIE/SIE 计算。\n");
			if (Profile)
			{
				for (const auto& Intent : Profile->IntentDefinitions)
				{
					Text += FString::Printf(TEXT("  %s  基础欲望 %d\n"), *Intent.IntentTag.ToString(), Intent.BaseDesire);
				}
			}
			return Text;
		}
		const UWorld* World = Actor->GetWorld();
		if (!Actor->HasAuthority())
		{
			return Text + TEXT("当前是客户端副本，请在服务端实例查看实时评分。");
		}

		// 使用决策组件实际写入的时点。世界时间继续走而评估停滞时，面板能区分两者。
		const auto* EvaluationTimeField = FindFProperty<FFloatProperty>(Decision->GetClass(), TEXT("LastCombatEvaluationTimeSeconds"));
		const float EvaluatedAt = EvaluationTimeField ? EvaluationTimeField->GetPropertyValue_InContainer(Decision) : -1.0f;
		const FAOAIDecisionCombatFacts& Facts = Decision->GetCombatFacts();
		Text += FString::Printf(TEXT("%s  |  世界 %.2f s"), World->IsPaused() ? TEXT("已暂停") : TEXT("实时"), World->GetTimeSeconds());
		if (EvaluatedAt >= 0.0f)
		{
			Text += FString::Printf(TEXT("  |  最近评估 %.2f s"), EvaluatedAt);
		}
		Text += TEXT("\n");
		if (Facts.bHasTarget)
		{
			Text += FString::Printf(TEXT("目标 %s  |  距离 %.1f cm  |  攻击射程 %.1f cm\n"),
				*GetNameSafe(Facts.CurrentTarget), Facts.TargetDistance, Facts.SelfAIAttackRange);
		}
		else
		{
			Text += TEXT("当前没有战斗目标。\n");
		}
		if (Facts.bHasTarget)
		{
			const auto& Threat = Facts.WeaponThreat;
			const FString Contact = Threat.ContactSeconds < 0.0f ? TEXT("未预计接触")
				: FString::Printf(TEXT("预计 %.0f 毫秒接触"), Threat.ContactSeconds * 1000.0f);
			Text += FString::Printf(TEXT("武器观测  %s  |  准备迹象 %.2f  |  %s\n来势 %.2f  |  %s  |  时机把握 %.2f\n"),
				Threat.bWeaponVisible ? TEXT("可见") : TEXT("未采到"), Threat.Windup,
				Threat.bInGuardReach ? TEXT("正面近身") : TEXT("未形成正面近身压力"), Threat.Pressure, *Contact, Threat.TimingConfidence);
		}
		FAOAIDecisionDebugSnapshot Snapshot;
		Decision->BuildDebugSnapshot(Snapshot);
		Text += FString::Printf(TEXT("当前意图 %s  |  提交 %s  |  待处理 %d\n"),
			*Snapshot.SelectedIntentTag.ToString(), *Snapshot.CurrentSubmittedDecisionTag.ToString(), Snapshot.DecisionQueueCount);
		for (const auto& Entry : Decision->GetIntentRuntimeStates())
		{
			Text += FString::Printf(TEXT("  %s  分数 %d  |  欲望 %d"), *Entry.Key.ToString(), Entry.Value.Score, Entry.Value.Desire);
			// 实时值保持原义。另列整段连续观测的峰值，正欲望消失两秒后隐藏，防止短机会漏过面板刷新。
			const float CueAge = World->GetTimeSeconds() - Entry.Value.LastDefenseCueTime;
			if (Entry.Value.LastDefenseCueTime >= 0.0f && CueAge >= 0.0f && CueAge <= 2.0f
				&& (Entry.Key == AOGameplayTags::AI_Intent_Block || Entry.Key == AOGameplayTags::AI_Intent_Parry))
			{
				Text += FString::Printf(TEXT("  |  最近峰值 欲望 %d / 分数 %d（上次观察于 %.1f 秒前）"),
					Entry.Value.PeakDefenseDesire, Entry.Value.PeakDefenseScore, CueAge);
			}
			if (Entry.Key == AOGameplayTags::AI_Intent_Attack)
			{
				Text += FString::Printf(TEXT("  |  交手 %+d"), Entry.Value.HitExchangeDesire);
			}
			Text += TEXT("\n");
		}
		return Text;
	}

	// 下拉列表打开时重读实际对象，避免在 PIE 切换期间继续使用上个对象的属性集合。
	void RefreshAttributeOptions()
	{
		AttributeOptions.Reset();
		if (AActor* Actor = GetActor())
		{
			for (const auto& Attribute : CollectAttributes(*Actor))
			{
				AttributeOptions.Add(MakeShared<FGameplayAttribute>(Attribute));
			}
		}
		if (const auto Combo = AttributePicker.Pin())
		{
			Combo->ClearSelection();
			Combo->RefreshOptions();
		}
	}

	// 控制台供编辑器内脚本复现操作，复用面板的选择、写入和读数入口。
	void RunCommand(const TArray<FString>& Args)
	{
		const FString Action = Args.IsEmpty() ? TEXT("Open") : Args[0];
		if (Action.Equals(TEXT("Open"), ESearchCase::IgnoreCase))
		{
			Status = FGlobalTabmanager::Get()->TryInvokeTab(DebugTabId).IsValid()
				? LOCTEXT("Opened", "已打开 AI 调试面板。")
				: LOCTEXT("OpenFailed", "AI 调试面板打开失败。");
		}
		else if (Action.Equals(TEXT("Select"), ESearchCase::IgnoreCase))
		{
			SelectActor();
		}
		else if (Action.Equals(TEXT("Pick"), ESearchCase::IgnoreCase) && Args.Num() == 2)
		{
			Status = LOCTEXT("PickNotFound", "当前场景没有这个对象。");
			for (AActor* Actor : GetPickerActors())
			{
				if (Actor->GetName().Equals(Args[1], ESearchCase::IgnoreCase))
				{
					SelectActor(Actor);
					break;
				}
			}
		}
		else if (Action.Equals(TEXT("Start"), ESearchCase::IgnoreCase))
		{
			StartDebug();
		}
		else if (Action.Equals(TEXT("Stop"), ESearchCase::IgnoreCase))
		{
			StopDebug();
		}
		else if (Action.Equals(TEXT("Pause"), ESearchCase::IgnoreCase))
		{
			if (ToggleDebugPause())
			{
				Status = GetDebugPlayWorld() && GetDebugPlayWorld()->bDebugPauseExecution
					? LOCTEXT("PlayPaused", "已暂停运行。")
					: LOCTEXT("PlayResumed", "已继续运行。");
			}
			else
			{
				Status = LOCTEXT("NoPlayWorld", "请先启动 PIE/SIE。");
			}
		}
		else if (Action.Equals(TEXT("Inspect"), ESearchCase::IgnoreCase))
		{
			UE_LOG(LogTemp, Display, TEXT("[AOAIDebug] Inspect\n%s\n%s"), *DescribeAI(), *DescribeActor());
		}
		else if (Action.Equals(TEXT("Add"), ESearchCase::IgnoreCase) && Args.Num() >= 3)
		{
			int32 Count = 0;
			if (LexTryParseString(Count, *Args[2]))
			{
				AddItem({FSoftClassPath(Args[1]), Count, Args.Num() < 4 || !Args[3].Equals(TEXT("backpack"), ESearchCase::IgnoreCase)});
			}
		}
		else if (Action.Equals(TEXT("Set"), ESearchCase::IgnoreCase) && Args.Num() == 3)
		{
			Status = LOCTEXT("InvalidAttribute", "请开启调试并选择这个对象具备的属性与有效数值。");
			float Value = 0.0f;
			if (AActor* Actor = GetActor(); Actor && LexTryParseString(Value, *Args[2]))
			{
				for (const auto& Attribute : CollectAttributes(*Actor))
				{
					if (Attribute.GetName().Equals(Args[1], ESearchCase::IgnoreCase))
					{
						SetAttribute(Attribute, Value);
						break;
					}
				}
			}
		}
		UE_LOG(LogTemp, Display, TEXT("[AOAIDebug] %s %s"), *Action, *Status.ToString());
	}

	// 构建工具面板。选取和修改使用会话入口，评分单独跟随 Slate 刷新。
	TSharedRef<SDockTab> SpawnTab(const FSpawnTabArgs&)
	{
		TSharedPtr<SComboBox<TSharedPtr<FGameplayAttribute>>> AttributeCombo;
		TSharedPtr<STextBlock> AIText;
		TSharedPtr<STextBlock> ObjectText;
		auto CanEdit = [this]
		{
			const AActor* Actor = GetActor();
			return bDebugEnabled && Actor && (Actor->GetWorld()->WorldType == EWorldType::Editor || Actor->HasAuthority());
		};
		TSharedRef<SDockTab> Tab = SNew(SDockTab).TabRole(ETabRole::NomadTab)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(8)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)
				[
					SNew(SButton)
					.IsEnabled_Lambda([] { return GetDebugPlayWorld() != nullptr; })
					.Text_Lambda([]
					{
						const UWorld* World = GetDebugPlayWorld();
						return World && World->bDebugPauseExecution ? LOCTEXT("ResumeButton", "继续 (P)") : LOCTEXT("PauseButton", "暂停 (P)");
					})
					.OnClicked_Lambda([] { ToggleDebugPause(); return FReply::Handled(); })
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)
				[
					SNew(SComboButton)
					.OnGetMenuContent(FOnGetContent::CreateRaw(this, &FAegisOdysseyEditorModule::BuildActorPicker))
					.ButtonContent()
					[
						SNew(STextBlock).Text_Lambda([this]
						{
							const AActor* Actor = GetActor();
							return Actor ? FText::FromString(Actor->GetActorLabel()) : LOCTEXT("PickActor", "选择对象");
						})
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)
				[
					SNew(SButton).Text(LOCTEXT("UseSelection", "从大纲选取"))
					.OnClicked_Lambda([this] { if (!SelectActor()) { Status = LOCTEXT("SingleActor", "请只选择一个场景对象。"); } return FReply::Handled(); })
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)
				[
					SNew(SButton).Text_Lambda([this] { return bDebugEnabled || bWaitingForActor ? LOCTEXT("Stop", "停止调试") : LOCTEXT("Start", "启动 AI 调试"); })
					.OnClicked_Lambda([this] { if (bDebugEnabled || bWaitingForActor) { StopDebug(); } else { StartDebug(); } return FReply::Handled(); })
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(6, 0)
				[
					SNew(SCheckBox).IsChecked_Lambda([this] { return IsDisplayEnabled(true) ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
					.OnCheckStateChanged_Lambda([this](ECheckBoxState State) { SetDisplayEnabled(true, State == ECheckBoxState::Checked); })
					[ SNew(STextBlock).Text(LOCTEXT("Route", "路线")) ]
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(6, 0)
				[
					SNew(SCheckBox).IsChecked_Lambda([this] { return IsDisplayEnabled(false) ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
					.OnCheckStateChanged_Lambda([this](ECheckBoxState State) { SetDisplayEnabled(false, State == ECheckBoxState::Checked); })
					[ SNew(STextBlock).Text(LOCTEXT("Scores", "行为分数")) ]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8, 4)
			[
				SNew(SHorizontalBox).IsEnabled_Lambda(CanEdit)
				+ SHorizontalBox::Slot().FillWidth(1)
				[
					SNew(SClassPropertyEntryBox).MetaClass(UAOInventoryItemDefinition::StaticClass()).AllowAbstract(false)
					.SelectedClass_Lambda([this] { return Cast<UClass>(ItemToAdd.Item.ResolveObject()); })
					.OnSetClass_Lambda([this](const UClass* Class) { ItemToAdd.Item = FSoftClassPath(Class); })
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(6, 0)
				[ SNew(SSpinBox<int32>).MinValue(1).MaxValue(9999).Value_Lambda([this] { return ItemToAdd.Count; }).OnValueChanged_Lambda([this](int32 Value) { ItemToAdd.Count = Value; }) ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(6, 0)
				[
					SNew(SCheckBox).IsChecked_Lambda([this] { return ItemToAdd.bQuickBar ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
					.OnCheckStateChanged_Lambda([this](ECheckBoxState State) { ItemToAdd.bQuickBar = State == ECheckBoxState::Checked; })
					[ SNew(STextBlock).Text(LOCTEXT("QuickBar", "快捷栏（未勾选放背包）")) ]
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[ SNew(SButton).Text(LOCTEXT("AddItem", "添加物品")).OnClicked_Lambda([this] { AddItem(ItemToAdd); return FReply::Handled(); }) ]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8, 4)
			[
				SNew(SHorizontalBox).IsEnabled_Lambda(CanEdit)
				+ SHorizontalBox::Slot().FillWidth(1)
				[
					SAssignNew(AttributeCombo, SComboBox<TSharedPtr<FGameplayAttribute>>)
					.OptionsSource(&AttributeOptions)
					.OnComboBoxOpening(FOnComboBoxOpening::CreateRaw(this, &FAegisOdysseyEditorModule::RefreshAttributeOptions))
					.OnGenerateWidget_Lambda([](TSharedPtr<FGameplayAttribute> Attribute) -> TSharedRef<SWidget>
					{
						return SNew(STextBlock).Text(FText::FromString(Attribute->GetName()));
					})
					.OnSelectionChanged_Lambda([this](TSharedPtr<FGameplayAttribute> Attribute, ESelectInfo::Type) { AttributeToEdit = Attribute.IsValid() ? *Attribute : FGameplayAttribute(); })
					[ SNew(STextBlock).Text_Lambda([this] { return AttributeToEdit.IsValid() ? FText::FromString(AttributeToEdit.GetName()) : LOCTEXT("SelectAttribute", "选择属性"); }) ]
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(6, 0)
				[ SNew(SSpinBox<float>).Value_Lambda([this] { return AttributeValue; }).OnValueChanged_Lambda([this](float Value) { AttributeValue = Value; }) ]
				+ SHorizontalBox::Slot().AutoWidth()
				[ SNew(SButton).Text(LOCTEXT("SetAttribute", "修改属性基值")).OnClicked_Lambda([this] { SetAttribute(AttributeToEdit, AttributeValue); return FReply::Handled(); }) ]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8, 4)
			[ SNew(STextBlock).Text_Lambda([this] { return Status; }) ]
			+ SVerticalBox::Slot().FillHeight(1).Padding(8, 4)
			[
				SNew(SScrollBox)
				+ SScrollBox::Slot()
				[ SAssignNew(AIText, STextBlock).Text(FText::FromString(DescribeAI())) ]
				+ SScrollBox::Slot().Padding(0, 8, 0, 0)
				[ SAssignNew(ObjectText, STextBlock) ]
			]
		];
		AttributePicker = AttributeCombo;
		ObjectDescription = ObjectText;
		// 评分跟随面板绘制，每 0.1 秒读一次最新快照。关掉面板时 Slate 会注销它自己的定时器。
		AIText->RegisterActiveTimer(0.1f, FWidgetActiveTimerDelegate::CreateLambda(
			[this, TextWidget = TWeakPtr<STextBlock>(AIText)](double, float)
			{
				if (const auto Widget = TextWidget.Pin())
				{
					Widget->SetText(FText::FromString(DescribeAI()));
					return EActiveTimerReturnType::Continue;
				}
				return EActiveTimerReturnType::Stop;
			}));
		return Tab;
	}

	// 编辑场景中被追踪对象的稳定路径，PIE 同一对象通过它映射。
	FSoftObjectPath Selection;

	// 从 PIE 直接选中的实例以弱引用追踪。结束播放后，已放置对象仍可沿编辑路径选择。
	TWeakObjectPtr<AActor> RuntimeSelection;

	// 已尝试完成开局发放的运行实例，下一次 PIE 会得到新的弱引用。
	TSet<TWeakObjectPtr<AActor>> AppliedTargets;

	// 启动按钮是否还在等待对象选择。
	bool bWaitingForActor = false;

	// 当前是否开启调试观察及写入授权。
	bool bDebugEnabled = false;

	// 运行中对选中对象的临时路线开关，空值沿用编辑档案。
	TOptional<bool> RouteOverride;

	// 运行中对选中对象的临时评分开关，空值沿用编辑档案。
	TOptional<bool> ScoresOverride;

	// 物品选择器待提交的库存修改草稿。
	FAOAIDebugStartingItem ItemToAdd;

	// 当前对象的属性选择项，打开菜单时重读。
	TArray<TSharedPtr<FGameplayAttribute>> AttributeOptions;

	// 属性选择控件由面板持有。重新读取候选后通知列表刷新。
	TWeakPtr<SComboBox<TSharedPtr<FGameplayAttribute>>> AttributePicker;

	// 已打开面板的对象文字，身份、属性和库存均从同一对象读取。
	TWeakPtr<STextBlock> ObjectDescription;

	// 属性修改草稿所选择的 GAS 字段。
	FGameplayAttribute AttributeToEdit;

	// 属性修改草稿中的基值。
	float AttributeValue = 0.0f;

	// 最近一次工具操作的反馈，面板和控制台共用。
	FText Status = LOCTEXT("Initial", "选择关卡中的一个对象。");

	// 编辑器清理时用于注销观察回调。
	FTSTicker::FDelegateHandle TickHandle;

	// Slate 中的暂停键监听，随编辑器模块注册和注销。
	TSharedPtr<IInputProcessor> PauseInput;

	// 编辑器清理时用于注销同一控制台命令。
	void ClearDodgeDebug()
	{
		if (DodgeDebugFeed.IsValid())
		{
			DodgeDebugFeed->OnCombatResultMessage.Remove(DodgeDebugHandle);
		}
		DodgeDebugFeed.Reset();
	}

	void SetDodgeDebug(const TArray<FString>& Args, UWorld* World)
	{
		ClearDodgeDebug();
		if (Args.Num() != 1 || Args[0] != TEXT("1") || !World || !World->IsGameWorld())
		{
			return;
		}
		DodgeDebugFeed = World->GetSubsystem<UAOCombatMessageSubsystem>();
		DodgeDebugHandle = DodgeDebugFeed->OnCombatResultMessage.AddLambda([](const FAOCombatResultMessage& Result)
		{
			AActor* Defender = Result.Target;
			if (Result.ResultType != EAOCombatResultType::PerfectDodge || !IsValid(Defender))
			{
				return;
			}
			for (auto It = Defender->GetWorld()->GetPlayerControllerIterator(); It; ++It)
			{
				APlayerController* PC = It->Get();
				if (PC && PC->IsLocalController() && PC->GetHUD())
				{
					const FVector Offset(0, 0, Defender->GetSimpleCollisionHalfHeight() + 32);
					PC->GetHUD()->AddDebugText(TEXT("完美闪避"), Defender, 0.85f, Offset, Offset,
						FColor(75, 245, 235), true, false, true, nullptr, 1.4f, true);
				}
			}
		});
	}

	TWeakObjectPtr<UAOCombatMessageSubsystem> DodgeDebugFeed;
	FDelegateHandle DodgeDebugHandle;
	IConsoleObject* DodgeDebugCommand = nullptr;
	IConsoleObject* ConsoleCommand = nullptr;
};

IMPLEMENT_MODULE(FAegisOdysseyEditorModule, AegisOdysseyEditor)

#undef LOCTEXT_NAMESPACE
