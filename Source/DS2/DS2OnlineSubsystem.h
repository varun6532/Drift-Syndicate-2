#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Interfaces/OnlineIdentityInterface.h"
#include "Interfaces/OnlineSessionInterface.h"
#include "DS2EconomyTypes.h"
#include "DS2OnlineSubsystem.generated.h"

USTRUCT(BlueprintType)
struct FDS2SessionInfo
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category = "DS2|EOS") int32 SearchResultIndex = INDEX_NONE;
    UPROPERTY(BlueprintReadOnly, Category = "DS2|EOS") FString SessionId;
    UPROPERTY(BlueprintReadOnly, Category = "DS2|EOS") FString HostName;
    UPROPERTY(BlueprintReadOnly, Category = "DS2|EOS") FString MapName;
    UPROPERTY(BlueprintReadOnly, Category = "DS2|EOS") FString TrackName;
    UPROPERTY(BlueprintReadOnly, Category = "DS2|EOS") FString LobbyState;
    UPROPERTY(BlueprintReadOnly, Category = "DS2|EOS") int32 OpenSlots = 0;
    UPROPERTY(BlueprintReadOnly, Category = "DS2|EOS") int32 MaxPlayers = 0;
    UPROPERTY(BlueprintReadOnly, Category = "DS2|EOS") int32 CurrentPlayers = 0;
};

UENUM(BlueprintType)
enum class EDS2ConnectionState : uint8
{
    Idle,
    SessionJoined,
    TravelStarted,
    Connected,
    Failed,
    Disconnected,
    ReturningToMenu
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(
    FOnEOSLoginComplete,
    bool, bWasSuccessful,
    const FString&, PlayerID
);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnDS2OnlineOperationComplete, bool, bWasSuccessful, const FString&, ErrorMessage);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnDS2SessionSearchComplete, bool, bWasSuccessful, const TArray<FDS2SessionInfo>&, Results, const FString&, ErrorMessage);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnDS2ConnectionStatus, EDS2ConnectionState, State, const FString&, Message);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDS2SelectedVehicleChanged, FName, VehicleId);

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(
    FOnEOSLogoutComplete,
    bool, bWasSuccessful,
    const FString&, ErrorMessage
);

UCLASS(Config=Game)
class DS2_API UDS2OnlineSubsystem : public UGameInstanceSubsystem
{
    GENERATED_BODY()

public:

    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;

    // EOS availability
    UFUNCTION(BlueprintCallable, Category = "DS2|EOS")
    bool IsEOSSubsystemAvailable() const;

    UFUNCTION(BlueprintCallable, Category = "DS2|EOS")
    FString GetOnlineSystemStatus() const;

    // Authentication
    UFUNCTION(BlueprintCallable, Category = "DS2|EOS")
    void LoginToEOS();

    UFUNCTION(BlueprintCallable, Category = "DS2|EOS")
    void LogoutFromEOS();

    UFUNCTION(BlueprintPure, Category = "DS2|EOS")
    bool IsEOSLoggedIn() const;

    UFUNCTION(BlueprintPure, Category = "DS2|EOS")
    FString GetEOSPlayerID() const;

    /** The driver name players see: the name chosen on first launch (saved profile), else the Epic nickname. */
    UFUNCTION(BlueprintPure, Category = "DS2|EOS")
    FString GetPlayerDisplayNickname() const;

    /**
     * Guest sign-in for players without an Epic Games account: EOS Connect Device ID.
     * Creates (once) an anonymous device credential, an EOS Product User for it, then signs the
     * OnlineSubsystemEOS identity in through EOS Connect only (no Epic Account Services), so the
     * same EOS lobbies, sessions and P2P networking work. Result arrives on OnEOSLoginComplete.
     */
    UFUNCTION(BlueprintCallable, Category = "DS2|EOS")
    void LoginAsGuest();

    /** True while signed in through the Device ID guest path (not an Epic account). */
    UFUNCTION(BlueprintPure, Category = "DS2|EOS")
    bool IsGuestLogin() const { return bGuestLogin && IsEOSLoggedIn(); }

    /** False when this build has no EOS SDK access (guest button is then disabled). */
    UFUNCTION(BlueprintPure, Category = "DS2|EOS")
    bool IsGuestLoginAvailable() const;

    // Car used for solo and multiplayer. Stored in the saved profile (UDS2PlayerProfileSubsystem):
    // only cars the player OWNS can be selected.
    UFUNCTION(BlueprintCallable, Category = "DS2|Garage")
    bool SetSelectedVehicleId(FName VehicleId);

    UFUNCTION(BlueprintPure, Category = "DS2|Garage")
    FName GetSelectedVehicleId() const;

    UFUNCTION(BlueprintPure, Category = "DS2|Garage")
    bool HasValidSelectedVehicle() const;

    UFUNCTION(BlueprintCallable, Category = "DS2|Garage")
    void ClearSelectedVehicleId();

    // Server-side authoritative cache of validated player vehicles across seamless travel
    void RecordServerValidatedVehicle(const FString& PlayerKey, FName VehicleId);
    bool GetServerValidatedVehicle(const FString& PlayerKey, FName& OutVehicleId) const;
    void ClearServerValidatedVehicles();

    // Sessions use the configured OnlineSubsystemEOS provider.
    UFUNCTION(BlueprintCallable, Category = "DS2|EOS|Sessions")
    void HostLobbySession(int32 MaxPlayers = 8);

    UFUNCTION(BlueprintCallable, Category = "DS2|EOS|Sessions")
    void HostSession(const FString& MapPath, int32 MaxPlayers = 8);

    UFUNCTION(BlueprintCallable, Category = "DS2|EOS|Sessions")
    void FindSessions(int32 MaxResults = 50);

    UFUNCTION(BlueprintCallable, Category = "DS2|EOS|Sessions")
    void JoinSessionByIndex(int32 SearchResultIndex);

    UFUNCTION(BlueprintCallable, Category = "DS2|EOS|Sessions")
    void LeaveSession();

    UFUNCTION(BlueprintCallable, Category = "DS2|EOS|Sessions")
    void ReturnToMainMenu();

    UFUNCTION(BlueprintCallable, Category = "DS2|EOS|Sessions")
    void StartSoloRace(FName TrackId = NAME_None);

    /** Solo event chosen on Track Selection: circuit race or timed checkpoint event, and its difficulty. Used by StartSoloRace. */
    UFUNCTION(BlueprintCallable, Category = "DS2|Solo")
    void SetSoloEventOptions(bool bTimedEvent, EDS2EventDifficulty Difficulty);
    UFUNCTION(BlueprintPure, Category = "DS2|Solo") bool IsSoloTimedEvent() const { return bSoloTimedEvent; }
    UFUNCTION(BlueprintPure, Category = "DS2|Solo") EDS2EventDifficulty GetSoloDifficulty() const { return SoloDifficulty; }

    UFUNCTION(BlueprintCallable, Category = "DS2|EOS|Sessions")
    void UpdateLobbySessionMetadata(const FString& TrackName, const FString& LobbyState, int32 CurrentPlayers);

    UFUNCTION(BlueprintPure, Category = "DS2|EOS|Sessions")
    bool IsInActiveSession() const;

    UFUNCTION(BlueprintPure, Category = "DS2|EOS|Sessions")
    bool IsOnlineOperationPending() const { return bOperationPending; }

    UFUNCTION(BlueprintPure, Category = "DS2|Config")
    FString GetMainMenuMapPath() const;

    UFUNCTION(BlueprintPure, Category = "DS2|Config")
    FString GetLobbyMapPath() const;

    UFUNCTION(BlueprintPure, Category = "DS2|Config")
    FString GetTransitionMapPath() const;

    UFUNCTION(BlueprintPure, Category = "DS2|Config")
    FString GetSoloRaceMapPath() const;

    // Blueprint events
    UPROPERTY(BlueprintAssignable, Category = "DS2|EOS")
    FOnEOSLoginComplete OnEOSLoginComplete;

    UPROPERTY(BlueprintAssignable, Category = "DS2|EOS")
    FOnEOSLogoutComplete OnEOSLogoutComplete;
    UPROPERTY(BlueprintAssignable, Category = "DS2|EOS|Sessions") FOnDS2OnlineOperationComplete OnHostComplete;
    UPROPERTY(BlueprintAssignable, Category = "DS2|EOS|Sessions") FOnDS2SessionSearchComplete OnSessionSearchComplete;
    UPROPERTY(BlueprintAssignable, Category = "DS2|EOS|Sessions") FOnDS2OnlineOperationComplete OnJoinComplete;
    UPROPERTY(BlueprintAssignable, Category = "DS2|EOS|Sessions") FOnDS2OnlineOperationComplete OnLeaveComplete;
    UPROPERTY(BlueprintAssignable, Category = "DS2|EOS|Sessions") FOnDS2ConnectionStatus OnConnectionStatus;
    UPROPERTY(BlueprintAssignable, Category = "DS2|Garage") FOnDS2SelectedVehicleChanged OnSelectedVehicleChanged;

    static const FName GameSessionName;
    static const FName SettingTrackName;
    static const FName SettingLobbyState;
    static const FName SettingHostName;

private:
    bool bSoloTimedEvent = false;
    EDS2EventDifficulty SoloDifficulty = EDS2EventDifficulty::Normal;


    bool bEOSAvailable = false;
    bool bLoginPending = false;
    bool bLogoutPending = false;
    bool bReturnToMenuPending = false;
    bool bLogoutAfterSessionDestroy = false;
    bool bHostTravelPending = false;
    bool bClientTravelPending = false;
    bool bHostSessionCreated = false;

    TMap<FString, FName> ServerValidatedVehicles;

    // Guest (Device ID) sign-in
    bool bGuestLogin = false;
    bool bGuestLoginPending = false;
    bool bEASSettingOverridden = false;
    bool bOriginalUseEAS = true;
    void GuestStep_LoginOnlineSubsystem();
    void FailGuestLogin(const FString& Message);
    void SetUseEASOverride(bool bUseEAS);
    void RestoreUseEAS();
public:
    // Called from EOS SDK callbacks (game thread). Not for gameplay code.
    void GuestStep_DeviceIdReady(bool bOk, const FString& Error);
    void GuestStep_ConnectLoginResult(int32 EOSResult, void* ContinuanceToken, const FString& ProductUserId);
    void GuestStep_CreateUserResult(bool bOk, const FString& ProductUserIdOrError);
private:

    FDelegateHandle LoginDelegateHandle;
    FDelegateHandle LogoutDelegateHandle;
    FDelegateHandle CreateSessionDelegateHandle;
    FDelegateHandle FindSessionsDelegateHandle;
    FDelegateHandle JoinSessionDelegateHandle;
    FDelegateHandle DestroySessionDelegateHandle;
    FDelegateHandle NetworkFailureDelegateHandle;
    FDelegateHandle TravelFailureDelegateHandle;
    FDelegateHandle PostLoadMapDelegateHandle;
    TSharedPtr<FOnlineSessionSearch> SessionSearch;
    FString PendingMapPath;
    bool bOperationPending = false;

    void HandleLoginComplete(
        int32 LocalUserNum,
        bool bWasSuccessful,
        const FUniqueNetId& UserId,
        const FString& Error
    );

    void HandleLogoutComplete(
        int32 LocalUserNum,
        bool bWasSuccessful
    );

    void ClearLoginDelegate();
    void ClearLogoutDelegate();
    IOnlineSessionPtr GetSessionInterface() const;
    void HandleCreateSessionComplete(FName SessionName, bool bWasSuccessful);
    void HandleFindSessionsComplete(bool bWasSuccessful);
    void HandleJoinSessionComplete(FName SessionName, EOnJoinSessionCompleteResult::Type Result);
    void HandleDestroySessionComplete(FName SessionName, bool bWasSuccessful);
    void HandleNetworkFailure(UWorld* World, UNetDriver* NetDriver, ENetworkFailure::Type FailureType, const FString& ErrorString);
    void HandleTravelFailure(UWorld* World, ETravelFailure::Type FailureType, const FString& ErrorString);
    void HandlePostLoadMap(UWorld* LoadedWorld);
    void ClearSessionDelegates();
    void ClearEngineDelegates();
    void BeginSessionDestroy(bool bReturnToMenu, bool bLogoutAfterDestroy);
    void TravelToConfiguredMainMenu();
    void StartLogout();
    void DestroySessionAfterFailedHostTravel(const FString& ErrorMessage);
    void ReportConnectionState(EDS2ConnectionState State, const FString& Message);
    void BroadcastOperationFailure(FOnDS2OnlineOperationComplete& Delegate, const FString& Message);
};
