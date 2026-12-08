#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "DS2MenuPlayerController.generated.h"

class UUserWidget;

/** Camera framings in the Main Menu / Garage level. */
UENUM(BlueprintType)
enum class EDS2MenuShot : uint8
{
	Home,    // cinematic hero shot, car to the right of the menu
	Garage   // closer three-quarter showroom shot, car turns on the turntable
};

/**
 * PlayerController for Main Menu and Garage (/Game/MYMAP).
 * Spawns the Main Menu Widget Blueprint chosen in Config/DefaultGame.ini and drives the
 * level's camera shots: CameraActors tagged DS2_HomeCam and DS2_GarageCam.
 */
UCLASS(Config = Game)
class DS2_API ADS2MenuPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ADS2MenuPlayerController();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UFUNCTION(BlueprintCallable, Category = "DS2|Menu")
	void PreviewVehicleInGarage(FName VehicleId);

	/** Blends to a camera shot and switches the showroom between hero pose and turntable. */
	UFUNCTION(BlueprintCallable, Category = "DS2|Menu")
	void SetMenuShot(EDS2MenuShot Shot, float BlendSeconds = 0.9f);

protected:
	UPROPERTY(Config) FSoftClassPath MainMenuWidgetClass;

	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> MenuWidget = nullptr;

	AActor* FindShotCamera(EDS2MenuShot Shot) const;

	// ---- Intro (first main-menu visit per game launch): mechanic show-off -> car -> blend to the menu camera.
	// Like a small Level Sequence, but built from whatever mechanic / showroom / home camera the level has.
	UPROPERTY(Config) bool bPlayMenuIntro = true;
	UPROPERTY(Config) float IntroMechanicSeconds = 3.6f;
	UPROPERTY(Config) float IntroCarSeconds = 4.2f;
	UPROPERTY(Config) float IntroBlendSeconds = 1.6f;
	UPROPERTY(Config) FSoftObjectPath IntroShowoffAnim = FSoftObjectPath(TEXT("/Game/IdaFaber/Demo/Animations/Girl/AS_Pose_F_02.AS_Pose_F_02"));

	virtual void PlayerTick(float DeltaTime) override;
	virtual void SetupInputComponent() override;
	bool StartIntro();
	float IntroWaitTime = -1.0f; // >= 0 while waiting for the streamed-in mechanic / showroom
	void FinishIntro(bool bSkipped);
	void SkipIntro() { if (IntroPhase > 0) FinishIntro(true); }

	UPROPERTY(Transient) TObjectPtr<class ACameraActor> IntroCamA = nullptr;
	UPROPERTY(Transient) TObjectPtr<class ACameraActor> IntroCamB = nullptr;
	UPROPERTY(Transient) TObjectPtr<class ASkeletalMeshActor> IntroMechanic = nullptr;
	UPROPERTY(Transient) TObjectPtr<class UAnimationAsset> MechanicIdleAnim = nullptr;
	int32 IntroPhase = 0;      // 0 none, 1 mechanic, 2 car, 3 blending back
	float IntroTime = 0.0f;
	FVector MechFocus, MechDir, CarFocus, CarDir;
	// Played once per game session (a new PIE session or game launch plays it again; returning from a race does not).
	static TWeakObjectPtr<UGameInstance> IntroPlayedFor;
};
