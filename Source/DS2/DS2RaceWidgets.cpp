#include "DS2RaceWidgets.h"
#include "DS2GlassStyle.h"

#include "Components/CanvasPanelSlot.h"
#include "Components/PanelWidget.h"
#include "Components/PrimitiveComponent.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "DS2CatalogSubsystem.h"
#include "DS2OnlineSubsystem.h"
#include "DS2PlayerProfileSubsystem.h"
#include "DS2FrontEndWidgets.h"
#include "DS2RaceCheckpoint.h"
#include "DS2RaceGameMode.h"
#include "DS2RacePlayerController.h"
#include "DS2ScreenWidgets.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "UObject/UnrealType.h"

#define LOCTEXT_NAMESPACE "DS2Race"

namespace DS2Hud
{
	// DriftMaster cars are Blueprints; their variables are read by name through reflection.
	// If a variable is renamed in BP_MainDriftController, these return false instead of a made-up number.
	static bool ReadNumber(const UObject* Obj, FName Name, double& Out)
	{
		if (!Obj) return false;
		const FProperty* Prop = Obj->GetClass()->FindPropertyByName(Name);
		if (const FDoubleProperty* D = CastField<FDoubleProperty>(Prop)) { Out = D->GetPropertyValue_InContainer(Obj); return true; }
		if (const FFloatProperty* F = CastField<FFloatProperty>(Prop)) { Out = F->GetPropertyValue_InContainer(Obj); return true; }
		if (const FIntProperty* I = CastField<FIntProperty>(Prop)) { Out = I->GetPropertyValue_InContainer(Obj); return true; }
		return false;
	}
	static bool ReadBool(const UObject* Obj, FName Name, bool& Out)
	{
		if (!Obj) return false;
		if (const FBoolProperty* B = CastField<FBoolProperty>(Obj->GetClass()->FindPropertyByName(Name)))
		{
			Out = B->GetPropertyValue_InContainer(Obj);
			return true;
		}
		return false;
	}
	static void SetText(UTextBlock* T, const FText& V) { if (T) T->SetText(V); }
	static void SetText(UTextBlock* T, const FString& V) { if (T) T->SetText(FText::FromString(V)); }
	static void Show(UWidget* W, bool bShow) { if (W) W->SetVisibility(bShow ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed); }
	static float EaseOut(float T) { T = FMath::Clamp(T, 0.0f, 1.0f); return 1.0f - FMath::Pow(1.0f - T, 3.0f); }
}

// ======================================================== base

ADS2RaceGameState* UDS2RaceWidgetBase::GetRaceState() const
{
	return GetWorld() ? GetWorld()->GetGameState<ADS2RaceGameState>() : nullptr;
}

ADS2PlayerState* UDS2RaceWidgetBase::GetLocalDS2PlayerState() const
{
	const APlayerController* PC = GetOwningPlayer();
	return PC ? PC->GetPlayerState<ADS2PlayerState>() : nullptr;
}

TArray<FDS2ResultRow> UDS2RaceWidgetBase::BuildStandings() const
{
	TArray<FDS2ResultRow> Rows;
	const ADS2RaceGameState* GS = GetRaceState();
	if (!GS) return Rows;

	const UDS2CatalogSubsystem* Catalog = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2CatalogSubsystem>() : nullptr;
	const ADS2PlayerState* LocalPS = GetLocalDS2PlayerState();
	for (ADS2PlayerState* PS : GS->GetPlayersByPosition())
	{
		FDS2ResultRow& Row = Rows.AddDefaulted_GetRef();
		Row.Position = PS->GetRacePosition();
		Row.DriverName = PS->GetEffectiveDisplayName();
		FDS2VehicleDefinition Def;
		Row.VehicleName = (Catalog && Catalog->FindVehicleById(PS->GetSelectedVehicleId(), Def)) ? Def.DisplayName : FText::FromName(PS->GetSelectedVehicleId());
		Row.bFinished = PS->HasFinishedRace();
		Row.FinishTimeSeconds = PS->GetFinishTimeSeconds();
		Row.BestLapSeconds = PS->GetBestLapSeconds();
		Row.DriftScore = PS->GetDriftScore();
		Row.CurrentLap = PS->GetCurrentLap();
		Row.bIsLocalPlayer = PS == LocalPS;
		Row.bIsHost = PS->IsHost();
	}
	return Rows;
}

FText UDS2RaceWidgetBase::GetTrackDisplayName() const
{
	const ADS2RaceGameState* GS = GetRaceState();
	const UDS2CatalogSubsystem* Catalog = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2CatalogSubsystem>() : nullptr;
	FDS2TrackDefinition Track;
	if (GS && Catalog && Catalog->FindTrackById(GS->GetActiveTrackId(), Track))
	{
		return Track.DisplayName;
	}
	return FText::GetEmpty();
}

void UDS2RaceWidgetBase::LeaveToMainMenu()
{
	if (UDS2OnlineSubsystem* Online = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2OnlineSubsystem>() : nullptr)
	{
		Online->ReturnToMainMenu();
	}
}

void UDS2RaceWidgetBase::FillStandings(UPanelWidget* List)
{
	if (!List || !ResultRowClass) return;
	const ADS2RaceGameState* GS = GetRaceState();
	const bool bTimed = GS && GS->GetTotalLaps() > 0 && GS->GetRacePhase() != EDS2RacePhase::FreeDrive;
	const TArray<FDS2ResultRow> Rows = BuildStandings();

	// Reuse rows where possible so the table doesn't flicker on refresh.
	for (int32 i = 0; i < Rows.Num(); ++i)
	{
		UDS2ResultRowWidget* RowWidget = (i < List->GetChildrenCount()) ? Cast<UDS2ResultRowWidget>(List->GetChildAt(i)) : nullptr;
		if (!RowWidget)
		{
			RowWidget = CreateWidget<UDS2ResultRowWidget>(this, ResultRowClass);
			if (!RowWidget) continue;
			List->AddChild(RowWidget);
		}
		RowWidget->SetupRow(Rows[i], bTimed);
	}
	while (List->GetChildrenCount() > Rows.Num())
	{
		List->RemoveChildAt(List->GetChildrenCount() - 1);
	}
}

FText UDS2RaceWidgetBase::FormatRaceTime(float Seconds)
{
	if (Seconds <= 0.0f)
	{
		return FText::FromString(TEXT("--:--.---"));
	}
	const int32 TotalMs = FMath::RoundToInt(Seconds * 1000.0f);
	return FText::FromString(FString::Printf(TEXT("%d:%02d.%03d"), TotalMs / 60000, (TotalMs / 1000) % 60, TotalMs % 1000));
}

FText UDS2RaceWidgetBase::FormatOrdinal(int32 Position)
{
	if (Position <= 0) return FText::FromString(TEXT("-"));
	const int32 Mod100 = Position % 100;
	const TCHAR* Suffix = TEXT("th");
	if (Mod100 < 11 || Mod100 > 13)
	{
		switch (Position % 10) { case 1: Suffix = TEXT("st"); break; case 2: Suffix = TEXT("nd"); break; case 3: Suffix = TEXT("rd"); break; default: break; }
	}
	return FText::FromString(FString::Printf(TEXT("%d%s"), Position, Suffix));
}

// ======================================================== HUD

void UDS2DriveHudWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (const ADS2RaceGameState* GS = GetRaceState()) LastPhase = GS->GetRacePhase();
	if (const ADS2PlayerState* PS = GetLocalDS2PlayerState())
	{
		LastSeenLap = PS->GetCurrentLap();
		LastSeenDriftSerial = PS->GetLastDriftEvent().Serial; // don't replay an old pop
	}
	DS2Hud::Show(Panel_DriftEvent, false);
	DS2Hud::Show(Panel_Notice, false);
	DS2Hud::Show(Panel_WrongWay, false);
	bTouchApplied = false;
	ApplyTouchLayout();
	RefreshLeaderboard();
}

void UDS2DriveHudWidget::NativeDestruct()
{
	Super::NativeDestruct();
}

void UDS2DriveHudWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	UpdateSpeedAndWrongWay(InDeltaTime);
	TrackPhase();
	TrackLocalPlayer();
	UpdateWidgets(InDeltaTime);
}

bool UDS2DriveHudWidget::IsTouchLayout() const
{
#if PLATFORM_ANDROID || PLATFORM_IOS
	return true;
#else
	return bForceTouchLayout;
#endif
}

void UDS2DriveHudWidget::ApplyTouchLayout()
{
	if (bTouchApplied || !IsTouchLayout()) return;
	bTouchApplied = true;
	// Bottom corners belong to the thumbs (steer / throttle-brake), so the cluster moves to bottom-centre.
	if (Panel_Cluster)
	{
		if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Panel_Cluster->Slot))
		{
			CanvasSlot->SetAnchors(FAnchors(0.5f, 1.0f));
			CanvasSlot->SetAlignment(FVector2D(0.5, 1.0));
			CanvasSlot->SetPosition(TouchClusterOffset);
		}
		Panel_Cluster->SetRenderScale(FVector2D(TouchClusterScale, TouchClusterScale));
	}
}

void UDS2DriveHudWidget::UpdateSpeedAndWrongWay(float DeltaTime)
{
	const APawn* Pawn = GetOwningPlayerPawn();
	if (!Pawn || DeltaTime <= KINDA_SMALL_NUMBER)
	{
		bHasLastLocation = false;
		return;
	}

	// Speed from the physics body when it simulates here, otherwise from replicated movement.
	FVector Velocity = FVector::ZeroVector;
	const UPrimitiveComponent* Body = Cast<UPrimitiveComponent>(Pawn->GetRootComponent());
	const FVector Loc = Pawn->GetActorLocation();
	if (Body && Body->IsSimulatingPhysics())
	{
		Velocity = Body->GetPhysicsLinearVelocity();
	}
	else if (bHasLastLocation)
	{
		Velocity = (Loc - LastLocation) / DeltaTime;
	}
	LastLocation = Loc;
	bHasLastLocation = true;

	const float Kmh = static_cast<float>(Velocity.Size2D() * 0.036);
	SmoothedSpeedKmh = FMath::FInterpTo(SmoothedSpeedKmh, Kmh, DeltaTime, 12.0f);

	// Wrong way: moving away from the next gate for a while.
	bool bNowWrong = bWrongWay;
	const ADS2RaceGameState* GS = GetRaceState();
	const ADS2PlayerState* PS = GetLocalDS2PlayerState();
	if (GS && PS && GS->GetRacePhase() == EDS2RacePhase::Racing && !PS->HasFinishedRace() && SmoothedSpeedKmh > 25.0f)
	{
		TArray<ADS2RaceCheckpoint*> Gates;
		ADS2RaceCheckpoint::GatherOrdered(GetWorld(), Gates);
		if (Gates.IsValidIndex(PS->GetNextCheckpointIndex()))
		{
			const FVector ToGate = (Gates[PS->GetNextCheckpointIndex()]->GetActorLocation() - Loc).GetSafeNormal2D();
			const bool bAway = FVector::DotProduct(Velocity.GetSafeNormal2D(), ToGate) < -0.4;
			WrongWayTimer = bAway ? WrongWayTimer + DeltaTime : 0.0f;
			bNowWrong = WrongWayTimer > 1.5f;
		}
	}
	else
	{
		WrongWayTimer = 0.0f;
		bNowWrong = false;
	}
	if (bNowWrong != bWrongWay)
	{
		bWrongWay = bNowWrong;
		DS2Hud::Show(Panel_WrongWay, bWrongWay);
		OnWrongWayChanged(bWrongWay);
	}
}

void UDS2DriveHudWidget::TrackPhase()
{
	const ADS2RaceGameState* GS = GetRaceState();
	if (GS && GS->GetRacePhase() != LastPhase)
	{
		const EDS2RacePhase Prev = LastPhase;
		LastPhase = GS->GetRacePhase();
		if (Prev == EDS2RacePhase::Countdown && LastPhase == EDS2RacePhase::Racing)
		{
			GoAge = 0.0f;
		}
		RefreshLeaderboard();
		OnRacePhaseChanged(LastPhase);
	}
}

void UDS2DriveHudWidget::TrackLocalPlayer()
{
	const ADS2PlayerState* PS = GetLocalDS2PlayerState();
	if (!PS) return;

	const FDS2DriftEvent& Ev = PS->GetLastDriftEvent();
	if (Ev.Serial != LastSeenDriftSerial)
	{
		LastSeenDriftSerial = Ev.Serial;
		ShowDriftEvent(Ev);
		OnLocalDriftEvent(Ev);
	}

	if (PS->GetCurrentLap() > LastSeenLap && LastSeenLap > 0 && !PS->HasFinishedRace())
	{
		const bool bPB = FMath::IsNearlyEqual(PS->GetLastLapSeconds(), PS->GetBestLapSeconds());
		ShowNotice(FText::Format(LOCTEXT("LapDone", "LAP {0}  ·  {1}{2}"),
			FText::AsNumber(LastSeenLap), FormatRaceTime(PS->GetLastLapSeconds()),
			bPB ? LOCTEXT("PB", "  ·  BEST") : FText::GetEmpty()));
		OnLocalLapCompleted(PS->GetCurrentLap(), PS->GetLastLapSeconds(), bPB);
	}
	LastSeenLap = PS->GetCurrentLap();
}

void UDS2DriveHudWidget::ShowDriftEvent(const FDS2DriftEvent& Event)
{
	if (Event.Type == EDS2DriftEventType::None) return;
	const bool bBanked = Event.Type == EDS2DriftEventType::Banked;
	if (Txt_DriftEventPoints)
	{
		Txt_DriftEventPoints->SetText(bBanked ? FText::Format(LOCTEXT("Plus", "+{0}"), FText::AsNumber(Event.Points)) : FText::AsNumber(Event.Points));
		Txt_DriftEventPoints->SetColorAndOpacity(FSlateColor(bBanked ? AccentColor : LostColor));
	}
	DS2Hud::SetText(Txt_DriftEventLabel, bBanked ? LOCTEXT("Banked", "DRIFT BANKED") : LOCTEXT("Lost", "COMBO LOST"));
	DriftEventAge = 0.0f;
	DS2Hud::Show(Panel_DriftEvent, true);
}

void UDS2DriveHudWidget::ShowNotice(const FText& Text)
{
	DS2Hud::SetText(Txt_Notice, Text);
	NoticeAge = 0.0f;
	DS2Hud::Show(Panel_Notice, true);
}

void UDS2DriveHudWidget::UpdateWidgets(float DeltaTime)
{
	const ADS2RaceGameState* GS = GetRaceState();
	const ADS2PlayerState* PS = GetLocalDS2PlayerState();

	// --- speed cluster
	const int32 SpeedInt = FMath::RoundToInt(SmoothedSpeedKmh);
	if (SpeedInt != ShownSpeed && Txt_Speed)
	{
		ShownSpeed = SpeedInt;
		Txt_Speed->SetText(FText::AsNumber(SpeedInt));
	}
	if (Txt_Gear)
	{
		const FText Gear = GetGearLabel();
		Txt_Gear->SetText(Gear.IsEmpty() ? FText::FromString(TEXT("-")) : Gear);
	}
	if (Bar_RPM)
	{
		float Rpm = 0.f, MaxRpm = 0.f;
		const bool bHasRpm = GetEngineRPM(Rpm, MaxRpm) && MaxRpm > 0.f;
		DS2Hud::Show(Bar_RPM, bHasRpm);
		if (bHasRpm)
		{
			const float Alpha = FMath::Clamp(Rpm / MaxRpm, 0.f, 1.f);
			Bar_RPM->SetPercent(Alpha);
			Bar_RPM->SetFillColorAndOpacity(Alpha > 0.9f ? RedlineColor : AccentColor);
		}
	}

	// --- race info
	const bool bTimed = GS && GS->GetTotalLaps() > 0 && GS->GetRacePhase() != EDS2RacePhase::FreeDrive;
	DS2Hud::SetText(Txt_Mode, (GS && GS->GetRacePhase() == EDS2RacePhase::FreeDrive) ? LOCTEXT("FreeDrive", "FREE DRIVE")
		: (GS && GS->IsTimedEvent()) ? FText::Format(LOCTEXT("TimedMode", "TIME ATTACK  ·  {0}"), UDS2TimedEventCatalog::GetDifficultyLabel(GS->GetEventDifficulty()))
		: GetTrackDisplayName());
	UpdateTimedWidgets(DeltaTime);
	if (GS && PS)
	{
		const int32 Drivers = GS->PlayerArray.Num();
		DS2Hud::SetText(Txt_Position, PS->GetRacePosition() > 0 ? FText::AsNumber(PS->GetRacePosition()) : FText::FromString(TEXT("-")));
		DS2Hud::SetText(Txt_PositionTotal, FString::Printf(TEXT("/%d"), Drivers));
		DS2Hud::SetText(Txt_Lap, bTimed
			? FString::Printf(TEXT("%d/%d"), FMath::Clamp(PS->GetCurrentLap(), 1, GS->GetTotalLaps()), GS->GetTotalLaps())
			: FString(TEXT("-")));
		DS2Hud::SetText(Txt_RaceTime, FormatRaceTime(GS->GetRaceElapsedSeconds()));
		DS2Hud::SetText(Txt_LapTime, FormatRaceTime(GetCurrentLapSeconds()));
		DS2Hud::SetText(Txt_BestLap, FormatRaceTime(PS->GetBestLapSeconds()));

		// --- drift
		DS2Hud::SetText(Txt_DriftScore, FText::AsNumber(PS->GetDriftScore()));
		const bool bLive = PS->IsDrifting() || PS->GetPendingDriftPoints() > 0;
		// Fade: quick in (0.15 s) when a drift starts; hold 1.2 s after it ends, then fade out over ~0.6 s.
		const float Dt = GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.016f;
		DriftHudIdle = bLive ? 0.0f : DriftHudIdle + Dt;
		const float Target = DriftHudIdle < 1.2f ? 1.0f : 0.0f;
		DriftHudAlpha = FMath::FInterpConstantTo(DriftHudAlpha, Target, Dt, Target > DriftHudAlpha ? 6.0f : 1.7f);
		for (UWidget* W : TArray<UWidget*>{ Txt_DriftScore, Panel_DriftLive })
		{
			if (!W) continue;
			W->SetRenderOpacity(DriftHudAlpha);
			W->SetVisibility(DriftHudAlpha > 0.01f ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		}
		if (bLive)
		{
			DS2Hud::SetText(Txt_DriftPending, FText::AsNumber(PS->GetPendingDriftPoints()));
			DS2Hud::SetText(Txt_DriftMult, FString::Printf(TEXT("x%.1f"), PS->GetDriftMultiplier()));
		}
	}

	// --- countdown / GO
	if (GS && GS->GetRacePhase() == EDS2RacePhase::Countdown)
	{
		DS2Hud::Show(Panel_Countdown, true);
		DS2Hud::SetText(Txt_Countdown, FText::AsNumber(FMath::Max(1, FMath::CeilToInt(GS->GetCountdownRemaining()))));
		if (Txt_Countdown) Txt_Countdown->SetColorAndOpacity(FSlateColor(FLinearColor::White));
	}
	else if (GoAge < 1.0f)
	{
		GoAge += DeltaTime;
		DS2Hud::Show(Panel_Countdown, true);
		DS2Hud::SetText(Txt_Countdown, LOCTEXT("Go", "GO"));
		if (Txt_Countdown) Txt_Countdown->SetColorAndOpacity(FSlateColor(AccentColor));
		if (Panel_Countdown) Panel_Countdown->SetRenderOpacity(1.0f - DS2Hud::EaseOut(GoAge));
	}
	else
	{
		DS2Hud::Show(Panel_Countdown, false);
		if (Panel_Countdown) Panel_Countdown->SetRenderOpacity(1.0f);
	}

	// --- drift score pop: scale in, hold, fade
	if (Panel_DriftEvent && DriftEventAge < 2.0f)
	{
		DriftEventAge += DeltaTime;
		const float In = DS2Hud::EaseOut(DriftEventAge / 0.18f);
		const float Scale = FMath::Lerp(1.25f, 1.0f, In);
		Panel_DriftEvent->SetRenderScale(FVector2D(Scale, Scale));
		Panel_DriftEvent->SetRenderOpacity(DriftEventAge < 1.4f ? In : 1.0f - DS2Hud::EaseOut((DriftEventAge - 1.4f) / 0.6f));
		if (DriftEventAge >= 2.0f) DS2Hud::Show(Panel_DriftEvent, false);
	}

	// --- notice (lap complete)
	if (Panel_Notice && NoticeAge < 3.0f)
	{
		NoticeAge += DeltaTime;
		Panel_Notice->SetRenderOpacity(NoticeAge < 2.4f ? DS2Hud::EaseOut(NoticeAge / 0.25f) : 1.0f - DS2Hud::EaseOut((NoticeAge - 2.4f) / 0.6f));
		if (NoticeAge >= 3.0f) DS2Hud::Show(Panel_Notice, false);
	}

	// --- leaderboard (cheap, but no need every frame)
	LeaderboardTimer += DeltaTime;
	if (LeaderboardTimer > 0.5f && !(GS && GS->IsTimedEvent()))
	{
		LeaderboardTimer = 0.0f;
		RefreshLeaderboard();
	}
}

void UDS2DriveHudWidget::UpdateTimedWidgets(float DeltaTime)
{
	const ADS2RaceGameState* GS = GetRaceState();
	const bool bTimed = GS && GS->IsTimedEvent();
	DS2Hud::Show(Panel_Timer, bTimed);
	if (UWidget* DriftArea = GetWidgetFromName(TEXT("VB_Drift")))
	{
		// The clock owns the top centre in a timed run; the drift score sits below it.
		DriftArea->SetRenderTranslation(bTimed ? FVector2D(0.0f, 290.0f) : FVector2D::ZeroVector);
	}
	if (bTimed)
	{
		DS2Hud::Show(Panel_Leaderboard, false); // racing the clock alone: no standings
	}
	if (!bTimed)
	{
		DS2Hud::Show(Txt_TimeBonus, false);
		return;
	}

	const float Left = GS->GetTimeRemaining();
	const int32 Tenths = FMath::FloorToInt(Left * 10.0f);
	DS2Hud::SetText(Txt_TimeLeft, FString::Printf(TEXT("%d:%02d.%d"), Tenths / 600, (Tenths / 10) % 60, Tenths % 10));
	DS2Hud::SetText(Txt_Checkpoints, FString::Printf(TEXT("CHECKPOINT %d / %d"), GS->GetCheckpointsCleared(), GS->GetCheckpointsTotal()));

	if (GS->GetTimeBonusSerial() != LastSeenBonusSerial)
	{
		LastSeenBonusSerial = GS->GetTimeBonusSerial();
		BonusAge = 0.0f;
		DS2Hud::SetText(Txt_TimeBonus, FString::Printf(TEXT("+%.1f S"), GS->GetLastTimeBonus()));
		if (Txt_TimeBonus) Txt_TimeBonus->SetColorAndOpacity(FSlateColor(BonusColor));
	}
	BonusAge += DeltaTime;
	if (Txt_TimeBonus)
	{
		// "+3.8 S" pops in big, settles, floats up and fades.
		DS2Hud::Show(Txt_TimeBonus, BonusAge < 1.4f);
		const float In = DS2Hud::EaseOut(BonusAge / 0.18f);
		const float Scale = FMath::Lerp(1.6f, 1.0f, In);
		Txt_TimeBonus->SetRenderScale(FVector2D(Scale, Scale));
		Txt_TimeBonus->SetRenderTranslation(FVector2D(0.0f, -24.0f * DS2Hud::EaseOut(FMath::Max(0.0f, BonusAge - 0.5f) / 0.9f)));
		Txt_TimeBonus->SetRenderOpacity(BonusAge < 0.9f ? 1.0f : FMath::Max(0.0f, 1.0f - (BonusAge - 0.9f) / 0.5f));
	}
	if (Txt_TimeLeft)
	{
		// The clock itself jumps and flashes green when time is added; pulses red when low.
		const bool bRunning = GS->GetTimedOutcome() == EDS2TimedOutcome::Running;
		const bool bLow = bRunning && Left < LowTimeSeconds;
		float Scale = 1.0f;
		FLinearColor Color = (GS->GetTimedOutcome() == EDS2TimedOutcome::TimeExpired) ? LostColor : FLinearColor::White;
		if (BonusAge < 0.6f)
		{
			const float A = BonusAge / 0.6f;
			Scale = 1.0f + 0.22f * FMath::Sin(A * PI) ;
			Color = FMath::Lerp(BonusColor, FLinearColor::White, DS2Hud::EaseOut(A));
		}
		else if (bLow)
		{
			LowTimePhase += DeltaTime * 2.0f * PI * 1.5f;
			const float W = 0.5f + 0.5f * FMath::Sin(LowTimePhase);
			Scale = 1.0f + 0.08f * W;
			Color = FMath::Lerp(FLinearColor::White, LostColor, 0.55f + 0.45f * W);
		}
		Txt_TimeLeft->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
		Txt_TimeLeft->SetRenderScale(FVector2D(Scale, Scale));
		Txt_TimeLeft->SetColorAndOpacity(FSlateColor(Color));
	}

	if (GS->GetTimedOutcome() != LastSeenOutcome)
	{
		LastSeenOutcome = GS->GetTimedOutcome();
		if (LastSeenOutcome == EDS2TimedOutcome::TimeExpired) ShowNotice(LOCTEXT("TimeUp", "TIME UP"));
		else if (LastSeenOutcome == EDS2TimedOutcome::Finished) ShowNotice(FText::Format(LOCTEXT("TimedDone", "FINISHED  ·  {0} S LEFT"), FText::FromString(FString::Printf(TEXT("%.1f"), GS->GetTimeRemaining()))));
	}
}

void UDS2DriveHudWidget::RefreshLeaderboard()
{
	const ADS2RaceGameState* GS = GetRaceState();
	if (!List_Leaderboard || !LeaderRowClass || !GS) return;

	const TArray<FDS2ResultRow> Rows = BuildStandings();
	DS2Hud::Show(Panel_Leaderboard, Rows.Num() > 1); // nothing to compare against when driving alone

	const int32 MaxRows = FMath::Max(1, IsTouchLayout() ? TouchLeaderboardRows : LeaderboardRows);
	TArray<int32> Shown;
	for (int32 i = 0; i < Rows.Num() && Shown.Num() < MaxRows; ++i) Shown.Add(i);
	// Always include the local driver: replace the last visible row if needed.
	const int32 LocalIdx = Rows.IndexOfByPredicate([](const FDS2ResultRow& R) { return R.bIsLocalPlayer; });
	if (LocalIdx != INDEX_NONE && !Shown.Contains(LocalIdx) && Shown.Num() > 0) Shown.Last() = LocalIdx;

	for (int32 i = 0; i < Shown.Num(); ++i)
	{
		UDS2LeaderRowWidget* RowWidget = (i < List_Leaderboard->GetChildrenCount()) ? Cast<UDS2LeaderRowWidget>(List_Leaderboard->GetChildAt(i)) : nullptr;
		if (!RowWidget)
		{
			RowWidget = CreateWidget<UDS2LeaderRowWidget>(this, LeaderRowClass);
			if (!RowWidget) continue;
			List_Leaderboard->AddChild(RowWidget);
		}
		const FDS2ResultRow& R = Rows[Shown[i]];
		RowWidget->Setup(R.Position, R.DriverName, FText::AsNumber(R.DriftScore).ToString(), R.bIsLocalPlayer);
	}
	while (List_Leaderboard->GetChildrenCount() > Shown.Num())
	{
		List_Leaderboard->RemoveChildAt(List_Leaderboard->GetChildrenCount() - 1);
	}
}

bool UDS2DriveHudWidget::GetEngineRPM(float& OutRPM, float& OutMaxRPM) const
{
	const APawn* Pawn = GetOwningPlayerPawn();
	double Rpm = 0.0, Max = 0.0;
	if (DS2Hud::ReadNumber(Pawn, TEXT("RPM"), Rpm) && DS2Hud::ReadNumber(Pawn, TEXT("MaxRPM"), Max))
	{
		OutRPM = static_cast<float>(Rpm);
		OutMaxRPM = static_cast<float>(Max);
		return true;
	}
	OutRPM = OutMaxRPM = 0.0f;
	return false;
}

float UDS2DriveHudWidget::GetRPMAlpha() const
{
	float Rpm, Max;
	return (GetEngineRPM(Rpm, Max) && Max > 0.0f) ? FMath::Clamp(Rpm / Max, 0.0f, 1.0f) : 0.0f;
}

FText UDS2DriveHudWidget::GetGearLabel() const
{
	const APawn* Pawn = GetOwningPlayerPawn();
	bool bReverse = false;
	if (DS2Hud::ReadBool(Pawn, TEXT("Reverse"), bReverse) && bReverse)
	{
		return FText::FromString(TEXT("R"));
	}
	double Gear = 0.0;
	if (DS2Hud::ReadNumber(Pawn, TEXT("Current Gear"), Gear))
	{
		return FText::AsNumber(FMath::RoundToInt(Gear));
	}
	return FText::GetEmpty();
}

float UDS2DriveHudWidget::GetCurrentLapSeconds() const
{
	const ADS2RaceGameState* GS = GetRaceState();
	const ADS2PlayerState* PS = GetLocalDS2PlayerState();
	if (!GS || !PS || GS->GetRaceStartServerTime() <= 0.0f || PS->HasFinishedRace()) return 0.0f;
	return FMath::Max(0.0f, GS->GetRaceElapsedSeconds() - PS->GetCurrentLapStartRaceTime());
}

// ======================================================== Pause

void UDS2PauseMenuWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	SetIsFocusable(true); // the controller focuses this widget so Esc / Back resume
}

void UDS2PauseMenuWidget::NativeConstruct()
{
	Super::NativeConstruct();
	DS2Glass::ApplyToScreen(this);
	if (Nav_Resume) Nav_Resume->OnClicked.AddUniqueDynamic(this, &UDS2PauseMenuWidget::Resume);
	if (Nav_Leave) Nav_Leave->OnClicked.AddUniqueDynamic(this, &UDS2PauseMenuWidget::OnLeaveClicked);
	if (Nav_Settings) Nav_Settings->OnClicked.AddUniqueDynamic(this, &UDS2PauseMenuWidget::OnSettingsClicked);
	if (Nav_Restart) Nav_Restart->OnClicked.AddUniqueDynamic(this, &UDS2PauseMenuWidget::OnRestartClicked);
	if (Nav_ReturnLobby) Nav_ReturnLobby->OnClicked.AddUniqueDynamic(this, &UDS2PauseMenuWidget::OnReturnLobbyClicked);
	if (Nav_Settings) Nav_Settings->SetVisibility(SettingsWidgetClass ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	IntroT = 0.0f;
	SetRenderOpacity(0.0f);
	RefreshInfo();
}

void UDS2PauseMenuWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (IntroT < 1.0f)
	{
		IntroT = FMath::Min(1.0f, IntroT + InDeltaTime / 0.2f);
		SetRenderOpacity(DS2Hud::EaseOut(IntroT));
	}
	RefreshTimer += InDeltaTime;
	if (RefreshTimer > 0.5f)
	{
		RefreshTimer = 0.0f;
		RefreshInfo();
	}
	if (const ADS2RaceGameState* GS = GetRaceState())
	{
		DS2Hud::SetText(Txt_RaceClock, FormatRaceTime(GS->GetRaceElapsedSeconds()));
	}
}

void UDS2PauseMenuWidget::RefreshInfo()
{
	const FText Track = GetTrackDisplayName();
	DS2Hud::SetText(Txt_TrackName, Track.IsEmpty() ? FString(TEXT("DRIFT SYNDICATE 2")) : Track.ToString().ToUpper());

	const bool bOnline = IsOnlineSession();
	const bool bHost = IsLocalHost();
	FString Info;
	if (!bOnline) Info = TEXT("OFFLINE  ·  THE RACE KEEPS RUNNING");
	else if (bHost) Info = TEXT("ONLINE  ·  YOU ARE THE HOST  ·  THE RACE KEEPS RUNNING");
	else Info = FString::Printf(TEXT("ONLINE  ·  PING %d MS  ·  THE RACE KEEPS RUNNING"), GetPingMs());
	DS2Hud::SetText(Txt_SessionInfo, Info);

	if (Nav_Leave)
	{
		Nav_Leave->SetLabel(bOnline && bHost ? LOCTEXT("EndSession", "END SESSION") : LOCTEXT("LeaveRace", "LEAVE RACE"));
		Nav_Leave->SetSubLabel(bOnline && bHost ? LOCTEXT("EndSub", "Returns every driver to the main menu") : LOCTEXT("LeaveSub", "Back to the main menu"));
	}
	// Restart: solo only. Return to lobby: the online host only. Clients get neither.
	if (Nav_Restart) Nav_Restart->SetVisibility(!bOnline ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	if (Nav_ReturnLobby) Nav_ReturnLobby->SetVisibility(bOnline && bHost ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	FillStandings(List_Standings);
}

void UDS2PauseMenuWidget::OnSettingsClicked()
{
	if (!SettingsWidgetClass) return;
	if (!SettingsWidget)
	{
		SettingsWidget = CreateWidget<UUserWidget>(GetOwningPlayer(), SettingsWidgetClass);
	}
	if (UDS2SettingsWidget* S = Cast<UDS2SettingsWidget>(SettingsWidget))
	{
		S->OnClosed.AddUniqueDynamic(this, &UDS2PauseMenuWidget::OnSettingsClosed);
		S->AddToViewport(60);
		S->SetKeyboardFocus();
		SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UDS2PauseMenuWidget::OnSettingsClosed()
{
	if (SettingsWidget) SettingsWidget->RemoveFromParent();
	SetVisibility(ESlateVisibility::Visible);
	SetKeyboardFocus();
}

void UDS2PauseMenuWidget::OnRestartClicked()
{
	if (IsOnlineSession()) return;
	if (ADS2RaceGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ADS2RaceGameMode>() : nullptr)
	{
		GM->RequestSoloRestart(GetOwningPlayer());
	}
}

void UDS2PauseMenuWidget::OnReturnLobbyClicked()
{
	// GetAuthGameMode is null on clients, so only the listen-server host can reach this.
	if (ADS2RaceGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ADS2RaceGameMode>() : nullptr)
	{
		GM->HostRequestReturnToLobby(GetOwningPlayer());
	}
}

FReply UDS2PauseMenuWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	if (Key == EKeys::Escape || Key == EKeys::Gamepad_Special_Right || Key == EKeys::Gamepad_FaceButton_Right || Key == EKeys::Android_Back)
	{
		Resume();
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

void UDS2PauseMenuWidget::OnLeaveClicked()
{
	LeaveToMainMenu();
}

void UDS2PauseMenuWidget::Resume()
{
	if (ADS2RacePlayerController* PC = Cast<ADS2RacePlayerController>(GetOwningPlayer()))
	{
		PC->SetPauseMenuOpen(false);
	}
}

bool UDS2PauseMenuWidget::IsLocalHost() const
{
	const ADS2PlayerState* PS = GetLocalDS2PlayerState();
	return PS && PS->IsHost();
}

bool UDS2PauseMenuWidget::IsOnlineSession() const
{
	return GetWorld() && GetWorld()->GetNetMode() != NM_Standalone;
}

int32 UDS2PauseMenuWidget::GetPingMs() const
{
	const ADS2PlayerState* PS = GetLocalDS2PlayerState();
	return (PS && GetWorld() && GetWorld()->GetNetMode() == NM_Client) ? FMath::RoundToInt(PS->GetPingInMilliseconds()) : 0;
}

// ======================================================== Results

void UDS2ResultsWidget::NativeConstruct()
{
	Super::NativeConstruct();
	DS2Glass::ApplyToScreen(this);
	if (Nav_Leave) Nav_Leave->OnClicked.AddUniqueDynamic(this, &UDS2ResultsWidget::OnLeave);
	IntroT = 0.0f;
	SetRenderOpacity(0.0f);
	RefreshResults();
}

void UDS2ResultsWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (IntroT < 1.0f)
	{
		IntroT = FMath::Min(1.0f, IntroT + InDeltaTime / 0.35f);
		SetRenderOpacity(DS2Hud::EaseOut(IntroT));
	}
	RefreshTimer += InDeltaTime;
	if (RefreshTimer > 0.5f)
	{
		RefreshTimer = 0.0f;
		RefreshResults();
	}
	if (const ADS2RaceGameState* GS = GetRaceState())
	{
		const int32 Secs = FMath::CeilToInt(GS->GetResultsRemaining());
		DS2Hud::SetText(Txt_Return, Secs > 0
			? FText::Format((GetWorld() && GetWorld()->GetNetMode() == NM_Standalone) ? LOCTEXT("ReturnMenu", "RETURNING TO MENU IN {0}") : LOCTEXT("Return", "RETURNING TO LOBBY IN {0}"), FText::AsNumber(Secs))
			: LOCTEXT("ReturnNow", "RETURNING"));
	}
}

void UDS2ResultsWidget::RefreshResults()
{
	const FText Track = GetTrackDisplayName();
	DS2Hud::SetText(Txt_TrackName, Track.IsEmpty() ? FString(TEXT("DRIFT SYNDICATE 2")) : Track.ToString().ToUpper());

	const ADS2RaceGameState* GS = GetRaceState();
	const ADS2PlayerState* PS = GetLocalDS2PlayerState();
	const bool bTimed = GS && GS->GetTotalLaps() > 0;
	if (PS && GS && GS->IsTimedEvent())
	{
		const FText Diff = UDS2TimedEventCatalog::GetDifficultyLabel(GS->GetEventDifficulty());
		if (GS->GetTimedOutcome() == EDS2TimedOutcome::Finished)
		{
			DS2Hud::SetText(Txt_Headline, LOCTEXT("TimedWin", "TIME ATTACK COMPLETE"));
			DS2Hud::SetText(Txt_SubHeadline, FText::Format(LOCTEXT("TimedWinSub", "{0}  ·  TIME {1}  ·  {2} S LEFT ON THE CLOCK"),
				Diff, FormatRaceTime(PS->GetFinishTimeSeconds()), FText::FromString(FString::Printf(TEXT("%.2f"), GS->GetTimeRemaining()))));
		}
		else if (GS->GetTimedOutcome() == EDS2TimedOutcome::TimeExpired)
		{
			DS2Hud::SetText(Txt_Headline, LOCTEXT("TimedFail", "TIME UP"));
			DS2Hud::SetText(Txt_SubHeadline, FText::Format(LOCTEXT("TimedFailSub", "{0}  ·  {1} OF {2} CHECKPOINTS  ·  0.00 S LEFT"),
				Diff, FText::AsNumber(GS->GetCheckpointsCleared()), FText::AsNumber(GS->GetCheckpointsTotal())));
		}
	}
	else if (PS && GS)
	{
		const int32 Drivers = GS->PlayerArray.Num();
		if (PS->HasFinishedRace() && PS->GetRacePosition() > 0)
		{
			DS2Hud::SetText(Txt_Headline, FText::Format(LOCTEXT("Finished", "YOU FINISHED {0}"), FText::FromString(FormatOrdinal(PS->GetRacePosition()).ToString().ToUpper())));
			DS2Hud::SetText(Txt_SubHeadline, FText::Format(LOCTEXT("FinishedSub", "OF {0}  ·  {1}  ·  DRIFT {2}"),
				FText::AsNumber(Drivers), FormatRaceTime(PS->GetFinishTimeSeconds()), FText::AsNumber(PS->GetDriftScore())));
		}
		else
		{
			DS2Hud::SetText(Txt_Headline, bTimed ? LOCTEXT("DNF", "DID NOT FINISH") : LOCTEXT("SessionOver", "SESSION COMPLETE"));
			DS2Hud::SetText(Txt_SubHeadline, FText::Format(LOCTEXT("DnfSub", "POSITION {0} OF {1}  ·  DRIFT {2}"),
				FText::AsNumber(FMath::Max(1, PS->GetRacePosition())), FText::AsNumber(Drivers), FText::AsNumber(PS->GetDriftScore())));
		}
	}
	FillStandings(List_Results);

	// Credits: read-only view of what UDS2PlayerProfileSubsystem paid for THIS race (it reports in EndRace).
	if (Txt_Reward)
	{
		const UDS2PlayerProfileSubsystem* Profile = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2PlayerProfileSubsystem>() : nullptr;
		const FDS2RaceRewardBreakdown Reward = Profile ? Profile->GetLastRaceReward() : FDS2RaceRewardBreakdown();
		const FName ThisEvent = (GS && !GS->GetEventId().IsNone()) ? GS->GetEventId() : (GS ? ADS2RaceGameMode::MakeCircuitEventId(GS->GetActiveTrackId()) : NAME_None);
		const bool bThisRace = GS && Reward.EventId == ThisEvent;
		FText RewardText;
		if (GetWorld() && GetWorld()->GetNetMode() != NM_Standalone)
		{
			RewardText = LOCTEXT("RewardOnline", "ONLINE RACE  ·  NO CREDITS");
		}
		else if (Profile && bThisRace && Reward.Result == EDS2RewardResult::Awarded)
		{
			RewardText = Reward.FirstCompletionBonus > 0
				? FText::Format(LOCTEXT("RewardBonus", "+{0} CR  (INCL. {1} FIRST-CLEAR BONUS)  ·  BALANCE {2} CR"), FText::AsNumber(Reward.TotalCredits), FText::AsNumber(Reward.FirstCompletionBonus), FText::AsNumber(Profile->GetCredits()))
				: FText::Format(LOCTEXT("RewardPlain", "+{0} CR  ·  BALANCE {1} CR"), FText::AsNumber(Reward.TotalCredits), FText::AsNumber(Profile->GetCredits()));
		}
		else if (Profile && bThisRace)
		{
			RewardText = (GS && GS->IsTimedEvent())
				? LOCTEXT("RewardNoneTimed", "NO CREDITS  ·  BEAT THE CLOCK TO EARN CREDITS")
				: LOCTEXT("RewardNone", "NO CREDITS  ·  FINISH THE RACE TO EARN CREDITS");
		}
		DS2Hud::SetText(Txt_Reward, RewardText);
		Txt_Reward->SetVisibility(RewardText.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);

		// Personal record (saved in the profile by AwardRaceCredits).
		if (Txt_Record)
		{
			FText RecordText;
			FDS2EventRecord Rec;
			if (Profile && GS && GS->GetRacePhase() == EDS2RacePhase::Results && GetWorld() && GetWorld()->GetNetMode() == NM_Standalone
				&& Profile->GetEventRecord(ThisEvent, Rec) && Rec.BestTimeSeconds > 0.0f)
			{
				RecordText = (bThisRace && Reward.bNewBestTime)
					? FText::Format(LOCTEXT("NewRecord", "NEW PERSONAL RECORD  ·  {0}"), FormatRaceTime(Rec.BestTimeSeconds))
					: FText::Format(LOCTEXT("OldRecord", "PERSONAL RECORD  ·  {0}  ·  COMPLETED {1}x"), FormatRaceTime(Rec.BestTimeSeconds), FText::AsNumber(Rec.TimesCompleted));
			}
			DS2Hud::SetText(Txt_Record, RecordText);
			Txt_Record->SetVisibility(RecordText.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
		}
	}
}

void UDS2ResultsWidget::OnLeave()
{
	LeaveToMainMenu();
}

#undef LOCTEXT_NAMESPACE
