#include "DS2CatalogSubsystem.h"

#include "DS2TrackCatalog.h"
#include "DS2VehicleCatalog.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/PackageName.h"

namespace
{
	FDS2WheelVisualSpec MakeWheelSpec(const FVector& Loc, const FRotator& Rot, const FVector& Scale)
	{
		FDS2WheelVisualSpec Spec;
		Spec.RelativeLocation = Loc;
		Spec.RelativeRotation = Rot;
		Spec.RelativeScale = Scale;
		return Spec;
	}
}

void UDS2CatalogSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	ReloadCatalogs();
}

void UDS2CatalogSubsystem::ReloadCatalogs()
{
	EffectiveVehicles.Reset();
	EffectiveTracks.Reset();

	FString VehicleCatalogPath = TEXT("/Game/DS2/Data/DA_VehicleCatalog.DA_VehicleCatalog");
	GConfig->GetString(TEXT("DS2Catalog"), TEXT("VehicleCatalogAsset"), VehicleCatalogPath, GGameIni);
	if (FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(VehicleCatalogPath)))
	{
		LoadedVehicleCatalog = LoadObject<UDS2VehicleCatalog>(nullptr, *VehicleCatalogPath);
	}

	if (LoadedVehicleCatalog)
	{
		for (const FDS2VehicleDefinition& Entry : LoadedVehicleCatalog->Vehicles)
		{
			if (Entry.IsValid())
			{
				EffectiveVehicles.Add(Entry);
			}
		}
	}

	if (EffectiveVehicles.IsEmpty())
	{
		PopulateDefaultVehicles(EffectiveVehicles);
	}
	else
	{
		// A catalog asset saved before the economy fields existed has no prices at all. Take the economy data
		// (price, purchasable, starter) for known ids from the code defaults so the garage never offers free cars.
		const bool bAssetHasEconomy = EffectiveVehicles.ContainsByPredicate([](const FDS2VehicleDefinition& V) { return V.bStarterVehicle || V.bPurchasable; });
		if (!bAssetHasEconomy)
		{
			TArray<FDS2VehicleDefinition> Defaults;
			PopulateDefaultVehicles(Defaults);
			for (FDS2VehicleDefinition& V : EffectiveVehicles)
			{
				if (const FDS2VehicleDefinition* D = Defaults.FindByPredicate([&V](const FDS2VehicleDefinition& X) { return X.VehicleId == V.VehicleId; }))
				{
					V.PurchasePrice = D->PurchasePrice;
					V.bPurchasable = D->bPurchasable;
					V.bStarterVehicle = D->bStarterVehicle;
				}
			}
			UE_LOG(LogTemp, Warning, TEXT("DS2Catalog: vehicle catalog asset has no economy data; using code-default prices."));
		}
	}

	FString TrackCatalogPath = TEXT("/Game/DS2/Data/DA_TrackCatalog.DA_TrackCatalog");
	GConfig->GetString(TEXT("DS2Catalog"), TEXT("TrackCatalogAsset"), TrackCatalogPath, GGameIni);
	if (FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(TrackCatalogPath)))
	{
		LoadedTrackCatalog = LoadObject<UDS2TrackCatalog>(nullptr, *TrackCatalogPath);
	}

	if (LoadedTrackCatalog)
	{
		for (const FDS2TrackDefinition& Entry : LoadedTrackCatalog->Tracks)
		{
			if (Entry.IsValid())
			{
				EffectiveTracks.Add(Entry);
			}
		}
	}

	if (EffectiveTracks.IsEmpty())
	{
		PopulateDefaultTracks(EffectiveTracks);
	}

	UE_LOG(LogTemp, Log, TEXT("DS2Catalog: Loaded %d vehicles and %d tracks."), EffectiveVehicles.Num(), EffectiveTracks.Num());
}

void UDS2CatalogSubsystem::PopulateDefaultVehicles(TArray<FDS2VehicleDefinition>& OutVehicles)
{
	OutVehicles.Reset();

	// 1. Drift Demo
	{
		FDS2VehicleDefinition& V = OutVehicles.AddDefaulted_GetRef();
		V.VehicleId = FName(TEXT("drift"));
		V.DisplayName = NSLOCTEXT("DS2Catalog", "VehDrift", "Drift Coupe");
		V.CategoryLabel = NSLOCTEXT("DS2Catalog", "CatDrift", "DRIFT SPEC");
		V.Description = NSLOCTEXT("DS2Catalog", "DescDrift", "Balanced rear-wheel drift chassis tuned for long, controllable sideways angles.");
		V.DriveablePawnClass = TSoftClassPtr<APawn>(FSoftClassPath(TEXT("/Game/DriftMaster/Blueprints/Demo_Cars/BP_DriftDemo.BP_DriftDemo_C")));
		V.BodyMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/DriftMaster/Assets/Meshes/Cars/SM_DriftDemoCar.SM_DriftDemoCar")));
		V.WheelMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/DriftMaster/Assets/Meshes/Misc/SM_WheelM.SM_WheelM")));
		V.WheelFL = MakeWheelSpec(FVector(153.673, -78.099, -15.995), FRotator::ZeroRotator, FVector(1.0, -1.0, 1.0));
		V.WheelFR = MakeWheelSpec(FVector(153.673, 78.099, -15.995), FRotator::ZeroRotator, FVector(1.0, 1.0, 1.0));
		V.WheelRL = MakeWheelSpec(FVector(-99.224, -78.099, -15.995), FRotator::ZeroRotator, FVector(1.0, -1.0, 1.0));
		V.WheelRR = MakeWheelSpec(FVector(-99.224, 78.099, -15.995), FRotator::ZeroRotator, FVector(1.0, 1.0, 1.0));
		V.MaxSpeedKMH = 240.0f;
		V.Acceleration = 1140.0f;
		V.SteeringPower = 155.0f;
		V.Traction = 0.0052f;
		V.Gears = 5;
		V.bHasTurbo = false;
		V.bHasBackfire = false;
		V.bGripMode = false;
	}

	// 2. GT Demo
	{
		FDS2VehicleDefinition& V = OutVehicles.AddDefaulted_GetRef();
		V.VehicleId = FName(TEXT("gt"));
		V.DisplayName = NSLOCTEXT("DS2Catalog", "VehGT", "GT Racer");
		V.CategoryLabel = NSLOCTEXT("DS2Catalog", "CatGT", "GRIP / TRACK");
		V.Description = NSLOCTEXT("DS2Catalog", "DescGT", "High-downforce 8-speed grand tourer with highest top speed and grip-biased traction.");
		V.DriveablePawnClass = TSoftClassPtr<APawn>(FSoftClassPath(TEXT("/Game/DriftMaster/Blueprints/Demo_Cars/BP_GTDemo.BP_GTDemo_C")));
		V.BodyMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/DriftMaster/Assets/Meshes/Cars/SM_GTDemo.SM_GTDemo")));
		V.WheelMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/DriftMaster/Assets/Meshes/Misc/SM_WheelM.SM_WheelM")));
		V.WheelFL = MakeWheelSpec(FVector(123.221, -81.679, 28.0), FRotator::ZeroRotator, FVector(0.9, -0.9, 0.9));
		V.WheelFR = MakeWheelSpec(FVector(123.221, 82.658, 28.0), FRotator::ZeroRotator, FVector(0.9, 0.9, 0.9));
		V.WheelRL = MakeWheelSpec(FVector(-114.013, -81.679, 18.0), FRotator::ZeroRotator, FVector(0.9, -0.9, 0.9));
		V.WheelRR = MakeWheelSpec(FVector(-114.013, 82.658, 18.0), FRotator::ZeroRotator, FVector(0.9, 0.9, 0.9));
		V.MaxSpeedKMH = 300.0f;
		V.Acceleration = 1200.0f;
		V.SteeringPower = 125.0f;
		V.Traction = 0.05f;
		V.Gears = 8;
		V.bHasTurbo = false;
		V.bHasBackfire = true;
		V.bGripMode = true;
	}

	// 3. Offroad Demo
	{
		FDS2VehicleDefinition& V = OutVehicles.AddDefaulted_GetRef();
		V.VehicleId = FName(TEXT("offroad"));
		V.DisplayName = NSLOCTEXT("DS2Catalog", "VehOffroad", "Offroad Trophy");
		V.CategoryLabel = NSLOCTEXT("DS2Catalog", "CatOffroad", "TURBO 4X4");
		V.Description = NSLOCTEXT("DS2Catalog", "DescOffroad", "Heavy-torque turbocharged truck built for explosive launches and rough terrain.");
		V.DriveablePawnClass = TSoftClassPtr<APawn>(FSoftClassPath(TEXT("/Game/DriftMaster/Blueprints/Demo_Cars/BP_OffroadDemo.BP_OffroadDemo_C")));
		V.BodyMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/DriftMaster/Assets/Meshes/Cars/SM_OffroadDemo.SM_OffroadDemo")));
		V.WheelMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/DriftMaster/Assets/Meshes/Cars/SM_OffroadDemoWheel.SM_OffroadDemoWheel")));
		V.WheelFL = MakeWheelSpec(FVector(131.583, -81.679, -26.315), FRotator::ZeroRotator, FVector(1.0, -1.0, 1.0));
		V.WheelFR = MakeWheelSpec(FVector(131.583, 82.658, -26.315), FRotator::ZeroRotator, FVector(1.0, 1.0, 1.0));
		V.WheelRL = MakeWheelSpec(FVector(-124.376, -81.679, -26.315), FRotator::ZeroRotator, FVector(1.0, -1.0, 1.0));
		V.WheelRR = MakeWheelSpec(FVector(-124.376, 82.658, -26.315), FRotator::ZeroRotator, FVector(1.0, 1.0, 1.0));
		V.MaxSpeedKMH = 250.0f;
		V.Acceleration = 2140.0f;
		V.SteeringPower = 150.0f;
		V.Traction = 0.036f;
		V.Gears = 5;
		V.bHasTurbo = true;
		V.bHasBackfire = false;
		V.bGripMode = false;
	}

	// 4. Tuner Demo
	{
		FDS2VehicleDefinition& V = OutVehicles.AddDefaulted_GetRef();
		V.VehicleId = FName(TEXT("tuner"));
		V.DisplayName = NSLOCTEXT("DS2Catalog", "VehTuner", "Street Tuner");
		V.CategoryLabel = NSLOCTEXT("DS2Catalog", "CatTuner", "STREET / TURBO");
		V.Description = NSLOCTEXT("DS2Catalog", "DescTuner", "Agile widebody street tuner with aggressive camber, turbo boost, and anti-lag backfire.");
		V.DriveablePawnClass = TSoftClassPtr<APawn>(FSoftClassPath(TEXT("/Game/DriftMaster/Blueprints/Demo_Cars/BP_TunerDemo.BP_TunerDemo_C")));
		V.BodyMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/DriftMaster/Assets/Meshes/Cars/SM_DemoTuner.SM_DemoTuner")));
		V.WheelMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/DriftMaster/Assets/Meshes/Misc/SM_WheelM.SM_WheelM")));
		V.WheelFL = MakeWheelSpec(FVector(153.673, -78.099, -15.995), FRotator(0.0, 0.0, 10.0), FVector(1.0, -1.0, 1.0));
		V.WheelFR = MakeWheelSpec(FVector(153.673, 78.099, -15.995), FRotator(0.0, 0.0, -10.0), FVector(1.0, 1.0, 1.0));
		V.WheelRL = MakeWheelSpec(FVector(-99.224, -78.099, -15.995), FRotator(0.0, 0.0, 5.0), FVector(1.0, -1.0, 1.0));
		V.WheelRR = MakeWheelSpec(FVector(-99.224, 78.099, -15.995), FRotator(0.0, 0.0, -5.0), FVector(1.0, 1.0, 1.0));
		V.MaxSpeedKMH = 250.0f;
		V.Acceleration = 1400.0f;
		V.SteeringPower = 180.0f;
		V.Traction = 0.01f;
		V.Gears = 6;
		V.bHasTurbo = true;
		V.bHasBackfire = true;
		V.bGripMode = false;
	}

	// 5. Apex TYAE8: the free starter car every player owns (moved to the front below, so it is the default).
	// Handling comes from the "BP_TYAE8" entry in BP_TYAE8's own Cars List
	// (Drift Coupe tuning); wheel positions are its suspension points.
	{
		FDS2VehicleDefinition& V = OutVehicles.AddDefaulted_GetRef();
		V.VehicleId = FName(TEXT("tyae8"));
		V.DisplayName = NSLOCTEXT("DS2Catalog", "VehTyae8", "Apex TYAE8");
		V.CategoryLabel = NSLOCTEXT("DS2Catalog", "CatTyae8", "STARTER CAR");
		V.Description = NSLOCTEXT("DS2Catalog", "DescTyae8", "Apex Motors street coupe on a rear-wheel drift setup: long, controllable slides with a 240 km/h ceiling.");
		V.DriveablePawnClass = TSoftClassPtr<APawn>(FSoftClassPath(TEXT("/Game/DS2_Work/Cars/BP_TYAE8.BP_TYAE8_C")));
		V.BodyMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/CARS/APEX_MOTORS/TYAE8/WUntditled.WUntditled")));
		V.WheelMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/DriftMaster/Assets/Meshes/Misc/SM_WheelM.SM_WheelM")));
		V.WheelFL = MakeWheelSpec(FVector(141.0, -69.0, -8.0), FRotator::ZeroRotator, FVector(1.0, -1.0, 1.0));
		V.WheelFR = MakeWheelSpec(FVector(144.0, 69.0, -6.0), FRotator::ZeroRotator, FVector(1.0, 1.0, 1.0));
		V.WheelRL = MakeWheelSpec(FVector(-97.0, -70.0, -7.0), FRotator::ZeroRotator, FVector(1.0, -1.0, 1.0));
		V.WheelRR = MakeWheelSpec(FVector(-96.0, 70.0, -7.0), FRotator::ZeroRotator, FVector(1.0, 1.0, 1.0));
		V.MaxSpeedKMH = 240.0f;
		V.Acceleration = 1140.0f;
		V.SteeringPower = 155.0f;
		V.Traction = 0.0052f;
		V.Gears = 5;
		V.bHasTurbo = false;
		V.bHasBackfire = false;
		V.bGripMode = false;
		V.bStarterVehicle = true;   // the one free car (lowest performance of the six DS2 cars)
		V.bPurchasable = false;
		V.PurchasePrice = 0;
	}

	// 6-10. DS2 cars in /Game/DS2_Work/Cars. The handling numbers below are the Economy Phase 1 tuning written into
	// each BP's own Cars List entry (named after the BP): one rear-wheel drift setup family that climbs in speed,
	// power and steering per price tier, never in grip mode, so every car can hold a slide. Wheel positions are the
	// BP suspension points.
	auto AddDS2Car = [&OutVehicles](const TCHAR* Id, const TCHAR* BP, const FText& Name, const FText& Category, const FText& Desc,
		const TCHAR* Body, const FVector& FL, const FVector& FR, const FVector& RL, const FVector& RR,
		float MaxSpeed, float Accel, float Steer, float Traction, int32 Gears, bool bTurbo, bool bBackfire, bool bGrip, int32 Price)
	{
		FDS2VehicleDefinition& V = OutVehicles.AddDefaulted_GetRef();
		V.VehicleId = FName(Id);
		V.DisplayName = Name;
		V.CategoryLabel = Category;
		V.Description = Desc;
		V.DriveablePawnClass = TSoftClassPtr<APawn>(FSoftClassPath(FString::Printf(TEXT("/Game/DS2_Work/Cars/%s.%s_C"), BP, BP)));
		V.BodyMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(Body));
		V.WheelMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/DriftMaster/Assets/Meshes/Misc/SM_WheelM.SM_WheelM")));
		V.WheelFL = MakeWheelSpec(FL, FRotator::ZeroRotator, FVector(1.0, -1.0, 1.0));
		V.WheelFR = MakeWheelSpec(FR, FRotator::ZeroRotator, FVector(1.0, 1.0, 1.0));
		V.WheelRL = MakeWheelSpec(RL, FRotator::ZeroRotator, FVector(1.0, -1.0, 1.0));
		V.WheelRR = MakeWheelSpec(RR, FRotator::ZeroRotator, FVector(1.0, 1.0, 1.0));
		V.MaxSpeedKMH = MaxSpeed;
		V.Acceleration = Accel;
		V.SteeringPower = Steer;
		V.Traction = Traction;
		V.Gears = Gears;
		V.bHasTurbo = bTurbo;
		V.bHasBackfire = bBackfire;
		V.bGripMode = bGrip;
		V.bPurchasable = Price > 0;
		V.PurchasePrice = Price;
	};
	AddDS2Car(TEXT("ebcollector"), TEXT("BP_EBCOLLECTOR"), NSLOCTEXT("DS2Catalog", "VehEbCollector", "VS EB Collector"), NSLOCTEXT("DS2Catalog", "CatTier1", "TIER 1  ·  STREET DRIFT"),
		NSLOCTEXT("DS2Catalog", "DescEbCollector", "VS Motors heavyweight with a small turbo: a step up from the starter with a little more pull and the same easy, forgiving slide."),
		TEXT("/Game/CARS/VSMOTORS/EBCOLLECTOR/StaticMeshes/end_end.end_end"),
		FVector(138, -83, 40), FVector(141, 87, 35), FVector(-139, -93, 39), FVector(-138, 86, 37), 245.f, 1220.f, 155.f, 0.0065f, 5, true, false, false, 6000);
	AddDS2Car(TEXT("opamp"), TEXT("BP_OPAMP"), NSLOCTEXT("DS2Catalog", "VehOpamp", "VM Opamp"), NSLOCTEXT("DS2Catalog", "CatTier2", "TIER 2  ·  DRIFT SPEC"),
		NSLOCTEXT("DS2Catalog", "DescOpamp", "VM Motors coupe with sharper steering and anti-lag pops: long, controllable angles up to 250 km/h."),
		TEXT("/Game/CARS/VMMOTORS/OPAMP/end_end.end_end"),
		FVector(154, -71, -3), FVector(158, 80, -9), FVector(-93, -71, -13), FVector(-88, 85, -16), 250.f, 1300.f, 160.f, 0.0070f, 5, false, true, false, 12000);
	AddDS2Car(TEXT("toxec"), TEXT("BP_TOXEC"), NSLOCTEXT("DS2Catalog", "VehToxec", "VS Toxec"), NSLOCTEXT("DS2Catalog", "CatTier3", "TIER 3  ·  DRIFT SPEC"),
		NSLOCTEXT("DS2Catalog", "DescToxec", "VS Motors coupe on a 6-speed drift setup: stronger launch and quicker turn-in, still loose enough to link corners."),
		TEXT("/Game/CARS/VSMOTORS/TOXEC/TOC_PT1.TOC_PT1"),
		FVector(151, -78, -7), FVector(148, 78, -8), FVector(-131, -80, -9), FVector(-127, 82, -9), 255.f, 1380.f, 165.f, 0.0080f, 6, false, true, false, 20000);
	AddDS2Car(TEXT("kerosene"), TEXT("BP_Kerosene"), NSLOCTEXT("DS2Catalog", "VehKerosene", "VM Kerosene"), NSLOCTEXT("DS2Catalog", "CatTier4", "TIER 4  ·  TURBO DRIFT"),
		NSLOCTEXT("DS2Catalog", "DescKerosene", "VM Motors street car with a big turbo and the quickest steering in the garage: fast transitions, 260 km/h."),
		TEXT("/Game/CARS/VMMOTORS/KEROSENE/KERSONE_2.KERSONE_2"),
		FVector(145, -76, -13), FVector(142, 75, -17), FVector(-113, -75, -13), FVector(-111, 75, -17), 260.f, 1460.f, 175.f, 0.0090f, 6, true, false, false, 32000);
	AddDS2Car(TEXT("mks7"), TEXT("BP_7MKS"), NSLOCTEXT("DS2Catalog", "Veh7mks", "Apex 7MKS"), NSLOCTEXT("DS2Catalog", "CatTier5", "TIER 5  ·  PRO DRIFT"),
		NSLOCTEXT("DS2Catalog", "Desc7mks", "Apex Motors flagship: turbo, anti-lag and the most power in DS2, with just enough rear grip to stay controllable at 270 km/h."),
		TEXT("/Game/CARS/APEX_MOTORS/7MKS/SM_merged_7mks_model.SM_merged_7mks_model"),
		FVector(178, -72, -13), FVector(177, 78, -14), FVector(-98, -75, -17), FVector(-96, 81, -18), 270.f, 1540.f, 170.f, 0.0100f, 6, true, true, false, 50000);

	// Display order = price ladder (matches DA_VehicleCatalog): starter car first (GetDefaultVehicleId() returns the first valid entry),
	// then the DS2 cars, then the DriftMaster demo cars.
	const FName Order[] = { "tyae8", "ebcollector", "opamp", "toxec", "kerosene", "mks7" };
	for (int32 Target = 0; Target < UE_ARRAY_COUNT(Order); ++Target)
	{
		const int32 Found = OutVehicles.IndexOfByPredicate([&](const FDS2VehicleDefinition& D) { return D.VehicleId == Order[Target]; });
		if (Found != INDEX_NONE && Found != Target)
		{
			FDS2VehicleDefinition Moved = OutVehicles[Found];
			OutVehicles.RemoveAt(Found);
			OutVehicles.Insert(MoveTemp(Moved), Target);
		}
	}
}

void UDS2CatalogSubsystem::PopulateDefaultTracks(TArray<FDS2TrackDefinition>& OutTracks)
{
	OutTracks.Reset();

	// Every entry below was verified by loading the map (see Docs/DS2_TRACKS.md for the inspection results).
	// Garden_of_Despair1 is deliberately absent: the map contains only a WorldDataLayers actor (no geometry).
	auto Add = [&OutTracks](const TCHAR* Id, const FText& Name, const FText& Desc, const TCHAR* Map, bool bRoute, bool bAI, int32 Laps, const FText& Info)
	{
		FDS2TrackDefinition& T = OutTracks.AddDefaulted_GetRef();
		T.TrackId = FName(Id);
		T.DisplayName = Name;
		T.Description = Desc;
		T.MapAsset = TSoftObjectPtr<UWorld>(FSoftObjectPath(Map));
		const FString PreviewName = FString::Printf(TEXT("T_TrackPreview_%s"), Id);
		T.PreviewTexture = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(FString::Printf(TEXT("/Game/DS2/Tracks/Previews/%s.%s"), *PreviewName, *PreviewName)));
		T.MaxRecommendedPlayers = 8;
		T.DefaultLaps = Laps;
		T.bHasRaceRoute = bRoute;
		T.bSupportsAIOpponents = bAI;
		T.RouteInfo = Info;
		// DS1 map-selector art, used for both the lobby card and the loading screen
		// (ScreenShot00006 is Garden of Despair, which is not a playable track yet).
		const TCHAR* Shot = FCString::Strcmp(Id, TEXT("kashmir")) == 0 ? TEXT("ScreenShot00001")
			: FCString::Strcmp(Id, TEXT("sakura")) == 0 ? TEXT("ScreenShot00003")
			: FCString::Strcmp(Id, TEXT("desert")) == 0 ? TEXT("ScreenShot00004") : nullptr;
		if (Shot)
		{
			T.LoadingImage = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(FString::Printf(TEXT("/Game/Maps/MapSelector/ALL_MAPS_IMAGE/%s.%s"), Shot, Shot)));
			T.PreviewTexture = T.LoadingImage;
		}
	};

	// DriftMaster demo maps (Drift Master Circuit, Compact Arena) are not playable in DS2 (decision 2026-12-08).
	Add(TEXT("desert"), NSLOCTEXT("DS2Catalog", "TrackDesert", "Desert Town"),
		NSLOCTEXT("DS2Catalog", "TrackDesertDesc", "Drift Syndicate 1 circuit through a walled desert town. Five gates, finish beside the start line."),
		TEXT("/Game/DS2_Work/Maps/Tracks/DS2_Track_DesertTown.DS2_Track_DesertTown"), true, false, 3,
		NSLOCTEXT("DS2Catalog", "TrackDesertInfo", "DS1 TRACK  ·  5 GATES  ·  NO AI ROUTE"));
	Add(TEXT("kashmir"), NSLOCTEXT("DS2Catalog", "TrackKashmir", "Kashmir Valley"),
		NSLOCTEXT("DS2Catalog", "TrackKashmirDesc", "Drift Syndicate 1 mountain-valley circuit with six gates and long fenced sweepers."),
		TEXT("/Game/DS2_Work/Maps/Tracks/DS2_Track_KashmirValley.DS2_Track_KashmirValley"), true, false, 2,
		NSLOCTEXT("DS2Catalog", "TrackKashmirInfo", "DS1 TRACK  ·  6 GATES  ·  NO AI ROUTE"));
	Add(TEXT("sakura"), NSLOCTEXT("DS2Catalog", "TrackSakura", "Sakura Coast"),
		NSLOCTEXT("DS2Catalog", "TrackSakuraDesc", "Drift Syndicate 1 coastal circuit between the cherry trees and the lake. Five gates."),
		TEXT("/Game/DS2_Work/Maps/Tracks/DS2_Track_SakuraCoast.DS2_Track_SakuraCoast"), true, false, 3,
		NSLOCTEXT("DS2Catalog", "TrackSakuraInfo", "DS1 TRACK  ·  5 GATES  ·  NO AI ROUTE"));
	// JapaneseDriftRoads touge maps: used read-only. One-way sprints along each map's road spline, from its
	// placed PlayerStart grid to the end of the road (route generated at runtime, see BuildSprintRouteFromRoadSpline).
	// DS2 stage copy (trimmed, AI route, grid and gates placed in the map). The original level is never loaded.
	Add(TEXT("gunma"), NSLOCTEXT("DS2Catalog", "TrackGunma", "Gunma Pass"),
		NSLOCTEXT("DS2Catalog", "TrackGunmaDesc", "Downhill touge stage through the autumn forest: thirteen hairpins and guard rails."),
		TEXT("/Game/DS2/Tracks/JapaneseTouge/DS2_Gunma.DS2_Gunma"), true, true, 1,
		NSLOCTEXT("DS2Catalog", "TrackGunmaInfo", "TOUGE STAGE  ·  4.3 KM  ·  POINT TO POINT"));
	// Hakone: deprecated (2026-12-08), not in solo or multiplayer.
	Add(TEXT("haruna"), NSLOCTEXT("DS2Catalog", "TrackHaruna", "Haruna Downhill"),
		NSLOCTEXT("DS2Catalog", "TrackHarunaDesc", "Downhill touge sprint from the summit, tight hairpin sequences."),
		TEXT("/Game/DS2_Work/Maps/Tracks/DS2_Track_Haruna.DS2_Track_Haruna"), true, false, 1,
		NSLOCTEXT("DS2Catalog", "TrackHarunaInfo", "TOUGE SPRINT  ·  7.1 KM  ·  POINT TO POINT"));
}

TArray<FDS2VehicleDefinition> UDS2CatalogSubsystem::GetAllVehicles() const
{
	return EffectiveVehicles;
}

bool UDS2CatalogSubsystem::FindVehicleById(FName VehicleId, FDS2VehicleDefinition& OutVehicle) const
{
	if (VehicleId.IsNone())
	{
		return false;
	}

	for (const FDS2VehicleDefinition& Entry : EffectiveVehicles)
	{
		if (Entry.VehicleId == VehicleId && Entry.IsValid())
		{
			OutVehicle = Entry;
			return true;
		}
	}
	return false;
}

bool UDS2CatalogSubsystem::IsValidVehicleId(FName VehicleId) const
{
	FDS2VehicleDefinition Ignored;
	return FindVehicleById(VehicleId, Ignored);
}

FName UDS2CatalogSubsystem::GetDefaultVehicleId() const
{
	for (const FDS2VehicleDefinition& Entry : EffectiveVehicles)
	{
		if (Entry.IsValid())
		{
			return Entry.VehicleId;
		}
	}
	return FName(TEXT("tyae8"));
}

FName UDS2CatalogSubsystem::NormalizeVehicleIdString(const FString& RawVehicleId) const
{
	const FString Trimmed = RawVehicleId.TrimStartAndEnd().ToLower();
	if (Trimmed.IsEmpty())
	{
		return NAME_None;
	}

	const FName Candidate(*Trimmed);
	return IsValidVehicleId(Candidate) ? Candidate : NAME_None;
}

FName UDS2CatalogSubsystem::ChooseStarterVehicle(const TArray<FDS2VehicleDefinition>& Vehicles)
{
	for (const FDS2VehicleDefinition& V : Vehicles)
	{
		if (V.IsValid() && V.bStarterVehicle)
		{
			return V.VehicleId;
		}
	}
	// No flag: the lowest-performance car a player could own.
	const FDS2VehicleDefinition* Best = nullptr;
	for (const FDS2VehicleDefinition& V : Vehicles)
	{
		if (V.IsValid() && V.IsOwnableInGarage() && (!Best || V.GetPerformanceIndex() < Best->GetPerformanceIndex()))
		{
			Best = &V;
		}
	}
	return Best ? Best->VehicleId : NAME_None;
}

FName UDS2CatalogSubsystem::GetStarterVehicleId() const
{
	const FName Starter = ChooseStarterVehicle(EffectiveVehicles);
	return Starter.IsNone() ? GetDefaultVehicleId() : Starter;
}

TArray<FDS2VehicleDefinition> UDS2CatalogSubsystem::GetGarageVehicles() const
{
	TArray<FDS2VehicleDefinition> Out;
	for (const FDS2VehicleDefinition& V : EffectiveVehicles)
	{
		if (V.IsValid() && V.IsOwnableInGarage())
		{
			Out.Add(V);
		}
	}
	// Garage order = progression order: starter first, then by price (stable, so equal prices keep catalog order).
	Out.StableSort([](const FDS2VehicleDefinition& A, const FDS2VehicleDefinition& B)
	{
		if (A.bStarterVehicle != B.bStarterVehicle) return A.bStarterVehicle;
		return A.PurchasePrice < B.PurchasePrice;
	});
	return Out;
}

bool UDS2CatalogSubsystem::IsOwnableVehicleId(FName VehicleId) const
{
	FDS2VehicleDefinition Def;
	return FindVehicleById(VehicleId, Def) && Def.IsOwnableInGarage();
}

UClass* UDS2CatalogSubsystem::ResolveDriveableVehicleClass(FName VehicleId) const
{
	FDS2VehicleDefinition Def;
	if (!FindVehicleById(VehicleId, Def))
	{
		return nullptr;
	}

	return Def.DriveablePawnClass.LoadSynchronous();
}

TArray<FDS2TrackDefinition> UDS2CatalogSubsystem::GetAllTracks() const
{
	TArray<FDS2TrackDefinition> AvailableTracks;
	for (const FDS2TrackDefinition& Entry : EffectiveTracks)
	{
		if (Entry.IsValid() && FPackageName::DoesPackageExist(Entry.GetMapPackagePath()))
		{
			AvailableTracks.Add(Entry);
		}
	}
	return AvailableTracks;
}

bool UDS2CatalogSubsystem::FindTrackById(FName TrackId, FDS2TrackDefinition& OutTrack) const
{
	if (TrackId.IsNone())
	{
		return false;
	}

	for (const FDS2TrackDefinition& Entry : EffectiveTracks)
	{
		if (Entry.TrackId == TrackId && Entry.IsValid())
		{
			OutTrack = Entry;
			return true;
		}
	}
	return false;
}

bool UDS2CatalogSubsystem::IsValidTrackId(FName TrackId) const
{
	FDS2TrackDefinition Ignored;
	return FindTrackById(TrackId, Ignored);
}

bool UDS2CatalogSubsystem::DoesTrackMapExist(FName TrackId) const
{
	FDS2TrackDefinition TrackDef;
	if (!FindTrackById(TrackId, TrackDef))
	{
		return false;
	}
	const FString PackagePath = TrackDef.GetMapPackagePath();
	return !PackagePath.IsEmpty() && FPackageName::DoesPackageExist(PackagePath);
}

FName UDS2CatalogSubsystem::GetDefaultTrackId() const
{
	for (const FDS2TrackDefinition& Entry : EffectiveTracks)
	{
		if (Entry.IsValid() && FPackageName::DoesPackageExist(Entry.GetMapPackagePath()))
		{
			return Entry.TrackId;
		}
	}
	return FName(TEXT("desert"));
}

FName UDS2CatalogSubsystem::NormalizeTrackIdString(const FString& RawTrackId) const
{
	const FString Trimmed = RawTrackId.TrimStartAndEnd().ToLower();
	if (Trimmed.IsEmpty())
	{
		return NAME_None;
	}

	const FName Candidate(*Trimmed);
	return IsValidTrackId(Candidate) ? Candidate : NAME_None;
}
