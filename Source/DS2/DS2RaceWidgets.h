#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "DS2PlayerState.h"
#include "DS2RaceGameState.h"
#include "DS2RaceWidgets.generated.h"

/**
 * C++ parents for the in-race Widget Blueprints. They contain NO layout:
 * the look lives in WBP_DS2_DriveHUD / WBP_DS2_Pause / WBP_DS2_Results (UMG, designer-editable).
 * These classes expose real game data and actions as Blueprint nodes, and fill any designer
 * widget that uses one of the BindWidgetOptional names below.
 */

class UBorder;
class UPanelWidget;
class UProgressBar;
class UTextBlock;
class UWidget;
class UDS2LeaderRowWidget;
class UDS2NavItemWidget;
class UDS2ResultRowWidget;

USTRUCT(BlueprintType)
struct FDS2ResultRow
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "DS2|Results") int32 Position = 0;
	UPROPERTY(BlueprintReadOnly, Category = "DS2|Results") FString DriverName;
	UPROPERTY(BlueprintReadOnly, Category = "DS2|Results") FText VehicleName;
	UPROPERTY(BlueprintReadOnly, Category = "DS2|Results") bool bFinished = false;
	UPROPERTY(BlueprintReadOnly, Category = "DS2|Results") float FinishTimeSeconds = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "DS2|Results") float BestLapSeconds = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "DS2|Results") int32 DriftScore = 0;
	UPROPERTY(BlueprintReadOnly, Category = "DS2|Results") int32 CurrentLap = 0;
	UPROPERTY(BlueprintReadOnly, Category = "DS2|Results") bool bIsLocalPlayer = false;
	UPROPERTY(BlueprintReadOnly, Category = "DS2|Results") bool bIsHost = false;
};

/** Shared data access for every race widget. */
UCLASS(Abstract)
class DS2_API UDS2RaceWidgetBase : public UUserWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintPure, Category = "DS2|Race") ADS2RaceGameState* GetRaceState() const;
	UFUNCTION(BlueprintPure, Category = "DS2|Race") ADS2PlayerState* GetLocalDS2PlayerState() const;

	/** Leaderboard / results rows ordered by position. */
	UFUNCTION(BlueprintCallable, Category = "DS2|Race") TArray<FDS2ResultRow> BuildStandings() const;

	/** Display name of the active track ("" if unknown). */
	UFUNCTION(BlueprintPure, Category = "DS2|Race") FText GetTrackDisplayName() const;

	/** Leaves the EOS session properly (host ends it for everyone; a client only leaves). */
	UFUNCTION(BlueprintCallable, Category = "DS2|Race") void LeaveToMainMenu();

	/** "1:23.456" (or "--:--.---" for <= 0). */
	UFUNCTION(BlueprintPure, Category = "DS2|Format") static FText FormatRaceTime(float Seconds);
	/** "1st", "2nd", ... */
	UFUNCTION(BlueprintPure, Category = "DS2|Format") static FText FormatOrdinal(int32 Position);

	/** Standings table rows (WBP_DS2_ResultRow). Used by Pause and Results. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Race") TSubclassOf<UDS2ResultRowWidget> ResultRowClass;

protected:
	/** Fills a panel with one ResultRowClass row per driver. */
	void FillStandings(UPanelWidget* List);
};

/** Driving HUD data. Values come from the possessed DriftMaster car and replicated race state. */
UCLASS(Abstract)
class DS2_API UDS2DriveHudWidget : public UDS2RaceWidgetBase
{
	GENERATED_BODY()

public:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	/** Smoothed ground speed of the viewed car, km/h. */
	UFUNCTION(BlueprintPure, Category = "DS2|HUD") float GetSpeedKmh() const { return SmoothedSpeedKmh; }
	/** Reads DriftMaster's own RPM variable. Returns false if the car does not have one. */
	UFUNCTION(BlueprintPure, Category = "DS2|HUD") bool GetEngineRPM(float& OutRPM, float& OutMaxRPM) const;
	/** 0..1 for an RPM bar (0 if unavailable). */
	UFUNCTION(BlueprintPure, Category = "DS2|HUD") float GetRPMAlpha() const;
	/** DriftMaster "Current Gear" / "Reverse" as a display label ("R" or the number). Empty if unavailable. */
	UFUNCTION(BlueprintPure, Category = "DS2|HUD") FText GetGearLabel() const;
	/** True after ~1.5 s of driving away from the next checkpoint. */
	UFUNCTION(BlueprintPure, Category = "DS2|HUD") bool IsWrongWay() const { return bWrongWay; }
	/** Current lap time from replicated lap start. */
	UFUNCTION(BlueprintPure, Category = "DS2|HUD") float GetCurrentLapSeconds() const;
	/** True on Android / iOS (or when bForceTouchLayout is set). */
	UFUNCTION(BlueprintPure, Category = "DS2|HUD") bool IsTouchLayout() const;

	/** Fired once per drift result (banked or lost) for the local player: play score pops here. */
	UFUNCTION(BlueprintImplementableEvent, Category = "DS2|HUD") void OnLocalDriftEvent(const FDS2DriftEvent& Event);
	/** Fired when race phase changes (countdown, go, finished...). */
	UFUNCTION(BlueprintImplementableEvent, Category = "DS2|HUD") void OnRacePhaseChanged(EDS2RacePhase NewPhase);
	/** Fired when the local player completes a lap (not the final one). */
	UFUNCTION(BlueprintImplementableEvent, Category = "DS2|HUD") void OnLocalLapCompleted(int32 NewLap, float LapSeconds, bool bPersonalBest);
	/** Fired when the wrong-way state flips. */
	UFUNCTION(BlueprintImplementableEvent, Category = "DS2|HUD") void OnWrongWayChanged(bool bNowWrongWay);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|HUD") TSubclassOf<UDS2LeaderRowWidget> LeaderRowClass;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|HUD") int32 LeaderboardRows = 5;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|HUD|Touch") int32 TouchLeaderboardRows = 3;
	/** Preview the Android layout on desktop. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|HUD|Touch") bool bForceTouchLayout = false;
	/** On touch devices the speed cluster moves from the bottom-right (throttle thumb) to bottom-centre. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|HUD|Touch") FVector2D TouchClusterOffset = FVector2D(0.0, -36.0);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|HUD|Touch") float TouchClusterScale = 0.85f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|HUD|Style") FLinearColor AccentColor = FLinearColor(1.0f, 0.434f, 0.027f, 1.0f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|HUD|Style") FLinearColor LostColor = FLinearColor(1.0f, 0.16f, 0.12f, 1.0f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|HUD|Style") FLinearColor RedlineColor = FLinearColor(1.0f, 0.16f, 0.12f, 1.0f);

protected:
	// Speed cluster
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UWidget> Panel_Cluster;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Speed;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Gear;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UProgressBar> Bar_RPM;
	// Race info
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UWidget> Panel_RaceInfo;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Position;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_PositionTotal;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Lap;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_RaceTime;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_LapTime;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_BestLap;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Mode;
	// Drift
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_DriftScore;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UWidget> Panel_DriftLive;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_DriftPending;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_DriftMult;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UWidget> Panel_DriftEvent;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_DriftEventPoints;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_DriftEventLabel;
	// Standings / notices
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UWidget> Panel_Leaderboard;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UPanelWidget> List_Leaderboard;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UWidget> Panel_Countdown;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Countdown;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UWidget> Panel_WrongWay;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UWidget> Panel_Notice;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Notice;
	// Timed checkpoint event (Phase 2)
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UWidget> Panel_Timer;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_TimeLeft;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_TimeBonus;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Checkpoints;

public:
	/** Clock turns this colour under LowTimeSeconds. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|HUD|Timed") float LowTimeSeconds = 10.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|HUD|Timed") FLinearColor BonusColor = FLinearColor(0.35f, 1.0f, 0.45f, 1.0f);

private:
	int32 LastSeenBonusSerial = 0;
	float BonusAge = 100.0f;
	float LowTimePhase = 0.0f;
	EDS2TimedOutcome LastSeenOutcome = EDS2TimedOutcome::None;
	void UpdateTimedWidgets(float DeltaTime);
	float SmoothedSpeedKmh = 0.0f;
	FVector LastLocation = FVector::ZeroVector;
	bool bHasLastLocation = false;
	bool bWrongWay = false;
	float WrongWayTimer = 0.0f;
	EDS2RacePhase LastPhase = EDS2RacePhase::WaitingForPlayers;
	int32 LastSeenLap = 0;
	int32 LastSeenDriftSerial = 0;
	TWeakObjectPtr<ADS2PlayerState> BoundPS;

	// Presentation state
	int32 ShownSpeed = -1;
	float DriftEventAge = 100.0f;
	/** Drift score display fades in while drifting and out (opacity 1 -> 0) shortly after the drift ends. */
	float DriftHudAlpha = 0.0f;
	float DriftHudIdle = 100.0f;
	float NoticeAge = 100.0f;
	float GoAge = 100.0f;
	float LeaderboardTimer = 0.0f;
	bool bTouchApplied = false;

	void TrackPhase();
	void TrackLocalPlayer();
	void UpdateSpeedAndWrongWay(float DeltaTime);
	void UpdateWidgets(float DeltaTime);
	void RefreshLeaderboard();
	void ShowDriftEvent(const FDS2DriftEvent& Event);
	void ShowNotice(const FText& Text);
	void ApplyTouchLayout();
};

/** Pause menu actions. */
UCLASS(Abstract)
class DS2_API UDS2PauseMenuWidget : public UDS2RaceWidgetBase
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "DS2|Pause") void Resume();
	UFUNCTION(BlueprintPure, Category = "DS2|Pause") bool IsLocalHost() const;
	UFUNCTION(BlueprintPure, Category = "DS2|Pause") bool IsOnlineSession() const;
	/** Round-trip time to the server in ms (0 for host/solo). */
	UFUNCTION(BlueprintPure, Category = "DS2|Pause") int32 GetPingMs() const;

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UDS2NavItemWidget> Nav_Resume;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UDS2NavItemWidget> Nav_Leave;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UDS2NavItemWidget> Nav_Settings;
	/** Solo only. Hidden online (a client must never restart the host's race). */
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UDS2NavItemWidget> Nav_Restart;
	/** Online host only: ends the race and takes everyone back to the lobby. */
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UDS2NavItemWidget> Nav_ReturnLobby;

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Pause") TSubclassOf<UUserWidget> SettingsWidgetClass;

protected:
	UPROPERTY(Transient) TObjectPtr<UUserWidget> SettingsWidget;
	UFUNCTION() void OnSettingsClicked();
	UFUNCTION() void OnSettingsClosed();
	UFUNCTION() void OnRestartClicked();
	UFUNCTION() void OnReturnLobbyClicked();
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_TrackName;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_SessionInfo;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_RaceClock;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UPanelWidget> List_Standings;

	float RefreshTimer = 0.0f;
	float IntroT = 0.0f;
	void RefreshInfo();
	UFUNCTION() void OnLeaveClicked();
};

/** Results screen. Uses BuildStandings() and GetRaceState()->GetResultsRemaining(). */
UCLASS(Abstract)
class DS2_API UDS2ResultsWidget : public UDS2RaceWidgetBase
{
	GENERATED_BODY()

protected:
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_TrackName;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Headline;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_SubHeadline;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Return;
	/** Single-player Credits earned this race ("+3,500 CR  ·  BALANCE 9,000 CR"). Hidden online. */
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Reward;
	/** Timed event: personal record line ("NEW PERSONAL RECORD" / "RECORD 2:04.310"). */
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Record;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UPanelWidget> List_Results;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UDS2NavItemWidget> Nav_Leave;

	float RefreshTimer = 0.0f;
	float IntroT = 0.0f;
	void RefreshResults();
	UFUNCTION() void OnLeave();
};
