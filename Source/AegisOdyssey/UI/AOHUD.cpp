// Fill out your copyright notice in the Description page of Project Settings.


#include "AOHUD.h"

#include "AOHUDViewModelComponent.h"
#include "AegisOdyssey/UI/AIDebug/SAOAIDecisionDebugPanel.h"
#include "Components/GameFrameworkComponentManager.h"
#include "Engine/Canvas.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Widgets/SWeakWidget.h"
#include UE_INLINE_GENERATED_CPP_BY_NAME(AOHUD)

AAOHUD::AAOHUD(const FObjectInitializer& ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = true;

	HUDViewModelComponent = CreateDefaultSubobject<UAOHUDViewModelComponent>(TEXT("HUDViewModelComponent"));
}

void AAOHUD::PreInitializeComponents()
{
	Super::PreInitializeComponents();

	UGameFrameworkComponentManager::AddGameFrameworkComponentReceiver(this);
}

void AAOHUD::PostLoad()
{
	Super::PostLoad();
}

void AAOHUD::BeginPlay()
{
	UGameFrameworkComponentManager::SendGameFrameworkComponentExtensionEvent(this,UGameFrameworkComponentManager::NAME_GameActorReady);
	
	Super::BeginPlay();
}

void AAOHUD::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	HideAIDebugPanel();
	UGameFrameworkComponentManager::RemoveGameFrameworkComponentReceiver(this);
	
	Super::EndPlay(EndPlayReason);
}

void AAOHUD::DrawHUD()
{
	// 引擎在画布可用时调用此入口。保留原有的 HUD 绘制和蓝图回调，再按角色与鼠标光标状态决定是否绘制准心。
	Super::DrawHUD();
	const APlayerController* PlayerController = GetOwningPlayerController();
	if (!PlayerController || !PlayerController->GetPawn() || PlayerController->ShouldShowMouseCursor())
	{
		return;
	}

	// 使用当前玩家画布的中心对齐镜头。按画布短边选择整数像素倍率，细线在高分辨率下也能分辨。
	const FVector2D Center(Canvas->SizeX * 0.5, Canvas->SizeY * 0.5);
	const float PixelScale = FMath::Max(1, FMath::RoundToInt(FMath::Min(Canvas->SizeX, Canvas->SizeY) / 1080.f));
	const FBox2D Arms[] = {
		{FVector2D(-9, -1), FVector2D(-4, 1)},
		{FVector2D(4, -1), FVector2D(9, 1)},
		{FVector2D(-1, -9), FVector2D(1, -4)},
		{FVector2D(-1, 4), FVector2D(1, 9)},
	};

	// 每段先画半透明暗边，再画白线。暗边在亮景里提供对比，中央留空让玩家看清正对的小物件。
	const FLinearColor Edge(0.02f, 0.02f, 0.02f, 0.65f);
	const FLinearColor Stroke(1.f, 0.97f, 0.91f, 0.9f);
	for (const FBox2D& Arm : Arms)
	{
		const FVector2D Position = Center + Arm.Min * PixelScale;
		const FVector2D Size = Arm.GetSize() * PixelScale;
		DrawRect(Edge, Position.X - PixelScale, Position.Y - PixelScale, Size.X + 2 * PixelScale, Size.Y + 2 * PixelScale);
		DrawRect(Stroke, Position.X, Position.Y, Size.X, Size.Y);
	}
}

void AAOHUD::SetAIDebugPanelEnabledForWorld(UWorld* World, bool bEnabled)
{
	if (World == nullptr)
	{
		return;
	}

	for (TActorIterator<AAOHUD> It(World); It; ++It)
	{
		if (AAOHUD* HUD = *It)
		{
			HUD->SetAIDebugPanelEnabled(bEnabled);
		}
	}
}

void AAOHUD::SetAIDebugPanelEnabled(bool bEnabled)
{
	if (bAIDebugPanelEnabled == bEnabled)
	{
		return;
	}

	bAIDebugPanelEnabled = bEnabled;

	if (HUDViewModelComponent != nullptr)
	{
		HUDViewModelComponent->SetAIDebugObservationEnabled(bAIDebugPanelEnabled);
	}

	if (bAIDebugPanelEnabled)
	{
		ShowAIDebugPanel();
	}
	else
	{
		HideAIDebugPanel();
	}
}

void AAOHUD::ShowAIDebugPanel()
{
	if (AIDebugPanelWidget.IsValid())
	{
		return;
	}

	if (GetOwningPlayerController() == nullptr || !GetOwningPlayerController()->IsLocalController())
	{
		return;
	}

	if (HUDViewModelComponent == nullptr || HUDViewModelComponent->GetAIDecisionDebugViewModel() == nullptr)
	{
		return;
	}

	UGameViewportClient* GameViewport = GetWorld() != nullptr ? GetWorld()->GetGameViewport() : nullptr;
	if (GameViewport == nullptr)
	{
		return;
	}

	AIDebugPanelWidget =
		SNew(SAOAIDecisionDebugPanel)
		.DebugViewModel(HUDViewModelComponent->GetAIDecisionDebugViewModel());

	GameViewport->AddViewportWidgetContent(
		SNew(SWeakWidget)
		.PossiblyNullContent(AIDebugPanelWidget.ToSharedRef()),
		1000);
}

void AAOHUD::HideAIDebugPanel()
{
	if (!AIDebugPanelWidget.IsValid())
	{
		return;
	}

	if (UGameViewportClient* GameViewport = GetWorld() != nullptr ? GetWorld()->GetGameViewport() : nullptr)
	{
		GameViewport->RemoveViewportWidgetContent(AIDebugPanelWidget.ToSharedRef());
	}

	AIDebugPanelWidget.Reset();
}
