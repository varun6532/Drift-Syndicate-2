#include "DS2MenuPlayerController.h"

#include "Blueprint/UserWidget.h"
#include "Camera/CameraActor.h"
#include "DS2GarageShowroom.h"
#include "DS2ScreenWidgets.h"
#include "DS2MultiplayerWidget.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Animation/SkeletalMeshActor.h"
#include "Animation/AnimationAsset.h"
#include "Components/SkeletalMeshComponent.h"
#include "Camera/CameraComponent.h"
#include "EngineUtils.h"
#include "Components/InputComponent.h"
#include "InputCoreTypes.h"

ADS2MenuPlayerController::ADS2MenuPlayerController()
{
	bShowMouseCursor = true;
	bEnableClickEvents = true;
	bEnableMouseOverEvents = true;
}

void ADS2MenuPlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (!IsLocalController())
	{
		return;
	}

	SetMenuShot(EDS2MenuShot::Home, 0.0f);

	bShowMouseCursor = true;
	FInputModeUIOnly InputMode;
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(InputMode);

	// The DS2 Main Menu Widget Blueprint (Config/DefaultGame.ini). The old all-in-one
	// WBP_Multiplayer is only used if that asset is missing.
	UClass* WidgetClass = MainMenuWidgetClass.TryLoadClass<UUserWidget>();
	if (!WidgetClass)
	{
		UE_LOG(LogTemp, Warning, TEXT("DS2: MainMenuWidgetClass '%s' not found, using legacy WBP_Multiplayer."), *MainMenuWidgetClass.ToString());
		WidgetClass = LoadClass<UDS2MultiplayerWidget>(nullptr, TEXT("/Game/DriftMaster/Blueprints/Hud/WBP_Multiplayer.WBP_Multiplayer_C"));
	}
	if (!WidgetClass)
	{
		WidgetClass = UDS2MultiplayerWidget::StaticClass();
	}

	MenuWidget = CreateWidget<UUserWidget>(this, WidgetClass);
	if (MenuWidget)
	{
		MenuWidget->AddToViewport(10);
	}
	FString DevScreen;
	const bool bDevScreen = FParse::Value(FCommandLine::Get(), TEXT("-DS2OpenScreen="), DevScreen);
	if (bPlayMenuIntro && !bDevScreen && IntroPlayedFor.Get() != GetGameInstance() && !StartIntro())
	{
		// World Partition may not have streamed the mechanic / showroom in yet: keep the menu hidden and retry.
		IntroWaitTime = 0.0f;
		if (MenuWidget) MenuWidget->SetVisibility(ESlateVisibility::Collapsed);
	}
}

TWeakObjectPtr<UGameInstance> ADS2MenuPlayerController::IntroPlayedFor;

void ADS2MenuPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	// Any key / click / gamepad button skips the intro (input is Game-only while it plays).
	InputComponent->BindKey(EKeys::AnyKey, IE_Pressed, this, &ADS2MenuPlayerController::SkipIntro);
}

bool ADS2MenuPlayerController::StartIntro()
{
	UWorld* World = GetWorld();
	AActor* Home = FindShotCamera(EDS2MenuShot::Home);
	ADS2GarageShowroom* Showroom = Cast<ADS2GarageShowroom>(UGameplayStatics::GetActorOfClass(this, ADS2GarageShowroom::StaticClass()));
	for (TActorIterator<ASkeletalMeshActor> It(World); It; ++It) { IntroMechanic = *It; break; }
	if (!World || !Home || !Showroom || !IntroMechanic) return false;
	IntroPlayedFor = GetGameInstance();
	UE_LOG(LogTemp, Display, TEXT("DS2 menu intro: playing"));
	IntroWaitTime = -1.0f;

	// Shot directions: from each subject towards the home camera (that side is the one dressed for the camera).
	const FVector HomeLoc = Home->GetActorLocation();
	MechFocus = IntroMechanic->GetActorLocation() + FVector(0, 0, 135.0);
	MechDir = (HomeLoc - MechFocus).GetSafeNormal2D().RotateAngleAxis(-12.0, FVector::UpVector);
	CarFocus = Showroom->GetActorLocation() + FVector(0, 0, 55.0);
	CarDir = (HomeLoc - CarFocus).GetSafeNormal2D().RotateAngleAxis(35.0, FVector::UpVector);

	FActorSpawnParameters P;
	P.ObjectFlags |= RF_Transient;
	IntroCamA = World->SpawnActor<ACameraActor>(P);
	IntroCamB = World->SpawnActor<ACameraActor>(P);
	for (ACameraActor* C : { IntroCamA.Get(), IntroCamB.Get() })
	{
		C->GetCameraComponent()->SetFieldOfView(40.0f);       // tighter, more cinematic than the menu camera
		C->GetCameraComponent()->bConstrainAspectRatio = false;
	}
	// Mechanic shows off with a different pose; she returns to her idle pose once the camera is on the car.
	if (USkeletalMeshComponent* SK = IntroMechanic->GetSkeletalMeshComponent())
	{
		MechanicIdleAnim = SK->AnimationData.AnimToPlay;
		if (UAnimationAsset* Showoff = Cast<UAnimationAsset>(IntroShowoffAnim.TryLoad())) SK->PlayAnimation(Showoff, true);
	}
	if (MenuWidget) MenuWidget->SetVisibility(ESlateVisibility::Collapsed);
	SetInputMode(FInputModeGameOnly());
	bShowMouseCursor = false;
	IntroPhase = 1;
	IntroTime = 0.0f;
	PlayerTick(0.0f);
	SetViewTarget(IntroCamA);
	return true;
}

void ADS2MenuPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	if (IntroWaitTime >= 0.0f && IntroPhase == 0)
	{
		IntroWaitTime += DeltaTime;
		if (!StartIntro() && IntroWaitTime > 6.0f)
		{
			IntroWaitTime = -1.0f; // gave up: show the menu
			UE_LOG(LogTemp, Warning, TEXT("DS2 menu intro skipped: mechanic / showroom / home camera not found"));
			if (MenuWidget) MenuWidget->SetVisibility(ESlateVisibility::Visible);
		}
		return;
	}
	if (IntroPhase == 0 || !IntroCamA || !IntroCamB) return;
	IntroTime += DeltaTime;

	// Mechanic: slow push-in from 3.4 m to 2.4 m, slightly above eye level.
	const float A = FMath::Clamp(IntroTime / IntroMechanicSeconds, 0.0f, 1.0f);
	const FVector MechCam = MechFocus + MechDir * FMath::Lerp(340.0f, 240.0f, FMath::SmoothStep(0.0f, 1.0f, A)) + FVector(0, 0, 25.0);
	IntroCamA->SetActorLocationAndRotation(MechCam, (MechFocus - MechCam).Rotation());

	// Car: low three-quarter view, orbiting 30 degrees around it.
	const float CarT = FMath::Max(0.0f, IntroTime - IntroMechanicSeconds);
	const FVector Dir = CarDir.RotateAngleAxis(-30.0 * FMath::Clamp(CarT / (IntroCarSeconds + IntroBlendSeconds), 0.0f, 1.0f), FVector::UpVector);
	const FVector CarCam = CarFocus + Dir * 560.0 + FVector(0, 0, 25.0);
	IntroCamB->SetActorLocationAndRotation(CarCam, (CarFocus - CarCam).Rotation());

	if (IntroPhase == 1 && IntroTime >= IntroMechanicSeconds)
	{
		IntroPhase = 2;
		SetViewTargetWithBlend(IntroCamB, 1.1f, VTBlend_EaseInOut, 2.0f);
	}
	else if (IntroPhase == 2 && IntroTime >= IntroMechanicSeconds + 1.1f && MechanicIdleAnim)
	{
		if (USkeletalMeshComponent* SK = IntroMechanic ? IntroMechanic->GetSkeletalMeshComponent() : nullptr) SK->PlayAnimation(MechanicIdleAnim, true);
		MechanicIdleAnim = nullptr;
	}
	if (IntroPhase == 2 && IntroTime >= IntroMechanicSeconds + IntroCarSeconds)
	{
		IntroPhase = 3;
		SetMenuShot(EDS2MenuShot::Home, IntroBlendSeconds); // camera blends back to the menu view
	}
	else if (IntroPhase == 3 && IntroTime >= IntroMechanicSeconds + IntroCarSeconds + IntroBlendSeconds)
	{
		FinishIntro(false);
	}
}

void ADS2MenuPlayerController::FinishIntro(bool bSkipped)
{
	if (IntroPhase == 0) return;
	IntroPhase = 0;
	if (bSkipped) SetMenuShot(EDS2MenuShot::Home, 0.5f);
	if (MechanicIdleAnim && IntroMechanic)
	{
		if (USkeletalMeshComponent* SK = IntroMechanic->GetSkeletalMeshComponent()) SK->PlayAnimation(MechanicIdleAnim, true);
		MechanicIdleAnim = nullptr;
	}
	// Destroy the intro cameras only once nothing is blending from them.
	FTimerHandle H;
	TWeakObjectPtr<ACameraActor> WA = IntroCamA, WB = IntroCamB;
	GetWorldTimerManager().SetTimer(H, [WA, WB]() { if (WA.IsValid()) WA->Destroy(); if (WB.IsValid()) WB->Destroy(); }, 1.0f, false);
	IntroCamA = IntroCamB = nullptr;
	if (MenuWidget)
	{
		MenuWidget->SetVisibility(ESlateVisibility::Visible);
		if (UDS2MainMenuWidget* MM = Cast<UDS2MainMenuWidget>(MenuWidget)) MM->PlayFadeIn();
	}
	FInputModeUIOnly InputMode;
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(InputMode);
	bShowMouseCursor = true;
}

void ADS2MenuPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (MenuWidget)
	{
		MenuWidget->RemoveFromParent();
		MenuWidget = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}

AActor* ADS2MenuPlayerController::FindShotCamera(EDS2MenuShot Shot) const
{
	const FName Tag = (Shot == EDS2MenuShot::Garage) ? FName(TEXT("DS2_GarageCam")) : FName(TEXT("DS2_HomeCam"));
	TArray<AActor*> Cameras;
	UGameplayStatics::GetAllActorsOfClass(this, ACameraActor::StaticClass(), Cameras);
	for (AActor* Cam : Cameras)
	{
		if (Cam && Cam->ActorHasTag(Tag))
		{
			return Cam;
		}
	}
	// Older levels: a camera named/tagged GarageCamera serves every shot.
	for (AActor* Cam : Cameras)
	{
		if (Cam && (Cam->ActorHasTag(FName(TEXT("GarageCamera"))) || Cam->GetName().Contains(TEXT("GarageCamera"))))
		{
			return Cam;
		}
	}
	return Cameras.IsEmpty() ? nullptr : Cameras[0];
}

void ADS2MenuPlayerController::SetMenuShot(EDS2MenuShot Shot, float BlendSeconds)
{
	if (AActor* Cam = FindShotCamera(Shot))
	{
		if (BlendSeconds > 0.0f)
		{
			SetViewTargetWithBlend(Cam, BlendSeconds, VTBlend_EaseInOut, 2.5f);
		}
		else
		{
			SetViewTarget(Cam);
		}
	}
	if (ADS2GarageShowroom* Showroom = Cast<ADS2GarageShowroom>(UGameplayStatics::GetActorOfClass(this, ADS2GarageShowroom::StaticClass())))
	{
		Showroom->SetTurntableMode(Shot == EDS2MenuShot::Garage);
	}
}

void ADS2MenuPlayerController::PreviewVehicleInGarage(FName VehicleId)
{
	if (ADS2GarageShowroom* Showroom = Cast<ADS2GarageShowroom>(UGameplayStatics::GetActorOfClass(this, ADS2GarageShowroom::StaticClass())))
	{
		Showroom->PreviewVehicleById(VehicleId);
	}
}
