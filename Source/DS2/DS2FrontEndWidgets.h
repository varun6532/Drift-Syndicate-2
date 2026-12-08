#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "DS2ScreenWidgets.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "DS2FrontEndWidgets.generated.h"

/**
 * Front-end screens added for the full DS2 flow: Settings, Track Selection, Matchmaking, Loading.
 * Same rule as DS2ScreenWidgets.h: NO layout in C++. Widget Blueprints own the look; C++ binds
 * designer widgets by name (BindWidgetOptional) and drives them with real data and actions.
 */

class UButton;
class UCheckBox;
class UImage;
class UTexture2D;
class USlider;
class USoundClass;
class USoundMix;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnDS2ScreenClosed);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDS2TrackConfirmed, FName, TrackId);

// =====================================================================================
// Settings persistence + application (audio volumes live here; video uses UGameUserSettings)
// =====================================================================================

UCLASS(Config = GameUserSettings, ConfigDoNotCheckDefaults)
class DS2_API UDS2SettingsSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	UFUNCTION(BlueprintPure, Category = "DS2|Settings") float GetMasterVolume() const { return MasterVolume; }
	UFUNCTION(BlueprintPure, Category = "DS2|Settings") float GetMusicVolume() const { return MusicVolume; }
	UFUNCTION(BlueprintPure, Category = "DS2|Settings") float GetSfxVolume() const { return SfxVolume; }

	UFUNCTION(BlueprintCallable, Category = "DS2|Settings") void SetMasterVolume(float Value);
	UFUNCTION(BlueprintCallable, Category = "DS2|Settings") void SetMusicVolume(float Value);
	UFUNCTION(BlueprintCallable, Category = "DS2|Settings") void SetSfxVolume(float Value);

	/** Pushes the saved volumes into the audio mix (called on init and after every map load). */
	UFUNCTION(BlueprintCallable, Category = "DS2|Settings") void ApplyAudio();
	/** Speed effects: 0 Off, 1 Low, 2 High. Saved with the other settings; Android/iOS default to Low. */
	UFUNCTION(BlueprintPure, Category = "DS2|Settings") int32 GetSpeedEffectsLevel() const;
	UFUNCTION(BlueprintCallable, Category = "DS2|Settings") void SetSpeedEffectsLevel(int32 Level);
	/** Writes the volumes to GameUserSettings.ini. */
	UFUNCTION(BlueprintCallable, Category = "DS2|Settings") void SaveAudio();

	/** Sound class + mix pairs (same scheme as the DS1 AudioSettingsPage: one mix per class). */
	UPROPERTY(Config) FSoftObjectPath MasterSoundClass = FSoftObjectPath(TEXT("/Game/Audio/SC_GameMaster.SC_GameMaster"));
	UPROPERTY(Config) FSoftObjectPath MusicSoundClass = FSoftObjectPath(TEXT("/Game/Audio/SC_GameMusic.SC_GameMusic"));
	UPROPERTY(Config) FSoftObjectPath SfxSoundClass = FSoftObjectPath(TEXT("/Game/Audio/SC_GameSFX.SC_GameSFX"));
	UPROPERTY(Config) FSoftObjectPath MasterSoundMix = FSoftObjectPath(TEXT("/Game/Audio/Mix_GameMaster.Mix_GameMaster"));
	UPROPERTY(Config) FSoftObjectPath MusicSoundMix = FSoftObjectPath(TEXT("/Game/Audio/Mix_GameMusic.Mix_GameMusic"));
	UPROPERTY(Config) FSoftObjectPath SfxSoundMix = FSoftObjectPath(TEXT("/Game/Audio/Mix_GameSFX.Mix_GameSFX"));

private:
	UPROPERTY(Config) float MasterVolume = 1.0f;
	UPROPERTY(Config) float MusicVolume = 0.8f;
	UPROPERTY(Config) float SfxVolume = 1.0f;
	/** -1 = not chosen yet (platform default). */
	UPROPERTY(Config) int32 SpeedEffectsLevel = -1;

	FDelegateHandle PostLoadMapHandle;
	void HandlePostLoadMap(UWorld* World);
};

// =====================================================================================
// Settings screen (WBP_Settings)
// =====================================================================================

UCLASS(Abstract)
class DS2_API UDS2SettingsWidget : public UDS2ScreenBase
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "DS2|Settings") void RefreshFromSettings();
	UFUNCTION(BlueprintCallable, Category = "DS2|Settings") void ApplyAndSave();
	UFUNCTION(BlueprintCallable, Category = "DS2|Settings") void Close();

	UPROPERTY(BlueprintAssignable, Category = "DS2|Settings") FOnDS2ScreenClosed OnClosed;

protected:
	virtual void NativeConstruct() override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

	// Audio
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<USlider> Slider_Master;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<USlider> Slider_Music;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<USlider> Slider_Sfx;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_MasterValue;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_MusicValue;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_SfxValue;
	// Video (option steppers: < value >)
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> Btn_QualityPrev;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> Btn_QualityNext;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Quality;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> Btn_ResolutionPrev;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> Btn_ResolutionNext;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Resolution;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> Btn_WindowPrev;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> Btn_WindowNext;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Window;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UCheckBox> Check_VSync;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> Btn_SpeedFXPrev;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> Btn_SpeedFXNext;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_SpeedFX;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UWidget> Panel_DesktopVideo;
	// Controls (read-only reference of DriftMaster's real bindings)
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Controls;
	// Actions
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UDS2NavItemWidget> Nav_Apply;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UDS2NavItemWidget> Nav_Back;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Status;

	int32 PendingQuality = 3;
	int32 PendingResolution = 0;
	int32 PendingWindowMode = 0;
	TArray<FIntPoint> Resolutions;

	void RefreshVideoLabels();
	static FText QualityName(int32 Level);
	static FText WindowModeName(int32 Mode);

	UFUNCTION() void OnMasterChanged(float V);
	UFUNCTION() void OnMusicChanged(float V);
	UFUNCTION() void OnSfxChanged(float V);
	UFUNCTION() void OnQualityPrev();
	UFUNCTION() void OnQualityNext();
	UFUNCTION() void OnResolutionPrev();
	UFUNCTION() void OnResolutionNext();
	UFUNCTION() void OnWindowPrev();
	UFUNCTION() void OnWindowNext();
	UFUNCTION() void OnSpeedFXPrev();
	UFUNCTION() void OnSpeedFXNext();
};

// =====================================================================================
// Track selection (WBP_TrackSelection) â€” solo flow; the lobby uses its own host-only list
// =====================================================================================

UCLASS(Abstract)
class DS2_API UDS2TrackSelectWidget : public UDS2ScreenBase
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "DS2|Tracks") void SelectTrack(FName TrackId);
	UFUNCTION(BlueprintCallable, Category = "DS2|Tracks") void Step(int32 Direction);
	UFUNCTION(BlueprintCallable, Category = "DS2|Tracks") void Confirm();
	UFUNCTION(BlueprintCallable, Category = "DS2|Tracks") void Close();
	UFUNCTION(BlueprintPure, Category = "DS2|Tracks") FName GetSelectedTrackId() const { return SelectedTrackId; }

	/** Circuit race <-> timed checkpoint event (only where DA_DS2TimedEvents enables the track). */
	UFUNCTION(BlueprintCallable, Category = "DS2|Tracks") void ToggleEventMode();
	/** EASY -> MEDIUM -> HARD. */
	UFUNCTION(BlueprintCallable, Category = "DS2|Tracks") void CycleDifficulty(int32 Direction = 1);
	UFUNCTION(BlueprintPure, Category = "DS2|Tracks") bool IsTimedEventSelected() const { return bTimedSelected && IsTimedAvailable(SelectedTrackId); }

	UPROPERTY(BlueprintAssignable, Category = "DS2|Tracks") FOnDS2TrackConfirmed OnTrackConfirmed;
	UPROPERTY(BlueprintAssignable, Category = "DS2|Tracks") FOnDS2ScreenClosed OnClosed;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Tracks") TSubclassOf<UDS2TrackCardWidget> TrackCardClass;

protected:
	virtual void NativeConstruct() override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UPanelWidget> List_Tracks;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UImage> Img_Preview;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UWidget> Panel_NoPreview;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_TrackName;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_TrackDesc;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_TrackMeta;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_TrackModes;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_RouteInfo;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Index;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Car;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UDS2NavItemWidget> Nav_Confirm;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UDS2NavItemWidget> Nav_Back;
	// Phase 2: event + difficulty
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UDS2NavItemWidget> Nav_Mode;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UDS2NavItemWidget> Nav_Difficulty;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_EventInfo;

	TArray<FDS2TrackDefinition> Tracks;
	FName SelectedTrackId;
	bool bTimedSelected = true;
	EDS2EventDifficulty SelectedDifficulty = EDS2EventDifficulty::Easy;

	bool IsTimedAvailable(FName TrackId) const;
	void RefreshEventOptions();
	UFUNCTION() void OnModeClicked();
	UFUNCTION() void OnDifficultyClicked();

	void RebuildList();
	UFUNCTION() void OnCard(FName TrackId);
};

// =====================================================================================
// Matchmaking (WBP_Matchmaking) â€” host / find / join EOS lobbies
// =====================================================================================

UCLASS(Abstract)
class DS2_API UDS2MatchmakingWidget : public UDS2ScreenBase
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "DS2|Matchmaking") void Refresh();
	UFUNCTION(BlueprintCallable, Category = "DS2|Matchmaking") void Close();
	UFUNCTION(BlueprintCallable, Category = "DS2|Matchmaking") void SetStatus(const FString& Message, bool bIsError = false);

	UPROPERTY(BlueprintAssignable, Category = "DS2|Matchmaking") FOnDS2ScreenClosed OnClosed;
	/** Asks the owner (main menu) to open the garage. */
	UPROPERTY(BlueprintAssignable, Category = "DS2|Matchmaking") FOnDS2ScreenClosed OnChangeCarRequested;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Matchmaking") TSubclassOf<UDS2SessionRowWidget> SessionRowClass;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Matchmaking", meta = (ClampMin = "2", ClampMax = "8")) int32 MaxPlayers = 8;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Style") FLinearColor ErrorColor = FLinearColor(1.0f, 0.16f, 0.12f, 1.0f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Style") FLinearColor StatusColor = FLinearColor(0.72f, 0.73f, 0.76f, 1.0f);

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UDS2NavItemWidget> Nav_Host;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UDS2NavItemWidget> Nav_Find;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UDS2NavItemWidget> Nav_Refresh;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UDS2NavItemWidget> Nav_MaxPlayers;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UDS2NavItemWidget> Nav_ChangeCar;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UDS2NavItemWidget> Nav_Back;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UPanelWidget> List_Sessions;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_SessionsEmpty;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_ResultCount;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UWidget> Panel_Busy;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Busy;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UWidget> Img_Spinner;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Status;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Identity;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Car;

	TArray<FDS2SessionInfo> CachedSessions;
	bool bBound = false;
	bool bHasSearched = false;
	float SpinnerAngle = 0.0f;

	void Bind();
	void Unbind();
	void RefreshHeader();
	void Populate();

	UFUNCTION() void OnHost();
	UFUNCTION() void OnFind();
	UFUNCTION() void OnCycleMaxPlayers();
	UFUNCTION() void OnChangeCar();
	UFUNCTION() void OnJoinRow(int32 SearchIndex);
	UFUNCTION() void HandleOp(bool bOk, const FString& Message);
	UFUNCTION() void HandleSearch(bool bOk, const TArray<FDS2SessionInfo>& Results, const FString& Error);
	UFUNCTION() void HandleConnection(EDS2ConnectionState State, const FString& Message);
};

// =====================================================================================
// Loading screen (WBP_LoadingScreen) â€” shown by the MoviePlayer during every map load
// =====================================================================================

UCLASS(Abstract)
class DS2_API UDS2LoadingScreenWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetDestination(const FText& Title, const FText& Subtitle, UTexture2D* Backdrop = nullptr, bool bDimBackdrop = true);

protected:
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Destination;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Subtitle;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UImage> Img_Backdrop;
};

UCLASS(Config = Game)
class DS2_API UDS2LoadingScreenSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	UPROPERTY(Config) FSoftClassPath LoadingScreenClass;
	/** Backdrop for every transition that has no track image of its own (menu, lobby, ...), instead of black. */
	UPROPERTY(Config) FSoftObjectPath DefaultBackdrop = FSoftObjectPath(TEXT("/Game/DS2/UI/T_DS2_TransitionCar.T_DS2_TransitionCar"));
	UPROPERTY(Config) float MinimumDisplaySeconds = 0.8f;

private:
	UPROPERTY(Transient) TObjectPtr<UDS2LoadingScreenWidget> ActiveWidget;
	FDelegateHandle PreLoadHandle;
	FDelegateHandle PostLoadHandle;
	void HandlePreLoadMap(const FString& MapName);
	void HandlePostLoadMap(UWorld* World);

	/** Builds the widget for a destination map; null for the seamless TransitionMap hop. */
	UDS2LoadingScreenWidget* BuildWidget(const FString& MapName);

	// Seamless travel (lobby -> race -> lobby) never goes through the MoviePlayer: the old world is
	// swapped for the empty TransitionMap while the destination streams in, which rendered black.
	// The loading widget is put straight on the game viewport for that whole span instead.
	FDelegateHandle SeamlessStartHandle;
	FDelegateHandle TravelFailureHandle;
	FDelegateHandle NetworkFailureHandle;
	FTSTicker::FDelegateHandle HideTicker;
	TSharedPtr<SWidget> ViewportContent;
	double ViewportShownAt = 0.0;
	void HandleSeamlessTravelStart(UWorld* World, const FString& MapName);
	void ShowOnViewport(const FString& MapName);
	void HideViewportWidget();
	void ScheduleViewportHide(float DelaySeconds);
};
