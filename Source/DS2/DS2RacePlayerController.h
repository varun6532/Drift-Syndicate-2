#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "DS2RacePlayerController.generated.h"

class UDS2DriveHudWidget;
class UDS2PauseMenuWidget;
class UDS2ResultsWidget;

/**
 * Race PlayerController. Driving input itself stays in DriftMaster's car Blueprint.
 * This class: input mode, the DS2 HUD / pause / results widgets, and (server side)
 * telling the GameMode whenever a car is possessed so the vehicle lock can be enforced.
 *
 * Widget classes are Widget Blueprints chosen in Config/DefaultGame.ini [DS2UI], so the
 * look is edited in UMG and never hard-coded here.
 */
UCLASS(Config = Game)
class DS2_API ADS2RacePlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ADS2RacePlayerController();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnPossess(APawn* InPawn) override;
	virtual void AcknowledgePossession(APawn* P) override;
	virtual void SetupInputComponent() override;
	virtual void PlayerTick(float DeltaTime) override;

	UFUNCTION(Client, Reliable)
	void ClientPrepareForRace();

	UFUNCTION(BlueprintCallable, Category = "DS2|Race")
	void SetPauseMenuOpen(bool bOpen);

	UFUNCTION(BlueprintCallable, Category = "DS2|Race")
	void TogglePauseMenu();

	UFUNCTION(BlueprintPure, Category = "DS2|Race")
	bool IsPauseMenuOpen() const;

protected:
	UPROPERTY(Config) FSoftClassPath DriveHudClass;
	UPROPERTY(Config) FSoftClassPath PauseMenuClass;
	UPROPERTY(Config) FSoftClassPath ResultsClass;
	/** Name prefix of DriftMaster's own gauge widget, hidden when the DS2 HUD is active. */
	UPROPERTY(Config) FString LegacyGaugeWidgetPrefix = TEXT("WBP_Gauge");

	UPROPERTY(Transient) TObjectPtr<UDS2DriveHudWidget> DriveHud;
	UPROPERTY(Transient) TObjectPtr<UDS2PauseMenuWidget> PauseMenu;
	UPROPERTY(Transient) TObjectPtr<UDS2ResultsWidget> Results;

	bool bResultsShown = false;

	void RestoreDrivingInputMode();
	void EnsureHud();
	void HideLegacyGauge();
	float NextLegacyGaugeCheck = 0.0f;
	void ShowResultsIfNeeded();
};
