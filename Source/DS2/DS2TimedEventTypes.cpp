#include "DS2TimedEventTypes.h"

#include "Misc/ConfigCacheIni.h"
#include "UObject/SoftObjectPath.h"

#define LOCTEXT_NAMESPACE "DS2Timed"

namespace DS2Timed
{
	static const TCHAR* DefaultCatalogPath = TEXT("/Game/DS2/Data/DA_DS2TimedEvents.DA_DS2TimedEvents");
}

// ============================================================ catalog

UDS2TimedEventCatalog::UDS2TimedEventCatalog()
{
	// Fallback values only (used when DA_DS2TimedEvents is missing). The asset holds the tuned numbers.
	auto AddDifficulty = [this](EDS2EventDifficulty D, float Kmh, float Buffer, float MinBonus)
	{
		FDS2TimedDifficultyTuning& T = Difficulties.AddDefaulted_GetRef();
		T.Difficulty = D;
		T.DisplayName = GetDifficultyLabel(D);
		T.ReferenceSpeedKmh = Kmh;
		T.StartBufferSeconds = Buffer;
		T.MinCheckpointBonusSeconds = MinBonus;
	};
	AddDifficulty(EDS2EventDifficulty::Easy, 60.0f, 8.0f, 2.0f);
	AddDifficulty(EDS2EventDifficulty::Normal, 75.0f, 5.0f, 1.5f);
	AddDifficulty(EDS2EventDifficulty::Hard, 90.0f, 3.0f, 1.0f);

	CheckpointMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/Assests/Checkpoin/checkpoint.checkpoint")));

	FDS2TimedTrackTuning& Circuit = Tracks.AddDefaulted_GetRef();
	Circuit.TrackId = TEXT("main_circuit");
	Circuit.Laps = 2;
}

const FDS2TimedDifficultyTuning* UDS2TimedEventCatalog::FindDifficulty(EDS2EventDifficulty Difficulty) const
{
	return Difficulties.FindByPredicate([Difficulty](const FDS2TimedDifficultyTuning& T) { return T.Difficulty == Difficulty; });
}

const FDS2TimedTrackTuning* UDS2TimedEventCatalog::FindTrack(FName TrackId) const
{
	return TrackId.IsNone() ? nullptr : Tracks.FindByPredicate([TrackId](const FDS2TimedTrackTuning& T) { return T.TrackId == TrackId; });
}

bool UDS2TimedEventCatalog::IsTrackEnabled(FName TrackId) const
{
	const FDS2TimedTrackTuning* T = FindTrack(TrackId);
	return T && T->bEnabled && T->Laps > 0;
}

const UDS2TimedEventCatalog* UDS2TimedEventCatalog::Get()
{
	static TWeakObjectPtr<const UDS2TimedEventCatalog> Cached;
	if (const UDS2TimedEventCatalog* C = Cached.Get())
	{
		return C;
	}
	FString Path;
	if (!GConfig || !GConfig->GetString(TEXT("DS2Timed"), TEXT("CatalogAsset"), Path, GGameIni) || Path.IsEmpty())
	{
		Path = DS2Timed::DefaultCatalogPath;
	}
	const UDS2TimedEventCatalog* Loaded = Cast<UDS2TimedEventCatalog>(FSoftObjectPath(Path).TryLoad());
	if (Loaded && Loaded->Difficulties.Num() > 0)
	{
		Cached = Loaded;
		return Loaded;
	}
	return GetDefault<UDS2TimedEventCatalog>();
}

FName UDS2TimedEventCatalog::MakeEventId(FName TrackId, EDS2EventDifficulty Difficulty)
{
	if (TrackId.IsNone())
	{
		return NAME_None;
	}
	return FName(*FString::Printf(TEXT("timed_%s_%s"), *TrackId.ToString(), *GetDifficultyLabel(Difficulty).ToString().ToLower()));
}

FText UDS2TimedEventCatalog::GetDifficultyLabel(EDS2EventDifficulty Difficulty)
{
	switch (Difficulty)
	{
	case EDS2EventDifficulty::Easy:   return LOCTEXT("Easy", "EASY");
	case EDS2EventDifficulty::Normal: return LOCTEXT("Medium", "MEDIUM");
	case EDS2EventDifficulty::Hard:   return LOCTEXT("Hard", "HARD");
	case EDS2EventDifficulty::Expert: return LOCTEXT("Expert", "EXPERT");
	}
	return FText::GetEmpty();
}

bool UDS2TimedEventCatalog::ParseDifficulty(const FString& Text, EDS2EventDifficulty& OutDifficulty)
{
	const FString T = Text.TrimStartAndEnd();
	if (T.Equals(TEXT("Easy"), ESearchCase::IgnoreCase))   { OutDifficulty = EDS2EventDifficulty::Easy;   return true; }
	if (T.Equals(TEXT("Medium"), ESearchCase::IgnoreCase) || T.Equals(TEXT("Normal"), ESearchCase::IgnoreCase)) { OutDifficulty = EDS2EventDifficulty::Normal; return true; }
	if (T.Equals(TEXT("Hard"), ESearchCase::IgnoreCase))   { OutDifficulty = EDS2EventDifficulty::Hard;   return true; }
	if (T.Equals(TEXT("Expert"), ESearchCase::IgnoreCase)) { OutDifficulty = EDS2EventDifficulty::Expert; return true; }
	return false;
}

void UDS2TimedEventCatalog::ComputeClockBudget(const TArray<float>& SegmentLengthsCm, float ApproachLengthCm, const FDS2TimedDifficultyTuning& Tuning,
	TArray<float>& OutSegmentSeconds, float& OutStartSeconds)
{
	const float CmPerSecond = FMath::Max(1.0f, Tuning.ReferenceSpeedKmh) * 100000.0f / 3600.0f;
	OutSegmentSeconds.Reset(SegmentLengthsCm.Num());
	for (const float Len : SegmentLengthsCm)
	{
		OutSegmentSeconds.Add(FMath::Max(Tuning.MinCheckpointBonusSeconds, FMath::Max(0.0f, Len) / CmPerSecond));
	}
	const float FirstSegment = OutSegmentSeconds.Num() > 0 ? OutSegmentSeconds[0] : 0.0f;
	OutStartSeconds = Tuning.StartBufferSeconds + FMath::Max(0.0f, ApproachLengthCm) / CmPerSecond + FirstSegment;
}

// ============================================================ clock

bool FDS2CheckpointClock::Configure(int32 InNumGates, int32 InLaps, const TArray<float>& InSegmentSeconds, float InStartSeconds)
{
	*this = FDS2CheckpointClock();
	if (InNumGates < 2 || InLaps < 1 || InSegmentSeconds.Num() != InNumGates || InStartSeconds <= 0.0f)
	{
		return false;
	}
	NumGates = InNumGates;
	Laps = InLaps;
	SegmentSeconds = InSegmentSeconds;
	StartSeconds = InStartSeconds;
	Deadline = InStartSeconds;
	return true;
}

void FDS2CheckpointClock::Start(float RaceTime)
{
	if (!IsConfigured() || bStarted)
	{
		return;
	}
	bStarted = true;
	Deadline = RaceTime + StartSeconds;
	LapStartRaceTime = RaceTime;
}

EDS2GateResult FDS2CheckpointClock::OnGateEntered(int32 GateIndex, float RaceTime, bool bMovingForward, float& OutBonus)
{
	OutBonus = 0.0f;
	if (!IsConfigured() || GateIndex < 0 || GateIndex >= NumGates) return EDS2GateResult::InvalidGate;
	if (bFinished) return EDS2GateResult::AlreadyFinished;
	if (!bStarted) return EDS2GateResult::NotRunning;
	if (bExpired || RaceTime >= Deadline)
	{
		UpdateExpiry(RaceTime);
		return EDS2GateResult::TimeExpired;
	}

	// The start/finish gate closes the lap it ends, so it is keyed to the current lap like every other gate.
	const int32 Key = Lap * 10000 + GateIndex;
	// The start/finish gate that closed the previous lap is behind the car until the lap is done again.
	const bool bClosedLastLap = GateIndex == 0 && NextGate != 0 && CreditedThisRun.Contains((Lap - 1) * 10000);
	if (CreditedThisRun.Contains(Key) || bClosedLastLap)
	{
		++Duplicates;
		return EDS2GateResult::Duplicate;
	}
	if (GateIndex != NextGate)
	{
		return EDS2GateResult::OutOfOrder;
	}
	if (!bMovingForward)
	{
		return EDS2GateResult::WrongWay;
	}

	CreditedThisRun.Add(Key);
	++GatesCleared;

	if (GateIndex == 0)
	{
		LastLapSeconds = RaceTime - LapStartRaceTime;
		BestLapSeconds = BestLapSeconds > 0.0f ? FMath::Min(BestLapSeconds, LastLapSeconds) : LastLapSeconds;
		LapStartRaceTime = RaceTime;
		if (Lap >= Laps)
		{
			bFinished = true;
			FinishRaceTime = RaceTime;
			RemainingAtEnd = Deadline - RaceTime;
			return EDS2GateResult::Finished;
		}
		++Lap;
	}

	NextGate = (GateIndex + 1) % NumGates;
	OutBonus = SegmentSeconds[GateIndex];
	Deadline += OutBonus;
	TotalBonusSeconds += OutBonus;
	return EDS2GateResult::Accepted;
}

bool FDS2CheckpointClock::UpdateExpiry(float RaceTime)
{
	if (!bStarted || bFinished || bExpired || RaceTime < Deadline)
	{
		return false;
	}
	bExpired = true;
	RemainingAtEnd = 0.0f;
	return true;
}

float FDS2CheckpointClock::GetRemaining(float RaceTime) const
{
	if (bFinished || bExpired) return RemainingAtEnd;
	if (!bStarted) return StartSeconds;
	return FMath::Max(0.0f, Deadline - RaceTime);
}

EDS2TimedOutcome FDS2CheckpointClock::GetOutcome() const
{
	if (bFinished) return EDS2TimedOutcome::Finished;
	if (bExpired) return EDS2TimedOutcome::TimeExpired;
	return bStarted ? EDS2TimedOutcome::Running : EDS2TimedOutcome::None;
}

FDS2RaceRewardRequest FDS2CheckpointClock::MakeRewardRequest(FName TrackId, EDS2EventDifficulty Difficulty, const FGuid& RaceInstanceId, FName VehicleId) const
{
	FDS2RaceRewardRequest R;
	R.EventId = UDS2TimedEventCatalog::MakeEventId(TrackId, Difficulty);
	R.Difficulty = Difficulty;
	R.RaceInstanceId = RaceInstanceId;
	R.FinishPosition = bFinished ? 1 : 0;
	R.NumRacers = 1; // racing the clock: SoloClockReward from the difficulty table
	R.FinishTimeSeconds = bFinished ? FinishRaceTime : 0.0f;
	R.BestLapSeconds = bFinished ? BestLapSeconds : 0.0f;
	R.VehicleId = VehicleId;
	R.bCompleted = bFinished;
	R.bSinglePlayer = true;
	return R;
}

#undef LOCTEXT_NAMESPACE
