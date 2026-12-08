#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "DS2OnlineSubsystem.h"
#include "DS2MultiplayerWidget.generated.h"

class UBorder;
class UButton;
class UScrollBox;
class UTextBlock;
class UVerticalBox;
class UDS2ButtonActionTag;

UENUM(BlueprintType)
enum class EDS2MultiplayerPage : uint8
{
	MainMenu,
	Garage,
	Matchmaking,
	InRacePause
};

/**
 * Unified EOS Main Menu, Multiplayer Garage, Session Browser, and In-Race Pause Widget.
 * Serves as the C++ parent class of /Game/DriftMaster/Blueprints/Hud/WBP_Multiplayer.
 */
UCLASS()
class DS2_API UDS2MultiplayerWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void OnWidgetRebuilt() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	UFUNCTION(BlueprintCallable, Category = "DS2|UI")
	void SetActivePage(EDS2MultiplayerPage NewPage);

	UFUNCTION(BlueprintCallable, Category = "DS2|UI")
	void SetStatusMessage(const FString& Message, bool bIsError = false);

protected:
	EDS2MultiplayerPage CurrentPage = EDS2MultiplayerPage::MainMenu;
	FName PreviewedVehicleId = NAME_None;
	int32 SelectedMaxPlayers = 8;
	TArray<FDS2SessionInfo> CachedSessions;

	// Root & page containers
	UPROPERTY(Transient) TObjectPtr<UBorder> MainPanelBorder = nullptr;
	UPROPERTY(Transient) TObjectPtr<UVerticalBox> RootContentBox = nullptr;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> HeaderTitleText = nullptr;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> EOSStatusText = nullptr;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> StatusBannerText = nullptr;

	// Pages
	UPROPERTY(Transient) TObjectPtr<UVerticalBox> PageMainMenu = nullptr;
	UPROPERTY(Transient) TObjectPtr<UVerticalBox> PageGarage = nullptr;
	UPROPERTY(Transient) TObjectPtr<UVerticalBox> PageMatchmaking = nullptr;
	UPROPERTY(Transient) TObjectPtr<UVerticalBox> PageInRacePause = nullptr;

	// MainMenu controls
	UPROPERTY(Transient) TObjectPtr<UButton> BtnLoginEOS = nullptr;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> TxtLoginEOS = nullptr;
	UPROPERTY(Transient) TObjectPtr<UButton> BtnPlayMultiplayer = nullptr;
	UPROPERTY(Transient) TObjectPtr<UButton> BtnSoloRace = nullptr;
	UPROPERTY(Transient) TObjectPtr<UButton> BtnLogoutEOS = nullptr;

	// Garage controls
	UPROPERTY(Transient) TObjectPtr<UVerticalBox> VehicleListContainer = nullptr;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> VehicleNameText = nullptr;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> VehicleDescText = nullptr;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> VehicleStatsText = nullptr;
	UPROPERTY(Transient) TObjectPtr<UButton> BtnConfirmVehicle = nullptr;
	UPROPERTY(Transient) TObjectPtr<UButton> BtnGarageBack = nullptr;

	// Matchmaking controls
	UPROPERTY(Transient) TObjectPtr<UTextBlock> LockedCarSummaryText = nullptr;
	UPROPERTY(Transient) TObjectPtr<UButton> BtnCycleMaxPlayers = nullptr;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> TxtMaxPlayers = nullptr;
	UPROPERTY(Transient) TObjectPtr<UButton> BtnHostLobby = nullptr;
	UPROPERTY(Transient) TObjectPtr<UButton> BtnFindLobbies = nullptr;
	UPROPERTY(Transient) TObjectPtr<UScrollBox> SessionListScroll = nullptr;
	UPROPERTY(Transient) TObjectPtr<UButton> BtnMatchmakingBack = nullptr;

	// InRace controls
	UPROPERTY(Transient) TObjectPtr<UButton> BtnResumeDriving = nullptr;
	UPROPERTY(Transient) TObjectPtr<UButton> BtnLeaveToMenu = nullptr;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UDS2ButtonActionTag>> ActionProxies;

	bool bUIBuilt = false;
	bool bDelegatesBound = false;

	void BuildDynamicUI();
	bool IsInGameplayRaceWorld() const;
	void BindOnlineDelegates();
	void UnbindOnlineDelegates();
	void RefreshAuthControls();
	void PopulateVehicleCards();
	void SelectGarageVehicle(FName VehicleId);
	void RefreshMatchmakingHeader();
	void PopulateSessionResults(const TArray<FDS2SessionInfo>& Results);
	void RestoreInGameDrivingInput();
	void ReadLegacyNetworkSessionError();

	UFUNCTION() void OnLoginClicked();
	UFUNCTION() void OnLogoutClicked();
	UFUNCTION() void OnPlayMultiplayerClicked();
	UFUNCTION() void OnSoloRaceClicked();
	UFUNCTION() void OnGarageVehicleCardClicked(int32 Index, FName VehicleId);
	UFUNCTION() void OnConfirmVehicleClicked();
	UFUNCTION() void OnGarageBackClicked();
	UFUNCTION() void OnCycleMaxPlayersClicked();
	UFUNCTION() void OnHostLobbyClicked();
	UFUNCTION() void OnFindLobbiesClicked();
	UFUNCTION() void OnJoinSessionRowClicked(int32 SearchResultIndex, FName TagId);
	UFUNCTION() void OnMatchmakingBackClicked();
	UFUNCTION() void OnResumeDrivingClicked();
	UFUNCTION() void OnLeaveToMenuClicked();

	UFUNCTION() void HandleEOSLoginComplete(bool bWasSuccessful, const FString& PlayerID);
	UFUNCTION() void HandleEOSLogoutComplete(bool bWasSuccessful, const FString& ErrorMessage);
	UFUNCTION() void HandleHostComplete(bool bWasSuccessful, const FString& ErrorMessage);
	UFUNCTION() void HandleSessionSearchComplete(bool bWasSuccessful, const TArray<FDS2SessionInfo>& Results, const FString& ErrorMessage);
	UFUNCTION() void HandleJoinComplete(bool bWasSuccessful, const FString& ErrorMessage);
	UFUNCTION() void HandleConnectionStatus(EDS2ConnectionState State, const FString& Message);
};
