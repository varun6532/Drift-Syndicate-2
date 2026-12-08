#include "DS2LobbyGameState.h"

#include "DS2PlayerState.h"
#include "Net/UnrealNetwork.h"

ADS2LobbyGameState::ADS2LobbyGameState()
{
	bReplicates = true;
}

void ADS2LobbyGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ADS2LobbyGameState, SelectedTrackId);
	DOREPLIFETIME(ADS2LobbyGameState, LobbyPhase);
	DOREPLIFETIME(ADS2LobbyGameState, MaxLobbyPlayers);
	DOREPLIFETIME(ADS2LobbyGameState, LobbyStatusMessage);
	DOREPLIFETIME(ADS2LobbyGameState, bCanStartRace);
}

void ADS2LobbyGameState::AddPlayerState(APlayerState* PlayerState)
{
	Super::AddPlayerState(PlayerState);

	if (ADS2PlayerState* DS2PS = Cast<ADS2PlayerState>(PlayerState))
	{
		DS2PS->OnPlayerLobbyDataUpdated.RemoveDynamic(this, &ADS2LobbyGameState::HandleMemberPlayerUpdated);
		DS2PS->OnPlayerLobbyDataUpdated.AddDynamic(this, &ADS2LobbyGameState::HandleMemberPlayerUpdated);
	}
	BroadcastLobbyChanged();
}

void ADS2LobbyGameState::RemovePlayerState(APlayerState* PlayerState)
{
	if (ADS2PlayerState* DS2PS = Cast<ADS2PlayerState>(PlayerState))
	{
		DS2PS->OnPlayerLobbyDataUpdated.RemoveDynamic(this, &ADS2LobbyGameState::HandleMemberPlayerUpdated);
	}
	Super::RemovePlayerState(PlayerState);
	BroadcastLobbyChanged();
}

TArray<ADS2PlayerState*> ADS2LobbyGameState::GetSortedLobbyPlayers() const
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
		if (A.IsHost() != B.IsHost())
		{
			return A.IsHost();
		}
		if (A.GetLobbySlotIndex() != B.GetLobbySlotIndex())
		{
			return A.GetLobbySlotIndex() < B.GetLobbySlotIndex();
		}
		return A.GetPlayerId() < B.GetPlayerId();
	});

	return Result;
}

void ADS2LobbyGameState::AuthSetSelectedTrackId(FName InTrackId)
{
	if (!HasAuthority())
	{
		return;
	}
	SelectedTrackId = InTrackId;
	ForceNetUpdate();
	BroadcastLobbyChanged();
}

void ADS2LobbyGameState::AuthSetLobbyPhase(EDS2LobbyPhase InPhase)
{
	if (!HasAuthority())
	{
		return;
	}
	LobbyPhase = InPhase;
	ForceNetUpdate();
	BroadcastLobbyChanged();
}

void ADS2LobbyGameState::AuthSetMaxLobbyPlayers(int32 InMaxPlayers)
{
	if (!HasAuthority())
	{
		return;
	}
	MaxLobbyPlayers = FMath::Clamp(InMaxPlayers, 2, 8);
	ForceNetUpdate();
	BroadcastLobbyChanged();
}

void ADS2LobbyGameState::AuthSetStatusMessage(const FString& InMessage)
{
	if (!HasAuthority())
	{
		return;
	}
	LobbyStatusMessage = InMessage;
	ForceNetUpdate();
	BroadcastLobbyChanged();
}

void ADS2LobbyGameState::AuthSetCanStartRace(bool bInCanStart)
{
	if (!HasAuthority())
	{
		return;
	}
	bCanStartRace = bInCanStart;
	ForceNetUpdate();
	BroadcastLobbyChanged();
}

void ADS2LobbyGameState::OnRep_LobbyState()
{
	BroadcastLobbyChanged();
}

void ADS2LobbyGameState::HandleMemberPlayerUpdated(ADS2PlayerState* UpdatedPlayer)
{
	BroadcastLobbyChanged();
}

void ADS2LobbyGameState::BroadcastLobbyChanged()
{
	OnLobbyStateChanged.Broadcast();
}
