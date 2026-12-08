#if WITH_DEV_AUTOMATION_TESTS

#include "CoreMinimal.h"
#include "DS2CatalogSubsystem.h"
#include "DS2EconomyTypes.h"
#include "DS2PlayerProfileSubsystem.h"
#include "DS2TimedEventTypes.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"

/**
 * DS2 Phase 2: timed checkpoint event.
 *
 * No mock tuning: every test reads the shipped DA_DS2TimedEvents (difficulty speeds, buffers, laps) and the real
 * main_circuit route as the race builds it (lap length measured in the live map, gates every ~70 m exactly as
 * ADS2RaceGameMode::EnsureRoute generates them). Rewards go through the real profile subsystem, real vehicle
 * catalog and the economy settings in DefaultGame.ini, against a test-only save slot.
 *
 * FDS2CheckpointClock is the same object ADS2RaceGameMode drives from gate entries in the running game.
 */
namespace DS2TimedTest
{
	static const FName Track("main_circuit");

	struct FRoute
	{
		TArray<float> SegmentsCm;
		int32 Laps = 0;
		float LapCm = 0.0f;
	};

	/** main_circuit exactly as the race builds it from the AI spline: N = clamp(round(L / 70 m), 8, 48) evenly spaced gates. */
	static bool RealRoute(FAutomationTestBase& T, FRoute& Out)
	{
		const UDS2TimedEventCatalog* Cat = UDS2TimedEventCatalog::Get();
		const FDS2TimedTrackTuning* Tuning = Cat->FindTrack(Track);
		if (!T.TestNotNull(TEXT("main_circuit timed tuning in DA_DS2TimedEvents"), Tuning)) return false;
		if (!T.TestTrue(TEXT("Measured lap length recorded from the live map"), Tuning->MeasuredLapLengthMeters > 500.0f)) return false;
		Out.LapCm = Tuning->MeasuredLapLengthMeters * 100.0f;
		const int32 N = FMath::Clamp(FMath::RoundToInt(Out.LapCm / 7000.0f), 8, 48);
		Out.SegmentsCm.Init(Out.LapCm / N, N);
		Out.Laps = Tuning->Laps;
		return true;
	}

	static bool MakeClock(FAutomationTestBase& T, EDS2EventDifficulty D, FDS2CheckpointClock& Clock, FRoute& Route, TArray<float>& Seconds, float& Start)
	{
		if (!RealRoute(T, Route)) return false;
		const FDS2TimedDifficultyTuning* Tuning = UDS2TimedEventCatalog::Get()->FindDifficulty(D);
		if (!T.TestNotNull(TEXT("Difficulty tuning"), Tuning)) return false;
		UDS2TimedEventCatalog::ComputeClockBudget(Route.SegmentsCm, 0.0f, *Tuning, Seconds, Start);
		return T.TestTrue(TEXT("Clock configures"), Clock.Configure(Route.SegmentsCm.Num(), Route.Laps, Seconds, Start));
	}

	/** Drives the whole run in order at a constant average speed. Returns the result of the last gate entered. */
	static EDS2GateResult DriveRun(FDS2CheckpointClock& Clock, const FRoute& Route, float SpeedKmh, float& OutTime)
	{
		const float CmPerS = SpeedKmh * 100000.0f / 3600.0f;
		const int32 N = Route.SegmentsCm.Num();
		float Time = 0.0f;
		float Bonus = 0.0f;
		EDS2GateResult Last = EDS2GateResult::NotRunning;
		for (int32 Lap = 0; Lap < Route.Laps; ++Lap)
		{
			for (int32 k = 1; k <= N; ++k)
			{
				const int32 Gate = k % N;
				Time += Route.SegmentsCm[(Gate - 1 + N) % N] / CmPerS;
				if (Clock.UpdateExpiry(Time)) { OutTime = Time; return EDS2GateResult::TimeExpired; }
				Last = Clock.OnGateEntered(Gate, Time, true, Bonus);
				if (Last != EDS2GateResult::Accepted) { OutTime = Time; return Last; }
			}
		}
		OutTime = Time;
		return Last;
	}

	struct FSlot
	{
		FString Name;
		explicit FSlot(const TCHAR* TestName) : Name(FString::Printf(TEXT("DS2_TimedTest_%s"), TestName)) { Delete(); }
		~FSlot() { Delete(); }
		void Delete() const
		{
			UGameplayStatics::DeleteGameInSlot(Name, UDS2PlayerProfileSubsystem::UserIndex);
			UGameplayStatics::DeleteGameInSlot(Name + TEXT("_backup"), UDS2PlayerProfileSubsystem::UserIndex);
		}
	};

	/** A game launch with the REAL vehicle catalog (DA_VehicleCatalog) on a test slot. */
	static UDS2PlayerProfileSubsystem* Launch(const FSlot& Slot)
	{
		UGameInstance* GI = NewObject<UGameInstance>(GEngine);
		GI->Init();
		const UDS2CatalogSubsystem* Catalog = GI->GetSubsystem<UDS2CatalogSubsystem>();
		UDS2PlayerProfileSubsystem* P = NewObject<UDS2PlayerProfileSubsystem>(NewObject<UGameInstance>(GEngine));
		P->InitializeForTesting(Catalog ? Catalog->GetAllVehicles() : TArray<FDS2VehicleDefinition>(), Slot.Name);
		GI->Shutdown();
		return P;
	}
}

#define DS2_TIMED_TEST(Class, Name) \
	IMPLEMENT_SIMPLE_AUTOMATION_TEST(Class, "DS2.Timed." Name, EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

DS2_TIMED_TEST(FDS2TimedTuningTest, "DifficultyTuningFromRealTrack")
bool FDS2TimedTuningTest::RunTest(const FString&)
{
	using namespace DS2TimedTest;
	const UDS2TimedEventCatalog* Cat = UDS2TimedEventCatalog::Get();
	TestTrue(TEXT("DA_DS2TimedEvents is loaded (not the code fallback)"), Cat != GetDefault<UDS2TimedEventCatalog>());
	TestTrue(TEXT("Countdown is configured"), Cat->CountdownSeconds >= 1.0f);
	TestTrue(TEXT("main_circuit offers the timed event"), Cat->IsTrackEnabled(Track));

	FRoute Route;
	if (!RealRoute(*this, Route)) return false;
	float LastTotal = TNumericLimits<float>::Max();
	float LastSpeed = 0.0f;
	for (const EDS2EventDifficulty D : UDS2TimedEventCatalog::GetOfferedDifficulties())
	{
		const FDS2TimedDifficultyTuning* Tuning = Cat->FindDifficulty(D);
		if (!TestNotNull(*FString::Printf(TEXT("%s tuning"), *UDS2TimedEventCatalog::GetDifficultyLabel(D).ToString()), Tuning)) continue;
		TArray<float> Seconds;
		float Start = 0.0f;
		UDS2TimedEventCatalog::ComputeClockBudget(Route.SegmentsCm, 0.0f, *Tuning, Seconds, Start);
		float Lap = 0.0f;
		for (float S : Seconds) Lap += S;
		const float Total = Start + Lap * Route.Laps - Seconds[0];
		const FString L = UDS2TimedEventCatalog::GetDifficultyLabel(D).ToString();
		// The budget is the real distance at the reference speed: check it independently.
		const float Expected = (Route.LapCm * Route.Laps / 100.0f) / (Tuning->ReferenceSpeedKmh / 3.6f) + Tuning->StartBufferSeconds;
		TestTrue(*FString::Printf(TEXT("%s budget %.1fs matches %.0f m at %.0f km/h (+buffer)"), *L, Total, Route.LapCm * Route.Laps / 100.0f, Tuning->ReferenceSpeedKmh),
			FMath::IsNearlyEqual(Total, Expected, 0.05f));
		TestTrue(*FString::Printf(TEXT("%s is harder than the previous difficulty"), *L), Total < LastTotal && Tuning->ReferenceSpeedKmh > LastSpeed);
		TestTrue(*FString::Printf(TEXT("%s reference pace stays below the starter car's top speed"), *L), Tuning->ReferenceSpeedKmh < 240.0f * 0.6f);
		AddInfo(FString::Printf(TEXT("%s: %.0f km/h, start %.1fs, +%.2fs per checkpoint, %.1fs for %d laps of %.0f m"),
			*L, Tuning->ReferenceSpeedKmh, Start, Seconds[1], Total, Route.Laps, Route.LapCm / 100.0f));
		LastTotal = Total;
		LastSpeed = Tuning->ReferenceSpeedKmh;
	}
	return true;
}

DS2_TIMED_TEST(FDS2TimedDuplicateTest, "DuplicateCheckpointPrevention")
bool FDS2TimedDuplicateTest::RunTest(const FString&)
{
	using namespace DS2TimedTest;
	FDS2CheckpointClock Clock;
	FRoute Route;
	TArray<float> Seconds;
	float Start = 0.0f;
	if (!MakeClock(*this, EDS2EventDifficulty::Normal, Clock, Route, Seconds, Start)) return false;

	float Bonus = 0.0f;
	TestEqual(TEXT("Gates before GO do nothing"), Clock.OnGateEntered(1, 0.0f, true, Bonus), EDS2GateResult::NotRunning);
	Clock.Start(0.0f);
	TestEqual(TEXT("Crossing the start line at GO is not a checkpoint"), Clock.OnGateEntered(0, 0.5f, true, Bonus), EDS2GateResult::OutOfOrder);
	TestEqual(TEXT("No time for it"), Bonus, 0.0f);

	TestEqual(TEXT("Checkpoint 1 accepted"), Clock.OnGateEntered(1, 3.0f, true, Bonus), EDS2GateResult::Accepted);
	TestEqual(TEXT("Checkpoint 1 adds the time for segment 1"), Bonus, Seconds[1]);
	const float DeadlineAfter1 = Clock.GetDeadline();

	// Driving back through the same gate (or sitting on its edge) must never add time again.
	for (int32 i = 0; i < 5; ++i)
	{
		TestEqual(TEXT("Checkpoint 1 again is a duplicate"), Clock.OnGateEntered(1, 4.0f + i, true, Bonus), EDS2GateResult::Duplicate);
		TestEqual(TEXT("Duplicate adds nothing"), Bonus, 0.0f);
	}
	TestEqual(TEXT("Deadline unchanged by duplicates"), Clock.GetDeadline(), DeadlineAfter1);
	TestEqual(TEXT("Duplicates counted"), Clock.GetDuplicateCount(), 5);
	TestEqual(TEXT("Still 1 checkpoint cleared"), Clock.GetGatesCleared(), 1);

	TestEqual(TEXT("Skipping checkpoint 2 (cutting to 3) is rejected"), Clock.OnGateEntered(3, 10.0f, true, Bonus), EDS2GateResult::OutOfOrder);
	TestEqual(TEXT("Driving checkpoint 2 backwards is rejected"), Clock.OnGateEntered(2, 11.0f, false, Bonus), EDS2GateResult::WrongWay);
	TestEqual(TEXT("No time for rejected gates"), Clock.GetDeadline(), DeadlineAfter1);
	TestEqual(TEXT("Checkpoint 2 forwards is accepted"), Clock.OnGateEntered(2, 12.0f, true, Bonus), EDS2GateResult::Accepted);
	TestEqual(TEXT("Next is 3"), Clock.GetNextGate(), 3);

	// A gate is credited once per lap: the same gate on lap 2 is a new checkpoint.
	const int32 N = Route.SegmentsCm.Num();
	float T = 12.0f;
	for (int32 g = 3; g < N; ++g) { T += 1.0f; Clock.OnGateEntered(g, T, true, Bonus); }
	TestEqual(TEXT("Start/finish closes lap 1"), Clock.OnGateEntered(0, T + 1.0f, true, Bonus), Route.Laps > 1 ? EDS2GateResult::Accepted : EDS2GateResult::Finished);
	if (Route.Laps > 1)
	{
		TestEqual(TEXT("Start/finish again on lap 2 is a duplicate"), Clock.OnGateEntered(0, T + 2.0f, true, Bonus), EDS2GateResult::Duplicate);
		TestEqual(TEXT("Checkpoint 1 on lap 2 counts"), Clock.OnGateEntered(1, T + 3.0f, true, Bonus), EDS2GateResult::Accepted);
		TestEqual(TEXT("Lap 2"), Clock.GetLap(), 2);
	}
	return true;
}

DS2_TIMED_TEST(FDS2TimedExpiryTest, "TimeExpirationFailsTheRun")
bool FDS2TimedExpiryTest::RunTest(const FString&)
{
	using namespace DS2TimedTest;
	FSlot Slot(TEXT("Expiry"));
	UDS2PlayerProfileSubsystem* Profile = Launch(Slot);
	const int32 CreditsBefore = Profile->GetCredits();

	FDS2CheckpointClock Clock;
	FRoute Route;
	TArray<float> Seconds;
	float Start = 0.0f;
	if (!MakeClock(*this, EDS2EventDifficulty::Hard, Clock, Route, Seconds, Start)) return false;
	Clock.Start(0.0f);

	float Bonus = 0.0f;
	TestEqual(TEXT("First checkpoint in time"), Clock.OnGateEntered(1, Start * 0.5f, true, Bonus), EDS2GateResult::Accepted);
	const float Deadline = Clock.GetDeadline();
	TestFalse(TEXT("Not expired just before the deadline"), Clock.UpdateExpiry(Deadline - 0.01f));
	TestTrue(TEXT("Remaining time counts down"), FMath::IsNearlyEqual(Clock.GetRemaining(Deadline - 1.0f), 1.0f, 0.001f));
	TestTrue(TEXT("Expires at the deadline"), Clock.UpdateExpiry(Deadline));
	TestFalse(TEXT("Expiry fires exactly once"), Clock.UpdateExpiry(Deadline + 5.0f));
	TestEqual(TEXT("Outcome"), Clock.GetOutcome(), EDS2TimedOutcome::TimeExpired);
	TestEqual(TEXT("0 s left"), Clock.GetRemaining(Deadline + 5.0f), 0.0f);
	TestEqual(TEXT("A checkpoint after time up does nothing"), Clock.OnGateEntered(2, Deadline + 1.0f, true, Bonus), EDS2GateResult::TimeExpired);
	TestEqual(TEXT("...and adds no time"), Bonus, 0.0f);

	// A late car that reaches a gate in the same tick the clock ran out is still too late.
	FDS2CheckpointClock Late;
	Late.Configure(Route.SegmentsCm.Num(), Route.Laps, Seconds, Start);
	Late.Start(0.0f);
	TestEqual(TEXT("Gate at exactly 0.00 left is too late"), Late.OnGateEntered(1, Start, true, Bonus), EDS2GateResult::TimeExpired);

	// Driving the whole run slower than the Hard pace runs out of time before the finish.
	FDS2CheckpointClock Slow;
	Slow.Configure(Route.SegmentsCm.Num(), Route.Laps, Seconds, Start);
	Slow.Start(0.0f);
	float EndTime = 0.0f;
	const float HardKmh = UDS2TimedEventCatalog::Get()->FindDifficulty(EDS2EventDifficulty::Hard)->ReferenceSpeedKmh;
	TestEqual(TEXT("Too slow for Hard: time up"), DriveRun(Slow, Route, HardKmh * 0.85f, EndTime), EDS2GateResult::TimeExpired);
	TestTrue(TEXT("Expired before every checkpoint was cleared"), Slow.GetGatesCleared() < Slow.GetTotalGatesToClear());

	// The failed run is reported and pays nothing.
	const FDS2RaceRewardRequest Req = Clock.MakeRewardRequest(Track, EDS2EventDifficulty::Hard, FGuid::NewGuid(), Profile->GetSelectedVehicleId());
	TestFalse(TEXT("Expired run is not completed"), Req.bCompleted);
	FDS2RaceRewardBreakdown Out;
	TestEqual(TEXT("No reward for a failed run"), Profile->AwardRaceCredits(Req, Out), EDS2RewardResult::NotCompleted);
	TestEqual(TEXT("Credits unchanged"), Profile->GetCredits(), CreditsBefore);
	TestFalse(TEXT("A failed run sets no record"), Profile->HasCompletedEvent(Req.EventId));
	return true;
}

DS2_TIMED_TEST(FDS2TimedCompletionTest, "LegitimateCompletion")
bool FDS2TimedCompletionTest::RunTest(const FString&)
{
	using namespace DS2TimedTest;
	for (const EDS2EventDifficulty D : UDS2TimedEventCatalog::GetOfferedDifficulties())
	{
		const FString L = UDS2TimedEventCatalog::GetDifficultyLabel(D).ToString();
		FDS2CheckpointClock Clock;
		FRoute Route;
		TArray<float> Seconds;
		float Start = 0.0f;
		if (!MakeClock(*this, D, Clock, Route, Seconds, Start)) return false;
		Clock.Start(0.0f);
		const float Kmh = UDS2TimedEventCatalog::Get()->FindDifficulty(D)->ReferenceSpeedKmh;
		float EndTime = 0.0f;
		// A driver averaging the reference pace finishes with the start buffer still on the clock.
		TestEqual(*FString::Printf(TEXT("%s at the reference pace finishes"), *L), DriveRun(Clock, Route, Kmh, EndTime), EDS2GateResult::Finished);
		TestTrue(*FString::Printf(TEXT("%s finished"), *L), Clock.IsFinished());
		TestEqual(*FString::Printf(TEXT("%s cleared every checkpoint"), *L), Clock.GetGatesCleared(), Clock.GetTotalGatesToClear());
		TestEqual(*FString::Printf(TEXT("%s lap count"), *L), Clock.GetLap(), Route.Laps);
		TestTrue(*FString::Printf(TEXT("%s time left %.2fs equals the start buffer"), *L, Clock.GetRemainingAtEnd()),
			FMath::IsNearlyEqual(Clock.GetRemainingAtEnd(), UDS2TimedEventCatalog::Get()->FindDifficulty(D)->StartBufferSeconds, 0.05f));
		TestTrue(*FString::Printf(TEXT("%s finish time recorded"), *L), FMath::IsNearlyEqual(Clock.GetFinishRaceTime(), EndTime));
		TestTrue(*FString::Printf(TEXT("%s best lap recorded"), *L), Clock.GetBestLapSeconds() > 0.0f);
		float Bonus = 0.0f;
		TestEqual(*FString::Printf(TEXT("%s: gates after the finish do nothing"), *L), Clock.OnGateEntered(1, EndTime + 1.0f, true, Bonus), EDS2GateResult::AlreadyFinished);
		TestFalse(*FString::Printf(TEXT("%s: a finished run never expires"), *L), Clock.UpdateExpiry(EndTime + 10000.0f));
		const FDS2RaceRewardRequest Req = Clock.MakeRewardRequest(Track, D, FGuid::NewGuid(), FName("tyae8"));
		TestTrue(*FString::Printf(TEXT("%s request is a completed solo run"), *L), Req.bCompleted && Req.bSinglePlayer && Req.NumRacers == 1 && Req.FinishPosition == 1);
		TestEqual(*FString::Printf(TEXT("%s event id"), *L), Req.EventId, UDS2TimedEventCatalog::MakeEventId(Track, D));
	}
	return true;
}

DS2_TIMED_TEST(FDS2TimedRewardOnceTest, "RewardExactlyOnceAndRecordPersists")
bool FDS2TimedRewardOnceTest::RunTest(const FString&)
{
	using namespace DS2TimedTest;
	FSlot Slot(TEXT("RewardOnce"));
	const UDS2EconomySettings* Econ = GetDefault<UDS2EconomySettings>();
	const FDS2DifficultyRewardTable* Table = Econ->FindTable(EDS2EventDifficulty::Normal);
	if (!TestNotNull(TEXT("Medium reward table in DS2 Economy settings"), Table)) return false;
	const float Mult = Econ->GetEventMultiplier(UDS2TimedEventCatalog::MakeEventId(Track, EDS2EventDifficulty::Normal));
	const int32 ClearPay = FMath::RoundToInt(Table->SoloClockReward * Mult);

	UDS2PlayerProfileSubsystem* Profile = Launch(Slot);
	const int32 Start = Profile->GetCredits();

	auto Run = [this](float Kmh, FDS2CheckpointClock& Clock)
	{
		FRoute Route; TArray<float> Seconds; float S = 0.0f;
		MakeClock(*this, EDS2EventDifficulty::Normal, Clock, Route, Seconds, S);
		Clock.Start(0.0f);
		float End = 0.0f;
		return DriveRun(Clock, Route, Kmh, End);
	};
	const float Kmh = UDS2TimedEventCatalog::Get()->FindDifficulty(EDS2EventDifficulty::Normal)->ReferenceSpeedKmh;

	FDS2CheckpointClock First;
	TestEqual(TEXT("First run finishes"), Run(Kmh, First), EDS2GateResult::Finished);
	const FGuid RunId = FGuid::NewGuid();
	const FDS2RaceRewardRequest Req = First.MakeRewardRequest(Track, EDS2EventDifficulty::Normal, RunId, Profile->GetSelectedVehicleId());
	FDS2RaceRewardBreakdown Out;
	TestEqual(TEXT("Finished run is paid"), Profile->AwardRaceCredits(Req, Out), EDS2RewardResult::Awarded);
	TestEqual(TEXT("Paid the solo-clock reward + first clear bonus"), Out.TotalCredits, ClearPay + FMath::RoundToInt(Table->FirstCompletionBonus * Mult));
	TestTrue(TEXT("First finish is a personal record"), Out.bNewBestTime);
	const int32 AfterFirst = Profile->GetCredits();
	TestEqual(TEXT("Balance"), AfterFirst, Start + Out.TotalCredits);

	// The same run reported again (results screen rebuilt, duplicate callback) pays nothing.
	TestEqual(TEXT("Same run again: AlreadyRewarded"), Profile->AwardRaceCredits(Req, Out), EDS2RewardResult::AlreadyRewarded);
	TestEqual(TEXT("Balance unchanged"), Profile->GetCredits(), AfterFirst);

	// ...also after a restart.
	UDS2PlayerProfileSubsystem* Relaunched = Launch(Slot);
	TestEqual(TEXT("Relaunch: same run still AlreadyRewarded"), Relaunched->AwardRaceCredits(Req, Out), EDS2RewardResult::AlreadyRewarded);
	TestEqual(TEXT("Relaunch: balance persisted"), Relaunched->GetCredits(), AfterFirst);
	FDS2EventRecord Rec;
	TestTrue(TEXT("Relaunch: record persisted"), Relaunched->GetEventRecord(Req.EventId, Rec));
	TestTrue(TEXT("Record holds the finish time"), FMath::IsNearlyEqual(Rec.BestTimeSeconds, First.GetFinishRaceTime(), 0.001f));

	// A new, slower run pays the clear reward (no bonus) and keeps the faster record.
	FDS2CheckpointClock Second;
	TestEqual(TEXT("Second run finishes"), Run(Kmh * 1.0f + 0.0f, Second), EDS2GateResult::Finished);
	FDS2RaceRewardRequest Req2 = Second.MakeRewardRequest(Track, EDS2EventDifficulty::Normal, FGuid::NewGuid(), Relaunched->GetSelectedVehicleId());
	Req2.FinishTimeSeconds += 2.0f; // two seconds slower than the record
	TestEqual(TEXT("Second run paid"), Relaunched->AwardRaceCredits(Req2, Out), EDS2RewardResult::Awarded);
	TestEqual(TEXT("No repeat first-clear bonus"), Out.TotalCredits, ClearPay);
	TestFalse(TEXT("Slower run is not a record"), Out.bNewBestTime);
	Relaunched->GetEventRecord(Req.EventId, Rec);
	TestTrue(TEXT("Record kept"), FMath::IsNearlyEqual(Rec.BestTimeSeconds, First.GetFinishRaceTime(), 0.001f));
	TestEqual(TEXT("Completed twice"), Rec.TimesCompleted, 2);

	// A faster run sets a new record that survives a restart.
	FDS2CheckpointClock Third;
	TestEqual(TEXT("Faster run finishes"), Run(Kmh * 1.15f, Third), EDS2GateResult::Finished);
	const FDS2RaceRewardRequest Req3 = Third.MakeRewardRequest(Track, EDS2EventDifficulty::Normal, FGuid::NewGuid(), Relaunched->GetSelectedVehicleId());
	TestEqual(TEXT("Faster run paid"), Relaunched->AwardRaceCredits(Req3, Out), EDS2RewardResult::Awarded);
	TestTrue(TEXT("Faster run is a record"), Out.bNewBestTime);
	UDS2PlayerProfileSubsystem* Third2 = Launch(Slot);
	Third2->GetEventRecord(Req.EventId, Rec);
	TestTrue(TEXT("New record persisted"), FMath::IsNearlyEqual(Rec.BestTimeSeconds, Third.GetFinishRaceTime(), 0.001f));
	TestEqual(TEXT("Final balance"), Third2->GetCredits(), AfterFirst + 2 * ClearPay);

	// Each difficulty is its own event and record.
	TestNotEqual(TEXT("Easy and Medium are separate events"), UDS2TimedEventCatalog::MakeEventId(Track, EDS2EventDifficulty::Easy), Req.EventId);
	TestFalse(TEXT("No Easy record yet"), Third2->HasCompletedEvent(UDS2TimedEventCatalog::MakeEventId(Track, EDS2EventDifficulty::Easy)));
	return true;
}

DS2_TIMED_TEST(FDS2TimedIdsTest, "EventIdsAndDifficultyNames")
bool FDS2TimedIdsTest::RunTest(const FString&)
{
	TestEqual(TEXT("Easy id"), UDS2TimedEventCatalog::MakeEventId("main_circuit", EDS2EventDifficulty::Easy), FName("timed_main_circuit_easy"));
	TestEqual(TEXT("Medium id"), UDS2TimedEventCatalog::MakeEventId("main_circuit", EDS2EventDifficulty::Normal), FName("timed_main_circuit_medium"));
	TestEqual(TEXT("Hard id"), UDS2TimedEventCatalog::MakeEventId("main_circuit", EDS2EventDifficulty::Hard), FName("timed_main_circuit_hard"));
	EDS2EventDifficulty D = EDS2EventDifficulty::Expert;
	TestTrue(TEXT("Medium parses"), UDS2TimedEventCatalog::ParseDifficulty(TEXT("medium"), D) && D == EDS2EventDifficulty::Normal);
	TestTrue(TEXT("Normal parses"), UDS2TimedEventCatalog::ParseDifficulty(TEXT("Normal"), D) && D == EDS2EventDifficulty::Normal);
	TestTrue(TEXT("Hard parses"), UDS2TimedEventCatalog::ParseDifficulty(TEXT("HARD"), D) && D == EDS2EventDifficulty::Hard);
	TestFalse(TEXT("Junk does not parse"), UDS2TimedEventCatalog::ParseDifficulty(TEXT("insane"), D));
	TestEqual(TEXT("Three difficulties offered"), UDS2TimedEventCatalog::GetOfferedDifficulties().Num(), 3);
	FDS2CheckpointClock Bad;
	TestFalse(TEXT("A one-gate route is refused"), Bad.Configure(1, 1, { 5.0f }, 10.0f));
	TestFalse(TEXT("Segment count must match gates"), Bad.Configure(3, 1, { 5.0f, 5.0f }, 10.0f));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
