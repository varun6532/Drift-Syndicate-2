#include "DS2VehiclePreviewActor.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DS2CatalogSubsystem.h"
#include "DS2VehicleCatalog.h"
#include "Misc/ConfigCacheIni.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"

ADS2VehiclePreviewActor::ADS2VehiclePreviewActor()
{
	bReplicates = false;
	SetReplicateMovement(false);
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	RootScene = CreateDefaultSubobject<USceneComponent>(TEXT("RootScene"));
	SetRootComponent(RootScene);

	BodyMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BodyMesh"));
	BodyMesh->SetupAttachment(RootScene);
	ConfigurePreviewMeshComponent(BodyMesh);

	WheelFL = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WheelFL"));
	WheelFL->SetupAttachment(BodyMesh);
	ConfigurePreviewMeshComponent(WheelFL);

	WheelFR = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WheelFR"));
	WheelFR->SetupAttachment(BodyMesh);
	ConfigurePreviewMeshComponent(WheelFR);

	WheelRL = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WheelRL"));
	WheelRL->SetupAttachment(BodyMesh);
	ConfigurePreviewMeshComponent(WheelRL);

	WheelRR = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WheelRR"));
	WheelRR->SetupAttachment(BodyMesh);
	ConfigurePreviewMeshComponent(WheelRR);
}

void ADS2VehiclePreviewActor::ConfigurePreviewMeshComponent(UStaticMeshComponent* MeshComp)
{
	if (!MeshComp)
	{
		return;
	}
	MeshComp->SetSimulatePhysics(false);
	MeshComp->SetEnableGravity(false);
	MeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MeshComp->SetCollisionResponseToAllChannels(ECR_Ignore);
	MeshComp->SetGenerateOverlapEvents(false);
}

void ADS2VehiclePreviewActor::ApplyWheelSpec(UStaticMeshComponent* WheelComp, UStaticMesh* WheelStaticMesh, const FDS2WheelVisualSpec& Spec)
{
	if (!WheelComp)
	{
		return;
	}
	WheelComp->SetStaticMesh(WheelStaticMesh);
	WheelComp->SetRelativeLocation(Spec.RelativeLocation);
	WheelComp->SetRelativeRotation(Spec.RelativeRotation);
	WheelComp->SetRelativeScale3D(Spec.RelativeScale);
}

void ADS2VehiclePreviewActor::ApplyVehicleDefinition(const FDS2VehicleDefinition& VehicleDef)
{
	CurrentVehicleId = VehicleDef.VehicleId;

	UStaticMesh* LoadedBody = VehicleDef.BodyMesh.LoadSynchronous();
	UStaticMesh* LoadedWheel = VehicleDef.WheelMesh.LoadSynchronous();

	BodyMesh->SetStaticMesh(LoadedBody);
	BodyMesh->SetRelativeLocation(FVector::ZeroVector);
	BodyMesh->SetRelativeRotation(FRotator::ZeroRotator);
	BodyMesh->SetRelativeScale3D(FVector::OneVector);

	ApplyWheelSpec(WheelFL, LoadedWheel, VehicleDef.WheelFL);
	ApplyWheelSpec(WheelFR, LoadedWheel, VehicleDef.WheelFR);
	ApplyWheelSpec(WheelRL, LoadedWheel, VehicleDef.WheelRL);
	ApplyWheelSpec(WheelRR, LoadedWheel, VehicleDef.WheelRR);

	SeatOnGround();
}

void ADS2VehiclePreviewActor::SetTurntableRotationEnabled(bool bEnable, float DegreesPerSecond)
{
	bTurntableEnabled = bEnable;
	TurntableSpeedDegPerSec = DegreesPerSecond;
	if (bEnable)
	{
		bEasing = false;
	}
	SetActorTickEnabled(bTurntableEnabled || bEasing);
}

void ADS2VehiclePreviewActor::EaseToRotation(const FRotator& TargetRotation, float InterpSpeed)
{
	bTurntableEnabled = false;
	bEasing = true;
	EaseTarget = TargetRotation;
	EaseSpeed = InterpSpeed;
	SetActorTickEnabled(true);
}

void ADS2VehiclePreviewActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (bTurntableEnabled)
	{
		AddActorLocalRotation(FRotator(0.0, TurntableSpeedDegPerSec * DeltaSeconds, 0.0));
	}
	else if (bEasing)
	{
		const FRotator NewRot = FMath::RInterpTo(GetActorRotation(), EaseTarget, DeltaSeconds, EaseSpeed);
		SetActorRotation(NewRot);
		if (NewRot.Equals(EaseTarget, 0.1f))
		{
			SetActorRotation(EaseTarget);
			bEasing = false;
			SetActorTickEnabled(false);
		}
	}
}

void ADS2VehiclePreviewActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	if (!EditorPreviewVehicleId.IsNone() && CurrentVehicleId != EditorPreviewVehicleId)
	{
		FDS2VehicleDefinition Def;
		if (FindCatalogVehicleForEditor(EditorPreviewVehicleId, Def))
		{
			ApplyVehicleDefinition(Def);
		}
	}
}

bool ADS2VehiclePreviewActor::FindCatalogVehicleForEditor(FName VehicleId, FDS2VehicleDefinition& OutDef)
{
	FString CatalogPath = TEXT("/Game/DS2/Data/DA_VehicleCatalog.DA_VehicleCatalog");
	GConfig->GetString(TEXT("DS2Catalog"), TEXT("VehicleCatalogAsset"), CatalogPath, GGameIni);
	if (const UDS2VehicleCatalog* Catalog = LoadObject<UDS2VehicleCatalog>(nullptr, *CatalogPath, nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		if (Catalog->FindVehicleById(VehicleId, OutDef))
		{
			return true;
		}
	}
	TArray<FDS2VehicleDefinition> Defaults;
	UDS2CatalogSubsystem::PopulateDefaultVehicles(Defaults);
	for (const FDS2VehicleDefinition& Def : Defaults)
	{
		if (Def.VehicleId == VehicleId)
		{
			OutDef = Def;
			return true;
		}
	}
	return false;
}

void ADS2VehiclePreviewActor::BeginPlay()
{
	Super::BeginPlay();
	SeatOnGround(); // the turntable is loaded now, so the ground trace can find it
}

void ADS2VehiclePreviewActor::SeatOnGround()
{
	// Every car mesh has its own pivot convention (some at the axle line, some at the floor, some off-centre), so a
	// fixed offset sinks or floats some cars. Instead: centre the car on this actor using the middle of its four
	// wheels (so it spins about its own centre on the turntable) and stand the lowest tyre on the surface found
	// directly below this actor. If nothing is below, fall back to the TYAE8 reference ground height.
	UStaticMesh* Wheel = WheelFL ? WheelFL->GetStaticMesh() : nullptr;
	if (!BodyMesh || !Wheel) return;
	const FBoxSphereBounds WB = Wheel->GetBounds();
	double LowestTyreZ = TNumericLimits<double>::Max();
	FVector2D Centre(0.0, 0.0);
	for (const UStaticMeshComponent* W : { WheelFL.Get(), WheelFR.Get(), WheelRL.Get(), WheelRR.Get() })
	{
		const FVector L = W->GetRelativeLocation();
		LowestTyreZ = FMath::Min(LowestTyreZ, L.Z + (WB.Origin.Z - WB.BoxExtent.Z) * FMath::Abs(W->GetRelativeScale3D().Z));
		Centre += FVector2D(L.X, L.Y) * 0.25;
	}
	double GroundLocalZ = -42.5; // Apex TYAE8 tyre contact: wheel centre -8, SM_WheelM radius 34.5
	if (UWorld* World = GetWorld())
	{
		FCollisionQueryParams Q(SCENE_QUERY_STAT(DS2PreviewSeat), true, this);
		FHitResult Hit;
		const FVector From = GetActorLocation() + FVector(0, 0, 150.0);
		if (World->LineTraceSingleByChannel(Hit, From, From - FVector(0, 0, 450.0), ECC_Visibility, Q))
		{
			GroundLocalZ = Hit.ImpactPoint.Z - GetActorLocation().Z;
		}
	}
	BodyMesh->SetRelativeLocation(FVector(-Centre.X, -Centre.Y, GroundLocalZ - LowestTyreZ + 0.5));
}
