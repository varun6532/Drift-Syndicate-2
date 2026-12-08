#pragma once

#include "CoreMinimal.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "DS2CatalogTypes.generated.h"

USTRUCT(BlueprintType)
struct DS2_API FDS2WheelVisualSpec
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Vehicle")
	FVector RelativeLocation = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Vehicle")
	FRotator RelativeRotation = FRotator::ZeroRotator;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Vehicle")
	FVector RelativeScale = FVector::OneVector;
};

USTRUCT(BlueprintType)
struct DS2_API FDS2VehicleDefinition
{
	GENERATED_BODY()

	/** Stable identifier used for network replication and server validation. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Vehicle")
	FName VehicleId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Vehicle")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Vehicle")
	FText CategoryLabel;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Vehicle")
	FText Description;

	/** Server-authoritative driveable DriftMaster Pawn Blueprint class. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Vehicle")
	TSoftClassPtr<APawn> DriveablePawnClass;

	/** Preview meshes used by the non-driveable Garage & Lobby showcase actors. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Vehicle|Preview")
	TSoftObjectPtr<UStaticMesh> BodyMesh;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Vehicle|Preview")
	TSoftObjectPtr<UStaticMesh> WheelMesh;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Vehicle|Preview")
	FDS2WheelVisualSpec WheelFL;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Vehicle|Preview")
	FDS2WheelVisualSpec WheelFR;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Vehicle|Preview")
	FDS2WheelVisualSpec WheelRL;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Vehicle|Preview")
	FDS2WheelVisualSpec WheelRR;

	/** Display stats mirrored from DriftMaster CarList defaults for UI clarity. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Vehicle|Stats")
	float MaxSpeedKMH = 240.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Vehicle|Stats")
	float Acceleration = 1140.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Vehicle|Stats")
	float SteeringPower = 155.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Vehicle|Stats")
	float Traction = 0.01f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Vehicle|Stats")
	int32 Gears = 5;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Vehicle|Stats")
	bool bHasTurbo = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Vehicle|Stats")
	bool bHasBackfire = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Vehicle|Stats")
	bool bGripMode = false;

	// ---- Economy (Phase 1). Prices live here, in the catalog data, never in UI or gameplay code. ----

	/** Price in Credits. Must be > 0 for a purchasable car; ignored for the starter car. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Vehicle|Economy", meta = (ClampMin = "0"))
	int32 PurchasePrice = 0;

	/** True if players can buy this car in the garage. False hides it from the garage (e.g. DriftMaster demo cars). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Vehicle|Economy")
	bool bPurchasable = false;

	/** The free car granted once, when a brand-new profile is created. Exactly one catalog entry should set this. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Vehicle|Economy")
	bool bStarterVehicle = false;

	/** Cars a player can ever own: the starter car plus every purchasable car. */
	bool IsOwnableInGarage() const { return bStarterVehicle || bPurchasable; }

	/** Single number used to order cars by performance (starter selection fallback, sanity tests). */
	float GetPerformanceIndex() const
	{
		return MaxSpeedKMH * 2.0f + Acceleration * 0.25f + SteeringPower;
	}

	bool IsValid() const
	{
		return !VehicleId.IsNone() && !DriveablePawnClass.IsNull() && !BodyMesh.IsNull();
	}
};

USTRUCT(BlueprintType)
struct DS2_API FDS2TrackDefinition
{
	GENERATED_BODY()

	/** Stable identifier used for replicated host track selection. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Track")
	FName TrackId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Track")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Track")
	FText Description;

	/** Valid project map asset reference (e.g. /Game/DS2_Work/Maps/Tracks/DS2_Track_DriftMasterCircuit). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Track")
	TSoftObjectPtr<UWorld> MapAsset;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Track")
	TSoftObjectPtr<UTexture2D> PreviewTexture;

	/** Full-screen art for the loading screen; falls back to PreviewTexture when unset. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Track")
	TSoftObjectPtr<UTexture2D> LoadingImage;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Track")
	int32 MaxRecommendedPlayers = 8;

	/** Laps for a race on this track (needs ADS2RaceCheckpoint gates placed in the map). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Track", meta = (ClampMin = "1", ClampMax = "99"))
	int32 DefaultLaps = 3;

	/** True when the map has a race route DS2 can use: hand-placed ADS2RaceCheckpoint gates, DS1 BP_Checkpoint gates,
	 *  or DriftMaster's BP_AI_TrackSpline. False = free drive only (no laps, positions or results). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Track")
	bool bHasRaceRoute = false;

	/** True only when the map has a DriftMaster AI track spline the AI cars can actually follow. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Track")
	bool bSupportsAIOpponents = false;

	/** Short factual line for the track card (route length, gates, origin). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Track")
	FText RouteInfo;

	/** "CIRCUIT  ·  AI OPPONENTS  ·  MULTIPLAYER" style summary derived from the flags above. */
	FText GetModesText() const
	{
		if (!bHasRaceRoute)
		{
			return NSLOCTEXT("DS2Catalog", "ModesFree", "FREE DRIVE  ·  MULTIPLAYER FREE ROAM");
		}
		return bSupportsAIOpponents
			? NSLOCTEXT("DS2Catalog", "ModesAI", "CIRCUIT  ·  VS AI  ·  MULTIPLAYER RACE")
			: NSLOCTEXT("DS2Catalog", "ModesTimed", "CIRCUIT VS CLOCK  ·  MULTIPLAYER RACE");
	}

	FString GetMapPackagePath() const
	{
		return MapAsset.ToSoftObjectPath().GetLongPackageName();
	}

	bool IsValid() const
	{
		return !TrackId.IsNone() && !GetMapPackagePath().IsEmpty();
	}
};
