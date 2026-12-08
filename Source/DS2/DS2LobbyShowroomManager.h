#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DS2LobbyShowroomManager.generated.h"

class ADS2LobbyGameState;
class ADS2PlayerState;
class ADS2VehiclePreviewActor;
class UWidgetComponent;
class ALight;

USTRUCT()
struct FDS2LobbyPadSlot
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<ADS2VehiclePreviewActor> PreviewActor = nullptr;

	UPROPERTY()
	TObjectPtr<UWidgetComponent> NameplateWidget = nullptr;

	FName DisplayedVehicleId = NAME_None;
	int32 SlotIndex = INDEX_NONE;
};

/**
 * Client-side presentation manager in LobbyMap.
 * Reads replicated ADS2LobbyGameState / ADS2PlayerState vehicle IDs and spawns local-only,
 * non-driveable ADS2VehiclePreviewActor instances at up to 8 showroom pads.
 */
UCLASS(Config = Game)
class DS2_API ADS2LobbyShowroomManager : public AActor
{
	GENERATED_BODY()

public:
	ADS2LobbyShowroomManager();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UFUNCTION(BlueprintCallable, Category = "DS2|Lobby")
	void RefreshShowroom();

protected:
	/** Up to 8 local pad transforms relative to this actor. Auto-populated if empty. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Lobby")
	TArray<FTransform> PadRelativeTransforms;

	/** Name tag Widget Blueprint (UDS2NameplateWidget child). Config/DefaultGame.ini. */
	UPROPERTY(Config) FSoftClassPath NameplateWidgetClass;

	/** Height of the name tag above the pad. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DS2|Lobby")
	float NameplateHeight = 185.0f;

	/** Display light per pad (index = slot). Full brightness while a car is parked there, dimmed while the bay is open. */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "DS2|Lobby|Presentation")
	TArray<TObjectPtr<ALight>> PadKeyLights;

	/** Fraction of a pad light's placed intensity used while its bay is empty. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Lobby|Presentation", meta = (ClampMin = "0", ClampMax = "1"))
	float EmptyPadLightScale = 0.22f;

	/** Per-pad "open bay" dressing (index = slot), shown only while no car is parked there. */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "DS2|Lobby|Presentation")
	TArray<TObjectPtr<AActor>> EmptyPadMarkers;

	UPROPERTY(Transient)
	TMap<int32, FDS2LobbyPadSlot> ActivePadsByPlayerId;

	TArray<float> PadKeyLightBaseIntensity;
	int32 LastOccupiedMask = -1;
	void UpdatePadPresentation();

	FTimerHandle ReconcileTimerHandle;
	bool bBoundToGameState = false;

	void EnsureDefaultPadLayout();
	void BindGameStateIfReady();
	FTransform GetPadWorldTransform(int32 SlotIndex) const;
	void DestroyPadSlot(FDS2LobbyPadSlot& PadSlot);
	void ClearAllPads();
	void UpdateNameplate(FDS2LobbyPadSlot& PadSlot, const ADS2PlayerState* PS, const FString& VehicleDisplayName, const FTransform& PadTransform);

	UFUNCTION()
	void HandleLobbyStateChanged();
};
