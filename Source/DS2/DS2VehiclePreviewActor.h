#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DS2CatalogTypes.h"
#include "DS2VehiclePreviewActor.generated.h"

class UStaticMeshComponent;

/**
 * Lightweight, non-driveable, non-physics vehicle visual actor used in the Garage and Multiplayer Lobby.
 * Never replicates and never runs DriftMaster suspension or physics simulation.
 *
 * Can be placed in a level: set EditorPreviewVehicleId and the real catalog car is shown in the
 * editor viewport, so the showroom camera and lighting are composed against the actual car.
 */
UCLASS()
class DS2_API ADS2VehiclePreviewActor : public AActor
{
	GENERATED_BODY()

public:
	ADS2VehiclePreviewActor();

	virtual void Tick(float DeltaSeconds) override;
	virtual void OnConstruction(const FTransform& Transform) override;

	UFUNCTION(BlueprintCallable, Category = "DS2|Preview")
	void ApplyVehicleDefinition(const FDS2VehicleDefinition& VehicleDef);

	UFUNCTION(BlueprintCallable, Category = "DS2|Preview")
	void SetTurntableRotationEnabled(bool bEnable, float DegreesPerSecond = 14.0f);

	/** Stops the turntable and eases the car back to a fixed presentation rotation. */
	UFUNCTION(BlueprintCallable, Category = "DS2|Preview")
	void EaseToRotation(const FRotator& TargetRotation, float InterpSpeed = 2.5f);

	UFUNCTION(BlueprintPure, Category = "DS2|Preview")
	FName GetCurrentVehicleId() const { return CurrentVehicleId; }

	/** Catalog lookup usable in the editor (no GameInstance): DA_VehicleCatalog, else the code defaults. */
	static bool FindCatalogVehicleForEditor(FName VehicleId, FDS2VehicleDefinition& OutDef);

	/** Car shown while editing the level (and initially at runtime until the game picks one). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Preview")
	FName EditorPreviewVehicleId = NAME_None;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "DS2|Preview")
	TObjectPtr<USceneComponent> RootScene = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "DS2|Preview")
	TObjectPtr<UStaticMeshComponent> BodyMesh = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "DS2|Preview")
	TObjectPtr<UStaticMeshComponent> WheelFL = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "DS2|Preview")
	TObjectPtr<UStaticMeshComponent> WheelFR = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "DS2|Preview")
	TObjectPtr<UStaticMeshComponent> WheelRL = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "DS2|Preview")
	TObjectPtr<UStaticMeshComponent> WheelRR = nullptr;

	UPROPERTY(Transient)
	FName CurrentVehicleId = NAME_None;

	bool bTurntableEnabled = false;
	float TurntableSpeedDegPerSec = 14.0f;
	bool bEasing = false;
	FRotator EaseTarget = FRotator::ZeroRotator;
	float EaseSpeed = 2.5f;

	virtual void BeginPlay() override;
	/** Centres the car over this actor (by its four wheels) and stands the tyres on the surface below (turntable). */
	void SeatOnGround();

	static void ConfigurePreviewMeshComponent(UStaticMeshComponent* MeshComp);
	static void ApplyWheelSpec(UStaticMeshComponent* WheelComp, UStaticMesh* WheelStaticMesh, const FDS2WheelVisualSpec& Spec);
};
