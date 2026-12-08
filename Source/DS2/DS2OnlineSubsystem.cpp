#include "DS2OnlineSubsystem.h"
#include "Misc/CommandLine.h"

#include "DS2CatalogSubsystem.h"
#include "DS2PlayerProfileSubsystem.h"
#include "IOnlineSubsystemEOS.h"
#if WITH_EOS_SDK
#include "IEOSSDKManager.h"
#include "eos_sdk.h"
#include "eos_connect.h"
#endif
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameMapsSettings.h"
#include "GameFramework/PlayerController.h"
#include "Interfaces/OnlineIdentityInterface.h"
#include "Interfaces/OnlineSessionInterface.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/PackageName.h"
#include "Online/OnlineSessionNames.h"
#include "OnlineSessionSettings.h"
#include "OnlineSubsystem.h"
#include "UObject/UObjectGlobals.h"

const FName UDS2OnlineSubsystem::GameSessionName(TEXT("DS2GameSession"));
const FName UDS2OnlineSubsystem::SettingTrackName(TEXT("DS2TRACK"));
const FName UDS2OnlineSubsystem::SettingLobbyState(TEXT("DS2STATE"));
const FName UDS2OnlineSubsystem::SettingHostName(TEXT("DS2HOST"));

void UDS2OnlineSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    Collection.InitializeDependency<UDS2CatalogSubsystem>();

    bEOSAvailable = IOnlineSubsystem::Get(FName("EOS")) != nullptr;
    if (GEngine)
    {
        NetworkFailureDelegateHandle = GEngine->OnNetworkFailure().AddUObject(this, &UDS2OnlineSubsystem::HandleNetworkFailure);
        TravelFailureDelegateHandle = GEngine->OnTravelFailure().AddUObject(this, &UDS2OnlineSubsystem::HandleTravelFailure);
    }
    PostLoadMapDelegateHandle = FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &UDS2OnlineSubsystem::HandlePostLoadMap);
    UE_LOG(LogTemp, Log, TEXT("DS2: OnlineSubsystemEOS initialized: %s"), bEOSAvailable ? TEXT("YES") : TEXT("NO"));
}

void UDS2OnlineSubsystem::Deinitialize()
{
    ClearEngineDelegates();
    ClearLoginDelegate();
    ClearLogoutDelegate();
    ClearSessionDelegates();
    ClearServerValidatedVehicles();
    Super::Deinitialize();
}

IOnlineSessionPtr UDS2OnlineSubsystem::GetSessionInterface() const
{
    if (IOnlineSubsystem* Subsystem = IOnlineSubsystem::Get(FName("EOS")))
    {
        return Subsystem->GetSessionInterface();
    }
    return nullptr;
}

void UDS2OnlineSubsystem::ReportConnectionState(EDS2ConnectionState State, const FString& Message)
{
    UE_LOG(LogTemp, Log, TEXT("DS2 EOS connection [%d]: %s"), static_cast<int32>(State), *Message);
    OnConnectionStatus.Broadcast(State, Message);
}

void UDS2OnlineSubsystem::BroadcastOperationFailure(FOnDS2OnlineOperationComplete& Delegate, const FString& Message)
{
    bOperationPending = false;
    UE_LOG(LogTemp, Warning, TEXT("DS2 online operation failed: %s"), *Message);
    Delegate.Broadcast(false, Message);
}

bool UDS2OnlineSubsystem::SetSelectedVehicleId(FName VehicleId)
{
    const UDS2CatalogSubsystem* Catalog = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2CatalogSubsystem>() : nullptr;
    UDS2PlayerProfileSubsystem* Profile = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2PlayerProfileSubsystem>() : nullptr;
    if (!Catalog || !Catalog->IsValidVehicleId(VehicleId))
    {
        UE_LOG(LogTemp, Warning, TEXT("DS2Garage: Rejected invalid VehicleId '%s'."), *VehicleId.ToString());
        return false;
    }
    // Ownership is enforced by the profile: a locked car can never become the selected car.
    const EDS2SelectResult Result = Profile ? Profile->SelectOwnedVehicle(VehicleId) : EDS2SelectResult::ProfileNotReady;
    if (Result != EDS2SelectResult::Success)
    {
        UE_LOG(LogTemp, Warning, TEXT("DS2Garage: Rejected VehicleId '%s' (%s)."), *VehicleId.ToString(), *UEnum::GetValueAsString(Result));
        return false;
    }
    OnSelectedVehicleChanged.Broadcast(VehicleId);
    UE_LOG(LogTemp, Log, TEXT("DS2Garage: Selected VehicleId '%s'."), *VehicleId.ToString());
    return true;
}

FName UDS2OnlineSubsystem::GetSelectedVehicleId() const
{
    const UDS2PlayerProfileSubsystem* Profile = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2PlayerProfileSubsystem>() : nullptr;
    return Profile ? Profile->GetSelectedVehicleId() : NAME_None;
}

bool UDS2OnlineSubsystem::HasValidSelectedVehicle() const
{
    const UDS2CatalogSubsystem* Catalog = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2CatalogSubsystem>() : nullptr;
    const UDS2PlayerProfileSubsystem* Profile = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2PlayerProfileSubsystem>() : nullptr;
    const FName Id = GetSelectedVehicleId();
    return Catalog && Profile && Catalog->IsValidVehicleId(Id) && Profile->IsVehicleOwned(Id);
}

void UDS2OnlineSubsystem::ClearSelectedVehicleId()
{
    // The selection is part of the saved profile and always names an owned car; there is nothing to clear.
    OnSelectedVehicleChanged.Broadcast(GetSelectedVehicleId());
}

void UDS2OnlineSubsystem::RecordServerValidatedVehicle(const FString& PlayerKey, FName VehicleId)
{
    if (!PlayerKey.IsEmpty() && !VehicleId.IsNone())
    {
        ServerValidatedVehicles.Add(PlayerKey, VehicleId);
    }
}

bool UDS2OnlineSubsystem::GetServerValidatedVehicle(const FString& PlayerKey, FName& OutVehicleId) const
{
    if (const FName* Found = ServerValidatedVehicles.Find(PlayerKey))
    {
        OutVehicleId = *Found;
        return !OutVehicleId.IsNone();
    }
    return false;
}

void UDS2OnlineSubsystem::ClearServerValidatedVehicles()
{
    ServerValidatedVehicles.Reset();
}

FString UDS2OnlineSubsystem::GetPlayerDisplayNickname() const
{
    if (const UDS2PlayerProfileSubsystem* Profile = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2PlayerProfileSubsystem>() : nullptr)
    {
        if (Profile->HasPlayerName())
        {
            return Profile->GetPlayerName();
        }
    }
    if (IOnlineSubsystem* Subsystem = IOnlineSubsystem::Get(FName("EOS")))
    {
        if (IOnlineIdentityPtr Identity = Subsystem->GetIdentityInterface(); Identity.IsValid())
        {
            if (Identity->GetLoginStatus(0) == ELoginStatus::LoggedIn)
            {
                const FString Nickname = Identity->GetPlayerNickname(0).TrimStartAndEnd();
                if (!Nickname.IsEmpty())
                {
                    return Nickname;
                }
            }
        }
    }

    const FString PlayerId = GetEOSPlayerID();
    if (!PlayerId.IsEmpty())
    {
        return FString::Printf(TEXT("Driver-%s"), *PlayerId.Right(6));
    }

    return FString(FPlatformProcess::ComputerName());
}

void UDS2OnlineSubsystem::HostLobbySession(int32 MaxPlayers)
{
    if (!HasValidSelectedVehicle())
    {
        BroadcastOperationFailure(OnHostComplete, TEXT("Select a vehicle in the Multiplayer Garage before hosting."));
        return;
    }

    HostSession(GetLobbyMapPath(), FMath::Clamp(MaxPlayers, 2, 8));
}

void UDS2OnlineSubsystem::HostSession(const FString& MapPath, int32 MaxPlayers)
{
    if (bOperationPending || bLoginPending || bLogoutPending)
    {
        BroadcastOperationFailure(OnHostComplete, TEXT("Another online operation is already in progress."));
        return;
    }
    if (!IsEOSLoggedIn())
    {
        BroadcastOperationFailure(OnHostComplete, TEXT("Sign in to EOS before hosting."));
        return;
    }
    if (!HasValidSelectedVehicle())
    {
        BroadcastOperationFailure(OnHostComplete, TEXT("Select a valid vehicle before hosting a multiplayer lobby."));
        return;
    }

    IOnlineSessionPtr Sessions = GetSessionInterface();
    if (!Sessions.IsValid())
    {
        BroadcastOperationFailure(OnHostComplete, TEXT("EOS session interface is unavailable."));
        return;
    }
    if (Sessions->GetNamedSession(GameSessionName))
    {
        BroadcastOperationFailure(OnHostComplete, TEXT("A session already exists. Leave it before hosting another."));
        return;
    }
    if (MapPath.IsEmpty() || !FPackageName::DoesPackageExist(MapPath))
    {
        BroadcastOperationFailure(OnHostComplete, TEXT("The requested lobby or race map does not exist."));
        return;
    }

    ClearServerValidatedVehicles();
    PendingMapPath = MapPath;

    const UDS2CatalogSubsystem* Catalog = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2CatalogSubsystem>() : nullptr;
    FString DefaultTrackDisplay = TEXT("Desert Town");
    if (Catalog)
    {
        FDS2TrackDefinition DefaultTrack;
        if (Catalog->FindTrackById(Catalog->GetDefaultTrackId(), DefaultTrack))
        {
            DefaultTrackDisplay = DefaultTrack.DisplayName.ToString();
        }
    }

    FOnlineSessionSettings Settings;
    Settings.NumPublicConnections = FMath::Clamp(MaxPlayers, 2, 8);
    Settings.bIsLANMatch = false;
    Settings.bShouldAdvertise = true;
    Settings.bAllowJoinInProgress = true;
    Settings.bAllowJoinViaPresence = true;
    Settings.bUsesPresence = true;
    Settings.bUseLobbiesIfAvailable = true;
    Settings.Set(SETTING_MAPNAME, MapPath, EOnlineDataAdvertisementType::ViaOnlineService);
    Settings.Set(SEARCH_KEYWORDS, FString(TEXT("DS2")), EOnlineDataAdvertisementType::ViaOnlineService);
    Settings.Set(SettingTrackName, DefaultTrackDisplay, EOnlineDataAdvertisementType::ViaOnlineService);
    Settings.Set(SettingLobbyState, FString(TEXT("Lobby")), EOnlineDataAdvertisementType::ViaOnlineService);
    Settings.Set(SettingHostName, GetPlayerDisplayNickname(), EOnlineDataAdvertisementType::ViaOnlineService);

    CreateSessionDelegateHandle = Sessions->AddOnCreateSessionCompleteDelegate_Handle(
        FOnCreateSessionCompleteDelegate::CreateUObject(this, &UDS2OnlineSubsystem::HandleCreateSessionComplete));
    bOperationPending = true;
    if (!Sessions->CreateSession(0, GameSessionName, Settings))
    {
        ClearSessionDelegates();
        BroadcastOperationFailure(OnHostComplete, TEXT("The host request was rejected."));
    }
}

void UDS2OnlineSubsystem::HandleCreateSessionComplete(FName SessionName, bool bWasSuccessful)
{
    IOnlineSessionPtr Sessions = GetSessionInterface();
    if (Sessions.IsValid() && CreateSessionDelegateHandle.IsValid())
    {
        Sessions->ClearOnCreateSessionCompleteDelegate_Handle(CreateSessionDelegateHandle);
    }
    CreateSessionDelegateHandle.Reset();
    bOperationPending = false;

    if (!bWasSuccessful)
    {
        OnHostComplete.Broadcast(false, TEXT("EOS could not create the lobby session."));
        return;
    }

    bHostSessionCreated = true;
    UWorld* World = GetWorld();
    if (!World || PendingMapPath.IsEmpty())
    {
        DestroySessionAfterFailedHostTravel(TEXT("The listen server could not start because the lobby map is unavailable."));
        return;
    }

    bHostTravelPending = true;
    ReportConnectionState(EDS2ConnectionState::TravelStarted, TEXT("EOS lobby created; opening listen server."));
    const FString TravelURL = FString::Printf(TEXT("%s?listen?VehicleId=%s"), *PendingMapPath, *GetSelectedVehicleId().ToString());
    World->ServerTravel(TravelURL);
    OnHostComplete.Broadcast(true, TEXT("EOS lobby created. Traveling to lobby..."));
}

void UDS2OnlineSubsystem::FindSessions(int32 MaxResults)
{
    auto FailSearch = [this](const FString& Message)
    {
        bOperationPending = false;
        UE_LOG(LogTemp, Warning, TEXT("DS2 session search failed: %s"), *Message);
        OnSessionSearchComplete.Broadcast(false, {}, Message);
    };

    if (bOperationPending || bLoginPending || bLogoutPending)
    {
        FailSearch(TEXT("Another online operation is already in progress."));
        return;
    }
    if (!IsEOSLoggedIn())
    {
        FailSearch(TEXT("Sign in to EOS before searching for lobbies."));
        return;
    }
    IOnlineSessionPtr Sessions = GetSessionInterface();
    if (!Sessions.IsValid())
    {
        FailSearch(TEXT("EOS session interface is unavailable."));
        return;
    }

    SessionSearch = MakeShared<FOnlineSessionSearch>();
    SessionSearch->MaxSearchResults = FMath::Clamp(MaxResults, 1, 100);
    SessionSearch->bIsLanQuery = false;
    SessionSearch->QuerySettings.Set(SEARCH_LOBBIES, true, EOnlineComparisonOp::Equals);
    SessionSearch->QuerySettings.Set(SEARCH_KEYWORDS, FString(TEXT("DS2")), EOnlineComparisonOp::Equals);

    FindSessionsDelegateHandle = Sessions->AddOnFindSessionsCompleteDelegate_Handle(
        FOnFindSessionsCompleteDelegate::CreateUObject(this, &UDS2OnlineSubsystem::HandleFindSessionsComplete));
    bOperationPending = true;
    if (!Sessions->FindSessions(0, SessionSearch.ToSharedRef()))
    {
        ClearSessionDelegates();
        FailSearch(TEXT("The session search request was rejected."));
    }
}

void UDS2OnlineSubsystem::HandleFindSessionsComplete(bool bWasSuccessful)
{
    IOnlineSessionPtr Sessions = GetSessionInterface();
    if (Sessions.IsValid() && FindSessionsDelegateHandle.IsValid())
    {
        Sessions->ClearOnFindSessionsCompleteDelegate_Handle(FindSessionsDelegateHandle);
    }
    FindSessionsDelegateHandle.Reset();
    bOperationPending = false;

    TArray<FDS2SessionInfo> Results;
    if (bWasSuccessful && SessionSearch.IsValid())
    {
        for (int32 Index = 0; Index < SessionSearch->SearchResults.Num(); ++Index)
        {
            const FOnlineSessionSearchResult& Found = SessionSearch->SearchResults[Index];
            FDS2SessionInfo& Info = Results.AddDefaulted_GetRef();
            Info.SearchResultIndex = Index;
            Info.SessionId = Found.GetSessionIdStr();
            Info.OpenSlots = Found.Session.NumOpenPublicConnections;
            Info.MaxPlayers = Found.Session.SessionSettings.NumPublicConnections;
            Info.CurrentPlayers = FMath::Max(1, Info.MaxPlayers - Info.OpenSlots);

            Found.Session.SessionSettings.Get(SettingHostName, Info.HostName);
            if (Info.HostName.IsEmpty())
            {
                Info.HostName = Found.Session.OwningUserName;
            }
            if (Info.HostName.IsEmpty())
            {
                Info.HostName = FString::Printf(TEXT("Host-%s"), *Info.SessionId.Right(6));
            }

            Found.Session.SessionSettings.Get(SETTING_MAPNAME, Info.MapName);
            Found.Session.SessionSettings.Get(SettingTrackName, Info.TrackName);
            if (Info.TrackName.IsEmpty())
            {
                Info.TrackName = TEXT("Desert Town");
            }
            Found.Session.SessionSettings.Get(SettingLobbyState, Info.LobbyState);
            if (Info.LobbyState.IsEmpty())
            {
                Info.LobbyState = TEXT("Lobby");
            }
        }
    }

    OnSessionSearchComplete.Broadcast(bWasSuccessful, Results, bWasSuccessful ? TEXT("") : TEXT("EOS session search failed."));
}

void UDS2OnlineSubsystem::JoinSessionByIndex(int32 SearchResultIndex)
{
    if (bOperationPending || bLoginPending || bLogoutPending)
    {
        BroadcastOperationFailure(OnJoinComplete, TEXT("Another online operation is already in progress."));
        return;
    }
    if (!IsEOSLoggedIn())
    {
        BroadcastOperationFailure(OnJoinComplete, TEXT("Sign in to EOS before joining a lobby."));
        return;
    }
    if (!HasValidSelectedVehicle())
    {
        BroadcastOperationFailure(OnJoinComplete, TEXT("Select a vehicle in the Multiplayer Garage before joining a lobby."));
        return;
    }
    if (!SessionSearch.IsValid() || !SessionSearch->SearchResults.IsValidIndex(SearchResultIndex))
    {
        BroadcastOperationFailure(OnJoinComplete, TEXT("Choose a lobby from the latest search results."));
        return;
    }

    const FOnlineSessionSearchResult& DesiredSession = SessionSearch->SearchResults[SearchResultIndex];
    FString AdvertisedState;
    DesiredSession.Session.SessionSettings.Get(SettingLobbyState, AdvertisedState);
    if (AdvertisedState.Equals(TEXT("InRace"), ESearchCase::IgnoreCase))
    {
        BroadcastOperationFailure(OnJoinComplete, TEXT("That race has already started. Choose an open lobby."));
        return;
    }
    if (DesiredSession.Session.NumOpenPublicConnections <= 0)
    {
        BroadcastOperationFailure(OnJoinComplete, TEXT("That lobby is already full."));
        return;
    }

    IOnlineSessionPtr Sessions = GetSessionInterface();
    if (!Sessions.IsValid())
    {
        BroadcastOperationFailure(OnJoinComplete, TEXT("EOS session interface is unavailable."));
        return;
    }

    JoinSessionDelegateHandle = Sessions->AddOnJoinSessionCompleteDelegate_Handle(
        FOnJoinSessionCompleteDelegate::CreateUObject(this, &UDS2OnlineSubsystem::HandleJoinSessionComplete));
    bOperationPending = true;
    if (!Sessions->JoinSession(0, GameSessionName, DesiredSession))
    {
        ClearSessionDelegates();
        BroadcastOperationFailure(OnJoinComplete, TEXT("The join request was rejected."));
    }
}

void UDS2OnlineSubsystem::HandleJoinSessionComplete(FName SessionName, EOnJoinSessionCompleteResult::Type Result)
{
    IOnlineSessionPtr Sessions = GetSessionInterface();
    if (Sessions.IsValid() && JoinSessionDelegateHandle.IsValid())
    {
        Sessions->ClearOnJoinSessionCompleteDelegate_Handle(JoinSessionDelegateHandle);
    }
    JoinSessionDelegateHandle.Reset();
    bOperationPending = false;

    FString ConnectString;
    if (Result != EOnJoinSessionCompleteResult::Success || !Sessions.IsValid() || !Sessions->GetResolvedConnectString(GameSessionName, ConnectString))
    {
        OnJoinComplete.Broadcast(false, TEXT("EOS could not resolve the host P2P address."));
        BeginSessionDestroy(false, false);
        return;
    }
    APlayerController* Controller = UGameplayStatics::GetPlayerController(this, 0);
    if (!Controller)
    {
        OnJoinComplete.Broadcast(false, TEXT("No local player controller is available."));
        BeginSessionDestroy(false, false);
        return;
    }

    // Pass the locally committed VehicleId on travel URL; server validates and locks it.
    if (HasValidSelectedVehicle())
    {
        ConnectString += FString::Printf(TEXT("?VehicleId=%s"), *GetSelectedVehicleId().ToString());
    }

    bClientTravelPending = true;
    ReportConnectionState(EDS2ConnectionState::SessionJoined, TEXT("EOS lobby joined; resolving gameplay connection."));
    Controller->ClientTravel(ConnectString, TRAVEL_Absolute);
    ReportConnectionState(EDS2ConnectionState::TravelStarted, TEXT("EOS P2P client travel started."));
    OnJoinComplete.Broadcast(true, TEXT("Lobby joined; connecting to host..."));
}

void UDS2OnlineSubsystem::UpdateLobbySessionMetadata(const FString& TrackName, const FString& LobbyState, int32 CurrentPlayers)
{
    IOnlineSessionPtr Sessions = GetSessionInterface();
    if (!Sessions.IsValid())
    {
        return;
    }
    FNamedOnlineSession* Session = Sessions->GetNamedSession(GameSessionName);
    if (!Session || !Session->bHosting)
    {
        return;
    }

    FOnlineSessionSettings UpdatedSettings = Session->SessionSettings;
    UpdatedSettings.bAllowJoinInProgress = !LobbyState.Equals(TEXT("InRace"), ESearchCase::IgnoreCase);
    UpdatedSettings.Set(SettingTrackName, TrackName, EOnlineDataAdvertisementType::ViaOnlineService);
    UpdatedSettings.Set(SettingLobbyState, LobbyState, EOnlineDataAdvertisementType::ViaOnlineService);
    UpdatedSettings.Set(SettingHostName, GetPlayerDisplayNickname(), EOnlineDataAdvertisementType::ViaOnlineService);
    Sessions->UpdateSession(GameSessionName, UpdatedSettings, true);
}

bool UDS2OnlineSubsystem::IsInActiveSession() const
{
    IOnlineSessionPtr Sessions = GetSessionInterface();
    return Sessions.IsValid() && Sessions->GetNamedSession(GameSessionName) != nullptr;
}

void UDS2OnlineSubsystem::LeaveSession()
{
    BeginSessionDestroy(false, false);
}

void UDS2OnlineSubsystem::BeginSessionDestroy(bool bReturnToMenu, bool bLogoutAfterDestroy)
{
    bReturnToMenuPending |= bReturnToMenu;
    bLogoutAfterSessionDestroy |= bLogoutAfterDestroy;
    IOnlineSessionPtr Sessions = GetSessionInterface();
    if (!Sessions.IsValid() || !Sessions->GetNamedSession(GameSessionName))
    {
        bOperationPending = false;
        ClearServerValidatedVehicles();
        if (bLogoutAfterSessionDestroy)
        {
            bLogoutAfterSessionDestroy = false;
            StartLogout();
        }
        if (bReturnToMenuPending)
        {
            bReturnToMenuPending = false;
            TravelToConfiguredMainMenu();
        }
        return;
    }
    if (DestroySessionDelegateHandle.IsValid())
    {
        return;
    }
    DestroySessionDelegateHandle = Sessions->AddOnDestroySessionCompleteDelegate_Handle(
        FOnDestroySessionCompleteDelegate::CreateUObject(this, &UDS2OnlineSubsystem::HandleDestroySessionComplete));
    bOperationPending = true;
    if (!Sessions->DestroySession(GameSessionName))
    {
        ClearSessionDelegates();
        BroadcastOperationFailure(OnLeaveComplete, TEXT("The leave request was rejected."));
        // Never strand the player in a dead race/lobby because EOS refused the destroy call.
        if (bReturnToMenuPending)
        {
            bReturnToMenuPending = false;
            TravelToConfiguredMainMenu();
        }
    }
}

void UDS2OnlineSubsystem::HandleDestroySessionComplete(FName SessionName, bool bWasSuccessful)
{
    IOnlineSessionPtr Sessions = GetSessionInterface();
    if (Sessions.IsValid() && DestroySessionDelegateHandle.IsValid())
    {
        Sessions->ClearOnDestroySessionCompleteDelegate_Handle(DestroySessionDelegateHandle);
    }
    DestroySessionDelegateHandle.Reset();
    bOperationPending = false;
    bHostSessionCreated = false;
    ClearServerValidatedVehicles();

    OnLeaveComplete.Broadcast(bWasSuccessful, bWasSuccessful ? TEXT("EOS session closed.") : TEXT("EOS could not close the session."));
    if (!bWasSuccessful)
    {
        ReportConnectionState(EDS2ConnectionState::Failed, TEXT("EOS session cleanup failed."));
    }
    if (bLogoutAfterSessionDestroy)
    {
        bLogoutAfterSessionDestroy = false;
        StartLogout();
    }
    if (bReturnToMenuPending)
    {
        bReturnToMenuPending = false;
        TravelToConfiguredMainMenu();
    }
}

void UDS2OnlineSubsystem::ReturnToMainMenu()
{
    ReportConnectionState(EDS2ConnectionState::ReturningToMenu, TEXT("Leaving EOS session before returning to the main menu."));
    BeginSessionDestroy(true, false);
}

void UDS2OnlineSubsystem::SetSoloEventOptions(bool bTimedEvent, EDS2EventDifficulty Difficulty)
{
    bSoloTimedEvent = bTimedEvent;
    SoloDifficulty = Difficulty;
}

void UDS2OnlineSubsystem::StartSoloRace(FName TrackId)
{
    const UDS2CatalogSubsystem* Catalog = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2CatalogSubsystem>() : nullptr;
    FString MapPath = GetSoloRaceMapPath();
    if (Catalog)
    {
        const FName EffectiveTrackId = TrackId.IsNone() ? Catalog->GetDefaultTrackId() : TrackId;
        FDS2TrackDefinition TrackDef;
        if (Catalog->FindTrackById(EffectiveTrackId, TrackDef) && FPackageName::DoesPackageExist(TrackDef.GetMapPackagePath()))
        {
            MapPath = TrackDef.GetMapPackagePath();
        }
    }

    // The profile always selects an owned car (the starter car on a new profile).

    if (!MapPath.IsEmpty() && FPackageName::DoesPackageExist(MapPath))
    {
        FString Options = TEXT("game=/Script/DS2.DS2RaceGameMode");
        if (HasValidSelectedVehicle())
        {
            Options += FString::Printf(TEXT("?VehicleId=%s"), *GetSelectedVehicleId().ToString());
        }
        if (Catalog)
        {
            // The race GameMode reads ?Track= for the track name, laps and results header.
            const FName EffectiveTrackId = TrackId.IsNone() ? Catalog->GetDefaultTrackId() : TrackId;
            Options += FString::Printf(TEXT("?Track=%s"), *EffectiveTrackId.ToString());
        }
        Options += FString::Printf(TEXT("?Difficulty=%s"), *StaticEnum<EDS2EventDifficulty>()->GetNameStringByValue(static_cast<int64>(SoloDifficulty)));
        if (bSoloTimedEvent)
        {
            Options += TEXT("?Mode=Timed"); // the race GameMode validates it against DA_DS2TimedEvents
        }
        UE_LOG(LogTemp, Log, TEXT("DS2 solo race: %s %s"), *MapPath, *Options);
        UGameplayStatics::OpenLevel(this, FName(*MapPath), true, Options);
    }
}

FString UDS2OnlineSubsystem::GetMainMenuMapPath() const
{
    FString MapPath;
    GConfig->GetString(TEXT("DS2Online"), TEXT("MainMenuMapPath"), MapPath, GGameIni);
    if (!MapPath.IsEmpty())
    {
        return MapPath;
    }
    const FString DefaultMap = UGameMapsSettings::GetGameDefaultMap();
    return DefaultMap.IsEmpty() ? FString(TEXT("/Game/DS2_Work/Maps/Frontend/DS2_MainMenu")) : DefaultMap;
}

FString UDS2OnlineSubsystem::GetLobbyMapPath() const
{
    FString MapPath;
    GConfig->GetString(TEXT("DS2Online"), TEXT("LobbyMapPath"), MapPath, GGameIni);
    return MapPath.IsEmpty() ? FString(TEXT("/Game/DS2_Work/Maps/Frontend/DS2_Lobby")) : MapPath;
}

FString UDS2OnlineSubsystem::GetTransitionMapPath() const
{
    FString MapPath;
    GConfig->GetString(TEXT("DS2Online"), TEXT("TransitionMapPath"), MapPath, GGameIni);
    return MapPath.IsEmpty() ? FString(TEXT("/Game/DS2_Work/Maps/Frontend/DS2_Transition")) : MapPath;
}

FString UDS2OnlineSubsystem::GetSoloRaceMapPath() const
{
    FString MapPath;
    GConfig->GetString(TEXT("DS2Online"), TEXT("SoloMapPath"), MapPath, GGameIni);
    return MapPath.IsEmpty() ? FString(TEXT("/Game/DS2_Work/Maps/Tracks/DS2_Track_DesertTown")) : MapPath;
}

void UDS2OnlineSubsystem::TravelToConfiguredMainMenu()
{
    const FString MapPath = GetMainMenuMapPath();
    if (MapPath.IsEmpty())
    {
        ReportConnectionState(EDS2ConnectionState::Failed, TEXT("No main menu map is configured."));
        return;
    }
    UGameplayStatics::OpenLevel(this, FName(*MapPath), true);
}

void UDS2OnlineSubsystem::DestroySessionAfterFailedHostTravel(const FString& ErrorMessage)
{
    bHostTravelPending = false;
    ReportConnectionState(EDS2ConnectionState::Failed, ErrorMessage);
    OnHostComplete.Broadcast(false, ErrorMessage);
    BeginSessionDestroy(false, false);
}

void UDS2OnlineSubsystem::HandleNetworkFailure(UWorld* World, UNetDriver* NetDriver, ENetworkFailure::Type FailureType, const FString& ErrorString)
{
    if (!bClientTravelPending && !bHostTravelPending && !bHostSessionCreated && !IsInActiveSession())
    {
        return;
    }
    const FString Message = FString::Printf(TEXT("Network failure (%d): %s"), static_cast<int32>(FailureType), *ErrorString);
    bClientTravelPending = false;
    if (bHostTravelPending)
    {
        DestroySessionAfterFailedHostTravel(Message);
    }
    else
    {
        ReportConnectionState(EDS2ConnectionState::Disconnected, Message);
        BeginSessionDestroy(true, false);
    }
}

void UDS2OnlineSubsystem::HandleTravelFailure(UWorld* World, ETravelFailure::Type FailureType, const FString& ErrorString)
{
    if (!bClientTravelPending && !bHostTravelPending)
    {
        return;
    }
    const FString Message = FString::Printf(TEXT("Travel failure (%d): %s"), static_cast<int32>(FailureType), *ErrorString);
    bClientTravelPending = false;
    if (bHostTravelPending)
    {
        DestroySessionAfterFailedHostTravel(Message);
    }
    else
    {
        ReportConnectionState(EDS2ConnectionState::Failed, Message);
        BeginSessionDestroy(true, false);
    }
}

void UDS2OnlineSubsystem::HandlePostLoadMap(UWorld* LoadedWorld)
{
    if (bClientTravelPending)
    {
        bClientTravelPending = false;
        ReportConnectionState(EDS2ConnectionState::Connected, TEXT("Connected to EOS listen server."));
    }
    if (bHostTravelPending)
    {
        bHostTravelPending = false;
        ReportConnectionState(EDS2ConnectionState::Connected, TEXT("EOS listen server is running."));
    }
}

void UDS2OnlineSubsystem::ClearSessionDelegates()
{
    IOnlineSessionPtr Sessions = GetSessionInterface();
    if (Sessions.IsValid())
    {
        if (CreateSessionDelegateHandle.IsValid()) Sessions->ClearOnCreateSessionCompleteDelegate_Handle(CreateSessionDelegateHandle);
        if (FindSessionsDelegateHandle.IsValid()) Sessions->ClearOnFindSessionsCompleteDelegate_Handle(FindSessionsDelegateHandle);
        if (JoinSessionDelegateHandle.IsValid()) Sessions->ClearOnJoinSessionCompleteDelegate_Handle(JoinSessionDelegateHandle);
        if (DestroySessionDelegateHandle.IsValid()) Sessions->ClearOnDestroySessionCompleteDelegate_Handle(DestroySessionDelegateHandle);
    }
    CreateSessionDelegateHandle.Reset();
    FindSessionsDelegateHandle.Reset();
    JoinSessionDelegateHandle.Reset();
    DestroySessionDelegateHandle.Reset();
    bOperationPending = false;
}

void UDS2OnlineSubsystem::ClearEngineDelegates()
{
    if (GEngine)
    {
        if (NetworkFailureDelegateHandle.IsValid()) GEngine->OnNetworkFailure().Remove(NetworkFailureDelegateHandle);
        if (TravelFailureDelegateHandle.IsValid()) GEngine->OnTravelFailure().Remove(TravelFailureDelegateHandle);
    }
    if (PostLoadMapDelegateHandle.IsValid()) FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(PostLoadMapDelegateHandle);
    NetworkFailureDelegateHandle.Reset();
    TravelFailureDelegateHandle.Reset();
    PostLoadMapDelegateHandle.Reset();
}

bool UDS2OnlineSubsystem::IsEOSSubsystemAvailable() const
{
    return IOnlineSubsystem::Get(FName("EOS")) != nullptr;
}

FString UDS2OnlineSubsystem::GetOnlineSystemStatus() const
{
    return IsEOSSubsystemAvailable() ? TEXT("OnlineSubsystemEOS Available") : TEXT("OnlineSubsystemEOS Unavailable");
}

void UDS2OnlineSubsystem::LoginToEOS()
{
    if (bLoginPending)
    {
        OnEOSLoginComplete.Broadcast(false, TEXT("EOS login is already in progress."));
        return;
    }
    RestoreUseEAS(); // Epic account sign-in always goes through Epic Account Services
    if (bLogoutPending)
    {
        OnEOSLoginComplete.Broadcast(false, TEXT("EOS logout is in progress."));
        return;
    }
    IOnlineSubsystem* Subsystem = IOnlineSubsystem::Get(FName("EOS"));
    IOnlineIdentityPtr Identity = Subsystem ? Subsystem->GetIdentityInterface() : nullptr;
    if (!Identity.IsValid())
    {
        OnEOSLoginComplete.Broadcast(false, TEXT("EOS identity interface is unavailable."));
        return;
    }
    if (Identity->GetLoginStatus(0) == ELoginStatus::LoggedIn)
    {
        OnEOSLoginComplete.Broadcast(true, GetEOSPlayerID());
        return;
    }
    ClearLoginDelegate();
    LoginDelegateHandle = Identity->AddOnLoginCompleteDelegate_Handle(
        0, FOnLoginCompleteDelegate::CreateUObject(this, &UDS2OnlineSubsystem::HandleLoginComplete));
    bLoginPending = true;
    FOnlineAccountCredentials Credentials;
    // Development: launch with -DS2DevAuth=<CredentialName> [-DS2DevAuthHost=localhost:6300]
    // to log in through the EOS Developer Authentication Tool. This lets two game instances
    // on one PC use two different Epic accounts. Without the flag, players use the Account Portal.
    FString DevCredName;
    if (FParse::Value(FCommandLine::Get(), TEXT("DS2DevAuth="), DevCredName) && !DevCredName.IsEmpty())
    {
        FString DevHost = TEXT("localhost:6300");
        FParse::Value(FCommandLine::Get(), TEXT("DS2DevAuthHost="), DevHost);
        Credentials.Type = TEXT("developer");
        Credentials.Id = DevHost;
        Credentials.Token = DevCredName;
        UE_LOG(LogTemp, Log, TEXT("DS2 EOS: logging in with Developer Auth Tool at %s as '%s'."), *DevHost, *DevCredName);
    }
    else
    {
        Credentials.Type = TEXT("accountportal");
    }
    if (!Identity->Login(0, Credentials))
    {
        bLoginPending = false;
        ClearLoginDelegate();
        OnEOSLoginComplete.Broadcast(false, FString::Printf(TEXT("EOS %s login request was rejected."), *Credentials.Type));
    }
}

void UDS2OnlineSubsystem::HandleLoginComplete(int32 LocalUserNum, bool bWasSuccessful, const FUniqueNetId& UserId, const FString& Error)
{
    bLoginPending = false;
    ClearLoginDelegate();
    if (bGuestLoginPending)
    {
        bGuestLoginPending = false;
        bGuestLogin = bWasSuccessful;
        if (!bWasSuccessful)
        {
            RestoreUseEAS();
            UE_LOG(LogTemp, Error, TEXT("DS2 EOS guest: OnlineSubsystemEOS Connect login failed: %s"), *Error);
            OnEOSLoginComplete.Broadcast(false, FString::Printf(TEXT("Guest sign-in failed: %s"), *Error));
            return;
        }
        UE_LOG(LogTemp, Log, TEXT("DS2 EOS guest: signed in with Device ID as %s."), *UserId.ToString());
    }
    OnEOSLoginComplete.Broadcast(bWasSuccessful, bWasSuccessful ? UserId.ToString() : Error);
}

// =====================================================================================
// Guest sign-in (EOS Connect Device ID)
// =====================================================================================
#if WITH_EOS_SDK
namespace DS2GuestEOS
{
    struct FCallbackContext { TWeakObjectPtr<UDS2OnlineSubsystem> Owner; };

    static EOS_HPlatform GetPlatform()
    {
        IOnlineSubsystemEOS* EOS = static_cast<IOnlineSubsystemEOS*>(IOnlineSubsystem::Get(FName("EOS")));
        IEOSPlatformHandlePtr Handle = EOS ? EOS->GetEOSPlatformHandle() : nullptr;
        return Handle.IsValid() ? static_cast<EOS_HPlatform>(*Handle) : nullptr;
    }

    static void EOS_CALL OnCreateDeviceId(const EOS_Connect_CreateDeviceIdCallbackInfo* Data)
    {
        FCallbackContext* Ctx = static_cast<FCallbackContext*>(Data->ClientData);
        // EOS_DuplicateNotAllowed = this device already has a Device ID credential; that is the normal case after the first run.
        const bool bOk = Data->ResultCode == EOS_EResult::EOS_Success || Data->ResultCode == EOS_EResult::EOS_DuplicateNotAllowed;
        if (UDS2OnlineSubsystem* Owner = Ctx->Owner.Get())
        {
            Owner->GuestStep_DeviceIdReady(bOk, ANSI_TO_TCHAR(EOS_EResult_ToString(Data->ResultCode)));
        }
        delete Ctx;
    }

    static void EOS_CALL OnConnectLogin(const EOS_Connect_LoginCallbackInfo* Data)
    {
        FCallbackContext* Ctx = static_cast<FCallbackContext*>(Data->ClientData);
        FString Puid;
        if (Data->ResultCode == EOS_EResult::EOS_Success && Data->LocalUserId)
        {
            char Buffer[EOS_PRODUCTUSERID_MAX_LENGTH + 1] = {};
            int32_t Len = sizeof(Buffer);
            if (EOS_ProductUserId_ToString(Data->LocalUserId, Buffer, &Len) == EOS_EResult::EOS_Success)
            {
                Puid = ANSI_TO_TCHAR(Buffer);
            }
        }
        if (UDS2OnlineSubsystem* Owner = Ctx->Owner.Get())
        {
            Owner->GuestStep_ConnectLoginResult(static_cast<int32>(Data->ResultCode), Data->ContinuanceToken, Puid);
        }
        delete Ctx;
    }

    static void EOS_CALL OnCreateUser(const EOS_Connect_CreateUserCallbackInfo* Data)
    {
        FCallbackContext* Ctx = static_cast<FCallbackContext*>(Data->ClientData);
        FString Info = ANSI_TO_TCHAR(EOS_EResult_ToString(Data->ResultCode));
        if (Data->ResultCode == EOS_EResult::EOS_Success && Data->LocalUserId)
        {
            char Buffer[EOS_PRODUCTUSERID_MAX_LENGTH + 1] = {};
            int32_t Len = sizeof(Buffer);
            if (EOS_ProductUserId_ToString(Data->LocalUserId, Buffer, &Len) == EOS_EResult::EOS_Success)
            {
                Info = ANSI_TO_TCHAR(Buffer);
            }
        }
        if (UDS2OnlineSubsystem* Owner = Ctx->Owner.Get())
        {
            Owner->GuestStep_CreateUserResult(Data->ResultCode == EOS_EResult::EOS_Success, Info);
        }
        delete Ctx;
    }
}
#endif

bool UDS2OnlineSubsystem::IsGuestLoginAvailable() const
{
#if WITH_EOS_SDK
    return IsEOSSubsystemAvailable();
#else
    return false;
#endif
}

void UDS2OnlineSubsystem::LoginAsGuest()
{
    if (bLoginPending || bGuestLoginPending)
    {
        OnEOSLoginComplete.Broadcast(false, TEXT("A sign-in is already in progress."));
        return;
    }
    if (bLogoutPending)
    {
        OnEOSLoginComplete.Broadcast(false, TEXT("EOS logout is in progress."));
        return;
    }
    if (IsEOSLoggedIn())
    {
        OnEOSLoginComplete.Broadcast(true, GetEOSPlayerID());
        return;
    }
#if WITH_EOS_SDK
    EOS_HPlatform Platform = DS2GuestEOS::GetPlatform();
    EOS_HConnect Connect = Platform ? EOS_Platform_GetConnectInterface(Platform) : nullptr;
    if (!Connect)
    {
        OnEOSLoginComplete.Broadcast(false, TEXT("EOS is not initialised, so guest sign-in is unavailable."));
        return;
    }
    bGuestLoginPending = true;
    bLoginPending = true; // blocks Epic login and logout while the guest steps run

    // Step 1: make sure this device has its anonymous Device ID credential (created once per device/OS user).
    const FString Model = FString::Printf(TEXT("DS2 %s"), ANSI_TO_TCHAR(FPlatformProperties::IniPlatformName()));
    const FTCHARToUTF8 ModelUtf8(*Model.Left(EOS_CONNECT_CREATEDEVICEID_DEVICEMODEL_MAX_LENGTH));
    EOS_Connect_CreateDeviceIdOptions Options = {};
    Options.ApiVersion = EOS_CONNECT_CREATEDEVICEID_API_LATEST;
    Options.DeviceModel = ModelUtf8.Get();
    UE_LOG(LogTemp, Log, TEXT("DS2 EOS guest: creating / reusing Device ID credential ('%s')."), *Model);
    EOS_Connect_CreateDeviceId(Connect, &Options, new DS2GuestEOS::FCallbackContext{ this }, &DS2GuestEOS::OnCreateDeviceId);
#else
    OnEOSLoginComplete.Broadcast(false, TEXT("Guest sign-in needs the EOS SDK, which is not in this build."));
#endif
}

void UDS2OnlineSubsystem::FailGuestLogin(const FString& Message)
{
    bGuestLoginPending = false;
    bLoginPending = false;
    bGuestLogin = false;
    RestoreUseEAS();
    UE_LOG(LogTemp, Error, TEXT("DS2 EOS guest: %s"), *Message);
    OnEOSLoginComplete.Broadcast(false, Message);
}

void UDS2OnlineSubsystem::GuestStep_DeviceIdReady(bool bOk, const FString& Error)
{
    if (!bGuestLoginPending) return;
    if (!bOk)
    {
        FailGuestLogin(FString::Printf(TEXT("Could not create the device sign-in (%s)."), *Error));
        return;
    }
#if WITH_EOS_SDK
    // Step 2: Connect login with the Device ID token (+ the driver name EOS requires for Device ID users).
    // If the device has no Product User yet, EOS answers EOS_InvalidUser with a continuance token: create it.
    EOS_HPlatform Platform = DS2GuestEOS::GetPlatform();
    EOS_HConnect Connect = Platform ? EOS_Platform_GetConnectInterface(Platform) : nullptr;
    if (!Connect)
    {
        FailGuestLogin(TEXT("EOS shut down during guest sign-in."));
        return;
    }
    const FTCHARToUTF8 NameUtf8(*GetPlayerDisplayNickname().Left(EOS_CONNECT_USERLOGININFO_DISPLAYNAME_MAX_LENGTH));
    EOS_Connect_Credentials Credentials = {};
    Credentials.ApiVersion = EOS_CONNECT_CREDENTIALS_API_LATEST;
    Credentials.Token = nullptr; // Device ID: the SDK uses the credential stored on this device
    Credentials.Type = EOS_EExternalCredentialType::EOS_ECT_DEVICEID_ACCESS_TOKEN;
    EOS_Connect_UserLoginInfo LoginInfo = {};
    LoginInfo.ApiVersion = EOS_CONNECT_USERLOGININFO_API_LATEST;
    LoginInfo.DisplayName = NameUtf8.Get();
    EOS_Connect_LoginOptions Options = {};
    Options.ApiVersion = EOS_CONNECT_LOGIN_API_LATEST;
    Options.Credentials = &Credentials;
    Options.UserLoginInfo = &LoginInfo;
    EOS_Connect_Login(Connect, &Options, new DS2GuestEOS::FCallbackContext{ this }, &DS2GuestEOS::OnConnectLogin);
#endif
}

void UDS2OnlineSubsystem::GuestStep_ConnectLoginResult(int32 EOSResult, void* ContinuanceToken, const FString& ProductUserId)
{
    if (!bGuestLoginPending) return;
#if WITH_EOS_SDK
    const EOS_EResult Result = static_cast<EOS_EResult>(EOSResult);
    if (Result == EOS_EResult::EOS_Success)
    {
        UE_LOG(LogTemp, Log, TEXT("DS2 EOS guest: Device ID Product User %s."), *ProductUserId);
        GuestStep_LoginOnlineSubsystem();
        return;
    }
    if (Result == EOS_EResult::EOS_InvalidUser && ContinuanceToken)
    {
        EOS_HPlatform Platform = DS2GuestEOS::GetPlatform();
        EOS_HConnect Connect = Platform ? EOS_Platform_GetConnectInterface(Platform) : nullptr;
        if (!Connect)
        {
            FailGuestLogin(TEXT("EOS shut down during guest sign-in."));
            return;
        }
        UE_LOG(LogTemp, Log, TEXT("DS2 EOS guest: first guest sign-in on this device, creating the EOS Product User."));
        EOS_Connect_CreateUserOptions Options = {};
        Options.ApiVersion = EOS_CONNECT_CREATEUSER_API_LATEST;
        Options.ContinuanceToken = static_cast<EOS_ContinuanceToken>(ContinuanceToken);
        EOS_Connect_CreateUser(Connect, &Options, new DS2GuestEOS::FCallbackContext{ this }, &DS2GuestEOS::OnCreateUser);
        return;
    }
    FailGuestLogin(FString::Printf(TEXT("EOS Device ID sign-in failed (%s)."), ANSI_TO_TCHAR(EOS_EResult_ToString(Result))));
#endif
}

void UDS2OnlineSubsystem::GuestStep_CreateUserResult(bool bOk, const FString& ProductUserIdOrError)
{
    if (!bGuestLoginPending) return;
    if (!bOk)
    {
        FailGuestLogin(FString::Printf(TEXT("EOS could not create the guest user (%s)."), *ProductUserIdOrError));
        return;
    }
    UE_LOG(LogTemp, Log, TEXT("DS2 EOS guest: created Product User %s."), *ProductUserIdOrError);
    GuestStep_LoginOnlineSubsystem();
}

void UDS2OnlineSubsystem::GuestStep_LoginOnlineSubsystem()
{
    // Step 3: OnlineSubsystemEOS owns sessions and P2P, so its identity must know the user. Its Connect-only
    // path (EOS Auth / Epic Account Services off) accepts "externalauth:<EOS_EExternalCredentialType>".
    IOnlineSubsystem* Subsystem = IOnlineSubsystem::Get(FName("EOS"));
    IOnlineIdentityPtr Identity = Subsystem ? Subsystem->GetIdentityInterface() : nullptr;
    if (!Identity.IsValid())
    {
        FailGuestLogin(TEXT("EOS identity interface is unavailable."));
        return;
    }
    SetUseEASOverride(false);
    ClearLoginDelegate();
    LoginDelegateHandle = Identity->AddOnLoginCompleteDelegate_Handle(
        0, FOnLoginCompleteDelegate::CreateUObject(this, &UDS2OnlineSubsystem::HandleLoginComplete));
    FOnlineAccountCredentials Credentials;
    Credentials.Type = TEXT("externalauth:DeviceIdAccessToken");
    Credentials.Id = GetPlayerDisplayNickname();
    Credentials.Token = FString();
    if (!Identity->Login(0, Credentials))
    {
        ClearLoginDelegate();
        FailGuestLogin(TEXT("OnlineSubsystemEOS rejected the guest login request."));
    }
}

void UDS2OnlineSubsystem::SetUseEASOverride(bool bUseEAS)
{
    // UEOSSettings is read by OnlineSubsystemEOS at Login time. Toggle it only for the guest session.
    UClass* SettingsClass = FindObject<UClass>(nullptr, TEXT("/Script/OnlineSubsystemEOS.EOSSettings"));
    UObject* CDO = SettingsClass ? SettingsClass->GetDefaultObject() : nullptr;
    FBoolProperty* Prop = SettingsClass ? FindFProperty<FBoolProperty>(SettingsClass, TEXT("bUseEAS")) : nullptr;
    if (!CDO || !Prop)
    {
        UE_LOG(LogTemp, Warning, TEXT("DS2 EOS guest: could not find UEOSSettings::bUseEAS."));
        return;
    }
    if (!bEASSettingOverridden)
    {
        bOriginalUseEAS = Prop->GetPropertyValue_InContainer(CDO);
        bEASSettingOverridden = true;
    }
    Prop->SetPropertyValue_InContainer(CDO, bUseEAS);
}

void UDS2OnlineSubsystem::RestoreUseEAS()
{
    if (!bEASSettingOverridden) return;
    UClass* SettingsClass = FindObject<UClass>(nullptr, TEXT("/Script/OnlineSubsystemEOS.EOSSettings"));
    UObject* CDO = SettingsClass ? SettingsClass->GetDefaultObject() : nullptr;
    if (FBoolProperty* Prop = SettingsClass ? FindFProperty<FBoolProperty>(SettingsClass, TEXT("bUseEAS")) : nullptr; Prop && CDO)
    {
        Prop->SetPropertyValue_InContainer(CDO, bOriginalUseEAS);
    }
    bEASSettingOverridden = false;
}

void UDS2OnlineSubsystem::LogoutFromEOS()
{
    if (bLogoutPending)
    {
        OnEOSLogoutComplete.Broadcast(false, TEXT("EOS logout is already in progress."));
        return;
    }
    if (bLoginPending)
    {
        OnEOSLogoutComplete.Broadcast(false, TEXT("Wait for EOS login to finish before logging out."));
        return;
    }
    if (bOperationPending)
    {
        OnEOSLogoutComplete.Broadcast(false, TEXT("Wait for the current EOS operation to finish before logging out."));
        return;
    }
    if (IOnlineSessionPtr Sessions = GetSessionInterface(); Sessions.IsValid() && Sessions->GetNamedSession(GameSessionName))
    {
        BeginSessionDestroy(false, true);
        return;
    }
    StartLogout();
}

void UDS2OnlineSubsystem::StartLogout()
{
    IOnlineSubsystem* Subsystem = IOnlineSubsystem::Get(FName("EOS"));
    IOnlineIdentityPtr Identity = Subsystem ? Subsystem->GetIdentityInterface() : nullptr;
    if (!Identity.IsValid())
    {
        OnEOSLogoutComplete.Broadcast(false, TEXT("EOS identity interface is unavailable."));
        return;
    }
    if (Identity->GetLoginStatus(0) != ELoginStatus::LoggedIn)
    {
        OnEOSLogoutComplete.Broadcast(true, TEXT("EOS is already logged out."));
        return;
    }
    ClearLogoutDelegate();
    LogoutDelegateHandle = Identity->AddOnLogoutCompleteDelegate_Handle(
        0, FOnLogoutCompleteDelegate::CreateUObject(this, &UDS2OnlineSubsystem::HandleLogoutComplete));
    bLogoutPending = true;
    if (!Identity->Logout(0))
    {
        bLogoutPending = false;
        ClearLogoutDelegate();
        OnEOSLogoutComplete.Broadcast(false, TEXT("EOS logout request was rejected."));
    }
}

void UDS2OnlineSubsystem::HandleLogoutComplete(int32 LocalUserNum, bool bWasSuccessful)
{
    bLogoutPending = false;
    ClearLogoutDelegate();
    if (bWasSuccessful)
    {
        bGuestLogin = false;
        RestoreUseEAS(); // the next Epic sign-in uses Epic Account Services again
    }
    OnEOSLogoutComplete.Broadcast(bWasSuccessful, bWasSuccessful ? TEXT("") : TEXT("EOS logout failed."));
}

bool UDS2OnlineSubsystem::IsEOSLoggedIn() const
{
    IOnlineSubsystem* Subsystem = IOnlineSubsystem::Get(FName("EOS"));
    IOnlineIdentityPtr Identity = Subsystem ? Subsystem->GetIdentityInterface() : nullptr;
    return Identity.IsValid() && Identity->GetLoginStatus(0) == ELoginStatus::LoggedIn;
}

FString UDS2OnlineSubsystem::GetEOSPlayerID() const
{
    IOnlineSubsystem* Subsystem = IOnlineSubsystem::Get(FName("EOS"));
    IOnlineIdentityPtr Identity = Subsystem ? Subsystem->GetIdentityInterface() : nullptr;
    FUniqueNetIdPtr UserId = Identity.IsValid() ? Identity->GetUniquePlayerId(0) : nullptr;
    return UserId.IsValid() ? UserId->ToString() : TEXT("");
}

void UDS2OnlineSubsystem::ClearLoginDelegate()
{
    IOnlineSubsystem* Subsystem = IOnlineSubsystem::Get(FName("EOS"));
    IOnlineIdentityPtr Identity = Subsystem ? Subsystem->GetIdentityInterface() : nullptr;
    if (Identity.IsValid() && LoginDelegateHandle.IsValid())
    {
        Identity->ClearOnLoginCompleteDelegate_Handle(0, LoginDelegateHandle);
    }
    LoginDelegateHandle.Reset();
}

void UDS2OnlineSubsystem::ClearLogoutDelegate()
{
    IOnlineSubsystem* Subsystem = IOnlineSubsystem::Get(FName("EOS"));
    IOnlineIdentityPtr Identity = Subsystem ? Subsystem->GetIdentityInterface() : nullptr;
    if (Identity.IsValid() && LogoutDelegateHandle.IsValid())
    {
        Identity->ClearOnLogoutCompleteDelegate_Handle(0, LogoutDelegateHandle);
    }
    LogoutDelegateHandle.Reset();
}
