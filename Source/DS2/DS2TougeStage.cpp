#include "DS2TougeStage.h"
#include "DS2RaceCheckpoint.h"
#include "GameFramework/PlayerStart.h"
#include "EngineUtils.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SplineMeshComponent.h"

#include "Components/SplineComponent.h"
#include "EngineUtils.h"

ADS2TougeStage::ADS2TougeStage()
{
	PrimaryActorTick.bCanEverTick = false;
	// A data holder: no visuals, no collision. A root component just gives it a place in the level.
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

ADS2TougeStage* ADS2TougeStage::Find(const UWorld* World)
{
	if (!World) return nullptr;
	for (TActorIterator<ADS2TougeStage> It(World); It; ++It)
	{
		return *It; // one per map
	}
	return nullptr;
}

USplineComponent* ADS2TougeStage::GetAIRouteSpline() const
{
	return AIRouteActor ? AIRouteActor->FindComponentByClass<USplineComponent>() : nullptr;
}

void ADS2TougeStage::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	// Like a Blueprint construction script: re-run whenever the actor is edited, so the AI route in the
	// viewport always matches StartDistanceM / FinishDistanceM.
	RebuildAIRoute();
}

void ADS2TougeStage::BeginPlay()
{
	Super::BeginPlay();
	// The saved AI spline already holds the route; rebuilding here is a safety net in case the map was
	// saved with a stale spline. Server only: the AI cars are driven on the server.
	if (HasAuthority())
	{
		RebuildAIRoute();
	}
}

void ADS2TougeStage::RebuildAIRoute()
{
	const USplineComponent* Road = RoadSplineActor ? RoadSplineActor->FindComponentByClass<USplineComponent>() : nullptr;
	USplineComponent* AI = GetAIRouteSpline();
	if (!Road || !AI || FMath::IsNearlyEqual(StartDistanceM, FinishDistanceM))
	{
		return;
	}
	const float RoadLen = Road->GetSplineLength();
	const float Dir = FinishDistanceM > StartDistanceM ? 1.0f : -1.0f;
	const float From = FMath::Clamp((StartDistanceM - Dir * AILeadInM) * 100.0f, 0.0f, RoadLen);
	const float To = FMath::Clamp((FinishDistanceM + Dir * AIRunOutM) * 100.0f, 0.0f, RoadLen);
	const float Step = FMath::Max(200.0f, AIPointSpacingM * 100.0f);

	// Sample the road centreline in driving order. The AI spline gets world-space points, so the
	// BP_AI_TrackSpline actor's own transform does not matter.
	TArray<FVector> Points;
	for (float D = From; Dir * (To - D) > -1.0f; D += Dir * Step)
	{
		Points.Add(Road->GetLocationAtDistanceAlongSpline(D, ESplineCoordinateSpace::World));
	}
	if (Points.Num() < 2)
	{
		return;
	}

#if WITH_EDITOR
	// Mark the AI actor as changed so saving the map stores the new route (and Undo works).
	AIRouteActor->Modify();
	AI->Modify();
#endif
	AI->SetClosedLoop(false, false); // point to point: never loop back to the start
	AI->SetSplinePoints(Points, ESplineCoordinateSpace::World, true);
	LastAIPointCount = Points.Num();
	LastAIRouteLengthM = AI->GetSplineLength() / 100.0f;
}

void ADS2TougeStage::BuildStageFromMarkers()
{
#if WITH_EDITOR
	UWorld* World = GetWorld();
	const USplineComponent* Road = RoadSplineActor ? RoadSplineActor->FindComponentByClass<USplineComponent>() : nullptr;
	if (!World || !Road || !StartMarker || !FinishMarker)
	{
		UE_LOG(LogTemp, Warning, TEXT("DS2 stage: set RoadSplineActor, StartMarker and FinishMarker first."));
		return;
	}
	auto DistAt = [Road](const FVector& P)
	{
		return Road->GetDistanceAlongSplineAtSplineInputKey(Road->FindInputKeyClosestToWorldLocation(P));
	};
	const float StartCm = DistAt(StartMarker->GetActorLocation());
	const float FinishCm = DistAt(FinishMarker->GetActorLocation());
	const float Dir = FinishCm > StartCm ? 1.0f : -1.0f; // the road spline may run either way
	Modify();
	StartDistanceM = StartCm / 100.0f;
	FinishDistanceM = FinishCm / 100.0f;

	auto RoadYaw = [Road, Dir](float D)
	{
		return (Road->GetDirectionAtDistanceAlongSpline(D, ESplineCoordinateSpace::World) * Dir).Rotation().Yaw;
	};
	auto RoadAt = [Road](float D) { return Road->GetLocationAtDistanceAlongSpline(D, ESplineCoordinateSpace::World); };

	// Checkpoints: remove the old ones, then finish = 0 and evenly spaced gates strictly between start and finish.
	for (TActorIterator<ADS2RaceCheckpoint> It(World); It; ++It) { It->Modify(); World->EditorDestroyActor(*It, true); }
	auto SpawnGate = [&](int32 Index, float D)
	{
		FActorSpawnParameters P;
		P.Name = MakeUniqueObjectName(World->PersistentLevel, ADS2RaceCheckpoint::StaticClass(), *FString::Printf(TEXT("DS2Gate_%02d"), Index));
		if (ADS2RaceCheckpoint* G = World->SpawnActor<ADS2RaceCheckpoint>(RoadAt(D), FRotator(0.0f, RoadYaw(D), 0.0f), P))
		{
			G->CheckpointIndex = Index;
			G->SetActorLabel(FString::Printf(TEXT("DS2Gate_%02d"), Index));
			G->UpdateRing();
		}
	};
	SpawnGate(0, FinishCm);
	const float Span = FMath::Abs(FinishCm - StartCm);
	const int32 Count = FMath::Max(0, FMath::FloorToInt((Span - 15000.0f) / (GateSpacingM * 100.0f))); // none within ~150 m of the finish
	for (int32 k = 1; k <= Count; ++k)
	{
		SpawnGate(k, StartCm + Dir * k * GateSpacingM * 100.0f);
	}

	// Grid: your PlayerStart is Grid1 (pole). Grid2-8 go behind it on the road, staggered 2-wide.
	for (TActorIterator<APlayerStart> It(World); It; ++It)
	{
		It->Modify();
		It->Tags.RemoveAll([](const FName& T) { return T.ToString().StartsWith(TEXT("Grid")); });
		if (It->PlayerStartTag.ToString().StartsWith(TEXT("Grid"))) It->PlayerStartTag = NAME_None; // the race reads PlayerStartTag
		if (*It != StartMarker && It->GetActorLabel().StartsWith(TEXT("DS2Grid"))) World->EditorDestroyActor(*It, true);
	}
	StartMarker->Modify();
	StartMarker->Tags.Add(TEXT("Grid1"));
	if (APlayerStart* Pole = Cast<APlayerStart>(StartMarker)) Pole->PlayerStartTag = TEXT("Grid1");
	for (int32 k = 1; k < 8; ++k)
	{
		const float D = FMath::Clamp(StartCm - Dir * k * 550.0f, 0.0f, Road->GetSplineLength());
		const FVector Right = FRotator(0.0f, RoadYaw(D), 0.0f).RotateVector(FVector::RightVector);
		const FVector Loc = RoadAt(D) + Right * ((k % 2) ? 200.0f : -200.0f) + FVector(0, 0, 110.0f);
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (APlayerStart* PS = World->SpawnActor<APlayerStart>(Loc, FRotator(0.0f, RoadYaw(D), 0.0f), P))
		{
			PS->Tags.Add(*FString::Printf(TEXT("Grid%d"), k + 1));
			PS->PlayerStartTag = *FString::Printf(TEXT("Grid%d"), k + 1);
			PS->SetActorLabel(FString::Printf(TEXT("DS2Grid%d"), k + 1));
		}
	}
	RebuildAIRoute();
	UE_LOG(LogTemp, Log, TEXT("DS2 stage: %.0f m from start (%.0f m) to finish (%.0f m), %d checkpoints incl. finish, 8 grid slots."),
		Span / 100.0f, StartDistanceM, FinishDistanceM, Count + 1);
#endif
}

#if WITH_EDITOR
void ADS2TougeStage::PostEditChangeProperty(FPropertyChangedEvent& E)
{
	Super::PostEditChangeProperty(E);
	if (bBuildFromMarkersNow) { bBuildFromMarkersNow = false; BuildStageFromMarkers(); }
	if (bTrimFarContentNow) { bTrimFarContentNow = false; TrimFarContent(); }
}
#endif

void ADS2TougeStage::TrimFarContent()
{
#if WITH_EDITOR
	UWorld* World = GetWorld();
	const USplineComponent* Route = GetAIRouteSpline();
	if (!World || !Route || Route->GetNumberOfSplinePoints() < 2)
	{
		UE_LOG(LogTemp, Warning, TEXT("DS2 trim: build the stage route first."));
		return;
	}
	// Route samples every 20 m (2D); "near" = within KeepRadiusM of any sample.
	TArray<FVector2D> Samples;
	const float Len = Route->GetSplineLength();
	for (float D = 0.0f; D <= Len; D += 2000.0f) Samples.Add(FVector2D(Route->GetLocationAtDistanceAlongSpline(D, ESplineCoordinateSpace::World)));
	const double R2 = FMath::Square(KeepRadiusM * 100.0);
	FBox2D RouteBox(Samples);
	RouteBox = RouteBox.ExpandBy(KeepRadiusM * 100.0);
	auto Near = [&](const FVector& P)
	{
		const FVector2D Q(P);
		if (!RouteBox.IsInside(Q)) return false;
		for (const FVector2D& S : Samples) if (FVector2D::DistSquared(S, Q) <= R2) return true;
		return false;
	};
	auto NearBox = [&](const FBox& B)
	{
		// Any part of the box near the route counts (test centre plus corners grown by the box radius).
		const FVector2D C(B.GetCenter());
		const double Grow = FMath::Square(KeepRadiusM * 100.0 + FVector2D(B.GetExtent()).Size());
		if (!RouteBox.ExpandBy(FVector2D(B.GetExtent()).Size()).IsInside(C)) return false;
		for (const FVector2D& S : Samples) if (FVector2D::DistSquared(S, C) <= Grow) return true;
		return false;
	};
	static const TCHAR* KeepWords[] = { TEXT("Landscape"), TEXT("Light"), TEXT("Sky"), TEXT("Fog"), TEXT("Atmosphere"), TEXT("PostProcess"),
		TEXT("Weather"), TEXT("WorldSettings"), TEXT("Volume"), TEXT("Manager"), TEXT("DS2"), TEXT("PlayerStart"), TEXT("endRace"),
		TEXT("AI_"), TEXT("Cloud"), TEXT("Info"), TEXT("Brush"), TEXT("Camera"), TEXT("Audio"), TEXT("Wind") };
	int32 ActorsRemoved = 0, InstancesRemoved = 0, SplineMeshesRemoved = 0;
	TArray<AActor*> ToDestroy;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* A = *It;
		if (A == this || A == RoadSplineActor || A == AIRouteActor || A == StartMarker || A == FinishMarker) continue;
		const FString Cls = A->GetClass()->GetName();
		bool bKeep = false;
		for (const TCHAR* W : KeepWords) if (Cls.Contains(W)) { bKeep = true; break; }
		if (bKeep) continue;

		// Instanced meshes (foliage, road / wall instancers): drop far instances, keep the actor.
		TArray<UInstancedStaticMeshComponent*> ISMs;
		A->GetComponents(ISMs);
		for (UInstancedStaticMeshComponent* C : ISMs)
		{
			TArray<int32> Far;
			for (int32 i = 0; i < C->GetInstanceCount(); ++i)
			{
				FTransform T;
				if (C->GetInstanceTransform(i, T, true) && !Near(T.GetLocation())) Far.Add(i);
			}
			if (Far.Num() > 0) { C->Modify(); C->RemoveInstances(Far); InstancesRemoved += Far.Num(); }
		}
		// Spline-mesh roads / borders built from many components: drop far pieces.
		TArray<USplineMeshComponent*> SMs;
		A->GetComponents(SMs);
		for (USplineMeshComponent* C : SMs)
		{
			if (!NearBox(C->Bounds.GetBox())) { A->Modify(); C->DestroyComponent(); ++SplineMeshesRemoved; }
		}
		if (ISMs.Num() > 0 || SMs.Num() > 0) continue;

		const FBox B = A->GetComponentsBoundingBox(true);
		if (!B.IsValid || B.GetExtent().IsNearlyZero()) continue; // managers / logic actors with no geometry
		if (!NearBox(B)) ToDestroy.Add(A);
	}
	for (AActor* A : ToDestroy) { if (World->EditorDestroyActor(A, true)) ++ActorsRemoved; }
	UE_LOG(LogTemp, Log, TEXT("DS2 trim: kept %.0f m around the %.0f m route; removed %d actors, %d instances, %d spline-mesh pieces."),
		KeepRadiusM, Len / 100.0f, ActorsRemoved, InstancesRemoved, SplineMeshesRemoved);
#endif
}
