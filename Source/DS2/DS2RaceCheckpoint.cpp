#include "DS2RaceCheckpoint.h"

#include "Components/ArrowComponent.h"
#include "Components/BoxComponent.h"
#include "EngineUtils.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "DS2TimedEventTypes.h"

ADS2RaceCheckpoint::ADS2RaceCheckpoint()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = false; // Placed in the map, so every machine already has it.

	GateBox = CreateDefaultSubobject<UBoxComponent>(TEXT("GateBox"));
	GateBox->SetBoxExtent(FVector(150.0, 1200.0, 400.0));
	GateBox->SetCollisionEnabled(ECollisionEnabled::NoCollision); // never affects DriftMaster physics
	GateBox->SetHiddenInGame(true);
	GateBox->ShapeColor = FColor(255, 150, 0);
	SetRootComponent(GateBox);

	DirectionArrow = CreateDefaultSubobject<UArrowComponent>(TEXT("DirectionArrow"));
	DirectionArrow->SetupAttachment(GateBox);
	DirectionArrow->ArrowSize = 4.0f;

	// Ring marker: visible in the editor for placement; hidden in game until Time Attack shows the next gates.
	Ring = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Ring"));
	Ring->SetupAttachment(GateBox);
	Ring->SetCollisionEnabled(ECollisionEnabled::NoCollision); // never an obstacle for DriftMaster cars
	Ring->SetCanEverAffectNavigation(false);
	Ring->CastShadow = false;
	Ring->SetHiddenInGame(true);
	Ring->SetUsingAbsoluteScale(true); // the gate box may be scaled non-uniformly; the ring keeps its proportions
}

void ADS2RaceCheckpoint::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	UpdateRing();
}

void ADS2RaceCheckpoint::UpdateRing()
{
	const UDS2TimedEventCatalog* Timed = UDS2TimedEventCatalog::Get();
	UStaticMesh* Mesh = Timed ? Timed->CheckpointMesh.LoadSynchronous() : nullptr;
	if (!Ring || !Mesh) return;
	Ring->SetStaticMesh(Mesh);
	// Fit the ring's widest horizontal size to the configured width, turn it square to the driving direction,
	// and put the mesh's bounds centre exactly on the actor origin (so half the ring is below the road).
	const FBoxSphereBounds B = Mesh->GetBounds();
	const bool bAcrossIsX = B.BoxExtent.X > B.BoxExtent.Y;
	const float Across = 2.0f * FMath::Max(1.0, FMath::Max(B.BoxExtent.X, B.BoxExtent.Y));
	const float Scale = FMath::Clamp(Timed->CheckpointVisualWidthCm / Across, 0.01f, 100.0f);
	const FRotator Rot(0.0f, GetActorRotation().Yaw + (bAcrossIsX ? 90.0f : 0.0f), 0.0f);
	// RingScale is in the ring's own axes (X thickness, Y across, Z up); swap X/Y if the mesh is authored across X.
	const FVector Mul = bAcrossIsX ? FVector(RingScale.Y, RingScale.X, RingScale.Z) : RingScale;
	const FVector ScaleV = FVector(Scale) * Mul;
	Ring->SetWorldScale3D(ScaleV);
	Ring->SetWorldRotation(Rot);
	Ring->SetWorldLocation(GetActorLocation() - Rot.RotateVector(B.Origin * ScaleV));
}

bool ADS2RaceCheckpoint::ContainsPoint(const FVector& WorldPoint) const
{
	if (!GateBox)
	{
		return false;
	}
	const FVector Local = GateBox->GetComponentTransform().InverseTransformPosition(WorldPoint);
	const FVector Extent = GateBox->GetUnscaledBoxExtent();
	return FMath::Abs(Local.X) <= Extent.X && FMath::Abs(Local.Y) <= Extent.Y && FMath::Abs(Local.Z) <= Extent.Z;
}

void ADS2RaceCheckpoint::GatherOrdered(const UWorld* World, TArray<ADS2RaceCheckpoint*>& OutOrdered)
{
	OutOrdered.Reset();
	if (!World)
	{
		return;
	}
	for (TActorIterator<ADS2RaceCheckpoint> It(World); It; ++It)
	{
		OutOrdered.Add(*It);
	}
	OutOrdered.Sort([](const ADS2RaceCheckpoint& A, const ADS2RaceCheckpoint& B)
	{
		return A.CheckpointIndex < B.CheckpointIndex;
	});
}

void ADS2RaceCheckpoint::SetGateExtent(const FVector& HalfExtentCm)
{
	if (GateBox)
	{
		GateBox->SetBoxExtent(HalfExtentCm, false);
	}
}
