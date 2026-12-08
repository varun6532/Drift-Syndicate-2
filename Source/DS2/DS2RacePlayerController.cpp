#include "DS2RacePlayerController.h"

#include "Blueprint/WidgetBlueprintLibrary.h"
#include "DS2RaceGameMode.h"
#include "DS2RaceGameState.h"
#include "DS2RaceWidgets.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "DS2SpeedFX.h"

ADS2RacePlayerController::ADS2RacePlayerController()
{
	bShowMouseCursor = false;
}

void ADS2RacePlayerController::BeginPlay()
{
	Super::BeginPlay();
	if (IsLocalController())
	{
		RestoreDrivingInputMode();
		EnsureHud();
		// Speed effects are purely local (camera FOV, post-process, screen streaks): owning client only.
		UDS2SpeedFXComponent* FX = NewObject<UDS2SpeedFXComponent>(this, TEXT("DS2SpeedFX"));
		FX->RegisterComponent();
	}
}

void ADS2RacePlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	for (UUserWidget* W : TArray<UUserWidget*>{ DriveHud, PauseMenu, Results })
	{
		if (W) W->RemoveFromParent();
	}
	DriveHud = nullptr; PauseMenu = nullptr; Results = nullptr;
	Super::EndPlay(EndPlayReason);
}

void ADS2RacePlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn); // runs on the server

	// Authoritative vehicle lock: whatever made us possess this car (spawn, DriftMaster's
	// 1-4 keys, anything else), the GameMode checks it against the locked VehicleId.
	if (ADS2RaceGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ADS2RaceGameMode>() : nullptr)
	{
		GM->EnforceLockedVehicle(this, InPawn);
	}
	if (IsLocalController())
	{
		RestoreDrivingInputMode();
	}
}

void ADS2RacePlayerController::AcknowledgePossession(APawn* P)
{
	Super::AcknowledgePossession(P);
	if (IsLocalController())
	{
		RestoreDrivingInputMode();
		// The car creates its gauge in BeginPlay; hide it after that has run.
		GetWorldTimerManager().SetTimerForNextTick(this, &ADS2RacePlayerController::HideLegacyGauge);
	}
}

void ADS2RacePlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	if (InputComponent)
	{
		InputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &ADS2RacePlayerController::TogglePauseMenu);
		InputComponent->BindKey(EKeys::Gamepad_Special_Right, IE_Pressed, this, &ADS2RacePlayerController::TogglePauseMenu);
		InputComponent->BindKey(EKeys::Android_Back, IE_Pressed, this, &ADS2RacePlayerController::TogglePauseMenu);
	}
}

void ADS2RacePlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	if (IsLocalController())
	{
		ShowResultsIfNeeded();
		// DriftMaster's car creates its own WBP_Gauge on its first locally-controlled tick (and again after a
		// respawn), so keep removing it while the DS2 HUD is up instead of trying once.
		const float Now = GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.0f;
		if (DriveHud && Now >= NextLegacyGaugeCheck)
		{
			NextLegacyGaugeCheck = Now + 0.5f;
			HideLegacyGauge();
		}
	}
}

void ADS2RacePlayerController::ClientPrepareForRace_Implementation()
{
	RestoreDrivingInputMode();
	EnsureHud();
}

void ADS2RacePlayerController::EnsureHud()
{
	if (DriveHud || !IsLocalController())
	{
		return;
	}
	if (UClass* Cls = DriveHudClass.TryLoadClass<UDS2DriveHudWidget>())
	{
		DriveHud = CreateWidget<UDS2DriveHudWidget>(this, Cls);
		if (DriveHud)
		{
			DriveHud->AddToViewport(5);
			HideLegacyGauge();
		}
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("DS2: No DriveHudClass configured/found (%s). DriftMaster gauge stays visible."), *DriveHudClass.ToString());
	}
}

void ADS2RacePlayerController::HideLegacyGauge()
{
	if (!DriveHud || LegacyGaugeWidgetPrefix.IsEmpty())
	{
		return;
	}
	TArray<UUserWidget*> Found;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(this, Found, UUserWidget::StaticClass(), true);
	for (UUserWidget* W : Found)
	{
		if (W && W->GetClass()->GetName().StartsWith(LegacyGaugeWidgetPrefix))
		{
			// Removed from the viewport (the DS2 HUD shows speed, gear, position and laps). The widget object
			// stays alive because DriftMaster keeps HudRef to it, so the car Blueprint never touches a null.
			W->RemoveFromParent();
		}
	}
}

bool ADS2RacePlayerController::IsPauseMenuOpen() const
{
	return PauseMenu && PauseMenu->IsInViewport();
}

void ADS2RacePlayerController::TogglePauseMenu()
{
	SetPauseMenuOpen(!IsPauseMenuOpen());
}

void ADS2RacePlayerController::SetPauseMenuOpen(bool bOpen)
{
	if (!IsLocalController() || Results)
	{
		return;
	}
	if (bOpen)
	{
		if (!PauseMenu)
		{
			if (UClass* Cls = PauseMenuClass.TryLoadClass<UDS2PauseMenuWidget>())
			{
				PauseMenu = CreateWidget<UDS2PauseMenuWidget>(this, Cls);
			}
		}
		if (PauseMenu && !PauseMenu->IsInViewport())
		{
			PauseMenu->AddToViewport(20);
			FInputModeGameAndUI Mode; // multiplayer never truly pauses; the car keeps its state
			Mode.SetWidgetToFocus(PauseMenu->TakeWidget());
			Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
			SetInputMode(Mode);
			bShowMouseCursor = true;
		}
	}
	else if (PauseMenu)
	{
		PauseMenu->RemoveFromParent();
		RestoreDrivingInputMode();
	}
}

void ADS2RacePlayerController::ShowResultsIfNeeded()
{
	const ADS2RaceGameState* GS = GetWorld() ? GetWorld()->GetGameState<ADS2RaceGameState>() : nullptr;
	if (bResultsShown || !GS || GS->GetRacePhase() != EDS2RacePhase::Results)
	{
		return;
	}
	bResultsShown = true;
	if (PauseMenu) PauseMenu->RemoveFromParent();
	if (UClass* Cls = ResultsClass.TryLoadClass<UDS2ResultsWidget>())
	{
		Results = CreateWidget<UDS2ResultsWidget>(this, Cls);
		if (Results)
		{
			Results->AddToViewport(30);
			FInputModeUIOnly Mode;
			Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
			SetInputMode(Mode);
			bShowMouseCursor = true;
		}
	}
}

void ADS2RacePlayerController::RestoreDrivingInputMode()
{
	if (!IsLocalController())
	{
		return;
	}
	bShowMouseCursor = false;
	FInputModeGameOnly InputMode;
	InputMode.SetConsumeCaptureMouseDown(true);
	SetInputMode(InputMode);
}
