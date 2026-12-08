#if WITH_DEV_AUTOMATION_TESTS

#include "CoreMinimal.h"
#include "DS2CatalogSubsystem.h"
#include "DS2EconomyTypes.h"
#include "DS2PlayerProfileSubsystem.h"
#include "DS2PlayerSaveGame.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"

/**
 * DS2 economy + persistent profile tests.
 *
 * Every test runs the REAL UDS2PlayerProfileSubsystem against a REAL SaveGame slot on disk (a test-only slot name,
 * never the player's). A "restart" is a brand-new subsystem instance loading the same slot from disk, which is
 * exactly what happens when the game process starts again.
 */
namespace DS2EconomyTest
{
	static const FName Starter("t_starter");
	static const FName Cheap("t_cheap");      // 1,000
	static const FName Mid("t_mid");          // 2,000
	static const FName Pricey("t_pricey");    // 1,000,000
	static const FName Demo("t_demo");        // in catalog, not for sale
	static const FName ZeroPrice("t_zero");   // purchasable with price 0: catalog error

	static FDS2VehicleDefinition MakeCar(FName Id, int32 Price, bool bPurchasable, bool bStarter, float Speed)
	{
		FDS2VehicleDefinition V;
		V.VehicleId = Id;
		V.DisplayName = FText::FromName(Id);
		// IsValid() only needs non-null soft references; nothing is loaded.
		V.DriveablePawnClass = TSoftClassPtr<APawn>(FSoftClassPath(TEXT("/Game/Test/BP_TestCar.BP_TestCar_C")));
		V.BodyMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/Test/SM_TestCar.SM_TestCar")));
		V.PurchasePrice = Price;
		V.bPurchasable = bPurchasable;
		V.bStarterVehicle = bStarter;
		V.MaxSpeedKMH = Speed;
		return V;
	}

	static TArray<FDS2VehicleDefinition> Catalog()
	{
		return {
			MakeCar(Starter, 0, false, true, 200.f),
			MakeCar(Cheap, 1000, true, false, 210.f),
			MakeCar(Mid, 2000, true, false, 220.f),
			MakeCar(Pricey, 1000000, true, false, 300.f),
			MakeCar(Demo, 500, false, false, 250.f),
			MakeCar(ZeroPrice, 0, true, false, 230.f),
		};
	}

	/** One per test, removed before and after so tests never depend on each other. */
	struct FSlot
	{
		FString Name;
		explicit FSlot(const TCHAR* TestName) : Name(FString::Printf(TEXT("DS2_EconomyTest_%s"), TestName)) { Delete(); }
		~FSlot() { Delete(); }
		void Delete() const
		{
			UGameplayStatics::DeleteGameInSlot(Name, UDS2PlayerProfileSubsystem::UserIndex);
			UGameplayStatics::DeleteGameInSlot(Name + TEXT("_backup"), UDS2PlayerProfileSubsystem::UserIndex);
		}
	};

	/** Simulates one game launch: a fresh subsystem that loads (or creates) the slot. */
	static UDS2PlayerProfileSubsystem* Launch(const FSlot& Slot)
	{
		// Subsystems are ClassWithin=GameInstance; a bare (never Init'd) GameInstance is a valid outer.
		UGameInstance* Outer = NewObject<UGameInstance>(GEngine);
		UDS2PlayerProfileSubsystem* P = NewObject<UDS2PlayerProfileSubsystem>(Outer);
		P->InitializeForTesting(Catalog(), Slot.Name);
		return P;
	}

	static FDS2RaceRewardRequest MakeRace(FName EventId, int32 Position, int32 Racers, bool bCompleted = true, bool bSingle = true)
	{
		FDS2RaceRewardRequest R;
		R.EventId = EventId;
		R.Difficulty = EDS2EventDifficulty::Normal;
		R.RaceInstanceId = FGuid::NewGuid();
		R.FinishPosition = Position;
		R.NumRacers = Racers;
		R.FinishTimeSeconds = 95.5f;
		R.BestLapSeconds = 30.1f;
		R.bCompleted = bCompleted;
		R.bSinglePlayer = bSingle;
		return R;
	}

	static int32 StartingCredits() { return GetDefault<UDS2EconomySettings>()->StartingCredits; }
}


#define DS2_ECON_TEST(Class, Name) IMPLEMENT_SIMPLE_AUTOMATION_TEST(Class, "DS2.Economy." Name, EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

// ------------------------------------------------------------------------------------------------
DS2_ECON_TEST(FDS2EconNewProfileTest, "NewProfileInitialization")
bool FDS2EconNewProfileTest::RunTest(const FString&)
{
	using namespace DS2EconomyTest;
	FSlot Slot(TEXT("NewProfile"));
	TestFalse(TEXT("No save before first launch"), UGameplayStatics::DoesSaveGameExist(Slot.Name, 0));

	UDS2PlayerProfileSubsystem* P = Launch(Slot);
	TestTrue(TEXT("Profile ready"), P->IsProfileReady());
	TestTrue(TEXT("Profile created this session"), P->WasCreatedThisSession());
	TestTrue(TEXT("New profile written to disk immediately"), UGameplayStatics::DoesSaveGameExist(Slot.Name, 0));
	TestEqual(TEXT("Starting Credits"), P->GetCredits(), StartingCredits());
	TestEqual(TEXT("Exactly one car owned"), P->GetOwnedVehicleIds().Num(), 1);
	TestTrue(TEXT("The starter car is owned"), P->IsVehicleOwned(Starter));
	TestEqual(TEXT("Starter car selected"), P->GetSelectedVehicleId(), Starter);
	for (const FName Locked : { Cheap, Mid, Pricey, Demo })
	{
		TestFalse(FString::Printf(TEXT("'%s' starts locked"), *Locked.ToString()), P->IsVehicleOwned(Locked));
	}
	TestFalse(TEXT("No driver name yet (menu will ask once)"), P->HasPlayerName());
	TestEqual(TEXT("Save is the latest version"), P->GetProfileForTesting()->SaveVersion, static_cast<int32>(UDS2PlayerSaveGame::Latest));
	TestTrue(TEXT("Starter grant recorded"), P->GetProfileForTesting()->bStarterVehicleGranted);
	return true;
}

// ------------------------------------------------------------------------------------------------
DS2_ECON_TEST(FDS2EconStarterOnceTest, "StarterGrantedExactlyOnce")
bool FDS2EconStarterOnceTest::RunTest(const FString&)
{
	using namespace DS2EconomyTest;
	FSlot Slot(TEXT("StarterOnce"));
	Launch(Slot);
	for (int32 Restart = 1; Restart <= 3; ++Restart)
	{
		UDS2PlayerProfileSubsystem* P = Launch(Slot);
		TestFalse(FString::Printf(TEXT("Launch %d loads, does not create"), Restart + 1), P->WasCreatedThisSession());
		TestEqual(FString::Printf(TEXT("Launch %d: still exactly one car"), Restart + 1), P->GetOwnedVehicleIds().Num(), 1);
		TestEqual(FString::Printf(TEXT("Launch %d: Credits unchanged"), Restart + 1), P->GetCredits(), StartingCredits());
	}
	// Spending everything must not trigger a new starter grant or new starting Credits on the next launch.
	UDS2PlayerProfileSubsystem* P = Launch(Slot);
	TestEqual(TEXT("Buy the cheap car"), P->PurchaseVehicle(Cheap), EDS2PurchaseResult::Success);
	UDS2PlayerProfileSubsystem* After = Launch(Slot);
	TestEqual(TEXT("Two cars after purchase + restart, not three"), After->GetOwnedVehicleIds().Num(), 2);
	TestEqual(TEXT("No starting Credits re-granted"), After->GetCredits(), StartingCredits() - 1000);
	return true;
}

// ------------------------------------------------------------------------------------------------
DS2_ECON_TEST(FDS2EconLoadExistingTest, "LoadExistingProfile")
bool FDS2EconLoadExistingTest::RunTest(const FString&)
{
	using namespace DS2EconomyTest;
	FSlot Slot(TEXT("LoadExisting"));
	UDS2PlayerProfileSubsystem* First = Launch(Slot);
	const FGuid ProfileId = First->GetProfileForTesting()->ProfileId;
	TestEqual(TEXT("Name accepted"), First->SetPlayerName(TEXT("Drift King")), EDS2NameResult::Success);

	UDS2PlayerProfileSubsystem* Second = Launch(Slot);
	TestFalse(TEXT("Existing save is loaded, not recreated"), Second->WasCreatedThisSession());
	TestEqual(TEXT("Same profile id"), Second->GetProfileForTesting()->ProfileId, ProfileId);
	TestEqual(TEXT("Name loaded"), Second->GetPlayerName(), FString(TEXT("Drift King")));
	TestTrue(TEXT("Name not asked again"), Second->HasPlayerName());
	return true;
}

// ------------------------------------------------------------------------------------------------
DS2_ECON_TEST(FDS2EconCreditsPersistTest, "CreditsPersistence")
bool FDS2EconCreditsPersistTest::RunTest(const FString&)
{
	using namespace DS2EconomyTest;
	FSlot Slot(TEXT("CreditsPersist"));
	UDS2PlayerProfileSubsystem* P = Launch(Slot);
	FDS2RaceRewardBreakdown B;
	TestEqual(TEXT("Race paid"), P->AwardRaceCredits(MakeRace("evt_a", 1, 4), B), EDS2RewardResult::Awarded);
	const int32 Expected = StartingCredits() + B.TotalCredits;
	TestEqual(TEXT("Balance in memory"), P->GetCredits(), Expected);
	TestEqual(TEXT("Balance after restart"), Launch(Slot)->GetCredits(), Expected);
	return true;
}

// ------------------------------------------------------------------------------------------------
DS2_ECON_TEST(FDS2EconOwnershipPersistTest, "VehicleOwnershipPersistence")
bool FDS2EconOwnershipPersistTest::RunTest(const FString&)
{
	using namespace DS2EconomyTest;
	FSlot Slot(TEXT("OwnershipPersist"));
	TestEqual(TEXT("Purchase"), Launch(Slot)->PurchaseVehicle(Cheap), EDS2PurchaseResult::Success);
	UDS2PlayerProfileSubsystem* P = Launch(Slot);
	TestTrue(TEXT("Bought car still owned after restart"), P->IsVehicleOwned(Cheap));
	TestTrue(TEXT("Starter still owned after restart"), P->IsVehicleOwned(Starter));
	TestFalse(TEXT("Unbought car still locked"), P->IsVehicleOwned(Mid));
	return true;
}

// ------------------------------------------------------------------------------------------------
DS2_ECON_TEST(FDS2EconPurchaseTest, "SuccessfulPurchase")
bool FDS2EconPurchaseTest::RunTest(const FString&)
{
	using namespace DS2EconomyTest;
	FSlot Slot(TEXT("Purchase"));
	UDS2PlayerProfileSubsystem* P = Launch(Slot);
	int32 Changed = 0, LastDelta = 0;
	TestTrue(TEXT("Can afford the cheap car"), P->CanAffordVehicle(Cheap));
	TestEqual(TEXT("Catalog price used"), P->GetVehiclePrice(Cheap), 1000);
	TestEqual(TEXT("Purchase succeeds"), P->PurchaseVehicle(Cheap), EDS2PurchaseResult::Success);
	TestEqual(TEXT("Exact price deducted"), P->GetCredits(), StartingCredits() - 1000);
	TestTrue(TEXT("Ownership granted"), P->IsVehicleOwned(Cheap));
	TestEqual(TEXT("Purchase recorded"), P->GetProfileForTesting()->PurchaseHistory.Num(), 1);
	TestEqual(TEXT("Spent tracked"), P->GetProfileForTesting()->LifetimeCreditsSpent, 1000);
	TestEqual(TEXT("Saved to disk at once"), Launch(Slot)->GetCredits(), StartingCredits() - 1000);
	TestEqual(TEXT("Bought car can be selected"), P->SelectOwnedVehicle(Cheap), EDS2SelectResult::Success);
	return true;
}

// ------------------------------------------------------------------------------------------------
DS2_ECON_TEST(FDS2EconInsufficientTest, "InsufficientCredits")
bool FDS2EconInsufficientTest::RunTest(const FString&)
{
	using namespace DS2EconomyTest;
	FSlot Slot(TEXT("Insufficient"));
	UDS2PlayerProfileSubsystem* P = Launch(Slot);
	TestFalse(TEXT("Cannot afford 1,000,000"), P->CanAffordVehicle(Pricey));
	TestEqual(TEXT("Rejected"), P->PurchaseVehicle(Pricey), EDS2PurchaseResult::InsufficientCredits);
	TestEqual(TEXT("Credits unchanged"), P->GetCredits(), StartingCredits());
	TestFalse(TEXT("Not owned"), P->IsVehicleOwned(Pricey));
	TestEqual(TEXT("Cannot select an unbought car"), P->SelectOwnedVehicle(Pricey), EDS2SelectResult::NotOwned);
	// Spend down to below the next price: balance never goes negative.
	while (P->CanAffordVehicle(Mid) || P->CanAffordVehicle(Cheap))
	{
		const FName Next = !P->IsVehicleOwned(Mid) && P->CanAffordVehicle(Mid) ? Mid : Cheap;
		if (P->IsVehicleOwned(Next)) break;
		P->PurchaseVehicle(Next);
	}
	TestTrue(TEXT("Balance never negative"), P->GetCredits() >= 0);
	return true;
}

// ------------------------------------------------------------------------------------------------
DS2_ECON_TEST(FDS2EconDuplicateTest, "DuplicatePurchaseRejected")
bool FDS2EconDuplicateTest::RunTest(const FString&)
{
	using namespace DS2EconomyTest;
	FSlot Slot(TEXT("Duplicate"));
	UDS2PlayerProfileSubsystem* P = Launch(Slot);
	TestEqual(TEXT("First purchase"), P->PurchaseVehicle(Cheap), EDS2PurchaseResult::Success);
	TestEqual(TEXT("Second purchase rejected"), P->PurchaseVehicle(Cheap), EDS2PurchaseResult::AlreadyOwned);
	TestEqual(TEXT("Charged once"), P->GetCredits(), StartingCredits() - 1000);
	TestEqual(TEXT("Owned once"), P->GetOwnedVehicleIds().FilterByPredicate([](FName N) { return N == Cheap; }).Num(), 1);
	TestEqual(TEXT("Rejected after restart too"), Launch(Slot)->PurchaseVehicle(Cheap), EDS2PurchaseResult::AlreadyOwned);
	TestEqual(TEXT("Free starter cannot be 'bought' again"), P->PurchaseVehicle(Starter), EDS2PurchaseResult::AlreadyOwned);
	return true;
}

// ------------------------------------------------------------------------------------------------
DS2_ECON_TEST(FDS2EconInvalidVehicleTest, "InvalidVehicleRejected")
bool FDS2EconInvalidVehicleTest::RunTest(const FString&)
{
	using namespace DS2EconomyTest;
	FSlot Slot(TEXT("InvalidVehicle"));
	UDS2PlayerProfileSubsystem* P = Launch(Slot);
	TestEqual(TEXT("Unknown id"), P->PurchaseVehicle(FName("hacker_car")), EDS2PurchaseResult::UnknownVehicle);
	TestEqual(TEXT("None id"), P->PurchaseVehicle(NAME_None), EDS2PurchaseResult::UnknownVehicle);
	TestEqual(TEXT("Asset path as id"), P->PurchaseVehicle(FName("/Game/Hack/Car")), EDS2PurchaseResult::UnknownVehicle);
	TestEqual(TEXT("Not-for-sale car"), P->PurchaseVehicle(Demo), EDS2PurchaseResult::NotPurchasable);
	AddExpectedError(TEXT("has price 0"), EAutomationExpectedErrorFlags::Contains, 1);
	TestEqual(TEXT("Purchasable with price 0 refused"), P->PurchaseVehicle(ZeroPrice), EDS2PurchaseResult::InvalidPrice);
	TestEqual(TEXT("Credits untouched"), P->GetCredits(), StartingCredits());
	TestEqual(TEXT("Still only the starter"), P->GetOwnedVehicleIds().Num(), 1);
	TestEqual(TEXT("Select unknown car"), P->SelectOwnedVehicle(FName("hacker_car")), EDS2SelectResult::UnknownVehicle);
	TestEqual(TEXT("Price of unknown car"), P->GetVehiclePrice(FName("hacker_car")), -1);
	return true;
}

// ------------------------------------------------------------------------------------------------
DS2_ECON_TEST(FDS2EconSelectPersistTest, "SelectedVehiclePersistence")
bool FDS2EconSelectPersistTest::RunTest(const FString&)
{
	using namespace DS2EconomyTest;
	FSlot Slot(TEXT("SelectPersist"));
	UDS2PlayerProfileSubsystem* P = Launch(Slot);
	P->PurchaseVehicle(Cheap);
	TestEqual(TEXT("Select bought car"), P->SelectOwnedVehicle(Cheap), EDS2SelectResult::Success);
	TestEqual(TEXT("Selection survives restart"), Launch(Slot)->GetSelectedVehicleId(), Cheap);
	TestEqual(TEXT("Switch back to starter"), Launch(Slot)->SelectOwnedVehicle(Starter), EDS2SelectResult::Success);
	TestEqual(TEXT("Second change survives restart"), Launch(Slot)->GetSelectedVehicleId(), Starter);
	return true;
}

// ------------------------------------------------------------------------------------------------
DS2_ECON_TEST(FDS2EconRewardOnceTest, "RaceRewardAppliedExactlyOnce")
bool FDS2EconRewardOnceTest::RunTest(const FString&)
{
	using namespace DS2EconomyTest;
	FSlot Slot(TEXT("RewardOnce"));
	UDS2PlayerProfileSubsystem* P = Launch(Slot);
	const FDS2RaceRewardRequest Race = MakeRace("evt_once", 2, 4);

	const FDS2RaceRewardBreakdown Expected = UDS2EconomySettings::ComputeReward(*GetDefault<UDS2EconomySettings>(), Race, true);
	FDS2RaceRewardBreakdown B;
	TestEqual(TEXT("First report pays"), P->AwardRaceCredits(Race, B), EDS2RewardResult::Awarded);
	TestEqual(TEXT("Amount from the reward table"), B.TotalCredits, Expected.TotalCredits);
	TestTrue(TEXT("First completion bonus paid"), B.FirstCompletionBonus > 0);
	const int32 AfterFirst = P->GetCredits();
	TestEqual(TEXT("Balance = start + reward"), AfterFirst, StartingCredits() + Expected.TotalCredits);

	TestEqual(TEXT("Duplicate callback rejected"), P->AwardRaceCredits(Race, B), EDS2RewardResult::AlreadyRewarded);
	TestEqual(TEXT("Rebuilt result screen rejected after restart"), Launch(Slot)->AwardRaceCredits(Race, B), EDS2RewardResult::AlreadyRewarded);
	TestEqual(TEXT("Balance unchanged by duplicates"), Launch(Slot)->GetCredits(), AfterFirst);

	// A second, different run of the same event pays again, without the first-completion bonus.
	UDS2PlayerProfileSubsystem* P2 = Launch(Slot);
	TestEqual(TEXT("New run pays"), P2->AwardRaceCredits(MakeRace("evt_once", 2, 4), B), EDS2RewardResult::Awarded);
	TestEqual(TEXT("No second first-completion bonus"), B.FirstCompletionBonus, 0);

	// Invalid reports never pay.
	const int32 Before = P2->GetCredits();
	TestEqual(TEXT("Online race"), P2->AwardRaceCredits(MakeRace("evt_x", 1, 4, true, false), B), EDS2RewardResult::NotSinglePlayer);
	TestEqual(TEXT("DNF / map opened only"), P2->AwardRaceCredits(MakeRace("evt_x", 0, 4, false, true), B), EDS2RewardResult::NotCompleted);
	TestEqual(TEXT("No event id"), P2->AwardRaceCredits(MakeRace(NAME_None, 1, 4), B), EDS2RewardResult::InvalidEvent);
	FDS2RaceRewardRequest NoId = MakeRace("evt_x", 1, 4);
	NoId.RaceInstanceId.Invalidate();
	TestEqual(TEXT("No race instance id"), P2->AwardRaceCredits(NoId, B), EDS2RewardResult::InvalidRaceInstance);
	TestEqual(TEXT("Rejected reports pay nothing"), P2->GetCredits(), Before);

	FDS2EventRecord Rec;
	TestTrue(TEXT("Event record saved"), Launch(Slot)->GetEventRecord("evt_once", Rec));
	TestEqual(TEXT("Completed twice"), Rec.TimesCompleted, 2);
	TestEqual(TEXT("Best time saved"), Rec.BestTimeSeconds, 95.5f);
	TestTrue(TEXT("Event marked completed"), Launch(Slot)->HasCompletedEvent("evt_once"));
	return true;
}

// ------------------------------------------------------------------------------------------------
DS2_ECON_TEST(FDS2EconRewardTableTest, "RewardTableByDifficulty")
bool FDS2EconRewardTableTest::RunTest(const FString&)
{
	using namespace DS2EconomyTest;
	const UDS2EconomySettings& S = *GetDefault<UDS2EconomySettings>();
	FDS2RaceRewardRequest R = MakeRace("evt_table", 1, 4);
	int32 Previous = -1;
	for (const EDS2EventDifficulty D : { EDS2EventDifficulty::Easy, EDS2EventDifficulty::Normal, EDS2EventDifficulty::Hard, EDS2EventDifficulty::Expert })
	{
		R.Difficulty = D;
		const int32 Win = UDS2EconomySettings::ComputeReward(S, R, false).TotalCredits;
		TestTrue(FString::Printf(TEXT("%s win pays more than the easier difficulty"), *UEnum::GetValueAsString(D)), Win > Previous);
		Previous = Win;
	}
	R.Difficulty = EDS2EventDifficulty::Normal;
	R.FinishPosition = 1;
	const int32 First = UDS2EconomySettings::ComputeReward(S, R, false).TotalCredits;
	R.FinishPosition = 4;
	const int32 Fourth = UDS2EconomySettings::ComputeReward(S, R, false).TotalCredits;
	TestTrue(TEXT("1st pays more than 4th"), First > Fourth);
	TestTrue(TEXT("Finishing always pays something"), Fourth > 0);
	R.bCompleted = false;
	TestEqual(TEXT("DNF pays 0"), UDS2EconomySettings::ComputeReward(S, R, true).TotalCredits, 0);
	return true;
}

// ------------------------------------------------------------------------------------------------
DS2_ECON_TEST(FDS2EconNameTest, "PlayerNamePersistence")
bool FDS2EconNameTest::RunTest(const FString&)
{
	using namespace DS2EconomyTest;
	FSlot Slot(TEXT("Name"));
	UDS2PlayerProfileSubsystem* P = Launch(Slot);
	TestEqual(TEXT("Too short"), P->SetPlayerName(TEXT("ab")), EDS2NameResult::TooShort);
	TestEqual(TEXT("Too long"), P->SetPlayerName(TEXT("abcdefghijklmnopq")), EDS2NameResult::TooLong);
	TestEqual(TEXT("Bad characters"), P->SetPlayerName(TEXT("<script>")), EDS2NameResult::InvalidCharacters);
	TestFalse(TEXT("Still no name after rejects"), P->HasPlayerName());
	TestEqual(TEXT("Valid name"), P->SetPlayerName(TEXT("  Neo   Drift_01 ")), EDS2NameResult::Success);
	TestEqual(TEXT("Whitespace cleaned"), P->GetPlayerName(), FString(TEXT("Neo Drift_01")));
	UDS2PlayerProfileSubsystem* Next = Launch(Slot);
	TestTrue(TEXT("Name present after restart (no prompt)"), Next->HasPlayerName());
	TestEqual(TEXT("Same name after restart"), Next->GetPlayerName(), FString(TEXT("Neo Drift_01")));
	return true;
}

// ------------------------------------------------------------------------------------------------
DS2_ECON_TEST(FDS2EconCorruptSaveTest, "UnreadableSaveIsBackedUpNotLost")
bool FDS2EconCorruptSaveTest::RunTest(const FString&)
{
	using namespace DS2EconomyTest;
	FSlot Slot(TEXT("Corrupt"));
	// Bytes like these used to hit a fatal assert inside the engine's SaveGame deserializer (FName length).
	TArray<uint8> Garbage;
	for (int32 i = 0; i < 64; ++i) Garbage.Add(static_cast<uint8>((i * 37 + 11) & 0xFF));
	TestTrue(TEXT("Write unreadable bytes"), UGameplayStatics::SaveDataToSlot(Garbage, Slot.Name, 0));

	AddExpectedError(TEXT("integrity check"), EAutomationExpectedErrorFlags::Contains, 0);
	AddExpectedError(TEXT("could not be read"), EAutomationExpectedErrorFlags::Contains, 0);
	UDS2PlayerProfileSubsystem* P = Launch(Slot);
	TestTrue(TEXT("Game still gets a usable profile"), P->IsProfileReady());

	const FString SaveDir = FPaths::ProjectSavedDir() / TEXT("SaveGames");
	TArray<FString> Backups;
	IFileManager::Get().FindFiles(Backups, *(SaveDir / (Slot.Name + TEXT("_unreadable_*.sav"))), true, false);
	TestTrue(TEXT("Unreadable save backed up before a new profile was written"), Backups.Num() > 0);
	for (const FString& File : Backups)
	{
		TArray<uint8> Copy;
		UGameplayStatics::LoadDataFromSlot(Copy, FPaths::GetBaseFilename(File), 0);
		TestTrue(TEXT("Backup holds the original bytes"), Copy == Garbage);
		IFileManager::Get().Delete(*(SaveDir / File));
	}
	return true;
}

// ------------------------------------------------------------------------------------------------
DS2_ECON_TEST(FDS2EconCatalogTest, "CatalogPricesAndDriftTuning")
bool FDS2EconCatalogTest::RunTest(const FString&)
{
	using namespace DS2EconomyTest;
	UGameInstance* GI = NewObject<UGameInstance>(GEngine);
	GI->Init();
	const UDS2CatalogSubsystem* Catalog = GI->GetSubsystem<UDS2CatalogSubsystem>();
	if (!TestNotNull(TEXT("Catalog"), Catalog))
	{
		GI->Shutdown();
		return false;
	}
	const TArray<FDS2VehicleDefinition> Garage = Catalog->GetGarageVehicles();
	const FName Ladder[] = { "tyae8", "ebcollector", "opamp", "toxec", "kerosene", "mks7" };
	TestEqual(TEXT("Garage shows the six DS2 cars"), Garage.Num(), 6);
	TestEqual(TEXT("Starter car is the TYAE8"), Catalog->GetStarterVehicleId(), FName("tyae8"));
	int32 LastPrice = -1;
	float LastPerf = -1.0f;
	for (int32 i = 0; i < Garage.Num() && i < UE_ARRAY_COUNT(Ladder); ++i)
	{
		const FDS2VehicleDefinition& V = Garage[i];
		TestEqual(FString::Printf(TEXT("Garage slot %d"), i), V.VehicleId, Ladder[i]);
		TestTrue(FString::Printf(TEXT("%s price climbs the ladder"), *V.VehicleId.ToString()), V.PurchasePrice > LastPrice);
		TestTrue(FString::Printf(TEXT("%s performance climbs the ladder"), *V.VehicleId.ToString()), V.GetPerformanceIndex() > LastPerf);
		TestFalse(FString::Printf(TEXT("%s is a drift setup (no grip snap)"), *V.VehicleId.ToString()), V.bGripMode);
		TestTrue(FString::Printf(TEXT("%s top speed keeps drifting controllable (<= 280)"), *V.VehicleId.ToString()), V.MaxSpeedKMH <= 280.0f);
		TestTrue(FString::Printf(TEXT("%s traction stays loose (<= 0.012)"), *V.VehicleId.ToString()), V.Traction <= 0.012f);
		if (i > 0)
		{
			TestTrue(FString::Printf(TEXT("%s is for sale"), *V.VehicleId.ToString()), V.bPurchasable && V.PurchasePrice > 0);
		}
		LastPrice = V.PurchasePrice;
		LastPerf = V.GetPerformanceIndex();
	}
	TestFalse(TEXT("Demo car 'gt' is not ownable"), Catalog->IsOwnableVehicleId(FName("gt")));
	TestTrue(TEXT("'mks7' is ownable"), Catalog->IsOwnableVehicleId(FName("mks7")));
	GI->Shutdown();
	return true;
}

// ------------------------------------------------------------------------------------------------
DS2_ECON_TEST(FDS2EconBackupRestoreTest, "DamagedSaveRestoredFromBackup")
bool FDS2EconBackupRestoreTest::RunTest(const FString&)
{
	using namespace DS2EconomyTest;
	FSlot Slot(TEXT("BackupRestore"));
	UDS2PlayerProfileSubsystem* P = Launch(Slot);
	P->PurchaseVehicle(Cheap);
	P->SetPlayerName(TEXT("Backup Bob"));
	const int32 Credits = P->GetCredits();

	// Simulate a write torn by a crash / power loss: the main file is cut in half.
	TArray<uint8> Main;
	TestTrue(TEXT("Read main slot"), UGameplayStatics::LoadDataFromSlot(Main, Slot.Name, 0));
	Main.SetNum(Main.Num() / 2);
	UGameplayStatics::SaveDataToSlot(Main, Slot.Name, 0);

	AddExpectedError(TEXT("integrity check"), EAutomationExpectedErrorFlags::Contains, 0);
	UDS2PlayerProfileSubsystem* After = Launch(Slot);
	TestFalse(TEXT("Not treated as a new profile"), After->WasCreatedThisSession());
	TestEqual(TEXT("Credits restored"), After->GetCredits(), Credits);
	TestTrue(TEXT("Bought car restored"), After->IsVehicleOwned(Cheap));
	TestEqual(TEXT("Name restored"), After->GetPlayerName(), FString(TEXT("Backup Bob")));
	TestEqual(TEXT("Main slot repaired: next launch reads it cleanly"), Launch(Slot)->GetCredits(), Credits);

	const FString SaveDir = FPaths::ProjectSavedDir() / TEXT("SaveGames");
	TArray<FString> Damaged;
	IFileManager::Get().FindFiles(Damaged, *(SaveDir / (Slot.Name + TEXT("_unreadable_*.sav"))), true, false);
	for (const FString& File : Damaged) IFileManager::Get().Delete(*(SaveDir / File));
	return true;
}

#undef DS2_ECON_TEST

#endif // WITH_DEV_AUTOMATION_TESTS
