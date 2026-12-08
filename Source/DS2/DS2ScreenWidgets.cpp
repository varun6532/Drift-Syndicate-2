#include "DS2ScreenWidgets.h"
#include "DS2GlassStyle.h"

#include "Components/Border.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Styling/SlateBrush.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Engine/Texture2D.h"
#include "Components/PanelWidget.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Components/WidgetSwitcher.h"
#include "DS2CatalogSubsystem.h"
#include "DS2PlayerProfileSubsystem.h"
#include "Components/EditableTextBox.h"
#include "DS2FrontEndWidgets.h"
#include "DS2LobbyGameState.h"
#include "DS2LobbyPlayerController.h"
#include "DS2MenuPlayerController.h"
#include "DS2PlayerState.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Kismet/KismetSystemLibrary.h"
#include "TimerManager.h"

#define LOCTEXT_NAMESPACE "DS2Screens"

namespace DS2Screens
{
	static FString Upper(const FText& T) { return T.ToString().ToUpper(); }

	static bool IsBackKey(const FKey& Key)
	{
		return Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right || Key == EKeys::Android_Back || Key == EKeys::BackSpace;
	}
	static bool IsAcceptKey(const FKey& Key)
	{
		return Key == EKeys::Enter || Key == EKeys::Gamepad_FaceButton_Bottom;
	}
	static FString TwoDigits(int32 N) { return FString::Printf(TEXT("%02d"), N); }
}

// =====================================================================================
// UDS2ScreenBase
// =====================================================================================

void UDS2ScreenBase::NativeConstruct()
{
	Super::NativeConstruct();
	DS2Glass::ApplyToScreen(this);
	PlayIntro();
}

void UDS2ScreenBase::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	TickIntro(InDeltaTime);
}

void UDS2ScreenBase::PlayIntro()
{
	if (IntroItems.IsEmpty())
	{
		IntroTime = -1.0f;
		return;
	}
	IntroTime = 0.0f;
	TickIntro(0.0f); // apply the start pose this frame, so nothing pops in at full opacity
}

void UDS2ScreenBase::TickIntro(float DeltaTime)
{
	if (IntroTime < 0.0f)
	{
		return;
	}
	IntroTime += DeltaTime;

	bool bAllDone = true;
	for (const FDS2IntroItem& Item : IntroItems)
	{
		UWidget* W = GetWidgetFromName(Item.WidgetName);
		if (!W)
		{
			continue;
		}
		const float Dur = FMath::Max(Item.Duration, 0.01f);
		const float T = FMath::Clamp((IntroTime - Item.Delay) / Dur, 0.0f, 1.0f);
		const float Ease = 1.0f - FMath::Pow(1.0f - T, 3.0f); // ease-out cubic
		W->SetRenderOpacity(Ease);
		W->SetRenderTranslation(Item.FromOffset * (1.0f - Ease));
		bAllDone &= (T >= 1.0f);
	}
	if (bAllDone)
	{
		IntroTime = -1.0f;
	}
}

UDS2OnlineSubsystem* UDS2ScreenBase::GetOnline() const
{
	return GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2OnlineSubsystem>() : nullptr;
}

UDS2CatalogSubsystem* UDS2ScreenBase::GetCatalog() const
{
	return GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2CatalogSubsystem>() : nullptr;
}

UDS2PlayerProfileSubsystem* UDS2ScreenBase::GetProfile() const
{
	return GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2PlayerProfileSubsystem>() : nullptr;
}

FText UDS2ScreenBase::FormatCredits(int32 Credits)
{
	return FText::Format(LOCTEXT("CreditsFmt", "{0} CR"), FText::AsNumber(Credits));
}

void UDS2ScreenBase::SetTextSafe(UTextBlock* Text, const FText& Value)
{
	if (Text)
	{
		Text->SetText(Value);
	}
}

void UDS2ScreenBase::SetShown(UWidget* W, bool bShown, bool bCollapse)
{
	if (W)
	{
		W->SetVisibility(bShown ? ESlateVisibility::SelfHitTestInvisible
			: (bCollapse ? ESlateVisibility::Collapsed : ESlateVisibility::Hidden));
	}
}

// =====================================================================================
// UDS2NavItemWidget
// =====================================================================================

void UDS2NavItemWidget::NativePreConstruct()
{
	Super::NativePreConstruct();
	// Runs in the designer too: each placed item shows its own label while editing.
	if (Txt_Label) Txt_Label->SetText(Label);
	if (Txt_Sub)
	{
		Txt_Sub->SetText(SubLabel);
		Txt_Sub->SetVisibility(SubLabel.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
	}
	if (Txt_Chevron) Txt_Chevron->SetVisibility(bShowChevron ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	ApplyVisualState();
}

void UDS2NavItemWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (Btn_Hit)
	{
		Btn_Hit->OnClicked.AddUniqueDynamic(this, &UDS2NavItemWidget::HandleClicked);
		Btn_Hit->OnHovered.AddUniqueDynamic(this, &UDS2NavItemWidget::HandleHovered);
		Btn_Hit->OnUnhovered.AddUniqueDynamic(this, &UDS2NavItemWidget::HandleUnhovered);
		Btn_Hit->OnPressed.AddUniqueDynamic(this, &UDS2NavItemWidget::HandlePressed);
		Btn_Hit->OnReleased.AddUniqueDynamic(this, &UDS2NavItemWidget::HandleReleased);
	}
	ApplyGlassText();
	ApplyVisualState();
}

void UDS2NavItemWidget::HandlePressed() { bPressed = true; ApplyVisualState(); }
void UDS2NavItemWidget::HandleReleased() { bPressed = false; ApplyVisualState(); }

void UDS2NavItemWidget::ApplyGlassText()
{
	if (!bGlassStyle) return;
	// Buttons placed in a fixed-size box (e.g. Garage Back / Keep This Car) get a compact version so the text fits.
	const bool bCompact = GetParent() && GetParent()->IsA<USizeBox>();
	// White, widely spaced label with a soft drop shadow; 24 x 14 px padding around the row.
	for (UTextBlock* T : { Txt_Label.Get(), Txt_Chevron.Get() })
	{
		if (!T) continue;
		FSlateFontInfo F = T->GetFont();
		F.Size = bCompact ? FMath::Min(GlassLabelSize, 17) : GlassLabelSize;
		F.LetterSpacing = bCompact ? 80 : 150;
		T->SetFont(F);
		T->SetShadowOffset(FVector2D(0.0, 2.0));
		T->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.5f));
	}
	if (Txt_Label)
	{
		if (UWidget* Row = Txt_Label->GetParent() ? Txt_Label->GetParent()->GetParent() : nullptr)
		{
			if (UOverlaySlot* OS = Cast<UOverlaySlot>(Row->Slot)) OS->SetPadding(bCompact ? FMargin(16.0f, 4.0f) : FMargin(24.0f, 14.0f));
		}
	}
	// The row grows with the bigger text (the template's fixed row height would make rows overlap).
	if (USizeBox* Root = Cast<USizeBox>(GetRootWidget()))
	{
		Root->ClearHeightOverride();
	}
	SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
}

void UDS2NavItemWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (!bGlassStyle) return;
	// "HoverGrow": 1.0 -> HoverGrowScale over HoverGrowSeconds on hover, and back (reverse) on unhover.
	const float Target = (bHovered && bEnabledState) ? HoverGrowScale : 1.0f;
	const float Rate = FMath::Abs(HoverGrowScale - 1.0f) / FMath::Max(0.01f, HoverGrowSeconds);
	const float NewScale = FMath::FInterpConstantTo(CurrentScale, Target, InDeltaTime, Rate);
	if (!FMath::IsNearlyEqual(NewScale, CurrentScale))
	{
		CurrentScale = NewScale;
		SetRenderScale(FVector2D(CurrentScale, CurrentScale));
	}
}

void UDS2NavItemWidget::SetLabel(const FText& InLabel)
{
	Label = InLabel;
	if (Txt_Label) Txt_Label->SetText(Label);
}

void UDS2NavItemWidget::SetSubLabel(const FText& InSub)
{
	SubLabel = InSub;
	if (Txt_Sub)
	{
		Txt_Sub->SetText(SubLabel);
		Txt_Sub->SetVisibility(SubLabel.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
	}
}

void UDS2NavItemWidget::SetSelected(bool bInSelected)
{
	bSelected = bInSelected;
	ApplyVisualState();
}

void UDS2NavItemWidget::SetInteractable(bool bInteractable)
{
	bEnabledState = bInteractable;
	if (Btn_Hit) Btn_Hit->SetIsEnabled(bInteractable);
	if (!bInteractable) bHovered = false;
	ApplyVisualState();
}

void UDS2NavItemWidget::ApplyVisualState()
{
	if (bGlassStyle)
	{
		// Rounded glass button: Normal / Hovered / Pressed (selected counts as hovered).
		const bool bHot = bEnabledState && (bHovered || bSelected);
		const bool bDown = bEnabledState && bPressed;
		const float Tint = bDown ? 0.28f : (bHot ? 0.18f : 0.06f);
		const FLinearColor Outline = bDown ? GlassPressedOutline : FLinearColor(1.0f, 1.0f, 1.0f, bHot ? 0.6f : 0.25f);
		const float Width = (bHot || bDown) ? 1.5f : 1.0f;
		if (Border_Bg)
		{
			FSlateBrush B;
			B.DrawAs = ESlateBrushDrawType::RoundedBox;
			B.TintColor = FSlateColor(FLinearColor(1.0f, 1.0f, 1.0f, Tint));
			B.OutlineSettings = FSlateBrushOutlineSettings(FVector4(GlassCornerRadius, GlassCornerRadius, GlassCornerRadius, GlassCornerRadius), FSlateColor(Outline), Width);
			B.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
			Border_Bg->SetBrush(B);
			Border_Bg->SetBrushColor(FLinearColor::White);
		}
		if (Border_Accent) Border_Accent->SetVisibility(ESlateVisibility::Hidden);
		const FLinearColor TextCol = bEnabledState ? FLinearColor::White : DisabledText;
		if (Txt_Label) Txt_Label->SetColorAndOpacity(FSlateColor(TextCol));
		if (Txt_Chevron) Txt_Chevron->SetColorAndOpacity(FSlateColor(TextCol));
		return;
	}
	const bool bLit = bEnabledState && (bHovered || bSelected);
	if (Border_Bg) Border_Bg->SetBrushColor(bLit ? HoverBg : IdleBg);
	if (Border_Accent) Border_Accent->SetVisibility(bLit ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);

	const FLinearColor TextCol = !bEnabledState ? DisabledText : ((bLit || bPrimary) ? AccentText : IdleText);
	if (Txt_Label) Txt_Label->SetColorAndOpacity(FSlateColor(TextCol));
	if (Txt_Chevron) Txt_Chevron->SetColorAndOpacity(FSlateColor(TextCol));
}

void UDS2NavItemWidget::HandleClicked()
{
	if (bEnabledState)
	{
		OnClicked.Broadcast();
	}
}

void UDS2NavItemWidget::HandleHovered() { bHovered = true; ApplyVisualState(); }
void UDS2NavItemWidget::HandleUnhovered() { bHovered = false; ApplyVisualState(); }

// =====================================================================================
// Rows
// =====================================================================================

void UDS2SessionRowWidget::NativeConstruct()
{
	Super::NativeConstruct();
	DS2Glass::ApplyToRow(this);
	if (Btn_Join) Btn_Join->OnClicked.AddUniqueDynamic(this, &UDS2SessionRowWidget::HandleJoin);
}

void UDS2SessionRowWidget::Setup(const FDS2SessionInfo& Info)
{
	SearchIndex = Info.SearchResultIndex;
	const bool bInRace = Info.LobbyState.Equals(TEXT("InRace"), ESearchCase::IgnoreCase);
	const bool bCanJoin = Info.OpenSlots > 0 && !bInRace;

	if (Txt_Host) Txt_Host->SetText(FText::FromString(Info.HostName.IsEmpty() ? TEXT("DS2 LOBBY") : Info.HostName.ToUpper()));
	if (Txt_Track) Txt_Track->SetText(FText::FromString(Info.TrackName.IsEmpty() ? TEXT("Track not chosen yet") : Info.TrackName));
	if (Txt_Players) Txt_Players->SetText(FText::FromString(FString::Printf(TEXT("%d / %d"), Info.CurrentPlayers, Info.MaxPlayers)));
	if (Txt_State) Txt_State->SetText(FText::FromString(Info.LobbyState.ToUpper()));
	if (Txt_JoinLabel) Txt_JoinLabel->SetText(FText::FromString(bCanJoin ? TEXT("JOIN") : (bInRace ? TEXT("IN RACE") : TEXT("FULL"))));
	if (Btn_Join) Btn_Join->SetIsEnabled(bCanJoin);
}

void UDS2SessionRowWidget::HandleJoin()
{
	OnJoinClicked.Broadcast(SearchIndex);
}

void UDS2CarCardWidget::NativeConstruct()
{
	Super::NativeConstruct();
	DS2Glass::ApplyToRow(this);
	if (Btn_Hit) Btn_Hit->OnClicked.AddUniqueDynamic(this, &UDS2CarCardWidget::HandleClicked);
}

void UDS2CarCardWidget::Setup(const FDS2VehicleDefinition& Def, int32 InIndex, bool bPreviewed, bool bCurrent, bool bOwned)
{
	VehicleId = Def.VehicleId;
	if (Txt_Index) Txt_Index->SetText(FText::FromString(DS2Screens::TwoDigits(InIndex + 1)));
	if (Txt_Name) Txt_Name->SetText(FText::FromString(DS2Screens::Upper(Def.DisplayName)));
	const FText PriceText = bOwned ? LOCTEXT("CardOwned", "OWNED")
		: FText::Format(LOCTEXT("CardLocked", "LOCKED  ·  {0} CR"), FText::AsNumber(Def.PurchasePrice));
	if (Txt_Price)
	{
		Txt_Price->SetText(PriceText);
		Txt_Price->SetColorAndOpacity(FSlateColor(bOwned ? FLinearColor(0.20f, 0.80f, 0.42f, 1.0f) : Accent));
		if (Txt_Class) Txt_Class->SetText(Def.CategoryLabel);
	}
	else if (Txt_Class)
	{
		// No dedicated price text in this card layout: the class line carries the lock / price.
		Txt_Class->SetText(bOwned ? Def.CategoryLabel : PriceText);
		Txt_Class->SetColorAndOpacity(FSlateColor(bOwned ? FLinearColor(0.72f, 0.73f, 0.76f, 1.0f) : Accent));
	}
	if (Panel_Locked) Panel_Locked->SetVisibility(bOwned ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	if (Txt_Current) Txt_Current->SetVisibility(bCurrent ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Hidden);
	if (Border_Bg) Border_Bg->SetBrushColor(bPreviewed ? ActiveBg : IdleBg);
	if (Border_Underline)
	{
		Border_Underline->SetBrushColor(Accent);
		Border_Underline->SetVisibility(bPreviewed ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	}
	if (Txt_Name) Txt_Name->SetColorAndOpacity(FSlateColor(bPreviewed ? FLinearColor(0.95f, 0.95f, 0.96f, 1.0f) : (bOwned ? FLinearColor(0.55f, 0.56f, 0.58f, 1.0f) : LockedText)));
}

void UDS2CarCardWidget::HandleClicked()
{
	OnCardClicked.Broadcast(VehicleId);
}

void UDS2LobbyPlayerRowWidget::Setup(const ADS2PlayerState* PS, const FText& CarName, int32 DisplaySlot, bool bIsLocal)
{
	DS2Glass::ApplyToRow(this, 10.0f);
	if (!PS) return;
	if (Txt_Slot) Txt_Slot->SetText(FText::FromString(DS2Screens::TwoDigits(DisplaySlot + 1)));
	if (Txt_Name) Txt_Name->SetText(FText::FromString(PS->GetEffectiveDisplayName()));
	if (Txt_Car) Txt_Car->SetText(CarName);
	if (Txt_Ready)
	{
		Txt_Ready->SetText(PS->IsReady() ? LOCTEXT("Ready", "READY") : LOCTEXT("NotReady", "NOT READY"));
		Txt_Ready->SetColorAndOpacity(FSlateColor(PS->IsReady() ? ReadyColor : NotReadyColor));
	}
	if (Border_Ready) Border_Ready->SetBrushColor(PS->IsReady() ? ReadyColor : NotReadyColor);
	if (Panel_Host) Panel_Host->SetVisibility(PS->IsHost() ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	if (Panel_Local) Panel_Local->SetVisibility(bIsLocal ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	if (Border_Bg) Border_Bg->SetBrushColor(bIsLocal ? LocalBg : OtherBg);
}

void UDS2TrackCardWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (Btn_Hit) Btn_Hit->OnClicked.AddUniqueDynamic(this, &UDS2TrackCardWidget::HandleClicked);
	DS2Glass::ApplyToRow(this);
}

void UDS2TrackCardWidget::Setup(const FDS2TrackDefinition& Track, bool bSelected, bool bCanSelect)
{
	TrackId = Track.TrackId;
	if (Txt_Name) Txt_Name->SetText(FText::FromString(DS2Screens::Upper(Track.DisplayName)));
	if (Txt_Meta)
	{
		Txt_Meta->SetText(Track.bHasRaceRoute
			? FText::FromString(FString::Printf(TEXT("%d LAPS  ·  UP TO %d DRIVERS"), Track.DefaultLaps, Track.MaxRecommendedPlayers))
			: FText::FromString(FString::Printf(TEXT("NO LAPS  ·  UP TO %d DRIVERS"), Track.MaxRecommendedPlayers)));
	}
	if (Txt_Modes) Txt_Modes->SetText(Track.GetModesText());
	if (Img_Preview)
	{
		// Only a real capture of the map is ever shown; a missing preview hides the image.
		UTexture2D* Tex = Track.PreviewTexture.LoadSynchronous();
		if (Tex) Img_Preview->SetBrushFromTexture(Tex, false);
		Img_Preview->SetVisibility(Tex ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	}
	if (Border_Bg) Border_Bg->SetBrushColor(bSelected ? SelectedBg : IdleBg);
	if (Border_Accent)
	{
		Border_Accent->SetBrushColor(Accent);
		Border_Accent->SetVisibility(bSelected ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	}
	if (Btn_Hit) Btn_Hit->SetIsEnabled(bCanSelect);
}

void UDS2TrackCardWidget::HandleClicked()
{
	OnTrackClicked.Broadcast(TrackId);
}

void UDS2NameplateWidget::SetPlate(const FString& DriverName, const FString& CarName, bool bReady, bool bHost)
{
	if (Txt_Name) Txt_Name->SetText(FText::FromString(DriverName));
	if (Txt_Car) Txt_Car->SetText(FText::FromString(CarName.ToUpper()));
	if (Txt_Ready)
	{
		Txt_Ready->SetText(bReady ? LOCTEXT("PlateReady", "READY") : LOCTEXT("PlateNotReady", "NOT READY"));
		Txt_Ready->SetColorAndOpacity(FSlateColor(bReady ? ReadyColor : NotReadyColor));
	}
	if (Border_Ready) Border_Ready->SetBrushColor(bReady ? ReadyColor : NotReadyColor);
	if (Panel_Host) Panel_Host->SetVisibility(bHost ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
}

void UDS2LeaderRowWidget::Setup(int32 Position, const FString& Name, const FString& Value, bool bIsLocal)
{
	const FSlateColor Col(bIsLocal ? LocalText : OtherText);
	if (Border_Bg) Border_Bg->SetBrushColor(bIsLocal ? LocalBg : OtherBg);
	if (Txt_Pos) { Txt_Pos->SetText(FText::AsNumber(Position)); Txt_Pos->SetColorAndOpacity(Col); }
	if (Txt_Name) { Txt_Name->SetText(FText::FromString(Name.ToUpper())); Txt_Name->SetColorAndOpacity(Col); }
	if (Txt_Value) { Txt_Value->SetText(FText::FromString(Value)); Txt_Value->SetColorAndOpacity(Col); }
}

void UDS2ResultRowWidget::SetupRow(const FDS2ResultRow& Row, bool bRaceTimed)
{
	const FSlateColor Col(Row.bIsLocalPlayer ? Accent : TextColor);
	DS2Glass::ApplyToRow(this, 10.0f);
	if (Border_Bg) Border_Bg->SetBrushColor(Row.bIsLocalPlayer ? LocalBg : RowBg);
	if (Border_Accent)
	{
		Border_Accent->SetBrushColor(Accent);
		Border_Accent->SetVisibility(Row.bIsLocalPlayer ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	}
	if (Panel_Host) Panel_Host->SetVisibility(Row.bIsHost ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);

	if (Txt_Pos) { Txt_Pos->SetText(FText::FromString(Row.Position > 0 ? DS2Screens::TwoDigits(Row.Position) : TEXT("--"))); Txt_Pos->SetColorAndOpacity(Col); }
	if (Txt_Name) { Txt_Name->SetText(FText::FromString(Row.DriverName.ToUpper())); Txt_Name->SetColorAndOpacity(Col); }
	if (Txt_Car) Txt_Car->SetText(FText::FromString(DS2Screens::Upper(Row.VehicleName)));

	FText TimeText;
	if (!bRaceTimed) TimeText = LOCTEXT("NoTime", "—");
	else if (Row.bFinished) TimeText = UDS2RaceWidgetBase::FormatRaceTime(Row.FinishTimeSeconds);
	else TimeText = FText::FromString(Row.CurrentLap > 0 ? FString::Printf(TEXT("LAP %d"), Row.CurrentLap) : TEXT("—"));
	if (Txt_Time) { Txt_Time->SetText(TimeText); Txt_Time->SetColorAndOpacity(Col); }
	if (Txt_BestLap) Txt_BestLap->SetText(UDS2RaceWidgetBase::FormatRaceTime(Row.BestLapSeconds));
	if (Txt_Drift) { Txt_Drift->SetText(FText::AsNumber(Row.DriftScore)); Txt_Drift->SetColorAndOpacity(Col); }
}

// =====================================================================================
// UDS2MainMenuWidget
// =====================================================================================

void UDS2MainMenuWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (FadeAlpha < 1.0f)
	{
		FadeAlpha = FMath::Min(1.0f, FadeAlpha + InDeltaTime / FMath::Max(0.01f, FadeInSeconds));
		SetRenderOpacity(FadeAlpha);
	}
}

void UDS2MainMenuWidget::NativeConstruct()
{
	PlayFadeIn(); // "FadeIn" on construct
	// Dev / screenshot hook: -DS2OpenScreen=TrackSelect|Garage|Settings opens that screen straight away.
	FString DevScreen;
	if (FParse::Value(FCommandLine::Get(), TEXT("-DS2OpenScreen="), DevScreen))
	{
		FTimerHandle H;
		TWeakObjectPtr<UDS2MainMenuWidget> WeakThis(this);
		GetWorld()->GetTimerManager().SetTimer(H, [WeakThis, DevScreen]()
		{
			if (!WeakThis.IsValid()) return;
			if (DevScreen == TEXT("TrackSelect")) WeakThis->OpenTrackSelect();
			else if (DevScreen == TEXT("Garage")) WeakThis->OpenGarage(false);
			else if (DevScreen == TEXT("Settings")) WeakThis->OpenSettings();
		}, 1.0f, false);
	}
	SetIsFocusable(true);
	Super::NativeConstruct();

	if (Nav_Multiplayer) Nav_Multiplayer->OnClicked.AddUniqueDynamic(this, &UDS2MainMenuWidget::OnMultiplayer);
	if (Nav_FreeDrive) Nav_FreeDrive->OnClicked.AddUniqueDynamic(this, &UDS2MainMenuWidget::OnFreeDrive);
	if (Nav_Garage) Nav_Garage->OnClicked.AddUniqueDynamic(this, &UDS2MainMenuWidget::OnGarage);
	if (Nav_Account) Nav_Account->OnClicked.AddUniqueDynamic(this, &UDS2MainMenuWidget::OnAccount);
	if (Nav_Quit) Nav_Quit->OnClicked.AddUniqueDynamic(this, &UDS2MainMenuWidget::OnQuit);
	if (Nav_HostLobby) Nav_HostLobby->OnClicked.AddUniqueDynamic(this, &UDS2MainMenuWidget::OnHost);
	if (Nav_FindLobbies) Nav_FindLobbies->OnClicked.AddUniqueDynamic(this, &UDS2MainMenuWidget::OnFind);
	if (Nav_MaxPlayers) Nav_MaxPlayers->OnClicked.AddUniqueDynamic(this, &UDS2MainMenuWidget::OnCycleMaxPlayers);
	if (Nav_ChangeCar) Nav_ChangeCar->OnClicked.AddUniqueDynamic(this, &UDS2MainMenuWidget::OnChangeCar);
	if (Nav_OnlineBack) Nav_OnlineBack->OnClicked.AddUniqueDynamic(this, &UDS2MainMenuWidget::ShowHome);
	if (Nav_Settings) Nav_Settings->OnClicked.AddUniqueDynamic(this, &UDS2MainMenuWidget::OpenSettings);
	if (Nav_Guest) Nav_Guest->OnClicked.AddUniqueDynamic(this, &UDS2MainMenuWidget::OnGuest);

	BindOnline();
	SetStatus(FString());

	// Surface a connection error left by the previous session (e.g. host closed the lobby).
	if (UGameInstance* GI = GetGameInstance())
	{
		FBoolProperty* NeedsProp = FindFProperty<FBoolProperty>(GI->GetClass(), TEXT("NeedsConnectionMenu"));
		FStrProperty* MsgProp = FindFProperty<FStrProperty>(GI->GetClass(), TEXT("ConnectionMessage"));
		if (NeedsProp && MsgProp && NeedsProp->GetPropertyValue_InContainer(GI))
		{
			SetStatus(MsgProp->GetPropertyValue_InContainer(GI), true);
			MsgProp->SetPropertyValue_InContainer(GI, FString());
			NeedsProp->SetPropertyValue_InContainer(GI, false);
		}
	}

	if (UDS2CatalogSubsystem* Catalog = GetCatalog())
	{
		FDS2TrackDefinition Track;
		if (Nav_FreeDrive && Catalog->FindTrackById(Catalog->GetDefaultTrackId(), Track))
		{
			Nav_FreeDrive->SetSubLabel(FText::Format(LOCTEXT("SoloSub", "Offline  ·  {0}"), Track.DisplayName));
		}
	}

	BindProfile();
	RefreshAccount();
	RefreshFeatured();
	RefreshProfile();
	ShowHome();
	SetKeyboardFocus();

	// First launch: ask for the driver name once. Saved in the profile, never asked again.
	const UDS2PlayerProfileSubsystem* Profile = GetProfile();
	if (Profile && !Profile->HasPlayerName() && NameEntryWidgetClass)
	{
		OpenNameEntry();
	}
}

void UDS2MainMenuWidget::BindProfile()
{
	UDS2PlayerProfileSubsystem* Profile = GetProfile();
	if (!Profile || bProfileBound) return;
	Profile->OnCreditsChanged.AddUniqueDynamic(this, &UDS2MainMenuWidget::HandleCreditsChanged);
	Profile->OnPlayerNameChanged.AddUniqueDynamic(this, &UDS2MainMenuWidget::HandleNameChanged);
	bProfileBound = true;
}

void UDS2MainMenuWidget::UnbindProfile()
{
	UDS2PlayerProfileSubsystem* Profile = GetProfile();
	if (!Profile || !bProfileBound) return;
	Profile->OnCreditsChanged.RemoveDynamic(this, &UDS2MainMenuWidget::HandleCreditsChanged);
	Profile->OnPlayerNameChanged.RemoveDynamic(this, &UDS2MainMenuWidget::HandleNameChanged);
	bProfileBound = false;
}

void UDS2MainMenuWidget::RefreshProfile()
{
	const UDS2PlayerProfileSubsystem* Profile = GetProfile();
	SetTextSafe(Txt_Credits, Profile ? FormatCredits(Profile->GetCredits()) : FText::GetEmpty());
	SetTextSafe(Txt_DriverName, (Profile && Profile->HasPlayerName()) ? FText::FromString(Profile->GetPlayerName().ToUpper()) : LOCTEXT("NoName", "NEW DRIVER"));
}

void UDS2MainMenuWidget::HandleCreditsChanged(int32 NewCredits, int32 Delta) { RefreshProfile(); }
void UDS2MainMenuWidget::HandleNameChanged(const FString& NewName) { RefreshProfile(); RefreshAccount(); }

void UDS2MainMenuWidget::OpenNameEntry()
{
	if (UDS2PlayerNameWidget* W = Cast<UDS2PlayerNameWidget>(ShowOverlay(NameEntryWidgetClass)))
	{
		W->OnNameSaved.AddUniqueDynamic(this, &UDS2MainMenuWidget::OnNameEntryDone);
	}
}

void UDS2MainMenuWidget::OnNameEntryDone()
{
	CloseOverlay();
	RefreshProfile();
	if (const UDS2PlayerProfileSubsystem* Profile = GetProfile())
	{
		SetStatus(FString::Printf(TEXT("Welcome, %s. Your %s is in the garage."), *Profile->GetPlayerName(),
			*([&]() { FDS2VehicleDefinition D; const UDS2CatalogSubsystem* C = GetCatalog(); return (C && C->FindVehicleById(Profile->GetSelectedVehicleId(), D)) ? D.DisplayName.ToString() : FString(TEXT("starter car")); })()));
	}
}

void UDS2MainMenuWidget::NativeDestruct()
{
	UnbindOnline();
	UnbindProfile();
	if (GarageWidget)
	{
		GarageWidget->RemoveFromParent();
		GarageWidget = nullptr;
	}
	if (OverlayWidget)
	{
		OverlayWidget->RemoveFromParent();
		OverlayWidget = nullptr;
	}
	Super::NativeDestruct();
}

FReply UDS2MainMenuWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (DS2Screens::IsBackKey(InKeyEvent.GetKey()) && Switcher_Pages && Switcher_Pages->GetActiveWidgetIndex() != 0)
	{
		ShowHome();
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

void UDS2MainMenuWidget::BindOnline()
{
	UDS2OnlineSubsystem* Online = GetOnline();
	if (!Online || bDelegatesBound) return;
	Online->OnEOSLoginComplete.AddUniqueDynamic(this, &UDS2MainMenuWidget::HandleLogin);
	Online->OnEOSLogoutComplete.AddUniqueDynamic(this, &UDS2MainMenuWidget::HandleLogout);
	Online->OnHostComplete.AddUniqueDynamic(this, &UDS2MainMenuWidget::HandleOp);
	Online->OnJoinComplete.AddUniqueDynamic(this, &UDS2MainMenuWidget::HandleOp);
	Online->OnSessionSearchComplete.AddUniqueDynamic(this, &UDS2MainMenuWidget::HandleSearch);
	Online->OnConnectionStatus.AddUniqueDynamic(this, &UDS2MainMenuWidget::HandleConnection);
	bDelegatesBound = true;
}

void UDS2MainMenuWidget::UnbindOnline()
{
	UDS2OnlineSubsystem* Online = GetOnline();
	if (!Online || !bDelegatesBound) return;
	Online->OnEOSLoginComplete.RemoveDynamic(this, &UDS2MainMenuWidget::HandleLogin);
	Online->OnEOSLogoutComplete.RemoveDynamic(this, &UDS2MainMenuWidget::HandleLogout);
	Online->OnHostComplete.RemoveDynamic(this, &UDS2MainMenuWidget::HandleOp);
	Online->OnJoinComplete.RemoveDynamic(this, &UDS2MainMenuWidget::HandleOp);
	Online->OnSessionSearchComplete.RemoveDynamic(this, &UDS2MainMenuWidget::HandleSearch);
	Online->OnConnectionStatus.RemoveDynamic(this, &UDS2MainMenuWidget::HandleConnection);
	bDelegatesBound = false;
}

void UDS2MainMenuWidget::SetStatus(const FString& Message, bool bIsError)
{
	if (Txt_Status)
	{
		Txt_Status->SetText(FText::FromString(Message));
		Txt_Status->SetColorAndOpacity(FSlateColor(bIsError ? ErrorColor : StatusColor));
		Txt_Status->SetVisibility(Message.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
	}
}

void UDS2MainMenuWidget::RefreshAccount()
{
	const UDS2OnlineSubsystem* Online = GetOnline();
	const bool bAvailable = Online && Online->IsEOSSubsystemAvailable();
	const bool bLoggedIn = Online && Online->IsEOSLoggedIn();

	const bool bSigningIn = bAvailable && !bLoggedIn && Online->IsOnlineOperationPending();

	// Four honest states: EOS being initialised is NOT the same as being signed in.
	FText State, Name;
	FLinearColor Dot = OfflineColor;
	if (!bAvailable)
	{
		State = LOCTEXT("EOSNone", "CONNECTION ERROR");
		Name = LOCTEXT("EOSNoneSub", "Online services (OnlineSubsystemEOS) are not running");
		Dot = ErrorColor;
	}
	else if (bLoggedIn)
	{
		State = Online->IsGuestLogin() ? LOCTEXT("EOSGuest", "SIGNED IN  ·  GUEST (DEVICE ID)") : LOCTEXT("EOSOn", "SIGNED IN  ·  EPIC ACCOUNT");
		Name = FText::FromString(Online->GetPlayerDisplayNickname());
		Dot = OnlineColor;
	}
	else if (bSigningIn)
	{
		State = LOCTEXT("EOSSigningIn", "SIGNING IN...");
		Name = LOCTEXT("EOSSigningInSub", "Complete the Epic Games sign-in in your browser");
		Dot = StatusColor;
	}
	else if (bConnectionError)
	{
		State = LOCTEXT("EOSError", "CONNECTION ERROR");
		Name = LastConnectionError.IsEmpty() ? LOCTEXT("EOSErrorSub", "Epic sign-in failed") : FText::FromString(LastConnectionError);
		Dot = ErrorColor;
	}
	else
	{
		State = LOCTEXT("EOSOff", "OFFLINE");
		Name = LOCTEXT("EOSOffSub", "Sign in with Epic, or play online as a guest");
	}
	SetTextSafe(Txt_AccountState, State);
	SetTextSafe(Txt_AccountName, Name);
	if (Border_AccountDot) Border_AccountDot->SetBrushColor(Dot);

	if (Nav_Account)
	{
		Nav_Account->SetLabel(bLoggedIn ? LOCTEXT("SignOut", "SIGN OUT") : LOCTEXT("SignIn", "LOGIN WITH EPIC"));
		Nav_Account->SetSubLabel(bLoggedIn ? FText::FromString(Online->GetPlayerDisplayNickname()) : LOCTEXT("SignInSub", "Epic Games account"));
		Nav_Account->SetInteractable(bAvailable && !(Online && Online->IsOnlineOperationPending()));
	}
	if (Nav_Multiplayer)
	{
		// Matchmaking needs an authenticated EOS identity (EOS initialised is not enough): when signed out
		// the button starts the Epic login and opens matchmaking once it succeeds.
		Nav_Multiplayer->SetLabel(LOCTEXT("PlayMP", "PLAY MULTIPLAYER"));
		Nav_Multiplayer->SetSubLabel(bLoggedIn ? LOCTEXT("MPSubOn", "Host or join an EOS lobby")
			: bSigningIn ? LOCTEXT("MPSubWait", "Signing in...") : LOCTEXT("MPSubOff", "Sign in with Epic Games (or PLAY AS GUEST)"));
		Nav_Multiplayer->SetInteractable(bAvailable && !bSigningIn);
	}
	if (Nav_FreeDrive)
	{
		Nav_FreeDrive->SetLabel(LOCTEXT("PlaySolo", "PLAY SOLO"));
		Nav_FreeDrive->SetSubLabel(LOCTEXT("PlaySoloSub", "Choose a track, then your car"));
	}
	if (Nav_Garage)
	{
		Nav_Garage->SetLabel(LOCTEXT("GarageLbl", "GARAGE"));
		Nav_Garage->SetSubLabel(LOCTEXT("GarageSub", "Choose your car, buy new ones with Credits"));
	}
	if (Nav_Settings)
	{
		Nav_Settings->SetLabel(LOCTEXT("SettingsLbl", "SETTINGS"));
		Nav_Settings->SetSubLabel(LOCTEXT("SettingsSub", "Graphics, audio and controls"));
	}
	if (Nav_Quit)
	{
		Nav_Quit->SetLabel(LOCTEXT("ExitLbl", "EXIT GAME"));
		Nav_Quit->SetSubLabel(FText::GetEmpty());
	}
	if (Nav_Guest)
	{
		// EOS Connect Device ID: an anonymous EOS user for players without an Epic account (same lobbies + P2P).
		const bool bGuestOk = Online && Online->IsGuestLoginAvailable();
		Nav_Guest->SetLabel(LOCTEXT("Guest", "PLAY AS GUEST"));
		Nav_Guest->SetSubLabel(bLoggedIn ? LOCTEXT("GuestSubIn", "Already signed in")
			: bGuestOk ? LOCTEXT("GuestSub", "Online without an Epic account (device sign-in)") : LOCTEXT("GuestSubNo", "Device sign-in unavailable (EOS not running)"));
		Nav_Guest->SetInteractable(bGuestOk && !bLoggedIn && !bSigningIn);
	}
}

FName UDS2MainMenuWidget::GetFeaturedVehicleId() const
{
	const UDS2OnlineSubsystem* Online = GetOnline();
	if (Online && Online->HasValidSelectedVehicle()) return Online->GetSelectedVehicleId();
	const UDS2CatalogSubsystem* Catalog = GetCatalog();
	return Catalog ? Catalog->GetDefaultVehicleId() : NAME_None;
}

void UDS2MainMenuWidget::RefreshFeatured()
{
	const UDS2CatalogSubsystem* Catalog = GetCatalog();
	FDS2VehicleDefinition Def;
	const FName Id = GetFeaturedVehicleId();
	if (Catalog && Catalog->FindVehicleById(Id, Def))
	{
		SetTextSafe(Txt_FeaturedName, DS2Screens::Upper(Def.DisplayName));
		SetTextSafe(Txt_FeaturedClass, Def.CategoryLabel);
		SetShown(Panel_Featured, true);
		if (ADS2MenuPlayerController* PC = Cast<ADS2MenuPlayerController>(GetOwningPlayer()))
		{
			PC->PreviewVehicleInGarage(Id);
		}
	}
	else
	{
		SetShown(Panel_Featured, false);
	}
}

void UDS2MainMenuWidget::ShowHome()
{
	if (Switcher_Pages) Switcher_Pages->SetActiveWidgetIndex(0);
	SetTextSafe(Txt_PageTitle, LOCTEXT("Home", "HOME"));
	if (Nav_Multiplayer) Nav_Multiplayer->SetSelected(false);
	RefreshAccount();
	PlayIntro();
}

void UDS2MainMenuWidget::ShowOnline()
{
	if (Switcher_Pages) Switcher_Pages->SetActiveWidgetIndex(1);
	SetTextSafe(Txt_PageTitle, LOCTEXT("Online", "MULTIPLAYER"));
	RefreshOnlineHeader();
	PopulateSessions();
	PlayIntro();
}

void UDS2MainMenuWidget::RefreshOnlineHeader()
{
	if (Nav_MaxPlayers)
	{
		Nav_MaxPlayers->SetLabel(FText::Format(LOCTEXT("MaxP", "LOBBY SIZE  ·  {0}"), FText::AsNumber(MaxPlayers)));
	}
	if (Nav_ChangeCar)
	{
		const UDS2CatalogSubsystem* Catalog = GetCatalog();
		FDS2VehicleDefinition Def;
		Nav_ChangeCar->SetSubLabel((Catalog && Catalog->FindVehicleById(GetFeaturedVehicleId(), Def)) ? Def.DisplayName : FText::GetEmpty());
	}
	const UDS2OnlineSubsystem* Online = GetOnline();
	const bool bBusy = Online && Online->IsOnlineOperationPending();
	if (Nav_HostLobby) Nav_HostLobby->SetInteractable(!bBusy);
	if (Nav_FindLobbies) Nav_FindLobbies->SetInteractable(!bBusy);
}

void UDS2MainMenuWidget::PopulateSessions()
{
	if (!List_Sessions) return;
	List_Sessions->ClearChildren();
	for (const FDS2SessionInfo& Info : CachedSessions)
	{
		if (!SessionRowClass) break;
		if (UDS2SessionRowWidget* Row = CreateWidget<UDS2SessionRowWidget>(this, SessionRowClass))
		{
			Row->Setup(Info);
			Row->OnJoinClicked.AddUniqueDynamic(this, &UDS2MainMenuWidget::OnJoinRow);
			List_Sessions->AddChild(Row);
		}
	}
	SetShown(Txt_SessionsEmpty, CachedSessions.IsEmpty());
}

void UDS2MainMenuWidget::OpenGarage(bool bContinueToOnline)
{
	bOpenOnlineAfterGarage = bContinueToOnline;
	if (!GarageWidget && GarageWidgetClass)
	{
		GarageWidget = CreateWidget<UDS2GarageWidget>(GetOwningPlayer(), GarageWidgetClass);
		if (GarageWidget) GarageWidget->OnGarageClosed.AddUniqueDynamic(this, &UDS2MainMenuWidget::OnGarageClosed);
	}
	if (!GarageWidget)
	{
		SetStatus(TEXT("Garage widget class is not set on WBP_DS2_MainMenu."), true);
		return;
	}
	if (ADS2MenuPlayerController* PC = Cast<ADS2MenuPlayerController>(GetOwningPlayer()))
	{
		PC->SetMenuShot(EDS2MenuShot::Garage);
	}
	SetVisibility(ESlateVisibility::Collapsed);
	GarageWidget->AddToViewport(11);
	GarageWidget->PreviewVehicle(GetFeaturedVehicleId());
	GarageWidget->PlayIntro();
	GarageWidget->SetKeyboardFocus();
}

void UDS2MainMenuWidget::OnGarageClosed(bool bConfirmed)
{
	if (GarageWidget) GarageWidget->RemoveFromParent();
	if (ADS2MenuPlayerController* PC = Cast<ADS2MenuPlayerController>(GetOwningPlayer()))
	{
		PC->SetMenuShot(EDS2MenuShot::Home);
	}
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	RefreshFeatured();
	if (bStartSoloAfterGarage)
	{
		bStartSoloAfterGarage = false;
		if (bConfirmed && !PendingSoloTrackId.IsNone())
		{
			if (UDS2OnlineSubsystem* Online = GetOnline())
			{
				SetStatus(TEXT("Loading track..."));
				Online->StartSoloRace(PendingSoloTrackId);
				return;
			}
		}
		// Backed out of the garage: return to the track list with the same track selected.
		OpenTrackSelect();
		return;
	}
	if (bConfirmed)
	{
		SetStatus(TEXT("Car selected. It is locked once you enter a lobby."));
	}
	const bool bToOnline = bConfirmed && bOpenOnlineAfterGarage;
	const bool bBackToMatchmaking = bReturnToMatchmakingAfterGarage;
	bOpenOnlineAfterGarage = false;
	bReturnToMatchmakingAfterGarage = false;
	if ((bToOnline || bBackToMatchmaking) && MatchmakingWidgetClass)
	{
		ShowHome();
		OpenMatchmaking();
		return;
	}
	if (bToOnline) ShowOnline();
	else if (Switcher_Pages && Switcher_Pages->GetActiveWidgetIndex() == 1) ShowOnline();
	else ShowHome();
	SetKeyboardFocus();
}

UUserWidget* UDS2MainMenuWidget::ShowOverlay(TSubclassOf<UUserWidget> Class)
{
	CloseOverlay();
	if (!Class) return nullptr;
	OverlayWidget = CreateWidget<UUserWidget>(GetOwningPlayer(), Class);
	if (!OverlayWidget) return nullptr;
	SetVisibility(ESlateVisibility::Collapsed);
	OverlayWidget->AddToViewport(12);
	OverlayWidget->SetKeyboardFocus();
	return OverlayWidget;
}

void UDS2MainMenuWidget::CloseOverlay()
{
	if (OverlayWidget)
	{
		OverlayWidget->RemoveFromParent();
		OverlayWidget = nullptr;
	}
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	RefreshAccount();
	SetKeyboardFocus();
}

void UDS2MainMenuWidget::OpenSettings()
{
	if (!SettingsWidgetClass)
	{
		SetStatus(TEXT("Settings widget class is not set on WBP_MainMenu."), true);
		return;
	}
	if (UDS2SettingsWidget* W = Cast<UDS2SettingsWidget>(ShowOverlay(SettingsWidgetClass)))
	{
		W->OnClosed.AddUniqueDynamic(this, &UDS2MainMenuWidget::CloseOverlay);
	}
}

void UDS2MainMenuWidget::OpenTrackSelect()
{
	if (UDS2TrackSelectWidget* W = Cast<UDS2TrackSelectWidget>(ShowOverlay(TrackSelectWidgetClass)))
	{
		W->OnClosed.AddUniqueDynamic(this, &UDS2MainMenuWidget::CloseOverlay);
		W->OnTrackConfirmed.AddUniqueDynamic(this, &UDS2MainMenuWidget::OnSoloTrackConfirmed);
	}
}

void UDS2MainMenuWidget::OnSoloTrackConfirmed(FName TrackId)
{
	// Solo flow: Track Selection -> Garage (pick the car) -> race loads on the chosen map.
	PendingSoloTrackId = TrackId;
	if (OverlayWidget)
	{
		OverlayWidget->RemoveFromParent();
		OverlayWidget = nullptr;
	}
	if (GarageWidgetClass)
	{
		bStartSoloAfterGarage = true;
		SetStatus(TEXT("Choose your car for this race."));
		OpenGarage(false);
		return;
	}
	if (UDS2OnlineSubsystem* Online = GetOnline())
	{
		Online->StartSoloRace(TrackId);
	}
}

void UDS2MainMenuWidget::OpenMatchmaking()
{
	if (UDS2MatchmakingWidget* W = Cast<UDS2MatchmakingWidget>(ShowOverlay(MatchmakingWidgetClass)))
	{
		W->OnClosed.AddUniqueDynamic(this, &UDS2MainMenuWidget::CloseOverlay);
		W->OnChangeCarRequested.AddUniqueDynamic(this, &UDS2MainMenuWidget::OnMatchmakingChangeCar);
	}
}

void UDS2MainMenuWidget::OnMatchmakingChangeCar()
{
	CloseOverlay();
	bReturnToMatchmakingAfterGarage = true;
	OpenGarage(false);
}

void UDS2MainMenuWidget::OnGuest()
{
	UDS2OnlineSubsystem* Online = GetOnline();
	if (!Online || !Online->IsGuestLoginAvailable())
	{
		SetStatus(TEXT("Guest sign-in needs EOS, which is not running."), true);
		return;
	}
	bOpenMultiplayerAfterLogin = true;
	bConnectionError = false;
	SetStatus(TEXT("Signing in as a guest on this device..."));
	Online->LoginAsGuest();
	RefreshAccount();
}

void UDS2MainMenuWidget::OnMultiplayer()
{
	UDS2OnlineSubsystem* Online = GetOnline();
	if (!Online || !Online->IsEOSSubsystemAvailable())
	{
		SetStatus(TEXT("Online services are unavailable. Check the EOS configuration."), true);
		return;
	}
	if (!Online->IsEOSLoggedIn())
	{
		// Real Epic account login (OnlineSubsystemEOS account portal); matchmaking opens when it succeeds.
		bOpenMultiplayerAfterLogin = true;
		bConnectionError = false;
		SetStatus(TEXT("Opening the Epic Games sign-in. Matchmaking opens when you are signed in."));
		Online->LoginToEOS();
		RefreshAccount();
		return;
	}
	if (!Online->HasValidSelectedVehicle())
	{
		SetStatus(TEXT("Choose the car you will race online."));
		OpenGarage(true);
		return;
	}
	if (MatchmakingWidgetClass) OpenMatchmaking();
	else ShowOnline();
}

void UDS2MainMenuWidget::OnFreeDrive()
{
	if (TrackSelectWidgetClass)
	{
		OpenTrackSelect();
		return;
	}
	if (UDS2OnlineSubsystem* Online = GetOnline())
	{
		SetStatus(TEXT("Loading track..."));
		Online->StartSoloRace();
	}
}

void UDS2MainMenuWidget::OnGarage() { OpenGarage(false); }
void UDS2MainMenuWidget::OnChangeCar() { OpenGarage(true); }

void UDS2MainMenuWidget::OnAccount()
{
	UDS2OnlineSubsystem* Online = GetOnline();
	if (!Online) return;
	if (Online->IsEOSLoggedIn())
	{
		SetStatus(TEXT("Signing out..."));
		Online->LogoutFromEOS();
	}
	else
	{
		SetStatus(TEXT("Opening the Epic Games sign-in..."));
		Online->LoginToEOS();
	}
	RefreshAccount();
}

void UDS2MainMenuWidget::OnQuit()
{
	UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Quit, false);
}

void UDS2MainMenuWidget::OnHost()
{
	if (UDS2OnlineSubsystem* Online = GetOnline())
	{
		SetStatus(FString::Printf(TEXT("Creating a %d-driver lobby..."), MaxPlayers));
		Online->HostLobbySession(MaxPlayers);
		RefreshOnlineHeader();
	}
}

void UDS2MainMenuWidget::OnFind()
{
	if (UDS2OnlineSubsystem* Online = GetOnline())
	{
		SetStatus(TEXT("Searching for lobbies..."));
		Online->FindSessions(50);
		RefreshOnlineHeader();
	}
}

void UDS2MainMenuWidget::OnCycleMaxPlayers()
{
	MaxPlayers = (MaxPlayers >= 8) ? 2 : MaxPlayers + 2;
	RefreshOnlineHeader();
}

void UDS2MainMenuWidget::OnJoinRow(int32 SearchIndex)
{
	if (UDS2OnlineSubsystem* Online = GetOnline())
	{
		SetStatus(TEXT("Joining lobby..."));
		Online->JoinSessionByIndex(SearchIndex);
	}
}

void UDS2MainMenuWidget::HandleLogin(bool bOk, const FString& PlayerId)
{
	bConnectionError = !bOk;
	LastConnectionError = bOk ? FString() : PlayerId;
	RefreshAccount();
	SetStatus(bOk ? FString::Printf(TEXT("Signed in as %s."), *GetOnline()->GetPlayerDisplayNickname()) : FString::Printf(TEXT("Sign in failed: %s"), *PlayerId), !bOk);
	if (bOk && bOpenMultiplayerAfterLogin)
	{
		bOpenMultiplayerAfterLogin = false;
		OnMultiplayer();
	}
	else if (!bOk)
	{
		bOpenMultiplayerAfterLogin = false;
	}
}

void UDS2MainMenuWidget::HandleLogout(bool bOk, const FString& Error)
{
	RefreshAccount();
	CachedSessions.Reset();
	ShowHome();
	SetStatus(bOk ? TEXT("Signed out.") : Error, !bOk);
}

void UDS2MainMenuWidget::HandleOp(bool bOk, const FString& Message)
{
	RefreshOnlineHeader();
	SetStatus(Message, !bOk);
}

void UDS2MainMenuWidget::HandleSearch(bool bOk, const TArray<FDS2SessionInfo>& Results, const FString& Error)
{
	CachedSessions = Results;
	PopulateSessions();
	RefreshOnlineHeader();
	SetStatus(bOk ? FString::Printf(TEXT("%d lobb%s found."), Results.Num(), Results.Num() == 1 ? TEXT("y") : TEXT("ies")) : Error, !bOk);
}

void UDS2MainMenuWidget::HandleConnection(EDS2ConnectionState State, const FString& Message)
{
	const bool bFailed = State == EDS2ConnectionState::Failed || State == EDS2ConnectionState::Disconnected;
	if (bFailed)
	{
		bConnectionError = true;
		LastConnectionError = Message;
	}
	SetStatus(Message, bFailed);
	RefreshAccount();
}

// =====================================================================================
// UDS2GarageWidget
// =====================================================================================

void UDS2GarageWidget::NativeConstruct()
{
	SetIsFocusable(true);
	Super::NativeConstruct();
	bClosing = false;

	if (Btn_Prev) Btn_Prev->OnClicked.AddUniqueDynamic(this, &UDS2GarageWidget::OnPrev);
	if (Btn_Next) Btn_Next->OnClicked.AddUniqueDynamic(this, &UDS2GarageWidget::OnNext);
	if (Nav_Select) Nav_Select->OnClicked.AddUniqueDynamic(this, &UDS2GarageWidget::Confirm);
	if (Nav_Back) Nav_Back->OnClicked.AddUniqueDynamic(this, &UDS2GarageWidget::Close);

	if (UDS2PlayerProfileSubsystem* Profile = GetProfile())
	{
		Profile->OnCreditsChanged.AddUniqueDynamic(this, &UDS2GarageWidget::HandleCreditsChanged);
	}
	PendingPurchaseId = NAME_None;
	ShowMessage(FText::GetEmpty(), false);

	if (const UDS2CatalogSubsystem* Catalog = GetCatalog())
	{
		// Only cars a player can own (starter + purchasable), in price order. Demo cars are not shown.
		Vehicles = Catalog->GetGarageVehicles();
		const UDS2OnlineSubsystem* Online = GetOnline();
		if (PreviewedId.IsNone()) PreviewVehicle((Online && Online->HasValidSelectedVehicle()) ? Online->GetSelectedVehicleId() : Catalog->GetStarterVehicleId());
	}
	RefreshEconomy();
}

void UDS2GarageWidget::NativeDestruct()
{
	if (UDS2PlayerProfileSubsystem* Profile = GetProfile())
	{
		Profile->OnCreditsChanged.RemoveDynamic(this, &UDS2GarageWidget::HandleCreditsChanged);
	}
	Super::NativeDestruct();
}

bool UDS2GarageWidget::IsOwned(FName Id) const
{
	const UDS2PlayerProfileSubsystem* Profile = GetProfile();
	return Profile && Profile->IsVehicleOwned(Id);
}

void UDS2GarageWidget::HandleCreditsChanged(int32 NewCredits, int32 Delta)
{
	RefreshEconomy();
}

void UDS2GarageWidget::ShowMessage(const FText& Message, bool bIsError)
{
	if (Txt_Message)
	{
		Txt_Message->SetText(Message);
		Txt_Message->SetColorAndOpacity(FSlateColor(bIsError ? ErrorColor : MessageColor));
		Txt_Message->SetVisibility(Message.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
	}
}

void UDS2GarageWidget::RefreshEconomy()
{
	const UDS2PlayerProfileSubsystem* Profile = GetProfile();
	SetTextSafe(Txt_Credits, Profile ? FormatCredits(Profile->GetCredits()) : FText::GetEmpty());

	const int32 Idx = IndexOf(PreviewedId);
	if (!Vehicles.IsValidIndex(Idx))
	{
		return;
	}
	const FDS2VehicleDefinition& Def = Vehicles[Idx];
	const bool bOwned = IsOwned(Def.VehicleId);
	const UDS2OnlineSubsystem* Online = GetOnline();
	const bool bCurrent = bOwned && Online && Online->HasValidSelectedVehicle() && Online->GetSelectedVehicleId() == Def.VehicleId;

	if (Txt_Price)
	{
		Txt_Price->SetText(bOwned ? LOCTEXT("PriceOwned", "OWNED") : FormatCredits(Def.PurchasePrice));
		Txt_Price->SetColorAndOpacity(FSlateColor(bOwned ? OwnedColor : LockedColor));
	}
	if (Txt_OwnState)
	{
		Txt_OwnState->SetText(bCurrent ? LOCTEXT("StateSelected", "SELECTED") : bOwned ? LOCTEXT("StateOwned", "OWNED") : LOCTEXT("StateLocked", "LOCKED"));
		Txt_OwnState->SetColorAndOpacity(FSlateColor(bOwned ? OwnedColor : LockedColor));
	}
	SetShown(Panel_Locked, !bOwned);
	SetShown(Panel_Current, bCurrent, false);

	if (Nav_Select)
	{
		if (bOwned)
		{
			Nav_Select->SetLabel(bCurrent ? LOCTEXT("Keep", "KEEP THIS CAR") : LOCTEXT("Select", "SELECT CAR"));
			Nav_Select->SetSubLabel(FText::GetEmpty());
			Nav_Select->SetInteractable(true);
		}
		else
		{
			const bool bAfford = Profile && Profile->CanAffordVehicle(Def.VehicleId);
			const bool bConfirming = PendingPurchaseId == Def.VehicleId;
			// The nav label font is display-only (no digit glyphs), so numbers live in the sub-label.
			Nav_Select->SetLabel(bConfirming ? LOCTEXT("BuyConfirm", "CONFIRM PURCHASE") : LOCTEXT("Buy", "BUY CAR"));
			Nav_Select->SetSubLabel(!bAfford
				? FText::Format(LOCTEXT("BuyShort", "{0}  ·  need {1} more"), FormatCredits(Def.PurchasePrice), FormatCredits(Def.PurchasePrice - (Profile ? Profile->GetCredits() : 0)))
				: bConfirming ? FText::Format(LOCTEXT("BuyConfirmSub", "{0}  ·  press again to buy"), FormatCredits(Def.PurchasePrice))
				: FormatCredits(Def.PurchasePrice));
			// Stays clickable when unaffordable so the player gets the clear "not enough Credits" message.
			Nav_Select->SetInteractable(true);
		}
	}
}

int32 UDS2GarageWidget::IndexOf(FName Id) const
{
	return Vehicles.IndexOfByPredicate([Id](const FDS2VehicleDefinition& V) { return V.VehicleId == Id; });
}

void UDS2GarageWidget::PreviewVehicle(FName VehicleId)
{
	if (Vehicles.IsEmpty())
	{
		if (const UDS2CatalogSubsystem* Catalog = GetCatalog()) Vehicles = Catalog->GetAllVehicles();
	}
	const int32 Idx = IndexOf(VehicleId);
	if (!Vehicles.IsValidIndex(Idx)) return;

	const FDS2VehicleDefinition& Def = Vehicles[Idx];
	PreviewedId = Def.VehicleId;

	SetTextSafe(Txt_CarName, DS2Screens::Upper(Def.DisplayName));
	SetTextSafe(Txt_CarClass, Def.CategoryLabel);
	SetTextSafe(Txt_CarDesc, Def.Description);
	SetTextSafe(Txt_Index, FString::Printf(TEXT("%02d / %02d"), Idx + 1, Vehicles.Num()));

	// Bars are relative to the best car in the catalog; the numbers next to them are the real values.
	float MaxSpeed = 1.f, MaxAccel = 1.f, MaxSteer = 1.f, MaxTraction = KINDA_SMALL_NUMBER;
	for (const FDS2VehicleDefinition& V : Vehicles)
	{
		MaxSpeed = FMath::Max(MaxSpeed, V.MaxSpeedKMH);
		MaxAccel = FMath::Max(MaxAccel, V.Acceleration);
		MaxSteer = FMath::Max(MaxSteer, V.SteeringPower);
		MaxTraction = FMath::Max(MaxTraction, V.Traction);
	}
	if (Bar_TopSpeed) Bar_TopSpeed->SetPercent(Def.MaxSpeedKMH / MaxSpeed);
	if (Bar_Accel) Bar_Accel->SetPercent(Def.Acceleration / MaxAccel);
	if (Bar_Steering) Bar_Steering->SetPercent(Def.SteeringPower / MaxSteer);
	if (Bar_Traction) Bar_Traction->SetPercent(Def.Traction / MaxTraction);
	SetTextSafe(Txt_TopSpeed, FString::Printf(TEXT("%.0f KM/H"), Def.MaxSpeedKMH));
	SetTextSafe(Txt_Accel, FString::Printf(TEXT("%.0f"), Def.Acceleration));
	SetTextSafe(Txt_Steering, FString::Printf(TEXT("%.0f"), Def.SteeringPower));
	SetTextSafe(Txt_Traction, FString::Printf(TEXT("%.3f"), Def.Traction));
	SetTextSafe(Txt_Gears, FString::Printf(TEXT("%d-SPEED"), Def.Gears));

	TArray<FString> Features;
	if (Def.bHasTurbo) Features.Add(TEXT("TURBO"));
	if (Def.bHasBackfire) Features.Add(TEXT("ANTI-LAG"));
	Features.Add(Def.bGripMode ? TEXT("GRIP SETUP") : TEXT("DRIFT SETUP"));
	SetTextSafe(Txt_Features, FString::Join(Features, TEXT("  ·  ")));

	if (PendingPurchaseId != PreviewedId)
	{
		PendingPurchaseId = NAME_None;
		ShowMessage(FText::GetEmpty(), false);
	}
	RefreshEconomy();
	RebuildStrip();

	if (ADS2MenuPlayerController* PC = Cast<ADS2MenuPlayerController>(GetOwningPlayer()))
	{
		PC->PreviewVehicleInGarage(PreviewedId);
	}
}

void UDS2GarageWidget::RebuildStrip()
{
	if (!Strip_Cars || !CarCardClass) return;
	Strip_Cars->ClearChildren();
	const UDS2OnlineSubsystem* Online = GetOnline();
	const FName CurrentId = (Online && Online->HasValidSelectedVehicle()) ? Online->GetSelectedVehicleId() : NAME_None;
	for (int32 i = 0; i < Vehicles.Num(); ++i)
	{
		if (UDS2CarCardWidget* Card = CreateWidget<UDS2CarCardWidget>(this, CarCardClass))
		{
			Card->Setup(Vehicles[i], i, Vehicles[i].VehicleId == PreviewedId, Vehicles[i].VehicleId == CurrentId, IsOwned(Vehicles[i].VehicleId));
			Card->OnCardClicked.AddUniqueDynamic(this, &UDS2GarageWidget::OnCard);
			Strip_Cars->AddChild(Card);
		}
	}
}

void UDS2GarageWidget::Step(int32 Direction)
{
	if (Vehicles.IsEmpty()) return;
	const int32 Cur = FMath::Max(0, IndexOf(PreviewedId));
	const int32 Next = (Cur + Direction + Vehicles.Num()) % Vehicles.Num();
	PreviewVehicle(Vehicles[Next].VehicleId);
}

void UDS2GarageWidget::Confirm()
{
	if (bClosing) return;
	UDS2OnlineSubsystem* Online = GetOnline();
	UDS2PlayerProfileSubsystem* Profile = GetProfile();
	if (!Online || !Profile) return;

	if (!Profile->IsVehicleOwned(PreviewedId))
	{
		// Locked car: first press arms the purchase, second press buys. All validation happens in C++
		// (UDS2PlayerProfileSubsystem::PurchaseVehicle); this widget never touches Credits.
		if (!Profile->CanAffordVehicle(PreviewedId))
		{
			PendingPurchaseId = NAME_None;
			const int32 Price = Profile->GetVehiclePrice(PreviewedId);
			ShowMessage(Price > 0
				? FText::Format(LOCTEXT("NoCredits", "Not enough Credits: this car costs {0}, you have {1}. Win single-player races to earn more."),
					FormatCredits(Price), FormatCredits(Profile->GetCredits()))
				: UDS2PlayerProfileSubsystem::DescribePurchaseResult(EDS2PurchaseResult::NotPurchasable), true);
			RefreshEconomy();
			return;
		}
		if (PendingPurchaseId != PreviewedId)
		{
			PendingPurchaseId = PreviewedId;
			ShowMessage(FText::Format(LOCTEXT("ConfirmBuy", "Buy this car for {0}? Press again to confirm."), FormatCredits(Profile->GetVehiclePrice(PreviewedId))), false);
			RefreshEconomy();
			return;
		}
		PendingPurchaseId = NAME_None;
		const EDS2PurchaseResult Result = Profile->PurchaseVehicle(PreviewedId);
		ShowMessage(UDS2PlayerProfileSubsystem::DescribePurchaseResult(Result), Result != EDS2PurchaseResult::Success);
		if (Result == EDS2PurchaseResult::Success)
		{
			Online->SetSelectedVehicleId(PreviewedId); // a freshly bought car becomes the current car
		}
		RefreshEconomy();
		RebuildStrip();
		return; // stay in the garage so the player sees the car unlocked; SELECT / back closes it
	}

	if (!Online->SetSelectedVehicleId(PreviewedId)) return;
	bClosing = true;
	OnGarageClosed.Broadcast(true);
	bClosing = false;
}

void UDS2GarageWidget::Close()
{
	if (bClosing) return;
	bClosing = true;
	OnGarageClosed.Broadcast(false);
	bClosing = false;
}

FReply UDS2GarageWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	if (Key == EKeys::Left || Key == EKeys::A || Key == EKeys::Gamepad_DPad_Left || Key == EKeys::Gamepad_LeftShoulder) { Step(-1); return FReply::Handled(); }
	if (Key == EKeys::Right || Key == EKeys::D || Key == EKeys::Gamepad_DPad_Right || Key == EKeys::Gamepad_RightShoulder) { Step(1); return FReply::Handled(); }
	if (DS2Screens::IsAcceptKey(Key)) { Confirm(); return FReply::Handled(); }
	if (DS2Screens::IsBackKey(Key)) { Close(); return FReply::Handled(); }
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

void UDS2GarageWidget::OnPrev() { Step(-1); }
void UDS2GarageWidget::OnNext() { Step(1); }
void UDS2GarageWidget::OnCard(FName Id) { PreviewVehicle(Id); }

// =====================================================================================
// UDS2PlayerNameWidget
// =====================================================================================

void UDS2PlayerNameWidget::NativeConstruct()
{
	SetIsFocusable(true);
	Super::NativeConstruct();
	if (Input_Name)
	{
		Input_Name->OnTextCommitted.AddUniqueDynamic(this, &UDS2PlayerNameWidget::HandleCommitted);
		Input_Name->OnTextChanged.AddUniqueDynamic(this, &UDS2PlayerNameWidget::HandleChanged);
		if (const UDS2PlayerProfileSubsystem* Profile = GetProfile())
		{
			Input_Name->SetText(FText::FromString(Profile->GetPlayerName()));
		}
		Input_Name->SetKeyboardFocus();
	}
	if (Nav_Confirm) Nav_Confirm->OnClicked.AddUniqueDynamic(this, &UDS2PlayerNameWidget::Submit);
	SetTextSafe(Txt_Title, LOCTEXT("NameTitle", "CHOOSE YOUR DRIVER NAME"));
	if (Txt_Hint)
	{
		Txt_Hint->SetText(FText::Format(LOCTEXT("NameHint", "{0}-{1} characters. Shown to other drivers online. Saved on this device."),
			UDS2PlayerProfileSubsystem::MinNameLength, UDS2PlayerProfileSubsystem::MaxNameLength));
		Txt_Hint->SetColorAndOpacity(FSlateColor(HintColor));
	}
	SetShown(Txt_Error, false);
}

FReply UDS2PlayerNameWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (DS2Screens::IsAcceptKey(InKeyEvent.GetKey()))
	{
		Submit();
		return FReply::Handled();
	}
	// No back/escape: a driver name is required once.
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

FReply UDS2PlayerNameWidget::NativeOnFocusReceived(const FGeometry& InGeometry, const FFocusEvent& InFocusEvent)
{
	if (Input_Name)
	{
		return FReply::Handled().SetUserFocus(Input_Name->TakeWidget(), EFocusCause::SetDirectly);
	}
	return Super::NativeOnFocusReceived(InGeometry, InFocusEvent);
}

void UDS2PlayerNameWidget::HandleCommitted(const FText& Text, ETextCommit::Type CommitMethod)
{
	if (CommitMethod == ETextCommit::OnEnter)
	{
		Submit();
	}
}

void UDS2PlayerNameWidget::HandleChanged(const FText& Text)
{
	SetShown(Txt_Error, false);
}

void UDS2PlayerNameWidget::Submit()
{
	UDS2PlayerProfileSubsystem* Profile = GetProfile();
	const FString Entered = Input_Name ? Input_Name->GetText().ToString() : FString();
	const EDS2NameResult Result = Profile ? Profile->SetPlayerName(Entered) : EDS2NameResult::ProfileNotReady;
	if (Result != EDS2NameResult::Success)
	{
		if (Txt_Error)
		{
			Txt_Error->SetText(UDS2PlayerProfileSubsystem::DescribeNameResult(Result));
			Txt_Error->SetColorAndOpacity(FSlateColor(ErrorColor));
		}
		SetShown(Txt_Error, true);
		if (Input_Name) Input_Name->SetKeyboardFocus();
		return;
	}
	OnNameSaved.Broadcast();
}

// =====================================================================================
// UDS2LobbyScreenWidget
// =====================================================================================

void UDS2LobbyScreenWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (Nav_Ready) Nav_Ready->OnClicked.AddUniqueDynamic(this, &UDS2LobbyScreenWidget::OnReady);
	if (Nav_Start) Nav_Start->OnClicked.AddUniqueDynamic(this, &UDS2LobbyScreenWidget::OnStart);
	if (Nav_Leave) Nav_Leave->OnClicked.AddUniqueDynamic(this, &UDS2LobbyScreenWidget::OnLeave);

	ShowFeedback(FString());
	TryBind();
	RefreshLobby();
	if (UWorld* World = GetWorld())
	{
		// Replication can arrive in any order (PlayerStates before the GameState etc.); poll lightly as a safety net.
		World->GetTimerManager().SetTimer(RefreshTimer, this, &UDS2LobbyScreenWidget::RefreshLobby, 0.5f, true);
	}
}

void UDS2LobbyScreenWidget::NativeDestruct()
{
	if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(RefreshTimer);
	if (ADS2LobbyGameState* GS = BoundGS.Get()) GS->OnLobbyStateChanged.RemoveDynamic(this, &UDS2LobbyScreenWidget::HandleLobbyChanged);
	Super::NativeDestruct();
}

void UDS2LobbyScreenWidget::TryBind()
{
	if (BoundGS.IsValid()) return;
	if (ADS2LobbyGameState* GS = GetWorld() ? GetWorld()->GetGameState<ADS2LobbyGameState>() : nullptr)
	{
		GS->OnLobbyStateChanged.AddUniqueDynamic(this, &UDS2LobbyScreenWidget::HandleLobbyChanged);
		BoundGS = GS;
	}
}

void UDS2LobbyScreenWidget::HandleLobbyChanged() { RefreshLobby(); }

void UDS2LobbyScreenWidget::ShowFeedback(const FString& Message, bool bIsError)
{
	if (Txt_Feedback)
	{
		Txt_Feedback->SetText(FText::FromString(Message));
		Txt_Feedback->SetColorAndOpacity(FSlateColor(bIsError ? ErrorColor : WaitColor));
		Txt_Feedback->SetVisibility(Message.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
	}
}

void UDS2LobbyScreenWidget::RefreshLobby()
{
	TryBind();
	const ADS2LobbyGameState* GS = BoundGS.Get();
	const UDS2CatalogSubsystem* Catalog = GetCatalog();
	const APlayerController* PC = GetOwningPlayer();
	const ADS2PlayerState* LocalPS = PC ? PC->GetPlayerState<ADS2PlayerState>() : nullptr;
	if (!GS || !Catalog) return;

	const bool bLocalHost = LocalPS && LocalPS->IsHost();
	const bool bStarting = GS->GetLobbyPhase() == EDS2LobbyPhase::StartingRace || GS->GetLobbyPhase() == EDS2LobbyPhase::InRace;
	const TArray<ADS2PlayerState*> Players = GS->GetSortedLobbyPlayers();

	// Header
	FString HostName;
	for (const ADS2PlayerState* PS : Players) { if (PS && PS->IsHost()) { HostName = PS->GetEffectiveDisplayName(); break; } }
	SetTextSafe(Txt_LobbyTitle, HostName.IsEmpty() ? FString(TEXT("MULTIPLAYER LOBBY")) : FString::Printf(TEXT("%s'S LOBBY"), *HostName.ToUpper()));
	SetTextSafe(Txt_Capacity, FString::Printf(TEXT("%d / %d DRIVERS"), GS->GetCurrentPlayerCount(), GS->GetMaxLobbyPlayers()));
	if (Txt_Phase)
	{
		Txt_Phase->SetText(FText::FromString(GS->GetLobbyStatusMessage().ToUpper()));
		Txt_Phase->SetColorAndOpacity(FSlateColor(GS->CanStartRace() ? GoColor : WaitColor));
	}

	// Selected track
	FDS2TrackDefinition Track;
	const bool bHasTrack = Catalog->FindTrackById(GS->GetSelectedTrackId(), Track);
	SetTextSafe(Txt_TrackName, bHasTrack ? DS2Screens::Upper(Track.DisplayName) : FString(TEXT("NO TRACK SELECTED")));
	SetTextSafe(Txt_TrackDesc, bHasTrack ? Track.Description : FText::GetEmpty());
	SetTextSafe(Txt_TrackMeta, bHasTrack ? FString::Printf(TEXT("%d LAPS  ·  UP TO %d DRIVERS"), Track.DefaultLaps, Track.MaxRecommendedPlayers) : FString());
	SetTextSafe(Txt_TrackRole, bLocalHost ? FString(TEXT("YOU ARE THE HOST  ·  CHOOSE THE TRACK")) : FString(TEXT("THE HOST CHOOSES THE TRACK")));

	if (LocalPS)
	{
		FDS2VehicleDefinition MyCar;
		SetTextSafe(Txt_LocalCar, Catalog->FindVehicleById(LocalPS->GetSelectedVehicleId(), MyCar)
			? FString::Printf(TEXT("YOUR CAR  ·  %s  (LOCKED)"), *DS2Screens::Upper(MyCar.DisplayName))
			: FString(TEXT("YOUR CAR  ·  VALIDATING...")));
	}

	// Lists are rebuilt only when their data changes, so hover states don't flicker every poll.
	FString Signature = GS->GetSelectedTrackId().ToString() + (bLocalHost ? TEXT("|H") : TEXT("|C")) + (bStarting ? TEXT("|S") : TEXT(""));
	for (const ADS2PlayerState* PS : Players)
	{
		if (PS) Signature += FString::Printf(TEXT("|%d:%s:%s:%d:%d:%d"), PS->GetPlayerId(), *PS->GetEffectiveDisplayName(), *PS->GetSelectedVehicleId().ToString(), PS->IsReady(), PS->IsHost(), PS->GetLobbySlotIndex());
	}
	if (Signature != LastSignature)
	{
		LastSignature = Signature;
		if (List_Players && PlayerRowClass)
		{
			List_Players->ClearChildren();
			for (int32 i = 0; i < Players.Num(); ++i)
			{
				const ADS2PlayerState* PS = Players[i];
				if (!PS) continue;
				FDS2VehicleDefinition Car;
				const FText CarName = Catalog->FindVehicleById(PS->GetSelectedVehicleId(), Car) ? Car.DisplayName : LOCTEXT("Validating", "Validating...");
				if (UDS2LobbyPlayerRowWidget* Row = CreateWidget<UDS2LobbyPlayerRowWidget>(this, PlayerRowClass))
				{
					Row->Setup(PS, CarName, PS->GetLobbySlotIndex() >= 0 ? PS->GetLobbySlotIndex() : i, PS == LocalPS);
					List_Players->AddChild(Row);
				}
			}
		}
		if (List_Tracks && TrackCardClass)
		{
			// Cards are created once and then updated in place. Rebuilding them on the 0.5 s refresh
			// destroyed the button between mouse-down and mouse-up, so the host could never click a track.
			const TArray<FDS2TrackDefinition>& AllTracks = Catalog->GetAllTracks();
			bool bSameCards = TrackCards.Num() == AllTracks.Num();
			for (int32 t = 0; bSameCards && t < AllTracks.Num(); ++t)
			{
				bSameCards = TrackCards[t] && TrackCards[t]->GetTrackId() == AllTracks[t].TrackId;
			}
			if (!bSameCards)
			{
				List_Tracks->ClearChildren();
				TrackCards.Reset();
				for (const FDS2TrackDefinition& T : AllTracks)
				{
					if (UDS2TrackCardWidget* Card = CreateWidget<UDS2TrackCardWidget>(this, TrackCardClass))
					{
						Card->OnTrackClicked.AddUniqueDynamic(this, &UDS2LobbyScreenWidget::OnTrack);
						List_Tracks->AddChild(Card);
						TrackCards.Add(Card);
					}
				}
			}
			for (int32 t = 0; t < TrackCards.Num() && t < AllTracks.Num(); ++t)
			{
				if (TrackCards[t])
				{
					TrackCards[t]->Setup(AllTracks[t], AllTracks[t].TrackId == GS->GetSelectedTrackId(), bLocalHost && !bStarting);
				}
			}
		}
	}

	// Actions
	if (Nav_Ready)
	{
		const bool bReady = LocalPS && LocalPS->IsReady();
		Nav_Ready->SetLabel(bReady ? LOCTEXT("Unready", "CANCEL READY") : LOCTEXT("ReadyUp", "READY UP"));
		Nav_Ready->SetSelected(bReady);
		Nav_Ready->SetInteractable(!bStarting);
	}
	if (Nav_Start)
	{
		SetShown(Nav_Start, bLocalHost);
		Nav_Start->SetInteractable(bLocalHost && GS->CanStartRace() && !bStarting);
		Nav_Start->SetSubLabel(GS->CanStartRace() ? LOCTEXT("StartOk", "All drivers ready") : LOCTEXT("StartWait", "Waiting for every driver to ready up"));
	}
	if (Nav_Leave)
	{
		Nav_Leave->SetSubLabel(bLocalHost ? LOCTEXT("LeaveHost", "Closes the lobby for everyone") : FText::GetEmpty());
	}
}

void UDS2LobbyScreenWidget::OnReady()
{
	if (ADS2LobbyPlayerController* PC = Cast<ADS2LobbyPlayerController>(GetOwningPlayer())) PC->ToggleReady();
}

void UDS2LobbyScreenWidget::OnStart()
{
	if (ADS2LobbyPlayerController* PC = Cast<ADS2LobbyPlayerController>(GetOwningPlayer()))
	{
		ShowFeedback(TEXT("Starting race..."));
		PC->StartRace();
	}
}

void UDS2LobbyScreenWidget::OnLeave()
{
	if (ADS2LobbyPlayerController* PC = Cast<ADS2LobbyPlayerController>(GetOwningPlayer()))
	{
		ShowFeedback(TEXT("Leaving lobby..."));
		PC->LeaveLobby();
	}
}

void UDS2LobbyScreenWidget::OnTrack(FName TrackId)
{
	if (ADS2LobbyPlayerController* PC = Cast<ADS2LobbyPlayerController>(GetOwningPlayer())) PC->SelectTrack(TrackId);
}

#undef LOCTEXT_NAMESPACE
