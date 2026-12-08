#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "DS2CatalogTypes.h"
#include "DS2TrackCatalog.generated.h"

/**
 * Server-authoritative catalog of selectable DS2 racing maps.
 */
UCLASS(BlueprintType)
class DS2_API UDS2TrackCatalog : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Tracks")
	TArray<FDS2TrackDefinition> Tracks;

	UFUNCTION(BlueprintCallable, Category = "DS2|Tracks")
	bool FindTrackById(FName TrackId, FDS2TrackDefinition& OutTrack) const;

	UFUNCTION(BlueprintPure, Category = "DS2|Tracks")
	bool IsValidTrackId(FName TrackId) const;

	UFUNCTION(BlueprintPure, Category = "DS2|Tracks")
	FName GetDefaultTrackId() const;
};
