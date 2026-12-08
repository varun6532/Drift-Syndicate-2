#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DS2RaceCheckpoint.generated.h"

class UBoxComponent;
class UArrowComponent;
class UStaticMeshComponent;

/**
 * A gate on the race route. Place these in a track map in driving order.
 * Index 0 is the start/finish line; 1..N-1 are the intermediate gates.
 *
 * Detection does NOT rely on overlap events: DriftMaster's MainBody collision profile is not ours
 * to change, so the race GameMode tests pawn positions against these boxes on the server instead.
 * The actor is placed in the level (not spawned), so clients also have it for wrong-way / guidance UI.
 */
UCLASS()
class DS2_API ADS2RaceCheckpoint : public AActor
{
	GENERATED_BODY()

public:
	ADS2RaceCheckpoint();

	/** Driving order. 0 = start/finish line. Must be unique and contiguous per map. */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "DS2|Race")
	int32 CheckpointIndex = 0;

	/** True if the point is inside this gate's box (in the box's own rotated space). */
	UFUNCTION(BlueprintPure, Category = "DS2|Race")
	bool ContainsPoint(const FVector& WorldPoint) const;

	/** Direction cars should be travelling through this gate (the arrow in the editor). */
	UFUNCTION(BlueprintPure, Category = "DS2|Race")
	FVector GetDrivingDirection() const { return GetActorForwardVector(); }

	/** Sorted list of all gates in a world (index order). Empty if none are placed. */
	static void GatherOrdered(const UWorld* World, TArray<ADS2RaceCheckpoint*>& OutOrdered);

	/** Server, for gates generated at runtime from another route source (DS1 gates, AI spline). */
	void SetGateExtent(const FVector& HalfExtentCm);

	/** The ring marker, shown in the editor so the gate can be placed by eye. Put the actor's origin ON the road:
	 *  the ring is centred there, so half of it is underground and you see an arch over the road. In Time Attack
	 *  the game shows this same ring at this same place (it is not moved). */
	UStaticMeshComponent* GetRing() const { return Ring; }

	/** Ring size for this gate, on top of the default fit (Time Attack data asset width). 1,1,1 = default.
	 *  X = thickness, Y = width across the road, Z = height. Time Attack shows the ring at this same scale. */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "DS2|Ring", meta = (AllowPreserveRatio, ClampMin = "0.05"))
	FVector RingScale = FVector(1.0);
	/** Re-fits the ring to the current checkpoint mesh / width (Time Attack data asset). */
	void UpdateRing();
	virtual void OnConstruction(const FTransform& Transform) override;

protected:
	UPROPERTY(VisibleAnywhere, Category = "DS2|Race")
	TObjectPtr<UBoxComponent> GateBox;

	UPROPERTY(VisibleAnywhere, Category = "DS2|Race")
	TObjectPtr<UArrowComponent> DirectionArrow;

	UPROPERTY(VisibleAnywhere, Category = "DS2|Race")
	TObjectPtr<UStaticMeshComponent> Ring;
};
