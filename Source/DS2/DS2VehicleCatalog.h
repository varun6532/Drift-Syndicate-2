#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "DS2CatalogTypes.h"
#include "DS2VehicleCatalog.generated.h"

/**
 * Authoritative catalog mapping stable VehicleIds to DriftMaster vehicle classes and preview meshes.
 */
UCLASS(BlueprintType)
class DS2_API UDS2VehicleCatalog : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Vehicles")
	TArray<FDS2VehicleDefinition> Vehicles;

	UFUNCTION(BlueprintCallable, Category = "DS2|Vehicles")
	bool FindVehicleById(FName VehicleId, FDS2VehicleDefinition& OutVehicle) const;

	UFUNCTION(BlueprintPure, Category = "DS2|Vehicles")
	bool IsValidVehicleId(FName VehicleId) const;

	UFUNCTION(BlueprintPure, Category = "DS2|Vehicles")
	FName GetDefaultVehicleId() const;
};
