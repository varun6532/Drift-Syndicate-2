#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DS2GarageShowroom.generated.h"

class ADS2VehiclePreviewActor;
class UPointLightComponent;

/**
 * Local-only showroom manager placed in the Main Menu / Garage level.
 * Shows a single non-driveable preview car: a still hero pose on the Home shot,
 * a slow turntable on the Garage shot.
 *
 * Preferred setup: place an ADS2VehiclePreviewActor in the level, frame it with the cameras,
 * and assign it to PlacedPreview. Its placed rotation becomes the hero pose.
 */
UCLASS()
class DS2_API ADS2GarageShowroom : public AActor
{
	GENERATED_BODY()

public:
	ADS2GarageShowroom();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UFUNCTION(BlueprintCallable, Category = "DS2|Garage")
	void PreviewVehicleById(FName VehicleId);

	UFUNCTION(BlueprintCallable, Category = "DS2|Garage")
	void SetShowroomVisible(bool bVisible);

	/** true = turntable (Garage), false = ease back to the hero pose (Home). */
	UFUNCTION(BlueprintCallable, Category = "DS2|Garage")
	void SetTurntableMode(bool bTurntable);

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "DS2|Garage")
	TObjectPtr<USceneComponent> RootScene = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "DS2|Garage")
	TObjectPtr<USceneComponent> VehicleAnchor = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "DS2|Garage")
	TObjectPtr<UPointLightComponent> ShowroomKeyLight = nullptr;

	/** Preview car placed in the level. If empty, one is spawned at VehicleAnchor. */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "DS2|Garage")
	TObjectPtr<ADS2VehiclePreviewActor> PlacedPreview = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Garage")
	float TurntableDegreesPerSecond = 9.0f;

	UPROPERTY(Transient)
	TObjectPtr<ADS2VehiclePreviewActor> PreviewActor = nullptr;

	FRotator HeroRotation = FRotator::ZeroRotator;
	bool bSpawnedPreview = false;

	void EnsurePreviewActor();
};
