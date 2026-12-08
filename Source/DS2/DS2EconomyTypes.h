#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "DS2EconomyTypes.generated.h"

/**
 * DS2 economy (Phase 1): Credits, vehicle purchases and single-player race rewards.
 *
 * Rules:
 *  - Credits only change inside UDS2PlayerProfileSubsystem (purchases and validated race rewards).
 *  - Vehicle prices live in the vehicle catalog (FDS2VehicleDefinition::PurchasePrice).
 *  - Reward amounts live in UDS2EconomySettings (Project Settings > Game > DS2 Economy, saved to DefaultGame.ini).
 */

UENUM(BlueprintType)
enum class EDS2PurchaseResult : uint8
{
	Success,
	UnknownVehicle,       // not in the catalog
	NotPurchasable,       // in the catalog but not for sale (demo cars, the free starter car)
	AlreadyOwned,
	InvalidPrice,         // purchasable but price <= 0: catalog data error, refused
	InsufficientCredits,
	ProfileNotReady,
	TransactionInProgress,
	SaveFailed            // nothing changed: the transaction was rolled back
};

UENUM(BlueprintType)
enum class EDS2RewardResult : uint8
{
	Awarded,
	NotSinglePlayer,
	NotCompleted,         // DNF, quit, or a free-drive map
	InvalidEvent,
	InvalidRaceInstance,
	AlreadyRewarded,      // same race instance reported twice (duplicate callbacks, result screen rebuilt)
	ProfileNotReady,
	SaveFailed
};

UENUM(BlueprintType)
enum class EDS2EventDifficulty : uint8
{
	Easy,
	Normal,
	Hard,
	Expert
};

UENUM(BlueprintType)
enum class EDS2SelectResult : uint8
{
	Success,
	UnknownVehicle,
	NotOwned,
	ProfileNotReady,
	SaveFailed
};

UENUM(BlueprintType)
enum class EDS2NameResult : uint8
{
	Success,
	TooShort,
	TooLong,
	InvalidCharacters,
	ProfileNotReady,
	SaveFailed
};

/**
 * What a finished single-player event reports to UDS2PlayerProfileSubsystem::AwardRaceCredits.
 * Phase 2 (timed checkpoint races) fills this in exactly like the circuit race does today.
 */
USTRUCT(BlueprintType)
struct DS2_API FDS2RaceRewardRequest
{
	GENERATED_BODY()

	/** Stable event id, e.g. "circuit_main_circuit" or a Phase 2 time-trial id. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Economy") FName EventId = NAME_None;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Economy") EDS2EventDifficulty Difficulty = EDS2EventDifficulty::Normal;
	/** One id per race run (generated when the race map starts). The profile rewards each id at most once. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Economy") FGuid RaceInstanceId;
	/** 1 = winner. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Economy") int32 FinishPosition = 0;
	/** Racers on the grid including the player (1 = racing the clock alone). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Economy") int32 NumRacers = 1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Economy") float FinishTimeSeconds = 0.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Economy") float BestLapSeconds = 0.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Economy") FName VehicleId = NAME_None;
	/** The player crossed the finish line (not DNF, not quit). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Economy") bool bCompleted = false;
	/** Standalone, offline event. Online races never pay Credits in Phase 1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Economy") bool bSinglePlayer = false;
};

/** Credits paid per finishing position for one difficulty. */
USTRUCT(BlueprintType)
struct DS2_API FDS2DifficultyRewardTable
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Economy") EDS2EventDifficulty Difficulty = EDS2EventDifficulty::Normal;
	/** Index 0 = 1st place, 1 = 2nd ... Positions past the end get FinishReward. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Economy") TArray<int32> PositionRewards;
	/** Any other finishing position. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Economy", meta = (ClampMin = "0")) int32 FinishReward = 0;
	/** Paid for a completed run with no opponents (racing the clock). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Economy", meta = (ClampMin = "0")) int32 SoloClockReward = 0;
	/** Extra Credits the first time this event is completed on this profile. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Economy", meta = (ClampMin = "0")) int32 FirstCompletionBonus = 0;
};

/** Per-event scaling, so a long or hard event can pay more than the default table. */
USTRUCT(BlueprintType)
struct DS2_API FDS2EventRewardOverride
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Economy") FName EventId = NAME_None;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Economy", meta = (ClampMin = "0.0")) float RewardMultiplier = 1.0f;
};

/** Breakdown of one race reward (shown on the results screen). */
USTRUCT(BlueprintType)
struct DS2_API FDS2RaceRewardBreakdown
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "DS2|Economy") FName EventId = NAME_None;
	UPROPERTY(BlueprintReadOnly, Category = "DS2|Economy") int32 PositionCredits = 0;
	UPROPERTY(BlueprintReadOnly, Category = "DS2|Economy") int32 FirstCompletionBonus = 0;
	UPROPERTY(BlueprintReadOnly, Category = "DS2|Economy") int32 TotalCredits = 0;
	UPROPERTY(BlueprintReadOnly, Category = "DS2|Economy") bool bNewBestTime = false;
	UPROPERTY(BlueprintReadOnly, Category = "DS2|Economy") EDS2RewardResult Result = EDS2RewardResult::NotCompleted;
};

/**
 * Economy tuning, edited in Project Settings > Game > DS2 Economy and stored in Config/DefaultGame.ini.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "DS2 Economy"))
class DS2_API UDS2EconomySettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UDS2EconomySettings();

	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** Credits a brand-new profile starts with (granted once, with the starter car). */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Profile", meta = (ClampMin = "0"))
	int32 StartingCredits = 3000;

	/** Hard cap so a corrupted or edited save cannot overflow the balance. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Profile", meta = (ClampMin = "0"))
	int32 MaxCredits = 999999999;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Rewards")
	TArray<FDS2DifficultyRewardTable> DifficultyRewards;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Rewards")
	TArray<FDS2EventRewardOverride> EventOverrides;

	/** Pure reward maths (no profile state), shared with the automation tests. */
	static FDS2RaceRewardBreakdown ComputeReward(const UDS2EconomySettings& Settings, const FDS2RaceRewardRequest& Request, bool bFirstCompletion);

	const FDS2DifficultyRewardTable* FindTable(EDS2EventDifficulty Difficulty) const;
	float GetEventMultiplier(FName EventId) const;
};
