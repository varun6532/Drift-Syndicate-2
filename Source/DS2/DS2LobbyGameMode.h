#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "DS2LobbyGameMode.generated.h"

class ADS2LobbyPlayerController;
class ADS2PlayerState;

/**
 * Server-authoritative multiplayer lobby GameMode.
 * Enforces vehicle locking, host-only track selection, readiness checks, and race start travel.
 */
UCLASS()
class DS2_API ADS2LobbyGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ADS2LobbyGameMode();

	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage) override;
	virtual FString InitNewPlayer(APlayerController* NewPlayerController, const FUniqueNetIdRepl& UniqueId, const FString& Options, const FString& Portal = TEXT("")) override;
	virtual void PostLogin(APlayerController* NewPlayer) override;
	virtual void Logout(AController* Exiting) override;
	virtual void HandleSeamlessTravelPlayer(AController*& C) override;

	// Server-validated handlers invoked by ADS2LobbyPlayerController Server RPCs
	void HandleSubmitInitialProfile(ADS2LobbyPlayerController* RequestingPC, FName VehicleId, const FString& DisplayName);
	void HandleSetReady(ADS2LobbyPlayerController* RequestingPC, bool bNewReady);
	void HandleSelectTrack(ADS2LobbyPlayerController* RequestingPC, FName TrackId);
	void HandleStartRace(ADS2LobbyPlayerController* RequestingPC);

protected:
	static constexpr int32 MaxSupportedSlots = 8;

	int32 AllocateLobbySlotIndex() const;
	void RefreshLobbyReadinessAndMetadata();
	bool ValidateLobbyForRaceStart(FString& OutReason) const;
	FString BuildPlayerUniqueKey(const FUniqueNetIdRepl& UniqueId, const APlayerController* PC) const;
};
