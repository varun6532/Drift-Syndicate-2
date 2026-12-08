#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "DS2CatalogTypes.h"
#include "DS2CatalogSubsystem.generated.h"

class UDS2VehicleCatalog;
class UDS2TrackCatalog;

/**
 * Authoritative runtime lookup and validation for DS2 vehicles and racing tracks.
 */
UCLASS(Config = Game)
class DS2_API UDS2CatalogSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	UFUNCTION(BlueprintCallable, Category = "DS2|Catalog")
	TArray<FDS2VehicleDefinition> GetAllVehicles() const;

	UFUNCTION(BlueprintCallable, Category = "DS2|Catalog")
	bool FindVehicleById(FName VehicleId, FDS2VehicleDefinition& OutVehicle) const;

	UFUNCTION(BlueprintPure, Category = "DS2|Catalog")
	bool IsValidVehicleId(FName VehicleId) const;

	UFUNCTION(BlueprintPure, Category = "DS2|Catalog")
	FName GetDefaultVehicleId() const;

	UFUNCTION(BlueprintCallable, Category = "DS2|Catalog")
	FName NormalizeVehicleIdString(const FString& RawVehicleId) const;

	/** The free car for a brand-new profile: the entry flagged bStarterVehicle, else the lowest-performance ownable car. */
	UFUNCTION(BlueprintPure, Category = "DS2|Catalog|Economy")
	FName GetStarterVehicleId() const;

	/** Cars shown in the garage: the starter car and every purchasable car, in catalog (price ladder) order. */
	UFUNCTION(BlueprintCallable, Category = "DS2|Catalog|Economy")
	TArray<FDS2VehicleDefinition> GetGarageVehicles() const;

	/** True if a player may own / drive this car online (starter or purchasable). Host-side validation uses this. */
	UFUNCTION(BlueprintPure, Category = "DS2|Catalog|Economy")
	bool IsOwnableVehicleId(FName VehicleId) const;

	/** Shared starter-selection rule, also used by tests on synthetic catalogs. */
	static FName ChooseStarterVehicle(const TArray<FDS2VehicleDefinition>& Vehicles);

	/** Server-only authoritative Pawn class resolution from a validated VehicleId. */
	UClass* ResolveDriveableVehicleClass(FName VehicleId) const;

	UFUNCTION(BlueprintCallable, Category = "DS2|Catalog")
	TArray<FDS2TrackDefinition> GetAllTracks() const;

	UFUNCTION(BlueprintCallable, Category = "DS2|Catalog")
	bool FindTrackById(FName TrackId, FDS2TrackDefinition& OutTrack) const;

	UFUNCTION(BlueprintPure, Category = "DS2|Catalog")
	bool IsValidTrackId(FName TrackId) const;

	UFUNCTION(BlueprintPure, Category = "DS2|Catalog")
	bool DoesTrackMapExist(FName TrackId) const;

	UFUNCTION(BlueprintPure, Category = "DS2|Catalog")
	FName GetDefaultTrackId() const;

	UFUNCTION(BlueprintCallable, Category = "DS2|Catalog")
	FName NormalizeTrackIdString(const FString& RawTrackId) const;

	static void PopulateDefaultVehicles(TArray<FDS2VehicleDefinition>& OutVehicles);
	static void PopulateDefaultTracks(TArray<FDS2TrackDefinition>& OutTracks);

private:
	UPROPERTY(Transient)
	TObjectPtr<UDS2VehicleCatalog> LoadedVehicleCatalog = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UDS2TrackCatalog> LoadedTrackCatalog = nullptr;

	UPROPERTY(Transient)
	TArray<FDS2VehicleDefinition> EffectiveVehicles;

	UPROPERTY(Transient)
	TArray<FDS2TrackDefinition> EffectiveTracks;

	void ReloadCatalogs();
};
