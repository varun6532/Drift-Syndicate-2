#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Blueprint/UserWidget.h"
#include "Engine/DeveloperSettings.h"
#include "DS2SpeedFX.generated.h"

class UCameraComponent;
class APostProcessVolume;

/** Maximum strength of each effect at full speed, for one user setting (Low or High). */
USTRUCT(BlueprintType)
struct FDS2SpeedFXLevel
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, Category = "DS2", meta = (ClampMin = "0", ClampMax = "1")) float MaxVignette = 0.3f;
	UPROPERTY(EditAnywhere, Category = "DS2", meta = (ClampMin = "0", ClampMax = "20", Units = "deg")) float MaxExtraFov = 8.0f;
	UPROPERTY(EditAnywhere, Category = "DS2", meta = (ClampMin = "0", ClampMax = "1")) float MaxMotionBlur = 0.0f;
	UPROPERTY(EditAnywhere, Category = "DS2", meta = (ClampMin = "0", ClampMax = "1")) float MaxStreakOpacity = 0.25f;
	UPROPERTY(EditAnywhere, Category = "DS2", meta = (ClampMin = "0", ClampMax = "64")) int32 StreakCount = 12;
};

/**
 * All speed-effect tunables in one place: Project Settings > Game > DS2 Speed Effects (saved to DefaultGame.ini).
 * Like a Blueprint "settings" Data Asset, but there is exactly one and it is always loaded.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "DS2 Speed Effects"))
class DS2_API UDS2SpeedFXSettings : public UDeveloperSettings
{
	GENERATED_BODY()
public:
	UDS2SpeedFXSettings();
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** Effects start at this speed and reach full strength at FullEffectSpeedKmh. */
	UPROPERTY(Config, EditAnywhere, Category = "Speed", meta = (Units = "km/h")) float StartSpeedKmh = 30.0f;
	UPROPERTY(Config, EditAnywhere, Category = "Speed", meta = (Units = "km/h")) float FullEffectSpeedKmh = 120.0f;
	/** How fast the effect follows speed changes (FInterpTo speed). Low = no sudden jumps when braking hard. */
	UPROPERTY(Config, EditAnywhere, Category = "Speed") float RiseInterpSpeed = 1.5f;
	UPROPERTY(Config, EditAnywhere, Category = "Speed") float FallInterpSpeed = 2.0f;
	/** Streak scroll speed (screen fractions per second) at full effect. */
	UPROPERTY(Config, EditAnywhere, Category = "Streaks") float StreakScrollSpeed = 1.6f;
	/** Streaks only appear outside this fraction of the screen's half-size (0.6 = outer 40% of each side). */
	UPROPERTY(Config, EditAnywhere, Category = "Streaks", meta = (ClampMin = "0.3", ClampMax = "0.95")) float StreakInnerRadius = 0.62f;

	/** Streak line thickness in pixels (at full effect). */
	UPROPERTY(Config, EditAnywhere, Category = "Streaks", meta = (ClampMin = "1", ClampMax = "8")) float StreakThickness = 3.0f;

	/** Drift pulse: while sliding, the vignette breathes (sine) on top of the speed vignette. */
	UPROPERTY(Config, EditAnywhere, Category = "Drift", meta = (Units = "deg")) float DriftStartSlipDeg = 12.0f;
	UPROPERTY(Config, EditAnywhere, Category = "Drift", meta = (Units = "deg")) float DriftFullSlipDeg = 35.0f;
	/** Extra vignette at the top of each pulse, at full drift (scaled by level: Low 60%, High 100%). */
	UPROPERTY(Config, EditAnywhere, Category = "Drift", meta = (ClampMin = "0", ClampMax = "1.5")) float DriftPulseVignette = 0.6f;
	UPROPERTY(Config, EditAnywhere, Category = "Drift", meta = (Units = "Hz")) float DriftPulseHz = 1.6f;
	UPROPERTY(Config, EditAnywhere, Category = "Drift") float DriftInterpSpeed = 4.0f;

	UPROPERTY(Config, EditAnywhere, Category = "Levels") FDS2SpeedFXLevel Low;
	UPROPERTY(Config, EditAnywhere, Category = "Levels") FDS2SpeedFXLevel High;
};

/**
 * Peripheral "air streaks": thin lines drawn at the left/right screen edges, flowing outwards (the way the
 * world streams past a forward-moving camera). Drawn directly in C++ (no textures or materials), so it is
 * cheap on mobile. Never draws in the centre of the screen or over the car.
 */
UCLASS()
class DS2_API UDS2SpeedStreaksWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	float Intensity = 0.0f;    // 0-1, already scaled by the user level
	int32 StreakCount = 12;
	float ScrollSpeed = 1.6f;
	float InnerRadius = 0.62f;
	float Thickness = 3.0f;
protected:
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
};

/**
 * Speed effects for the local player. Added to the race PlayerController on the owning client only, so it
 * never replicates and never touches possession. Like a Blueprint component with an Event Tick:
 *   speed -> one smoothed 0-1 value -> vignette + motion blur (own post-process volume), FOV (added on top of
 *   whatever DriftMaster's camera sets), streaks (screen widget).
 */
UCLASS(ClassGroup = DS2, meta = (BlueprintSpawnableComponent))
class DS2_API UDS2SpeedFXComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UDS2SpeedFXComponent();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** The smoothed 0-1 speed value every effect is driven from. */
	UFUNCTION(BlueprintPure, Category = "DS2|SpeedFX") float GetSpeed01() const { return Speed01; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	void ResetForNewPawn(APawn* Pawn);
	void RestoreCamera();

	UPROPERTY(Transient) TObjectPtr<APostProcessVolume> Volume;
	UPROPERTY(Transient) TObjectPtr<UDS2SpeedStreaksWidget> Streaks;
	TWeakObjectPtr<APawn> LastPawn;
	TWeakObjectPtr<UCameraComponent> Camera;
	float Speed01 = 0.0f;
	float Drift01 = 0.0f; // smoothed 0-1 drift amount (slip angle)
	float BaseFov = 90.0f;
	float LastAppliedFov = -1.0f;
	// Dev frame-time sampling (effects on vs off): average over 10 s windows, logged.
	double SampleStart = 0.0, FirstSampleStart = 0.0;
	double FrameAcc[3] = {}, GpuAcc[3] = {};
	int32 Frames[3] = {};
	int32 ShotsTaken = 0;
};
