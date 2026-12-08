#include "DS2LobbyGameMode.h"

#include "DS2CatalogSubsystem.h"
#include "DS2PlayerProfileSubsystem.h"
#include "DS2LobbyGameState.h"
#include "DS2LobbyPlayerController.h"
#include "DS2OnlineSubsystem.h"
#include "DS2PlayerState.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Interfaces/OnlineSessionInterface.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "OnlineSessionSettings.h"
#include "OnlineSubsystem.h"

ADS2LobbyGameMode::ADS2LobbyGameMode()
{
	bUseSeamlessTravel = true;
	DefaultPawnClass = nullptr;
	GameStateClass = ADS2LobbyGameState::StaticClass();
	PlayerStateClass = ADS2PlayerState::StaticClass();
	PlayerControllerClass = ADS2LobbyPlayerController::StaticClass();
}

void ADS2LobbyGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);

	if (UDS2OnlineSubsystem* OnlineSub = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2OnlineSubsystem>() : nullptr)
	{
		OnlineSub->ClearServerValidatedVehicles();
	}
}

void ADS2LobbyGameMode::PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
	Super::PreLogin(Options, Address, UniqueId, ErrorMessage);
	if (!ErrorMessage.IsEmpty())
	{
		return;
	}

	const ADS2LobbyGameState* LobbyGS = GetGameState<ADS2LobbyGameState>();
	if (LobbyGS)
	{
		if (LobbyGS->GetLobbyPhase() == EDS2LobbyPhase::StartingRace || LobbyGS->GetLobbyPhase() == EDS2LobbyPhase::InRace)
		{
			ErrorMessage = TEXT("Race is already starting.");
			return;
		}
		if (LobbyGS->GetCurrentPlayerCount() >= LobbyGS->GetMaxLobbyPlayers())
		{
			ErrorMessage = TEXT("Lobby is full.");
			return;
		}
	}

	const FString RawVehicleOpt = UGameplayStatics::ParseOption(Options, TEXT("VehicleId"));
	if (!RawVehicleOpt.IsEmpty())
	{
		const UDS2CatalogSubsystem* Catalog = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2CatalogSubsystem>() : nullptr;
		if (!Catalog || Catalog->NormalizeVehicleIdString(RawVehicleOpt).IsNone())
		{
			UE_LOG(LogTemp, Warning, TEXT("DS2Lobby: Rejected connection from %s due to invalid VehicleId '%s'."), *Address, *RawVehicleOpt);
			ErrorMessage = TEXT("Invalid vehicle selection.");
			return;
		}
	}
}

FString ADS2LobbyGameMode::InitNewPlayer(APlayerController* NewPlayerController, const FUniqueNetIdRepl& UniqueId, const FString& Options, const FString& Portal)
{
	FString ErrorMessage = Super::InitNewPlayer(NewPlayerController, UniqueId, Options, Portal);

	ADS2LobbyGameState* LobbyGS = GetGameState<ADS2LobbyGameState>();
	if (LobbyGS && LobbyGS->GetSelectedTrackId().IsNone())
	{
		if (const UDS2CatalogSubsystem* Catalog = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2CatalogSubsystem>() : nullptr)
		{
			LobbyGS->AuthSetSelectedTrackId(Catalog->GetDefaultTrackId());
		}

		// Sync MaxLobbyPlayers from active EOS session if available
		if (IOnlineSubsystem* EOS = IOnlineSubsystem::Get(FName("EOS")))
		{
			if (IOnlineSessionPtr Sessions = EOS->GetSessionInterface(); Sessions.IsValid())
			{
				if (FNamedOnlineSession* NamedSession = Sessions->GetNamedSession(UDS2OnlineSubsystem::GameSessionName))
				{
					LobbyGS->AuthSetMaxLobbyPlayers(NamedSession->SessionSettings.NumPublicConnections);
				}
			}
		}
	}

	if (ADS2PlayerState* PS = NewPlayerController ? NewPlayerController->GetPlayerState<ADS2PlayerState>() : nullptr)
	{
		const FString PlayerKey = BuildPlayerUniqueKey(UniqueId, NewPlayerController);
		PS->AuthSetPlayerUniqueKey(PlayerKey);

		const bool bIsListenServerHost = NewPlayerController->IsLocalController() && GetNetMode() != NM_Client;
		PS->AuthSetHost(bIsListenServerHost);
		PS->AuthSetLobbySlotIndex(AllocateLobbySlotIndex());

		const UDS2CatalogSubsystem* Catalog = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2CatalogSubsystem>() : nullptr;
		UDS2OnlineSubsystem* OnlineSub = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2OnlineSubsystem>() : nullptr;

		FName ValidVehicleId = NAME_None;
		const FString RawVehicleOpt = UGameplayStatics::ParseOption(Options, TEXT("VehicleId"));
		if (Catalog && !RawVehicleOpt.IsEmpty())
		{
			ValidVehicleId = Catalog->NormalizeVehicleIdString(RawVehicleOpt);
			if (!ValidVehicleId.IsNone() && !Catalog->IsOwnableVehicleId(ValidVehicleId))
			{
				UE_LOG(LogTemp, Warning, TEXT("DS2Security: ignoring non-ownable VehicleId '%s' on the join URL."), *RawVehicleOpt);
				ValidVehicleId = NAME_None;
			}
		}
		if (ValidVehicleId.IsNone() && bIsListenServerHost && OnlineSub && OnlineSub->HasValidSelectedVehicle())
		{
			ValidVehicleId = OnlineSub->GetSelectedVehicleId();
		}

		if (!ValidVehicleId.IsNone())
		{
			PS->AuthSetInitialVehicle(ValidVehicleId, true);
			if (OnlineSub)
			{
				OnlineSub->RecordServerValidatedVehicle(PlayerKey, ValidVehicleId);
			}
			UE_LOG(LogTemp, Log, TEXT("DS2Lobby: Locked VehicleId '%s' for player '%s'."), *ValidVehicleId.ToString(), *PlayerKey);
		}
	}

	return ErrorMessage;
}

void ADS2LobbyGameMode::PostLogin(APlayerController* NewPlayer)
{
	Super::PostLogin(NewPlayer);

	if (ADS2PlayerState* PS = NewPlayer ? NewPlayer->GetPlayerState<ADS2PlayerState>() : nullptr)
	{
		if (PS->GetEffectiveDisplayName().IsEmpty() || PS->GetPlayerName().IsEmpty())
		{
			PS->AuthSetDisplayName(FString::Printf(TEXT("Driver %d"), PS->GetLobbySlotIndex() + 1));
		}
	}

	RefreshLobbyReadinessAndMetadata();
}

void ADS2LobbyGameMode::Logout(AController* Exiting)
{
	Super::Logout(Exiting);
	// The leaving PlayerState may still be in PlayerArray this frame; re-evaluate next tick.
	GetWorldTimerManager().SetTimerForNextTick(this, &ADS2LobbyGameMode::RefreshLobbyReadinessAndMetadata);
}

void ADS2LobbyGameMode::HandleSeamlessTravelPlayer(AController*& C)
{
	// Players arriving back from a race keep their PlayerState (name, slot, host, locked car)
	// but must ready up again for the next race.
	Super::HandleSeamlessTravelPlayer(C);
	ADS2LobbyGameState* LobbyGS = GetGameState<ADS2LobbyGameState>();
	if (LobbyGS && LobbyGS->GetSelectedTrackId().IsNone())
	{
		if (const UDS2CatalogSubsystem* Catalog = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2CatalogSubsystem>() : nullptr)
		{
			LobbyGS->AuthSetSelectedTrackId(Catalog->GetDefaultTrackId());
		}
		if (IOnlineSubsystem* EOS = IOnlineSubsystem::Get(FName("EOS")))
		{
			if (IOnlineSessionPtr Sessions = EOS->GetSessionInterface(); Sessions.IsValid())
			{
				if (FNamedOnlineSession* NamedSession = Sessions->GetNamedSession(UDS2OnlineSubsystem::GameSessionName))
				{
					LobbyGS->AuthSetMaxLobbyPlayers(NamedSession->SessionSettings.NumPublicConnections);
				}
			}
		}
	}
	if (ADS2PlayerState* PS = C ? C->GetPlayerState<ADS2PlayerState>() : nullptr)
	{
		PS->AuthResetForLobby();
		if (UDS2OnlineSubsystem* OnlineSub = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2OnlineSubsystem>() : nullptr)
		{
			OnlineSub->RecordServerValidatedVehicle(PS->GetPlayerUniqueKey(), PS->GetSelectedVehicleId());
		}
	}
	RefreshLobbyReadinessAndMetadata();
}

int32 ADS2LobbyGameMode::AllocateLobbySlotIndex() const
{
	TSet<int32> UsedSlots;
	if (const ADS2LobbyGameState* LobbyGS = GetGameState<ADS2LobbyGameState>())
	{
		for (const APlayerState* PS : LobbyGS->PlayerArray)
		{
			if (const ADS2PlayerState* DS2PS = Cast<ADS2PlayerState>(PS))
			{
				if (DS2PS->GetLobbySlotIndex() >= 0)
				{
					UsedSlots.Add(DS2PS->GetLobbySlotIndex());
				}
			}
		}
	}

	for (int32 Index = 0; Index < MaxSupportedSlots; ++Index)
	{
		if (!UsedSlots.Contains(Index))
		{
			return Index;
		}
	}
	return 0;
}

FString ADS2LobbyGameMode::BuildPlayerUniqueKey(const FUniqueNetIdRepl& UniqueId, const APlayerController* PC) const
{
	if (UniqueId.IsValid())
	{
		return UniqueId->ToString();
	}
	if (PC && PC->PlayerState)
	{
		return FString::Printf(TEXT("Player_%d"), PC->PlayerState->GetPlayerId());
	}
	return TEXT("LocalPlayer");
}

void ADS2LobbyGameMode::HandleSubmitInitialProfile(ADS2LobbyPlayerController* RequestingPC, FName VehicleId, const FString& DisplayName)
{
	if (!HasAuthority() || !RequestingPC)
	{
		return;
	}

	ADS2PlayerState* PS = RequestingPC->GetPlayerState<ADS2PlayerState>();
	if (!PS)
	{
		return;
	}

	if (!DisplayName.TrimStartAndEnd().IsEmpty())
	{
		PS->AuthSetDisplayName(DisplayName);
	}

	// Vehicle selection is IMMUTABLE once locked after joining.
	if (PS->IsVehicleLocked())
	{
		if (!VehicleId.IsNone() && VehicleId != PS->GetSelectedVehicleId())
		{
			UE_LOG(LogTemp, Warning, TEXT("DS2Security: Blocked vehicle change attempt by '%s' (%s -> %s)."),
				*PS->GetEffectiveDisplayName(), *PS->GetSelectedVehicleId().ToString(), *VehicleId.ToString());
			RequestingPC->ClientNotifyLobbyError(TEXT("Vehicle selection is locked for this lobby. Leave to change cars."));
		}
		RefreshLobbyReadinessAndMetadata();
		return;
	}

	const UDS2CatalogSubsystem* Catalog = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2CatalogSubsystem>() : nullptr;
	if (!Catalog || !Catalog->IsValidVehicleId(VehicleId))
	{
		UE_LOG(LogTemp, Warning, TEXT("DS2Security: Rejected invalid VehicleId '%s' from '%s'."), *VehicleId.ToString(), *PS->GetEffectiveDisplayName());
		RequestingPC->ClientNotifyLobbyError(TEXT("Invalid vehicle identifier rejected by server."));
		return;
	}

	// Host-side economy validation. The host cannot see a remote player's save file, so it can only
	// enforce what it knows: the car must be a real, ownable DS2 car (no demo / unreleased / non-catalog
	// cars). Ownership itself is checked on the player's own device (garage + profile). For the host's
	// own car the host DOES have the profile, so it checks ownership too. See Docs/DS2_ECONOMY.md.
	if (!Catalog->IsOwnableVehicleId(VehicleId))
	{
		UE_LOG(LogTemp, Warning, TEXT("DS2Security: Rejected non-ownable VehicleId '%s' from '%s'."), *VehicleId.ToString(), *PS->GetEffectiveDisplayName());
		RequestingPC->ClientNotifyLobbyError(TEXT("That car cannot be used online."));
		return;
	}
	if (RequestingPC->IsLocalController())
	{
		const UDS2PlayerProfileSubsystem* Profile = GetGameInstance()->GetSubsystem<UDS2PlayerProfileSubsystem>();
		if (!Profile || !Profile->IsVehicleOwned(VehicleId))
		{
			UE_LOG(LogTemp, Warning, TEXT("DS2Security: Host tried to use unowned car '%s'."), *VehicleId.ToString());
			RequestingPC->ClientNotifyLobbyError(TEXT("You do not own that car."));
			return;
		}
	}

	PS->AuthSetInitialVehicle(VehicleId, true);
	if (UDS2OnlineSubsystem* OnlineSub = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2OnlineSubsystem>() : nullptr)
	{
		OnlineSub->RecordServerValidatedVehicle(PS->GetPlayerUniqueKey(), VehicleId);
	}

	RefreshLobbyReadinessAndMetadata();
}

void ADS2LobbyGameMode::HandleSetReady(ADS2LobbyPlayerController* RequestingPC, bool bNewReady)
{
	if (!HasAuthority() || !RequestingPC)
	{
		return;
	}

	ADS2LobbyGameState* LobbyGS = GetGameState<ADS2LobbyGameState>();
	if (LobbyGS && LobbyGS->GetLobbyPhase() == EDS2LobbyPhase::StartingRace)
	{
		return;
	}

	ADS2PlayerState* PS = RequestingPC->GetPlayerState<ADS2PlayerState>();
	if (!PS)
	{
		return;
	}

	const UDS2CatalogSubsystem* Catalog = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2CatalogSubsystem>() : nullptr;
	if (bNewReady && (!PS->IsVehicleLocked() || !Catalog || !Catalog->IsValidVehicleId(PS->GetSelectedVehicleId())))
	{
		RequestingPC->ClientNotifyLobbyError(TEXT("Cannot ready up without a validated vehicle selection."));
		return;
	}

	UE_LOG(LogTemp, Log, TEXT("DS2Lobby: '%s' ready = %s."), *PS->GetEffectiveDisplayName(), bNewReady ? TEXT("yes") : TEXT("no"));
	PS->AuthSetReady(bNewReady);
	RefreshLobbyReadinessAndMetadata();
}

void ADS2LobbyGameMode::HandleSelectTrack(ADS2LobbyPlayerController* RequestingPC, FName TrackId)
{
	if (!HasAuthority() || !RequestingPC)
	{
		return;
	}

	ADS2PlayerState* PS = RequestingPC->GetPlayerState<ADS2PlayerState>();
	if (!PS || !PS->IsHost())
	{
		UE_LOG(LogTemp, Warning, TEXT("DS2Security: Non-host '%s' attempted to change track to '%s'."),
			PS ? *PS->GetEffectiveDisplayName() : TEXT("Unknown"), *TrackId.ToString());
		RequestingPC->ClientNotifyLobbyError(TEXT("Only the lobby host can change the track."));
		return;
	}

	const UDS2CatalogSubsystem* Catalog = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2CatalogSubsystem>() : nullptr;
	if (!Catalog || !Catalog->IsValidTrackId(TrackId) || !Catalog->DoesTrackMapExist(TrackId))
	{
		UE_LOG(LogTemp, Warning, TEXT("DS2Security: Host selected invalid or missing track '%s'."), *TrackId.ToString());
		RequestingPC->ClientNotifyLobbyError(TEXT("Selected track is invalid or missing from the project."));
		return;
	}

	if (ADS2LobbyGameState* LobbyGS = GetGameState<ADS2LobbyGameState>())
	{
		if (LobbyGS->GetLobbyPhase() == EDS2LobbyPhase::StartingRace)
		{
			return;
		}
		UE_LOG(LogTemp, Log, TEXT("DS2Lobby: Host '%s' selected track '%s'."), *PS->GetEffectiveDisplayName(), *TrackId.ToString());
		LobbyGS->AuthSetSelectedTrackId(TrackId);
	}

	RefreshLobbyReadinessAndMetadata();
}

void ADS2LobbyGameMode::HandleStartRace(ADS2LobbyPlayerController* RequestingPC)
{
	if (!HasAuthority() || !RequestingPC)
	{
		return;
	}

	ADS2PlayerState* PS = RequestingPC->GetPlayerState<ADS2PlayerState>();
	if (!PS || !PS->IsHost())
	{
		UE_LOG(LogTemp, Warning, TEXT("DS2Security: Non-host '%s' attempted to start race."),
			PS ? *PS->GetEffectiveDisplayName() : TEXT("Unknown"));
		RequestingPC->ClientNotifyLobbyError(TEXT("Only the lobby host can start the race."));
		return;
	}

	FString FailureReason;
	if (!ValidateLobbyForRaceStart(FailureReason))
	{
		UE_LOG(LogTemp, Warning, TEXT("DS2Lobby: Race start blocked: %s"), *FailureReason);
		RequestingPC->ClientNotifyLobbyError(FailureReason);
		return;
	}

	ADS2LobbyGameState* LobbyGS = GetGameState<ADS2LobbyGameState>();
	const UDS2CatalogSubsystem* Catalog = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2CatalogSubsystem>() : nullptr;
	FDS2TrackDefinition TrackDef;
	if (!LobbyGS || !Catalog || !Catalog->FindTrackById(LobbyGS->GetSelectedTrackId(), TrackDef))
	{
		RequestingPC->ClientNotifyLobbyError(TEXT("Failed to resolve selected track."));
		return;
	}

	const FString MapPackagePath = TrackDef.GetMapPackagePath();
	if (!FPackageName::DoesPackageExist(MapPackagePath))
	{
		RequestingPC->ClientNotifyLobbyError(TEXT("Selected race map does not exist."));
		return;
	}

	LobbyGS->AuthSetLobbyPhase(EDS2LobbyPhase::StartingRace);
	LobbyGS->AuthSetStatusMessage(FString::Printf(TEXT("Starting race on %s..."), *TrackDef.DisplayName.ToString()));

	if (UDS2OnlineSubsystem* OnlineSub = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2OnlineSubsystem>() : nullptr)
	{
		// Cache every connected player's validated vehicle in OnlineSubsystem before travel
		for (APlayerState* MemberPS : LobbyGS->PlayerArray)
		{
			if (const ADS2PlayerState* DS2PS = Cast<ADS2PlayerState>(MemberPS))
			{
				OnlineSub->RecordServerValidatedVehicle(DS2PS->GetPlayerUniqueKey(), DS2PS->GetSelectedVehicleId());
			}
		}
		OnlineSub->UpdateLobbySessionMetadata(TrackDef.DisplayName.ToString(), TEXT("InRace"), LobbyGS->GetCurrentPlayerCount());
	}

	const FString TravelURL = MapPackagePath + FString::Printf(TEXT("?game=/Script/DS2.DS2RaceGameMode?listen?Track=%s"), *TrackDef.TrackId.ToString());
	UE_LOG(LogTemp, Log, TEXT("DS2Lobby: Host initiating authoritative ServerTravel to '%s'."), *TravelURL);
	if (UWorld* World = GetWorld())
	{
		World->ServerTravel(TravelURL);
	}
}

bool ADS2LobbyGameMode::ValidateLobbyForRaceStart(FString& OutReason) const
{
	const ADS2LobbyGameState* LobbyGS = GetGameState<ADS2LobbyGameState>();
	if (!LobbyGS)
	{
		OutReason = TEXT("Lobby state unavailable.");
		return false;
	}

	if (LobbyGS->GetLobbyPhase() == EDS2LobbyPhase::StartingRace || LobbyGS->GetLobbyPhase() == EDS2LobbyPhase::InRace)
	{
		OutReason = TEXT("Race transition already in progress.");
		return false;
	}

	if (LobbyGS->PlayerArray.IsEmpty())
	{
		OutReason = TEXT("No players are in the lobby.");
		return false;
	}

	const UDS2CatalogSubsystem* Catalog = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2CatalogSubsystem>() : nullptr;
	if (!Catalog)
	{
		OutReason = TEXT("Catalog subsystem unavailable.");
		return false;
	}

	if (!Catalog->DoesTrackMapExist(LobbyGS->GetSelectedTrackId()))
	{
		OutReason = TEXT("Selected track is invalid or missing.");
		return false;
	}

	for (const APlayerState* BasePS : LobbyGS->PlayerArray)
	{
		const ADS2PlayerState* DS2PS = Cast<ADS2PlayerState>(BasePS);
		if (!DS2PS)
		{
			OutReason = TEXT("Invalid player state in lobby.");
			return false;
		}
		if (!DS2PS->IsVehicleLocked() || !Catalog->IsValidVehicleId(DS2PS->GetSelectedVehicleId()))
		{
			OutReason = FString::Printf(TEXT("%s has an invalid or uncommitted vehicle selection."), *DS2PS->GetEffectiveDisplayName());
			return false;
		}
		if (!DS2PS->IsReady())
		{
			OutReason = FString::Printf(TEXT("Waiting for %s to ready up."), *DS2PS->GetEffectiveDisplayName());
			return false;
		}
	}

	return true;
}

void ADS2LobbyGameMode::RefreshLobbyReadinessAndMetadata()
{
	ADS2LobbyGameState* LobbyGS = GetGameState<ADS2LobbyGameState>();
	if (!LobbyGS || LobbyGS->GetLobbyPhase() == EDS2LobbyPhase::StartingRace)
	{
		return;
	}

	FString Reason;
	const bool bReadyToStart = ValidateLobbyForRaceStart(Reason);
	LobbyGS->AuthSetCanStartRace(bReadyToStart);
	LobbyGS->AuthSetLobbyPhase(bReadyToStart ? EDS2LobbyPhase::ReadyToStart : EDS2LobbyPhase::WaitingForPlayers);
	LobbyGS->AuthSetStatusMessage(bReadyToStart ? TEXT("All drivers ready! Host may start the race.") : Reason);

	if (UDS2OnlineSubsystem* OnlineSub = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2OnlineSubsystem>() : nullptr)
	{
		const UDS2CatalogSubsystem* Catalog = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2CatalogSubsystem>() : nullptr;
		FString TrackName = TEXT("Desert Town");
		if (Catalog)
		{
			FDS2TrackDefinition TrackDef;
			if (Catalog->FindTrackById(LobbyGS->GetSelectedTrackId(), TrackDef))
			{
				TrackName = TrackDef.DisplayName.ToString();
			}
		}
		OnlineSub->UpdateLobbySessionMetadata(TrackName, TEXT("Lobby"), LobbyGS->GetCurrentPlayerCount());
	}
}
