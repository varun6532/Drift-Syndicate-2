#include "DS2FrontEndWidgets.h"

#include "Components/Button.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/CheckBox.h"
#include "Components/Image.h"
#include "Components/PanelWidget.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "DS2CatalogSubsystem.h"
#include "DS2OnlineSubsystem.h"
#include "DS2PlayerProfileSubsystem.h"
#include "DS2RaceWidgets.h"
#include "DS2TimedEventTypes.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/GameUserSettings.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "MoviePlayer.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundMix.h"
#include "UObject/UObjectGlobals.h"

#define LOCTEXT_NAMESPACE "DS2FrontEnd"

namespace DS2FrontEnd
{
	static bool IsBackKey(const FKey& Key)
	{
		return Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right || Key == EKeys::Android_Back;
	}
	static bool IsAcceptKey(const FKey& Key)
	{
		return Key == EKeys::Enter || Key == EKeys::Gamepad_FaceButton_Bottom;
	}
	static bool IsLeftKey(const FKey& Key)
	{
		return Key == EKeys::Left || Key == EKeys::A || Key == EKeys::Gamepad_DPad_Left || Key == EKeys::Gamepad_LeftShoulder;
	}
	static bool IsRightKey(const FKey& Key)
	{
		return Key == EKeys::Right || Key == EKeys::D || Key == EKeys::Gamepad_DPad_Right || Key == EKeys::Gamepad_RightShoulder;
	}
	static FText Percent(float V)
	{
		return FText::AsNumber(FMath::RoundToInt(FMath::Clamp(V, 0.0f, 1.0f) * 100.0f));
	}
	static bool IsTouchPlatform()
	{
#if PLATFORM_ANDROID || PLATFORM_IOS
		return true;
#else
		return false;
#endif
	}
}

// =====================================================================================
// UDS2SettingsSubsystem
// =====================================================================================

void UDS2SettingsSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	LoadConfig();
	PostLoadMapHandle = FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &UDS2SettingsSubsystem::HandlePostLoadMap);
}

void UDS2SettingsSubsystem::Deinitialize()
{
	FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(PostLoadMapHandle);
	Super::Deinitialize();
}

void UDS2SettingsSubsystem::HandlePostLoadMap(UWorld* World)
{
	// Sound mix modifiers belong to the audio device and survive travel, but re-applying after
	// a load is cheap and covers the very first map (the device may not exist at Initialize).
	ApplyAudio();
}

void UDS2SettingsSubsystem::SetMasterVolume(float Value) { MasterVolume = FMath::Clamp(Value, 0.0f, 1.0f); ApplyAudio(); }
void UDS2SettingsSubsystem::SetMusicVolume(float Value) { MusicVolume = FMath::Clamp(Value, 0.0f, 1.0f); ApplyAudio(); }
void UDS2SettingsSubsystem::SetSfxVolume(float Value) { SfxVolume = FMath::Clamp(Value, 0.0f, 1.0f); ApplyAudio(); }

void UDS2SettingsSubsystem::ApplyAudio()
{
	UGameInstance* GI = GetGameInstance();
	UWorld* World = GI ? GI->GetWorld() : nullptr;
	if (!World || World->bIsTearingDown)
	{
		return;
	}

	auto ApplyPair = [World](const FSoftObjectPath& MixPath, const FSoftObjectPath& ClassPath, float Volume)
	{
		USoundMix* Mix = Cast<USoundMix>(MixPath.TryLoad());
		USoundClass* Class = Cast<USoundClass>(ClassPath.TryLoad());
		if (!Mix || !Class)
		{
			return;
		}
		UGameplayStatics::SetSoundMixClassOverride(World, Mix, Class, Volume, 1.0f, 0.0f, true);
		UGameplayStatics::PushSoundMixModifier(World, Mix);
	};
	ApplyPair(MasterSoundMix, MasterSoundClass, MasterVolume);
	ApplyPair(MusicSoundMix, MusicSoundClass, MusicVolume);
	ApplyPair(SfxSoundMix, SfxSoundClass, SfxVolume);
}

int32 UDS2SettingsSubsystem::GetSpeedEffectsLevel() const
{
	if (SpeedEffectsLevel >= 0) return FMath::Clamp(SpeedEffectsLevel, 0, 2);
	return (PLATFORM_ANDROID || PLATFORM_IOS) ? 1 : 2;
}

void UDS2SettingsSubsystem::SetSpeedEffectsLevel(int32 Level)
{
	SpeedEffectsLevel = FMath::Clamp(Level, 0, 2);
	SaveConfig();
}

void UDS2SettingsSubsystem::SaveAudio()
{
	SaveConfig();
}

// =====================================================================================
// UDS2SettingsWidget
// =====================================================================================

void UDS2SettingsWidget::NativeConstruct()
{
	SetIsFocusable(true);
	Super::NativeConstruct();

	if (Slider_Master) Slider_Master->OnValueChanged.AddUniqueDynamic(this, &UDS2SettingsWidget::OnMasterChanged);
	if (Slider_Music) Slider_Music->OnValueChanged.AddUniqueDynamic(this, &UDS2SettingsWidget::OnMusicChanged);
	if (Slider_Sfx) Slider_Sfx->OnValueChanged.AddUniqueDynamic(this, &UDS2SettingsWidget::OnSfxChanged);
	if (Btn_QualityPrev) Btn_QualityPrev->OnClicked.AddUniqueDynamic(this, &UDS2SettingsWidget::OnQualityPrev);
	if (Btn_QualityNext) Btn_QualityNext->OnClicked.AddUniqueDynamic(this, &UDS2SettingsWidget::OnQualityNext);
	if (Btn_ResolutionPrev) Btn_ResolutionPrev->OnClicked.AddUniqueDynamic(this, &UDS2SettingsWidget::OnResolutionPrev);
	if (Btn_ResolutionNext) Btn_ResolutionNext->OnClicked.AddUniqueDynamic(this, &UDS2SettingsWidget::OnResolutionNext);
	if (Btn_WindowPrev) Btn_WindowPrev->OnClicked.AddUniqueDynamic(this, &UDS2SettingsWidget::OnWindowPrev);
	if (Btn_WindowNext) Btn_WindowNext->OnClicked.AddUniqueDynamic(this, &UDS2SettingsWidget::OnWindowNext);
	if (Btn_SpeedFXPrev) Btn_SpeedFXPrev->OnClicked.AddUniqueDynamic(this, &UDS2SettingsWidget::OnSpeedFXPrev);
	if (Btn_SpeedFXNext) Btn_SpeedFXNext->OnClicked.AddUniqueDynamic(this, &UDS2SettingsWidget::OnSpeedFXNext);
	if (Nav_Apply) Nav_Apply->OnClicked.AddUniqueDynamic(this, &UDS2SettingsWidget::ApplyAndSave);
	if (Nav_Back) Nav_Back->OnClicked.AddUniqueDynamic(this, &UDS2SettingsWidget::Close);

	// Window mode and resolution have no meaning on phones; hide that block there.
	SetShown(Panel_DesktopVideo, !DS2FrontEnd::IsTouchPlatform());

	if (Txt_Controls)
	{
		// DriftMaster's own bindings (Content/DriftMaster/Blueprints/Input/BP_InputMapping + the car's key events).
		Txt_Controls->SetText(DS2FrontEnd::IsTouchPlatform()
			? LOCTEXT("TouchControls", "Steer: left pad  ·  Throttle / Brake / Handbrake: right buttons  ·  Pause: Back")
			: LOCTEXT("PadControls", "Throttle: W / Up / RT    Brake-Reverse: S / Down / LT    Steer: A D / Left Stick    Handbrake: Space / A (pad)    Pause: Esc / Start"));
	}

	RefreshFromSettings();
	SetTextSafe(Txt_Status, FText::GetEmpty());
	SetKeyboardFocus();
}

void UDS2SettingsWidget::RefreshFromSettings()
{
	if (UDS2SettingsSubsystem* S = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2SettingsSubsystem>() : nullptr)
	{
		if (Slider_Master) Slider_Master->SetValue(S->GetMasterVolume());
		if (Slider_Music) Slider_Music->SetValue(S->GetMusicVolume());
		if (Slider_Sfx) Slider_Sfx->SetValue(S->GetSfxVolume());
		SetTextSafe(Txt_MasterValue, DS2FrontEnd::Percent(S->GetMasterVolume()));
		SetTextSafe(Txt_MusicValue, DS2FrontEnd::Percent(S->GetMusicVolume()));
		SetTextSafe(Txt_SfxValue, DS2FrontEnd::Percent(S->GetSfxVolume()));
	}

	Resolutions.Reset();
	UKismetSystemLibrary::GetSupportedFullscreenResolutions(Resolutions);
	if (UGameUserSettings* GUS = GEngine ? GEngine->GetGameUserSettings() : nullptr)
	{
		PendingQuality = GUS->GetOverallScalabilityLevel();
		if (PendingQuality < 0) PendingQuality = 3; // "custom" mix -> show Epic as the starting point
		PendingWindowMode = static_cast<int32>(GUS->GetFullscreenMode());
		const FIntPoint Current = GUS->GetScreenResolution();
		PendingResolution = Resolutions.IndexOfByKey(Current);
		if (PendingResolution == INDEX_NONE)
		{
			Resolutions.Add(Current);
			PendingResolution = Resolutions.Num() - 1;
		}
		if (Check_VSync) Check_VSync->SetIsChecked(GUS->IsVSyncEnabled());
	}
	RefreshVideoLabels();
}

FText UDS2SettingsWidget::QualityName(int32 Level)
{
	switch (Level)
	{
	case 0: return LOCTEXT("QLow", "LOW");
	case 1: return LOCTEXT("QMed", "MEDIUM");
	case 2: return LOCTEXT("QHigh", "HIGH");
	case 3: return LOCTEXT("QEpic", "EPIC");
	default: return LOCTEXT("QCine", "CINEMATIC");
	}
}

FText UDS2SettingsWidget::WindowModeName(int32 Mode)
{
	switch (Mode)
	{
	case EWindowMode::Fullscreen: return LOCTEXT("WFull", "FULLSCREEN");
	case EWindowMode::WindowedFullscreen: return LOCTEXT("WBorderless", "BORDERLESS");
	default: return LOCTEXT("WWin", "WINDOWED");
	}
}

void UDS2SettingsWidget::RefreshVideoLabels()
{
	SetTextSafe(Txt_Quality, QualityName(PendingQuality));
	SetTextSafe(Txt_Window, WindowModeName(PendingWindowMode));
	if (const UDS2SettingsSubsystem* S = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2SettingsSubsystem>() : nullptr)
	{
		static const TCHAR* Names[] = { TEXT("OFF"), TEXT("LOW"), TEXT("HIGH") };
		SetTextSafe(Txt_SpeedFX, FText::FromString(Names[S->GetSpeedEffectsLevel()]));
	}
	if (Resolutions.IsValidIndex(PendingResolution))
	{
		const FIntPoint R = Resolutions[PendingResolution];
		SetTextSafe(Txt_Resolution, FText::FromString(FString::Printf(TEXT("%d × %d"), R.X, R.Y)));
	}
}

// Speed effects apply live (the race controller reads the level every frame) and save immediately.
void UDS2SettingsWidget::OnSpeedFXPrev()
{
	if (UDS2SettingsSubsystem* S = GetGameInstance()->GetSubsystem<UDS2SettingsSubsystem>()) S->SetSpeedEffectsLevel((S->GetSpeedEffectsLevel() + 2) % 3);
	RefreshVideoLabels();
}

void UDS2SettingsWidget::OnSpeedFXNext()
{
	if (UDS2SettingsSubsystem* S = GetGameInstance()->GetSubsystem<UDS2SettingsSubsystem>()) S->SetSpeedEffectsLevel((S->GetSpeedEffectsLevel() + 1) % 3);
	RefreshVideoLabels();
}

void UDS2SettingsWidget::OnMasterChanged(float V)
{
	if (UDS2SettingsSubsystem* S = GetGameInstance()->GetSubsystem<UDS2SettingsSubsystem>()) S->SetMasterVolume(V);
	SetTextSafe(Txt_MasterValue, DS2FrontEnd::Percent(V));
}
void UDS2SettingsWidget::OnMusicChanged(float V)
{
	if (UDS2SettingsSubsystem* S = GetGameInstance()->GetSubsystem<UDS2SettingsSubsystem>()) S->SetMusicVolume(V);
	SetTextSafe(Txt_MusicValue, DS2FrontEnd::Percent(V));
}
void UDS2SettingsWidget::OnSfxChanged(float V)
{
	if (UDS2SettingsSubsystem* S = GetGameInstance()->GetSubsystem<UDS2SettingsSubsystem>()) S->SetSfxVolume(V);
	SetTextSafe(Txt_SfxValue, DS2FrontEnd::Percent(V));
}

void UDS2SettingsWidget::OnQualityPrev() { PendingQuality = (PendingQuality + 4) % 5; RefreshVideoLabels(); }
void UDS2SettingsWidget::OnQualityNext() { PendingQuality = (PendingQuality + 1) % 5; RefreshVideoLabels(); }
void UDS2SettingsWidget::OnResolutionPrev()
{
	if (Resolutions.Num() > 0) PendingResolution = (PendingResolution - 1 + Resolutions.Num()) % Resolutions.Num();
	RefreshVideoLabels();
}
void UDS2SettingsWidget::OnResolutionNext()
{
	if (Resolutions.Num() > 0) PendingResolution = (PendingResolution + 1) % Resolutions.Num();
	RefreshVideoLabels();
}
void UDS2SettingsWidget::OnWindowPrev() { PendingWindowMode = (PendingWindowMode + 2) % 3; RefreshVideoLabels(); }
void UDS2SettingsWidget::OnWindowNext() { PendingWindowMode = (PendingWindowMode + 1) % 3; RefreshVideoLabels(); }

void UDS2SettingsWidget::ApplyAndSave()
{
	if (UGameUserSettings* GUS = GEngine ? GEngine->GetGameUserSettings() : nullptr)
	{
		GUS->SetOverallScalabilityLevel(PendingQuality);
		if (!DS2FrontEnd::IsTouchPlatform())
		{
			GUS->SetFullscreenMode(static_cast<EWindowMode::Type>(PendingWindowMode));
			if (Resolutions.IsValidIndex(PendingResolution))
			{
				GUS->SetScreenResolution(Resolutions[PendingResolution]);
			}
		}
		if (Check_VSync) GUS->SetVSyncEnabled(Check_VSync->IsChecked());
		GUS->ApplySettings(false);
		GUS->SaveSettings();
	}
	if (UDS2SettingsSubsystem* S = GetGameInstance()->GetSubsystem<UDS2SettingsSubsystem>())
	{
		S->SaveAudio();
	}
	SetTextSafe(Txt_Status, LOCTEXT("Saved", "Settings applied and saved."));
}

void UDS2SettingsWidget::Close()
{
	// Volumes apply live; persist them even if the player backs out without pressing Apply.
	if (UDS2SettingsSubsystem* S = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2SettingsSubsystem>() : nullptr)
	{
		S->SaveAudio();
	}
	OnClosed.Broadcast();
}

FReply UDS2SettingsWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (DS2FrontEnd::IsBackKey(InKeyEvent.GetKey()))
	{
		Close();
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

// =====================================================================================
// UDS2TrackSelectWidget
// =====================================================================================

void UDS2TrackSelectWidget::NativeConstruct()
{
	SetIsFocusable(true);
	Super::NativeConstruct();

	if (Nav_Confirm) Nav_Confirm->OnClicked.AddUniqueDynamic(this, &UDS2TrackSelectWidget::Confirm);
	if (Nav_Back) Nav_Back->OnClicked.AddUniqueDynamic(this, &UDS2TrackSelectWidget::Close);
	if (Nav_Mode) Nav_Mode->OnClicked.AddUniqueDynamic(this, &UDS2TrackSelectWidget::OnModeClicked);
	if (Nav_Difficulty) Nav_Difficulty->OnClicked.AddUniqueDynamic(this, &UDS2TrackSelectWidget::OnDifficultyClicked);
	if (const UDS2OnlineSubsystem* Online = GetOnline())
	{
		// Reopening Track Selection keeps the last event the player chose.
		bTimedSelected = Online->IsSoloTimedEvent();
		SelectedDifficulty = Online->GetSoloDifficulty();
	}

	Tracks.Reset();
	if (const UDS2CatalogSubsystem* Catalog = GetCatalog())
	{
		for (const FDS2TrackDefinition& T : Catalog->GetAllTracks())
		{
			if (Catalog->DoesTrackMapExist(T.TrackId))
			{
				Tracks.Add(T); // never offer a track whose map is not in the project
			}
		}
		if (SelectedTrackId.IsNone() || !Tracks.ContainsByPredicate([this](const FDS2TrackDefinition& T) { return T.TrackId == SelectedTrackId; }))
		{
			SelectedTrackId = Tracks.Num() > 0 ? Tracks[0].TrackId : NAME_None;
		}
	}

	if (Txt_Car)
	{
		const UDS2OnlineSubsystem* Online = GetOnline();
		const UDS2CatalogSubsystem* Catalog = GetCatalog();
		FDS2VehicleDefinition Def;
		const FName CarId = (Online && Online->HasValidSelectedVehicle()) ? Online->GetSelectedVehicleId() : (Catalog ? Catalog->GetDefaultVehicleId() : NAME_None);
		Txt_Car->SetText((Catalog && Catalog->FindVehicleById(CarId, Def)) ? FText::FromString(Def.DisplayName.ToString().ToUpper()) : FText::GetEmpty());
	}

	SelectTrack(SelectedTrackId);
	SetKeyboardFocus();
}

void UDS2TrackSelectWidget::RebuildList()
{
	if (!List_Tracks || !TrackCardClass) return;
	List_Tracks->ClearChildren();
	for (const FDS2TrackDefinition& T : Tracks)
	{
		if (UDS2TrackCardWidget* Card = CreateWidget<UDS2TrackCardWidget>(this, TrackCardClass))
		{
			Card->Setup(T, T.TrackId == SelectedTrackId, true);
			Card->OnTrackClicked.AddUniqueDynamic(this, &UDS2TrackSelectWidget::OnCard);
			List_Tracks->AddChild(Card);
		}
	}
}

void UDS2TrackSelectWidget::SelectTrack(FName TrackId)
{
	const int32 Index = Tracks.IndexOfByPredicate([TrackId](const FDS2TrackDefinition& T) { return T.TrackId == TrackId; });
	if (Index == INDEX_NONE)
	{
		SetTextSafe(Txt_TrackName, LOCTEXT("NoTracks", "NO TRACKS AVAILABLE"));
		SetTextSafe(Txt_TrackDesc, LOCTEXT("NoTracksDesc", "No track in DA_TrackCatalog points at a map that exists in this build."));
		if (Nav_Confirm) Nav_Confirm->SetInteractable(false);
		return;
	}
	SelectedTrackId = TrackId;
	const FDS2TrackDefinition& T = Tracks[Index];

	SetTextSafe(Txt_TrackName, FText::FromString(T.DisplayName.ToString().ToUpper()));
	SetTextSafe(Txt_TrackDesc, T.Description);
	SetTextSafe(Txt_TrackMeta, T.bHasRaceRoute
		? FText::Format(LOCTEXT("TrackMeta", "{0} LAPS  ·  UP TO {1} DRIVERS"), FText::AsNumber(T.DefaultLaps), FText::AsNumber(T.MaxRecommendedPlayers))
		: FText::Format(LOCTEXT("TrackMetaFree", "NO RACE ROUTE  ·  UP TO {0} DRIVERS"), FText::AsNumber(T.MaxRecommendedPlayers)));
	SetTextSafe(Txt_TrackModes, T.GetModesText());
	SetTextSafe(Txt_RouteInfo, T.RouteInfo);
	SetTextSafe(Txt_Index, FText::FromString(FString::Printf(TEXT("%02d / %02d"), Index + 1, Tracks.Num())));

	UTexture2D* Preview = T.PreviewTexture.LoadSynchronous();
	if (Img_Preview)
	{
		if (Preview) Img_Preview->SetBrushFromTexture(Preview, false);
		SetShown(Img_Preview, Preview != nullptr);
	}
	SetShown(Panel_NoPreview, Preview == nullptr);
	if (Nav_Confirm) Nav_Confirm->SetInteractable(true);
	RefreshEventOptions();
	RebuildList();
}

bool UDS2TrackSelectWidget::IsTimedAvailable(FName TrackId) const
{
	const FDS2TrackDefinition* T = Tracks.FindByPredicate([TrackId](const FDS2TrackDefinition& D) { return D.TrackId == TrackId; });
	return T && T->bHasRaceRoute && UDS2TimedEventCatalog::Get()->IsTrackEnabled(TrackId);
}

void UDS2TrackSelectWidget::ToggleEventMode()
{
	bTimedSelected = !bTimedSelected;
	RefreshEventOptions();
}

void UDS2TrackSelectWidget::CycleDifficulty(int32 Direction)
{
	const TArray<EDS2EventDifficulty> Offered = UDS2TimedEventCatalog::GetOfferedDifficulties();
	const int32 Cur = FMath::Max(0, Offered.IndexOfByKey(SelectedDifficulty));
	SelectedDifficulty = Offered[(Cur + Direction + Offered.Num()) % Offered.Num()];
	RefreshEventOptions();
}

void UDS2TrackSelectWidget::OnModeClicked() { ToggleEventMode(); }
void UDS2TrackSelectWidget::OnDifficultyClicked() { CycleDifficulty(1); }

void UDS2TrackSelectWidget::RefreshEventOptions()
{
	const bool bAvailable = IsTimedAvailable(SelectedTrackId);
	const bool bTimed = IsTimedEventSelected();
	const UDS2TimedEventCatalog* Timed = UDS2TimedEventCatalog::Get();
	const FDS2TimedTrackTuning* TrackTuning = Timed->FindTrack(SelectedTrackId);
	const FDS2TrackDefinition* Track = Tracks.FindByPredicate([this](const FDS2TrackDefinition& D) { return D.TrackId == SelectedTrackId; });

	if (Nav_Mode)
	{
		Nav_Mode->SetLabel(bTimed ? LOCTEXT("ModeTimed", "TIME ATTACK") : LOCTEXT("ModeCircuit", "CIRCUIT RACE"));
		Nav_Mode->SetSubLabel(!bAvailable ? LOCTEXT("ModeNoTimed", "Time attack is not set up on this track")
			: bTimed ? LOCTEXT("ModeTimedSub", "Beat the clock: checkpoints add time  ·  click to switch")
			: LOCTEXT("ModeCircuitSub", "Race the field over laps  ·  click to switch"));
		Nav_Mode->SetInteractable(bAvailable);
	}
	if (Nav_Difficulty)
	{
		Nav_Difficulty->SetLabel(UDS2TimedEventCatalog::GetDifficultyLabel(SelectedDifficulty));
		const FDS2TimedDifficultyTuning* Tuning = Timed->FindDifficulty(SelectedDifficulty);
		Nav_Difficulty->SetSubLabel(bTimed && Tuning
			? FText::Format(LOCTEXT("DiffSub", "Clock paced for {0} km/h average  ·  click to change"), FText::AsNumber(FMath::RoundToInt(Tuning->ReferenceSpeedKmh)))
			: LOCTEXT("DiffSubCircuit", "Sets the Credits paid  ·  click to change"));
	}

	// Reward + personal record for exactly the event that will load.
	FText Info;
	const UDS2PlayerProfileSubsystem* Profile = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2PlayerProfileSubsystem>() : nullptr;
	if (Track && Track->bHasRaceRoute)
	{
		FDS2RaceRewardRequest Req;
		Req.EventId = bTimed ? UDS2TimedEventCatalog::MakeEventId(SelectedTrackId, SelectedDifficulty) : FName(*FString::Printf(TEXT("circuit_%s"), *SelectedTrackId.ToString()));
		Req.Difficulty = SelectedDifficulty;
		Req.FinishPosition = 1;
		Req.NumRacers = bTimed ? 1 : 4;
		Req.bCompleted = true;
		Req.bSinglePlayer = true;
		const bool bFirst = !Profile || !Profile->HasCompletedEvent(Req.EventId);
		const FDS2RaceRewardBreakdown R = UDS2EconomySettings::ComputeReward(*GetDefault<UDS2EconomySettings>(), Req, bFirst);
		FDS2EventRecord Rec;
		const bool bHasRecord = Profile && Profile->GetEventRecord(Req.EventId, Rec) && Rec.BestTimeSeconds > 0.0f;
		const FText Record = bHasRecord ? FText::Format(LOCTEXT("Record", "RECORD {0}"), UDS2RaceWidgetBase::FormatRaceTime(Rec.BestTimeSeconds)) : LOCTEXT("NoRecord", "NO RECORD YET");
		const FText Pay = R.FirstCompletionBonus > 0
			? FText::Format(LOCTEXT("PayFirst", "{0} CR (+{1} FIRST CLEAR)"), FText::AsNumber(R.PositionCredits), FText::AsNumber(R.FirstCompletionBonus))
			: FText::Format(LOCTEXT("Pay", "{0} CR"), FText::AsNumber(R.PositionCredits));
		Info = bTimed
			? FText::Format(LOCTEXT("InfoTimed", "TIME ATTACK  ·  {0}  ·  {1} LAPS  ·  FINISH: {2}  ·  {3}"),
				UDS2TimedEventCatalog::GetDifficultyLabel(SelectedDifficulty), FText::AsNumber(TrackTuning ? TrackTuning->Laps : 1), Pay, Record)
			: FText::Format(LOCTEXT("InfoCircuit", "CIRCUIT RACE  ·  {0}  ·  WIN: {1}  ·  {2}"),
				UDS2TimedEventCatalog::GetDifficultyLabel(SelectedDifficulty), Pay, Record);
	}
	SetTextSafe(Txt_EventInfo, Info);
	if (Track && bTimed)
	{
		SetTextSafe(Txt_TrackMeta, FText::Format(LOCTEXT("TrackMetaTimed", "TIME ATTACK  ·  {0} LAPS  ·  SOLO"), FText::AsNumber(TrackTuning ? TrackTuning->Laps : 1)));
	}
}

void UDS2TrackSelectWidget::Step(int32 Direction)
{
	if (Tracks.Num() == 0) return;
	int32 Index = Tracks.IndexOfByPredicate([this](const FDS2TrackDefinition& T) { return T.TrackId == SelectedTrackId; });
	Index = (FMath::Max(Index, 0) + Direction + Tracks.Num()) % Tracks.Num();
	SelectTrack(Tracks[Index].TrackId);
}

void UDS2TrackSelectWidget::Confirm()
{
	if (!SelectedTrackId.IsNone())
	{
		if (UDS2OnlineSubsystem* Online = GetOnline())
		{
			Online->SetSoloEventOptions(IsTimedEventSelected(), SelectedDifficulty);
		}
		OnTrackConfirmed.Broadcast(SelectedTrackId);
	}
}

void UDS2TrackSelectWidget::Close() { OnClosed.Broadcast(); }
void UDS2TrackSelectWidget::OnCard(FName TrackId) { SelectTrack(TrackId); }

FReply UDS2TrackSelectWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	if (DS2FrontEnd::IsBackKey(Key)) { Close(); return FReply::Handled(); }
	if (DS2FrontEnd::IsAcceptKey(Key)) { Confirm(); return FReply::Handled(); }
	if (Key == EKeys::T || Key == EKeys::Gamepad_FaceButton_Left) { ToggleEventMode(); return FReply::Handled(); }
	if (Key == EKeys::D || Key == EKeys::Gamepad_FaceButton_Top) { CycleDifficulty(1); return FReply::Handled(); }
	if (DS2FrontEnd::IsLeftKey(Key) || Key == EKeys::Up || Key == EKeys::Gamepad_DPad_Up) { Step(-1); return FReply::Handled(); }
	if (DS2FrontEnd::IsRightKey(Key) || Key == EKeys::Down || Key == EKeys::Gamepad_DPad_Down) { Step(1); return FReply::Handled(); }
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

// =====================================================================================
// UDS2MatchmakingWidget
// =====================================================================================

void UDS2MatchmakingWidget::NativeConstruct()
{
	SetIsFocusable(true);
	Super::NativeConstruct();

	if (Nav_Host) Nav_Host->OnClicked.AddUniqueDynamic(this, &UDS2MatchmakingWidget::OnHost);
	if (Nav_Find) Nav_Find->OnClicked.AddUniqueDynamic(this, &UDS2MatchmakingWidget::OnFind);
	if (Nav_Refresh) Nav_Refresh->OnClicked.AddUniqueDynamic(this, &UDS2MatchmakingWidget::OnFind);
	if (Nav_MaxPlayers) Nav_MaxPlayers->OnClicked.AddUniqueDynamic(this, &UDS2MatchmakingWidget::OnCycleMaxPlayers);
	if (Nav_ChangeCar) Nav_ChangeCar->OnClicked.AddUniqueDynamic(this, &UDS2MatchmakingWidget::OnChangeCar);
	if (Nav_Back) Nav_Back->OnClicked.AddUniqueDynamic(this, &UDS2MatchmakingWidget::Close);

	Bind();
	SetStatus(FString());
	Refresh();
	SetKeyboardFocus();
}

void UDS2MatchmakingWidget::NativeDestruct()
{
	Unbind();
	Super::NativeDestruct();
}

void UDS2MatchmakingWidget::Bind()
{
	UDS2OnlineSubsystem* Online = GetOnline();
	if (!Online || bBound) return;
	Online->OnHostComplete.AddUniqueDynamic(this, &UDS2MatchmakingWidget::HandleOp);
	Online->OnJoinComplete.AddUniqueDynamic(this, &UDS2MatchmakingWidget::HandleOp);
	Online->OnSessionSearchComplete.AddUniqueDynamic(this, &UDS2MatchmakingWidget::HandleSearch);
	Online->OnConnectionStatus.AddUniqueDynamic(this, &UDS2MatchmakingWidget::HandleConnection);
	bBound = true;
}

void UDS2MatchmakingWidget::Unbind()
{
	UDS2OnlineSubsystem* Online = GetOnline();
	if (!Online || !bBound) return;
	Online->OnHostComplete.RemoveDynamic(this, &UDS2MatchmakingWidget::HandleOp);
	Online->OnJoinComplete.RemoveDynamic(this, &UDS2MatchmakingWidget::HandleOp);
	Online->OnSessionSearchComplete.RemoveDynamic(this, &UDS2MatchmakingWidget::HandleSearch);
	Online->OnConnectionStatus.RemoveDynamic(this, &UDS2MatchmakingWidget::HandleConnection);
	bBound = false;
}

void UDS2MatchmakingWidget::Refresh()
{
	RefreshHeader();
	Populate();
}

void UDS2MatchmakingWidget::RefreshHeader()
{
	const UDS2OnlineSubsystem* Online = GetOnline();
	const bool bBusy = Online && Online->IsOnlineOperationPending();
	const bool bReady = Online && Online->IsEOSSubsystemAvailable() && Online->IsEOSLoggedIn();

	if (Nav_Host) Nav_Host->SetInteractable(bReady && !bBusy);
	if (Nav_Find) Nav_Find->SetInteractable(bReady && !bBusy);
	if (Nav_Refresh) Nav_Refresh->SetInteractable(bReady && !bBusy && bHasSearched);
	if (Nav_ChangeCar) Nav_ChangeCar->SetInteractable(!bBusy);
	if (Nav_MaxPlayers)
	{
		Nav_MaxPlayers->SetLabel(FText::Format(LOCTEXT("MaxP", "LOBBY SIZE  ·  {0}"), FText::AsNumber(MaxPlayers)));
		Nav_MaxPlayers->SetInteractable(!bBusy);
	}
	SetShown(Panel_Busy, bBusy);

	if (Txt_Identity && Online)
	{
		Txt_Identity->SetText(bReady
			? FText::Format(LOCTEXT("Ident", "SIGNED IN  ·  {0}"), FText::FromString(Online->GetPlayerDisplayNickname().ToUpper()))
			: LOCTEXT("IdentNone", "NOT SIGNED IN"));
	}
	if (Txt_Car)
	{
		const UDS2CatalogSubsystem* Catalog = GetCatalog();
		FDS2VehicleDefinition Def;
		const bool bHas = Online && Catalog && Online->HasValidSelectedVehicle() && Catalog->FindVehicleById(Online->GetSelectedVehicleId(), Def);
		Txt_Car->SetText(bHas ? FText::FromString(Def.DisplayName.ToString().ToUpper()) : LOCTEXT("NoCar", "NO CAR SELECTED"));
		if (Nav_ChangeCar) Nav_ChangeCar->SetSubLabel(bHas ? Def.DisplayName : LOCTEXT("PickCar", "Pick a car before hosting"));
	}
}

void UDS2MatchmakingWidget::Populate()
{
	if (List_Sessions)
	{
		List_Sessions->ClearChildren();
		if (SessionRowClass)
		{
			for (const FDS2SessionInfo& Info : CachedSessions)
			{
				if (UDS2SessionRowWidget* Row = CreateWidget<UDS2SessionRowWidget>(this, SessionRowClass))
				{
					Row->Setup(Info);
					Row->OnJoinClicked.AddUniqueDynamic(this, &UDS2MatchmakingWidget::OnJoinRow);
					List_Sessions->AddChild(Row);
				}
			}
		}
	}
	if (Txt_SessionsEmpty)
	{
		Txt_SessionsEmpty->SetText(bHasSearched
			? LOCTEXT("EmptySearched", "No open lobbies found. Host one, or refresh in a moment.")
			: LOCTEXT("EmptyNotYet", "Press FIND LOBBIES to search EOS for open races."));
	}
	SetShown(Txt_SessionsEmpty, CachedSessions.IsEmpty());
	SetTextSafe(Txt_ResultCount, bHasSearched ? FText::Format(LOCTEXT("Count", "{0} FOUND"), FText::AsNumber(CachedSessions.Num())) : FText::GetEmpty());
}

void UDS2MatchmakingWidget::SetStatus(const FString& Message, bool bIsError)
{
	if (Txt_Status)
	{
		Txt_Status->SetText(FText::FromString(Message));
		Txt_Status->SetColorAndOpacity(FSlateColor(bIsError ? ErrorColor : StatusColor));
		Txt_Status->SetVisibility(Message.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
	}
	SetTextSafe(Txt_Busy, FText::FromString(Message));
}

void UDS2MatchmakingWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (Img_Spinner && Img_Spinner->IsVisible())
	{
		SpinnerAngle = FMath::Fmod(SpinnerAngle + InDeltaTime * 300.0f, 360.0f);
		Img_Spinner->SetRenderTransformAngle(SpinnerAngle);
	}
}

void UDS2MatchmakingWidget::OnHost()
{
	UDS2OnlineSubsystem* Online = GetOnline();
	if (!Online) return;
	if (!Online->HasValidSelectedVehicle())
	{
		SetStatus(TEXT("Choose your car first. It is locked when you enter the lobby."), true);
		return;
	}
	SetStatus(FString::Printf(TEXT("Creating a %d-driver EOS lobby..."), MaxPlayers));
	Online->HostLobbySession(MaxPlayers);
	RefreshHeader();
}

void UDS2MatchmakingWidget::OnFind()
{
	if (UDS2OnlineSubsystem* Online = GetOnline())
	{
		SetStatus(TEXT("Searching EOS for open lobbies..."));
		Online->FindSessions(50);
		RefreshHeader();
	}
}

void UDS2MatchmakingWidget::OnCycleMaxPlayers()
{
	MaxPlayers = (MaxPlayers >= 8) ? 2 : MaxPlayers + 1;
	RefreshHeader();
}

void UDS2MatchmakingWidget::OnChangeCar() { OnChangeCarRequested.Broadcast(); }

void UDS2MatchmakingWidget::OnJoinRow(int32 SearchIndex)
{
	UDS2OnlineSubsystem* Online = GetOnline();
	if (!Online) return;
	if (!Online->HasValidSelectedVehicle())
	{
		SetStatus(TEXT("Choose your car first. It is locked when you enter the lobby."), true);
		return;
	}
	SetStatus(TEXT("Joining lobby..."));
	Online->JoinSessionByIndex(SearchIndex);
	RefreshHeader();
}

void UDS2MatchmakingWidget::HandleOp(bool bOk, const FString& Message)
{
	RefreshHeader();
	SetStatus(Message, !bOk);
}

void UDS2MatchmakingWidget::HandleSearch(bool bOk, const TArray<FDS2SessionInfo>& Results, const FString& Error)
{
	bHasSearched = true;
	CachedSessions = bOk ? Results : TArray<FDS2SessionInfo>();
	Refresh();
	SetStatus(bOk ? FString() : Error, !bOk);
}

void UDS2MatchmakingWidget::HandleConnection(EDS2ConnectionState State, const FString& Message)
{
	RefreshHeader();
	SetStatus(Message, State == EDS2ConnectionState::Failed || State == EDS2ConnectionState::Disconnected);
}

void UDS2MatchmakingWidget::Close() { OnClosed.Broadcast(); }

FReply UDS2MatchmakingWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (DS2FrontEnd::IsBackKey(InKeyEvent.GetKey()))
	{
		Close();
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

// =====================================================================================
// Loading screen
// =====================================================================================

void UDS2LoadingScreenWidget::SetDestination(const FText& Title, const FText& Subtitle, UTexture2D* Backdrop, bool bDimBackdrop)
{
	if (Txt_Destination) Txt_Destination->SetText(Title);
	if (Txt_Subtitle) Txt_Subtitle->SetText(Subtitle);

	if (!Backdrop)
	{
		if (Img_Backdrop) Img_Backdrop->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	// The track's real preview capture, dimmed behind the type. WBP_LoadingScreen has no image slot,
	// so one is placed directly above its background border (root canvas child 0), full-bleed.
	if (!Img_Backdrop && WidgetTree)
	{
		if (UCanvasPanel* Root = Cast<UCanvasPanel>(GetRootWidget()))
		{
			Img_Backdrop = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Img_Backdrop"));
			if (UCanvasPanelSlot* ImgSlot = Cast<UCanvasPanelSlot>(Root->InsertChildAt(FMath::Min(1, Root->GetChildrenCount()), Img_Backdrop)))
			{
				ImgSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
				ImgSlot->SetOffsets(FMargin(0.0f));
			}
		}
	}
	if (Img_Backdrop)
	{
		Img_Backdrop->SetBrushFromTexture(Backdrop, false);
		// Track captures are dimmed behind the text; the default transition art is already dark, so full brightness.
		Img_Backdrop->SetColorAndOpacity(bDimBackdrop ? FLinearColor(0.42f, 0.42f, 0.44f, 1.0f) : FLinearColor::White);
		Img_Backdrop->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
}

void UDS2LoadingScreenSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (!IsRunningDedicatedServer())
	{
		PreLoadHandle = FCoreUObjectDelegates::PreLoadMap.AddUObject(this, &UDS2LoadingScreenSubsystem::HandlePreLoadMap);
		PostLoadHandle = FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &UDS2LoadingScreenSubsystem::HandlePostLoadMap);
		SeamlessStartHandle = FWorldDelegates::OnSeamlessTravelStart.AddUObject(this, &UDS2LoadingScreenSubsystem::HandleSeamlessTravelStart);
		if (GEngine)
		{
			// A failed travel must never leave the player stuck behind the loading screen.
			TravelFailureHandle = GEngine->OnTravelFailure().AddWeakLambda(this, [this](UWorld*, ETravelFailure::Type, const FString&) { HideViewportWidget(); });
			NetworkFailureHandle = GEngine->OnNetworkFailure().AddWeakLambda(this, [this](UWorld*, UNetDriver*, ENetworkFailure::Type, const FString&) { HideViewportWidget(); });
		}
	}
}

void UDS2LoadingScreenSubsystem::Deinitialize()
{
	FCoreUObjectDelegates::PreLoadMap.Remove(PreLoadHandle);
	FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(PostLoadHandle);
	FWorldDelegates::OnSeamlessTravelStart.Remove(SeamlessStartHandle);
	if (GEngine)
	{
		GEngine->OnTravelFailure().Remove(TravelFailureHandle);
		GEngine->OnNetworkFailure().Remove(NetworkFailureHandle);
	}
	HideViewportWidget();
	ActiveWidget = nullptr;
	Super::Deinitialize();
}

void UDS2LoadingScreenSubsystem::HandleSeamlessTravelStart(UWorld* World, const FString& MapName)
{
	ShowOnViewport(MapName);
}

void UDS2LoadingScreenSubsystem::ShowOnViewport(const FString& MapName)
{
	UGameInstance* GI = GetGameInstance();
	UGameViewportClient* Viewport = GI ? GI->GetGameViewportClient() : nullptr;
	if (!Viewport) return; // dedicated server / no local player

	HideViewportWidget();
	UDS2LoadingScreenWidget* Widget = BuildWidget(MapName);
	if (!Widget) return;
	ActiveWidget = Widget;
	ViewportContent = Widget->TakeWidget();
	// Added to the viewport client itself, not via AddToViewport: that content survives the
	// world swaps (old world -> TransitionMap -> destination) that seamless travel performs.
	Viewport->AddViewportWidgetContent(ViewportContent.ToSharedRef(), 10000);
	ViewportShownAt = FPlatformTime::Seconds();
	// Safety net: never cover the game for more than two minutes even if no load event arrives.
	ScheduleViewportHide(120.0f);
	UE_LOG(LogTemp, Log, TEXT("DS2Loading: seamless travel to '%s', loading screen shown."), *MapName);
}

void UDS2LoadingScreenSubsystem::ScheduleViewportHide(float DelaySeconds)
{
	FTSTicker::GetCoreTicker().RemoveTicker(HideTicker);
	HideTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this, [this](float)
	{
		HideTicker.Reset();
		HideViewportWidget();
		return false;
	}), DelaySeconds);
}

void UDS2LoadingScreenSubsystem::HideViewportWidget()
{
	if (HideTicker.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(HideTicker);
		HideTicker.Reset();
	}
	if (!ViewportContent.IsValid()) return;
	if (UGameInstance* GI = GetGameInstance())
	{
		if (UGameViewportClient* Viewport = GI->GetGameViewportClient())
		{
			Viewport->RemoveViewportWidgetContent(ViewportContent.ToSharedRef());
		}
	}
	ViewportContent.Reset();
	ActiveWidget = nullptr;
	UE_LOG(LogTemp, Log, TEXT("DS2Loading: loading screen hidden after %.1f s."), FPlatformTime::Seconds() - ViewportShownAt);
}

UDS2LoadingScreenWidget* UDS2LoadingScreenSubsystem::BuildWidget(const FString& MapName)
{
	UGameInstance* GI = GetGameInstance();
	if (!GI) return nullptr;
	const FString Short = FPackageName::GetShortName(MapName);
	if (Short.Equals(TEXT("DS2_Transition"), ESearchCase::IgnoreCase)) return nullptr; // seamless-travel hop: no screen of its own

	UClass* WidgetClass = LoadingScreenClass.TryLoadClass<UDS2LoadingScreenWidget>();
	if (!WidgetClass) return nullptr;
	UDS2LoadingScreenWidget* Widget = CreateWidget<UDS2LoadingScreenWidget>(GI, WidgetClass);
	if (!Widget) return nullptr;

	// Name the destination from the real catalog when the map is a track, else from the map itself.
	FText Title = FText::FromString(Short.ToUpper());
	FText Subtitle = LOCTEXT("Loading", "LOADING");
	UTexture2D* Backdrop = nullptr;
	if (const UDS2CatalogSubsystem* Catalog = GI->GetSubsystem<UDS2CatalogSubsystem>())
	{
		for (const FDS2TrackDefinition& T : Catalog->GetAllTracks())
		{
			if (T.GetMapPackagePath() == MapName || FPackageName::GetShortName(T.GetMapPackagePath()) == Short)
			{
				Title = FText::FromString(T.DisplayName.ToString().ToUpper());
				Subtitle = LOCTEXT("LoadingTrack", "LOADING TRACK");
				Backdrop = T.LoadingImage.IsNull() ? T.PreviewTexture.LoadSynchronous() : T.LoadingImage.LoadSynchronous();
				break;
			}
		}
	}
	if (Short.Equals(TEXT("DS2_Lobby"), ESearchCase::IgnoreCase)) { Title = LOCTEXT("Lobby", "MULTIPLAYER LOBBY"); Subtitle = LOCTEXT("Connecting", "CONNECTING"); }
	else if (Short.Equals(TEXT("DS2_MainMenu"), ESearchCase::IgnoreCase)) { Title = LOCTEXT("Menu", "DRIFT SYNDICATE 2"); Subtitle = LOCTEXT("Returning", "RETURNING TO MENU"); }
	const bool bTrackImage = Backdrop != nullptr;
	if (!Backdrop) Backdrop = Cast<UTexture2D>(DefaultBackdrop.TryLoad());
	Widget->SetDestination(Title, Subtitle, Backdrop, bTrackImage);
	return Widget;
}

void UDS2LoadingScreenSubsystem::HandlePreLoadMap(const FString& MapName)
{
	UGameInstance* GI = GetGameInstance();
	if (!GI || !IsMoviePlayerEnabled()) return; // MoviePlayer is off in PIE; standalone/packaged only
	if (ViewportContent.IsValid()) return;      // seamless travel already shows the viewport screen

	ActiveWidget = BuildWidget(MapName);
	if (!ActiveWidget) return;

	FLoadingScreenAttributes Attr;
	Attr.bAutoCompleteWhenLoadingCompletes = true;
	Attr.bWaitForManualStop = false;
	Attr.MinimumLoadingScreenDisplayTime = MinimumDisplaySeconds;
	Attr.WidgetLoadingScreen = ActiveWidget->TakeWidget();
	GetMoviePlayer()->SetupLoadingScreen(Attr);
}

void UDS2LoadingScreenSubsystem::HandlePostLoadMap(UWorld* World)
{
	if (!ViewportContent.IsValid())
	{
		ActiveWidget = nullptr; // MoviePlayer path: the engine tears its screen down itself
		return;
	}
	// Seamless travel: the TransitionMap hop also posts a load; keep covering it. Once the real
	// destination is in, hold briefly so pawns spawn and the camera settles before revealing it.
	if (!World || FPackageName::GetShortName(World->GetOutermost()->GetName()).Equals(TEXT("DS2_Transition"), ESearchCase::IgnoreCase))
	{
		return;
	}
	const float Shown = float(FPlatformTime::Seconds() - ViewportShownAt);
	ScheduleViewportHide(FMath::Max(MinimumDisplaySeconds - Shown, 0.0f) + 1.0f);
}

#undef LOCTEXT_NAMESPACE
