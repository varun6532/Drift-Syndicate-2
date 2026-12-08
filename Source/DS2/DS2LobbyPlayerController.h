#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "DS2LobbyPlayerController.generated.h"

class UUserWidget;

/**
 * PlayerController for the Multiplayer Lobby.
 * Sends validated client requests (initial vehicle commit, ready toggle, host track select, start race)
 * to ADS2LobbyGameMode and drives the local lobby UI + showroom camera.
 * The lobby screen is the Widget Blueprint set in Config/DefaultGame.ini (LobbyWidgetClass).
 */
UCLASS(Config = Game)
class DS2_API ADS2LobbyPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ADS2LobbyPlayerController();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnRep_PlayerState() override;
	virtual void PlayerTick(float DeltaTime) override;

	UFUNCTION(BlueprintCallable, Category = "DS2|Lobby")
	void ToggleReady();

	UFUNCTION(BlueprintCallable, Category = "DS2|Lobby")
	void SetReady(bool bNewReady);

	UFUNCTION(BlueprintCallable, Category = "DS2|Lobby")
	void SelectTrack(FName TrackId);

	UFUNCTION(BlueprintCallable, Category = "DS2|Lobby")
	void StartRace();

	UFUNCTION(BlueprintCallable, Category = "DS2|Lobby")
	void LeaveLobby();

	UFUNCTION(Server, Reliable)
	void ServerSubmitInitialProfile(FName VehicleId, const FString& DisplayName);

	UFUNCTION(Server, Reliable)
	void ServerSetReady(bool bNewReady);

	UFUNCTION(Server, Reliable)
	void ServerSelectTrack(FName TrackId);

	UFUNCTION(Server, Reliable)
	void ServerStartRace();

	UFUNCTION(Client, Reliable)
	void ClientNotifyLobbyError(const FString& ErrorMessage);

	UUserWidget* GetLobbyWidget() const { return LobbyWidget; }

protected:
	UPROPERTY(Config) FSoftClassPath LobbyWidgetClass;

	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> LobbyWidget = nullptr;

	bool bInitialProfileSubmitted = false;

	void EnsureLocalLobbySetup();
	void TrySubmitInitialProfile();
	void FocusLobbyCamera();

	/** Dev-only QA camera driven by ds2.Lobby.DebugCam (never spawned in Shipping). */
	UPROPERTY(Transient)
	TObjectPtr<class ACameraActor> DebugCam;
};
