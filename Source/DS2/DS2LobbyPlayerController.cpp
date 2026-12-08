#include "DS2LobbyPlayerController.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "HAL/IConsoleManager.h"
#include "DS2LobbyGameMode.h"
#include "DS2CatalogSubsystem.h"
#include "DS2LobbyWidget.h"
#include "DS2ScreenWidgets.h"
#include "DS2OnlineSubsystem.h"
#include "DS2PlayerState.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

ADS2LobbyPlayerController::ADS2LobbyPlayerController()
{
	bShowMouseCursor = true;
	bEnableClickEvents = true;
	bEnableMouseOverEvents = true;
}

void ADS2LobbyPlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (IsLocalController())
	{
		EnsureLocalLobbySetup();
		TrySubmitInitialProfile();
	}
}

void ADS2LobbyPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (LobbyWidget)
	{
		LobbyWidget->RemoveFromParent();
		LobbyWidget = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}

void ADS2LobbyPlayerController::OnRep_PlayerState()
{
	Super::OnRep_PlayerState();

	if (IsLocalController())
	{
		EnsureLocalLobbySetup();
		TrySubmitInitialProfile();
	}
}

void ADS2LobbyPlayerController::EnsureLocalLobbySetup()
{
	if (!IsLocalController())
	{
		return;
	}

	FocusLobbyCamera();

	bShowMouseCursor = true;
	FInputModeUIOnly InputMode;
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(InputMode);

	if (!LobbyWidget)
	{
		UClass* WidgetClass = LobbyWidgetClass.TryLoadClass<UUserWidget>();
		if (!WidgetClass)
		{
			UE_LOG(LogTemp, Warning, TEXT("DS2: LobbyWidgetClass '%s' not found, using legacy UDS2LobbyWidget."), *LobbyWidgetClass.ToString());
			WidgetClass = UDS2LobbyWidget::StaticClass();
		}
		LobbyWidget = CreateWidget<UUserWidget>(this, WidgetClass);
		if (LobbyWidget)
		{
			LobbyWidget->AddToViewport(10);
		}
	}
}

void ADS2LobbyPlayerController::FocusLobbyCamera()
{
	TArray<AActor*> Cameras;
	UGameplayStatics::GetAllActorsOfClass(this, ACameraActor::StaticClass(), Cameras);
	for (AActor* Cam : Cameras)
	{
		if (Cam && (Cam->ActorHasTag(FName(TEXT("LobbyCamera"))) || Cam->GetName().Contains(TEXT("LobbyCamera"))))
		{
			SetViewTarget(Cam);
			return;
		}
	}
	if (!Cameras.IsEmpty() && Cameras[0])
	{
		SetViewTarget(Cameras[0]);
	}
}

void ADS2LobbyPlayerController::TrySubmitInitialProfile()
{
	if (!IsLocalController() || bInitialProfileSubmitted)
	{
		return;
	}

	const ADS2PlayerState* PS = GetPlayerState<ADS2PlayerState>();
	if (!PS)
	{
		return;
	}

	UDS2OnlineSubsystem* OnlineSub = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2OnlineSubsystem>() : nullptr;
	if (OnlineSub && !OnlineSub->HasValidSelectedVehicle())
	{
		// Joined without visiting the garage (invite from a fresh boot, direct connect): submit the
		// catalog default instead of NAME_None, which the server rejects and leaves the driver stuck
		// on "Validating..." with no way to ready up. The server still validates the id.
		if (const UDS2CatalogSubsystem* Catalog = GetGameInstance()->GetSubsystem<UDS2CatalogSubsystem>())
		{
			OnlineSub->SetSelectedVehicleId(Catalog->GetDefaultVehicleId());
		}
	}
	const FName LocalVehicleId = OnlineSub ? OnlineSub->GetSelectedVehicleId() : NAME_None;
	const FString Nickname = OnlineSub ? OnlineSub->GetPlayerDisplayNickname() : TEXT("Driver");

	bInitialProfileSubmitted = true;
	ServerSubmitInitialProfile(LocalVehicleId, Nickname);
}

void ADS2LobbyPlayerController::ToggleReady()
{
	const ADS2PlayerState* PS = GetPlayerState<ADS2PlayerState>();
	SetReady(PS ? !PS->IsReady() : true);
}

void ADS2LobbyPlayerController::SetReady(bool bNewReady)
{
	ServerSetReady(bNewReady);
}

void ADS2LobbyPlayerController::SelectTrack(FName TrackId)
{
	ServerSelectTrack(TrackId);
}

void ADS2LobbyPlayerController::StartRace()
{
	ServerStartRace();
}

void ADS2LobbyPlayerController::LeaveLobby()
{
	if (UDS2OnlineSubsystem* OnlineSub = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2OnlineSubsystem>() : nullptr)
	{
		OnlineSub->ReturnToMainMenu();
	}
}

void ADS2LobbyPlayerController::ServerSubmitInitialProfile_Implementation(FName VehicleId, const FString& DisplayName)
{
	if (ADS2LobbyGameMode* LobbyGM = GetWorld() ? GetWorld()->GetAuthGameMode<ADS2LobbyGameMode>() : nullptr)
	{
		LobbyGM->HandleSubmitInitialProfile(this, VehicleId, DisplayName);
	}
}

void ADS2LobbyPlayerController::ServerSetReady_Implementation(bool bNewReady)
{
	if (ADS2LobbyGameMode* LobbyGM = GetWorld() ? GetWorld()->GetAuthGameMode<ADS2LobbyGameMode>() : nullptr)
	{
		LobbyGM->HandleSetReady(this, bNewReady);
	}
}

void ADS2LobbyPlayerController::ServerSelectTrack_Implementation(FName TrackId)
{
	if (ADS2LobbyGameMode* LobbyGM = GetWorld() ? GetWorld()->GetAuthGameMode<ADS2LobbyGameMode>() : nullptr)
	{
		LobbyGM->HandleSelectTrack(this, TrackId);
	}
}

void ADS2LobbyPlayerController::ServerStartRace_Implementation()
{
	if (ADS2LobbyGameMode* LobbyGM = GetWorld() ? GetWorld()->GetAuthGameMode<ADS2LobbyGameMode>() : nullptr)
	{
		LobbyGM->HandleStartRace(this);
	}
}

void ADS2LobbyPlayerController::ClientNotifyLobbyError_Implementation(const FString& ErrorMessage)
{
	UE_LOG(LogTemp, Warning, TEXT("DS2Lobby Error: %s"), *ErrorMessage);
	if (UDS2LobbyScreenWidget* Screen = Cast<UDS2LobbyScreenWidget>(LobbyWidget))
	{
		Screen->ShowFeedback(ErrorMessage, true);
	}
	else if (UDS2LobbyWidget* Legacy = Cast<UDS2LobbyWidget>(LobbyWidget))
	{
		Legacy->ShowFeedbackMessage(ErrorMessage, true);
	}
}

#if !UE_BUILD_SHIPPING
namespace
{
	// Layout QA only: holds the local view at a fixed pose so the lobby set can be reviewed without the camera
	// director cutting away. Format "X_Y_Z_Pitch_Yaw[_FOV]" (underscores or spaces). Empty = normal director.
	TAutoConsoleVariable<FString> CVarDS2LobbyDebugCam(
		TEXT("ds2.Lobby.DebugCam"), TEXT(""),
		TEXT("Dev only: hold the lobby view at 'X_Y_Z_Pitch_Yaw[_FOV]'. Empty restores the camera director."), ECVF_Cheat);
}
#endif

void ADS2LobbyPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);

#if !UE_BUILD_SHIPPING
	const FString Spec = CVarDS2LobbyDebugCam.GetValueOnGameThread().Replace(TEXT("_"), TEXT(" "));
	TArray<FString> Parts;
	Spec.ParseIntoArrayWS(Parts);
	if (Parts.Num() < 5)
	{
		if (DebugCam)
		{
			DebugCam->Destroy();
			DebugCam = nullptr;
			FocusLobbyCamera();
		}
		return;
	}
	if (!DebugCam && GetWorld())
	{
		DebugCam = GetWorld()->SpawnActor<ACameraActor>();
	}
	if (DebugCam)
	{
		DebugCam->SetActorLocationAndRotation(
			FVector(FCString::Atod(*Parts[0]), FCString::Atod(*Parts[1]), FCString::Atod(*Parts[2])),
			FRotator(FCString::Atod(*Parts[3]), FCString::Atod(*Parts[4]), 0.0));
		if (Parts.Num() > 5)
		{
			DebugCam->GetCameraComponent()->SetFieldOfView(FCString::Atof(*Parts[5]));
		}
		if (GetViewTarget() != DebugCam)
		{
			SetViewTarget(DebugCam);
		}
	}
#endif
}
