#include "DS2PlayerState.h"

#include "Net/UnrealNetwork.h"

ADS2PlayerState::ADS2PlayerState()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(20.0f);
}

void ADS2PlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ADS2PlayerState, SelectedVehicleId);
	DOREPLIFETIME(ADS2PlayerState, bVehicleLocked);
	DOREPLIFETIME(ADS2PlayerState, bIsReady);
	DOREPLIFETIME(ADS2PlayerState, bIsHost);
	DOREPLIFETIME(ADS2PlayerState, LobbySlotIndex);
	DOREPLIFETIME(ADS2PlayerState, DisplayPlayerName);
	DOREPLIFETIME(ADS2PlayerState, PlayerUniqueKey);

	DOREPLIFETIME(ADS2PlayerState, CurrentLap);
	DOREPLIFETIME(ADS2PlayerState, NextCheckpointIndex);
	DOREPLIFETIME(ADS2PlayerState, RacePosition);
	DOREPLIFETIME(ADS2PlayerState, bFinishedRace);
	DOREPLIFETIME(ADS2PlayerState, FinishTimeSeconds);
	DOREPLIFETIME(ADS2PlayerState, BestLapSeconds);
	DOREPLIFETIME(ADS2PlayerState, LastLapSeconds);
	DOREPLIFETIME(ADS2PlayerState, CurrentLapStartRaceTime);
	DOREPLIFETIME(ADS2PlayerState, DriftScore);
	DOREPLIFETIME(ADS2PlayerState, PendingDriftPoints);
	DOREPLIFETIME(ADS2PlayerState, DriftMultiplier);
	DOREPLIFETIME(ADS2PlayerState, DriftCombo);
	DOREPLIFETIME(ADS2PlayerState, bIsDrifting);
	DOREPLIFETIME(ADS2PlayerState, LastDriftEvent);
}

void ADS2PlayerState::CopyProperties(APlayerState* PlayerState)
{
	Super::CopyProperties(PlayerState);

	if (ADS2PlayerState* TargetPS = Cast<ADS2PlayerState>(PlayerState))
	{
		TargetPS->SelectedVehicleId = SelectedVehicleId;
		TargetPS->bVehicleLocked = bVehicleLocked;
		TargetPS->bIsReady = bIsReady;
		TargetPS->bIsHost = bIsHost;
		TargetPS->LobbySlotIndex = LobbySlotIndex;
		TargetPS->DisplayPlayerName = DisplayPlayerName;
		TargetPS->PlayerUniqueKey = PlayerUniqueKey;
	}
}

void ADS2PlayerState::OverrideWith(APlayerState* PlayerState)
{
	Super::OverrideWith(PlayerState);

	if (const ADS2PlayerState* OldPS = Cast<ADS2PlayerState>(PlayerState))
	{
		SelectedVehicleId = OldPS->SelectedVehicleId;
		bVehicleLocked = OldPS->bVehicleLocked;
		bIsReady = OldPS->bIsReady;
		bIsHost = OldPS->bIsHost;
		LobbySlotIndex = OldPS->LobbySlotIndex;
		DisplayPlayerName = OldPS->DisplayPlayerName;
		PlayerUniqueKey = OldPS->PlayerUniqueKey;
	}
}

FString ADS2PlayerState::GetEffectiveDisplayName() const
{
	if (!DisplayPlayerName.IsEmpty())
	{
		return DisplayPlayerName;
	}
	const FString BaseName = GetPlayerName();
	if (!BaseName.IsEmpty())
	{
		return BaseName;
	}
	return FString::Printf(TEXT("Driver %d"), LobbySlotIndex >= 0 ? (LobbySlotIndex + 1) : 1);
}

void ADS2PlayerState::AuthSetInitialVehicle(FName InVehicleId, bool bLockImmediately)
{
	if (!HasAuthority() || bVehicleLocked)
	{
		return;
	}

	SelectedVehicleId = InVehicleId;
	bVehicleLocked = bLockImmediately;
	ForceNetUpdate();
	NotifyLobbyDataUpdated();
}

void ADS2PlayerState::AuthSetReady(bool bInReady)
{
	if (!HasAuthority())
	{
		return;
	}

	bIsReady = bInReady;
	ForceNetUpdate();
	NotifyLobbyDataUpdated();
}

void ADS2PlayerState::AuthSetHost(bool bInHost)
{
	if (!HasAuthority())
	{
		return;
	}

	bIsHost = bInHost;
	ForceNetUpdate();
	NotifyLobbyDataUpdated();
}

void ADS2PlayerState::AuthSetLobbySlotIndex(int32 InSlotIndex)
{
	if (!HasAuthority())
	{
		return;
	}

	LobbySlotIndex = InSlotIndex;
	ForceNetUpdate();
	NotifyLobbyDataUpdated();
}

void ADS2PlayerState::AuthSetDisplayName(const FString& InDisplayName)
{
	if (!HasAuthority())
	{
		return;
	}

	const FString Sanitized = InDisplayName.TrimStartAndEnd().Left(32);
	if (!Sanitized.IsEmpty())
	{
		DisplayPlayerName = Sanitized;
		SetPlayerName(Sanitized);
		ForceNetUpdate();
		NotifyLobbyDataUpdated();
	}
}

void ADS2PlayerState::AuthSetPlayerUniqueKey(const FString& InUniqueKey)
{
	if (!HasAuthority())
	{
		return;
	}
	PlayerUniqueKey = InUniqueKey;
}

void ADS2PlayerState::OnRep_PlayerLobbyData()
{
	NotifyLobbyDataUpdated();
}

void ADS2PlayerState::NotifyLobbyDataUpdated()
{
	OnPlayerLobbyDataUpdated.Broadcast(this);
}

// ======================= Race progress =======================
// Race/drift data is deliberately NOT copied in CopyProperties: every race starts from zero.

void ADS2PlayerState::AuthResetRaceProgress()
{
	if (!HasAuthority()) return;
	CurrentLap = 0;
	NextCheckpointIndex = 0;
	RacePosition = 0;
	bFinishedRace = false;
	FinishTimeSeconds = 0.0f;
	BestLapSeconds = 0.0f;
	LastLapSeconds = 0.0f;
	CurrentLapStartRaceTime = 0.0f;
	DriftScore = 0;
	PendingDriftPoints = 0;
	DriftMultiplier = 1.0f;
	DriftCombo = 0;
	bIsDrifting = false;
	NotifyRaceDataUpdated();
}

void ADS2PlayerState::AuthSetRaceProgress(int32 InLap, int32 InNextCheckpoint)
{
	if (!HasAuthority()) return;
	CurrentLap = InLap;
	NextCheckpointIndex = InNextCheckpoint;
	NotifyRaceDataUpdated();
}

void ADS2PlayerState::AuthSetRacePosition(int32 InPosition)
{
	if (!HasAuthority() || RacePosition == InPosition) return;
	RacePosition = InPosition;
	NotifyRaceDataUpdated();
}

void ADS2PlayerState::AuthCompleteLap(float LapSeconds, float RaceTimeNow)
{
	if (!HasAuthority()) return;
	LastLapSeconds = LapSeconds;
	if (BestLapSeconds <= 0.0f || LapSeconds < BestLapSeconds)
	{
		BestLapSeconds = LapSeconds;
	}
	CurrentLapStartRaceTime = RaceTimeNow;
	NotifyRaceDataUpdated();
}

void ADS2PlayerState::AuthFinishRace(float InFinishTime)
{
	if (!HasAuthority() || bFinishedRace) return;
	bFinishedRace = true;
	FinishTimeSeconds = InFinishTime;
	NotifyRaceDataUpdated();
}

void ADS2PlayerState::AuthSetDriftLive(bool bInDrifting, int32 InPendingPoints, float InMultiplier, int32 InCombo)
{
	if (!HasAuthority()) return;
	if (bIsDrifting == bInDrifting && PendingDriftPoints == InPendingPoints && FMath::IsNearlyEqual(DriftMultiplier, InMultiplier) && DriftCombo == InCombo)
	{
		return;
	}
	bIsDrifting = bInDrifting;
	PendingDriftPoints = InPendingPoints;
	DriftMultiplier = InMultiplier;
	DriftCombo = InCombo;
	NotifyRaceDataUpdated();
}

void ADS2PlayerState::AuthPushDriftEvent(EDS2DriftEventType Type, int32 Points)
{
	if (!HasAuthority()) return;
	if (Type == EDS2DriftEventType::Banked)
	{
		DriftScore += Points;
	}
	LastDriftEvent.Type = Type;
	LastDriftEvent.Points = Points;
	LastDriftEvent.Serial++;
	ForceNetUpdate();
	OnDriftEvent.Broadcast(this, LastDriftEvent);
	NotifyRaceDataUpdated();
}

void ADS2PlayerState::AuthResetForLobby()
{
	if (!HasAuthority()) return;
	bIsReady = false;
	AuthResetRaceProgress();
	NotifyLobbyDataUpdated();
}

void ADS2PlayerState::OnRep_RaceData()
{
	OnRaceDataUpdated.Broadcast(this);
}

void ADS2PlayerState::OnRep_LastDriftEvent()
{
	OnDriftEvent.Broadcast(this, LastDriftEvent);
}

void ADS2PlayerState::NotifyRaceDataUpdated()
{
	ForceNetUpdate();
	OnRaceDataUpdated.Broadcast(this);
}
