#include "DS2RaceGameState.h"

#include "DS2PlayerState.h"
#include "Net/UnrealNetwork.h"

ADS2RaceGameState::ADS2RaceGameState()
{
	bReplicates = true;
}

void ADS2RaceGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADS2RaceGameState, ActiveTrackId);
	DOREPLIFETIME(ADS2RaceGameState, RacePhase);
	DOREPLIFETIME(ADS2RaceGameState, TotalLaps);
	DOREPLIFETIME(ADS2RaceGameState, NumCheckpoints);
	DOREPLIFETIME(ADS2RaceGameState, CountdownEndServerTime);
	DOREPLIFETIME(ADS2RaceGameState, RaceStartServerTime);
	DOREPLIFETIME(ADS2RaceGameState, RaceEndServerTime);
	DOREPLIFETIME(ADS2RaceGameState, ReturnToLobbyServerTime);
	DOREPLIFETIME(ADS2RaceGameState, RaceMode);
	DOREPLIFETIME(ADS2RaceGameState, EventDifficulty);
	DOREPLIFETIME(ADS2RaceGameState, EventId);
	DOREPLIFETIME(ADS2RaceGameState, TimedDeadlineRaceTime);
	DOREPLIFETIME(ADS2RaceGameState, TimedOutcome);
	DOREPLIFETIME(ADS2RaceGameState, TimeRemainingAtEnd);
	DOREPLIFETIME(ADS2RaceGameState, CheckpointsCleared);
	DOREPLIFETIME(ADS2RaceGameState, CheckpointsTotal);
	DOREPLIFETIME(ADS2RaceGameState, LastTimeBonus);
	DOREPLIFETIME(ADS2RaceGameState, TimeBonusSerial);
}

float ADS2RaceGameState::GetCountdownRemaining() const
{
	if (RacePhase != EDS2RacePhase::Countdown)
	{
		return 0.0f;
	}
	return FMath::Max(0.0f, CountdownEndServerTime - static_cast<float>(GetServerWorldTimeSeconds()));
}

float ADS2RaceGameState::GetRaceElapsedSeconds() const
{
	if (RaceStartServerTime <= 0.0f)
	{
		return 0.0f;
	}
	const float Now = RaceEndServerTime > 0.0f ? RaceEndServerTime : static_cast<float>(GetServerWorldTimeSeconds());
	return FMath::Max(0.0f, Now - RaceStartServerTime);
}

float ADS2RaceGameState::GetResultsRemaining() const
{
	if (RacePhase != EDS2RacePhase::Results)
	{
		return 0.0f;
	}
	return FMath::Max(0.0f, ReturnToLobbyServerTime - static_cast<float>(GetServerWorldTimeSeconds()));
}

TArray<ADS2PlayerState*> ADS2RaceGameState::GetPlayersByPosition() const
{
	TArray<ADS2PlayerState*> Result;
	for (APlayerState* PS : PlayerArray)
	{
		if (ADS2PlayerState* DS2PS = Cast<ADS2PlayerState>(PS))
		{
			Result.Add(DS2PS);
		}
	}
	Result.Sort([](const ADS2PlayerState& A, const ADS2PlayerState& B)
	{
		const int32 PA = A.GetRacePosition() > 0 ? A.GetRacePosition() : MAX_int32;
		const int32 PB = B.GetRacePosition() > 0 ? B.GetRacePosition() : MAX_int32;
		return PA < PB;
	});
	return Result;
}

void ADS2RaceGameState::AuthSetActiveTrackId(FName InTrackId)
{
	if (!HasAuthority()) return;
	ActiveTrackId = InTrackId;
	NotifyChanged();
}

void ADS2RaceGameState::AuthSetRacePhase(EDS2RacePhase InPhase)
{
	if (!HasAuthority()) return;
	RacePhase = InPhase;
	NotifyChanged();
}

void ADS2RaceGameState::AuthConfigureRoute(int32 InTotalLaps, int32 InNumCheckpoints)
{
	if (!HasAuthority()) return;
	TotalLaps = InTotalLaps;
	NumCheckpoints = InNumCheckpoints;
	NotifyChanged();
}

void ADS2RaceGameState::AuthBeginCountdown(float Seconds)
{
	if (!HasAuthority()) return;
	RacePhase = EDS2RacePhase::Countdown;
	CountdownEndServerTime = static_cast<float>(GetServerWorldTimeSeconds()) + Seconds;
	NotifyChanged();
}

void ADS2RaceGameState::AuthStartRace()
{
	if (!HasAuthority()) return;
	RacePhase = EDS2RacePhase::Racing;
	RaceStartServerTime = static_cast<float>(GetServerWorldTimeSeconds());
	RaceEndServerTime = 0.0f;
	NotifyChanged();
}

void ADS2RaceGameState::AuthEndRace(float ResultsSeconds)
{
	if (!HasAuthority()) return;
	RacePhase = EDS2RacePhase::Results;
	RaceEndServerTime = static_cast<float>(GetServerWorldTimeSeconds());
	ReturnToLobbyServerTime = RaceEndServerTime + ResultsSeconds;
	NotifyChanged();
}

float ADS2RaceGameState::GetTimeRemaining() const
{
	if (RaceMode != EDS2RaceMode::TimedCheckpoint) return 0.0f;
	if (TimedOutcome == EDS2TimedOutcome::Finished || TimedOutcome == EDS2TimedOutcome::TimeExpired) return TimeRemainingAtEnd;
	return FMath::Max(0.0f, TimedDeadlineRaceTime - GetRaceElapsedSeconds());
}

void ADS2RaceGameState::AuthConfigureEvent(EDS2RaceMode InMode, EDS2EventDifficulty InDifficulty, FName InEventId)
{
	if (!HasAuthority()) return;
	RaceMode = InMode;
	EventDifficulty = InDifficulty;
	EventId = InEventId;
	NotifyChanged();
}

void ADS2RaceGameState::AuthSetTimedClock(float InDeadlineRaceTime, int32 InCleared, int32 InTotal)
{
	if (!HasAuthority()) return;
	TimedDeadlineRaceTime = InDeadlineRaceTime;
	CheckpointsCleared = InCleared;
	CheckpointsTotal = InTotal;
	if (TimedOutcome == EDS2TimedOutcome::None) TimedOutcome = EDS2TimedOutcome::Running;
	NotifyChanged();
}

void ADS2RaceGameState::AuthPushTimeBonus(float BonusSeconds, float InDeadlineRaceTime, int32 InCleared)
{
	if (!HasAuthority()) return;
	LastTimeBonus = BonusSeconds;
	++TimeBonusSerial;
	TimedDeadlineRaceTime = InDeadlineRaceTime;
	CheckpointsCleared = InCleared;
	NotifyChanged();
}

void ADS2RaceGameState::AuthEndTimedRun(EDS2TimedOutcome InOutcome, float InRemaining, int32 InCleared)
{
	if (!HasAuthority()) return;
	TimedOutcome = InOutcome;
	TimeRemainingAtEnd = FMath::Max(0.0f, InRemaining);
	CheckpointsCleared = InCleared;
	NotifyChanged();
}

void ADS2RaceGameState::OnRep_RaceState()
{
	OnRaceStateChanged.Broadcast();
}

void ADS2RaceGameState::NotifyChanged()
{
	ForceNetUpdate();
	OnRaceStateChanged.Broadcast(); // listen-server host doesn't get OnRep
}
