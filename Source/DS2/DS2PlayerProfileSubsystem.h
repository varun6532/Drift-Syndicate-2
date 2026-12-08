#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "DS2CatalogTypes.h"
#include "DS2EconomyTypes.h"
#include "DS2PlayerSaveGame.h"
#include "DS2PlayerProfileSubsystem.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnDS2CreditsChanged, int32, NewCredits, int32, Delta);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDS2VehicleOwnershipChanged, FName, VehicleId);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDS2ProfileSelectedVehicleChanged, FName, VehicleId);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDS2PlayerNameChanged, const FString&, PlayerName);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnDS2ProfileLoaded);

/**
 * The one owner of persistent player progression: Credits, owned cars, selected car, event records, driver name.
 *
 * - Loads the profile when the game starts. A new profile (exactly one free starter car + StartingCredits) is
 *   created only when no save exists. A save that exists but cannot be read is backed up first, never overwritten.
 * - Every change that matters is saved immediately (purchase, reward, selection, name). Nothing waits for quit.
 * - Widgets read from here and ask here; they never change Credits themselves.
 *
 * Security: this is a LOCAL save on the player's device (Saved/SaveGames on Windows, app-internal storage on
 * Android). It is not tamper-proof; see Docs/DS2_ECONOMY.md for what the multiplayer host can and cannot verify.
 */
UCLASS()
class DS2_API UDS2PlayerProfileSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static const TCHAR* DefaultSlotName;
	/** Slot every GameInstance uses while automation tests run. */
	static const TCHAR* AutomationSlotName;
	static constexpr int32 UserIndex = 0;
	static constexpr int32 MaxRememberedRaceInstances = 64;
	static constexpr int32 MinNameLength = 3;
	static constexpr int32 MaxNameLength = 16;

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	// ---- Load / save ----
	/** Loads the slot, or creates the first profile if no save exists. Returns true when a profile is ready. */
	UFUNCTION(BlueprintCallable, Category = "DS2|Profile") bool LoadPlayerProfile();
	/** Writes the profile to disk now. Returns false if the platform save failed. */
	UFUNCTION(BlueprintCallable, Category = "DS2|Profile") bool SavePlayerProfile();
	UFUNCTION(BlueprintPure, Category = "DS2|Profile") bool IsProfileReady() const { return Profile != nullptr; }
	/** True only during the session in which this profile was first created. */
	UFUNCTION(BlueprintPure, Category = "DS2|Profile") bool WasCreatedThisSession() const { return bCreatedThisSession; }
	UFUNCTION(BlueprintPure, Category = "DS2|Profile") FString GetSaveSlotName() const { return SlotName; }

	// ---- Credits ----
	UFUNCTION(BlueprintPure, Category = "DS2|Economy") int32 GetCredits() const;
	UFUNCTION(BlueprintPure, Category = "DS2|Economy") bool CanAffordVehicle(FName VehicleId) const;
	/** Catalog price, or -1 if the car is unknown / not for sale. */
	UFUNCTION(BlueprintPure, Category = "DS2|Economy") int32 GetVehiclePrice(FName VehicleId) const;

	// ---- Ownership ----
	UFUNCTION(BlueprintPure, Category = "DS2|Economy") bool IsVehicleOwned(FName VehicleId) const;
	UFUNCTION(BlueprintPure, Category = "DS2|Economy") TArray<FName> GetOwnedVehicleIds() const;
	/** Validates, deducts the price and grants the car as one transaction, then saves. Rolls back if the save fails. */
	UFUNCTION(BlueprintCallable, Category = "DS2|Economy") EDS2PurchaseResult PurchaseVehicle(FName VehicleId);
	/** Selected car must be owned. Saves. */
	UFUNCTION(BlueprintCallable, Category = "DS2|Economy") EDS2SelectResult SelectOwnedVehicle(FName VehicleId);
	UFUNCTION(BlueprintPure, Category = "DS2|Economy") FName GetSelectedVehicleId() const;

	// ---- Rewards (single-player only) ----
	/** Event-based reward API used by the race game mode (and Phase 2 timed events). Each RaceInstanceId pays once. */
	UFUNCTION(BlueprintCallable, Category = "DS2|Economy") EDS2RewardResult AwardRaceCredits(const FDS2RaceRewardRequest& Request, FDS2RaceRewardBreakdown& OutBreakdown);
	/** Result of the most recent AwardRaceCredits call this session (results screen). */
	UFUNCTION(BlueprintPure, Category = "DS2|Economy") FDS2RaceRewardBreakdown GetLastRaceReward() const { return LastReward; }
	UFUNCTION(BlueprintPure, Category = "DS2|Profile") bool HasCompletedEvent(FName EventId) const;
	UFUNCTION(BlueprintCallable, Category = "DS2|Profile") bool GetEventRecord(FName EventId, FDS2EventRecord& OutRecord) const;

	// ---- Driver name ----
	UFUNCTION(BlueprintPure, Category = "DS2|Profile") bool HasPlayerName() const;
	UFUNCTION(BlueprintPure, Category = "DS2|Profile") FString GetPlayerName() const;
	UFUNCTION(BlueprintCallable, Category = "DS2|Profile") EDS2NameResult SetPlayerName(const FString& NewName);
	static EDS2NameResult ValidatePlayerName(const FString& Name, FString& OutSanitized);
	static FText DescribeNameResult(EDS2NameResult Result);
	static FText DescribePurchaseResult(EDS2PurchaseResult Result);

	// ---- Events ----
	UPROPERTY(BlueprintAssignable, Category = "DS2|Economy") FOnDS2CreditsChanged OnCreditsChanged;
	UPROPERTY(BlueprintAssignable, Category = "DS2|Economy") FOnDS2VehicleOwnershipChanged OnVehicleOwnershipChanged;
	UPROPERTY(BlueprintAssignable, Category = "DS2|Economy") FOnDS2ProfileSelectedVehicleChanged OnSelectedVehicleChanged;
	UPROPERTY(BlueprintAssignable, Category = "DS2|Profile") FOnDS2PlayerNameChanged OnPlayerNameChanged;
	UPROPERTY(BlueprintAssignable, Category = "DS2|Profile") FOnDS2ProfileLoaded OnProfileLoaded;

	// ---- Tests ----
	/** Runs the profile against an explicit catalog and slot, with no GameInstance (automation tests). */
	void InitializeForTesting(const TArray<FDS2VehicleDefinition>& InVehicles, const FString& InSlotName);
	/** Every GameInstance created while this is set uses this slot instead of the player's (automation tests). */
	static void SetSlotOverrideForTests(const FString& InSlotName) { SlotOverrideForTests = InSlotName; }
	static FString GetSlotOverrideForTests() { return SlotOverrideForTests; }
	const UDS2PlayerSaveGame* GetProfileForTesting() const { return Profile; }

private:
	UPROPERTY(Transient) TObjectPtr<UDS2PlayerSaveGame> Profile = nullptr;

	FString SlotName;
	bool bCreatedThisSession = false;
	bool bTransactionInProgress = false;
	bool bHasTestCatalog = false;
	TArray<FDS2VehicleDefinition> TestVehicles;
	FDS2RaceRewardBreakdown LastReward;
	static FString SlotOverrideForTests;

	bool FindVehicle(FName VehicleId, FDS2VehicleDefinition& OutDef) const;
	TArray<FDS2VehicleDefinition> GetCatalogVehicles() const;
	FName GetStarterVehicleId() const;

	UDS2PlayerSaveGame* CreateNewProfile();
	/** Upgrades older saves and repairs impossible states (negative credits, selected car not owned). */
	void MigrateProfile(UDS2PlayerSaveGame& Save) const;
	void BackupUnreadableSave() const;
	/** Reads + verifies one slot (DS2 envelope: payload, magic, size, CRC32). Never deserializes unverified bytes. */
	UDS2PlayerSaveGame* ReadVerifiedSlot(const FString& InSlot, bool& bOutFileExisted) const;
	bool WriteVerifiedSlot(const FString& InSlot, const TArray<uint8>& Payload) const;
	FString GetBackupSlotName() const { return SlotName + TEXT("_backup"); }
	void ClampCredits(UDS2PlayerSaveGame& Save) const;
	int32 GetMaxCredits() const;
};
