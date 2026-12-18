#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "AIController.h"
#include "AegisOdyssey/AOGameplayTags.h"
#include "AegisOdyssey/AbilitySystem/AOAbilitySystem.h"
#include "AegisOdyssey/Character/AOCharacter.h"
#include "AegisOdyssey/Character/AOExtPawnComponent.h"
#include "AegisOdyssey/Character/AOPawnData.h"
#include "AegisOdyssey/Character/Enemies/AI/Decision/AOAIDecisionComponent.h"
#include "AegisOdyssey/Character/Enemies/AI/Decision/AOAIDecisionProfile.h"
#include "AegisOdyssey/Character/Enemies/AI/StateTree/Conditions/STC_AIDecisionIntentMatches.h"
#include "AegisOdyssey/Character/Enemies/AI/StateTree/Evaluator/STE_UpdateCombatDecision.h"
#include "AegisOdyssey/Character/Enemies/AI/StateTree/Evaluator/STE_UpdateCurrentTarget.h"
#include "AegisOdyssey/SkillSystem/Abilities/AOSkillAbility_Fireball.h"
#include "AegisOdyssey/SkillSystem/Components/AOSkillComponent.h"
#include "AegisOdyssey/SkillSystem/Core/AOSkillDefinition.h"
#include "AegisOdyssey/SkillSystem/Core/AOSkillInstance.h"
#include "AegisOdyssey/StateTree/AI/Enemies/AOAILogicStateTreeComponentBase.h"
#include "AegisOdyssey/StateTree/Conditions/STC_ActorHasMatchTag.h"
#include "AegisOdyssey/StateTree/Tasks/STT_DebugPrintOnScreen.h"
#include "AegisOdyssey/StateTree/Tasks/STT_TriggerSkillSlotCommand.h"
#include "Components/GameFrameworkComponentManager.h"
#include "Components/StateTreeComponentSchema.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/WorldSettings.h"
#include "LoadingScreenManager.h"
#include "Misc/AutomationTest.h"
#include "NativeGameplayTags.h"
#include "StateTree.h"
#include "StateTreeCompilerLog.h"
#include "StateTreeEditorData.h"
#include "StateTreeEditingSubsystem.h"
#include "StateTreeState.h"
#include "Tests/AutomationCommon.h"
#include "UObject/UnrealType.h"

// 评估器用于提交、行为分支用于收件的测试意图。
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AISkillTest_Intent, "AI.Intent.Test.Fireball");
// 决策配置用来定位已装备火球实例的身份。
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AISkillTest_Skill, "Skill.Test.AI.Fireball");
// GAS 冷却效果实际拥有的技能身份。
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AISkillTest_Cooldown, "Skill.Cooldown.Test.AI.Fireball");
// 控制测试树是否允许进入执行状态，关上时仍接收请求。
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_AISkillTest_ExecutionWindow, "AI.Test.SkillExecutionWindow");

// 在实际 StateTree 和 GAS 上验证请求等待、真实冷却失败，以及记忆留存和评分衰减各自的结果。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAISkillCooldownFeedbackTest,
	"AegisOdyssey.AI.SkillDecision.CooldownFeedback",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// 用带技能组件与 ASC 的角色编译并运行一棵树。先关闭执行窗口以验证提交，
// 再放行两次实际尝试，推进世界时间并更换技能，最后覆盖主动停树和自行结束时的请求与订阅。
bool FAISkillCooldownFeedbackTest::RunTest(const FString& Parameters)
{
	// 使用引擎测试世界建立 GameInstance 和真实模块子系统，角色组件仍走正常初始化。
	FTestWorldWrapper TestWorld;
	if (!TestTrue(TEXT("应建立带 GameInstance 的测试世界"), TestWorld.CreateTestWorld(EWorldType::Game)))
	{
		return false;
	}
	UWorld* World = TestWorld.GetTestWorld();
	World->GetWorldSettings()->DefaultGameMode = AGameModeBase::StaticClass();
	UGameInstance* GameInstance = World->GetGameInstance();
	// 临时游戏世界没有视口。只停掉该世界的加载界面，让完整的游戏 Tick 正常推进。
	if (ULoadingScreenManager* LoadingScreen = GameInstance->GetSubsystem<ULoadingScreenManager>())
	{
		LoadingScreen->SetTickableTickType(ETickableTickType::Never);
	}
	UGameFrameworkComponentManager* Manager = GameInstance->GetSubsystem<UGameFrameworkComponentManager>();
	if (!TestNotNull(TEXT("应存在角色初始化状态管理器"), Manager))
	{
		return false;
	}
	// 实际游戏由 GameInstance 配置角色的初始化顺序，测试世界声明同一组阶段。
	Manager->RegisterInitState(AOGameplayTags::InitState_Spawned, false, FGameplayTag());
	Manager->RegisterInitState(AOGameplayTags::InitState_DataAvailable, false, AOGameplayTags::InitState_Spawned);
	Manager->RegisterInitState(AOGameplayTags::InitState_DataInitialized, false, AOGameplayTags::InitState_DataAvailable);
	Manager->RegisterInitState(AOGameplayTags::InitState_GameplayReady, false, AOGameplayTags::InitState_DataInitialized);

	AAOCharacter* Pawn = World->SpawnActor<AAOCharacter>();
	AAIController* Controller = World->SpawnActor<AAIController>();
	if (!TestNotNull(TEXT("应生成可被 AI 接管的角色"), Pawn) || !TestNotNull(TEXT("应生成 AI 控制器"), Controller))
	{
		return false;
	}
	Controller->Possess(Pawn);
	UAOAbilitySystem* ASC = Pawn->GetSourceASC();
	UAOSkillComponent* Skills = UAOSkillComponent::FindSkillComponent(Pawn);
	UAOAILogicStateTreeComponentBase* Behavior = NewObject<UAOAILogicStateTreeComponentBase>(Pawn);
	Pawn->AddInstanceComponent(Behavior);
	Behavior->RegisterComponent();
	UAOExtPawnComponent* Extension = UAOExtPawnComponent::FindAOExtPawnComponent(Pawn);
	UAOAIDecisionComponent* Decision = UAOAIDecisionComponent::FindAIDecisionComponent(Pawn);
	if (!TestNotNull(TEXT("应存在角色扩展组件"), Extension) || !TestNotNull(TEXT("应存在决策组件"), Decision)
		|| !TestNotNull(TEXT("应存在角色自带的技能组件"), Skills) || !TestNotNull(TEXT("应存在角色自带的 ASC"), ASC))
	{
		return false;
	}
	// 正常角色先有 PawnData，扩展组件在初始化 ASC 时会从这里读取预设授予项。
	Extension->SetDataPawn(NewObject<UAOPawnData>(Pawn));
	Extension->InitializeAbilitySystem(ASC, Pawn);
	if (!TestTrue(TEXT("应按引擎生命周期初始化角色组件"), TestWorld.BeginPlayInTestWorld()))
	{
		TestWorld.ForwardErrorMessages(this);
		return false;
	}

	UAOSkillDefinition* Fireball = NewObject<UAOSkillDefinition>(Skills);
	Fireball->PrimarySkillTag = TAG_AISkillTest_Skill;
	Fireball->AbilityClass = UAOSkillAbility_Fireball::StaticClass();
	Fireball->CooldownDuration = 6.0f;
	Fireball->CooldownTags.AddTag(TAG_AISkillTest_Cooldown);
	UAOSkillInstance* Skill = Skills->CreateSkillInstance(Fireball, nullptr);
	if (!TestNotNull(TEXT("应通过正式技能组件创建实例"), Skill)
		|| !TestTrue(TEXT("应通过真实装配授予技能"), Skills->EquipSkillInstanceToSlot(Skill, 0)))
	{
		return false;
	}

	UAOAIDecisionProfile* Profile = NewObject<UAOAIDecisionProfile>(Decision);
	FAOAIDecisionIntentDefinition& FireballIntent = Profile->IntentDefinitions.AddDefaulted_GetRef();
	FireballIntent.IntentTag = TAG_AISkillTest_Intent;
	FireballIntent.SkillTag = TAG_AISkillTest_Skill;
	FireballIntent.bRequireTarget = false;
	FireballIntent.MaxOutstandingSkillRequests = 2;
	FireballIntent.BaseDesire = 100;
	FireballIntent.SkillCooldownPenalty = 55;
	FireballIntent.RepeatPenalty = 10;
	FAOAIDecisionIntentDefinition& Alternative = Profile->IntentDefinitions.AddDefaulted_GetRef();
	Alternative.IntentTag = AOGameplayTags::AI_Intent_Strafe;
	Alternative.bRequireTarget = false;
	Alternative.BaseDesire = 50;
	const FObjectProperty* ProfileProperty = FindFProperty<FObjectProperty>(Decision->GetClass(), TEXT("DecisionProfile"));
	if (!TestNotNull(TEXT("应找到可配置的决策资源属性"), ProfileProperty))
	{
		return false;
	}
	ProfileProperty->SetObjectPropertyValue_InContainer(Decision, Profile);

	UStateTree* Tree = NewObject<UStateTree>(Behavior);
	UStateTreeEditorData* EditorData = NewObject<UStateTreeEditorData>(Tree);
	Tree->EditorData = EditorData;
	EditorData->Schema = NewObject<UStateTreeComponentSchema>(EditorData);
	EditorData->AddEvaluator<FSTE_UpdateCurrentTarget>();
	EditorData->AddEvaluator<FSTE_UpdateCombatDecision>();
	// 使用正式的目标评估器提供输入，保持与项目行为树一致的依赖方向。
	for (const TCHAR* Property : { TEXT("CurrentTarget"), TEXT("DistanceToTarget"), TEXT("bIsInAttackRange"), TEXT("bHasTarget") })
	{
		if (!TestTrue(FString::Printf(TEXT("应绑定战斗评估器的目标输入 %s"), Property),
			EditorData->AddPropertyBinding(EditorData->Evaluators[0], Property, EditorData->Evaluators[1], Property)))
		{
			return false;
		}
	}
	UStateTreeState& Root = EditorData->AddRootState();
	UStateTreeState& Idle = Root.AddChildState(TEXT("Wait for execution window"));
	UStateTreeState& CastSkill = Root.AddChildState(TEXT("Attempt received skill"));
	// 无任务的叶状态会自动完成。使用静默的持续任务，让执行窗口能跨多个帧保持关闭。
	FSTT_DebugPrintOnScreenInstanceData& Wait = Idle.AddTask<FSTT_DebugPrintOnScreen>().GetInstanceData();
	Wait.bPrintOnEnter = false;
	Wait.bPrintOnTick = false;
	CastSkill.AddEnterCondition<FSTC_ActorHasMatchTag>().GetInstanceData().InTag = TAG_AISkillTest_ExecutionWindow;
	FAIDecisionIntentMatchesInstanceData& Condition = CastSkill.AddEnterCondition<FSTC_AIDecisionIntentMatches>().GetInstanceData();
	Condition.ExpectedIntentTag = TAG_AISkillTest_Intent;
	Condition.bMatchReceivedSkillRequest = true;
	CastSkill.AddTask<FSTT_TriggerSkillSlotCommand>().GetInstanceData().DecisionIntentTag = TAG_AISkillTest_Intent;
	Idle.AddTransition(EStateTreeTransitionTrigger::OnTick, EStateTreeTransitionType::GotoState, &CastSkill);
	CastSkill.AddTransition(EStateTreeTransitionTrigger::OnStateCompleted, EStateTreeTransitionType::GotoState, &Idle);
	FStateTreeCompilerLog CompilerLog;
	if (!TestTrue(TEXT("应编译使用实际评估器、条件和任务的树"), UStateTreeEditingSubsystem::CompileStateTree(Tree, CompilerLog)))
	{
		return false;
	}

	Behavior->SetStateTree(Tree);
	Behavior->StartLogic();
	if (!TestTrue(TEXT("应正常启动实际行为树"), Behavior->IsRunning()))
	{
		return false;
	}
	for (int32 Step = 0; Step < 4; ++Step)
	{
		TestWorld.TickTestWorld(0.05f);
	}
	TestEqual(TEXT("关闭执行窗口时两条相同请求都被接收，第三条留给决策选择其他意图"),
		Behavior->CountSkillRequests(TAG_AISkillTest_Intent, *Skill), 2);
	TestEqual(TEXT("名额用尽后从其他候选选出走位"), Decision->GetTacticalState().CurrentMainIntentTag, FGameplayTag(AOGameplayTags::AI_Intent_Strafe));
	TestEqual(TEXT("仅接收和等待不会产生尝试记忆"), Decision->GetRecentSkillAttempts().Num(), 0);

	ASC->AddLooseGameplayTag(TAG_AISkillTest_ExecutionWindow);
	for (int32 Step = 0; Step < 8 && Decision->GetRecentSkillAttempts().IsEmpty(); ++Step)
	{
		TestWorld.TickTestWorld(0.05f);
	}
	if (!TestEqual(TEXT("打开窗口后应进入第一个技能尝试"), Decision->GetRecentSkillAttempts().Num(), 1))
	{
		return false;
	}
	TestTrue(TEXT("第一条通过实际 GAS 提交"), Decision->GetRecentSkillAttempts().First().bCommitted);
	TestTrue(TEXT("实际技能提交应产生冷却效果"), Skills->IsSkillInstanceOnCooldown(Skill));
	ASC->CancelAbilityHandle(Skills->GetSkillSlots()[0].GrantedAbilitySpecHandle);

	for (int32 Step = 0; Step < 12 && Decision->GetRecentSkillAttempts().Num() < 2; ++Step)
	{
		TestWorld.TickTestWorld(0.05f);
	}
	ASC->RemoveLooseGameplayTag(TAG_AISkillTest_ExecutionWindow);
	if (!TestEqual(TEXT("第二条也应抵达 GAS"), Decision->GetRecentSkillAttempts().Num(), 2))
	{
		return false;
	}
	const FAOAISkillAttempt& Rejected = Decision->GetRecentSkillAttempts().Last();
	TestFalse(TEXT("第二条不得在冷却时发动"), Rejected.bCommitted);
	TestTrue(TEXT("缓冲区收到实际冷却失败标签"), Rejected.FailureReason.HasTagExact(TAG_AISkillTest_Cooldown));

	TestWorld.TickTestWorld(0.05f);
	const int32 ReducedScore = Decision->GetIntentRuntimeStates().FindChecked(TAG_AISkillTest_Intent).Score;
	TestTrue(TEXT("真实冷却与短期尝试应让技能评分低于走位"), ReducedScore < 50);
	TestEqual(TEXT("下一轮应改选走位"), Decision->GetTacticalState().CurrentMainIntentTag, FGameplayTag(AOGameplayTags::AI_Intent_Strafe));

	for (int32 Step = 0; Step < 45; ++Step)
	{
		TestWorld.TickTestWorld(0.1f);
	}
	TestEqual(TEXT("超过四秒后技能尝试仍应留在环形缓冲区"), Decision->GetRecentSkillAttempts().Num(), 2);
	TestTrue(TEXT("尝试扣分衰减后，技能的实际冷却仍可能存在"), Skills->IsSkillInstanceOnCooldown(Skill));
	const int32 CooldownOnlyScore = Decision->GetIntentRuntimeStates().FindChecked(TAG_AISkillTest_Intent).Score;
	TestTrue(TEXT("尝试扣分衰减后只剩实时冷却降分"), CooldownOnlyScore > ReducedScore && CooldownOnlyScore < 100);

	for (int32 Step = 0; Step < 25; ++Step)
	{
		TestWorld.TickTestWorld(0.1f);
	}
	TestFalse(TEXT("到达冷却结束时应释放真实冷却效果"), Skills->IsSkillInstanceOnCooldown(Skill));
	TestEqual(TEXT("记忆与冷却都失效后应恢复基础分"), Decision->GetIntentRuntimeStates().FindChecked(TAG_AISkillTest_Intent).Score, 100);

	// 只调整配置并保持窗口关闭，验证技能提交可超过旧队列的全局五条限制。
	Profile->IntentDefinitions[0].MaxOutstandingSkillRequests = 7;
	for (int32 Step = 0; Step < 9; ++Step)
	{
		TestWorld.TickTestWorld(0.02f);
	}
	TestEqual(TEXT("行为应在配置改为七条后接收七条"), Behavior->CountSkillRequests(TAG_AISkillTest_Intent, *Skill), 7);
	UAOSkillInstance* Replacement = Skills->CreateSkillInstance(Fireball, nullptr);
	if (!TestNotNull(TEXT("应建立定义相同的替换技能实例"), Replacement)
		|| !TestTrue(TEXT("应能在原槽位替换技能"), Skills->EquipSkillInstanceToSlot(Replacement, 0)))
	{
		return false;
	}
	TestWorld.TickTestWorld(0.05f);
	TestEqual(TEXT("接收新实例时清除已卸下实例的请求"), Behavior->CountSkillRequests(TAG_AISkillTest_Intent, *Skill), 0);
	TestEqual(TEXT("原实例的请求不占用新实例的额度"), Behavior->CountSkillRequests(TAG_AISkillTest_Intent, *Replacement), 1);

	AddInfo(FString::Printf(TEXT("技能评分回归：实际冷却和尝试记忆 %d，仅冷却 %d，扣分消失后恢复到 100。"), ReducedScore, CooldownOnlyScore));
	Decision->ResetDecisionState();
	TestEqual(TEXT("战斗重置应撤销未处理请求"), Behavior->CountSkillRequests(TAG_AISkillTest_Intent, *Replacement), 0);

	// 通过真实回写入口写入一个早于旧时间窗的动作。评估刷新后它仍计分，直到后来记录挤出它。
	const FGameplayTag StrafeTag = AOGameplayTags::AI_Intent_Strafe;
	const float Now = World->GetTimeSeconds();
	TestTrue(TEXT("应接受早于旧时间窗的走位记录"), Decision->CommitExecutedIntent(StrafeTag, Now - 4.0f));
	Decision->RefreshObservationContext();
	TestEqual(TEXT("评估刷新应保留已过去四秒的走位"), Decision->CountRecentActionExecutions(StrafeTag), 1);
	TestTrue(TEXT("写入穿插的其他意图"), Decision->CommitExecutedIntent(TAG_AISkillTest_Intent, Now));
	TestEqual(TEXT("其他意图执行后仍应记得走位"), Decision->CountRecentActionExecutions(StrafeTag), 1);
	TestEqual(TEXT("一次记忆扣两分"), AOAIDecision::ScoreAction(8, Decision->CountRecentActionExecutions(StrafeTag), 2, 0), 6);
	for (int32 Index = 0; Index < 15; ++Index)
	{
		Decision->CommitExecutedIntent(TAG_AISkillTest_Intent, Now);
	}
	TestEqual(TEXT("满十六条时淘汰最早的走位记录"), Decision->CountRecentActionExecutions(StrafeTag), 0);
	TestEqual(TEXT("失去旧记录后恢复分数"), AOAIDecision::ScoreAction(8, Decision->CountRecentActionExecutions(StrafeTag), 2, 0), 8);
	TestEqual(TEXT("战斗记录不计入库存记忆"), Decision->CountRecentActionExecutions(TAG_AISkillTest_Intent, true), 0);
	Decision->ResetDecisionState();

	// 运行中保留一条请求，连续停止两次，再从旧来源提交。旧树不能接收新请求。
	Behavior->ReceiveSkillRequest({TAG_AISkillTest_Intent, Replacement});
	TestTrue(TEXT("停树前确有技能请求"), Behavior->HasSkillRequest(TAG_AISkillTest_Intent));
	TestTrue(TEXT("运行时监听库存提交"), Decision->OnSubmittedInventoryDecisionChanged().IsBoundToObject(Behavior));
	Behavior->StopLogic(TEXT("Interrupt"));
	Behavior->StopLogic(TEXT("Already stopped"));
	Decision->OnSubmittedInventoryDecisionChanged().Broadcast(FAOAIInventoryDecisionResult());
	Behavior->ReceiveSkillRequest({TAG_AISkillTest_Intent, Replacement});
	TestFalse(TEXT("停树后旧提交不能重新占用请求"), Behavior->HasSkillRequest(TAG_AISkillTest_Intent));
	TestFalse(TEXT("停树时卸下库存订阅"), Decision->OnSubmittedInventoryDecisionChanged().IsBoundToObject(Behavior));

	// 分别走到真实成功和失败终点，验证没有外部停止命令时也能释放订阅和未执行的请求。
	for (const auto End : {EStateTreeTransitionType::Succeeded, EStateTreeTransitionType::Failed})
	{
		auto* Terminal = NewObject<UStateTree>(Behavior);
		auto* Data = NewObject<UStateTreeEditorData>(Terminal);
		Terminal->EditorData = Data;
		Data->Schema = NewObject<UStateTreeComponentSchema>(Data);
		auto& State = Data->AddRootState().AddChildState(TEXT("Complete on first tick"));
		auto& Task = State.AddTask<FSTT_DebugPrintOnScreen>().GetInstanceData();
		Task.bPrintOnEnter = Task.bPrintOnTick = false;
		State.AddTransition(EStateTreeTransitionTrigger::OnTick, End);
		FStateTreeCompilerLog Log;
		if (!TestTrue(TEXT("应编译带终点的行为树"), UStateTreeEditingSubsystem::CompileStateTree(Terminal, Log))) return false;
		Behavior->SetStateTree(Terminal);
		Behavior->RestartLogic();
		TestTrue(TEXT("下一轮能重新订阅"), Decision->OnSubmittedInventoryDecisionChanged().IsBoundToObject(Behavior));
		Behavior->ReceiveSkillRequest({TAG_AISkillTest_Intent, Replacement});
		TestTrue(TEXT("新树在首帧前能接收请求"), Behavior->HasSkillRequest(TAG_AISkillTest_Intent));
		TestWorld.TickTestWorld(0.05f);
		TestFalse(TEXT("到达终点后不再运行"), Behavior->IsRunning() || Behavior->IsComponentTickEnabled());
		TestFalse(TEXT("到达终点后不保留技能请求"), Behavior->HasSkillRequest(TAG_AISkillTest_Intent));
		TestFalse(TEXT("到达终点后不再订阅库存"), Decision->OnSubmittedInventoryDecisionChanged().IsBoundToObject(Behavior));
	}
	return true;
}

#endif
