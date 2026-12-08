#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "DS2EconomyTypes.h"
#include "DS2TimedEventTypes.h"
#include "DS2RaceGameMode.generated.h"

class ADS2PlayerState;
class ADS2RaceCheckpoint;
class APlayerController;
class UPrimitiveComponent;
class USplineComponent;
class UStaticMeshComponent;
class AAIController;

/**
 * Server-authoritative race rules for DS2.
 *
 * Owns: which car each player gets, grid placement, the race lifecycle
 * (WaitingForPlayers -> Countdown -> Racing -> Results -> back to lobby), checkpoint/lap
 * progress, positions, finish detection, and enforcement of the locked vehicle.
 *
 * It only exists on the server. Clients learn everything through ADS2RaceGameState / ADS2PlayerState.
 */
UCLASS()
class DS2_API ADS2RaceGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ADS2RaceGameMode();

	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void InitGameState() override;
	virtual FString InitNewPlayer(APlayerController* NewPlayerController, const FUniqueNetIdRepl& UniqueId, const FString& Options, const FString& Portal = TEXT("")) override;
	virtual UClass* GetDefaultPawnClassForController_Implementation(AController* InController) override;
	virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;
	virtual void HandleSeamlessTravelPlayer(AController*& C) override;
	virtual void PostSeamlessTravel() override;
	virtual void SetPlayerDefaults(APawn* PlayerPawn) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void Logout(AController* Exiting) override;

	/**
	 * Called by ADS2RacePlayerController::OnPossess on the server. If the possessed car is not the
	 * player's locked catalog vehicle (e.g. DriftMaster's 1-4 car-swap keys), it is replaced.
	 */
	void EnforceLockedVehicle(APlayerController* PC, APawn* PossessedPawn);

	/** True while DS2 race rules own this world. Used by Blueprints to block DriftMaster's swap/teleport RPCs. */
	UFUNCTION(BlueprintPure, Category = "DS2|Race", meta = (WorldContext = "WorldContextObject"))
	static bool AreDS2RaceRulesActive(const UObject* WorldContextObject);

	/** Pure progress maths, shared with automation tests. Higher = further along. */
	static int32 ComputeCompletedGates(int32 CurrentLap, int32 NextCheckpointIndex, int32 NumCheckpoints);

	UPROPERTY(EditDefaultsOnly, Category = "DS2|Race") float CountdownSeconds = 4.0f;
	UPROPERTY(EditDefaultsOnly, Category = "DS2|Race") float MaxWaitForPlayersSeconds = 30.0f;
	UPROPERTY(EditDefaultsOnly, Category = "DS2|Race") float FinishTimeoutSeconds = 45.0f;
	UPROPERTY(EditDefaultsOnly, Category = "DS2|Race") float ResultsSeconds = 15.0f;

	/** DriftMaster AI car used for solo opponents. Its own Blueprint logic (Is AI? + DriveAITrack) does the driving. */
	UPROPERTY(EditDefaultsOnly, Category = "DS2|AI") TSoftClassPtr<APawn> AIRacerClass;
	/** Opponents in a standalone race when the URL has no ?AI= option. Online races default to 0. */
	UPROPERTY(EditDefaultsOnly, Category = "DS2|AI", meta = (ClampMin = "0", ClampMax = "7")) int32 DefaultSoloAIOpponents = 3;
	/** Once every human has finished, how long AI still get to cross the line before they are DNF. */
	UPROPERTY(EditDefaultsOnly, Category = "DS2|AI") float AIFinishGraceSeconds = 30.0f;
	/** If only AI have finished, how long humans get before the race is closed. */
	UPROPERTY(EditDefaultsOnly, Category = "DS2|AI") float HumanFinishTimeoutAfterWinnerSeconds = 90.0f;

	/** Host-only (server-side, locally controlled): end the race early and take everyone back to the lobby.
	 *  Solo: back to the main menu. Returns false (and does nothing) for any other caller. */
	bool HostRequestReturnToLobby(APlayerController* Requester);
	/** Solo only (standalone): reload the track with the same car and options. */
	bool RequestSoloRestart(APlayerController* Requester);

	/** Event id used for single-player rewards and records on this track ("circuit_<TrackId>"). */
	static FName MakeCircuitEventId(FName TrackId);

	// ---- timed checkpoint event (Phase 2) ----
	EDS2RaceMode GetRaceMode() const { return RaceMode; }
	const FDS2CheckpointClock& GetTimedClock() const { return TimedClock; }
	/** Development only: put the local car just before gate GateIndex (verification of duplicate / skip rejection). */
	bool DebugTeleportToGate(int32 GateIndex);

protected:
	FName ResolveValidatedVehicleForController(AController* InController) const;

	void TryBeginCountdown();
	void StartRace();
	void UpdateRaceProgress();
	void UpdatePositions();
	void CheckForRaceEnd();
	void EndRace();
	void ReturnToLobby();
	void SetVehicleFrozen(APawn* Pawn, bool bFrozen);
	void SetAllVehiclesFrozen(bool bFrozen);
	float GetRaceTimeNow() const;

	// ---- route + AI ----
	/** Server, once: if the map has no hand-placed gates, build gates + grid from DriftMaster's AI track spline. */
	void EnsureRoute();
	void ParseSessionOptions(const FString& Options);
	void ClearUnmanagedDemoCars();
	/** DS1 maps: turn their BP_Checkpoint gates (CheckpointIndex 0..N) into DS2 gates. Returns true if a route was built. */
	bool BuildRouteFromDS1Gates();
	/** Touge maps (Gunma, Haruna): one-way sprint along the map's road centreline spline, read at runtime. */
	bool BuildSprintRouteFromRoadSpline();
	/** DS2 touge stage maps: hand-placed gates + an ADS2TougeStage actor = point-to-point stage on its AI spline. */
	void ConfigureHandPlacedStage();
	/** Dev check (non-shipping): every car's settle offset from its grid slot and the closest pair on the grid. */
	void LogGridSpawnCheck() const;
	/** Sprint routes: the gates' distances along RouteSpline (measured once, never re-projected: hairpins sit close). */
	TArray<float> RouteGateDistances;
	float SprintGridDistance = 0.0f;
	bool bSprintRoute = false;
	/** Two-column grid of NumSlots spots behind FrontLoc facing Yaw, snapped to the ground. */
	void BuildGridBehind(const FVector& FrontLoc, float Yaw, int32 NumSlots);
	void SpawnAIRacers();
	void LogRaceStatus();
	static bool SetBlueprintBool(UObject* Object, const TCHAR* AuthoredName, bool bValue);
	/** Sets a Blueprint number variable, either on the object or inside one of its Blueprint struct variables. Returns the old value. */
	static bool SetBlueprintNumber(UObject* Object, const TCHAR* AuthoredName, double Value, double& OutOld);

	UPROPERTY(Transient) TArray<TObjectPtr<AActor>> GridSpots;
	UPROPERTY(Transient) TArray<TObjectPtr<AAIController>> AIRacers;
	UPROPERTY(Transient) TObjectPtr<USplineComponent> RouteSpline;
	int32 NumAIRequested = 0;
	int32 HumansPlaced = 0;
	bool bRouteBuilt = false;
	bool bAISpawned = false;
	bool bAutopilotHumans = false;
	float FirstHumanFinishTime = -1.0f;
	float LastHumanFinishTime = -1.0f;
	float NextStatusLogTime = 0.0f;

	UPROPERTY(Transient) TArray<TObjectPtr<ADS2RaceCheckpoint>> Checkpoints;

	FName ActiveTrackId = NAME_None;

	// ---- single-player rewards ----
	/** New id every time the race map starts; the profile pays each id at most once. */
	FGuid RaceInstanceId;
	EDS2EventDifficulty EventDifficulty = EDS2EventDifficulty::Normal;
	bool bRewardReported = false;
	/** Standalone only: reports the local driver's result to UDS2PlayerProfileSubsystem::AwardRaceCredits. */
	void ReportSinglePlayerResult();
	int32 TotalLaps = 3;

	// ---- timed checkpoint event ----
	EDS2RaceMode RaceMode = EDS2RaceMode::Circuit;
	FDS2CheckpointClock TimedClock;
	/** Gates the timed car is inside this tick: a gate only counts on entry, never every frame it is inside. */
	TSet<int32> TimedGatesInside;
	float TimedWrongWayCmPerSecond = 139.0f;
	bool bTimedRunEnded = false;
	/** Server: decide Circuit vs TimedCheckpoint from ?Mode= after the track is known. */
	void ConfigureRaceMode(const FString& Options);
	/** Server, before the countdown: measure the live route and set the clock. */
	bool ConfigureTimedClock();
	void UpdateTimedProgress();
	void EndTimedRun();
	/** BP_Checkpoint (DA_DS2TimedEvents) at every gate: the player sees where to drive. Visual only. */
	void SpawnTimedGateVisuals();
	void RefreshTimedGateVisuals();
	void AnimateTimedGateVisuals(float DeltaSeconds);
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> TimedGateVisuals;
	TArray<FVector> TimedGateVisualBaseScale;
	// Where each ring stands (road point + rotation), so the breathing scale can grow from the road up
	// instead of around the mesh pivot (which made rings sink into / lift off the asphalt).
	TArray<FVector> TimedGateGround;
	TArray<FRotator> TimedGateRot;
	FBoxSphereBounds TimedGateMeshBounds;
	float TimedGateHeightOffset = 0.0f;
	/** Gates were placed by hand in the map: show each ring exactly where its actor is (no trace / snapping). */
	bool bHandPlacedGates = false;
	void PlaceTimedGateVisual(int32 Index, float ScaleMul);
	float TimedVisualClock = 0.0f;
	ADS2PlayerState* FindLocalHumanPlayerState() const;
	void MeasureRouteSegments(const APawn* FromPawn, float StraightLineScale, TArray<float>& OutSegmentsCm, float& OutApproachCm) const;

	float FirstPlayerArrivedTime = -1.0f;
	float FirstFinishTime = -1.0f;
	bool bReturnScheduled = false;
	TSet<TWeakObjectPtr<UPrimitiveComponent>> FrozenBodies;
};
