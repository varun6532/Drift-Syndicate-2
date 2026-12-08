#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DS2DriftScoreComponent.generated.h"

class ADS2PlayerState;

/**
 * Server-side drift scorer. The race GameMode attaches one to each spawned DriftMaster car.
 *
 * It reads only real physics state of the car's root body (the DriftMaster MainBody):
 *   - slip angle = angle between where the car points and where it is actually moving
 *   - speed
 * It never writes to the car, so DriftMaster physics/networking are untouched.
 * Results go into ADS2PlayerState (replicated), which the HUD displays.
 *
 * Rules:
 *  - Drifting = speed >= MinSpeedKmh AND MinSlipDeg <= slip <= MaxSlipDeg.
 *  - Pending points grow with slip angle * speed while drifting.
 *  - Drift ends after EndGraceSeconds without drifting -> points * multiplier are BANKED.
 *  - Starting a new drift within ChainWindowSeconds of banking raises combo + multiplier.
 *  - Losing more than CrashSpeedLossRatio of speed within 0.25 s, or slip beyond MaxSlipDeg (spin),
 *    while drifting -> COMBO LOST: pending points discarded, multiplier reset.
 */
UCLASS(ClassGroup = (DS2), meta = (BlueprintSpawnableComponent))
class DS2_API UDS2DriftScoreComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDS2DriftScoreComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UPROPERTY(EditAnywhere, Category = "DS2|Drift") float MinSpeedKmh = 35.0f;
	UPROPERTY(EditAnywhere, Category = "DS2|Drift") float MinSlipDeg = 12.0f;
	UPROPERTY(EditAnywhere, Category = "DS2|Drift") float MaxSlipDeg = 105.0f;
	UPROPERTY(EditAnywhere, Category = "DS2|Drift") float PointsPerDegKmhSecond = 0.06f;
	UPROPERTY(EditAnywhere, Category = "DS2|Drift") float EndGraceSeconds = 0.6f;
	UPROPERTY(EditAnywhere, Category = "DS2|Drift") float ChainWindowSeconds = 2.0f;
	UPROPERTY(EditAnywhere, Category = "DS2|Drift") float MultiplierStep = 0.5f;
	UPROPERTY(EditAnywhere, Category = "DS2|Drift") float MaxMultiplier = 5.0f;
	UPROPERTY(EditAnywhere, Category = "DS2|Drift") float CrashSpeedLossRatio = 0.45f;

	/** Pure maths, exposed for automation tests: slip angle in degrees (0 = straight). */
	static float ComputeSlipAngleDeg(const FVector& Forward, const FVector& Velocity);

private:
	bool bInDrift = false;
	float PendingPoints = 0.0f;
	float Multiplier = 1.0f;
	int32 Combo = 0;
	float TimeSinceDriftCondition = 0.0f;
	float TimeSinceBank = 1000.0f;
	float SpeedHistory[3] = { 0.f, 0.f, 0.f }; // samples ~every 0.125 s
	float SampleAccumulator = 0.0f;

	ADS2PlayerState* GetOwnerPlayerState() const;
	bool IsScoringAllowed() const;
	void Bank(ADS2PlayerState* PS);
	void LoseCombo(ADS2PlayerState* PS);
};
