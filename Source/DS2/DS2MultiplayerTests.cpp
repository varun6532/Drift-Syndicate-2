#if WITH_DEV_AUTOMATION_TESTS

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/StaticMeshComponent.h"
#include "DS2CatalogSubsystem.h"
#include "DS2LobbyGameMode.h"
#include "DS2LobbyGameState.h"
#include "DS2LobbyPlayerController.h"
#include "DS2LobbyWidget.h"
#include "DS2MultiplayerWidget.h"
#include "DS2OnlineSubsystem.h"
#include "DS2PlayerProfileSubsystem.h"
#include "DS2PlayerState.h"
#include "DS2RaceGameMode.h"
#include "DS2VehiclePreviewActor.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/WorldSettings.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"

namespace
{
	UWorld* CreateTestWorldWithGameMode(TSubclassOf<AGameModeBase> GameModeClass, UGameInstance* InGameInstance)
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
		if (!World)
		{
			return nullptr;
		}
		World->SetGameInstance(InGameInstance);
		FWorldContext& WorldContext = GEngine->CreateNewWorldContext(EWorldType::Game);
		WorldContext.SetCurrentWorld(World);
		World->InitializeActorsForPlay(FURL());
		if (GameModeClass)
		{
			World->GetWorldSettings()->DefaultGameMode = GameModeClass;
			World->SetGameMode(FURL());
		}
		World->BeginPlay();
		return World;
	}

	void DestroyTestWorld(UWorld* World)
	{
		if (!World)
		{
			return;
		}
		World->EndPlay(EEndPlayReason::Quit);
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDS2CatalogValidationTest,
	"DS2.Catalog.Validation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FDS2CatalogValidationTest::RunTest(const FString& Parameters)
{
	UGameInstance* GI = NewObject<UGameInstance>(GEngine);
	GI->Init();
	UDS2CatalogSubsystem* Catalog = GI->GetSubsystem<UDS2CatalogSubsystem>();
	TestNotNull(TEXT("CatalogSubsystem exists"), Catalog);
	if (!Catalog)
	{
		GI->Shutdown();
		return false;
	}

	const TArray<FDS2VehicleDefinition> Vehicles = Catalog->GetAllVehicles();
	TestEqual(TEXT("Catalog contains the 6 DS2 cars + 4 DriftMaster demo cars"), Vehicles.Num(), 10);

	for (const FName ExpectedId : { FName("tyae8"), FName("mks7"), FName("kerosene"), FName("opamp"), FName("ebcollector"), FName("toxec"), FName("drift"), FName("gt"), FName("offroad"), FName("tuner") })
	{
		TestTrue(FString::Printf(TEXT("Vehicle '%s' is valid"), *ExpectedId.ToString()), Catalog->IsValidVehicleId(ExpectedId));
		UClass* PawnClass = Catalog->ResolveDriveableVehicleClass(ExpectedId);
		TestNotNull(FString::Printf(TEXT("Vehicle '%s' resolves driveable Pawn class"), *ExpectedId.ToString()), PawnClass);
		if (PawnClass)
		{
			TestTrue(TEXT("Driveable class inherits APawn"), PawnClass->IsChildOf(APawn::StaticClass()));
		}
	}

	TestFalse(TEXT("Arbitrary vehicle ID rejected"), Catalog->IsValidVehicleId(FName("hacker_car")));
	TestNull(TEXT("Arbitrary vehicle ID resolves nullptr"), Catalog->ResolveDriveableVehicleClass(FName("/Game/Fake/Car")));

	const TArray<FDS2TrackDefinition> Tracks = Catalog->GetAllTracks();
	TestTrue(TEXT("Catalog contains at least 2 existing tracks"), Tracks.Num() >= 2);
	TestTrue(TEXT("desert map exists"), Catalog->DoesTrackMapExist(FName("desert")));
	TestTrue(TEXT("gunma map exists"), Catalog->DoesTrackMapExist(FName("gunma")));
	TestFalse(TEXT("Invalid track rejected"), Catalog->DoesTrackMapExist(FName("fake_track")));
	// Final-build track list: exactly the five DS2 maps; DriftMaster demo maps are not playable.
	TestEqual(TEXT("Exactly 5 playable tracks"), Tracks.Num(), 5);
	for (const TCHAR* Id : { TEXT("desert"), TEXT("kashmir"), TEXT("sakura"), TEXT("gunma"), TEXT("haruna") })
	{
		TestTrue(FString::Printf(TEXT("%s playable"), Id), Catalog->DoesTrackMapExist(FName(Id)));
	}
	TestFalse(TEXT("Drift Master Circuit not playable"), Catalog->IsValidTrackId(FName("main_circuit")));
	TestFalse(TEXT("Compact Arena not playable"), Catalog->IsValidTrackId(FName("compact_circuit")));

	GI->Shutdown();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDS2VehiclePersistenceAndLockingTest,
	"DS2.Online.VehiclePersistenceAndLocking",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FDS2VehiclePersistenceAndLockingTest::RunTest(const FString& Parameters)
{
	// Fresh automation profile: owns only the starter car.
	UGameplayStatics::DeleteGameInSlot(UDS2PlayerProfileSubsystem::AutomationSlotName, UDS2PlayerProfileSubsystem::UserIndex);
	UGameplayStatics::DeleteGameInSlot(FString(UDS2PlayerProfileSubsystem::AutomationSlotName) + TEXT("_backup"), UDS2PlayerProfileSubsystem::UserIndex);
	UGameInstance* GI = NewObject<UGameInstance>(GEngine);
	GI->Init();
	UDS2OnlineSubsystem* OnlineSub = GI->GetSubsystem<UDS2OnlineSubsystem>();
	TestNotNull(TEXT("DS2OnlineSubsystem exists"), OnlineSub);
	if (!OnlineSub)
	{
		GI->Shutdown();
		return false;
	}

	TestTrue(TEXT("New profile selects its owned starter car"), OnlineSub->HasValidSelectedVehicle());
	TestEqual(TEXT("Starter car is the TYAE8"), OnlineSub->GetSelectedVehicleId(), FName("tyae8"));
	TestFalse(TEXT("Reject arbitrary asset path as vehicle ID"), OnlineSub->SetSelectedVehicleId(FName("/Game/Hack/Car")));
	TestFalse(TEXT("Reject a valid catalog car the player does not own ('mks7')"), OnlineSub->SetSelectedVehicleId(FName("mks7")));
	TestFalse(TEXT("Reject a demo car that can never be owned ('gt')"), OnlineSub->SetSelectedVehicleId(FName("gt")));
	TestTrue(TEXT("Accept the owned car 'tyae8'"), OnlineSub->SetSelectedVehicleId(FName("tyae8")));
	TestEqual(TEXT("SelectedVehicleId persisted"), OnlineSub->GetSelectedVehicleId(), FName("tyae8"));

	// Verify PlayerState locking immutability
	ADS2PlayerState* PS = NewObject<ADS2PlayerState>();
	PS->AuthSetInitialVehicle(FName("gt"), true);
	TestTrue(TEXT("Vehicle marked locked"), PS->IsVehicleLocked());
	PS->AuthSetInitialVehicle(FName("drift"), true);
	TestEqual(TEXT("Vehicle remains immutable once locked"), PS->GetSelectedVehicleId(), FName("gt"));

	GI->Shutdown();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDS2LobbyAuthorityAndSecurityTest,
	"DS2.Lobby.AuthorityAndSecurity",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FDS2LobbyAuthorityAndSecurityTest::RunTest(const FString& Parameters)
{
	UGameplayStatics::DeleteGameInSlot(UDS2PlayerProfileSubsystem::AutomationSlotName, UDS2PlayerProfileSubsystem::UserIndex);
	UGameplayStatics::DeleteGameInSlot(FString(UDS2PlayerProfileSubsystem::AutomationSlotName) + TEXT("_backup"), UDS2PlayerProfileSubsystem::UserIndex);
	UGameInstance* GI = NewObject<UGameInstance>(GEngine);
	GI->Init();
	UWorld* World = CreateTestWorldWithGameMode(ADS2LobbyGameMode::StaticClass(), GI);
	TestNotNull(TEXT("Test lobby world created"), World);
	if (!World)
	{
		GI->Shutdown();
		return false;
	}

	ADS2LobbyGameMode* LobbyGM = World->GetAuthGameMode<ADS2LobbyGameMode>();
	ADS2LobbyGameState* LobbyGS = World->GetGameState<ADS2LobbyGameState>();
	TestNotNull(TEXT("LobbyGameMode active"), LobbyGM);
	TestNotNull(TEXT("LobbyGameState active"), LobbyGS);

	ADS2LobbyPlayerController* HostPC = World->SpawnActor<ADS2LobbyPlayerController>();
	ADS2LobbyPlayerController* ClientPC = World->SpawnActor<ADS2LobbyPlayerController>();

	ADS2PlayerState* HostPS = HostPC->GetPlayerState<ADS2PlayerState>();
	ADS2PlayerState* ClientPS = ClientPC->GetPlayerState<ADS2PlayerState>();
	TestNotNull(TEXT("Host PlayerState created"), HostPS);
	TestNotNull(TEXT("Client PlayerState created"), ClientPS);

	HostPS->AuthSetHost(true);
	HostPS->AuthSetLobbySlotIndex(0);
	ClientPS->AuthSetHost(false);
	ClientPS->AuthSetLobbySlotIndex(1);

	// 1. Host-side catalog validation: demo / non-ownable cars are refused, ownable DS2 cars are accepted.
	//    These test controllers have no LocalPlayer, so both act like REMOTE players: the host cannot see a
	//    remote player's save, so it enforces "real, ownable DS2 car" only (ownership is checked on the
	//    player's device; see Docs/DS2_ECONOMY.md). The host's own-profile ownership check needs a local PC.
	LobbyGM->HandleSubmitInitialProfile(ClientPC, FName("gt"), TEXT("ClientDriver"));
	TestFalse(TEXT("Demo car 'gt' rejected by the host (not ownable)"), ClientPS->IsVehicleLocked());
	LobbyGM->HandleSubmitInitialProfile(ClientPC, FName("hacker_car"), TEXT("ClientDriver"));
	TestFalse(TEXT("Unknown car rejected by the host"), ClientPS->IsVehicleLocked());
	LobbyGM->HandleSubmitInitialProfile(HostPC, FName("tyae8"), TEXT("HostDriver"));
	LobbyGM->HandleSubmitInitialProfile(ClientPC, FName("mks7"), TEXT("ClientDriver"));
	TestEqual(TEXT("Host vehicle locked as tyae8"), HostPS->GetSelectedVehicleId(), FName("tyae8"));
	TestEqual(TEXT("Remote client's ownable car accepted"), ClientPS->GetSelectedVehicleId(), FName("mks7"));
	TestTrue(TEXT("Client vehicle is locked"), ClientPS->IsVehicleLocked());

	// 2. Client tries to switch vehicle in lobby -> MUST BE REJECTED
	LobbyGM->HandleSubmitInitialProfile(ClientPC, FName("ebcollector"), TEXT("ClientDriver"));
	TestEqual(TEXT("Client vehicle unchanged after switch attempt"), ClientPS->GetSelectedVehicleId(), FName("mks7"));

	// 3. Non-host client tries to change track -> MUST BE REJECTED
	const FName InitialTrack = LobbyGS->GetSelectedTrackId();
	LobbyGM->HandleSelectTrack(ClientPC, FName("gunma"));
	TestEqual(TEXT("Track unchanged when non-host requests change"), LobbyGS->GetSelectedTrackId(), InitialTrack);

	// 4. Host tries to select non-existent track -> MUST BE REJECTED
	LobbyGM->HandleSelectTrack(HostPC, FName("invalid_track"));
	TestEqual(TEXT("Invalid track rejected even from host"), LobbyGS->GetSelectedTrackId(), InitialTrack);

	// 5. Host selects valid track -> SUCCEEDS
	LobbyGM->HandleSelectTrack(HostPC, FName("gunma"));
	TestEqual(TEXT("Host track selection applied"), LobbyGS->GetSelectedTrackId(), FName("gunma"));

	// 6. Readiness gating
	LobbyGM->HandleSetReady(HostPC, true);
	TestFalse(TEXT("Lobby not ready to start while client is not ready"), LobbyGS->CanStartRace());

	LobbyGM->HandleSetReady(ClientPC, true);
	TestTrue(FString::Printf(TEXT("Lobby ready to start when all players are ready (Players=%d, Status='%s')"),
		LobbyGS->PlayerArray.Num(), *LobbyGS->GetLobbyStatusMessage()), LobbyGS->CanStartRace());

	DestroyTestWorld(World);
	GI->Shutdown();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDS2PreviewNonDriveableTest,
	"DS2.Preview.NonDriveableShowroom",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FDS2PreviewNonDriveableTest::RunTest(const FString& Parameters)
{
	UGameInstance* GI = NewObject<UGameInstance>(GEngine);
	GI->Init();
	UDS2CatalogSubsystem* Catalog = GI->GetSubsystem<UDS2CatalogSubsystem>();
	UWorld* World = CreateTestWorldWithGameMode(nullptr, GI);
	TestNotNull(TEXT("Test world created"), World);

	ADS2VehiclePreviewActor* Preview = World->SpawnActor<ADS2VehiclePreviewActor>();
	TestNotNull(TEXT("Preview actor spawned"), Preview);
	TestFalse(TEXT("Preview actor does not replicate"), Preview->GetIsReplicated());

	for (const FDS2VehicleDefinition& Def : Catalog->GetAllVehicles())
	{
		Preview->ApplyVehicleDefinition(Def);
		TestEqual(TEXT("Applied VehicleId matches"), Preview->GetCurrentVehicleId(), Def.VehicleId);
		TArray<UStaticMeshComponent*> MeshComps;
		Preview->GetComponents<UStaticMeshComponent>(MeshComps);
		TestEqual(TEXT("Preview has body + 4 wheel StaticMeshComponents"), MeshComps.Num(), 5);
		for (const UStaticMeshComponent* Comp : MeshComps)
		{
			TestNotNull(TEXT("Preview mesh assigned"), Comp->GetStaticMesh().Get());
			TestFalse(TEXT("Preview mesh has no physics simulation"), Comp->IsSimulatingPhysics());
			TestEqual(TEXT("Preview mesh has NoCollision"), Comp->GetCollisionEnabled(), ECollisionEnabled::NoCollision);
		}
	}

	DestroyTestWorld(World);
	GI->Shutdown();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDS2WidgetsBuildTest,
	"DS2.Widgets.BuildAndConstruct",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FDS2WidgetsBuildTest::RunTest(const FString& Parameters)
{
	UGameInstance* GI = NewObject<UGameInstance>(GEngine);
	GI->Init();
	UWorld* World = CreateTestWorldWithGameMode(nullptr, GI);

	UClass* WBPClass = LoadClass<UDS2MultiplayerWidget>(nullptr, TEXT("/Game/DriftMaster/Blueprints/Hud/WBP_Multiplayer.WBP_Multiplayer_C"));
	TestNotNull(TEXT("WBP_Multiplayer loads as UDS2MultiplayerWidget subclass"), WBPClass);

	if (WBPClass)
	{
		UDS2MultiplayerWidget* MenuWidget = CreateWidget<UDS2MultiplayerWidget>(World, WBPClass);
		TestNotNull(TEXT("WBP_Multiplayer instantiated"), MenuWidget);
		if (MenuWidget)
		{
			MenuWidget->TakeWidget();
			TestNotNull(TEXT("WBP_Multiplayer built root widget"), MenuWidget->GetRootWidget());
		}
	}

	UDS2LobbyWidget* LobbyWidget = CreateWidget<UDS2LobbyWidget>(World, UDS2LobbyWidget::StaticClass());
	TestNotNull(TEXT("UDS2LobbyWidget instantiated"), LobbyWidget);
	if (LobbyWidget)
	{
		LobbyWidget->TakeWidget();
		TestNotNull(TEXT("UDS2LobbyWidget built root widget"), LobbyWidget->GetRootWidget());
	}

	DestroyTestWorld(World);
	GI->Shutdown();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDS2RaceVehicleResolutionTest,
	"DS2.Race.VehicleResolutionAndGrid",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FDS2RaceVehicleResolutionTest::RunTest(const FString& Parameters)
{
	UGameInstance* GI = NewObject<UGameInstance>(GEngine);
	GI->Init();
	UWorld* World = CreateTestWorldWithGameMode(ADS2RaceGameMode::StaticClass(), GI);
	TestNotNull(TEXT("Test race world created"), World);
	if (!World)
	{
		GI->Shutdown();
		return false;
	}

	ADS2RaceGameMode* RaceGM = World->GetAuthGameMode<ADS2RaceGameMode>();
	TestNotNull(TEXT("ADS2RaceGameMode active"), RaceGM);

	APlayerStart* Start0 = World->SpawnActor<APlayerStart>(FVector(0.0, 0.0, 100.0), FRotator::ZeroRotator);
	APlayerStart* Start1 = World->SpawnActor<APlayerStart>(FVector(600.0, 0.0, 100.0), FRotator::ZeroRotator);
	TestNotNull(TEXT("Grid starts spawned"), Start0);
	TestNotNull(TEXT("Grid start 1 spawned"), Start1);

	APlayerController* P1 = World->SpawnActor<APlayerController>();
	ADS2PlayerState* PS1 = P1->GetPlayerState<ADS2PlayerState>();
	PS1->AuthSetLobbySlotIndex(0);
	PS1->AuthSetInitialVehicle(FName("gt"), true);

	APlayerController* P2 = World->SpawnActor<APlayerController>();
	ADS2PlayerState* PS2 = P2->GetPlayerState<ADS2PlayerState>();
	PS2->AuthSetLobbySlotIndex(1);
	PS2->AuthSetInitialVehicle(FName("offroad"), true);

	UClass* Class1 = RaceGM->GetDefaultPawnClassForController(P1);
	UClass* Class2 = RaceGM->GetDefaultPawnClassForController(P2);
	TestNotNull(TEXT("Player 1 resolved DriftMaster class"), Class1);
	TestNotNull(TEXT("Player 2 resolved DriftMaster class"), Class2);
	if (Class1 && Class2)
	{
		TestTrue(TEXT("Player 1 gets BP_GTDemo"), Class1->GetName().Contains(TEXT("BP_GTDemo")));
		TestTrue(TEXT("Player 2 gets BP_OffroadDemo"), Class2->GetName().Contains(TEXT("BP_OffroadDemo")));
	}

	AActor* ChosenStart1 = RaceGM->ChoosePlayerStart(P1);
	AActor* ChosenStart2 = RaceGM->ChoosePlayerStart(P2);
	TestNotNull(TEXT("Player 1 assigned start"), ChosenStart1);
	TestNotNull(TEXT("Player 2 assigned start"), ChosenStart2);
	TestNotEqual(TEXT("Players assigned distinct grid starts"), ChosenStart1, ChosenStart2);

	DestroyTestWorld(World);
	GI->Shutdown();
	return true;
}


// ===================== Race & drift rules (pure logic) =====================
#include "DS2DriftScoreComponent.h"
#include "DS2RaceGameMode.h"
#include "DS2RaceWidgets.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDS2RaceProgressMathTest,
	"DS2.Race.ProgressAndFormatting",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FDS2RaceProgressMathTest::RunTest(const FString& Parameters)
{
	// 4 gates (0 = line). Start of race: lap 1, next 1 -> 0 gates done.
	TestEqual(TEXT("start"), ADS2RaceGameMode::ComputeCompletedGates(1, 1, 4), 0);
	TestEqual(TEXT("passed gate 1"), ADS2RaceGameMode::ComputeCompletedGates(1, 2, 4), 1);
	TestEqual(TEXT("heading to line"), ADS2RaceGameMode::ComputeCompletedGates(1, 0, 4), 3);
	TestEqual(TEXT("lap 2 start"), ADS2RaceGameMode::ComputeCompletedGates(2, 1, 4), 4);
	TestTrue(TEXT("lap 2 ahead of lap 1"), ADS2RaceGameMode::ComputeCompletedGates(2, 1, 4) > ADS2RaceGameMode::ComputeCompletedGates(1, 0, 4));
	TestEqual(TEXT("not started"), ADS2RaceGameMode::ComputeCompletedGates(0, 0, 4), 0);

	TestEqual(TEXT("time"), UDS2RaceWidgetBase::FormatRaceTime(83.456f).ToString(), FString(TEXT("1:23.456")));
	TestEqual(TEXT("no time"), UDS2RaceWidgetBase::FormatRaceTime(0.0f).ToString(), FString(TEXT("--:--.---")));
	TestEqual(TEXT("1st"), UDS2RaceWidgetBase::FormatOrdinal(1).ToString(), FString(TEXT("1st")));
	TestEqual(TEXT("12th"), UDS2RaceWidgetBase::FormatOrdinal(12).ToString(), FString(TEXT("12th")));
	TestEqual(TEXT("23rd"), UDS2RaceWidgetBase::FormatOrdinal(23).ToString(), FString(TEXT("23rd")));

	TestTrue(TEXT("straight = 0 deg"), FMath::IsNearlyZero(UDS2DriftScoreComponent::ComputeSlipAngleDeg(FVector::ForwardVector, FVector(1000, 0, 0)), 0.01f));
	TestTrue(TEXT("45 deg slide"), FMath::IsNearlyEqual(UDS2DriftScoreComponent::ComputeSlipAngleDeg(FVector::ForwardVector, FVector(1000, 1000, 0)), 45.0f, 0.01f));
	TestTrue(TEXT("stationary = 0"), FMath::IsNearlyZero(UDS2DriftScoreComponent::ComputeSlipAngleDeg(FVector::ForwardVector, FVector::ZeroVector)));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
