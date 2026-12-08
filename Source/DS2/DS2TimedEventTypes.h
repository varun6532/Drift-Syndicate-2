#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Engine/StaticMesh.h"
#include "DS2EconomyTypes.h"
#include "DS2TimedEventTypes.generated.h"

/**
 * DS2 Phase 2: timed checkpoint racing ("Time Attack").
 *
 * The player races the clock alone. The clock starts with enough time to reach the first checkpoint
 * (plus a start buffer); every valid checkpoint crossing adds the time budgeted for the NEXT segment.
 * The budget is the real route length of that segment divided by the difficulty's reference speed,
 * so the same difficulty is equally hard on a short or a long track.
 *
 * Data: /Game/DS2/Data/DA_DS2TimedEvents (UDS2TimedEventCatalog). Rules: FDS2CheckpointClock (pure, tested).
 * Rewards: UDS2PlayerProfileSubsystem::AwardRaceCredits (Phase 1 API, unchanged).
 */

UENUM(BlueprintType)
enum class EDS2RaceMode : uint8
{
	Circuit,          // laps against AI / other players (Milestone 3)
	TimedCheckpoint   // solo against the clock (Phase 2)
};

UENUM(BlueprintType)
enum class EDS2TimedOutcome : uint8
{
	None,
	Running,
	Finished,
	TimeExpired
};

/** What happened when the car entered a checkpoint gate. Only Accepted and Finished change anything. */
UENUM(BlueprintType)
enum class EDS2GateResult : uint8
{
	Accepted,         // the next gate in order: time added
	Finished,         // the final crossing of the start/finish gate
	Duplicate,        // this gate was already credited on this lap (driving back through it)
	OutOfOrder,       // not the next gate (a skipped gate, or the start line at the green light)
	WrongWay,         // the right gate, but driven through backwards
	TimeExpired,      // the clock had already run out
	AlreadyFinished,
	NotRunning,
	InvalidGate
};

/** One difficulty of the timed event. Seconds per segment = segment length / ReferenceSpeedKmh. */
USTRUCT(BlueprintType)
struct DS2_API FDS2TimedDifficultyTuning
{
	GENERATED_BODY()

	/** Easy / Normal ("MEDIUM" in the UI) / Hard. Also selects the Credits table in DS2 Economy settings. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Timed") EDS2EventDifficulty Difficulty = EDS2EventDifficulty::Normal;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Timed") FText DisplayName;
	/** Average speed the clock is budgeted for, over the whole route (corners included). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Timed", meta = (ClampMin = "20.0", ClampMax = "300.0", Units = "km/h"))
	float ReferenceSpeedKmh = 80.0f;
	/** Extra seconds on the clock at the green light (launch, first corner). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Timed", meta = (ClampMin = "0.0", Units = "s"))
	float StartBufferSeconds = 5.0f;
	/** Floor for the time a single checkpoint adds (very short segments). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Timed", meta = (ClampMin = "0.0", Units = "s"))
	float MinCheckpointBonusSeconds = 1.0f;
};

/** Which tracks offer the timed event, and how. */
USTRUCT(BlueprintType)
struct DS2_API FDS2TimedTrackTuning
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Timed") FName TrackId = NAME_None;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Timed") bool bEnabled = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Timed", meta = (ClampMin = "1", ClampMax = "10")) int32 Laps = 2;
	/** Multiplies straight-line gate-to-gate distances when the route has no spline (DS1 gates are far apart, so the road is longer than the chord). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Timed", meta = (ClampMin = "1.0", ClampMax = "3.0")) float StraightLineRouteScale = 1.0f;
	/** For reference only: the lap length measured in the real map (the game always measures the live route). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Timed", meta = (Units = "m")) float MeasuredLapLengthMeters = 0.0f;
	/** Point-to-point roads (touge): distance between generated checkpoints along the road centreline. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Timed", meta = (Units = "m", ClampMin = "40")) float SprintGateSpacingMeters = 150.0f;
	/** How the tuning was checked (who drove it, times, margins). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Timed", meta = (MultiLine = "true")) FString TuningNotes;
};

/** Data-driven tuning for the timed checkpoint event. */
UCLASS(BlueprintType)
class DS2_API UDS2TimedEventCatalog : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UDS2TimedEventCatalog();

	/** Starting lights (seconds frozen on the grid before GO). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Timed", meta = (ClampMin = "1.0", ClampMax = "10.0", Units = "s"))
	float CountdownSeconds = 3.0f;
	/** Seconds the results screen stays up before returning to the menu. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Timed", meta = (ClampMin = "5.0", Units = "s"))
	float ResultsSeconds = 20.0f;
	/** A crossing counts as backwards when the car moves against the gate faster than this. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Timed", meta = (ClampMin = "0.0", Units = "km/h"))
	float WrongWaySpeedKmh = 5.0f;

	/** Mesh shown at each checkpoint (default: the mesh of BP_Checkpoint). Collision off: never an obstacle. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Timed|Visuals") TSoftObjectPtr<UStaticMesh> CheckpointMesh;
	/** Lifts the marker above the road surface. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Timed|Visuals", meta = (Units = "cm")) float CheckpointVisualHeightOffsetCm = 0.0f;
	/** The marker is scaled so its width across the road is this wide. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Timed|Visuals", meta = (ClampMin = "200.0", Units = "cm")) float CheckpointVisualWidthCm = 1600.0f;
	/** How many upcoming checkpoints are shown at once (cleared ones disappear). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Timed|Visuals", meta = (ClampMin = "1", ClampMax = "48")) int32 VisibleCheckpointsAhead = 3;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Timed") TArray<FDS2TimedDifficultyTuning> Difficulties;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Timed") TArray<FDS2TimedTrackTuning> Tracks;

	const FDS2TimedDifficultyTuning* FindDifficulty(EDS2EventDifficulty Difficulty) const;
	const FDS2TimedTrackTuning* FindTrack(FName TrackId) const;
	bool IsTrackEnabled(FName TrackId) const;

	/** DA_DS2TimedEvents ([DS2Timed] CatalogAsset in DefaultGame.ini), or the class defaults when it is missing. Never null. */
	static const UDS2TimedEventCatalog* Get();

	/** "timed_<track>_<easy|medium|hard>": one event (and one personal record) per track and difficulty. */
	static FName MakeEventId(FName TrackId, EDS2EventDifficulty Difficulty);
	/** EASY / MEDIUM / HARD / EXPERT. */
	static FText GetDifficultyLabel(EDS2EventDifficulty Difficulty);
	/** Accepts Easy, Medium, Normal, Hard, Expert (case-insensitive). */
	static bool ParseDifficulty(const FString& Text, EDS2EventDifficulty& OutDifficulty);
	/** The three difficulties the timed event offers, in order. */
	static TArray<EDS2EventDifficulty> GetOfferedDifficulties() { return { EDS2EventDifficulty::Easy, EDS2EventDifficulty::Normal, EDS2EventDifficulty::Hard }; }

	/**
	 * Clock budget from real route lengths.
	 * @param SegmentLengthsCm  N entries: route length from gate i to gate (i+1) % N.
	 * @param ApproachLengthCm  grid to gate 0 (the start line), driven before the first segment.
	 * @param OutSegmentSeconds N entries: time added when gate i is crossed (for the segment that follows it).
	 * @param OutStartSeconds   clock at the green light: start buffer + approach + segment 0.
	 */
	static void ComputeClockBudget(const TArray<float>& SegmentLengthsCm, float ApproachLengthCm, const FDS2TimedDifficultyTuning& Tuning,
		TArray<float>& OutSegmentSeconds, float& OutStartSeconds);
};

/**
 * Pure rules for one timed checkpoint run. No UObjects and no world: ADS2RaceGameMode feeds it real
 * gate entries from the race, and the automation tests drive the exact same code.
 *
 * Gates are 0..N-1; gate 0 is the start/finish line. The grid sits behind gate 0 and the first target is
 * gate 1, so a lap is 1, 2, ... N-1, 0. Each gate is credited at most once per lap.
 */
struct DS2_API FDS2CheckpointClock
{
	/** @return false (and stays unconfigured) for an invalid route. */
	bool Configure(int32 InNumGates, int32 InLaps, const TArray<float>& InSegmentSeconds, float InStartSeconds);
	void Start(float RaceTime);

	/** A car entered gate GateIndex. OutBonus = seconds added (0 unless Accepted). */
	EDS2GateResult OnGateEntered(int32 GateIndex, float RaceTime, bool bMovingForward, float& OutBonus);
	/** Call every tick. Returns true exactly once: on the tick the clock runs out. */
	bool UpdateExpiry(float RaceTime);

	float GetRemaining(float RaceTime) const;
	float GetDeadline() const { return Deadline; }
	float GetStartSeconds() const { return StartSeconds; }
	float GetRemainingAtEnd() const { return RemainingAtEnd; }
	float GetFinishRaceTime() const { return FinishRaceTime; }
	float GetLastLapSeconds() const { return LastLapSeconds; }
	float GetBestLapSeconds() const { return BestLapSeconds; }
	float GetTotalBonusSeconds() const { return TotalBonusSeconds; }
	int32 GetLap() const { return Lap; }
	int32 GetLaps() const { return Laps; }
	int32 GetNextGate() const { return NextGate; }
	int32 GetNumGates() const { return NumGates; }
	int32 GetGatesCleared() const { return GatesCleared; }
	int32 GetTotalGatesToClear() const { return NumGates * Laps; }
	int32 GetDuplicateCount() const { return Duplicates; }
	bool IsConfigured() const { return NumGates > 0; }
	bool IsRunning() const { return bStarted && !bFinished && !bExpired; }
	bool IsFinished() const { return bFinished; }
	bool IsExpired() const { return bExpired; }
	EDS2TimedOutcome GetOutcome() const;

	/** The reward request for this run, exactly as the race reports it (bCompleted only for a finished run). */
	FDS2RaceRewardRequest MakeRewardRequest(FName TrackId, EDS2EventDifficulty Difficulty, const FGuid& RaceInstanceId, FName VehicleId) const;

private:
	TArray<float> SegmentSeconds;
	TSet<int32> CreditedThisRun; // Lap * 10000 + Gate
	int32 NumGates = 0;
	int32 Laps = 0;
	int32 Lap = 1;
	int32 NextGate = 1;
	int32 GatesCleared = 0;
	int32 Duplicates = 0;
	float StartSeconds = 0.0f;
	float Deadline = 0.0f;
	float RemainingAtEnd = 0.0f;
	float FinishRaceTime = 0.0f;
	float LapStartRaceTime = 0.0f;
	float LastLapSeconds = 0.0f;
	float BestLapSeconds = 0.0f;
	float TotalBonusSeconds = 0.0f;
	bool bStarted = false;
	bool bFinished = false;
	bool bExpired = false;
};
