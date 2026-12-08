#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "DS2PlayerState.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDS2PlayerStateUpdated, ADS2PlayerState*, PlayerState);

UENUM(BlueprintType)
enum class EDS2DriftEventType : uint8
{
	None,
	Banked,     // drift ended cleanly, points added to score
	ComboLost   // drift ended in a crash/spin, pending points discarded
};

/** Last drift result. Serial increments every event so the HUD can animate each one exactly once. */
USTRUCT(BlueprintType)
struct FDS2DriftEvent
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "DS2|Drift") EDS2DriftEventType Type = EDS2DriftEventType::None;
	UPROPERTY(BlueprintReadOnly, Category = "DS2|Drift") int32 Points = 0;
	UPROPERTY(BlueprintReadOnly, Category = "DS2|Drift") int32 Serial = 0;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnDS2DriftEvent, ADS2PlayerState*, PlayerState, const FDS2DriftEvent&, Event);

/**
 * Shared replicated PlayerState across DS2 Lobby and Race worlds.
 * Preserves locked vehicle selection and lobby identity across SeamlessTravel.
 */
UCLASS()
class DS2_API ADS2PlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	ADS2PlayerState();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void CopyProperties(APlayerState* PlayerState) override;
	virtual void OverrideWith(APlayerState* PlayerState) override;

	UFUNCTION(BlueprintPure, Category = "DS2|Player")
	FName GetSelectedVehicleId() const { return SelectedVehicleId; }

	UFUNCTION(BlueprintPure, Category = "DS2|Player")
	bool IsVehicleLocked() const { return bVehicleLocked; }

	UFUNCTION(BlueprintPure, Category = "DS2|Player")
	bool IsReady() const { return bIsReady; }

	UFUNCTION(BlueprintPure, Category = "DS2|Player")
	bool IsHost() const { return bIsHost; }

	UFUNCTION(BlueprintPure, Category = "DS2|Player")
	int32 GetLobbySlotIndex() const { return LobbySlotIndex; }

	UFUNCTION(BlueprintPure, Category = "DS2|Player")
	FString GetEffectiveDisplayName() const;

	UFUNCTION(BlueprintPure, Category = "DS2|Player")
	FString GetPlayerUniqueKey() const { return PlayerUniqueKey; }

	// Server-authoritative mutators (called only by GameMode / server authority)
	void AuthSetInitialVehicle(FName InVehicleId, bool bLockImmediately = true);
	void AuthSetReady(bool bInReady);
	void AuthSetHost(bool bInHost);
	void AuthSetLobbySlotIndex(int32 InSlotIndex);
	void AuthSetDisplayName(const FString& InDisplayName);
	void AuthSetPlayerUniqueKey(const FString& InUniqueKey);

	UPROPERTY(BlueprintAssignable, Category = "DS2|Player")
	FOnDS2PlayerStateUpdated OnPlayerLobbyDataUpdated;

	// ---------------- Race progress (server writes, everyone reads) ----------------
	UFUNCTION(BlueprintPure, Category = "DS2|Race") int32 GetCurrentLap() const { return CurrentLap; }
	UFUNCTION(BlueprintPure, Category = "DS2|Race") int32 GetNextCheckpointIndex() const { return NextCheckpointIndex; }
	UFUNCTION(BlueprintPure, Category = "DS2|Race") int32 GetRacePosition() const { return RacePosition; }
	UFUNCTION(BlueprintPure, Category = "DS2|Race") bool HasFinishedRace() const { return bFinishedRace; }
	UFUNCTION(BlueprintPure, Category = "DS2|Race") float GetFinishTimeSeconds() const { return FinishTimeSeconds; }
	UFUNCTION(BlueprintPure, Category = "DS2|Race") float GetBestLapSeconds() const { return BestLapSeconds; }
	UFUNCTION(BlueprintPure, Category = "DS2|Race") float GetLastLapSeconds() const { return LastLapSeconds; }
	UFUNCTION(BlueprintPure, Category = "DS2|Race") float GetCurrentLapStartRaceTime() const { return CurrentLapStartRaceTime; }

	// ---------------- Drift scoring ----------------
	UFUNCTION(BlueprintPure, Category = "DS2|Drift") int32 GetDriftScore() const { return DriftScore; }
	UFUNCTION(BlueprintPure, Category = "DS2|Drift") int32 GetPendingDriftPoints() const { return PendingDriftPoints; }
	UFUNCTION(BlueprintPure, Category = "DS2|Drift") float GetDriftMultiplier() const { return DriftMultiplier; }
	UFUNCTION(BlueprintPure, Category = "DS2|Drift") int32 GetDriftCombo() const { return DriftCombo; }
	UFUNCTION(BlueprintPure, Category = "DS2|Drift") bool IsDrifting() const { return bIsDrifting; }
	UFUNCTION(BlueprintPure, Category = "DS2|Drift") FDS2DriftEvent GetLastDriftEvent() const { return LastDriftEvent; }

	UPROPERTY(BlueprintAssignable, Category = "DS2|Race") FOnDS2PlayerStateUpdated OnRaceDataUpdated;
	UPROPERTY(BlueprintAssignable, Category = "DS2|Drift") FOnDS2DriftEvent OnDriftEvent;

	// Server-only writers (GameMode / drift component)
	void AuthResetRaceProgress();
	void AuthSetRaceProgress(int32 InLap, int32 InNextCheckpoint);
	void AuthSetRacePosition(int32 InPosition);
	void AuthCompleteLap(float LapSeconds, float RaceTimeNow);
	void AuthFinishRace(float InFinishTime);
	void AuthSetDriftLive(bool bInDrifting, int32 InPendingPoints, float InMultiplier, int32 InCombo);
	void AuthPushDriftEvent(EDS2DriftEventType Type, int32 Points);
	void AuthResetForLobby();

protected:
	UPROPERTY(ReplicatedUsing = OnRep_PlayerLobbyData, BlueprintReadOnly, Category = "DS2|Player")
	FName SelectedVehicleId = NAME_None;

	UPROPERTY(ReplicatedUsing = OnRep_PlayerLobbyData, BlueprintReadOnly, Category = "DS2|Player")
	bool bVehicleLocked = false;

	UPROPERTY(ReplicatedUsing = OnRep_PlayerLobbyData, BlueprintReadOnly, Category = "DS2|Player")
	bool bIsReady = false;

	UPROPERTY(ReplicatedUsing = OnRep_PlayerLobbyData, BlueprintReadOnly, Category = "DS2|Player")
	bool bIsHost = false;

	UPROPERTY(ReplicatedUsing = OnRep_PlayerLobbyData, BlueprintReadOnly, Category = "DS2|Player")
	int32 LobbySlotIndex = INDEX_NONE;

	UPROPERTY(ReplicatedUsing = OnRep_PlayerLobbyData, BlueprintReadOnly, Category = "DS2|Player")
	FString DisplayPlayerName;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "DS2|Player")
	FString PlayerUniqueKey;

	UFUNCTION()
	void OnRep_PlayerLobbyData();

	UPROPERTY(ReplicatedUsing = OnRep_RaceData) int32 CurrentLap = 0;
	UPROPERTY(ReplicatedUsing = OnRep_RaceData) int32 NextCheckpointIndex = 0;
	UPROPERTY(ReplicatedUsing = OnRep_RaceData) int32 RacePosition = 0;
	UPROPERTY(ReplicatedUsing = OnRep_RaceData) bool bFinishedRace = false;
	UPROPERTY(ReplicatedUsing = OnRep_RaceData) float FinishTimeSeconds = 0.0f;
	UPROPERTY(ReplicatedUsing = OnRep_RaceData) float BestLapSeconds = 0.0f;
	UPROPERTY(ReplicatedUsing = OnRep_RaceData) float LastLapSeconds = 0.0f;
	UPROPERTY(ReplicatedUsing = OnRep_RaceData) float CurrentLapStartRaceTime = 0.0f;

	UPROPERTY(ReplicatedUsing = OnRep_RaceData) int32 DriftScore = 0;
	UPROPERTY(ReplicatedUsing = OnRep_RaceData) int32 PendingDriftPoints = 0;
	UPROPERTY(ReplicatedUsing = OnRep_RaceData) float DriftMultiplier = 1.0f;
	UPROPERTY(ReplicatedUsing = OnRep_RaceData) int32 DriftCombo = 0;
	UPROPERTY(ReplicatedUsing = OnRep_RaceData) bool bIsDrifting = false;
	UPROPERTY(ReplicatedUsing = OnRep_LastDriftEvent) FDS2DriftEvent LastDriftEvent;

	UFUNCTION() void OnRep_RaceData();
	UFUNCTION() void OnRep_LastDriftEvent();
	void NotifyRaceDataUpdated();

	void NotifyLobbyDataUpdated();
};
