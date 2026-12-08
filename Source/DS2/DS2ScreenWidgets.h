#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "DS2CatalogTypes.h"
#include "DS2OnlineSubsystem.h"
#include "DS2RaceWidgets.h"
#include "DS2ScreenWidgets.generated.h"

/**
 * C++ parents for the DS2 front-end Widget Blueprints (Content/DS2/UI).
 *
 * Rule for every class in this file: it owns NO layout. The look (hierarchy, fonts, colours,
 * spacing, anchors) lives in the Widget Blueprint. C++ finds the designer's widgets by NAME
 * (BindWidgetOptional), feeds them real data and connects their buttons to real actions.
 * Rename a widget in the designer and only that piece of data stops updating; nothing crashes.
 */

class UBorder;
class UButton;
class UImage;
class UPanelWidget;
class UProgressBar;
class UScrollBox;
class UTextBlock;
class UWidget;
class UWidgetSwitcher;
class ADS2PlayerState;
class UDS2CatalogSubsystem;
class UDS2OnlineSubsystem;
class UDS2PlayerProfileSubsystem;
class UEditableTextBox;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnDS2NavItemClicked);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDS2IdClicked, FName, Id);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDS2IndexClicked, int32, Index);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDS2GarageClosed, bool, bConfirmed);

/** One element of a screen's entrance animation: fades + slides a named widget into place. */
USTRUCT(BlueprintType)
struct FDS2IntroItem
{
	GENERATED_BODY()
	/** Name of a widget in this Widget Blueprint. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Intro") FName WidgetName;
	/** Starting offset in slate units; it eases to (0,0). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Intro") FVector2D FromOffset = FVector2D(-48.0, 0.0);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Intro") float Delay = 0.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Intro") float Duration = 0.45f;
};

/** Shared helpers + designer-configurable entrance animation. */
UCLASS(Abstract)
class DS2_API UDS2ScreenBase : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Replays the entrance animation (called automatically on construct). */
	UFUNCTION(BlueprintCallable, Category = "DS2|UI") void PlayIntro();

protected:
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Intro")
	TArray<FDS2IntroItem> IntroItems;

	UDS2OnlineSubsystem* GetOnline() const;
	UDS2CatalogSubsystem* GetCatalog() const;
	UDS2PlayerProfileSubsystem* GetProfile() const;
	/** "12,500 CR" */
	static FText FormatCredits(int32 Credits);

	static void SetTextSafe(UTextBlock* Text, const FText& Value);
	static void SetTextSafe(UTextBlock* Text, const FString& Value) { SetTextSafe(Text, FText::FromString(Value)); }
	static void SetShown(UWidget* W, bool bShown, bool bCollapse = true);

	float IntroTime = -1.0f;
	void TickIntro(float DeltaTime);
};

// =====================================================================================
// Reusable rows / items
// =====================================================================================

/**
 * Menu / action row (WBP_DS2_NavItem). Label and sub-label are instance-editable, so each placed
 * item is configured in the designer. Hover and "selected" states recolour the designer's widgets.
 * Required: Btn_Hit. Optional: Txt_Label, Txt_Sub, Txt_Chevron, Border_Bg, Border_Accent.
 */
UCLASS(Abstract)
class DS2_API UDS2NavItemWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "DS2|Nav") void SetLabel(const FText& InLabel);
	UFUNCTION(BlueprintCallable, Category = "DS2|Nav") void SetSubLabel(const FText& InSub);
	/** Persistent highlight (e.g. the current page). */
	UFUNCTION(BlueprintCallable, Category = "DS2|Nav") void SetSelected(bool bInSelected);
	UFUNCTION(BlueprintCallable, Category = "DS2|Nav") void SetInteractable(bool bInteractable);
	/** Switches this button to the glass look at runtime (used by DS2Glass::ApplyToScreen). */
	UFUNCTION(BlueprintCallable, Category = "DS2|Nav") void EnableGlassStyle() { if (!bGlassStyle) { bGlassStyle = true; ApplyGlassText(); ApplyVisualState(); } }

	UPROPERTY(BlueprintAssignable, Category = "DS2|Nav") FOnDS2NavItemClicked OnClicked;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Nav") FText Label;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Nav") FText SubLabel;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Nav") bool bShowChevron = true;
	/** Primary actions keep the accent colour even when idle. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Nav") bool bPrimary = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Nav|Style") FLinearColor IdleBg = FLinearColor(0.0f, 0.0f, 0.0f, 0.0f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Nav|Style") FLinearColor HoverBg = FLinearColor(0.02f, 0.021f, 0.024f, 0.92f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Nav|Style") FLinearColor IdleText = FLinearColor(0.86f, 0.87f, 0.89f, 1.0f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Nav|Style") FLinearColor AccentText = FLinearColor(1.0f, 0.434f, 0.027f, 1.0f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Nav|Style") FLinearColor DisabledText = FLinearColor(0.32f, 0.33f, 0.35f, 1.0f);

	/** Glassmorphism look (main menu): rounded translucent button, white spaced text, hover grow. Tick it per button. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Nav|Glass") bool bGlassStyle = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Nav|Glass") int32 GlassLabelSize = 22;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Nav|Glass") float GlassCornerRadius = 14.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Nav|Glass") FLinearColor GlassPressedOutline = FLinearColor(0.0f, 0.85f, 1.0f, 0.8f);
	/** "HoverGrow": scale reached while hovered, and the time to get there. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Nav|Glass") float HoverGrowScale = 1.05f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Nav|Glass") float HoverGrowSeconds = 0.15f;

protected:
	virtual void NativePreConstruct() override;
	virtual void NativeConstruct() override;

	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> Btn_Hit;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Label;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Sub;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Chevron;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> Border_Bg;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> Border_Accent;

	bool bHovered = false;
	bool bSelected = false;
	bool bEnabledState = true;
	bool bPressed = false;
	float CurrentScale = 1.0f;

	void ApplyVisualState();
	void ApplyGlassText();
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	UFUNCTION() void HandlePressed();
	UFUNCTION() void HandleReleased();
	UFUNCTION() void HandleClicked();
	UFUNCTION() void HandleHovered();
	UFUNCTION() void HandleUnhovered();
};

/** EOS lobby search result row (WBP_DS2_SessionRow). */
UCLASS(Abstract)
class DS2_API UDS2SessionRowWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Setup(const FDS2SessionInfo& Info);
	UPROPERTY(BlueprintAssignable, Category = "DS2|Sessions") FOnDS2IndexClicked OnJoinClicked;

protected:
	virtual void NativeConstruct() override;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> Btn_Join;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_JoinLabel;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Host;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Track;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Players;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_State;
	int32 SearchIndex = INDEX_NONE;
	UFUNCTION() void HandleJoin();
};

/** Garage car card in the bottom strip (WBP_DS2_CarCard). */
UCLASS(Abstract)
class DS2_API UDS2CarCardWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Setup(const FDS2VehicleDefinition& Def, int32 InIndex, bool bPreviewed, bool bCurrent, bool bOwned = true);
	UPROPERTY(BlueprintAssignable, Category = "DS2|Garage") FOnDS2IdClicked OnCardClicked;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Style") FLinearColor LockedText = FLinearColor(0.42f, 0.43f, 0.45f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Style") FLinearColor IdleBg = FLinearColor(0.018f, 0.019f, 0.022f, 0.86f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Style") FLinearColor ActiveBg = FLinearColor(0.045f, 0.047f, 0.054f, 0.96f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Style") FLinearColor Accent = FLinearColor(1.0f, 0.434f, 0.027f, 1.0f);

protected:
	virtual void NativeConstruct() override;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> Btn_Hit;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> Border_Bg;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> Border_Underline;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Index;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Name;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Class;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Current;
	/** Optional: price / OWNED line under the name. Without it the price is shown in Txt_Class. */
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Price;
	/** Optional: lock icon / badge shown while the car is not owned. */
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UWidget> Panel_Locked;
	FName VehicleId;
	UFUNCTION() void HandleClicked();
};

/** Lobby roster row (WBP_DS2_LobbyPlayerRow). */
UCLASS(Abstract)
class DS2_API UDS2LobbyPlayerRowWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Setup(const ADS2PlayerState* PS, const FText& CarName, int32 DisplaySlot, bool bIsLocal);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Style") FLinearColor ReadyColor = FLinearColor(0.20f, 0.80f, 0.42f, 1.0f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Style") FLinearColor NotReadyColor = FLinearColor(0.32f, 0.33f, 0.35f, 1.0f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Style") FLinearColor LocalBg = FLinearColor(0.045f, 0.047f, 0.054f, 0.96f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Style") FLinearColor OtherBg = FLinearColor(0.018f, 0.019f, 0.022f, 0.86f);

protected:
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> Border_Bg;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> Border_Ready;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UWidget> Panel_Host;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UWidget> Panel_Local;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Slot;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Name;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Car;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Ready;
};

/** Lobby track card (WBP_DS2_TrackCard). */
UCLASS(Abstract)
class DS2_API UDS2TrackCardWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Setup(const FDS2TrackDefinition& Track, bool bSelected, bool bCanSelect);
	FName GetTrackId() const { return TrackId; }
	UPROPERTY(BlueprintAssignable, Category = "DS2|Lobby") FOnDS2IdClicked OnTrackClicked;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Style") FLinearColor IdleBg = FLinearColor(0.018f, 0.019f, 0.022f, 0.86f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Style") FLinearColor SelectedBg = FLinearColor(0.045f, 0.047f, 0.054f, 0.96f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Style") FLinearColor Accent = FLinearColor(1.0f, 0.434f, 0.027f, 1.0f);

protected:
	virtual void NativeConstruct() override;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> Btn_Hit;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> Border_Bg;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> Border_Accent;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Name;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Meta;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Modes;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UImage> Img_Preview;
	FName TrackId;
	UFUNCTION() void HandleClicked();
};

/** Floating 3D name tag above each lobby car (WBP_DS2_Nameplate). */
UCLASS(Abstract)
class DS2_API UDS2NameplateWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "DS2|Lobby")
	void SetPlate(const FString& DriverName, const FString& CarName, bool bReady, bool bHost);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Style") FLinearColor ReadyColor = FLinearColor(0.20f, 0.80f, 0.42f, 1.0f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Style") FLinearColor NotReadyColor = FLinearColor(0.45f, 0.46f, 0.48f, 1.0f);

protected:
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Name;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Car;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Ready;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> Border_Ready;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UWidget> Panel_Host;
};

/** Compact HUD standings row (WBP_DS2_LeaderRow). */
UCLASS(Abstract)
class DS2_API UDS2LeaderRowWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Setup(int32 Position, const FString& Name, const FString& Value, bool bIsLocal);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Style") FLinearColor LocalBg = FLinearColor(1.0f, 0.434f, 0.027f, 0.92f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Style") FLinearColor OtherBg = FLinearColor(0.012f, 0.013f, 0.016f, 0.72f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Style") FLinearColor LocalText = FLinearColor(0.012f, 0.013f, 0.016f, 1.0f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Style") FLinearColor OtherText = FLinearColor(0.92f, 0.93f, 0.94f, 1.0f);

protected:
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> Border_Bg;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Pos;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Name;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Value;
};

/** Standings / results table row (WBP_DS2_ResultRow). Used by Pause and Results. */
UCLASS(Abstract)
class DS2_API UDS2ResultRowWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "DS2|Results")
	void SetupRow(const FDS2ResultRow& Row, bool bRaceTimed);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Style") FLinearColor RowBg = FLinearColor(0.012f, 0.013f, 0.016f, 0.62f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Style") FLinearColor LocalBg = FLinearColor(0.10f, 0.045f, 0.004f, 0.78f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Style") FLinearColor Accent = FLinearColor(1.0f, 0.434f, 0.027f, 1.0f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Style") FLinearColor TextColor = FLinearColor(0.92f, 0.93f, 0.94f, 1.0f);

protected:
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> Border_Bg;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> Border_Accent;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UWidget> Panel_Host;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Pos;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Name;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Car;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Time;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_BestLap;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Drift;
};

// =====================================================================================
// Screens
// =====================================================================================

class UDS2GarageWidget;

/**
 * Main Menu (WBP_DS2_MainMenu) in /Game/MYMAP.
 * Switcher_Pages: index 0 = home navigation, index 1 = online (host / find lobbies).
 */
UCLASS(Abstract)
class DS2_API UDS2MainMenuWidget : public UDS2ScreenBase
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "DS2|Menu") void ShowHome();
	UFUNCTION(BlueprintCallable, Category = "DS2|Menu") void ShowOnline();
	UFUNCTION(BlueprintCallable, Category = "DS2|Menu") void OpenGarage(bool bContinueToOnline);
	UFUNCTION(BlueprintCallable, Category = "DS2|Menu") void SetStatus(const FString& Message, bool bIsError = false);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Menu") TSubclassOf<UDS2SessionRowWidget> SessionRowClass;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Menu") TSubclassOf<UDS2GarageWidget> GarageWidgetClass;
	/** Optional overlays. When set, Play Solo opens track selection, Multiplayer opens matchmaking. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Menu") TSubclassOf<UUserWidget> TrackSelectWidgetClass;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Menu") TSubclassOf<UUserWidget> MatchmakingWidgetClass;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Menu") TSubclassOf<UUserWidget> SettingsWidgetClass;
	/** First-launch driver name prompt (WBP_NameEntry). Shown once, until a name is saved in the profile. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Menu") TSubclassOf<UUserWidget> NameEntryWidgetClass;

	UFUNCTION(BlueprintCallable, Category = "DS2|Menu") void OpenNameEntry();

	UFUNCTION(BlueprintCallable, Category = "DS2|Menu") void OpenSettings();
	UFUNCTION(BlueprintCallable, Category = "DS2|Menu") void OpenTrackSelect();
	UFUNCTION(BlueprintCallable, Category = "DS2|Menu") void OpenMatchmaking();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Style") FLinearColor OnlineColor = FLinearColor(0.20f, 0.80f, 0.42f, 1.0f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Style") FLinearColor OfflineColor = FLinearColor(1.0f, 0.434f, 0.027f, 1.0f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Style") FLinearColor ErrorColor = FLinearColor(1.0f, 0.16f, 0.12f, 1.0f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Style") FLinearColor StatusColor = FLinearColor(0.72f, 0.73f, 0.76f, 1.0f);

protected:
public:
	/** "FadeIn": menu render opacity 0 -> 1 over FadeInSeconds. Plays on construct and when the intro ends. */
	UFUNCTION(BlueprintCallable, Category = "DS2|Menu") void PlayFadeIn() { FadeAlpha = 0.0f; SetRenderOpacity(0.0f); }
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Menu") float FadeInSeconds = 0.4f;
	float FadeAlpha = 1.0f;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UWidgetSwitcher> Switcher_Pages;
	// Home
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UDS2NavItemWidget> Nav_Multiplayer;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UDS2NavItemWidget> Nav_FreeDrive;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UDS2NavItemWidget> Nav_Garage;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UDS2NavItemWidget> Nav_Account;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UDS2NavItemWidget> Nav_Quit;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UDS2NavItemWidget> Nav_Settings;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UDS2NavItemWidget> Nav_Guest;
	// Online
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UDS2NavItemWidget> Nav_HostLobby;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UDS2NavItemWidget> Nav_FindLobbies;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UDS2NavItemWidget> Nav_MaxPlayers;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UDS2NavItemWidget> Nav_ChangeCar;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UDS2NavItemWidget> Nav_OnlineBack;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UPanelWidget> List_Sessions;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_SessionsEmpty;
	// Info
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_PageTitle;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_AccountState;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_AccountName;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UBorder> Border_AccountDot;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Status;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_FeaturedName;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_FeaturedClass;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UWidget> Panel_Featured;
	/** Credits from the saved profile ("12,500 CR"). */
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Credits;
	/** Driver name from the saved profile. */
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_DriverName;

	UPROPERTY(Transient) TObjectPtr<UDS2GarageWidget> GarageWidget;
	/** The one overlay screen currently shown on top of the menu (settings / tracks / matchmaking). */
	UPROPERTY(Transient) TObjectPtr<UUserWidget> OverlayWidget;
	bool bReturnToMatchmakingAfterGarage = false;

	UUserWidget* ShowOverlay(TSubclassOf<UUserWidget> Class);
	UFUNCTION() void CloseOverlay();
	UFUNCTION() void OnSoloTrackConfirmed(FName TrackId);
	UFUNCTION() void OnMatchmakingChangeCar();
	UFUNCTION() void OnGuest();

	int32 MaxPlayers = 8;
	bool bDelegatesBound = false;
	bool bOpenOnlineAfterGarage = false;
	/** Solo flow: track chosen first, then the garage, then the race loads. */
	FName PendingSoloTrackId = NAME_None;
	bool bStartSoloAfterGarage = false;
	/** Multiplayer pressed while signed out: open matchmaking once Epic login succeeds. */
	bool bOpenMultiplayerAfterLogin = false;
	/** Last EOS login / connection attempt failed (shown as CONNECTION ERROR until the next success). */
	bool bConnectionError = false;
	FString LastConnectionError;
	TArray<FDS2SessionInfo> CachedSessions;

	void RefreshAccount();
	void RefreshFeatured();
	void RefreshProfile();
	void BindProfile();
	void UnbindProfile();
	bool bProfileBound = false;
	UFUNCTION() void HandleCreditsChanged(int32 NewCredits, int32 Delta);
	UFUNCTION() void HandleNameChanged(const FString& NewName);
	UFUNCTION() void OnNameEntryDone();
	void RefreshOnlineHeader();
	void PopulateSessions();
	void BindOnline();
	void UnbindOnline();
	FName GetFeaturedVehicleId() const;

	UFUNCTION() void OnMultiplayer();
	UFUNCTION() void OnFreeDrive();
	UFUNCTION() void OnGarage();
	UFUNCTION() void OnAccount();
	UFUNCTION() void OnQuit();
	UFUNCTION() void OnHost();
	UFUNCTION() void OnFind();
	UFUNCTION() void OnCycleMaxPlayers();
	UFUNCTION() void OnChangeCar();
	UFUNCTION() void OnJoinRow(int32 SearchIndex);
	UFUNCTION() void OnGarageClosed(bool bConfirmed);

	UFUNCTION() void HandleLogin(bool bOk, const FString& PlayerId);
	UFUNCTION() void HandleLogout(bool bOk, const FString& Error);
	UFUNCTION() void HandleOp(bool bOk, const FString& Message);
	UFUNCTION() void HandleSearch(bool bOk, const TArray<FDS2SessionInfo>& Results, const FString& Error);
	UFUNCTION() void HandleConnection(EDS2ConnectionState State, const FString& Message);
};

/** Garage (WBP_DS2_Garage): browse the catalog on the 3D showroom turntable and pick a car. */
UCLASS(Abstract)
class DS2_API UDS2GarageWidget : public UDS2ScreenBase
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "DS2|Garage") void PreviewVehicle(FName VehicleId);
	UFUNCTION(BlueprintCallable, Category = "DS2|Garage") void Step(int32 Direction);
	UFUNCTION(BlueprintCallable, Category = "DS2|Garage") void Confirm();
	UFUNCTION(BlueprintCallable, Category = "DS2|Garage") void Close();

	UPROPERTY(BlueprintAssignable, Category = "DS2|Garage") FOnDS2GarageClosed OnGarageClosed;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Garage") TSubclassOf<UDS2CarCardWidget> CarCardClass;

protected:
	virtual void NativeConstruct() override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> Btn_Prev;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UButton> Btn_Next;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UDS2NavItemWidget> Nav_Select;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UDS2NavItemWidget> Nav_Back;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_CarName;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_CarClass;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_CarDesc;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Index;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UWidget> Panel_Current;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UProgressBar> Bar_TopSpeed;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UProgressBar> Bar_Accel;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UProgressBar> Bar_Steering;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UProgressBar> Bar_Traction;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_TopSpeed;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Accel;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Steering;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Traction;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Gears;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Features;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UPanelWidget> Strip_Cars;
	// Economy
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Credits;
	/** "6,000 CR" for a locked car, "OWNED" for an owned one. */
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Price;
	/** "LOCKED" / "OWNED" / "SELECTED". */
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_OwnState;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UWidget> Panel_Locked;
	/** Purchase feedback ("Not enough Credits..."). */
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Message;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Style") FLinearColor OwnedColor = FLinearColor(0.20f, 0.80f, 0.42f, 1.0f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Style") FLinearColor LockedColor = FLinearColor(1.0f, 0.434f, 0.027f, 1.0f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Style") FLinearColor ErrorColor = FLinearColor(1.0f, 0.16f, 0.12f, 1.0f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Style") FLinearColor MessageColor = FLinearColor(0.72f, 0.73f, 0.76f, 1.0f);

	TArray<FDS2VehicleDefinition> Vehicles;
	FName PreviewedId;
	bool bClosing = false;
	/** A locked car whose BUY button was pressed once: the next press confirms the purchase. */
	FName PendingPurchaseId = NAME_None;

	virtual void NativeDestruct() override;
	void RefreshEconomy();
	void ShowMessage(const FText& Message, bool bIsError);
	bool IsOwned(FName Id) const;
	UFUNCTION() void HandleCreditsChanged(int32 NewCredits, int32 Delta);

	void RebuildStrip();
	int32 IndexOf(FName Id) const;

	UFUNCTION() void OnPrev();
	UFUNCTION() void OnNext();
	UFUNCTION() void OnCard(FName Id);
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnDS2NameEntryDone);

/**
 * First-launch driver name prompt (WBP_NameEntry). The name is validated and saved by
 * UDS2PlayerProfileSubsystem; once saved, the game never asks again.
 * Required: Input_Name. Optional: Nav_Confirm, Txt_Error, Txt_Title, Txt_Hint.
 */
UCLASS(Abstract)
class DS2_API UDS2PlayerNameWidget : public UDS2ScreenBase
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "DS2|Profile") void Submit();
	UPROPERTY(BlueprintAssignable, Category = "DS2|Profile") FOnDS2NameEntryDone OnNameSaved;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Style") FLinearColor ErrorColor = FLinearColor(1.0f, 0.16f, 0.12f, 1.0f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Style") FLinearColor HintColor = FLinearColor(0.55f, 0.56f, 0.58f, 1.0f);

protected:
	virtual void NativeConstruct() override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	/** Whoever focuses this screen (menu overlay, gamepad nav) lands in the text box, ready to type. */
	virtual FReply NativeOnFocusReceived(const FGeometry& InGeometry, const FFocusEvent& InFocusEvent) override;

	UPROPERTY(meta = (BindWidget)) TObjectPtr<UEditableTextBox> Input_Name;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UDS2NavItemWidget> Nav_Confirm;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Error;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Title;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Hint;

	UFUNCTION() void HandleCommitted(const FText& Text, ETextCommit::Type CommitMethod);
	UFUNCTION() void HandleChanged(const FText& Text);
};

class ADS2LobbyGameState;

/** Multiplayer Lobby (WBP_DS2_Lobby) over the LobbyMap 3D grid of real player cars. */
UCLASS(Abstract)
class DS2_API UDS2LobbyScreenWidget : public UDS2ScreenBase
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "DS2|Lobby") void RefreshLobby();
	UFUNCTION(BlueprintCallable, Category = "DS2|Lobby") void ShowFeedback(const FString& Message, bool bIsError = false);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Lobby") TSubclassOf<UDS2LobbyPlayerRowWidget> PlayerRowClass;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Lobby") TSubclassOf<UDS2TrackCardWidget> TrackCardClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Style") FLinearColor GoColor = FLinearColor(0.20f, 0.80f, 0.42f, 1.0f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Style") FLinearColor WaitColor = FLinearColor(1.0f, 0.434f, 0.027f, 1.0f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Style") FLinearColor ErrorColor = FLinearColor(1.0f, 0.16f, 0.12f, 1.0f);

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_LobbyTitle;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Capacity;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Phase;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_Feedback;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_TrackName;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_TrackDesc;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_TrackMeta;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_TrackRole;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> Txt_LocalCar;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UPanelWidget> List_Players;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UPanelWidget> List_Tracks;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UDS2NavItemWidget> Nav_Ready;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UDS2NavItemWidget> Nav_Start;
	UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UDS2NavItemWidget> Nav_Leave;

	FTimerHandle RefreshTimer;
	TWeakObjectPtr<ADS2LobbyGameState> BoundGS;
	UPROPERTY(Transient) TArray<TObjectPtr<UDS2TrackCardWidget>> TrackCards;
	FString LastSignature;

	void TryBind();
	UFUNCTION() void HandleLobbyChanged();
	UFUNCTION() void OnReady();
	UFUNCTION() void OnStart();
	UFUNCTION() void OnLeave();
	UFUNCTION() void OnTrack(FName TrackId);
};
