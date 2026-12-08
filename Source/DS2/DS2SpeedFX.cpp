#include "DS2SpeedFX.h"

#include "Camera/CameraComponent.h"
#include "Engine/PostProcessVolume.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "DS2FrontEndWidgets.h" // UDS2SettingsSubsystem (Off / Low / High)
#include "Rendering/DrawElements.h"
#include "RHI.h"
#include "UnrealClient.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

DEFINE_LOG_CATEGORY_STATIC(LogDS2SpeedFX, Log, All);

UDS2SpeedFXSettings::UDS2SpeedFXSettings()
{
	// Low: no motion blur at all (Android default). High: a light, speed-scaled blur.
	Low.MaxVignette = 0.45f; Low.MaxExtraFov = 7.0f;  Low.MaxMotionBlur = 0.0f;  Low.MaxStreakOpacity = 0.6f;  Low.StreakCount = 18;
	High.MaxVignette = 0.7f;  High.MaxExtraFov = 11.0f; High.MaxMotionBlur = 0.25f; High.MaxStreakOpacity = 0.9f; High.StreakCount = 32;
}

// ---------------------------------------------------------------------------------------------- streaks

int32 UDS2SpeedStreaksWidget::NativePaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& Cull,
	FSlateWindowElementList& Out, int32 LayerId, const FWidgetStyle& Style, bool bParentEnabled) const
{
	const int32 Layer = Super::NativePaint(Args, G, Cull, Out, LayerId, Style, bParentEnabled);
	if (Intensity <= 0.01f) return Layer;

	const FVector2D Size = G.GetLocalSize();
	const FVector2D C = Size * 0.5;
	const float T = GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.0f;
	for (int32 i = 0; i < StreakCount; ++i)
	{
		// Fixed pseudo-random lane per streak; half on the left edge, half on the right, within +-45 deg of horizontal.
		const float R1 = FMath::Frac(FMath::Sin(i * 12.9898f) * 43758.5453f);
		const float R2 = FMath::Frac(FMath::Sin(i * 78.233f) * 12543.123f);
		const float Angle = FMath::DegreesToRadians((i % 2 ? 180.0f : 0.0f) + (R1 - 0.5f) * 90.0f);
		const FVector2D Dir(FMath::Cos(Angle), FMath::Sin(Angle));
		// Flow outwards from the inner radius to just past the screen edge, faster with speed.
		const float Phase = FMath::Frac(R2 + T * ScrollSpeed * (0.4f + Intensity) * (0.7f + 0.6f * R1));
		const float R = FMath::Lerp(InnerRadius, 1.1f, Phase);
		const float Len = (0.08f + 0.2f * Intensity) * (0.6f + 0.8f * R2);
		const FVector2D A = C + Dir * C * R;
		const FVector2D B = C + Dir * C * (R + Len);
		const float Alpha = Intensity * FMath::Sin(Phase * PI); // fade in and out along the path
		TArray<FVector2D> Pts{ A, B };
		FSlateDrawElement::MakeLines(Out, Layer + 1, G.ToPaintGeometry(), Pts, ESlateDrawEffect::None,
			FLinearColor(1.0f, 1.0f, 1.0f, Alpha), true, Thickness * (0.6f + 0.4f * R1));
	}
	return Layer + 1;
}

// ---------------------------------------------------------------------------------------------- component

UDS2SpeedFXComponent::UDS2SpeedFXComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	// After vehicles and DriftMaster's camera have moved this frame, so the FOV we add sits on top of theirs.
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	SetIsReplicatedByDefault(false);
}

void UDS2SpeedFXComponent::BeginPlay()
{
	Super::BeginPlay();
	APlayerController* PC = Cast<APlayerController>(GetOwner());
	if (!PC || !PC->IsLocalController())
	{
		SetComponentTickEnabled(false); // owning client only
		return;
	}
	// Our own unbound post-process volume: vignette / motion blur overrides only, nothing else is touched.
	FActorSpawnParameters P;
	P.ObjectFlags |= RF_Transient;
	Volume = GetWorld()->SpawnActor<APostProcessVolume>(P);
	if (Volume)
	{
		Volume->bUnbound = true;
		Volume->Priority = 100.0f;
		Volume->BlendWeight = 1.0f;
		Volume->Settings.bOverride_VignetteIntensity = true;
		Volume->Settings.bOverride_MotionBlurAmount = true;
	}
	Streaks = CreateWidget<UDS2SpeedStreaksWidget>(PC, UDS2SpeedStreaksWidget::StaticClass());
	if (Streaks)
	{
		Streaks->SetVisibility(ESlateVisibility::HitTestInvisible);
		Streaks->AddToViewport(-10); // under the HUD
	}
	SampleStart = FirstSampleStart = FPlatformTime::Seconds();
}

void UDS2SpeedFXComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	RestoreCamera();
	if (Streaks) Streaks->RemoveFromParent();
	if (Volume) Volume->Destroy();
	Super::EndPlay(Reason);
}

void UDS2SpeedFXComponent::RestoreCamera()
{
	if (UCameraComponent* Cam = Camera.Get())
	{
		if (LastAppliedFov > 0.0f && FMath::IsNearlyEqual(Cam->FieldOfView, LastAppliedFov)) Cam->SetFieldOfView(BaseFov);
	}
	Camera.Reset();
	LastAppliedFov = -1.0f;
}

void UDS2SpeedFXComponent::ResetForNewPawn(APawn* Pawn)
{
	// New car (spawn / respawn): start from zero effect so nothing jumps.
	RestoreCamera();
	Speed01 = 0.0f;
	Drift01 = 0.0f;
	LastPawn = Pawn;
	if (!Pawn) return;
	TArray<UCameraComponent*> Cams;
	Pawn->GetComponents(Cams);
	for (UCameraComponent* Cam : Cams)
	{
		if (Cam->IsActive()) { Camera = Cam; break; }
	}
	if (!Camera.IsValid() && Cams.Num() > 0) Camera = Cams[0];
	if (Camera.IsValid()) BaseFov = Camera->FieldOfView;
}

void UDS2SpeedFXComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const APlayerController* PC = Cast<APlayerController>(GetOwner());
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (Pawn != LastPawn.Get()) ResetForNewPawn(Pawn);

	// User level: 0 Off, 1 Low, 2 High. -DS2SpeedFX=N overrides it (verification runs: effects on vs off).
	int32 Level = 2;
	if (const UDS2SettingsSubsystem* S = GetWorld()->GetGameInstance()->GetSubsystem<UDS2SettingsSubsystem>()) Level = S->GetSpeedEffectsLevel();
#if !UE_BUILD_SHIPPING
	FParse::Value(FCommandLine::Get(), TEXT("DS2SpeedFX="), Level);
	// -DS2SpeedFXAB: alternate Off / High every 10 s sample window, so one run gives interleaved on/off frame times.
	const bool bAB = FParse::Param(FCommandLine::Get(), TEXT("DS2SpeedFXAB"));
	if (bAB) Level = (FMath::FloorToInt((FPlatformTime::Seconds() - FirstSampleStart) / 10.0) % 2) ? 2 : 0;
#endif
	Level = FMath::Clamp(Level, 0, 2);
	const UDS2SpeedFXSettings* Cfg = GetDefault<UDS2SpeedFXSettings>();
	FDS2SpeedFXLevel L = Level >= 2 ? Cfg->High : Cfg->Low;
	if (Level <= 0) L = FDS2SpeedFXLevel{ 0.0f, 0.0f, 0.0f, 0.0f, 0 };
#if PLATFORM_ANDROID || PLATFORM_IOS
	L.MaxMotionBlur = 0.0f; // never on mobile
#endif

	// One normalised, smoothed speed value drives everything.
	const float Kmh = Pawn ? Pawn->GetVelocity().Size() * 0.036f : 0.0f;
	const float Target = FMath::Clamp((Kmh - Cfg->StartSpeedKmh) / FMath::Max(1.0f, Cfg->FullEffectSpeedKmh - Cfg->StartSpeedKmh), 0.0f, 1.0f);
	Speed01 = FMath::FInterpTo(Speed01, Target, DeltaTime, Target > Speed01 ? Cfg->RiseInterpSpeed : Cfg->FallInterpSpeed);
	const float E = FMath::SmoothStep(0.0f, 1.0f, Speed01); // gentle start and finish

	// Drift amount from slip angle (velocity direction vs car heading), only when actually moving.
	float SlipDeg = 0.0f;
	if (Pawn && Kmh > 30.0f)
	{
		const float Dot = FVector::DotProduct(Pawn->GetVelocity().GetSafeNormal2D(), Pawn->GetActorForwardVector().GetSafeNormal2D());
		SlipDeg = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FMath::Abs(Dot), 0.0f, 1.0f)));
	}
	const float DriftTarget = FMath::Clamp((SlipDeg - Cfg->DriftStartSlipDeg) / FMath::Max(1.0f, Cfg->DriftFullSlipDeg - Cfg->DriftStartSlipDeg), 0.0f, 1.0f);
	Drift01 = FMath::FInterpTo(Drift01, DriftTarget, DeltaTime, Cfg->DriftInterpSpeed);

	if (Volume)
	{
		// Drift pulse: a sine "breath" on the vignette, only while sliding. Edges only (UE vignette is radial).
		const float PulseScale = Level >= 2 ? 1.0f : (Level == 1 ? 0.6f : 0.0f);
		const float Pulse = 0.5f + 0.5f * FMath::Sin(GetWorld()->GetTimeSeconds() * 2.0f * PI * Cfg->DriftPulseHz);
		Volume->Settings.VignetteIntensity = L.MaxVignette * E + Cfg->DriftPulseVignette * PulseScale * Drift01 * Pulse;
		Volume->Settings.MotionBlurAmount = L.MaxMotionBlur * E;
		Volume->Settings.bOverride_MotionBlurAmount = L.MaxMotionBlur > 0.0f;
		Volume->bEnabled = Level > 0;
	}
	if (UCameraComponent* Cam = Camera.Get())
	{
		// If DriftMaster changed the FOV since our last write, that value is the new base.
		if (!FMath::IsNearlyEqual(Cam->FieldOfView, LastAppliedFov)) BaseFov = Cam->FieldOfView;
		LastAppliedFov = BaseFov + L.MaxExtraFov * E;
		Cam->SetFieldOfView(LastAppliedFov);
	}
	if (Streaks)
	{
		Streaks->Intensity = L.MaxStreakOpacity * E;
		Streaks->StreakCount = L.StreakCount;
		Streaks->ScrollSpeed = Cfg->StreakScrollSpeed;
		Streaks->InnerRadius = Cfg->StreakInnerRadius;
		Streaks->Thickness = Cfg->StreakThickness;
	}

#if !UE_BUILD_SHIPPING
	// Verification shots (-DS2SpeedFXShots): one screenshot each at low / medium / high speed and in a hard drift.
	if (Pawn && Level == 2 && E > 0.0f && FParse::Param(FCommandLine::Get(), TEXT("DS2SpeedFXShots")))
	{
		const FVector V = Pawn->GetVelocity();
		const float Slip = Kmh > 40.0f ? FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(V.GetSafeNormal2D(), Pawn->GetActorForwardVector().GetSafeNormal2D()), -1.0f, 1.0f))) : 0.0f;
		const TCHAR* Shot = nullptr;
		if (!(ShotsTaken & 1) && Kmh > 40 && Kmh < 55) { ShotsTaken |= 1; Shot = TEXT("low"); }
		else if (!(ShotsTaken & 2) && Kmh > 70 && Kmh < 85) { ShotsTaken |= 2; Shot = TEXT("medium"); }
		else if (!(ShotsTaken & 4) && Kmh > 105) { ShotsTaken |= 4; Shot = TEXT("high"); }
		else if (!(ShotsTaken & 8) && Slip > 25.0f && Kmh > 60) { ShotsTaken |= 8; Shot = TEXT("drift"); }
		if (Shot)
		{
			FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("DS2SpeedFX_L%d_%s"), Level, Shot), true, false);
			UE_LOG(LogDS2SpeedFX, Log, TEXT("SPEEDFX shot '%s' level %d at %.0f km/h, slip %.0f deg, effect %.2f, FOV %.1f"), Shot, Level, Kmh, Slip, E, LastAppliedFov);
		}
	}
	// Frame-time evidence: game frame time and GPU time per effect level, cumulative since start (compare level 0 vs 2).
	FrameAcc[Level] += DeltaTime * 1000.0;
	GpuAcc[Level] += FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles());
	++Frames[Level];
	if (FPlatformTime::Seconds() - SampleStart >= 10.0)
	{
		SampleStart = FPlatformTime::Seconds();
		for (int32 Lv = 0; Lv < 3; ++Lv)
		{
			if (Frames[Lv] > 0)
				UE_LOG(LogDS2SpeedFX, Log, TEXT("SPEEDFX timing level %d: avg frame %.2f ms, GPU %.2f ms over %d frames"), Lv, FrameAcc[Lv] / Frames[Lv], GpuAcc[Lv] / Frames[Lv], Frames[Lv]);
		}
		UE_LOG(LogDS2SpeedFX, Log, TEXT("SPEEDFX now level %d: %.0f km/h, effect %.2f, drift %.2f, FOV %.1f (base %.1f)"), Level, Kmh, E, Drift01, LastAppliedFov, BaseFov);
	}
#endif
}
