#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "DS2LobbyGameState.generated.h"

class ADS2PlayerState;

UENUM(BlueprintType)
enum class EDS2LobbyPhase : uint8
{
	WaitingForPlayers,
	ReadyToStart,
	StartingRace,
	InRace
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnDS2LobbyStateChanged);

/**
 * Replicated lobby state: selected track, player roster, readiness summary, and capacity.
 */
UCLASS()
class DS2_API ADS2LobbyGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	ADS2LobbyGameState();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void AddPlayerState(APlayerState* PlayerState) override;
	virtual void RemovePlayerState(APlayerState* PlayerState) override;

	UFUNCTION(BlueprintPure, Category = "DS2|Lobby")
	FName GetSelectedTrackId() const { return SelectedTrackId; }

	UFUNCTION(BlueprintPure, Category = "DS2|Lobby")
	EDS2LobbyPhase GetLobbyPhase() const { return LobbyPhase; }

	UFUNCTION(BlueprintPure, Category = "DS2|Lobby")
	int32 GetMaxLobbyPlayers() const { return MaxLobbyPlayers; }

	UFUNCTION(BlueprintPure, Category = "DS2|Lobby")
	int32 GetCurrentPlayerCount() const { return PlayerArray.Num(); }

	UFUNCTION(BlueprintPure, Category = "DS2|Lobby")
	FString GetLobbyStatusMessage() const { return LobbyStatusMessage; }

	UFUNCTION(BlueprintPure, Category = "DS2|Lobby")
	bool CanStartRace() const { return bCanStartRace; }

	UFUNCTION(BlueprintCallable, Category = "DS2|Lobby")
	TArray<ADS2PlayerState*> GetSortedLobbyPlayers() const;

	// Server-only mutators
	void AuthSetSelectedTrackId(FName InTrackId);
	void AuthSetLobbyPhase(EDS2LobbyPhase InPhase);
	void AuthSetMaxLobbyPlayers(int32 InMaxPlayers);
	void AuthSetStatusMessage(const FString& InMessage);
	void AuthSetCanStartRace(bool bInCanStart);

	void BroadcastLobbyChanged();

	UPROPERTY(BlueprintAssignable, Category = "DS2|Lobby")
	FOnDS2LobbyStateChanged OnLobbyStateChanged;

protected:
	UPROPERTY(ReplicatedUsing = OnRep_LobbyState, BlueprintReadOnly, Category = "DS2|Lobby")
	FName SelectedTrackId = NAME_None;

	UPROPERTY(ReplicatedUsing = OnRep_LobbyState, BlueprintReadOnly, Category = "DS2|Lobby")
	EDS2LobbyPhase LobbyPhase = EDS2LobbyPhase::WaitingForPlayers;

	UPROPERTY(ReplicatedUsing = OnRep_LobbyState, BlueprintReadOnly, Category = "DS2|Lobby")
	int32 MaxLobbyPlayers = 8;

	UPROPERTY(ReplicatedUsing = OnRep_LobbyState, BlueprintReadOnly, Category = "DS2|Lobby")
	FString LobbyStatusMessage;

	UPROPERTY(ReplicatedUsing = OnRep_LobbyState, BlueprintReadOnly, Category = "DS2|Lobby")
	bool bCanStartRace = false;

	UFUNCTION()
	void OnRep_LobbyState();

	UFUNCTION()
	void HandleMemberPlayerUpdated(ADS2PlayerState* UpdatedPlayer);
};
