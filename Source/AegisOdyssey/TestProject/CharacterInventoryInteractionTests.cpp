#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"

#include "AegisOdyssey/AbilitySystem/AOAbilitySystem.h"
#include "AegisOdyssey/AbilitySystem/Attributes/Core/AOHealthAttributeSet.h"
#include "AegisOdyssey/Character/AOCharacter.h"
#include "AegisOdyssey/Character/Enemies/AOEnemy.h"
#include "AegisOdyssey/Interaction/InteractableTarget.h"
#include "AegisOdyssey/Inventory/InventoryInterface.h"
#include "Components/BoxComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCharacterInventoryInteractionImplementsFormalInterfacesTest,
	"AegisOdyssey.Interaction.CharacterInventory.ImplementsFormalInterfaces",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCharacterInventoryInteractionReturnsBackPackInventoryTest,
	"AegisOdyssey.Interaction.CharacterInventory.ReturnsBackPackInventory",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FCharacterInventoryInteractionHasInteractionBoundsTest,
	"AegisOdyssey.Interaction.CharacterInventory.HasInteractionBounds",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAliveEnemyCharacterInventoryInteractionDeniedTest,
	"AegisOdyssey.Interaction.CharacterInventory.AliveEnemyDenied",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDeadEnemyCharacterInventoryInteractionAllowedTest,
	"AegisOdyssey.Interaction.CharacterInventory.DeadEnemyAllowed",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

namespace
{
static UAOHealthAttributeSet* InitializeTestHealthAttributes(AAOCharacter* Character)
{
	if (Character == nullptr)
	{
		return nullptr;
	}

	UAOAbilitySystem* AbilitySystem = Cast<UAOAbilitySystem>(Character->GetAbilitySystemComponent());
	if (AbilitySystem == nullptr)
	{
		return nullptr;
	}

	return Cast<UAOHealthAttributeSet>(AbilitySystem->EnsureSpawnedAttributeSet(UAOHealthAttributeSet::StaticClass()));
}
}

bool FCharacterInventoryInteractionImplementsFormalInterfacesTest::RunTest(const FString& Parameters)
{
	(void)Parameters;

	TestTrue(
		TEXT("AAOCharacter should implement IInteractableTarget."),
		AAOCharacter::StaticClass()->ImplementsInterface(UInteractableTarget::StaticClass()));

	TestTrue(
		TEXT("AAOCharacter should implement IInventoryInterface."),
		AAOCharacter::StaticClass()->ImplementsInterface(UInventoryInterface::StaticClass()));

	return true;
}

bool FCharacterInventoryInteractionReturnsBackPackInventoryTest::RunTest(const FString& Parameters)
{
	(void)Parameters;

	AAOCharacter* TestCharacter = NewObject<AAOCharacter>(GetTransientPackage());
	TestNotNull(TEXT("Should create character test object."), TestCharacter);
	if (TestCharacter == nullptr)
	{
		return false;
	}

	IInventoryInterface* InventoryInterface = Cast<IInventoryInterface>(TestCharacter);
	TestNotNull(TEXT("Character should expose inventory interface."), InventoryInterface);
	if (InventoryInterface == nullptr)
	{
		return false;
	}

	TestNotNull(
		TEXT("Character inventory interaction should resolve to the backpack component."),
		InventoryInterface->GetInventoryComponent());

	return true;
}

bool FCharacterInventoryInteractionHasInteractionBoundsTest::RunTest(const FString& Parameters)
{
	(void)Parameters;

	AAOCharacter* TestCharacter = NewObject<AAOCharacter>(GetTransientPackage());
	TestNotNull(TEXT("Should create character interaction-bounds test object."), TestCharacter);
	if (TestCharacter == nullptr)
	{
		return false;
	}

	UBoxComponent* InteractionBounds = TestCharacter->FindComponentByClass<UBoxComponent>();
	TestNotNull(TEXT("Character should own an interaction bounds box."), InteractionBounds);
	return true;
}

bool FAliveEnemyCharacterInventoryInteractionDeniedTest::RunTest(const FString& Parameters)
{
	// 在独立的敌人身上注册属性集，先确认角色读到满血，再检查背包权限。
	(void)Parameters;

	AAOEnemy* AliveEnemy = NewObject<AAOEnemy>(GetTransientPackage());
	TestNotNull(TEXT("Should create alive enemy test object."), AliveEnemy);
	if (AliveEnemy == nullptr)
	{
		return false;
	}

	UAOHealthAttributeSet* HealthSet = InitializeTestHealthAttributes(AliveEnemy);
	TestNotNull(TEXT("Enemy should expose health attributes."), HealthSet);
	if (HealthSet == nullptr)
	{
		return false;
	}

	// 这里没有世界和已注册的 GAS 组件。用属性集初始化接口同时设置基础值和当前值，
	// 避免运行时修改被未绑定的效果容器拒绝，导致满血用例实际读取默认的零血。
	HealthSet->InitMaxHealth(100.0f);
	HealthSet->InitHealth(100.0f);
	const UAbilitySystemComponent* AbilitySystem = AliveEnemy->GetAbilitySystemComponent();
	TestEqual(TEXT("Alive enemy max health"), AbilitySystem->GetNumericAttribute(UAOHealthAttributeSet::GetMaxHealthAttribute()), 100.0f);
	TestEqual(TEXT("Alive enemy health"), AbilitySystem->GetNumericAttribute(UAOHealthAttributeSet::GetHealthAttribute()), 100.0f);

	TestFalse(
		TEXT("Alive enemies should not expose formal inventory-container access."),
		AliveEnemy->CanOpenInventoryAsContainer());

	return true;
}

bool FDeadEnemyCharacterInventoryInteractionAllowedTest::RunTest(const FString& Parameters)
{
	// 在另一个角色上从存活切到死亡，逐次回读生命值，确保权限随同一背包的主人状态更新。
	(void)Parameters;

	AAOEnemy* DeadEnemy = NewObject<AAOEnemy>(GetTransientPackage());
	TestNotNull(TEXT("Should create dead enemy test object."), DeadEnemy);
	if (DeadEnemy == nullptr)
	{
		return false;
	}

	UAOHealthAttributeSet* HealthSet = InitializeTestHealthAttributes(DeadEnemy);
	TestNotNull(TEXT("Enemy should expose health attributes."), HealthSet);
	if (HealthSet == nullptr)
	{
		return false;
	}

	HealthSet->InitMaxHealth(100.0f);
	HealthSet->InitHealth(1.0f);
	const UAbilitySystemComponent* AbilitySystem = DeadEnemy->GetAbilitySystemComponent();
	TestEqual(TEXT("Enemy health before death"), AbilitySystem->GetNumericAttribute(UAOHealthAttributeSet::GetHealthAttribute()), 1.0f);
	TestFalse(TEXT("A living enemy with one health must keep its inventory closed."), DeadEnemy->CanOpenInventoryAsContainer());

	HealthSet->InitHealth(0.0f);
	TestEqual(TEXT("Enemy health after death"), AbilitySystem->GetNumericAttribute(UAOHealthAttributeSet::GetHealthAttribute()), 0.0f);

	TestTrue(
		TEXT("Dead characters should allow inventory-container access before actor destruction."),
		DeadEnemy->CanOpenInventoryAsContainer());

	// 再次有生命值后，原目标也不能沿用死亡时的资格。
	HealthSet->InitHealth(1.0f);
	TestEqual(TEXT("Enemy health after recovery"), AbilitySystem->GetNumericAttribute(UAOHealthAttributeSet::GetHealthAttribute()), 1.0f);
	TestFalse(TEXT("Restoring health must revoke inventory access."), DeadEnemy->CanOpenInventoryAsContainer());

	return true;
}

#endif
