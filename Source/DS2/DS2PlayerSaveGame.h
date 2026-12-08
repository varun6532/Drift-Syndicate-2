#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "DS2PlayerSaveGame.generated.h"

/** Best results for one single-player event. */
USTRUCT(BlueprintType)
struct DS2_API FDS2EventRecord
{
	GENERATED_BODY()

	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "DS2|Profile") FName EventId = NAME_None;
	/** 0 = never completed. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "DS2|Profile") float BestTimeSeconds = 0.0f;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "DS2|Profile") float BestLapSeconds = 0.0f;
	/** 0 = never completed. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "DS2|Profile") int32 BestPosition = 0;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "DS2|Profile") int32 TimesCompleted = 0;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "DS2|Profile") int32 Wins = 0;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "DS2|Profile") int32 CreditsEarned = 0;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "DS2|Profile") FName BestTimeVehicleId = NAME_None;
};

/** One completed purchase, kept for support / debugging. */
USTRUCT(BlueprintType)
struct DS2_API FDS2PurchaseRecord
{
	GENERATED_BODY()

	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "DS2|Profile") FName VehicleId = NAME_None;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "DS2|Profile") int32 Price = 0;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "DS2|Profile") FDateTime PurchasedUtc;
};

/**
 * The persistent DS2 player profile (one slot, user index 0).
 *
 * Versioning: SaveVersion is written with every save. UDS2PlayerProfileSubsystem::MigrateProfile upgrades
 * older saves step by step and never discards fields it does not understand. Add new fields with defaults
 * and bump EDS2SaveVersion::Latest; do not rename or retype existing fields.
 */
UCLASS()
class DS2_API UDS2PlayerSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	enum EDS2SaveVersion : int32
	{
		Initial = 1,                  // Phase 1: credits, ownership, selection, events, name
		// add new versions above this line
		VersionPlusOne,
		Latest = VersionPlusOne - 1
	};

	UPROPERTY(SaveGame) int32 SaveVersion = 0;
	/** Random id created with the profile; lets later systems (cloud sync, support) identify it. */
	UPROPERTY(SaveGame) FGuid ProfileId;
	UPROPERTY(SaveGame) FDateTime CreatedUtc;
	UPROPERTY(SaveGame) FDateTime LastSavedUtc;

	/** Driver name chosen on first launch. Empty = not chosen yet (the menu asks once). */
	UPROPERTY(SaveGame) FString PlayerName;

	UPROPERTY(SaveGame) int32 Credits = 0;
	UPROPERTY(SaveGame) int32 LifetimeCreditsEarned = 0;
	UPROPERTY(SaveGame) int32 LifetimeCreditsSpent = 0;

	UPROPERTY(SaveGame) TArray<FName> OwnedVehicleIds;
	UPROPERTY(SaveGame) FName SelectedVehicleId = NAME_None;
	/** Set once, when the free starter car is granted. Never cleared. */
	UPROPERTY(SaveGame) bool bStarterVehicleGranted = false;
	UPROPERTY(SaveGame) FName StarterVehicleId = NAME_None;

	UPROPERTY(SaveGame) TArray<FName> CompletedEventIds;
	UPROPERTY(SaveGame) TArray<FDS2EventRecord> EventRecords;
	UPROPERTY(SaveGame) int32 TotalRacesCompleted = 0;

	/** Race runs that already paid out (most recent first, capped). Blocks duplicate rewards across restarts. */
	UPROPERTY(SaveGame) TArray<FGuid> RewardedRaceInstanceIds;
	UPROPERTY(SaveGame) TArray<FDS2PurchaseRecord> PurchaseHistory;
};
