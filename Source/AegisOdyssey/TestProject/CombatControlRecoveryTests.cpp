#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"
#include "AIController.h"
#include "AegisOdyssey/AOCombatEventTags.h"
#include "AegisOdyssey/AOGameplayTags.h"
#include "AegisOdyssey/AOStateTags.h"
#include "AegisOdyssey/AbilitySystem/AOAbilitySystem.h"
#include "AegisOdyssey/AbilitySystem/Abilities/Combat/GA_HitReact.h"
#include "AegisOdyssey/AbilitySystem/Abilities/Attack/Locomotion/GA_Sprint.h"
#include "AegisOdyssey/Interaction/Abilities/AOGameplayAbility_Interact.h"
#include "AegisOdyssey/AbilitySystem/Attributes/Combat/AOCombatAttributeSet.h"
#include "AegisOdyssey/AbilitySystem/Attributes/Core/AOHealthAttributeSet.h"
#include "AegisOdyssey/Character/AOCharacter.h"
#include "AegisOdyssey/Character/AOCharacterCombatManagerComponent.h"
#include "AegisOdyssey/Character/AOExtPawnComponent.h"
#include "AegisOdyssey/Character/AOPawnData.h"
#include "Components/GameFrameworkComponentManager.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "LoadingScreenManager.h"
#include "Animation/AnimMontage.h"
#include "UObject/UnrealType.h"

// 重叠反应必须归还自己取得的输入锁，同时保留外部持有者；本回归从真实战斗入口核对该契约。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatControlRecoveryTest,
	"AegisOdyssey.Combat.ControlRecovery", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// 建立真实角色与 ASC；依次施加重复破韧、破韧中受击和外部移动锁，推进定时器后检查锁及移动模式。
// 各场景之间只重置测试控制器的计数，避免前一个预期失败污染后一个断言。
bool FCombatControlRecoveryTest::RunTest(const FString& Parameters)
{
	// 当前战斗 Cue 的已有中文调试行误用了 Error 级别，单独登记；状态断言和其他错误仍正常判失败。
	AddExpectedError(TEXT("进入GC"), EAutomationExpectedErrorFlags::Contains, 0);
	AddExpectedError(TEXT("生成效果"), EAutomationExpectedErrorFlags::Contains, 0);
	FTestWorldWrapper TestWorld;
	if (!TestTrue(TEXT("测试世界应创建成功"), TestWorld.CreateTestWorld(EWorldType::Game)))
	{
		return false;
	}
	UWorld* World = TestWorld.GetTestWorld();
	World->GetWorldSettings()->DefaultGameMode = AGameModeBase::StaticClass();
	UGameInstance* GameInstance = World->GetGameInstance();
	if (ULoadingScreenManager* LoadingScreen = GameInstance->GetSubsystem<ULoadingScreenManager>())
	{
		LoadingScreen->SetTickableTickType(ETickableTickType::Never);
	}
	UGameFrameworkComponentManager* Manager = GameInstance->GetSubsystem<UGameFrameworkComponentManager>();
	Manager->RegisterInitState(AOGameplayTags::InitState_Spawned, false, FGameplayTag());
	Manager->RegisterInitState(AOGameplayTags::InitState_DataAvailable, false, AOGameplayTags::InitState_Spawned);
	Manager->RegisterInitState(AOGameplayTags::InitState_DataInitialized, false, AOGameplayTags::InitState_DataAvailable);
	Manager->RegisterInitState(AOGameplayTags::InitState_GameplayReady, false, AOGameplayTags::InitState_DataInitialized);
	AAOCharacter* Pawn = World->SpawnActor<AAOCharacter>();
	AAIController* Controller = World->SpawnActor<AAIController>();
	Controller->Possess(Pawn);
	UAOAbilitySystem* ASC = Pawn->GetSourceASC();
	UAOExtPawnComponent* Extension = UAOExtPawnComponent::FindAOExtPawnComponent(Pawn);
	Extension->SetDataPawn(NewObject<UAOPawnData>(Pawn));
	Extension->InitializeAbilitySystem(ASC, Pawn);
	ASC->EnsureSpawnedAttributeSet(UAOHealthAttributeSet::StaticClass());
	ASC->SetNumericAttributeBase(UAOHealthAttributeSet::GetMaxHealthAttribute(), 100.0f);
	ASC->SetNumericAttributeBase(UAOHealthAttributeSet::GetHealthAttribute(), 100.0f);
	ASC->EnsureSpawnedAttributeSet(UAOCombatAttributeSet::StaticClass());
	ASC->SetNumericAttributeBase(UAOCombatAttributeSet::GetHitReactTotalThresholdAttribute(), 10.0f);
	if (!TestTrue(TEXT("角色应完成 BeginPlay"), TestWorld.BeginPlayInTestWorld()))
	{
		TestWorld.ForwardErrorMessages(this);
		return false;
	}
	UAOCharacterCombatManagerComponent* Combat = Pawn->FindComponentByClass<UAOCharacterCombatManagerComponent>();
	UCharacterMovementComponent* Movement = Pawn->GetCharacterMovement();
	// 无关卡地面的测试角色默认可能为 MOVE_None；明确设为可移动，再验证反应是否还原它。
	Movement->SetMovementMode(MOVE_Walking);
	const auto Interaction = ASC->GiveAbility(FGameplayAbilitySpec(UAOGameplayAbility_Interact::StaticClass(), 1));
	const auto Sprint = ASC->GiveAbility(FGameplayAbilitySpec(UGA_Sprint::StaticClass(), 1));
	ASC->SetNumericAttributeBase(UAOCombatAttributeSet::GetMaxVigorAttribute(), 100.f);
	ASC->SetNumericAttributeBase(UAOCombatAttributeSet::GetVigorAttribute(), 100.f);
	TestTrue(TEXT("Interaction listener starts"), ASC->TryActivateAbility(Interaction) || ASC->FindAbilitySpecFromHandle(Interaction)->IsActive());
	TestTrue(TEXT("Sprint starts before contact"), ASC->TryActivateAbility(Sprint));
	FAOGameplayEffectContext BoundaryHit;
	BoundaryHit.SetResolvedHitReactStrength(9.99f);
	Combat->HandleConfirmedHitReact(BoundaryHit, 1.f);
	TestTrue(TEXT("Below threshold preserves sprint"), ASC->FindAbilitySpecFromHandle(Sprint)->IsActive());
	BoundaryHit.SetResolvedHitReactStrength(10.f);
	Combat->HandleConfirmedHitReact(BoundaryHit, 1.f);
	TestFalse(TEXT("At threshold interrupts sprint even without a reaction montage"), ASC->FindAbilitySpecFromHandle(Sprint)->IsActive());
	TestTrue(TEXT("Failed reaction preserves interaction"), ASC->FindAbilitySpecFromHandle(Interaction)->IsActive());
	TestTrue(TEXT("Sprint restarts after failed reaction"), ASC->TryActivateAbility(Sprint));
	Combat->HandleParriedReaction();
	TestFalse(TEXT("Parried interrupts sprint"), ASC->FindAbilitySpecFromHandle(Sprint)->IsActive());
	TestTrue(TEXT("Parried preserves interaction"), ASC->FindAbilitySpecFromHandle(Interaction)->IsActive());
	TestTrue(TEXT("Sprint can start again before break"), ASC->TryActivateAbility(Sprint));
	Combat->HandleBrokenState();
	Combat->HandleBrokenState();
	TestFalse(TEXT("Broken interrupts sprint"), ASC->FindAbilitySpecFromHandle(Sprint)->IsActive());
	TestTrue(TEXT("Repeated break preserves interaction"), ASC->FindAbilitySpecFromHandle(Interaction)->IsActive());
	TestFalse(TEXT("An action cannot restart directly during break"), ASC->TryActivateAbility(Sprint));
	TestTrue(TEXT("重复破韧期间仍须封锁移动"), Controller->IsMoveInputIgnored());
	for (int32 Frame = 0; Frame < 50; ++Frame)
	{
		TestWorld.TickTestWorld(0.05f);
	}
	TestFalse(TEXT("重复破韧结束后不能残留控制器移动锁"), Controller->IsMoveInputIgnored());
	TestTrue(TEXT("破韧结束后应离开 MOVE_None"), Movement->MovementMode != MOVE_None);
	Controller->ResetIgnoreMoveInput();

	// 原生受击能力没有动画池，实际激活失败必须走正式结束路径，不能破坏仍在运行的破韧。
	const FGameplayAbilitySpecHandle HitHandle = ASC->GiveAbility(FGameplayAbilitySpec(UGA_HitReact::StaticClass(), 1));
	FAOGameplayEffectContext Hit;
	Hit.SetResolvedHitReactStrength(15.0f);
	Combat->HandleBrokenState();
	Combat->HandleConfirmedHitReact(Hit, 1.0f);
	TestTrue(TEXT("破韧期间受击结束不能提前解锁"), Controller->IsMoveInputIgnored());
	for (int32 Frame = 0; Frame < 50; ++Frame)
	{
		TestWorld.TickTestWorld(0.05f);
	}
	TestFalse(TEXT("破韧中受击且缺动画，全部结束后应恢复输入"), Controller->IsMoveInputIgnored());
	Controller->ResetIgnoreMoveInput();

	Controller->SetIgnoreMoveInput(true);
	Combat->EndHitReactState();
	TestTrue(TEXT("没有自己的受击锁时，结束不能消耗外部锁"), Controller->IsMoveInputIgnored());
	Controller->ResetIgnoreMoveInput();
	Controller->SetIgnoreMoveInput(true);
	Combat->HandleConfirmedHitReact(Hit, 1.0f);
	TestTrue(TEXT("受击失败清理后仍保留原有外部锁"), Controller->IsMoveInputIgnored());
	Controller->SetIgnoreMoveInput(false);
	TestFalse(TEXT("外部持有者释放后应没有残留锁"), Controller->IsMoveInputIgnored());

	// 使用真实能力实例及配置属性提供一个动画；测试角色没有 AnimInstance，覆盖播放前失败的清理分支。
	FGameplayAbilitySpec* HitSpec = ASC->FindAbilitySpecFromHandle(HitHandle);
	FMapProperty* PoolProperty = FindFProperty<FMapProperty>(UGA_HitReact::StaticClass(), TEXT("MontagePoolsByStateTag"));
	if (!TestNotNull(TEXT("受击能力实例应存在"), HitSpec ? HitSpec->GetPrimaryInstance() : nullptr)
		|| !TestNotNull(TEXT("受击动画池配置应存在"), PoolProperty))
	{
		return false;
	}
	auto* Pools = PoolProperty->ContainerPtrToValuePtr<TMap<FGameplayTag, FAOHitReactMontagePoolSet>>(HitSpec->GetPrimaryInstance());
	FAOHitReactMontagePoolSet& Pool = Pools->FindOrAdd(AOStateTags::State_Combat_HitReact_Light);
	Pool.DirectionPools.FindOrAdd(EAOHitReactDirection::Backward).Montages.Add(NewObject<UAnimMontage>(Pawn));
	Movement->SetMovementMode(MOVE_Falling);
	Combat->HandleConfirmedHitReact(Hit, 1.0f);
	TestFalse(TEXT("没有动画实例时不能留下活动受击能力"), HitSpec->IsActive());
	TestFalse(TEXT("动画无法播放时应释放受击锁"), Controller->IsMoveInputIgnored());
	TestEqual(TEXT("空中受击失败后还原原移动模式"), Movement->MovementMode.GetValue(), MOVE_Falling);
	Movement->DisableMovement();
	Combat->HandleConfirmedHitReact(Hit, 1.0f);
	TestEqual(TEXT("原先已经禁用移动时不能擅自改为行走"), Movement->MovementMode.GetValue(), MOVE_None);
	Combat->HandleParriedReaction();
	TestFalse(TEXT("未授予被弹反能力时应收回自己的锁"), Controller->IsMoveInputIgnored());
	return true;
}

namespace
{
// 编辑器实跑时把指定场景送入同一战斗入口；不修改配置、资产或决策评分。
// 默认作用于本地玩家，第二参数为 Enemy 时取首个 Character_test 角色，便于在单敌人 TestMap 验证走位受击中断。
void RunCombatRecoveryProbe(const TArray<FString>& Args, UWorld* World)
{
	AAOCharacter* Pawn = World ? Cast<AAOCharacter>(UGameplayStatics::GetPlayerPawn(World, 0)) : nullptr;
	if (Args.Num() > 1 && Args[1] == TEXT("Enemy"))
	{
		TArray<AActor*> Characters;
		UGameplayStatics::GetAllActorsOfClass(World, AAOCharacter::StaticClass(), Characters);
		for (AActor* Character : Characters)
		{
			if (Character != Pawn && Character->GetName().Contains(TEXT("Character_test")))
			{
				Pawn = Cast<AAOCharacter>(Character);
				break;
			}
		}
	}
	if (!Pawn || Args.IsEmpty())
	{
		return;
	}
	UAOCharacterCombatManagerComponent* Combat = Pawn->FindComponentByClass<UAOCharacterCombatManagerComponent>();
	UAbilitySystemComponent* ASC = Pawn->GetAbilitySystemComponent();
	if (Args[0] == TEXT("Hit"))
	{
		FAOGameplayEffectContext Hit;
		Hit.SetResolvedHitReactStrength(ASC->GetNumericAttribute(UAOCombatAttributeSet::GetHitReactTotalThresholdAttribute()) * 1.5f);
		Combat->HandleConfirmedHitReact(Hit, 1.0f);
	}
	else if (Args[0] == TEXT("Broken"))
	{
		Combat->HandleBrokenState();
	}
	else if (Args[0] == TEXT("Parried"))
	{
		Combat->HandleParriedReaction();
	}
	else if (Args[0] == TEXT("Cancel"))
	{
		ASC->CancelAllAbilities();
	}
	else if (Args[0] == TEXT("AllowMove") || Args[0] == TEXT("Finish"))
	{
		FGameplayEventData Event;
		Event.EventTag = Args[0] == TEXT("AllowMove") ? AOCombatEventTags::GameplayEvent_Combat_HitReact_AllowMove
			: AOCombatEventTags::GameplayEvent_Combat_HitReact_Finish;
		ASC->HandleGameplayEvent(Event.EventTag, &Event);
	}
	UE_LOG(LogTemp, Display, TEXT("[CombatRecoveryProbe] %s %s Ignore=%d Mode=%d Tags=%s"),
		*Pawn->GetName(), *Args[0], Pawn->GetController()->IsMoveInputIgnored(),
		static_cast<int32>(Pawn->GetCharacterMovement()->MovementMode), *ASC->GetOwnedGameplayTags().ToStringSimple());
}

// 仅编辑器开发测试注册的场景入口，用于 Python 驱动实际 TestMap 上的受击和重叠路径。
FAutoConsoleCommandWithWorldAndArgs CombatRecoveryProbeCommand(TEXT("AO.TestCombatRecovery"),
	TEXT("Hit|Broken|Parried|Cancel|AllowMove|Finish [Enemy]"), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&RunCombatRecoveryProbe));
}

#endif
