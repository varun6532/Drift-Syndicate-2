#include "DS2RaceGameMode.h"

#include "Components/PrimitiveComponent.h"
#include "DS2CatalogSubsystem.h"
#include "DS2DriftScoreComponent.h"
#include "DS2OnlineSubsystem.h"
#include "DS2PlayerProfileSubsystem.h"
#include "DS2PlayerState.h"
#include "DS2RaceCheckpoint.h"
#include "DS2RaceGameState.h"
#include "DS2RacePlayerController.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerStart.h"
#include "AIController.h"
#include "Components/SplineComponent.h"
#include "Misc/FileHelper.h"
#include "UObject/UObjectIterator.h"
#include "Engine/TargetPoint.h"
#include "HAL/IConsoleManager.h"
#include "DS2TougeStage.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "StaticMeshResources.h"
#include "Rendering/PositionVertexBuffer.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "TimerManager.h"
#include "UObject/UnrealType.h"

DEFINE_LOG_CATEGORY_STATIC(LogDS2Race, Log, All);

ADS2RaceGameMode::ADS2RaceGameMode()
{
	bUseSeamlessTravel = true;
	PrimaryActorTick.bCanEverTick = true;
	GameStateClass = ADS2RaceGameState::StaticClass();
	PlayerStateClass = ADS2PlayerState::StaticClass();
	PlayerControllerClass = ADS2RacePlayerController::StaticClass();

	// Fallback only; GetDefaultPawnClassForController resolves each player's locked vehicle.
	static ConstructorHelpers::FClassFinder<APawn> DefaultCarFinder(TEXT("/Game/DriftMaster/Blueprints/Demo_Cars/BP_TunerDemo"));
	if (DefaultCarFinder.Succeeded())
	{
		DefaultPawnClass = DefaultCarFinder.Class;
	}

	// DriftMaster's own AI car: its Blueprint sets Is AI? and drives the BP_AI_TrackSpline route itself.
	AIRacerClass = TSoftClassPtr<APawn>(FSoftObjectPath(TEXT("/Game/DriftMaster/Blueprints/Demo_Cars/BP_AI_DriftDemo.BP_AI_DriftDemo_C")));
}

// ============================================================ setup

void ADS2RaceGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	ParseSessionOptions(Options);

	const UDS2CatalogSubsystem* Catalog = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2CatalogSubsystem>() : nullptr;
	if (!Catalog)
	{
		return;
	}

	// 1) Track id passed by the lobby on the travel URL, validated against the catalog.
	ActiveTrackId = Catalog->NormalizeTrackIdString(UGameplayStatics::ParseOption(Options, TEXT("Track")));

	// 2) Otherwise, find the catalog track whose map is the one we just loaded (solo / direct launch).
	if (ActiveTrackId.IsNone())
	{
		const FString LoadedPackage = UWorld::RemovePIEPrefix(GetWorld() ? GetWorld()->GetOutermost()->GetName() : MapName);
		for (const FDS2TrackDefinition& Track : Catalog->GetAllTracks())
		{
			if (Track.GetMapPackagePath() == LoadedPackage)
			{
				ActiveTrackId = Track.TrackId;
				break;
			}
		}
	}

	FDS2TrackDefinition TrackDef;
	if (!ActiveTrackId.IsNone() && Catalog->FindTrackById(ActiveTrackId, TrackDef))
	{
		TotalLaps = FMath::Clamp(TrackDef.DefaultLaps, 1, 99);
	}
	const int32 UrlLaps = UGameplayStatics::GetIntOption(Options, TEXT("Laps"), 0);
	if (UrlLaps > 0)
	{
		TotalLaps = FMath::Clamp(UrlLaps, 1, 99);
	}
	ConfigureRaceMode(Options);
}

void ADS2RaceGameMode::ConfigureRaceMode(const FString& Options)
{
	RaceMode = EDS2RaceMode::Circuit;
	FString ModeOpt = UGameplayStatics::ParseOption(Options, TEXT("Mode"));
#if !UE_BUILD_SHIPPING
	// PIE cannot pass ?Mode= on a URL: -DS2Mode=Timed on the editor command line does the same for testing.
	if (ModeOpt.IsEmpty()) FParse::Value(FCommandLine::Get(), TEXT("DS2Mode="), ModeOpt);
#endif
	// Solo play defaults to Time Attack (no AI opponents any more); online sessions stay player-vs-player races.
	if (ModeOpt.IsEmpty() && (GetNetMode() == NM_Standalone || GetWorld()->IsPlayInEditor()))
	{
		ModeOpt = TEXT("Timed");
	}
	if (!ModeOpt.Equals(TEXT("Timed"), ESearchCase::IgnoreCase) && !ModeOpt.Equals(TEXT("TimedCheckpoint"), ESearchCase::IgnoreCase))
	{
		return;
	}
	const UDS2TimedEventCatalog* Timed = UDS2TimedEventCatalog::Get();
	const FDS2TimedTrackTuning* Track = Timed->FindTrack(ActiveTrackId);
	// PIE runs as a listen server even with one player; allow it there so Time Attack can be tested in editor.
	if (GetNetMode() != NM_Standalone && !GetWorld()->IsPlayInEditor())
	{
		UE_LOG(LogDS2Race, Warning, TEXT("Timed checkpoint events are single-player only: running a circuit race."));
		return;
	}
	if (!Track || !Timed->IsTrackEnabled(ActiveTrackId) || !Timed->FindDifficulty(EventDifficulty))
	{
		UE_LOG(LogDS2Race, Warning, TEXT("Track '%s' has no timed event for %s in DA_DS2TimedEvents: running a circuit race."),
			*ActiveTrackId.ToString(), *UDS2TimedEventCatalog::GetDifficultyLabel(EventDifficulty).ToString());
		return;
	}
	RaceMode = EDS2RaceMode::TimedCheckpoint;
	TotalLaps = Track->Laps;                 // fixed per event, so records stay comparable
	NumAIRequested = 0;                      // alone against the clock
	CountdownSeconds = Timed->CountdownSeconds;
	ResultsSeconds = Timed->ResultsSeconds;
	TimedWrongWayCmPerSecond = Timed->WrongWaySpeedKmh * 100000.0f / 3600.0f;
	UE_LOG(LogDS2Race, Log, TEXT("TIMED event '%s': %s, %d laps, %.0fs countdown."),
		*UDS2TimedEventCatalog::MakeEventId(ActiveTrackId, EventDifficulty).ToString(),
		*UDS2TimedEventCatalog::GetDifficultyLabel(EventDifficulty).ToString(), TotalLaps, CountdownSeconds);
}

void ADS2RaceGameMode::ParseSessionOptions(const FString& Options)
{
	// Solo races get DriftMaster AI opponents by default; online races only if the host asks.
	// AI opponents are switched off for now (decision 2026-12-08): DriftMaster's AI cannot drive the touge
	// routes reliably (overshoots hairpins). Races are human players only; ?AI= is ignored.
	NumAIRequested = 0;
	// Single-player reward context. ?Difficulty=Easy|Normal|Hard|Expert (default Normal).
	RaceInstanceId = FGuid::NewGuid();
	bRewardReported = false;
	const FString DifficultyOpt = UGameplayStatics::ParseOption(Options, TEXT("Difficulty"));
	EventDifficulty = EDS2EventDifficulty::Normal;
	UDS2TimedEventCatalog::ParseDifficulty(DifficultyOpt, EventDifficulty); // Easy | Medium (= Normal) | Hard | Expert
	// Test hook: -DS2AutopilotHumans lets DriftMaster's AI drive the human car too (unattended verification runs).
	bAutopilotHumans = FParse::Param(FCommandLine::Get(), TEXT("DS2AutopilotHumans")) || UGameplayStatics::HasOption(Options, TEXT("Autopilot"));
}

void ADS2RaceGameMode::InitGameState()
{
	Super::InitGameState();

	TArray<ADS2RaceCheckpoint*> Found;
	ADS2RaceCheckpoint::GatherOrdered(GetWorld(), Found);
	Checkpoints.Reset();
	for (ADS2RaceCheckpoint* CP : Found)
	{
		Checkpoints.Add(CP);
	}

	// Validate route: indices must be 0..N-1 with N >= 2. Otherwise this map is free-drive only.
	bool bValidRoute = Checkpoints.Num() >= 2;
	for (int32 i = 0; bValidRoute && i < Checkpoints.Num(); ++i)
	{
		bValidRoute = Checkpoints[i] && Checkpoints[i]->CheckpointIndex == i;
	}
	if (!bValidRoute && Checkpoints.Num() > 0)
	{
		UE_LOG(LogDS2Race, Error, TEXT("Race route invalid: %d checkpoints but indices are not 0..N-1. Running as free drive."), Checkpoints.Num());
	}
	if (!bValidRoute)
	{
		Checkpoints.Reset();
	}

	if (ADS2RaceGameState* RaceGS = GetGameState<ADS2RaceGameState>())
	{
		RaceGS->AuthSetActiveTrackId(ActiveTrackId);
		RaceGS->AuthConfigureRoute(Checkpoints.Num() > 0 ? TotalLaps : 0, Checkpoints.Num());
		RaceGS->AuthSetRacePhase(EDS2RacePhase::WaitingForPlayers);
		RaceGS->AuthConfigureEvent(RaceMode, EventDifficulty, RaceMode == EDS2RaceMode::TimedCheckpoint
			? UDS2TimedEventCatalog::MakeEventId(ActiveTrackId, EventDifficulty) : MakeCircuitEventId(ActiveTrackId));
	}
	UE_LOG(LogDS2Race, Log, TEXT("Race init: track '%s', %d laps, %d checkpoints."), *ActiveTrackId.ToString(), TotalLaps, Checkpoints.Num());
}

FString ADS2RaceGameMode::InitNewPlayer(APlayerController* NewPlayerController, const FUniqueNetIdRepl& UniqueId, const FString& Options, const FString& Portal)
{
	FString ErrorMessage = Super::InitNewPlayer(NewPlayerController, UniqueId, Options, Portal);

	if (ADS2PlayerState* PS = NewPlayerController ? NewPlayerController->GetPlayerState<ADS2PlayerState>() : nullptr)
	{
		const UDS2CatalogSubsystem* Catalog = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2CatalogSubsystem>() : nullptr;
		const UDS2OnlineSubsystem* OnlineSub = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2OnlineSubsystem>() : nullptr;

		const FString PlayerKey = UniqueId.IsValid() ? UniqueId->ToString() : FString::Printf(TEXT("Player_%d"), PS->GetPlayerId());
		PS->AuthSetPlayerUniqueKey(PlayerKey);

		if (!PS->IsVehicleLocked())
		{
			FName ValidVehicle = NAME_None;
			const FString RawVehicleOpt = UGameplayStatics::ParseOption(Options, TEXT("VehicleId"));
			if (Catalog && !RawVehicleOpt.IsEmpty())
			{
				ValidVehicle = Catalog->NormalizeVehicleIdString(RawVehicleOpt);
				if (!ValidVehicle.IsNone() && !Catalog->IsOwnableVehicleId(ValidVehicle))
				{
					UE_LOG(LogDS2Race, Warning, TEXT("DS2Security: ignoring non-ownable VehicleId '%s' on the join URL."), *RawVehicleOpt);
					ValidVehicle = NAME_None;
				}
			}
			if (ValidVehicle.IsNone() && OnlineSub)
			{
				OnlineSub->GetServerValidatedVehicle(PlayerKey, ValidVehicle);
			}
			if (ValidVehicle.IsNone() && GetNetMode() == NM_Standalone && OnlineSub && OnlineSub->HasValidSelectedVehicle())
			{
				ValidVehicle = OnlineSub->GetSelectedVehicleId();
			}
			if (ValidVehicle.IsNone() && Catalog)
			{
				ValidVehicle = Catalog->GetDefaultVehicleId();
			}
			PS->AuthSetInitialVehicle(ValidVehicle, true);
		}
		if (GetNetMode() == NM_Standalone && !PS->IsABot())
		{
			// Solo: the saved driver name (first-launch prompt) is the name on the timing screens.
			if (const UDS2PlayerProfileSubsystem* Profile = GetGameInstance()->GetSubsystem<UDS2PlayerProfileSubsystem>(); Profile && Profile->HasPlayerName())
			{
				PS->AuthSetDisplayName(Profile->GetPlayerName());
			}
		}
		if (PS->GetEffectiveDisplayName().IsEmpty() && OnlineSub)
		{
			PS->AuthSetDisplayName(OnlineSub->GetPlayerDisplayNickname());
		}
	}

	return ErrorMessage;
}

FName ADS2RaceGameMode::ResolveValidatedVehicleForController(AController* InController) const
{
	const UDS2CatalogSubsystem* Catalog = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2CatalogSubsystem>() : nullptr;
	const UDS2OnlineSubsystem* OnlineSub = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2OnlineSubsystem>() : nullptr;
	if (!Catalog)
	{
		return NAME_None;
	}

	if (const ADS2PlayerState* PS = InController ? InController->GetPlayerState<ADS2PlayerState>() : nullptr)
	{
		if (Catalog->IsValidVehicleId(PS->GetSelectedVehicleId()))
		{
			return PS->GetSelectedVehicleId();
		}
		FName CachedId = NAME_None;
		if (OnlineSub && OnlineSub->GetServerValidatedVehicle(PS->GetPlayerUniqueKey(), CachedId) && Catalog->IsValidVehicleId(CachedId))
		{
			return CachedId;
		}
	}

	if (GetNetMode() == NM_Standalone && OnlineSub && OnlineSub->HasValidSelectedVehicle())
	{
		return OnlineSub->GetSelectedVehicleId();
	}
	return Catalog->GetDefaultVehicleId();
}

UClass* ADS2RaceGameMode::GetDefaultPawnClassForController_Implementation(AController* InController)
{
	const UDS2CatalogSubsystem* Catalog = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2CatalogSubsystem>() : nullptr;
	const FName VehicleId = ResolveValidatedVehicleForController(InController);
	if (Catalog && !VehicleId.IsNone())
	{
		if (UClass* VehicleClass = Catalog->ResolveDriveableVehicleClass(VehicleId))
		{
			return VehicleClass;
		}
	}
	return Super::GetDefaultPawnClassForController_Implementation(InController);
}

AActor* ADS2RaceGameMode::ChoosePlayerStart_Implementation(AController* Player)
{
	// Route built from the AI spline: humans line up behind the AI opponents on the generated grid,
	// all facing the direction DriftMaster's AI drives.
	EnsureRoute();
	if (GridSpots.Num() > 0 && Player && Player->IsPlayerController())
	{
		const int32 SlotIdx = NumAIRequested + HumansPlaced;
		if (GridSpots.IsValidIndex(SlotIdx))
		{
			++HumansPlaced;
			return GridSpots[SlotIdx];
		}
	}

	TArray<AActor*> Starts;
	UGameplayStatics::GetAllActorsOfClass(this, APlayerStart::StaticClass(), Starts);
	if (Starts.IsEmpty())
	{
		return Super::ChoosePlayerStart_Implementation(Player);
	}

	// Grid order comes from PlayerStartTag "Grid1".."Grid8" (set in the Details panel).
	// Untagged starts fall back to name order, so existing maps keep working.
	auto GridNumber = [](const AActor* A) -> int32
	{
		const APlayerStart* PSt = Cast<APlayerStart>(A);
		const FString Tag = PSt ? PSt->PlayerStartTag.ToString() : FString();
		if (Tag.StartsWith(TEXT("Grid")))
		{
			return FCString::Atoi(*Tag.RightChop(4));
		}
		return 1000;
	};
	Starts.Sort([&GridNumber](const AActor& A, const AActor& B)
	{
		const int32 GA = GridNumber(&A), GB = GridNumber(&B);
		return GA != GB ? GA < GB : A.GetName() < B.GetName();
	});

	TArray<AActor*> ExistingPawns;
	UGameplayStatics::GetAllActorsOfClass(this, APawn::StaticClass(), ExistingPawns);
	auto MinSqDist = [&ExistingPawns](const AActor* Candidate) -> double
	{
		double MinSq = TNumericLimits<double>::Max();
		for (const AActor* P : ExistingPawns)
		{
			if (P) MinSq = FMath::Min(MinSq, FVector::DistSquared(Candidate->GetActorLocation(), P->GetActorLocation()));
		}
		return MinSq;
	};

	if (const ADS2PlayerState* PS = Player ? Player->GetPlayerState<ADS2PlayerState>() : nullptr)
	{
		const int32 SlotIdx = PS->GetLobbySlotIndex();
		if (Starts.IsValidIndex(SlotIdx) && MinSqDist(Starts[SlotIdx]) > FMath::Square(300.0))
		{
			return Starts[SlotIdx];
		}
	}

	AActor* Best = Starts[0];
	double BestClear = -1.0;
	for (AActor* Candidate : Starts)
	{
		const double Clear = MinSqDist(Candidate);
		if (Clear > BestClear) { BestClear = Clear; Best = Candidate; }
	}
	return Best;
}

void ADS2RaceGameMode::HandleSeamlessTravelPlayer(AController*& C)
{
	Super::HandleSeamlessTravelPlayer(C);
	if (C && !C->GetPawn())
	{
		RestartPlayer(C);
	}
	if (ADS2RacePlayerController* RacePC = Cast<ADS2RacePlayerController>(C))
	{
		RacePC->ClientPrepareForRace();
	}
}

void ADS2RaceGameMode::PostSeamlessTravel()
{
	Super::PostSeamlessTravel();
	// Phase stays WaitingForPlayers; Tick starts the countdown when everyone has a car.
}

void ADS2RaceGameMode::SetPlayerDefaults(APawn* PlayerPawn)
{
	Super::SetPlayerDefaults(PlayerPawn);
	if (!PlayerPawn)
	{
		return;
	}

	if (ADS2PlayerState* PS = PlayerPawn->GetPlayerState<ADS2PlayerState>())
	{
		// Fresh race progress for whoever just got a car before the race starts.
		const ADS2RaceGameState* GS = GetGameState<ADS2RaceGameState>();
		if (GS && (GS->GetRacePhase() == EDS2RacePhase::WaitingForPlayers || GS->GetRacePhase() == EDS2RacePhase::Countdown))
		{
			PS->AuthResetRaceProgress();
			// BP_AI_DriftDemo is the AI-flagged twin of the catalog "drift" car (same body and specs), so results show its real name.
			PS->AuthSetInitialVehicle(FName(TEXT("drift")), true);
		}
	}

	if (!PlayerPawn->FindComponentByClass<UDS2DriftScoreComponent>())
	{
		UDS2DriftScoreComponent* Scorer = NewObject<UDS2DriftScoreComponent>(PlayerPawn, TEXT("DS2DriftScore"));
		Scorer->RegisterComponent();
	}

	const ADS2RaceGameState* GS = GetGameState<ADS2RaceGameState>();
	if (GS && (GS->GetRacePhase() == EDS2RacePhase::WaitingForPlayers || GS->GetRacePhase() == EDS2RacePhase::Countdown))
	{
		// Freeze on the grid after the spawn transform settles.
		TWeakObjectPtr<APawn> WeakPawn(PlayerPawn);
		GetWorldTimerManager().SetTimerForNextTick([this, WeakPawn]()
		{
			if (WeakPawn.IsValid()) SetVehicleFrozen(WeakPawn.Get(), true);
		});
	}
}

// ============================================================ vehicle lock

bool ADS2RaceGameMode::AreDS2RaceRulesActive(const UObject* WorldContextObject)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
	// GameState exists on server and clients; GameMode only on the server.
	return World && World->GetGameState<ADS2RaceGameState>() != nullptr;
}

void ADS2RaceGameMode::EnforceLockedVehicle(APlayerController* PC, APawn* PossessedPawn)
{
	if (!PC || !PossessedPawn || !HasAuthority())
	{
		return;
	}
	const UDS2CatalogSubsystem* Catalog = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2CatalogSubsystem>() : nullptr;
	UClass* Expected = Catalog ? Catalog->ResolveDriveableVehicleClass(ResolveValidatedVehicleForController(PC)) : nullptr;
	if (!Expected || PossessedPawn->GetClass() == Expected)
	{
		return;
	}

	UE_LOG(LogDS2Race, Warning, TEXT("DS2Security: %s possessed %s but is locked to %s. Replacing."),
		*GetNameSafe(PC->PlayerState), *PossessedPawn->GetClass()->GetName(), *Expected->GetName());

	// DriftMaster's ServerChooseCar destroys the old car right after Possess, so defer one tick,
	// then put the correct car exactly where the illegal one was.
	TWeakObjectPtr<APlayerController> WeakPC(PC);
	TWeakObjectPtr<APawn> WeakPawn(PossessedPawn);
	GetWorldTimerManager().SetTimerForNextTick([this, WeakPC, WeakPawn]()
	{
		if (!WeakPC.IsValid())
		{
			return;
		}
		FTransform At = WeakPawn.IsValid() ? WeakPawn->GetActorTransform() : FTransform::Identity;
		At.SetScale3D(FVector::OneVector);
		At.AddToTranslation(FVector(0, 0, 50));
		if (WeakPawn.IsValid())
		{
			WeakPC->UnPossess();
			WeakPawn->Destroy();
		}
		RestartPlayerAtTransform(WeakPC.Get(), At);
	});
}

// ============================================================ lifecycle

void ADS2RaceGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	ADS2RaceGameState* GS = GetGameState<ADS2RaceGameState>();
	if (!GS)
	{
		return;
	}

	switch (GS->GetRacePhase())
	{
	case EDS2RacePhase::WaitingForPlayers:
		TryBeginCountdown();
		break;
	case EDS2RacePhase::Countdown:
		if (GS->GetCountdownRemaining() <= 0.0f)
		{
			StartRace();
		}
		break;
	case EDS2RacePhase::Racing:
		AnimateTimedGateVisuals(DeltaSeconds);
		UpdateRaceProgress();
		UpdatePositions();
		LogRaceStatus();
		CheckForRaceEnd();
		break;
	case EDS2RacePhase::Results:
		if (!bReturnScheduled && GS->GetResultsRemaining() <= 0.0f)
		{
			bReturnScheduled = true;
			ReturnToLobby();
		}
		break;
	default:
		break;
	}
}

void ADS2RaceGameMode::TryBeginCountdown()
{
	ADS2RaceGameState* GS = GetGameState<ADS2RaceGameState>();
	const float Now = GetWorld()->GetTimeSeconds();

	int32 Controllers = 0, WithCars = 0;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (APlayerController* PC = It->Get())
		{
			++Controllers;
			if (PC->GetPawn()) ++WithCars;
		}
	}
	if (Controllers == 0)
	{
		return;
	}
	if (FirstPlayerArrivedTime < 0.0f)
	{
		FirstPlayerArrivedTime = Now;
	}

	// AGameModeBase has no NumTravellingPlayers (that is AGameMode). With seamless travel a client's
	// controller is carried over before it finishes loading, and only gets its car after
	// HandleSeamlessTravelPlayer, so "every controller has a car" means everyone has arrived.
	const bool bEveryoneHere = WithCars == Controllers;
	const bool bTimedOut = (Now - FirstPlayerArrivedTime) > MaxWaitForPlayersSeconds && WithCars > 0;
	if (!bEveryoneHere && !bTimedOut)
	{
		return;
	}
	if (bTimedOut && !bEveryoneHere)
	{
		UE_LOG(LogDS2Race, Warning, TEXT("Starting without %d still-loading player(s) after %.0fs."), Controllers - WithCars, MaxWaitForPlayersSeconds);
	}

	EnsureRoute();
	if (Checkpoints.Num() > 0 && !bAISpawned)
	{
		bAISpawned = true;
		SpawnAIRacers();
	}

	if (Checkpoints.Num() == 0)
	{
		// No route in this map: let people drive, but never invent laps or positions.
		SetAllVehiclesFrozen(false);
		GS->AuthSetRacePhase(EDS2RacePhase::FreeDrive);
		return;
	}
	if (RaceMode == EDS2RaceMode::TimedCheckpoint)
	{
		GS->AuthConfigureEvent(RaceMode, EventDifficulty, UDS2TimedEventCatalog::MakeEventId(ActiveTrackId, EventDifficulty));
		if (!ConfigureTimedClock())
		{
			// Never fake a clock: without a measurable route the run falls back to a normal (solo) circuit race.
			RaceMode = EDS2RaceMode::Circuit;
			GS->AuthConfigureEvent(RaceMode, EventDifficulty, MakeCircuitEventId(ActiveTrackId));
		}
	}
	GS->AuthBeginCountdown(CountdownSeconds);
}

void ADS2RaceGameMode::StartRace()
{
	ADS2RaceGameState* GS = GetGameState<ADS2RaceGameState>();
	GS->AuthStartRace();
	for (APlayerState* BasePS : GS->PlayerArray)
	{
		if (ADS2PlayerState* PS = Cast<ADS2PlayerState>(BasePS))
		{
			// Grid sits just past the start/finish gate (index 0), so the first target is gate 1.
			PS->AuthSetRaceProgress(1, 1);
		}
	}
	SetAllVehiclesFrozen(false);
	if (RaceMode == EDS2RaceMode::TimedCheckpoint)
	{
		TimedClock.Start(GetRaceTimeNow());
		TimedGatesInside.Reset();
		GS->AuthSetTimedClock(TimedClock.GetDeadline(), 0, TimedClock.GetTotalGatesToClear());
		UE_LOG(LogDS2Race, Log, TEXT("TIMED: GO with %.1fs on the clock."), TimedClock.GetRemaining(GetRaceTimeNow()));
	}
	if (bAutopilotHumans)
	{
		// Verification runs only: hand the human cars to DriftMaster's own AI driver.
		for (APlayerState* BasePS : GS->PlayerArray)
		{
			if (BasePS && !BasePS->IsABot() && BasePS->GetPawn())
			{
				SetBlueprintBool(BasePS->GetPawn(), TEXT("Is AI?"), true);
				UE_LOG(LogDS2Race, Warning, TEXT("Autopilot: %s is driven by DriftMaster AI for this run."), *BasePS->GetPlayerName());
			}
		}
	}
	UpdatePositions();
	if (UDS2OnlineSubsystem* OnlineSub = GetGameInstance()->GetSubsystem<UDS2OnlineSubsystem>())
	{
		const UDS2CatalogSubsystem* Catalog = GetGameInstance()->GetSubsystem<UDS2CatalogSubsystem>();
		FDS2TrackDefinition Def;
		const FString TrackName = (Catalog && Catalog->FindTrackById(ActiveTrackId, Def)) ? Def.DisplayName.ToString() : ActiveTrackId.ToString();
		OnlineSub->UpdateLobbySessionMetadata(TrackName, TEXT("InRace"), GS->PlayerArray.Num());
	}
	UE_LOG(LogDS2Race, Log, TEXT("GREEN: race started with %d players."), GS->PlayerArray.Num());
	LogGridSpawnCheck(); // cars sat on the grid through the countdown: a spawn pop shows up as a slot offset
}

float ADS2RaceGameMode::GetRaceTimeNow() const
{
	const ADS2RaceGameState* GS = GetGameState<ADS2RaceGameState>();
	return GS ? GS->GetRaceElapsedSeconds() : 0.0f;
}

int32 ADS2RaceGameMode::ComputeCompletedGates(int32 CurrentLap, int32 NextCheckpointIndex, int32 NumCheckpoints)
{
	if (NumCheckpoints <= 0 || CurrentLap <= 0)
	{
		return 0;
	}
	// Gates passed on this lap: next=1 -> 0 passed (just the line), next=0 -> all but the line.
	const int32 PassedThisLap = NextCheckpointIndex == 0 ? NumCheckpoints - 1 : NextCheckpointIndex - 1;
	return (CurrentLap - 1) * NumCheckpoints + PassedThisLap;
}

void ADS2RaceGameMode::UpdateRaceProgress()
{
	if (RaceMode == EDS2RaceMode::TimedCheckpoint)
	{
		UpdateTimedProgress();
		return;
	}
	const int32 N = Checkpoints.Num();
	const ADS2RaceGameState* RaceGS = GetGameState<ADS2RaceGameState>();
	// Every racer: human PlayerControllers and AI controllers both own an ADS2PlayerState.
	for (APlayerState* BasePS : RaceGS->PlayerArray)
	{
		ADS2PlayerState* PS = Cast<ADS2PlayerState>(BasePS);
		APawn* Pawn = PS ? PS->GetPawn() : nullptr;
		if (!PS || !Pawn || PS->HasFinishedRace())
		{
			continue;
		}

		const int32 Next = PS->GetNextCheckpointIndex();
		if (!Checkpoints.IsValidIndex(Next) || !Checkpoints[Next]->ContainsPoint(Pawn->GetActorLocation()))
		{
			continue;
		}

		const float Now = GetRaceTimeNow();
		if (Next == 0)
		{
			// Crossed start/finish: a lap is complete.
			UE_LOG(LogDS2Race, Log, TEXT("LAP: %s%s completed lap %d/%d in %.3fs"), *PS->GetEffectiveDisplayName(),
				PS->IsABot() ? TEXT(" [AI]") : TEXT(""), PS->GetCurrentLap(), TotalLaps, Now - PS->GetCurrentLapStartRaceTime());
			PS->AuthCompleteLap(Now - PS->GetCurrentLapStartRaceTime(), Now);
			if (PS->GetCurrentLap() >= TotalLaps)
			{
				PS->AuthSetRaceProgress(PS->GetCurrentLap(), 0);
				PS->AuthFinishRace(Now);
				if (FirstFinishTime < 0.0f) FirstFinishTime = Now;
				if (!PS->IsABot())
				{
					if (FirstHumanFinishTime < 0.0f) FirstHumanFinishTime = Now;
					LastHumanFinishTime = Now;
				}
				UE_LOG(LogDS2Race, Log, TEXT("%s finished in %.3fs"), *PS->GetEffectiveDisplayName(), Now);
			}
			else
			{
				PS->AuthSetRaceProgress(PS->GetCurrentLap() + 1, 1 % N);
			}
		}
		else
		{
			PS->AuthSetRaceProgress(PS->GetCurrentLap(), (Next + 1) % N);
		}
	}
}

void ADS2RaceGameMode::UpdatePositions()
{
	struct FEntry { ADS2PlayerState* PS; int32 Gates; double DistToNext; };
	TArray<FEntry> Entries;
	const int32 N = Checkpoints.Num();

	ADS2RaceGameState* GS = GetGameState<ADS2RaceGameState>();
	for (APlayerState* BasePS : GS->PlayerArray)
	{
		ADS2PlayerState* PS = Cast<ADS2PlayerState>(BasePS);
		if (!PS) continue;
		const APawn* Pawn = PS->GetPawn();
		double Dist = TNumericLimits<double>::Max();
		if (Pawn && Checkpoints.IsValidIndex(PS->GetNextCheckpointIndex()))
		{
			Dist = FVector::Dist(Pawn->GetActorLocation(), Checkpoints[PS->GetNextCheckpointIndex()]->GetActorLocation());
		}
		Entries.Add({ PS, ComputeCompletedGates(PS->GetCurrentLap(), PS->GetNextCheckpointIndex(), N), Dist });
	}

	Entries.Sort([](const FEntry& A, const FEntry& B)
	{
		if (A.PS->HasFinishedRace() != B.PS->HasFinishedRace()) return A.PS->HasFinishedRace();
		if (A.PS->HasFinishedRace()) return A.PS->GetFinishTimeSeconds() < B.PS->GetFinishTimeSeconds();
		if (A.Gates != B.Gates) return A.Gates > B.Gates;
		return A.DistToNext < B.DistToNext;
	});
	for (int32 i = 0; i < Entries.Num(); ++i)
	{
		Entries[i].PS->AuthSetRacePosition(i + 1);
	}
}

void ADS2RaceGameMode::CheckForRaceEnd()
{
	if (RaceMode == EDS2RaceMode::TimedCheckpoint)
	{
		// The clock ends a timed run (finish or expiry). If the driver left, close it as expired.
		if (!bTimedRunEnded && !FindLocalHumanPlayerState())
		{
			TimedClock.UpdateExpiry(TNumericLimits<float>::Max());
			EndTimedRun();
		}
		return;
	}
	const ADS2RaceGameState* GS = GetGameState<ADS2RaceGameState>();
	bool bAllFinished = GS->PlayerArray.Num() > 0;
	bool bAllHumansFinished = true;
	bool bAnyHuman = false;
	for (APlayerState* BasePS : GS->PlayerArray)
	{
		const ADS2PlayerState* PS = Cast<ADS2PlayerState>(BasePS);
		if (!PS) continue;
		if (!PS->IsABot()) bAnyHuman = true;
		if (!PS->HasFinishedRace())
		{
			bAllFinished = false;
			if (!PS->IsABot()) bAllHumansFinished = false;
		}
	}
	const float Now = GetRaceTimeNow();
	// Humans racing each other: the usual window after the first human crosses the line.
	const bool bHumanTimeout = FirstHumanFinishTime >= 0.0f && (Now - FirstHumanFinishTime) > FinishTimeoutSeconds;
	// Every human is done: AI get a short grace period to finish, then they are DNF.
	const bool bAIGraceOver = bAnyHuman && bAllHumansFinished && LastHumanFinishTime >= 0.0f && (Now - LastHumanFinishTime) > AIFinishGraceSeconds;
	// Only AI have finished: the human still gets a generous window, but cannot hold the race forever.
	const bool bWinnerTimeout = FirstFinishTime >= 0.0f && (Now - FirstFinishTime) > HumanFinishTimeoutAfterWinnerSeconds;
	if (bAllFinished || bHumanTimeout || bAIGraceOver || bWinnerTimeout)
	{
		EndRace();
	}
}

void ADS2RaceGameMode::EndRace()
{
	UpdatePositions(); // final order; unfinished drivers stay unfinished (shown as DNF)
	SetAllVehiclesFrozen(true);
	if (ADS2RaceGameState* GS = GetGameState<ADS2RaceGameState>())
	{
		GS->AuthEndRace(ResultsSeconds);
	}
	for (ADS2PlayerState* PS : GetGameState<ADS2RaceGameState>()->GetPlayersByPosition())
	{
		UE_LOG(LogDS2Race, Log, TEXT("RESULT P%d %s%s  %s  best lap %.3fs"), PS->GetRacePosition(), *PS->GetEffectiveDisplayName(),
			PS->IsABot() ? TEXT(" [AI]") : TEXT(""),
			PS->HasFinishedRace() ? *FString::Printf(TEXT("%.3fs"), PS->GetFinishTimeSeconds()) : TEXT("DNF"), PS->GetBestLapSeconds());
	}
	UE_LOG(LogDS2Race, Log, TEXT("Race over. Results for %.0fs."), ResultsSeconds);
	ReportSinglePlayerResult();
}

FName ADS2RaceGameMode::MakeCircuitEventId(FName TrackId)
{
	return TrackId.IsNone() ? NAME_None : FName(*FString::Printf(TEXT("circuit_%s"), *TrackId.ToString()));
}

void ADS2RaceGameMode::ReportSinglePlayerResult()
{
	// Credits come only from a real, finished, offline race: never from opening a map, free drive or online play.
	if (bRewardReported || GetNetMode() != NM_Standalone)
	{
		return;
	}
	bRewardReported = true; // EndRace may run once per race; this also blocks any repeated call

	UDS2PlayerProfileSubsystem* Profile = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2PlayerProfileSubsystem>() : nullptr;
	const ADS2RaceGameState* GS = GetGameState<ADS2RaceGameState>();
	if (!Profile || !GS)
	{
		return;
	}
	const ADS2PlayerState* Local = nullptr;
	for (APlayerState* BasePS : GS->PlayerArray)
	{
		const ADS2PlayerState* PS = Cast<ADS2PlayerState>(BasePS);
		const APlayerController* PC = PS ? Cast<APlayerController>(PS->GetOwner()) : nullptr;
		if (PS && !PS->IsABot() && PC && PC->IsLocalController())
		{
			Local = PS;
			break;
		}
	}
	if (!Local)
	{
		return;
	}

	FDS2RaceRewardRequest Request;
	if (RaceMode == EDS2RaceMode::TimedCheckpoint)
	{
		Request = TimedClock.MakeRewardRequest(ActiveTrackId, EventDifficulty, RaceInstanceId, Local->GetSelectedVehicleId());
#if UE_BUILD_SHIPPING
		const bool bAutopilotMayEarnTimed = false;
#else
		const bool bAutopilotMayEarnTimed = FParse::Param(FCommandLine::Get(), TEXT("DS2AutopilotRewards"));
#endif
		Request.bCompleted = Request.bCompleted && (!bAutopilotHumans || bAutopilotMayEarnTimed);
		FDS2RaceRewardBreakdown TimedBreakdown;
		const EDS2RewardResult TimedResult = Profile->AwardRaceCredits(Request, TimedBreakdown);
		UE_LOG(LogDS2Race, Log, TEXT("Timed reward '%s': %s, +%d Credits%s (time %.3fs, %.2fs left)."), *Request.EventId.ToString(),
			*UEnum::GetValueAsString(TimedResult), TimedBreakdown.TotalCredits, TimedBreakdown.bNewBestTime ? TEXT(", NEW RECORD") : TEXT(""),
			Request.FinishTimeSeconds, TimedClock.GetRemainingAtEnd());
		return;
	}
	Request.EventId = MakeCircuitEventId(ActiveTrackId);
	Request.Difficulty = EventDifficulty;
	Request.RaceInstanceId = RaceInstanceId;
	Request.FinishPosition = Local->GetRacePosition();
	Request.NumRacers = GS->PlayerArray.Num();
	Request.FinishTimeSeconds = Local->GetFinishTimeSeconds();
	Request.BestLapSeconds = Local->GetBestLapSeconds();
	Request.VehicleId = Local->GetSelectedVehicleId();
	// A race needs a real route; a DNF or the autopilot test hook (AI drove the car) earns nothing.
#if UE_BUILD_SHIPPING
	const bool bAutopilotMayEarn = false;
#else
	// Development-only test hook for the unattended restart/persistence test. Compiled out of Shipping.
	const bool bAutopilotMayEarn = FParse::Param(FCommandLine::Get(), TEXT("DS2AutopilotRewards"));
#endif
	Request.bCompleted = Checkpoints.Num() > 0 && Local->HasFinishedRace() && (!bAutopilotHumans || bAutopilotMayEarn);
	Request.bSinglePlayer = true;

	FDS2RaceRewardBreakdown Breakdown;
	const EDS2RewardResult Result = Profile->AwardRaceCredits(Request, Breakdown);
	UE_LOG(LogDS2Race, Log, TEXT("Single-player reward: %s, +%d Credits."), *UEnum::GetValueAsString(Result), Breakdown.TotalCredits);
}

void ADS2RaceGameMode::ReturnToLobby()
{
	UDS2OnlineSubsystem* OnlineSub = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2OnlineSubsystem>() : nullptr;
	if (GetNetMode() == NM_Standalone || !OnlineSub || !OnlineSub->IsInActiveSession())
	{
		// Solo race: back to the main menu.
		UGameplayStatics::OpenLevel(this, FName(*(OnlineSub ? OnlineSub->GetMainMenuMapPath() : FString(TEXT("/Game/DS2_Work/Maps/Frontend/DS2_MainMenu")))), true);
		return;
	}
	OnlineSub->UpdateLobbySessionMetadata(TEXT(""), TEXT("Lobby"), GetGameState<ADS2RaceGameState>()->PlayerArray.Num());
	GetWorld()->ServerTravel(OnlineSub->GetLobbyMapPath() + TEXT("?listen"));
}

bool ADS2RaceGameMode::HostRequestReturnToLobby(APlayerController* Requester)
{
	// Only the listen-server host's own controller (or the solo player) may end the race.
	if (!HasAuthority() || !Requester || !Requester->IsLocalController())
	{
		return false;
	}
	ReturnToLobby();
	return true;
}

bool ADS2RaceGameMode::RequestSoloRestart(APlayerController* Requester)
{
	if (GetNetMode() != NM_Standalone || !Requester || !Requester->IsLocalController())
	{
		return false; // restarting would drop every other driver: never allowed online
	}
	const FString MapName = UGameplayStatics::GetCurrentLevelName(this, false);
	FString Options = TEXT("game=/Script/DS2.DS2RaceGameMode");
	if (const ADS2PlayerState* PS = Requester->GetPlayerState<ADS2PlayerState>())
	{
		if (!PS->GetSelectedVehicleId().IsNone())
		{
			Options += FString::Printf(TEXT("?VehicleId=%s"), *PS->GetSelectedVehicleId().ToString());
		}
	}
	if (!ActiveTrackId.IsNone())
	{
		Options += FString::Printf(TEXT("?Track=%s"), *ActiveTrackId.ToString());
	}
	Options += FString::Printf(TEXT("?Laps=%d?AI=%d"), TotalLaps, NumAIRequested);
	Options += FString::Printf(TEXT("?Difficulty=%s"), *StaticEnum<EDS2EventDifficulty>()->GetNameStringByValue(static_cast<int64>(EventDifficulty)));
	if (RaceMode == EDS2RaceMode::TimedCheckpoint) Options += TEXT("?Mode=Timed");
	if (bAutopilotHumans) Options += TEXT("?Autopilot");
	UGameplayStatics::OpenLevel(this, FName(*UWorld::RemovePIEPrefix(GetWorld()->GetOutermost()->GetName())), true, Options);
	UE_LOG(LogDS2Race, Log, TEXT("Solo restart of %s (%s)."), *MapName, *Options);
	return true;
}

void ADS2RaceGameMode::Logout(AController* Exiting)
{
	Super::Logout(Exiting);
	// Positions/finish are recomputed next tick from whoever is left.
}

// ============================================================ grid freeze

void ADS2RaceGameMode::SetVehicleFrozen(APawn* Pawn, bool bFrozen)
{
	UPrimitiveComponent* Body = Pawn ? Cast<UPrimitiveComponent>(Pawn->GetRootComponent()) : nullptr;
	if (!Body)
	{
		return;
	}
	if (bFrozen)
	{
		// Only freeze bodies DriftMaster is simulating, and remember them so we restore exactly those.
		if (Body->IsSimulatingPhysics())
		{
			Body->SetPhysicsLinearVelocity(FVector::ZeroVector);
			Body->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
			Body->SetSimulatePhysics(false);
			FrozenBodies.Add(Body);
		}
	}
	else if (FrozenBodies.Contains(Body))
	{
		Body->SetSimulatePhysics(true);
		Body->WakeAllRigidBodies();
		FrozenBodies.Remove(Body);
	}
}

void ADS2RaceGameMode::SetAllVehiclesFrozen(bool bFrozen)
{
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (APlayerController* PC = It->Get())
		{
			SetVehicleFrozen(PC->GetPawn(), bFrozen);
		}
	}
	for (AAIController* AI : AIRacers)
	{
		if (AI) SetVehicleFrozen(AI->GetPawn(), bFrozen);
	}
}

// ============================================================ route + AI opponents

bool ADS2RaceGameMode::SetBlueprintNumber(UObject* Object, const TCHAR* AuthoredName, double Value, double& OutOld)
{
	// Blueprint variables are found by their display ("authored") name. DriftMaster keeps car specs in
	// Blueprint structs, so look one level into struct variables as well (like "Break Struct" in a graph).
	if (!Object) return false;
	auto TrySet = [&](const FProperty* P, void* Container) -> bool
	{
		const FNumericProperty* N = CastField<FNumericProperty>(P);
		if (!N || N->GetAuthoredName() != AuthoredName) return false;
		void* Ptr = N->ContainerPtrToValuePtr<void>(Container);
		OutOld = N->IsFloatingPoint() ? N->GetFloatingPointPropertyValue(Ptr) : static_cast<double>(N->GetSignedIntPropertyValue(Ptr));
		if (N->IsFloatingPoint()) N->SetFloatingPointPropertyValue(Ptr, Value); else N->SetIntPropertyValue(Ptr, static_cast<int64>(Value));
		return true;
	};
	// Set every match: DriftMaster keeps the value both on the car and in its "Car Specs" struct.
	bool bAny = false;
	for (TFieldIterator<FProperty> It(Object->GetClass()); It; ++It)
	{
		bAny |= TrySet(*It, Object);
		if (const FStructProperty* SP = CastField<FStructProperty>(*It))
		{
			void* StructPtr = SP->ContainerPtrToValuePtr<void>(Object);
			for (TFieldIterator<FProperty> In(SP->Struct); In; ++In)
			{
				bAny |= TrySet(*In, StructPtr);
			}
		}
	}
	return bAny;
}

bool ADS2RaceGameMode::SetBlueprintBool(UObject* Object, const TCHAR* AuthoredName, bool bValue)
{
	if (!Object)
	{
		return false;
	}
	for (TFieldIterator<FBoolProperty> It(Object->GetClass()); It; ++It)
	{
		if (It->GetAuthoredName() == AuthoredName || It->GetName() == AuthoredName)
		{
			It->SetPropertyValue_InContainer(Object, bValue);
			return true;
		}
	}
	return false;
}

void ADS2RaceGameMode::EnsureRoute()
{
	if (bRouteBuilt || !HasAuthority() || !GetWorld())
	{
		return;
	}
	bRouteBuilt = true;

#if !UE_BUILD_SHIPPING
	// Route authoring aid: -DS2DumpRoute=<file.json> writes every spline (sampled every 10 m), the PlayerStarts
	// and the DS1 BP_Checkpoint gates, so gate lines can be laid along the real road offline.
	FString DumpPath;
	if (FParse::Value(FCommandLine::Get(), TEXT("DS2DumpRoute="), DumpPath, false))
	{
		FString J = TEXT("{\"splines\":[");
		int32 NS = 0;
		for (TObjectIterator<USplineComponent> It; It; ++It)
		{
			USplineComponent* Sp = *It;
			if (Sp->GetWorld() != GetWorld() || !Sp->GetOwner()) continue;
			const float Len = Sp->GetSplineLength();
			if (Len < 2000.0f) continue;
			J += FString::Printf(TEXT("%s{\"owner\":\"%s\",\"cls\":\"%s\",\"comp\":\"%s\",\"closed\":%d,\"len\":%.0f,\"pts\":["), NS++ ? TEXT(",") : TEXT(""),
				*Sp->GetOwner()->GetName(), *Sp->GetOwner()->GetClass()->GetName(), *Sp->GetName(), Sp->IsClosedLoop() ? 1 : 0, Len);
			for (float D = 0.0f; ; D += 1000.0f)
			{
				const FVector P = Sp->GetLocationAtDistanceAlongSpline(FMath::Min(D, Len), ESplineCoordinateSpace::World);
				J += FString::Printf(TEXT("%s[%.0f,%.0f,%.0f]"), D > 0.0f ? TEXT(",") : TEXT(""), P.X, P.Y, P.Z);
				if (D >= Len) break;
			}
			J += TEXT("]}");
		}
		J += TEXT("],\"starts\":[");
		int32 NP = 0;
		for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
		{
			const FVector P = It->GetActorLocation();
			J += FString::Printf(TEXT("%s[%.0f,%.0f,%.0f,%.1f]"), NP++ ? TEXT(",") : TEXT(""), P.X, P.Y, P.Z, It->GetActorRotation().Yaw);
		}
		J += TEXT("],\"ds1\":[");
		int32 NG = 0;
		for (TActorIterator<AActor> It(GetWorld()); It; ++It)
		{
			if (!It->GetClass()->GetName().StartsWith(TEXT("BP_Checkpoint"))) continue;
			const FIntProperty* IP = FindFProperty<FIntProperty>(It->GetClass(), TEXT("CheckpointIndex"));
			const FVector P = It->GetActorLocation();
			J += FString::Printf(TEXT("%s[%d,%.0f,%.0f,%.0f,%.1f]"), NG++ ? TEXT(",") : TEXT(""), IP ? IP->GetPropertyValue_InContainer(*It) : -1, P.X, P.Y, P.Z, It->GetActorRotation().Yaw);
		}
		J += TEXT("]}");
		FFileHelper::SaveStringToFile(J, *DumpPath);
		UE_LOG(LogDS2Race, Warning, TEXT("DEV: route dump written to %s (%d splines, %d starts, %d DS1 gates)."), *DumpPath, NS, NP, NG);
	}
#endif

	if (Checkpoints.Num() > 0)
	{
		bHandPlacedGates = true;
		// DS1 maps (BP_Checkpoint actors) with hand-placed DS2 gates still need the DS1 grid / laps setup:
		// BuildRouteFromDS1Gates keeps the placed gates and only does the rest.
		if (!ADS2TougeStage::Find(GetWorld()) && BuildRouteFromDS1Gates())
		{
			return;
		}
		ConfigureHandPlacedStage(); // only does anything on maps with an ADS2TougeStage actor
		return; // hand-placed gates in the map always win
	}

	if (BuildRouteFromDS1Gates())
	{
		return;
	}

	// DriftMaster's AI route (BP_AI_TrackSpline). The AI cars follow exactly this spline, so gates on it
	// are gates the AI will actually drive through.
	AActor* SplineActor = nullptr;
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (It->GetClass()->GetName().Contains(TEXT("AI_TrackSpline")))
		{
			SplineActor = *It;
			break;
		}
	}
	RouteSpline = SplineActor ? SplineActor->FindComponentByClass<USplineComponent>() : nullptr;
	if (!RouteSpline && BuildSprintRouteFromRoadSpline())
	{
		return;
	}
	if (!RouteSpline)
	{
		UE_LOG(LogDS2Race, Log, TEXT("No hand-placed gates and no DriftMaster AI track spline: free drive."));
		return;
	}
	const float L = RouteSpline->GetSplineLength();
	if (L < 10000.0f)
	{
		UE_LOG(LogDS2Race, Warning, TEXT("AI track spline is only %.0f cm long: free drive."), L);
		RouteSpline = nullptr;
		return;
	}

	auto Wrap = [L](float D) { D = FMath::Fmod(D, L); return D < 0.0f ? D + L : D; };
	auto SignedDelta = [L](float From, float To) // shortest signed distance along a loop
	{
		float D = FMath::Fmod(To - From, L);
		if (D > L * 0.5f) D -= L;
		if (D < -L * 0.5f) D += L;
		return D;
	};

	// Start line: just ahead of DriftMaster's placed multiplayer grid, if the map has one; else the spline start.
	float StartLine = 2000.0f;
	{
		TArray<AActor*> Starts;
		UGameplayStatics::GetAllActorsOfClass(this, APlayerStart::StaticClass(), Starts);
		if (Starts.Num() > 0)
		{
			FVector Centroid = FVector::ZeroVector;
			for (const AActor* S : Starts) Centroid += S->GetActorLocation();
			Centroid /= Starts.Num();
			const float CentreDist = RouteSpline->GetDistanceAlongSplineAtLocation(Centroid, ESplineCoordinateSpace::World);
			float FrontOffset = 0.0f;
			for (const AActor* S : Starts)
			{
				const float D = RouteSpline->GetDistanceAlongSplineAtLocation(S->GetActorLocation(), ESplineCoordinateSpace::World);
				FrontOffset = FMath::Max(FrontOffset, SignedDelta(CentreDist, D));
			}
			StartLine = Wrap(CentreDist + FrontOffset + 1200.0f);
		}
	}

	// Gates every ~70 m, at least 8.
	const int32 N = FMath::Clamp(FMath::RoundToInt(L / 7000.0f), 8, 48);
	FActorSpawnParameters GateParams;
	GateParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	for (int32 i = 0; i < N; ++i)
	{
		const float D = Wrap(StartLine + L * static_cast<float>(i) / N);
		const FVector Loc = RouteSpline->GetLocationAtDistanceAlongSpline(D, ESplineCoordinateSpace::World);
		const FVector Dir = RouteSpline->GetDirectionAtDistanceAlongSpline(D, ESplineCoordinateSpace::World);
		const FRotator Rot(0.0f, Dir.Rotation().Yaw, 0.0f);
		if (ADS2RaceCheckpoint* Gate = GetWorld()->SpawnActor<ADS2RaceCheckpoint>(ADS2RaceCheckpoint::StaticClass(), Loc, Rot, GateParams))
		{
			Gate->CheckpointIndex = i;
			Gate->SetActorScale3D(FVector(2.0, 1.0, 2.0)); // 6 m deep, 24 m wide, 16 m tall: no frame-skipping at speed
			Checkpoints.Add(Gate);
		}
	}

	// Grid: two columns behind the start line, facing the AI's direction of travel, snapped to the road.
	const int32 NumSlots = NumAIRequested + 8;
	FActorSpawnParameters SlotParams;
	SlotParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	for (int32 k = 0; k < NumSlots; ++k)
	{
		const int32 Row = k / 2;
		const float Side = (k % 2 == 0) ? -260.0f : 260.0f;
		const float D = Wrap(StartLine - 1400.0f - Row * 1100.0f - (k % 2) * 450.0f);
		const FVector Centre = RouteSpline->GetLocationAtDistanceAlongSpline(D, ESplineCoordinateSpace::World);
		const FVector Right = RouteSpline->GetRightVectorAtDistanceAlongSpline(D, ESplineCoordinateSpace::World);
		const FVector Dir = RouteSpline->GetDirectionAtDistanceAlongSpline(D, ESplineCoordinateSpace::World);
		FVector Loc = Centre + FVector(Right.X, Right.Y, 0.0).GetSafeNormal() * Side;

		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DS2GridSnap), false);
		if (GetWorld()->LineTraceSingleByChannel(Hit, Loc + FVector(0, 0, 600), Loc - FVector(0, 0, 1500), ECC_Visibility, Q))
		{
			Loc = Hit.ImpactPoint;
		}
		Loc.Z += 90.0f;
		if (ATargetPoint* Spot = GetWorld()->SpawnActor<ATargetPoint>(ATargetPoint::StaticClass(), Loc, FRotator(0.0f, Dir.Rotation().Yaw, 0.0f), SlotParams))
		{
			GridSpots.Add(Spot);
		}
	}

	ClearUnmanagedDemoCars();

	if (ADS2RaceGameState* RaceGS = GetGameState<ADS2RaceGameState>())
	{
		RaceGS->AuthConfigureRoute(TotalLaps, Checkpoints.Num());
	}
	UE_LOG(LogDS2Race, Log, TEXT("Route built from %s: length %.0f m, %d gates, start line at %.0f m, %d grid slots, %d AI requested, %d laps."),
		*SplineActor->GetName(), L / 100.0f, Checkpoints.Num(), StartLine / 100.0f, GridSpots.Num(), NumAIRequested, TotalLaps);
}

void ADS2RaceGameMode::ClearUnmanagedDemoCars()
{
	// DriftMaster's demo map has showcase cars parked on the grid (one of them an AI car that would drive
	// the route as a phantom racer). In a DS2 race only cars owned by racers may exist.
	TArray<AActor*> Pawns;
	UGameplayStatics::GetAllActorsOfClass(this, APawn::StaticClass(), Pawns);
	for (AActor* A : Pawns)
	{
		APawn* P = Cast<APawn>(A);
		if (!P || P->GetPlayerState() || P->IsPlayerControlled())
		{
			continue;
		}
		bool bDriftMasterCar = false;
		for (const UClass* C = P->GetClass(); C; C = C->GetSuperClass())
		{
			if (C->GetName().Contains(TEXT("MainDriftController"))) { bDriftMasterCar = true; break; }
		}
		if (bDriftMasterCar)
		{
			UE_LOG(LogDS2Race, Log, TEXT("Removing parked demo car %s from the race grid."), *P->GetName());
			if (AController* C = P->GetController()) C->Destroy();
			P->Destroy();
		}
	}
}

void ADS2RaceGameMode::SpawnAIRacers()
{
	if (NumAIRequested <= 0 || GridSpots.Num() == 0)
	{
		return;
	}
	UClass* CarClass = AIRacerClass.LoadSynchronous();
	if (!CarClass)
	{
		UE_LOG(LogDS2Race, Error, TEXT("AI racer class %s failed to load: no AI opponents."), *AIRacerClass.ToString());
		return;
	}

	for (int32 i = 0; i < NumAIRequested && GridSpots.IsValidIndex(i); ++i)
	{
		const FTransform At = GridSpots[i]->GetActorTransform();
		// Deferred spawn: stage settings (CPU top speed) are written before the car's BeginPlay reads its specs.
		APawn* Car = GetWorld()->SpawnActorDeferred<APawn>(CarClass, At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
		if (Car)
		{
			const ADS2TougeStage* Stage = ADS2TougeStage::Find(GetWorld());
			if (Stage && Stage->CPUMaxSpeedKmh > 0.0f)
			{
				double Old = 0.0;
				const bool bSet = SetBlueprintNumber(Car, TEXT("Max Speed In KM/H"), Stage->CPUMaxSpeedKmh, Old);
				UE_LOG(LogDS2Race, Log, TEXT("CPU %d top speed: %s (%.0f -> %.0f km/h, stage setting)."), i + 1,
					bSet ? TEXT("capped") : TEXT("'Max Speed In KM/H' NOT FOUND"), Old, Stage->CPUMaxSpeedKmh);
			}
			Car->FinishSpawning(At);
		}
		if (!Car)
		{
			UE_LOG(LogDS2Race, Error, TEXT("AI racer %d failed to spawn."), i + 1);
			continue;
		}

		FActorSpawnParameters CP;
		CP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AAIController* AI = GetWorld()->SpawnActor<AAIController>(AAIController::StaticClass(), At, CP);
		if (!AI)
		{
			Car->Destroy();
			continue;
		}
		// Give the AI a real DS2 PlayerState so laps, positions, finish and results use the same code as humans.
		AI->InitPlayerState();
		if (ADS2PlayerState* PS = AI->GetPlayerState<ADS2PlayerState>())
		{
			PS->SetIsABot(true);
			PS->SetPlayerName(FString::Printf(TEXT("CPU %d"), i + 1));
			PS->AuthSetDisplayName(FString::Printf(TEXT("CPU %d"), i + 1));
			PS->AuthResetRaceProgress();
		}
		AI->Possess(Car);

		// BP_AI_DriftDemo's car specs already mark it AI; set it explicitly so any DriftMaster car works here.
		const bool bFlagSet = SetBlueprintBool(Car, TEXT("Is AI?"), true);

		if (!Car->FindComponentByClass<UDS2DriftScoreComponent>())
		{
			UDS2DriftScoreComponent* Scorer = NewObject<UDS2DriftScoreComponent>(Car, TEXT("DS2DriftScore"));
			Scorer->RegisterComponent();
		}
		AIRacers.Add(AI);

		TWeakObjectPtr<APawn> WeakCar(Car);
		GetWorldTimerManager().SetTimerForNextTick([this, WeakCar]()
		{
			if (WeakCar.IsValid()) SetVehicleFrozen(WeakCar.Get(), true);
		});
		UE_LOG(LogDS2Race, Log, TEXT("AI racer CPU %d: %s on grid slot %d at %s (Is AI? flag %s)."),
			i + 1, *Car->GetClass()->GetName(), i + 1, *At.GetLocation().ToCompactString(), bFlagSet ? TEXT("set") : TEXT("NOT FOUND"));
	}
}

void ADS2RaceGameMode::LogRaceStatus()
{
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now < NextStatusLogTime)
	{
		return;
	}
	NextStatusLogTime = Now + 5.0f;
	const ADS2RaceGameState* GS = GetGameState<ADS2RaceGameState>();
	for (ADS2PlayerState* PS : GS->GetPlayersByPosition())
	{
		const APawn* Pawn = PS->GetPawn();
		const float Kmh = Pawn ? Pawn->GetVelocity().Size() * 0.036f : 0.0f;
		// Position (and, on stage maps, how far along the route and how far off the line) to diagnose stuck cars.
		const FVector Loc = Pawn ? Pawn->GetActorLocation() : FVector::ZeroVector;
		float AlongM = -1.0f, OffLineM = -1.0f;
		if (Pawn && RouteSpline && bSprintRoute)
		{
			const float K = RouteSpline->FindInputKeyClosestToWorldLocation(Loc);
			AlongM = RouteSpline->GetDistanceAlongSplineAtSplineInputKey(K) / 100.0f;
			OffLineM = FVector::Dist(Loc, RouteSpline->GetLocationAtSplineInputKey(K, ESplineCoordinateSpace::World)) / 100.0f;
		}
		UE_LOG(LogDS2Race, Log, TEXT("STATUS t=%.1f  P%d %s%s  lap %d/%d  next gate %d/%d  %.0f km/h%s  at (%.0f, %.0f, %.0f) route %.0f m, %.1f m off line"),
			GetRaceTimeNow(), PS->GetRacePosition(), *PS->GetEffectiveDisplayName(), PS->IsABot() ? TEXT(" [AI]") : TEXT(""),
			PS->GetCurrentLap(), TotalLaps, PS->GetNextCheckpointIndex(), Checkpoints.Num(), Kmh,
			PS->HasFinishedRace() ? TEXT("  FINISHED") : TEXT(""), Loc.X, Loc.Y, Loc.Z, AlongM, OffLineM);
	}
}

void ADS2RaceGameMode::BuildGridBehind(const FVector& FrontLoc, float Yaw, int32 NumSlots)
{
	const FRotator StartFacing(0.0f, Yaw, 0.0f);
	const FVector Fwd = StartFacing.Vector();
	const FVector Right = FRotationMatrix(StartFacing).GetUnitAxis(EAxis::Y);
	FActorSpawnParameters SlotParams;
	SlotParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DS2GridSnap), false);

	// What the start stands on. Slots must sit on that same road surface: other flat ground can be the
	// verge behind a fence, a tree canopy or a terrain shelf when the road bends away behind the start.
	float StartGroundZ = FrontLoc.Z - 90.0f;
	const AActor* StartSurface = nullptr;
	const UPrimitiveComponent* StartComp = nullptr;
	{
		FHitResult Hit;
		if (GetWorld()->LineTraceSingleByChannel(Hit, FrontLoc + FVector(0, 0, 200), FrontLoc - FVector(0, 0, 2000), ECC_Visibility, Q))
		{
			StartGroundZ = Hit.ImpactPoint.Z;
			StartSurface = Hit.GetActor();
			StartComp = Hit.GetComponent();
		}
	}
	// DS1 roads are landscape-spline meshes owned by the landscape actor, so road is told apart from
	// terrain by component class (spline mesh vs heightfield collision), not by actor.
	const bool bCanMatchSurface = StartComp && !StartComp->GetClass()->GetName().Contains(TEXT("Heightfield"));

	auto GroundAt = [&](const FVector& P, bool bSameSurface, FVector& OutGround) -> bool
	{
		FHitResult Hit;
		if (!GetWorld()->LineTraceSingleByChannel(Hit, P + FVector(0, 0, 400), P - FVector(0, 0, 2000), ECC_Visibility, Q))
		{
			return false;
		}
		if (Hit.ImpactNormal.Z < 0.9f || FMath::Abs(Hit.ImpactPoint.Z - StartGroundZ) > 300.0f)
		{
			return false; // slope, fence top, canopy or a different level of terrain
		}
		if (bSameSurface && (!Hit.GetComponent() || Hit.GetActor() != StartSurface || Hit.GetComponent()->GetClass() != StartComp->GetClass()))
		{
			return false;
		}
		OutGround = Hit.ImpactPoint;
		return true;
	};

	// 1) Follow the road backwards from the start: every 3 m, scan across it and re-centre on the
	//    contiguous stretch of road surface nearest the previous centre, so the grid bends with the road.
	struct FRoadPoint { FVector Center; FVector Dir; float HalfWidth; float Arc; };
	TArray<FRoadPoint> Road;
	if (bCanMatchSurface)
	{
		FVector C = FrontLoc;
		FVector D = Fwd;
		float Arc = 0.0f;
		Road.Add({ C, D, 400.0f, 0.0f });
		constexpr int32 NumOffsets = 21; // -1000 .. +1000 cm
		for (int32 Step = 0; Step < 24; ++Step)
		{
			const FVector Probe = C - D * 300.0f;
			const FVector R = FVector::CrossProduct(FVector::UpVector, D).GetSafeNormal();
			bool bHit[NumOffsets];
			int32 Nearest = INDEX_NONE;
			for (int32 i = 0; i < NumOffsets; ++i)
			{
				FVector G;
				bHit[i] = GroundAt(Probe + R * ((i - NumOffsets / 2) * 100.0f), true, G);
				if (bHit[i] && (Nearest == INDEX_NONE || FMath::Abs(i - NumOffsets / 2) < FMath::Abs(Nearest - NumOffsets / 2)))
				{
					Nearest = i;
				}
			}
			if (Nearest == INDEX_NONE)
			{
				break; // lost the road (start of the map, bridge, different surface)
			}
			int32 Lo = Nearest, Hi = Nearest;
			while (Lo > 0 && bHit[Lo - 1]) --Lo;
			while (Hi < NumOffsets - 1 && bHit[Hi + 1]) ++Hi;
			const FVector NewC = Probe + R * (((Lo + Hi) * 0.5f - NumOffsets / 2) * 100.0f);
			const FVector NewD = (C - NewC).GetSafeNormal2D();
			if (NewD.IsNearlyZero())
			{
				break;
			}
			Arc += FVector::Dist2D(C, NewC);
			C = NewC;
			D = NewD;
			Road.Add({ C, D, (Hi - Lo) * 50.0f + 50.0f, Arc });
		}
	}
	auto RoadAt = [&Road](float TargetArc, FVector& OutCenter, FVector& OutDir, float& OutHalfWidth) -> bool
	{
		for (int32 i = 1; i < Road.Num(); ++i)
		{
			if (Road[i].Arc >= TargetArc)
			{
				const float A = (TargetArc - Road[i - 1].Arc) / FMath::Max(Road[i].Arc - Road[i - 1].Arc, 1.0f);
				OutCenter = FMath::Lerp(Road[i - 1].Center, Road[i].Center, A);
				OutDir = FMath::Lerp(Road[i - 1].Dir, Road[i].Dir, A).GetSafeNormal2D();
				OutHalfWidth = FMath::Min(Road[i - 1].HalfWidth, Road[i].HalfWidth);
				return true;
			}
		}
		return false;
	};

	const FCollisionShape CarBox = FCollisionShape::MakeBox(FVector(230.0f, 105.0f, 50.0f));
	TArray<FVector> Placed;
	auto TrySlot = [&](const FVector& Candidate, const FQuat& Facing, bool bSameSurface, FVector& OutLoc) -> bool
	{
		FVector Ground;
		if (!GroundAt(Candidate, bSameSurface, Ground))
		{
			return false;
		}
		const FVector Loc = Ground + FVector(0, 0, 90.0f);
		for (const FVector& Other : Placed)
		{
			if (FVector::Dist2D(Other, Loc) < 480.0f)
			{
				return false;
			}
		}
		// Car-sized box 50-150 cm above the ground must be free of anything that blocks a vehicle.
		if (GetWorld()->OverlapAnyTestByChannel(Loc + FVector(0, 0, 10.0f), Facing, ECC_WorldStatic, CarBox, Q))
		{
			return false;
		}
		OutLoc = Loc;
		return true;
	};

	static const float LateralScale[] = { 1.0f, 0.6f, 0.0f, -0.6f, -1.0f, 1.6f, -1.6f, 2.4f, -2.4f, 3.2f, -3.2f };
	int32 OnRoadSlots = 0;
	for (int32 k = 0; k < NumSlots; ++k)
	{
		const int32 Row = k / 2;
		const float Side = (k % 2 == 0) ? -260.0f : 260.0f;
		const float Back = Row * 900.0f + (k % 2) * 350.0f;
		FVector Loc = FVector::ZeroVector;
		FRotator SlotFacing = StartFacing;
		bool bFound = false;

		// 2) Along the traced road: two columns inside the road edges, facing the road's direction there.
		for (float ExtraBack = 0.0f; ExtraBack <= 1500.0f && !bFound; ExtraBack += 300.0f)
		{
			FVector C, D;
			float HalfWidth;
			if (!RoadAt(Back + ExtraBack, C, D, HalfWidth))
			{
				break;
			}
			const FVector R = FVector::CrossProduct(FVector::UpVector, D).GetSafeNormal();
			const float MaxLateral = FMath::Max(HalfWidth - 130.0f, 0.0f);
			const FRotator RoadFacing = D.Rotation(); // D points forward along the road (towards the start)
			for (const float Scale : { 1.0f, 0.5f, 0.0f, -0.5f, -1.0f })
			{
				const float Lateral = FMath::Clamp(Side * Scale, -MaxLateral, MaxLateral);
				if (TrySlot(C + R * Lateral, FRotator(0.0f, RoadFacing.Yaw, 0.0f).Quaternion(), true, Loc))
				{
					SlotFacing = FRotator(0.0f, RoadFacing.Yaw, 0.0f);
					bFound = true;
					++OnRoadSlots;
					break;
				}
			}
		}
		// 3) Fallback: straight back from the start on any clear, flat ground at start height.
		for (float ExtraBack = 0.0f; ExtraBack <= 2400.0f && !bFound; ExtraBack += 300.0f)
		{
			for (float Scale : LateralScale)
			{
				if (TrySlot(FrontLoc - Fwd * (Back + ExtraBack) + Right * (Side * Scale), StartFacing.Quaternion(), false, Loc))
				{
					bFound = true;
					break;
				}
			}
		}
		if (!bFound)
		{
			UE_LOG(LogDS2Race, Warning, TEXT("Grid slot %d: no clear flat ground behind the start; using the unvalidated spot."), k + 1);
			Loc = FrontLoc - Fwd * Back + Right * Side;
		}
		Placed.Add(Loc);
		if (ATargetPoint* Spot = GetWorld()->SpawnActor<ATargetPoint>(ATargetPoint::StaticClass(), Loc, SlotFacing, SlotParams))
		{
			GridSpots.Add(Spot);
		}
	}
	UE_LOG(LogDS2Race, Log, TEXT("Grid: %d slots, %d on the start's road surface (%s; road traced %.0f m back)."),
		GridSpots.Num(), OnRoadSlots,
		StartComp ? *FString::Printf(TEXT("%s on %s"), *StartComp->GetClass()->GetName(), *GetNameSafe(StartSurface)) : TEXT("no ground hit"),
		Road.Num() > 0 ? Road.Last().Arc / 100.0f : 0.0f);
}

void ADS2RaceGameMode::ConfigureHandPlacedStage()
{
	ADS2TougeStage* Stage = ADS2TougeStage::Find(GetWorld());
	USplineComponent* AILine = Stage ? Stage->GetAIRouteSpline() : nullptr;
	if (!AILine || Checkpoints.Num() < 2)
	{
		return;
	}
	// Point to point: gate 0 is the finish line, gates 1..N-1 lie along the stage in driving order.
	// The AI spline is the stage's driving line, so it is also the ruler for time-bonus distances.
	RouteSpline = AILine;
	bSprintRoute = true;
	TotalLaps = 1;
	RouteGateDistances.Reset();
	for (const ADS2RaceCheckpoint* Gate : Checkpoints)
	{
		// Gates sit on the line itself and other hairpin legs are 65 m+ away, so the nearest point is the right one.
		RouteGateDistances.Add(AILine->GetDistanceAlongSplineAtLocation(Gate->GetActorLocation(), ESplineCoordinateSpace::World));
	}

	// Grid: the map's PlayerStarts tagged Grid1..Grid8, pole first. They become GridSpots so that both
	// humans (ChoosePlayerStart) and CPU cars (SpawnAIRacers) use the same measured slots.
	TArray<APlayerStart*> Tagged;
	for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
	{
		if (It->PlayerStartTag.ToString().StartsWith(TEXT("Grid"))) Tagged.Add(*It);
	}
	Tagged.Sort([](const APlayerStart& A, const APlayerStart& B)
	{
		return FCString::Atoi(*A.PlayerStartTag.ToString().Mid(4)) < FCString::Atoi(*B.PlayerStartTag.ToString().Mid(4));
	});
	GridSpots.Reset();
	for (APlayerStart* P : Tagged) GridSpots.Add(P);
	SprintGridDistance = Tagged.Num() > 0 ? AILine->GetDistanceAlongSplineAtLocation(Tagged[0]->GetActorLocation(), ESplineCoordinateSpace::World) : 0.0f;

#if !UE_BUILD_SHIPPING
	// (PIE CPU-car verification removed together with AI opponents.)
#endif
	NumAIRequested = FMath::Min(NumAIRequested, FMath::Max(0, GridSpots.Num() - 1)); // always leave a slot for the player

	if (ADS2RaceGameState* RaceGS = GetGameState<ADS2RaceGameState>())
	{
		RaceGS->AuthConfigureRoute(TotalLaps, Checkpoints.Num());
	}
	UE_LOG(LogDS2Race, Log, TEXT("Touge stage %s: %.0f m stage, AI line %.0f m, %d gates (finish = gate 0), %d grid slots, pole at %.0f m on the AI line, %d CPU cars."),
		*Stage->GetName(), Stage->GetStageLengthCm() / 100.0f, AILine->GetSplineLength() / 100.0f, Checkpoints.Num(), GridSpots.Num(),
		SprintGridDistance / 100.0f, NumAIRequested);
}

void ADS2RaceGameMode::LogGridSpawnCheck() const
{
#if !UE_BUILD_SHIPPING
	// Evidence for "every grid slot filled, no overlap, no collision pop": each car's real collision box is
	// compared with every other car (2D separating-axis test) and with the grid slot it was placed on.
	struct FCar { FString Name; FTransform T; FBox Local; float SlotOffset; };
	TArray<FCar> Cars;
	for (TActorIterator<APawn> It(GetWorld()); It; ++It)
	{
		float Best = 1e9f;
		for (const AActor* Spot : GridSpots) if (Spot) Best = FMath::Min(Best, static_cast<float>(FVector::Dist2D(Spot->GetActorLocation(), It->GetActorLocation())));
		Cars.Add({ It->GetName(), It->GetActorTransform(), It->CalculateComponentsBoundingBoxInLocalSpace(false), Best });
	}
	auto Project = [](const FCar& C, const FVector2D& Ax, float& Lo, float& Hi)
	{
		Lo = 1e9f; Hi = -1e9f;
		for (int32 k = 0; k < 4; ++k)
		{
			const FVector L(k & 1 ? C.Local.Max.X : C.Local.Min.X, k & 2 ? C.Local.Max.Y : C.Local.Min.Y, 0.0);
			const float P = FVector2D::DotProduct(FVector2D(C.T.TransformPosition(L)), Ax);
			Lo = FMath::Min(Lo, P); Hi = FMath::Max(Hi, P);
		}
	};
	float MinGap = 1e9f;
	FString Pair;
	for (int32 a = 0; a < Cars.Num(); ++a)
	{
		for (int32 b = a + 1; b < Cars.Num(); ++b)
		{
			const FVector2D Axes[4] = {
				FVector2D(Cars[a].T.GetUnitAxis(EAxis::X)).GetSafeNormal(), FVector2D(Cars[a].T.GetUnitAxis(EAxis::Y)).GetSafeNormal(),
				FVector2D(Cars[b].T.GetUnitAxis(EAxis::X)).GetSafeNormal(), FVector2D(Cars[b].T.GetUnitAxis(EAxis::Y)).GetSafeNormal() };
			float Gap = -1e9f; // largest separation along any axis; negative on every axis = overlapping
			for (const FVector2D& Ax : Axes)
			{
				float A0, A1, B0, B1;
				Project(Cars[a], Ax, A0, A1);
				Project(Cars[b], Ax, B0, B1);
				Gap = FMath::Max(Gap, FMath::Max(B0 - A1, A0 - B1));
			}
			if (Gap < MinGap) { MinGap = Gap; Pair = Cars[a].Name + TEXT(" / ") + Cars[b].Name; }
		}
	}
	for (const FCar& C : Cars)
	{
		UE_LOG(LogDS2Race, Log, TEXT("GRID CHECK: %s collision box %.0f x %.0f cm, %.0f cm from its slot."),
			*C.Name, C.Local.GetSize().X, C.Local.GetSize().Y, C.SlotOffset);
	}
	UE_LOG(LogDS2Race, Log, TEXT("GRID CHECK: %d cars, closest pair %s, gap %.0f cm (%s)."), Cars.Num(), *Pair, MinGap,
		MinGap > 0.0f ? TEXT("no overlap") : TEXT("OVERLAP"));
#endif
}

bool ADS2RaceGameMode::BuildSprintRouteFromRoadSpline()
{
	// JapaneseDriftRoads levels are built around one road centreline spline (actor "SM_RoadSpline_*").
	// Nothing in the map is edited: the gates, finish and (for test runs) the AI line are spawned at runtime.
	USplineComponent* Road = nullptr;
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (It->GetName().StartsWith(TEXT("SM_RoadSpline")))
		{
			USplineComponent* S = It->FindComponentByClass<USplineComponent>();
			if (S && S->GetSplineLength() > 100000.0f && (!Road || S->GetSplineLength() > Road->GetSplineLength())) Road = S;
		}
	}
	TArray<AActor*> Starts;
	UGameplayStatics::GetAllActorsOfClass(this, APlayerStart::StaticClass(), Starts);
	if (!Road || Starts.Num() == 0)
	{
		return false;
	}
	const float L = Road->GetSplineLength();

	// The grid is the largest cluster of PlayerStarts (Gunma has a stray single start mid-road).
	TArray<AActor*> Grid;
	for (AActor* A : Starts)
	{
		TArray<AActor*> Near;
		for (AActor* B : Starts) if (FVector::Dist(A->GetActorLocation(), B->GetActorLocation()) < 3000.0f) Near.Add(B);
		if (Near.Num() > Grid.Num()) Grid = Near;
	}
	FVector Centroid = FVector::ZeroVector;
	for (const AActor* S : Grid) { Centroid += S->GetActorLocation(); }
	Centroid /= Grid.Num();
	const float GridD = Road->GetDistanceAlongSplineAtLocation(Centroid, ESplineCoordinateSpace::World);
	// Which way down the road: towards the longer stretch of road. The PlayerStarts' own facing can't be trusted:
	// Gunma's grid sits at the very end of the road facing the rock barrier that closes it.
	const float Sign = (L - GridD) >= GridD ? 1.0f : -1.0f;
	float Front = 0.0f; // front row of the grid, measured down the road
	for (const AActor* S : Grid) Front = FMath::Max(Front, Sign * (Road->GetDistanceAlongSplineAtLocation(S->GetActorLocation(), ESplineCoordinateSpace::World) - GridD));

	const FDS2TimedTrackTuning* Tuning = UDS2TimedEventCatalog::Get()->FindTrack(ActiveTrackId);
	const float Spacing = FMath::Max(4000.0f, (Tuning ? Tuning->SprintGateSpacingMeters : 150.0f) * 100.0f);
	const float FirstD = GridD + Sign * (Front + 3000.0f);     // first checkpoint 30 m past the front row
	const float FinishD = Sign > 0.0f ? L - 2500.0f : 2500.0f; // finish 25 m before the road ends
	const float Run = Sign * (FinishD - FirstD);
	if (Run < Spacing * 2.0f)
	{
		UE_LOG(LogDS2Race, Warning, TEXT("Road spline %s: only %.0f m from the grid to the end, no sprint route."), *Road->GetOwner()->GetName(), Run / 100.0f);
		return false;
	}
	// Even spacing from the first gate to the finish; gate 0 is the finish (it closes the single "lap").
	const int32 Intervals = FMath::Max(1, FMath::RoundToInt(Run / Spacing));
	TArray<float> Ds;
	Ds.Add(FinishD);
	for (int32 k = 0; k < Intervals; ++k) Ds.Add(FirstD + Sign * Run * k / Intervals);

	FActorSpawnParameters GateParams;
	GateParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	for (int32 i = 0; i < Ds.Num(); ++i)
	{
		const FVector Loc = Road->GetLocationAtDistanceAlongSpline(Ds[i], ESplineCoordinateSpace::World);
		const FVector Dir = Road->GetDirectionAtDistanceAlongSpline(Ds[i], ESplineCoordinateSpace::World) * Sign;
		if (ADS2RaceCheckpoint* Gate = GetWorld()->SpawnActor<ADS2RaceCheckpoint>(ADS2RaceCheckpoint::StaticClass(), Loc, FRotator(0.0f, Dir.Rotation().Yaw, 0.0f), GateParams))
		{
			Gate->CheckpointIndex = i;
			// 6 m deep, 18 m wide (two-lane mountain road plus run-off), 16 m tall. Narrower than the circuit gates
			// because touge hairpins put the return leg close by; out-of-order touches are ignored anyway.
			Gate->SetGateExtent(FVector(300.0, 900.0, 800.0));
			Checkpoints.Add(Gate);
			RouteGateDistances.Add(Ds[i]);
		}
	}
	RouteSpline = Road;
	bSprintRoute = true;
	SprintGridDistance = GridD + Sign * Front;
	TotalLaps = 1; // point to point

	// Grid spots at the map's PlayerStart positions, but turned to face down the route (pole = nearest gate 1).
	Grid.Sort([&](const AActor& A, const AActor& B) { return FVector::DistSquared(A.GetActorLocation(), Checkpoints[1]->GetActorLocation()) < FVector::DistSquared(B.GetActorLocation(), Checkpoints[1]->GetActorLocation()); });
	for (const AActor* S : Grid)
	{
		const float D = Road->GetDistanceAlongSplineAtLocation(S->GetActorLocation(), ESplineCoordinateSpace::World);
		const float Yaw = (Road->GetDirectionAtDistanceAlongSpline(D, ESplineCoordinateSpace::World) * Sign).Rotation().Yaw;
		if (ATargetPoint* Spot = GetWorld()->SpawnActor<ATargetPoint>(ATargetPoint::StaticClass(), S->GetActorLocation(), FRotator(0.0f, Yaw, 0.0f), GateParams))
		{
			GridSpots.Add(Spot);
		}
	}

#if !UE_BUILD_SHIPPING
	if (bAutopilotHumans)
	{
		// Verification runs only: DriftMaster's AI follows a BP_AI_TrackSpline, and these maps have none.
		// Spawn one that copies the road from the grid to the finish so the autopilot drives the real road.
		if (UClass* AIClass = LoadClass<AActor>(nullptr, TEXT("/Game/DriftMaster/Blueprints/AI/BP_AI_TrackSpline.BP_AI_TrackSpline_C")))
		{
			if (AActor* AILine = GetWorld()->SpawnActor<AActor>(AIClass, FTransform::Identity))
			{
				if (USplineComponent* S = AILine->FindComponentByClass<USplineComponent>())
				{
					TArray<FVector> Pts;
					for (float D = SprintGridDistance - Sign * 3000.0f; Sign * (FinishD + Sign * 6000.0f - D) > 0.0f; D += Sign * 1000.0f)
					{
						Pts.Add(Road->GetLocationAtDistanceAlongSpline(FMath::Clamp(D, 0.0f, L), ESplineCoordinateSpace::World));
					}
					S->SetSplinePoints(Pts, ESplineCoordinateSpace::World, true);
					UE_LOG(LogDS2Race, Warning, TEXT("Autopilot: AI line copied from the road (%d points)."), Pts.Num());
				}
			}
		}
	}
#endif

	if (ADS2RaceGameState* RaceGS = GetGameState<ADS2RaceGameState>())
	{
		RaceGS->AuthConfigureRoute(TotalLaps, Checkpoints.Num());
	}
	UE_LOG(LogDS2Race, Log, TEXT("Sprint route on %s: %.0f m from the grid (%.0f m along, %s) to the finish, %d gates every %.0f m, %d grid spots."),
		*Road->GetOwner()->GetName(), (Run + 3000.0f + 0.0f) / 100.0f, SprintGridDistance / 100.0f, Sign > 0.0f ? TEXT("forward") : TEXT("reverse"),
		Checkpoints.Num(), Run / Intervals / 100.0f, GridSpots.Num());
	return true;
}

bool ADS2RaceGameMode::BuildRouteFromDS1Gates()
{
	// Drift Syndicate 1 tracks (Desert, Kashmir, Sakura) carry BP_Checkpoint actors with an int CheckpointIndex.
	// DS1 laps run start -> first gate -> ... -> last gate, and the last gate sits beside the start, so it is
	// the DS2 start/finish line (gate 0) and the others follow in index order. The DS1 actors are left untouched.
	struct FDS1Gate { int32 Index; FVector Loc; };
	TArray<FDS1Gate> Found;
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (!It->GetClass()->GetName().StartsWith(TEXT("BP_Checkpoint")))
		{
			continue;
		}
		if (const FIntProperty* IndexProp = FindFProperty<FIntProperty>(It->GetClass(), TEXT("CheckpointIndex")))
		{
			Found.Add({ IndexProp->GetPropertyValue_InContainer(*It), It->GetActorLocation() });
		}
	}
	if (Found.Num() < 2)
	{
		return false;
	}
	Found.Sort([](const FDS1Gate& A, const FDS1Gate& B) { return A.Index < B.Index; });

	TArray<FVector> Ordered;
	Ordered.Add(Found.Last().Loc);
	for (int32 i = 0; i < Found.Num() - 1; ++i)
	{
		Ordered.Add(Found[i].Loc);
	}
	const int32 N = Ordered.Num();

	FActorSpawnParameters GateParams;
	GateParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	float LoopLength = 0.0f;
	if (Checkpoints.Num() > 0)
	{
		// Gates were placed by hand in this map: keep them exactly as placed (index order already sorted).
		for (int32 i = 0; i < Checkpoints.Num(); ++i)
		{
			LoopLength += FVector::Dist(Checkpoints[i]->GetActorLocation(), Checkpoints[(i + 1) % Checkpoints.Num()]->GetActorLocation());
		}
	}
	else for (int32 i = 0; i < N; ++i)
	{
		const FVector Prev = Ordered[(i - 1 + N) % N];
		const FVector Next = Ordered[(i + 1) % N];
		const float Yaw = (Next - Prev).GetSafeNormal2D().Rotation().Yaw; // travel direction through this gate
		LoopLength += FVector::Dist(Ordered[i], Next);
		if (ADS2RaceCheckpoint* Gate = GetWorld()->SpawnActor<ADS2RaceCheckpoint>(ADS2RaceCheckpoint::StaticClass(), Ordered[i], FRotator(0.0f, Yaw, 0.0f), GateParams))
		{
			Gate->CheckpointIndex = i;
			// 8 m deep, 30 m wide, 20 m tall: DS1 gates are far apart, so a generous box never double-counts.
			Gate->SetGateExtent(FVector(400.0, 1500.0, 1000.0));
			Checkpoints.Add(Gate);
		}
	}

	// DS1 maps have one PlayerStart; build an 8-car grid behind it, facing the way it faces.
	TArray<AActor*> Starts;
	UGameplayStatics::GetAllActorsOfClass(this, APlayerStart::StaticClass(), Starts);
	if (Starts.Num() >= 2)
	{
		// Hand-placed grid: use the level's own PlayerStarts, pole (nearest the start/finish gate) first.
		const FVector Line = Ordered[0];
		Starts.Sort([&Line](const AActor& A, const AActor& B) { return FVector::DistSquared(A.GetActorLocation(), Line) < FVector::DistSquared(B.GetActorLocation(), Line); });
		for (AActor* Start : Starts)
		{
			GridSpots.Add(Start);
		}
		UE_LOG(LogDS2Race, Log, TEXT("Grid: %d hand-placed PlayerStarts used as the grid."), GridSpots.Num());
	}
	else if (Starts.Num() == 1)
	{
		// DS1 maps ship one PlayerStart: generate an 8-car grid that follows the road behind it.
		BuildGridBehind(Starts[0]->GetActorLocation(), Starts[0]->GetActorRotation().Yaw, 8);
	}

	if (NumAIRequested > 0)
	{
		UE_LOG(LogDS2Race, Log, TEXT("This DS1 track has no AI track spline: racing without AI opponents (clock / human rivals only)."));
		NumAIRequested = 0;
	}
	if (ADS2RaceGameState* RaceGS = GetGameState<ADS2RaceGameState>())
	{
		RaceGS->AuthConfigureRoute(TotalLaps, Checkpoints.Num());
	}
	UE_LOG(LogDS2Race, Log, TEXT("Route built from %d DS1 BP_Checkpoint gates: ~%.0f m per lap (straight-line), %d laps, %d grid slots."),
		N, LoopLength / 100.0f, TotalLaps, GridSpots.Num());
	return true;
}

// ============================================================ timed checkpoint event (Phase 2)

ADS2PlayerState* ADS2RaceGameMode::FindLocalHumanPlayerState() const
{
	const ADS2RaceGameState* GS = GetGameState<ADS2RaceGameState>();
	if (!GS) return nullptr;
	for (APlayerState* BasePS : GS->PlayerArray)
	{
		ADS2PlayerState* PS = Cast<ADS2PlayerState>(BasePS);
		if (PS && !PS->IsABot() && Cast<APlayerController>(PS->GetOwner()))
		{
			return PS;
		}
	}
	return nullptr;
}

void ADS2RaceGameMode::MeasureRouteSegments(const APawn* FromPawn, float StraightLineScale, TArray<float>& OutSegmentsCm, float& OutApproachCm) const
{
	const int32 N = Checkpoints.Num();
	OutSegmentsCm.Reset(N);
	OutApproachCm = 0.0f;
	if (N < 2) return;

	if (bSprintRoute && RouteGateDistances.Num() == N)
	{
		// Sprint: gate 0 is the finish at the far end, so the drive order is grid -> 1 -> ... -> N-1 -> 0.
		// Segment 0 (normally finish -> gate 1 around a loop) becomes grid -> gate 1, which is what the start clock needs.
		for (int32 i = 0; i < N; ++i)
		{
			OutSegmentsCm.Add(i == 0 ? FMath::Abs(RouteGateDistances[1] - SprintGridDistance)
				: FMath::Abs(RouteGateDistances[(i + 1) % N] - RouteGateDistances[i]));
		}
		OutApproachCm = 0.0f;
		return;
	}
	const float SplineLen = RouteSpline ? RouteSpline->GetSplineLength() : 0.0f;
	if (RouteSpline && SplineLen > 0.0f)
	{
		// Distance along the same spline the gates were generated from: the real driving line, corners included.
		auto Along = [this](const FVector& P) { return RouteSpline->GetDistanceAlongSplineAtLocation(P, ESplineCoordinateSpace::World); };
		auto Forward = [SplineLen](float From, float To) { float D = FMath::Fmod(To - From, SplineLen); return D < 0.0f ? D + SplineLen : D; };
		TArray<float> D;
		for (const ADS2RaceCheckpoint* CP : Checkpoints) D.Add(Along(CP->GetActorLocation()));
		for (int32 i = 0; i < N; ++i) OutSegmentsCm.Add(Forward(D[i], D[(i + 1) % N]));
		if (FromPawn)
		{
			const float A = Forward(Along(FromPawn->GetActorLocation()), D[0]);
			OutApproachCm = A < SplineLen * 0.5f ? A : FVector::Dist(FromPawn->GetActorLocation(), Checkpoints[0]->GetActorLocation());
		}
		return;
	}
	// DS1 gates: no spline, so straight lines between gates, scaled up for the road between them.
	for (int32 i = 0; i < N; ++i)
	{
		OutSegmentsCm.Add(FVector::Dist(Checkpoints[i]->GetActorLocation(), Checkpoints[(i + 1) % N]->GetActorLocation()) * StraightLineScale);
	}
	if (FromPawn)
	{
		OutApproachCm = FVector::Dist(FromPawn->GetActorLocation(), Checkpoints[0]->GetActorLocation()) * StraightLineScale;
	}
}

bool ADS2RaceGameMode::ConfigureTimedClock()
{
	ADS2RaceGameState* GS = GetGameState<ADS2RaceGameState>();
	const UDS2TimedEventCatalog* Timed = UDS2TimedEventCatalog::Get();
	const FDS2TimedTrackTuning* Track = Timed->FindTrack(ActiveTrackId);
	const FDS2TimedDifficultyTuning* Tuning = Timed->FindDifficulty(EventDifficulty);
	const ADS2PlayerState* PS = FindLocalHumanPlayerState();
	if (!GS || !Track || !Tuning || Checkpoints.Num() < 2)
	{
		UE_LOG(LogDS2Race, Error, TEXT("TIMED: cannot configure the clock (route %d gates)."), Checkpoints.Num());
		return false;
	}

	TArray<float> SegmentsCm;
	float ApproachCm = 0.0f;
	MeasureRouteSegments(PS ? PS->GetPawn() : nullptr, Track->StraightLineRouteScale, SegmentsCm, ApproachCm);
	TArray<float> SegmentSeconds;
	float StartSeconds = 0.0f;
	UDS2TimedEventCatalog::ComputeClockBudget(SegmentsCm, ApproachCm, *Tuning, SegmentSeconds, StartSeconds);
	if (!TimedClock.Configure(Checkpoints.Num(), TotalLaps, SegmentSeconds, StartSeconds))
	{
		UE_LOG(LogDS2Race, Error, TEXT("TIMED: invalid clock budget."));
		return false;
	}
	SpawnTimedGateVisuals();

	float LapCm = 0.0f, LapSeconds = 0.0f;
	for (int32 i = 0; i < SegmentsCm.Num(); ++i) { LapCm += SegmentsCm[i]; LapSeconds += SegmentSeconds[i]; }
	// Total time available if every gate is cleared: start + every bonus except the one for the final crossing.
	const float TotalBudget = StartSeconds + LapSeconds * TotalLaps - SegmentSeconds[0];
	GS->AuthSetTimedClock(StartSeconds, 0, TimedClock.GetTotalGatesToClear());
	UE_LOG(LogDS2Race, Log, TEXT("TIMED: route %s, lap %.0f m in %d gates (segments %.0f-%.0f m), approach %.0f m. %s @ %.0f km/h: start %.1fs, lap budget %.1fs, run budget %.1fs for %.0f m."),
		RouteSpline ? TEXT("spline") : TEXT("straight-line"), LapCm / 100.0f, SegmentsCm.Num(),
		FMath::Min(SegmentsCm) / 100.0f, FMath::Max(SegmentsCm) / 100.0f, ApproachCm / 100.0f,
		*UDS2TimedEventCatalog::GetDifficultyLabel(EventDifficulty).ToString(), Tuning->ReferenceSpeedKmh,
		StartSeconds, LapSeconds, TotalBudget, (ApproachCm + LapCm * TotalLaps) / 100.0f);
	return true;
}

void ADS2RaceGameMode::UpdateTimedProgress()
{
	if (bTimedRunEnded) return;
	ADS2RaceGameState* GS = GetGameState<ADS2RaceGameState>();
	ADS2PlayerState* PS = FindLocalHumanPlayerState();
	APawn* Pawn = PS ? PS->GetPawn() : nullptr;
	const float Now = GetRaceTimeNow();

	if (TimedClock.UpdateExpiry(Now))
	{
		UE_LOG(LogDS2Race, Log, TEXT("TIMED: TIME UP at %.3fs after %d/%d checkpoints (lap %d)."), Now,
			TimedClock.GetGatesCleared(), TimedClock.GetTotalGatesToClear(), TimedClock.GetLap());
		EndTimedRun();
		return;
	}
	if (!GS || !PS || !Pawn || PS->HasFinishedRace()) return;

	const FVector Loc = Pawn->GetActorLocation();
	const FVector Vel = Pawn->GetVelocity();
	TSet<int32> InsideNow;
	for (int32 i = 0; i < Checkpoints.Num(); ++i)
	{
		if (Checkpoints[i] && Checkpoints[i]->ContainsPoint(Loc)) InsideNow.Add(i);
	}
	for (const int32 Gate : InsideNow)
	{
		if (TimedGatesInside.Contains(Gate)) continue; // still inside since last tick: one entry = one crossing

		const bool bForward = FVector::DotProduct(Vel, Checkpoints[Gate]->GetDrivingDirection()) >= -TimedWrongWayCmPerSecond;
		float Bonus = 0.0f;
		const EDS2GateResult Result = TimedClock.OnGateEntered(Gate, Now, bForward, Bonus);
		switch (Result)
		{
		case EDS2GateResult::Accepted:
			if (Gate == 0)
			{
				PS->AuthCompleteLap(TimedClock.GetLastLapSeconds(), Now);
				UE_LOG(LogDS2Race, Log, TEXT("TIMED: lap %d done in %.3fs."), TimedClock.GetLap() - 1, TimedClock.GetLastLapSeconds());
			}
			PS->AuthSetRaceProgress(TimedClock.GetLap(), TimedClock.GetNextGate());
			RefreshTimedGateVisuals();
#if !UE_BUILD_SHIPPING
			{
				// Verification hook: -DS2DevRewindAt=<gate>,<target> puts the car back before an already-cleared
				// gate once, so real driving goes through cleared checkpoints again (duplicate prevention test).
				static bool bRewindDone = false;
				FString Rewind;
				FString AtStr, ToStr;
				if (!bRewindDone && FParse::Value(FCommandLine::Get(), TEXT("DS2DevRewindAt="), Rewind, false) && Rewind.Split(TEXT(","), &AtStr, &ToStr)
					&& TimedClock.GetGatesCleared() == FCString::Atoi(*AtStr))
				{
					bRewindDone = true;
					DebugTeleportToGate(FCString::Atoi(*ToStr));
				}
			}
#endif
			GS->AuthPushTimeBonus(Bonus, TimedClock.GetDeadline(), TimedClock.GetGatesCleared());
			UE_LOG(LogDS2Race, Log, TEXT("TIMED: checkpoint %d (%d/%d, lap %d) at %.2fs: +%.2fs, %.2fs left."), Gate,
				TimedClock.GetGatesCleared(), TimedClock.GetTotalGatesToClear(), TimedClock.GetLap(), Now, Bonus, TimedClock.GetRemaining(Now));
			break;
		case EDS2GateResult::Finished:
			PS->AuthCompleteLap(TimedClock.GetLastLapSeconds(), Now);
			PS->AuthSetRaceProgress(TimedClock.GetLap(), 0);
			PS->AuthFinishRace(Now);
			UE_LOG(LogDS2Race, Log, TEXT("TIMED: FINISHED in %.3fs with %.2fs left (%d/%d checkpoints, best lap %.3fs)."), Now,
				TimedClock.GetRemainingAtEnd(), TimedClock.GetGatesCleared(), TimedClock.GetTotalGatesToClear(), TimedClock.GetBestLapSeconds());
			EndTimedRun();
			return;
		default:
			UE_LOG(LogDS2Race, Log, TEXT("TIMED: checkpoint %d not counted at %.2fs: %s (next is %d, lap %d)."), Gate, Now,
				*UEnum::GetDisplayValueAsText(Result).ToString(), TimedClock.GetNextGate(), TimedClock.GetLap());
			break;
		}
	}
	TimedGatesInside = MoveTemp(InsideNow);
}

void ADS2RaceGameMode::EndTimedRun()
{
	if (bTimedRunEnded) return;
	bTimedRunEnded = true;
	for (UStaticMeshComponent* V : TimedGateVisuals) if (V) V->SetVisibility(false);
	if (ADS2RaceGameState* GS = GetGameState<ADS2RaceGameState>())
	{
		GS->AuthEndTimedRun(TimedClock.GetOutcome(), TimedClock.GetRemainingAtEnd(), TimedClock.GetGatesCleared());
	}
	EndRace();
}

void ADS2RaceGameMode::SpawnTimedGateVisuals()
{
	// DS1 maps place BP_Checkpoint actors with their own ring: hide them so only the managed markers
	// (next gates only, finish hidden until the last lap) are shown.
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (It->GetClass()->GetName().StartsWith(TEXT("BP_Checkpoint"))) It->SetActorHiddenInGame(true);
	}
	const UDS2TimedEventCatalog* Timed = UDS2TimedEventCatalog::Get();
	UStaticMesh* Mesh = Timed->CheckpointMesh.LoadSynchronous();
	if (!Mesh || TimedGateVisuals.Num() > 0)
	{
		if (!Mesh) UE_LOG(LogDS2Race, Warning, TEXT("TIMED: no checkpoint mesh set in DA_DS2TimedEvents."));
		return;
	}
	// Size and seat the ring from its actual vertices (the asset's bounds box is padded, which left the ring floating).
	FBox Geo(ForceInit);
	if (const FStaticMeshRenderData* RD = Mesh->GetRenderData(); RD && RD->LODResources.Num() > 0)
	{
		const FPositionVertexBuffer& Pos = RD->LODResources[0].VertexBuffers.PositionVertexBuffer;
		for (uint32 v = 0; v < Pos.GetNumVertices(); ++v)
		{
			Geo += FVector(Pos.VertexPosition(v));
		}
	}
	if (!Geo.IsValid)
	{
		Geo = Mesh->GetBoundingBox();
	}
	const FBoxSphereBounds MB(Geo);
	const FVector Ext = MB.BoxExtent;
	const bool bAcrossIsX = Ext.X > Ext.Y;
	const float Across = 2.0f * FMath::Max(1.0f, FMath::Max(Ext.X, Ext.Y));
	const float Scale = FMath::Clamp(Timed->CheckpointVisualWidthCm / Across, 0.01f, 100.0f);
	const float ExtraYaw = bAcrossIsX ? 90.0f : 0.0f; // gate forward (X) is the driving direction; across is Y

	for (ADS2RaceCheckpoint* Gate : Checkpoints)
	{
		// Road surface under the gate: probe down from just above the route line, ignoring pawns and anything
		// without real geometry, so the ring stands on the asphalt instead of on whatever is overhead.
		// On road-spline stages the ring goes on the road centreline, square to the road's direction there,
		// whatever the gate actor's own rotation is (a few gates on curves were turned and looked edge-on).
		FVector Ground = Gate->GetActorLocation();
		float GateYaw = Gate->GetActorRotation().Yaw;
		if (bSprintRoute && RouteSpline && !bHandPlacedGates)
		{
			const float Key = RouteSpline->FindInputKeyClosestToWorldLocation(Ground);
			Ground = RouteSpline->GetLocationAtSplineInputKey(Key, ESplineCoordinateSpace::World);
			GateYaw = RouteSpline->GetDirectionAtSplineInputKey(Key, ESplineCoordinateSpace::World).Rotation().Yaw;
		}
		{
			FCollisionQueryParams Q(SCENE_QUERY_STAT(DS2GateVisual), true);
			for (TActorIterator<APawn> It(GetWorld()); It; ++It) Q.AddIgnoredActor(*It);
			TArray<FHitResult> Hits;
			if (bHandPlacedGates) Hits.Reset(); // placed by hand: the actor origin IS the ring centre
			else GetWorld()->LineTraceMultiByChannel(Hits, Ground + FVector(0, 0, 250), Ground - FVector(0, 0, 3000), ECC_Visibility, Q);
			FCollisionObjectQueryParams Statics(ECC_WorldStatic);
			FHitResult Hit;
			if (!bHandPlacedGates && GetWorld()->LineTraceSingleByObjectType(Hit, Ground + FVector(0, 0, 250), Ground - FVector(0, 0, 3000), Statics, Q))
			{
				Ground = Hit.ImpactPoint;
			}
			else if (Hits.Num() > 0)
			{
				Ground = Hits.Last().ImpactPoint;
			}
			if (TimedGateVisuals.Num() == 0)
			{
				UE_LOG(LogDS2Race, Log, TEXT("TIMED: gate 0 route Z %.0f, road Z %.0f (%s)."), Gate->GetActorLocation().Z, Ground.Z,
					Hit.GetActor() ? *Hit.GetActor()->GetName() : TEXT("no static hit"));
			}
		}
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Gate, NAME_None, RF_Transient);
		C->SetStaticMesh(Mesh);
		C->SetMobility(EComponentMobility::Movable);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision); // marker only: never an obstacle or a trigger
		C->SetCanEverAffectNavigation(false);
		C->CastShadow = false;
		C->SetupAttachment(Gate->GetRootComponent());
		C->SetUsingAbsoluteScale(true);   // the gate box is non-uniformly scaled; the marker keeps its own proportions
		C->SetUsingAbsoluteRotation(true);
		C->RegisterComponent();
		const FRotator Rot(0.0f, GateYaw + ExtraYaw, 0.0f);
		C->SetWorldScale3D(FVector(Scale));
		C->SetWorldRotation(Rot);
		// Put the mesh's bounds centre over the gate and its bottom on the road.
		TimedGateMeshBounds = MB;
		TimedGateHeightOffset = bHandPlacedGates ? 0.0f : Timed->CheckpointVisualHeightOffsetCm;
		TimedGateVisuals.Add(C);
		// Hand-placed gates carry their own ring scale (set in the editor); same axis swap as the actor's preview.
		const FVector Mul = !bHandPlacedGates ? FVector(1.0) : (bAcrossIsX ? FVector(Gate->RingScale.Y, Gate->RingScale.X, Gate->RingScale.Z) : Gate->RingScale);
		TimedGateVisualBaseScale.Add(FVector(Scale) * Mul);
		TimedGateGround.Add(Ground);
		TimedGateRot.Add(Rot);
		PlaceTimedGateVisual(TimedGateVisuals.Num() - 1, 1.0f);
	}
	UE_LOG(LogDS2Race, Log, TEXT("TIMED: %d '%s' checkpoint markers (geometry %.0f x %.0f x %.0f cm vs asset bounds %.0f x %.0f x %.0f, scale %.2f -> %.0f cm across the road)."),
		TimedGateVisuals.Num(), *Mesh->GetName(), Ext.X * 2, Ext.Y * 2, Ext.Z * 2,
		Mesh->GetBounds().BoxExtent.X * 2, Mesh->GetBounds().BoxExtent.Y * 2, Mesh->GetBounds().BoxExtent.Z * 2, Scale, Across * Scale);
	RefreshTimedGateVisuals();
}

void ADS2RaceGameMode::RefreshTimedGateVisuals()
{
	const int32 N = TimedGateVisuals.Num();
	if (N == 0) return;
	const int32 Ahead = UDS2TimedEventCatalog::Get()->VisibleCheckpointsAhead;
	const bool bFinalLap = TimedClock.GetLap() >= TimedClock.GetLaps();
	TArray<bool> Visible;
	Visible.Init(false, N);
	for (int32 k = 0; k < Ahead; ++k)
	{
		const int32 Gate = (TimedClock.GetNextGate() + k) % N;
		Visible[Gate] = true;
		if (Gate == 0 && bFinalLap) break; // nothing after the finish line
	}
	for (int32 i = 0; i < N; ++i)
	{
		if (UStaticMeshComponent* V = TimedGateVisuals[i])
		{
			V->SetVisibility(Visible[i]);
			PlaceTimedGateVisual(i, 1.0f);
		}
	}
}

void ADS2RaceGameMode::AnimateTimedGateVisuals(float DeltaSeconds)
{
	if (RaceMode != EDS2RaceMode::TimedCheckpoint || bTimedRunEnded) return;
	TimedVisualClock += DeltaSeconds;
	// Breathing: the next gate swells +-7% on a slow sine (~0.8 Hz); later visible gates breathe gently (+-3%).
	// PlaceTimedGateVisual re-seats the ring each frame so its bottom stays on the road while it breathes.
	const int32 N = TimedGateVisuals.Num();
	for (int32 i = 0; i < N; ++i)
	{
		UStaticMeshComponent* V = TimedGateVisuals[i];
		if (!V || !V->IsVisible()) continue;
		const bool bNext = (i == TimedClock.GetNextGate() % N);
		const float Amp = bNext ? 0.07f : 0.03f;
		PlaceTimedGateVisual(i, 1.0f + Amp * FMath::Sin(TimedVisualClock * 2.0f * PI * 0.8f));
	}
}

void ADS2RaceGameMode::PlaceTimedGateVisual(int32 Index, float ScaleMul)
{
	UStaticMeshComponent* C = TimedGateVisuals.IsValidIndex(Index) ? TimedGateVisuals[Index].Get() : nullptr;
	if (!C || !TimedGateGround.IsValidIndex(Index)) return;
	const FVector Scale = TimedGateVisualBaseScale[Index] * ScaleMul;
	const FVector Ground = TimedGateGround[Index];
	const FRotator Rot = TimedGateRot[Index];
	const FBoxSphereBounds& MB = TimedGateMeshBounds;
	// Ring centre sits on the road surface: the lower half is buried, so the visible part is a semicircle
	// arch spanning the road (design choice 2026-12-08). Breathing scales around that centre, so the arch
	// grows and shrinks while its feet stay on the road.
	const FVector CentreOffset = Rot.RotateVector(MB.Origin * Scale);
	C->SetWorldScale3D(Scale);
	C->SetWorldLocation(FVector(Ground.X - CentreOffset.X, Ground.Y - CentreOffset.Y, Ground.Z - CentreOffset.Z + TimedGateHeightOffset));
}


bool ADS2RaceGameMode::DebugTeleportToGate(int32 GateIndex)
{
#if UE_BUILD_SHIPPING
	return false;
#else
	const ADS2PlayerState* PS = FindLocalHumanPlayerState();
	APawn* Pawn = PS ? PS->GetPawn() : nullptr;
	if (!Pawn || !Checkpoints.IsValidIndex(GateIndex)) return false;
	const ADS2RaceCheckpoint* Gate = Checkpoints[GateIndex];
	const FVector Dir = Gate->GetDrivingDirection().GetSafeNormal2D();
	FVector Loc = Gate->GetActorLocation() - Dir * 2500.0f;
	FHitResult Hit;
	if (GetWorld()->LineTraceSingleByChannel(Hit, Loc + FVector(0, 0, 800), Loc - FVector(0, 0, 2000), ECC_Visibility, FCollisionQueryParams(SCENE_QUERY_STAT(DS2Teleport), false, Pawn)))
	{
		Loc = Hit.ImpactPoint + FVector(0, 0, 90);
	}
	Pawn->SetActorLocationAndRotation(Loc, FRotator(0.0f, Dir.Rotation().Yaw, 0.0f), false, nullptr, ETeleportType::ResetPhysics);
	if (UPrimitiveComponent* Root = Cast<UPrimitiveComponent>(Pawn->GetRootComponent()))
	{
		Root->SetPhysicsLinearVelocity(FVector::ZeroVector);
		Root->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
	}
	UE_LOG(LogDS2Race, Warning, TEXT("DEV: teleported the local car 25 m before checkpoint %d."), GateIndex);
	return true;
#endif
}

#if !UE_BUILD_SHIPPING
static FAutoConsoleCommandWithWorldAndArgs GDS2TeleportToGateCmd(
	TEXT("DS2.Race.TeleportToGate"),
	TEXT("Development only: DS2.Race.TeleportToGate <index> puts the local car 25 m before that race checkpoint."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		ADS2RaceGameMode* GM = World ? World->GetAuthGameMode<ADS2RaceGameMode>() : nullptr;
		if (GM && Args.Num() > 0)
		{
			GM->DebugTeleportToGate(FCString::Atoi(*Args[0]));
		}
	}));
#endif
