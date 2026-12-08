#include "DS2GarageShowroom.h"

#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "DS2CatalogSubsystem.h"
#include "DS2OnlineSubsystem.h"
#include "DS2VehiclePreviewActor.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"

ADS2GarageShowroom::ADS2GarageShowroom()
{
	bReplicates = false;
	PrimaryActorTick.bCanEverTick = false;

	RootScene = CreateDefaultSubobject<USceneComponent>(TEXT("RootScene"));
	SetRootComponent(RootScene);

	VehicleAnchor = CreateDefaultSubobject<USceneComponent>(TEXT("VehicleAnchor"));
	VehicleAnchor->SetupAttachment(RootScene);

	ShowroomKeyLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("ShowroomKeyLight"));
	ShowroomKeyLight->SetupAttachment(RootScene);
	ShowroomKeyLight->SetRelativeLocation(FVector(250.0, -220.0, 260.0));
	ShowroomKeyLight->SetIntensity(24000.0f);
	ShowroomKeyLight->SetAttenuationRadius(1800.0f);
}

void ADS2GarageShowroom::BeginPlay()
{
	Super::BeginPlay();

	EnsurePreviewActor();
	if (const UGameInstance* GI = GetGameInstance())
	{
		const UDS2OnlineSubsystem* OnlineSub = GI->GetSubsystem<UDS2OnlineSubsystem>();
		const UDS2CatalogSubsystem* Catalog = GI->GetSubsystem<UDS2CatalogSubsystem>();
		FName InitialId = (OnlineSub && OnlineSub->HasValidSelectedVehicle())
			? OnlineSub->GetSelectedVehicleId()
			: (Catalog ? Catalog->GetDefaultVehicleId() : FName(TEXT("tyae8")));
		PreviewVehicleById(InitialId);
	}
}

void ADS2GarageShowroom::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (PreviewActor && bSpawnedPreview)
	{
		PreviewActor->Destroy();
	}
	PreviewActor = nullptr;
	Super::EndPlay(EndPlayReason);
}

void ADS2GarageShowroom::EnsurePreviewActor()
{
	if (PreviewActor || !GetWorld())
	{
		return;
	}

	if (PlacedPreview)
	{
		PreviewActor = PlacedPreview;
		HeroRotation = PlacedPreview->GetActorRotation();
		bSpawnedPreview = false;
		return;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FTransform AnchorTransform = VehicleAnchor ? VehicleAnchor->GetComponentTransform() : GetActorTransform();
	PreviewActor = GetWorld()->SpawnActor<ADS2VehiclePreviewActor>(ADS2VehiclePreviewActor::StaticClass(), AnchorTransform, SpawnParams);
	HeroRotation = AnchorTransform.Rotator();
	bSpawnedPreview = PreviewActor != nullptr;
}

void ADS2GarageShowroom::PreviewVehicleById(FName VehicleId)
{
	const UGameInstance* GI = GetGameInstance();
	const UDS2CatalogSubsystem* Catalog = GI ? GI->GetSubsystem<UDS2CatalogSubsystem>() : nullptr;
	if (!Catalog)
	{
		return;
	}

	FDS2VehicleDefinition VehicleDef;
	if (!Catalog->FindVehicleById(VehicleId, VehicleDef))
	{
		return;
	}

	EnsurePreviewActor();
	if (PreviewActor && PreviewActor->GetCurrentVehicleId() != VehicleDef.VehicleId)
	{
		PreviewActor->ApplyVehicleDefinition(VehicleDef);
	}
	if (PreviewActor)
	{
		PreviewActor->SetActorHiddenInGame(false);
	}
}

void ADS2GarageShowroom::SetShowroomVisible(bool bVisible)
{
	if (PreviewActor)
	{
		PreviewActor->SetActorHiddenInGame(!bVisible);
	}
}

void ADS2GarageShowroom::SetTurntableMode(bool bTurntable)
{
	EnsurePreviewActor();
	if (!PreviewActor)
	{
		return;
	}
	if (bTurntable)
	{
		PreviewActor->SetTurntableRotationEnabled(true, TurntableDegreesPerSecond);
	}
	else
	{
		PreviewActor->EaseToRotation(HeroRotation, 2.2f);
	}
}
