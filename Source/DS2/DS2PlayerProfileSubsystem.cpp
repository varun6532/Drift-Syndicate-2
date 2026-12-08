#include "DS2PlayerProfileSubsystem.h"

#include "DS2CatalogSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Crc.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

DEFINE_LOG_CATEGORY_STATIC(LogDS2Profile, Log, All);

#define LOCTEXT_NAMESPACE "DS2Profile"

const TCHAR* UDS2PlayerProfileSubsystem::DefaultSlotName = TEXT("DS2_PlayerProfile");
const TCHAR* UDS2PlayerProfileSubsystem::AutomationSlotName = TEXT("DS2_PlayerProfile_AutomationTest");
FString UDS2PlayerProfileSubsystem::SlotOverrideForTests;

// =====================================================================================
// Lifecycle
// =====================================================================================

void UDS2PlayerProfileSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Collection.InitializeDependency<UDS2CatalogSubsystem>();
	SlotName = !SlotOverrideForTests.IsEmpty() ? SlotOverrideForTests
		: GIsAutomationTesting ? FString(AutomationSlotName)   // tests never read or write the player's real profile
		: FString(DefaultSlotName);
#if !UE_BUILD_SHIPPING
	// Development-only: -DS2ProfileSlot=<name> runs the game against a separate save slot (restart tests).
	FString CmdSlot;
	if (SlotOverrideForTests.IsEmpty() && FParse::Value(FCommandLine::Get(), TEXT("DS2ProfileSlot="), CmdSlot) && !CmdSlot.IsEmpty())
	{
		SlotName = CmdSlot;
		UE_LOG(LogDS2Profile, Warning, TEXT("Using development profile slot '%s' (-DS2ProfileSlot)."), *SlotName);
	}
#endif
	if (GIsAutomationTesting && SlotOverrideForTests.IsEmpty())
	{
		// Each test GameInstance starts from a brand-new test profile (never the player's slot).
		UGameplayStatics::DeleteGameInSlot(SlotName, UserIndex);
		UGameplayStatics::DeleteGameInSlot(GetBackupSlotName(), UserIndex);
	}
	LoadPlayerProfile();
}

void UDS2PlayerProfileSubsystem::Deinitialize()
{
	// Everything is already saved at the moment it changes; this is only a last safety net.
	if (Profile && !bHasTestCatalog)
	{
		SavePlayerProfile();
	}
	Super::Deinitialize();
}

void UDS2PlayerProfileSubsystem::InitializeForTesting(const TArray<FDS2VehicleDefinition>& InVehicles, const FString& InSlotName)
{
	bHasTestCatalog = true;
	TestVehicles = InVehicles;
	SlotName = InSlotName;
	Profile = nullptr;
	bCreatedThisSession = false;
	LoadPlayerProfile();
}

// =====================================================================================
// Catalog access
// =====================================================================================

TArray<FDS2VehicleDefinition> UDS2PlayerProfileSubsystem::GetCatalogVehicles() const
{
	if (bHasTestCatalog)
	{
		return TestVehicles;
	}
	const UGameInstance* GI = GetGameInstance();
	const UDS2CatalogSubsystem* Catalog = GI ? GI->GetSubsystem<UDS2CatalogSubsystem>() : nullptr;
	return Catalog ? Catalog->GetAllVehicles() : TArray<FDS2VehicleDefinition>();
}

bool UDS2PlayerProfileSubsystem::FindVehicle(FName VehicleId, FDS2VehicleDefinition& OutDef) const
{
	if (VehicleId.IsNone())
	{
		return false;
	}
	for (const FDS2VehicleDefinition& V : GetCatalogVehicles())
	{
		if (V.VehicleId == VehicleId && V.IsValid())
		{
			OutDef = V;
			return true;
		}
	}
	return false;
}

FName UDS2PlayerProfileSubsystem::GetStarterVehicleId() const
{
	return UDS2CatalogSubsystem::ChooseStarterVehicle(GetCatalogVehicles());
}

int32 UDS2PlayerProfileSubsystem::GetMaxCredits() const
{
	return FMath::Max(0, GetDefault<UDS2EconomySettings>()->MaxCredits);
}

void UDS2PlayerProfileSubsystem::ClampCredits(UDS2PlayerSaveGame& Save) const
{
	Save.Credits = FMath::Clamp(Save.Credits, 0, GetMaxCredits());
}

// =====================================================================================
// Load / create / migrate / save
// =====================================================================================

bool UDS2PlayerProfileSubsystem::LoadPlayerProfile()
{
	if (SlotName.IsEmpty())
	{
		SlotName = DefaultSlotName;
	}

	bool bMainExisted = false, bBackupExisted = false;
	UDS2PlayerSaveGame* Loaded = ReadVerifiedSlot(SlotName, bMainExisted);
	const bool bFromBackup = !Loaded;
	if (!Loaded)
	{
		// Main file missing or damaged (e.g. power loss mid-write): fall back to the copy written before it.
		Loaded = ReadVerifiedSlot(GetBackupSlotName(), bBackupExisted);
		if (Loaded)
		{
			UE_LOG(LogDS2Profile, Warning, TEXT("Main profile slot '%s' %s; restored from backup slot."), *SlotName, bMainExisted ? TEXT("was unreadable") : TEXT("was missing"));
			if (bMainExisted) BackupUnreadableSave();
		}
	}
	if (Loaded || bMainExisted || bBackupExisted)
	{
		if (Loaded)
		{
			const int32 FromVersion = Loaded->SaveVersion;
			MigrateProfile(*Loaded);
			Profile = Loaded;
			UE_LOG(LogDS2Profile, Log, TEXT("Loaded profile '%s' (slot %s, v%d): %d Credits, %d cars, selected '%s'."),
				*Profile->PlayerName, *SlotName, Profile->SaveVersion, Profile->Credits, Profile->OwnedVehicleIds.Num(), *Profile->SelectedVehicleId.ToString());
			if (FromVersion != Profile->SaveVersion || bFromBackup)
			{
				SavePlayerProfile(); // persist an upgrade / repair the main slot right away
			}
			OnProfileLoaded.Broadcast();
			return true;
		}

		// The file is there but unreadable (corrupt, or written by an incompatible build). Never overwrite it
		// silently: keep a copy next to it so the progress can be recovered, then start a fresh profile.
		UE_LOG(LogDS2Profile, Error, TEXT("Save slot '%s' exists but could not be read. Backing it up before creating a new profile."), *SlotName);
		if (bMainExisted) BackupUnreadableSave();
	}

	Profile = CreateNewProfile();
	bCreatedThisSession = true;
	const bool bSaved = SavePlayerProfile();
	UE_LOG(LogDS2Profile, Log, TEXT("Created new profile in slot %s: %d Credits, starter car '%s' (saved: %s)."),
		*SlotName, Profile->Credits, *Profile->StarterVehicleId.ToString(), bSaved ? TEXT("yes") : TEXT("NO"));
	OnProfileLoaded.Broadcast();
	return true;
}

void UDS2PlayerProfileSubsystem::BackupUnreadableSave() const
{
	TArray<uint8> Raw;
	if (UGameplayStatics::LoadDataFromSlot(Raw, SlotName, UserIndex) && Raw.Num() > 0)
	{
		const FString BackupSlot = FString::Printf(TEXT("%s_unreadable_%s"), *SlotName, *FDateTime::UtcNow().ToString(TEXT("%Y%m%d_%H%M%S")));
		const bool bOk = UGameplayStatics::SaveDataToSlot(Raw, BackupSlot, UserIndex);
		UE_LOG(LogDS2Profile, Warning, TEXT("Backed up unreadable profile to slot '%s' (%s)."), *BackupSlot, bOk ? TEXT("ok") : TEXT("FAILED"));
	}
}

UDS2PlayerSaveGame* UDS2PlayerProfileSubsystem::CreateNewProfile()
{
	UDS2PlayerSaveGame* Save = Cast<UDS2PlayerSaveGame>(UGameplayStatics::CreateSaveGameObject(UDS2PlayerSaveGame::StaticClass()));
	Save->SaveVersion = UDS2PlayerSaveGame::Latest;
	Save->ProfileId = FGuid::NewGuid();
	Save->CreatedUtc = FDateTime::UtcNow();
	Save->Credits = FMath::Clamp(GetDefault<UDS2EconomySettings>()->StartingCredits, 0, GetMaxCredits());

	// The single free car. Granted here and only here (a brand-new profile).
	const FName Starter = GetStarterVehicleId();
	if (!Starter.IsNone())
	{
		Save->OwnedVehicleIds.Add(Starter);
		Save->SelectedVehicleId = Starter;
		Save->StarterVehicleId = Starter;
		Save->bStarterVehicleGranted = true;
	}
	else
	{
		UE_LOG(LogDS2Profile, Error, TEXT("No starter car in the vehicle catalog; the new profile owns no car."));
	}
	return Save;
}

void UDS2PlayerProfileSubsystem::MigrateProfile(UDS2PlayerSaveGame& Save) const
{
	if (Save.SaveVersion < UDS2PlayerSaveGame::Initial)
	{
		// Pre-release saves had no version; every Phase 1 field already has a safe default.
		Save.SaveVersion = UDS2PlayerSaveGame::Initial;
	}
	// Future: if (Save.SaveVersion < UDS2PlayerSaveGame::SomeNewVersion) { ...; Save.SaveVersion = SomeNewVersion; }

	if (Save.SaveVersion > UDS2PlayerSaveGame::Latest)
	{
		// Written by a newer build: keep every field, just don't claim to understand it.
		UE_LOG(LogDS2Profile, Warning, TEXT("Profile was saved by a newer DS2 build (v%d > v%d). Loading what this build understands."),
			Save.SaveVersion, static_cast<int32>(UDS2PlayerSaveGame::Latest));
	}
	if (!Save.ProfileId.IsValid())
	{
		Save.ProfileId = FGuid::NewGuid();
	}

	ClampCredits(Save);

	// Remove duplicates; keep ids the catalog does not know (a car may be missing from this build only).
	TArray<FName> Unique;
	for (const FName Id : Save.OwnedVehicleIds)
	{
		if (!Id.IsNone())
		{
			Unique.AddUnique(Id);
		}
	}
	Save.OwnedVehicleIds = MoveTemp(Unique);

	// Repair, not a re-grant: a profile that somehow owns nothing would leave the player unable to drive.
	if (Save.OwnedVehicleIds.IsEmpty())
	{
		const FName Starter = !Save.StarterVehicleId.IsNone() ? Save.StarterVehicleId : GetStarterVehicleId();
		if (!Starter.IsNone())
		{
			UE_LOG(LogDS2Profile, Warning, TEXT("Profile owned no cars; restoring the starter car '%s'."), *Starter.ToString());
			Save.OwnedVehicleIds.Add(Starter);
			Save.StarterVehicleId = Starter;
			Save.bStarterVehicleGranted = true;
		}
	}

	// The selected car must be owned and must exist in this build's catalog.
	FDS2VehicleDefinition Def;
	if (!Save.OwnedVehicleIds.Contains(Save.SelectedVehicleId) || !FindVehicle(Save.SelectedVehicleId, Def))
	{
		FName Fallback = NAME_None;
		for (const FName Id : Save.OwnedVehicleIds)
		{
			if (FindVehicle(Id, Def))
			{
				Fallback = Id;
				break;
			}
		}
		Save.SelectedVehicleId = Fallback;
	}

	if (Save.RewardedRaceInstanceIds.Num() > MaxRememberedRaceInstances)
	{
		Save.RewardedRaceInstanceIds.SetNum(MaxRememberedRaceInstances);
	}
	Save.PlayerName = Save.PlayerName.TrimStartAndEnd().Left(MaxNameLength);
}

bool UDS2PlayerProfileSubsystem::SavePlayerProfile()
{
	if (!Profile)
	{
		return false;
	}
	Profile->SaveVersion = FMath::Max(Profile->SaveVersion, static_cast<int32>(UDS2PlayerSaveGame::Latest));
	Profile->LastSavedUtc = FDateTime::UtcNow();
	TArray<uint8> Payload;
	if (!UGameplayStatics::SaveGameToMemory(Profile, Payload))
	{
		UE_LOG(LogDS2Profile, Error, TEXT("Serializing the profile FAILED."));
		return false;
	}
	// Backup first, then main: at any moment at least one complete, verified copy exists on disk.
	const bool bBackupOk = WriteVerifiedSlot(GetBackupSlotName(), Payload);
	const bool bOk = WriteVerifiedSlot(SlotName, Payload);
	if (!bOk)
	{
		UE_LOG(LogDS2Profile, Error, TEXT("Saving the profile to slot '%s' FAILED (backup copy: %s)."), *SlotName, bBackupOk ? TEXT("ok") : TEXT("FAILED"));
	}
	return bOk;
}

namespace DS2SaveEnvelope
{
	// Footer appended after the engine's SaveGame bytes: [Magic][Version][PayloadSize][Crc32], little-endian.
	static constexpr uint32 Magic = 0x50325344; // "DS2P"
	static constexpr uint32 Version = 1;
	static constexpr int32 FooterSize = 4 * sizeof(uint32);
}

bool UDS2PlayerProfileSubsystem::WriteVerifiedSlot(const FString& InSlot, const TArray<uint8>& Payload) const
{
	TArray<uint8> Data = Payload;
	const uint32 Footer[4] = { DS2SaveEnvelope::Magic, DS2SaveEnvelope::Version, static_cast<uint32>(Payload.Num()), FCrc::MemCrc32(Payload.GetData(), Payload.Num()) };
	Data.Append(reinterpret_cast<const uint8*>(Footer), DS2SaveEnvelope::FooterSize);
	return UGameplayStatics::SaveDataToSlot(Data, InSlot, UserIndex);
}

UDS2PlayerSaveGame* UDS2PlayerProfileSubsystem::ReadVerifiedSlot(const FString& InSlot, bool& bOutFileExisted) const
{
	bOutFileExisted = UGameplayStatics::DoesSaveGameExist(InSlot, UserIndex);
	TArray<uint8> Data;
	if (!bOutFileExisted || !UGameplayStatics::LoadDataFromSlot(Data, InSlot, UserIndex))
	{
		return nullptr;
	}
	// The engine's SaveGame deserializer asserts (crashes) on arbitrary bytes, so nothing reaches it
	// unless the size and CRC prove these are exactly the bytes DS2 wrote.
	if (Data.Num() <= DS2SaveEnvelope::FooterSize)
	{
		UE_LOG(LogDS2Profile, Error, TEXT("Slot '%s' is too small to be a DS2 profile (%d bytes)."), *InSlot, Data.Num());
		return nullptr;
	}
	uint32 Footer[4];
	FMemory::Memcpy(Footer, Data.GetData() + Data.Num() - DS2SaveEnvelope::FooterSize, DS2SaveEnvelope::FooterSize);
	const int32 PayloadSize = Data.Num() - DS2SaveEnvelope::FooterSize;
	if (Footer[0] != DS2SaveEnvelope::Magic || Footer[1] > DS2SaveEnvelope::Version || Footer[2] != static_cast<uint32>(PayloadSize)
		|| Footer[3] != FCrc::MemCrc32(Data.GetData(), PayloadSize))
	{
		UE_LOG(LogDS2Profile, Error, TEXT("Slot '%s' failed the DS2 integrity check (damaged or not a DS2 profile)."), *InSlot);
		return nullptr;
	}
	Data.SetNum(PayloadSize);
	return Cast<UDS2PlayerSaveGame>(UGameplayStatics::LoadGameFromMemory(Data));
}

// =====================================================================================
// Credits / ownership
// =====================================================================================

int32 UDS2PlayerProfileSubsystem::GetCredits() const
{
	return Profile ? Profile->Credits : 0;
}

int32 UDS2PlayerProfileSubsystem::GetVehiclePrice(FName VehicleId) const
{
	FDS2VehicleDefinition Def;
	if (!FindVehicle(VehicleId, Def) || !Def.bPurchasable)
	{
		return -1;
	}
	return Def.PurchasePrice;
}

bool UDS2PlayerProfileSubsystem::CanAffordVehicle(FName VehicleId) const
{
	const int32 Price = GetVehiclePrice(VehicleId);
	return Profile && Price > 0 && Profile->Credits >= Price;
}

bool UDS2PlayerProfileSubsystem::IsVehicleOwned(FName VehicleId) const
{
	return Profile && !VehicleId.IsNone() && Profile->OwnedVehicleIds.Contains(VehicleId);
}

TArray<FName> UDS2PlayerProfileSubsystem::GetOwnedVehicleIds() const
{
	return Profile ? Profile->OwnedVehicleIds : TArray<FName>();
}

EDS2PurchaseResult UDS2PlayerProfileSubsystem::PurchaseVehicle(FName VehicleId)
{
	if (!Profile)
	{
		return EDS2PurchaseResult::ProfileNotReady;
	}
	if (bTransactionInProgress)
	{
		return EDS2PurchaseResult::TransactionInProgress;
	}

	FDS2VehicleDefinition Def;
	if (!FindVehicle(VehicleId, Def))
	{
		UE_LOG(LogDS2Profile, Warning, TEXT("Purchase rejected: unknown car '%s'."), *VehicleId.ToString());
		return EDS2PurchaseResult::UnknownVehicle;
	}
	if (Profile->OwnedVehicleIds.Contains(VehicleId))
	{
		return EDS2PurchaseResult::AlreadyOwned;
	}
	if (!Def.bPurchasable)
	{
		return EDS2PurchaseResult::NotPurchasable;
	}
	if (Def.PurchasePrice <= 0)
	{
		UE_LOG(LogDS2Profile, Error, TEXT("Purchase rejected: '%s' is purchasable but has price %d (catalog error)."), *VehicleId.ToString(), Def.PurchasePrice);
		return EDS2PurchaseResult::InvalidPrice;
	}
	if (Profile->Credits < Def.PurchasePrice)
	{
		return EDS2PurchaseResult::InsufficientCredits;
	}

	// One logical transaction: deduct + grant + record, then save. If the save fails, undo all of it.
	TGuardValue<bool> Guard(bTransactionInProgress, true);
	const int32 OldCredits = Profile->Credits;
	const int32 OldSpent = Profile->LifetimeCreditsSpent;

	Profile->Credits = OldCredits - Def.PurchasePrice;
	Profile->LifetimeCreditsSpent = OldSpent + Def.PurchasePrice;
	Profile->OwnedVehicleIds.Add(VehicleId);
	FDS2PurchaseRecord& Rec = Profile->PurchaseHistory.AddDefaulted_GetRef();
	Rec.VehicleId = VehicleId;
	Rec.Price = Def.PurchasePrice;
	Rec.PurchasedUtc = FDateTime::UtcNow();

	if (!SavePlayerProfile())
	{
		Profile->Credits = OldCredits;
		Profile->LifetimeCreditsSpent = OldSpent;
		Profile->OwnedVehicleIds.Remove(VehicleId);
		Profile->PurchaseHistory.Pop();
		return EDS2PurchaseResult::SaveFailed;
	}

	UE_LOG(LogDS2Profile, Log, TEXT("Purchased '%s' for %d Credits (%d -> %d)."), *VehicleId.ToString(), Def.PurchasePrice, OldCredits, Profile->Credits);
	OnCreditsChanged.Broadcast(Profile->Credits, -Def.PurchasePrice);
	OnVehicleOwnershipChanged.Broadcast(VehicleId);
	return EDS2PurchaseResult::Success;
}

EDS2SelectResult UDS2PlayerProfileSubsystem::SelectOwnedVehicle(FName VehicleId)
{
	if (!Profile)
	{
		return EDS2SelectResult::ProfileNotReady;
	}
	FDS2VehicleDefinition Def;
	if (!FindVehicle(VehicleId, Def))
	{
		return EDS2SelectResult::UnknownVehicle;
	}
	if (!Profile->OwnedVehicleIds.Contains(VehicleId))
	{
		UE_LOG(LogDS2Profile, Warning, TEXT("Selection rejected: '%s' is not owned."), *VehicleId.ToString());
		return EDS2SelectResult::NotOwned;
	}
	if (Profile->SelectedVehicleId == VehicleId)
	{
		return EDS2SelectResult::Success;
	}
	const FName Old = Profile->SelectedVehicleId;
	Profile->SelectedVehicleId = VehicleId;
	if (!SavePlayerProfile())
	{
		Profile->SelectedVehicleId = Old;
		return EDS2SelectResult::SaveFailed;
	}
	OnSelectedVehicleChanged.Broadcast(VehicleId);
	return EDS2SelectResult::Success;
}

FName UDS2PlayerProfileSubsystem::GetSelectedVehicleId() const
{
	return Profile ? Profile->SelectedVehicleId : NAME_None;
}

// =====================================================================================
// Rewards
// =====================================================================================

EDS2RewardResult UDS2PlayerProfileSubsystem::AwardRaceCredits(const FDS2RaceRewardRequest& Request, FDS2RaceRewardBreakdown& OutBreakdown)
{
	OutBreakdown = FDS2RaceRewardBreakdown();
	OutBreakdown.EventId = Request.EventId;

	auto Reject = [&](EDS2RewardResult Why)
	{
		OutBreakdown.Result = Why;
		LastReward = OutBreakdown;
		UE_LOG(LogDS2Profile, Log, TEXT("Race reward for '%s' not paid: %s."), *Request.EventId.ToString(), *UEnum::GetValueAsString(Why));
		return Why;
	};

	if (!Profile) return Reject(EDS2RewardResult::ProfileNotReady);
	if (bTransactionInProgress) return Reject(EDS2RewardResult::AlreadyRewarded);
	if (!Request.bSinglePlayer) return Reject(EDS2RewardResult::NotSinglePlayer);
	if (Request.EventId.IsNone()) return Reject(EDS2RewardResult::InvalidEvent);
	if (!Request.RaceInstanceId.IsValid()) return Reject(EDS2RewardResult::InvalidRaceInstance);
	if (Profile->RewardedRaceInstanceIds.Contains(Request.RaceInstanceId)) return Reject(EDS2RewardResult::AlreadyRewarded);
	if (!Request.bCompleted || Request.FinishPosition < 1) return Reject(EDS2RewardResult::NotCompleted);

	TGuardValue<bool> Guard(bTransactionInProgress, true);
	const bool bFirstCompletion = !Profile->CompletedEventIds.Contains(Request.EventId);
	FDS2RaceRewardBreakdown Breakdown = UDS2EconomySettings::ComputeReward(*GetDefault<UDS2EconomySettings>(), Request, bFirstCompletion);

	// Snapshot for rollback.
	const TObjectPtr<UDS2PlayerSaveGame> Before = DuplicateObject<UDS2PlayerSaveGame>(Profile, GetTransientPackage());

	const int32 OldCredits = Profile->Credits;
	const int64 NewCredits = FMath::Min<int64>(static_cast<int64>(OldCredits) + Breakdown.TotalCredits, GetMaxCredits());
	Profile->Credits = static_cast<int32>(NewCredits);
	const int32 Paid = Profile->Credits - OldCredits;
	Profile->LifetimeCreditsEarned += Paid;
	Profile->TotalRacesCompleted++;
	Profile->CompletedEventIds.AddUnique(Request.EventId);
	Profile->RewardedRaceInstanceIds.Insert(Request.RaceInstanceId, 0);
	if (Profile->RewardedRaceInstanceIds.Num() > MaxRememberedRaceInstances)
	{
		Profile->RewardedRaceInstanceIds.SetNum(MaxRememberedRaceInstances);
	}

	FDS2EventRecord* Rec = Profile->EventRecords.FindByPredicate([&](const FDS2EventRecord& R) { return R.EventId == Request.EventId; });
	if (!Rec)
	{
		Rec = &Profile->EventRecords.AddDefaulted_GetRef();
		Rec->EventId = Request.EventId;
	}
	Rec->TimesCompleted++;
	Rec->CreditsEarned += Paid;
	if (Request.FinishPosition == 1 && Request.NumRacers > 1) Rec->Wins++;
	if (Rec->BestPosition == 0 || Request.FinishPosition < Rec->BestPosition) Rec->BestPosition = Request.FinishPosition;
	if (Request.FinishTimeSeconds > 0.0f && (Rec->BestTimeSeconds <= 0.0f || Request.FinishTimeSeconds < Rec->BestTimeSeconds))
	{
		Rec->BestTimeSeconds = Request.FinishTimeSeconds;
		Rec->BestTimeVehicleId = Request.VehicleId;
		Breakdown.bNewBestTime = true;
	}
	if (Request.BestLapSeconds > 0.0f && (Rec->BestLapSeconds <= 0.0f || Request.BestLapSeconds < Rec->BestLapSeconds))
	{
		Rec->BestLapSeconds = Request.BestLapSeconds;
	}

	if (!SavePlayerProfile())
	{
		Profile = Before;
		OutBreakdown.Result = EDS2RewardResult::SaveFailed;
		return EDS2RewardResult::SaveFailed;
	}

	Breakdown.Result = EDS2RewardResult::Awarded;
	OutBreakdown = Breakdown;
	LastReward = Breakdown;
	UE_LOG(LogDS2Profile, Log, TEXT("Race reward '%s' P%d/%d: +%d Credits (%d position + %d first-completion). Balance %d."),
		*Request.EventId.ToString(), Request.FinishPosition, Request.NumRacers, Paid, Breakdown.PositionCredits, Breakdown.FirstCompletionBonus, Profile->Credits);
	if (Paid != 0)
	{
		OnCreditsChanged.Broadcast(Profile->Credits, Paid);
	}
	return EDS2RewardResult::Awarded;
}

bool UDS2PlayerProfileSubsystem::HasCompletedEvent(FName EventId) const
{
	return Profile && Profile->CompletedEventIds.Contains(EventId);
}

bool UDS2PlayerProfileSubsystem::GetEventRecord(FName EventId, FDS2EventRecord& OutRecord) const
{
	if (const FDS2EventRecord* Rec = Profile ? Profile->EventRecords.FindByPredicate([EventId](const FDS2EventRecord& R) { return R.EventId == EventId; }) : nullptr)
	{
		OutRecord = *Rec;
		return true;
	}
	return false;
}

// =====================================================================================
// Driver name
// =====================================================================================

bool UDS2PlayerProfileSubsystem::HasPlayerName() const
{
	return Profile && !Profile->PlayerName.IsEmpty();
}

FString UDS2PlayerProfileSubsystem::GetPlayerName() const
{
	return Profile ? Profile->PlayerName : FString();
}

EDS2NameResult UDS2PlayerProfileSubsystem::ValidatePlayerName(const FString& Name, FString& OutSanitized)
{
	// Collapse runs of whitespace, trim.
	FString Clean;
	bool bLastSpace = true;
	for (const TCHAR C : Name)
	{
		const bool bSpace = FChar::IsWhitespace(C);
		if (bSpace)
		{
			if (!bLastSpace) Clean.AppendChar(TEXT(' '));
		}
		else
		{
			Clean.AppendChar(C);
		}
		bLastSpace = bSpace;
	}
	Clean.TrimStartAndEndInline();
	OutSanitized = Clean;

	for (const TCHAR C : Clean)
	{
		const bool bOk = (C >= 'a' && C <= 'z') || (C >= 'A' && C <= 'Z') || (C >= '0' && C <= '9') || C == ' ' || C == '_' || C == '-' || C == '.';
		if (!bOk)
		{
			return EDS2NameResult::InvalidCharacters;
		}
	}
	if (Clean.Len() < MinNameLength) return EDS2NameResult::TooShort;
	if (Clean.Len() > MaxNameLength) return EDS2NameResult::TooLong;
	return EDS2NameResult::Success;
}

EDS2NameResult UDS2PlayerProfileSubsystem::SetPlayerName(const FString& NewName)
{
	if (!Profile)
	{
		return EDS2NameResult::ProfileNotReady;
	}
	FString Clean;
	const EDS2NameResult Valid = ValidatePlayerName(NewName, Clean);
	if (Valid != EDS2NameResult::Success)
	{
		return Valid;
	}
	const FString Old = Profile->PlayerName;
	Profile->PlayerName = Clean;
	if (!SavePlayerProfile())
	{
		Profile->PlayerName = Old;
		return EDS2NameResult::SaveFailed;
	}
	UE_LOG(LogDS2Profile, Log, TEXT("Driver name set to '%s'."), *Clean);
	OnPlayerNameChanged.Broadcast(Clean);
	return EDS2NameResult::Success;
}

FText UDS2PlayerProfileSubsystem::DescribeNameResult(EDS2NameResult Result)
{
	switch (Result)
	{
	case EDS2NameResult::Success: return FText::GetEmpty();
	case EDS2NameResult::TooShort: return FText::Format(LOCTEXT("NameShort", "Use at least {0} characters."), MinNameLength);
	case EDS2NameResult::TooLong: return FText::Format(LOCTEXT("NameLong", "Use at most {0} characters."), MaxNameLength);
	case EDS2NameResult::InvalidCharacters: return LOCTEXT("NameChars", "Use letters, numbers, spaces, _ - or . only.");
	case EDS2NameResult::SaveFailed: return LOCTEXT("NameSave", "Could not save your profile. Check free storage and try again.");
	default: return LOCTEXT("NameNotReady", "Your profile is still loading.");
	}
}

FText UDS2PlayerProfileSubsystem::DescribePurchaseResult(EDS2PurchaseResult Result)
{
	switch (Result)
	{
	case EDS2PurchaseResult::Success: return LOCTEXT("BuyOk", "Purchased. The car is now in your garage.");
	case EDS2PurchaseResult::UnknownVehicle: return LOCTEXT("BuyUnknown", "This car is not in the catalog.");
	case EDS2PurchaseResult::NotPurchasable: return LOCTEXT("BuyNotForSale", "This car is not for sale.");
	case EDS2PurchaseResult::AlreadyOwned: return LOCTEXT("BuyOwned", "You already own this car.");
	case EDS2PurchaseResult::InvalidPrice: return LOCTEXT("BuyPrice", "This car has no valid price and cannot be bought.");
	case EDS2PurchaseResult::InsufficientCredits: return LOCTEXT("BuyBroke", "Not enough Credits. Win single-player races to earn more.");
	case EDS2PurchaseResult::TransactionInProgress: return LOCTEXT("BuyBusy", "A purchase is already being processed.");
	case EDS2PurchaseResult::SaveFailed: return LOCTEXT("BuySave", "Purchase cancelled: your profile could not be saved. No Credits were spent.");
	default: return LOCTEXT("BuyNotReady", "Your profile is still loading.");
	}
}

// =====================================================================================
// Development console commands (not in Shipping). They go through the same validated API as the UI:
// there is deliberately no command that adds Credits.
// =====================================================================================

#if !UE_BUILD_SHIPPING
namespace DS2ProfileConsole
{
	static UDS2PlayerProfileSubsystem* GetProfile(UWorld* World)
	{
		UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
		return GI ? GI->GetSubsystem<UDS2PlayerProfileSubsystem>() : nullptr;
	}

	static void Dump(const TArray<FString>&, UWorld* World)
	{
		const UDS2PlayerProfileSubsystem* P = GetProfile(World);
		const UDS2PlayerSaveGame* S = P ? P->GetProfileForTesting() : nullptr;
		if (!S)
		{
			UE_LOG(LogDS2Profile, Warning, TEXT("DS2.Profile.Dump: no profile."));
			return;
		}
		TArray<FString> Owned;
		for (const FName Id : S->OwnedVehicleIds) Owned.Add(Id.ToString());
		UE_LOG(LogDS2Profile, Display, TEXT("PROFILE slot=%s v%d id=%s name='%s' credits=%d owned=[%s] selected=%s starterGranted=%d races=%d earned=%d spent=%d"),
			*P->GetSaveSlotName(), S->SaveVersion, *S->ProfileId.ToString(), *S->PlayerName, S->Credits, *FString::Join(Owned, TEXT(",")),
			*S->SelectedVehicleId.ToString(), S->bStarterVehicleGranted, S->TotalRacesCompleted, S->LifetimeCreditsEarned, S->LifetimeCreditsSpent);
	}

	static void Buy(const TArray<FString>& Args, UWorld* World)
	{
		if (UDS2PlayerProfileSubsystem* P = GetProfile(World); P && Args.Num() > 0)
		{
			const EDS2PurchaseResult R = P->PurchaseVehicle(FName(*Args[0]));
			UE_LOG(LogDS2Profile, Display, TEXT("DS2.Profile.Buy %s -> %s (credits now %d)"), *Args[0], *UEnum::GetValueAsString(R), P->GetCredits());
		}
	}

	static void Select(const TArray<FString>& Args, UWorld* World)
	{
		if (UDS2PlayerProfileSubsystem* P = GetProfile(World); P && Args.Num() > 0)
		{
			const EDS2SelectResult R = P->SelectOwnedVehicle(FName(*Args[0]));
			UE_LOG(LogDS2Profile, Display, TEXT("DS2.Profile.Select %s -> %s"), *Args[0], *UEnum::GetValueAsString(R));
		}
	}

	static FAutoConsoleCommandWithWorldAndArgs DumpCmd(TEXT("DS2.Profile.Dump"), TEXT("Log the saved DS2 player profile."), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Dump));
	static FAutoConsoleCommandWithWorldAndArgs BuyCmd(TEXT("DS2.Profile.Buy"), TEXT("DS2.Profile.Buy <VehicleId>: validated purchase (same path as the garage)."), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Buy));
	static FAutoConsoleCommandWithWorldAndArgs SelectCmd(TEXT("DS2.Profile.Select"), TEXT("DS2.Profile.Select <VehicleId>: select an owned car."), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Select));
}
#endif

#undef LOCTEXT_NAMESPACE
