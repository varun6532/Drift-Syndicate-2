#include "DS2EconomyTypes.h"

namespace
{
	FDS2DifficultyRewardTable MakeTable(EDS2EventDifficulty Difficulty, std::initializer_list<int32> Positions, int32 Finish, int32 Clock, int32 FirstBonus)
	{
		FDS2DifficultyRewardTable T;
		T.Difficulty = Difficulty;
		T.PositionRewards = Positions;
		T.FinishReward = Finish;
		T.SoloClockReward = Clock;
		T.FirstCompletionBonus = FirstBonus;
		return T;
	}
}

UDS2EconomySettings::UDS2EconomySettings()
{
	// Default ladder: a Normal win pays 2,500 (+1,000 the first time), so the first upgrade (6,000)
	// takes two to three races and the flagship (50,000) roughly twenty. Tune in Project Settings.
	DifficultyRewards.Add(MakeTable(EDS2EventDifficulty::Easy,   { 1800, 1300, 1000 }, 700,  900,  600));
	DifficultyRewards.Add(MakeTable(EDS2EventDifficulty::Normal, { 2500, 1800, 1400 }, 1000, 1200, 1000));
	DifficultyRewards.Add(MakeTable(EDS2EventDifficulty::Hard,   { 3500, 2600, 2000 }, 1400, 1700, 1500));
	DifficultyRewards.Add(MakeTable(EDS2EventDifficulty::Expert, { 5000, 3600, 2800 }, 2000, 2400, 2000));
}

const FDS2DifficultyRewardTable* UDS2EconomySettings::FindTable(EDS2EventDifficulty Difficulty) const
{
	return DifficultyRewards.FindByPredicate([Difficulty](const FDS2DifficultyRewardTable& T) { return T.Difficulty == Difficulty; });
}

float UDS2EconomySettings::GetEventMultiplier(FName EventId) const
{
	const FDS2EventRewardOverride* Found = EventOverrides.FindByPredicate([EventId](const FDS2EventRewardOverride& O) { return O.EventId == EventId; });
	return Found ? FMath::Max(0.0f, Found->RewardMultiplier) : 1.0f;
}

FDS2RaceRewardBreakdown UDS2EconomySettings::ComputeReward(const UDS2EconomySettings& Settings, const FDS2RaceRewardRequest& Request, bool bFirstCompletion)
{
	FDS2RaceRewardBreakdown Out;
	Out.EventId = Request.EventId;

	const FDS2DifficultyRewardTable* Table = Settings.FindTable(Request.Difficulty);
	if (!Table)
	{
		Table = Settings.FindTable(EDS2EventDifficulty::Normal);
	}
	if (!Table || !Request.bCompleted || Request.FinishPosition < 1)
	{
		return Out;
	}

	int32 Base = 0;
	if (Request.NumRacers <= 1)
	{
		Base = Table->SoloClockReward;
	}
	else if (Table->PositionRewards.IsValidIndex(Request.FinishPosition - 1))
	{
		Base = Table->PositionRewards[Request.FinishPosition - 1];
	}
	else
	{
		Base = Table->FinishReward;
	}

	const float Multiplier = Settings.GetEventMultiplier(Request.EventId);
	Out.PositionCredits = FMath::Max(0, FMath::RoundToInt(Base * Multiplier));
	Out.FirstCompletionBonus = bFirstCompletion ? FMath::Max(0, FMath::RoundToInt(Table->FirstCompletionBonus * Multiplier)) : 0;
	Out.TotalCredits = Out.PositionCredits + Out.FirstCompletionBonus;
	return Out;
}
