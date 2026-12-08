#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "DS2TimedEventTypes.h"
#include "DS2RaceGameState.generated.h"

class ADS2PlayerState;

UENUM(BlueprintType)
enum class EDS2RacePhase : uint8
{
	WaitingForPlayers,   // seamless travel still bringing players in
	Countdown,           // grid frozen, lights counting down
	Racing,
	Results,             // race over, results screen, then back to lobby
	FreeDrive            // map has no checkpoints: drive only, no race rules (never faked)
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnDS2RaceStateChanged);

/**
 * Replicated race state everyone can see. The GameMode (server) writes it, every client reads it.
 * Times are server world time, so clients compare them against GetServerWorldTimeSeconds().
 */
UCLASS()
class DS2_API ADS2RaceGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	ADS2RaceGameState();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UFUNCTION(BlueprintPure, Category = "DS2|Race") FName GetActiveTrackId() const { return ActiveTrackId; }
	UFUNCTION(BlueprintPure, Category = "DS2|Race") EDS2RacePhase GetRacePhase() const { return RacePhase; }
	UFUNCTION(BlueprintPure, Category = "DS2|Race") int32 GetTotalLaps() const { return TotalLaps; }
	UFUNCTION(BlueprintPure, Category = "DS2|Race") int32 GetNumCheckpoints() const { return NumCheckpoints; }

	/** Seconds left on the start countdown (0 when not counting down). */
	UFUNCTION(BlueprintPure, Category = "DS2|Race") float GetCountdownRemaining() const;

	/** Seconds since the green light; frozen at race end. 0 before start. */
	UFUNCTION(BlueprintPure, Category = "DS2|Race") float GetRaceElapsedSeconds() const;

	/** Seconds until the server returns everyone to the lobby (Results phase only). */
	UFUNCTION(BlueprintPure, Category = "DS2|Race") float GetResultsRemaining() const;

	UFUNCTION(BlueprintPure, Category = "DS2|Race") float GetRaceStartServerTime() const { return RaceStartServerTime; }

	/** Players ordered by RacePosition (1st first). Valid on every machine. */
	UFUNCTION(BlueprintCallable, Category = "DS2|Race")
	TArray<ADS2PlayerState*> GetPlayersByPosition() const;

	UPROPERTY(BlueprintAssignable, Category = "DS2|Race")
	FOnDS2RaceStateChanged OnRaceStateChanged;

	// ---- timed checkpoint event (Phase 2) ----
	UFUNCTION(BlueprintPure, Category = "DS2|Timed") EDS2RaceMode GetRaceMode() const { return RaceMode; }
	UFUNCTION(BlueprintPure, Category = "DS2|Timed") bool IsTimedEvent() const { return RaceMode == EDS2RaceMode::TimedCheckpoint; }
	UFUNCTION(BlueprintPure, Category = "DS2|Timed") EDS2EventDifficulty GetEventDifficulty() const { return EventDifficulty; }
	/** Seconds left on the clock: the starting time before GO, frozen once the run ends. */
	UFUNCTION(BlueprintPure, Category = "DS2|Timed") float GetTimeRemaining() const;
	UFUNCTION(BlueprintPure, Category = "DS2|Timed") EDS2TimedOutcome GetTimedOutcome() const { return TimedOutcome; }
	UFUNCTION(BlueprintPure, Category = "DS2|Timed") int32 GetCheckpointsCleared() const { return CheckpointsCleared; }
	UFUNCTION(BlueprintPure, Category = "DS2|Timed") int32 GetCheckpointsTotal() const { return CheckpointsTotal; }
	UFUNCTION(BlueprintPure, Category = "DS2|Timed") float GetLastTimeBonus() const { return LastTimeBonus; }
	/** Increments on every time bonus (HUD pop). */
	UFUNCTION(BlueprintPure, Category = "DS2|Timed") int32 GetTimeBonusSerial() const { return TimeBonusSerial; }
	/** Personal-record event id for this run ("timed_<track>_<difficulty>" or "circuit_<track>"). */
	UFUNCTION(BlueprintPure, Category = "DS2|Timed") FName GetEventId() const { return EventId; }

	// ---- server-only writers ----
	void AuthSetActiveTrackId(FName InTrackId);
	void AuthSetRacePhase(EDS2RacePhase InPhase);
	void AuthConfigureRoute(int32 InTotalLaps, int32 InNumCheckpoints);
	void AuthBeginCountdown(float Seconds);
	void AuthStartRace();
	void AuthEndRace(float ResultsSeconds);
	void AuthConfigureEvent(EDS2RaceMode InMode, EDS2EventDifficulty InDifficulty, FName InEventId);
	void AuthSetTimedClock(float InDeadlineRaceTime, int32 InCleared, int32 InTotal);
	void AuthPushTimeBonus(float BonusSeconds, float InDeadlineRaceTime, int32 InCleared);
	void AuthEndTimedRun(EDS2TimedOutcome InOutcome, float InRemaining, int32 InCleared);

protected:
	UPROPERTY(ReplicatedUsing = OnRep_RaceState, BlueprintReadOnly, Category = "DS2|Race") FName ActiveTrackId = NAME_None;
	UPROPERTY(ReplicatedUsing = OnRep_RaceState, BlueprintReadOnly, Category = "DS2|Race") EDS2RacePhase RacePhase = EDS2RacePhase::WaitingForPlayers;
	UPROPERTY(ReplicatedUsing = OnRep_RaceState, BlueprintReadOnly, Category = "DS2|Race") int32 TotalLaps = 0;
	UPROPERTY(ReplicatedUsing = OnRep_RaceState, BlueprintReadOnly, Category = "DS2|Race") int32 NumCheckpoints = 0;
	UPROPERTY(ReplicatedUsing = OnRep_RaceState) float CountdownEndServerTime = 0.0f;
	UPROPERTY(ReplicatedUsing = OnRep_RaceState) float RaceStartServerTime = 0.0f;
	UPROPERTY(ReplicatedUsing = OnRep_RaceState) float RaceEndServerTime = 0.0f;
	UPROPERTY(ReplicatedUsing = OnRep_RaceState) float ReturnToLobbyServerTime = 0.0f;

	UPROPERTY(ReplicatedUsing = OnRep_RaceState) EDS2RaceMode RaceMode = EDS2RaceMode::Circuit;
	UPROPERTY(ReplicatedUsing = OnRep_RaceState) EDS2EventDifficulty EventDifficulty = EDS2EventDifficulty::Normal;
	UPROPERTY(ReplicatedUsing = OnRep_RaceState) FName EventId = NAME_None;
	/** Race-elapsed seconds at which the clock reaches zero. */
	UPROPERTY(Replicated) float TimedDeadlineRaceTime = 0.0f;
	UPROPERTY(ReplicatedUsing = OnRep_RaceState) EDS2TimedOutcome TimedOutcome = EDS2TimedOutcome::None;
	UPROPERTY(Replicated) float TimeRemainingAtEnd = 0.0f;
	UPROPERTY(Replicated) int32 CheckpointsCleared = 0;
	UPROPERTY(Replicated) int32 CheckpointsTotal = 0;
	UPROPERTY(Replicated) float LastTimeBonus = 0.0f;
	UPROPERTY(Replicated) int32 TimeBonusSerial = 0;

	UFUNCTION() void OnRep_RaceState();
	void NotifyChanged();
};
