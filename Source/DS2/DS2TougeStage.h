#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DS2TougeStage.generated.h"

class USplineComponent;

/**
 * Placed once in a DS2 touge stage map (e.g. /Game/DS2/Tracks/JapaneseTouge/DS2_Gunma).
 *
 * It holds the stage's route data: where the stage starts and ends on the map's road centreline spline.
 * From that it writes the trimmed, correctly-directed route into the level's DriftMaster AI spline
 * (BP_AI_TrackSpline), so DriftMaster's own AI driving logic is untouched: only its route data changes.
 *
 * Why C++: writing spline points through the generic property system can leave the spline's position,
 * rotation and scale arrays briefly different sizes, which trips an engine assertion. SetSplinePoints()
 * updates all of them together.
 *
 * The race GameMode also reads this actor: a map that has one (plus hand-placed DS2RaceCheckpoint gates)
 * is raced point to point, with gate 0 as the finish line.
 */
UCLASS()
class DS2_API ADS2TougeStage : public AActor
{
	GENERATED_BODY()

public:
	ADS2TougeStage();

	/** The map's road centreline (JapaneseDriftRoads: SM_RoadSpline_0). Read only, never modified. */
	UPROPERTY(EditInstanceOnly, Category = "DS2|Stage")
	TObjectPtr<AActor> RoadSplineActor;

	/** The DriftMaster AI route actor in this map (a BP_AI_TrackSpline instance). Its points are rewritten. */
	UPROPERTY(EditInstanceOnly, Category = "DS2|Stage")
	TObjectPtr<AActor> AIRouteActor;

	/** Stage start / finish as distances along the road spline. Finish < Start means the stage runs backwards. */
	UPROPERTY(EditInstanceOnly, Category = "DS2|Stage", meta = (Units = "m")) float StartDistanceM = 0.0f;
	UPROPERTY(EditInstanceOnly, Category = "DS2|Stage", meta = (Units = "m")) float FinishDistanceM = 0.0f;

	/** AI line extends this far behind the start (covers the grid) and past the finish (room to brake). */
	UPROPERTY(EditInstanceOnly, Category = "DS2|Stage", meta = (Units = "m")) float AILeadInM = 90.0f;
	UPROPERTY(EditInstanceOnly, Category = "DS2|Stage", meta = (Units = "m")) float AIRunOutM = 70.0f;

	/** Spacing of the AI spline points copied from the road. */
	UPROPERTY(EditInstanceOnly, Category = "DS2|Stage", meta = (Units = "m", ClampMin = "2")) float AIPointSpacingM = 10.0f;

	/**
	 * Top speed for CPU cars on this stage (DriftMaster car variable "Max Speed In KM/H", also in its Car Specs), applied when they spawn.
	 * DriftMaster's AI has no corner-speed data on its spline, so on tight touge hairpins an uncapped CPU car
	 * arrives too fast and leaves the road. Note: this limits engine drive, not gravity, so cars can still exceed
	 * it downhill. 0 = keep the car's own value (BP_AI_DriftDemo: 90). Player cars are never changed.
	 */
	UPROPERTY(EditInstanceOnly, Category = "DS2|Stage|AI", meta = (Units = "km/h", ClampMin = "0")) float CPUMaxSpeedKmh = 0.0f;

	/**
	 * Verification only: in Play-In-Editor, spawn this many CPU cars (0-7) so every grid slot is filled.
	 * PIE cannot pass ?AI=N on a URL. Ignored outside PIE and in Shipping builds.
	 */
	UPROPERTY(EditInstanceOnly, Category = "DS2|Verification", meta = (ClampMin = "0", ClampMax = "7")) int32 PIETestAIOpponents = 0;

	/** Start of the stage: the PlayerStart you placed (pole position, Grid1). */
	UPROPERTY(EditInstanceOnly, Category = "DS2|Stage|Markers") TObjectPtr<AActor> StartMarker;
	/** End of the stage: e.g. a BP_endRace actor. The finish gate (checkpoint 0) is put on the road here. */
	UPROPERTY(EditInstanceOnly, Category = "DS2|Stage|Markers") TObjectPtr<AActor> FinishMarker;
	/** Distance between generated checkpoints along the road. */
	UPROPERTY(EditInstanceOnly, Category = "DS2|Stage|Markers", meta = (Units = "m", ClampMin = "80")) float GateSpacingM = 300.0f;

	/**
	 * One click: reads StartMarker / FinishMarker, sets Start/Finish distances, deletes this map's DS2 checkpoints
	 * and places new ones ONLY between start and finish (finish = checkpoint 0), tags the start PlayerStart Grid1
	 * and adds Grid2-8 behind it on the road, then rebuilds the route. Move any gate by hand afterwards.
	 */
	UFUNCTION(CallInEditor, Category = "DS2|Stage|Markers")
	void BuildStageFromMarkers();

	/** Tick to run BuildStageFromMarkers (same as the button; for scripted/automated setup). Resets itself. */
	UPROPERTY(EditInstanceOnly, Category = "DS2|Stage|Markers") bool bBuildFromMarkersNow = false;

	/** Keep scenery within this distance of the stage route; Trim Far Content removes the rest. */
	UPROPERTY(EditInstanceOnly, Category = "DS2|Stage|Optimize", meta = (Units = "m", ClampMin = "100")) float KeepRadiusM = 400.0f;
	/**
	 * Map optimisation for this copy: deletes actors (meshes, props, rails, decals...) and removes foliage /
	 * instanced-mesh instances farther than KeepRadiusM from the stage route. Keeps landscape, sky, lights, fog,
	 * post process, weather, volumes and race actors. Undo works; save the map to keep the result.
	 */
	UFUNCTION(CallInEditor, Category = "DS2|Stage|Optimize")
	void TrimFarContent();
	/** Tick to run TrimFarContent. Resets itself. */
	UPROPERTY(EditInstanceOnly, Category = "DS2|Stage|Optimize") bool bTrimFarContentNow = false;

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& E) override;
#endif

	/** Rewrites the AI route from the road spline (also runs whenever a property above changes in the editor). */
	UFUNCTION(CallInEditor, Category = "DS2|Stage")
	void RebuildAIRoute();

	USplineComponent* GetAIRouteSpline() const;

	/** Stage length along the road, in cm. */
	float GetStageLengthCm() const { return FMath::Abs(FinishDistanceM - StartDistanceM) * 100.0f; }

	/** Finds the stage actor in a world, if the map has one. */
	static ADS2TougeStage* Find(const UWorld* World);

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

	/** Number of points written by the last rebuild (shown in the Details panel as a quick check). */
	UPROPERTY(VisibleInstanceOnly, Category = "DS2|Stage") int32 LastAIPointCount = 0;
	UPROPERTY(VisibleInstanceOnly, Category = "DS2|Stage", meta = (Units = "m")) float LastAIRouteLengthM = 0.0f;
};
