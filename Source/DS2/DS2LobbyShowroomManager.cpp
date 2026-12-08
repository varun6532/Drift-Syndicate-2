#include "DS2LobbyShowroomManager.h"

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/WidgetComponent.h"
#include "DS2CatalogSubsystem.h"
#include "DS2LobbyDisplays.h"
#include "DS2LobbyGameState.h"
#include "DS2PlayerState.h"
#include "DS2ScreenWidgets.h"
#include "DS2VehiclePreviewActor.h"
#include "Components/LightComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/Light.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Misc/ConfigCacheIni.h"
#include "TimerManager.h"

namespace
{
#if !UE_BUILD_SHIPPING
	// Layout QA only: fills open pads with the default car so all 8 bays, camera clearances and lighting can be
	// checked without 8 clients. Off by default; compiled out of Shipping. Usage: ds2.Lobby.DebugFillPads 8
	TAutoConsoleVariable<int32> CVarDS2LobbyDebugFillPads(
		TEXT("ds2.Lobby.DebugFillPads"), 0,
		TEXT("Dev only: show catalog cars (in catalog order) on up to N lobby pads that have no player."), ECVF_Cheat);
	TAutoConsoleVariable<int32> CVarDS2LobbyDebugFillOffset(
		TEXT("ds2.Lobby.DebugFillOffset"), 0,
		TEXT("Dev only: catalog index the DebugFillPads cars start from."), ECVF_Cheat);
#endif

	/**
	 * Lobby car class to spawn on the pads. A Blueprint child (BP_LobbyCar) registers itself with the
	 * lobby camera director in BeginPlay/EndPlay. Override with [DS2Lobby] LobbyCarClass in DefaultGame.ini.
	 */
	UClass* ResolveLobbyCarClass()
	{
		FString ClassPath = TEXT("/Game/DS2_Work/Blueprints/Lobby/BP_LobbyCar.BP_LobbyCar_C");
		GConfig->GetString(TEXT("DS2Lobby"), TEXT("LobbyCarClass"), ClassPath, GGameIni);
		if (UClass* LobbyCarClass = LoadClass<ADS2VehiclePreviewActor>(nullptr, *ClassPath))
		{
			return LobbyCarClass;
		}
		UE_LOG(LogTemp, Warning, TEXT("DS2Lobby: LobbyCarClass '%s' not found, spawning plain ADS2VehiclePreviewActor."), *ClassPath);
		return ADS2VehiclePreviewActor::StaticClass();
	}
}

ADS2LobbyShowroomManager::ADS2LobbyShowroomManager()
{
	bReplicates = false;
	PrimaryActorTick.bCanEverTick = false;

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("RootScene"));
	SetRootComponent(Root);
	EnsureDefaultPadLayout();
}

void ADS2LobbyShowroomManager::EnsureDefaultPadLayout()
{
	if (!PadRelativeTransforms.IsEmpty())
	{
		return;
	}

	// Arrange 8 showroom bays in two clean staggered rows facing the LobbyCamera
	for (int32 Index = 0; Index < 8; ++Index)
	{
		const int32 Row = Index / 4;
		const int32 Col = Index % 4;
		const double X = (Row == 0) ? -280.0 : 320.0;
		const double Y = (Col - 1.5) * 420.0 + (Row * 140.0);
		const double Yaw = (Y > 0.0) ? -155.0 : 155.0;
		PadRelativeTransforms.Add(FTransform(FRotator(0.0, Yaw, 0.0), FVector(X, Y, 36.0), FVector::OneVector));
	}
}

void ADS2LobbyShowroomManager::BeginPlay()
{
	Super::BeginPlay();

	EnsureDefaultPadLayout();

	PadKeyLightBaseIntensity.SetNum(PadKeyLights.Num());
	for (int32 Index = 0; Index < PadKeyLights.Num(); ++Index)
	{
		const ALight* KeyLight = PadKeyLights[Index];
		PadKeyLightBaseIntensity[Index] = (KeyLight && KeyLight->GetLightComponent()) ? KeyLight->GetLightComponent()->Intensity : 0.0f;
	}
	UpdatePadPresentation();

	BindGameStateIfReady();
	RefreshShowroom();

	// Periodic safety reconciliation handles late GameState/PlayerState replication arrivals cleanly.
	if (GetWorld())
	{
		GetWorld()->GetTimerManager().SetTimer(
			ReconcileTimerHandle,
			this,
			&ADS2LobbyShowroomManager::RefreshShowroom,
			0.4f,
			true);
	}
}

void ADS2LobbyShowroomManager::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (GetWorld())
	{
		GetWorld()->GetTimerManager().ClearTimer(ReconcileTimerHandle);
	}
	ClearAllPads();
	Super::EndPlay(EndPlayReason);
}

void ADS2LobbyShowroomManager::BindGameStateIfReady()
{
	if (bBoundToGameState || !GetWorld())
	{
		return;
	}

	if (ADS2LobbyGameState* LobbyGS = GetWorld()->GetGameState<ADS2LobbyGameState>())
	{
		LobbyGS->OnLobbyStateChanged.RemoveDynamic(this, &ADS2LobbyShowroomManager::HandleLobbyStateChanged);
		LobbyGS->OnLobbyStateChanged.AddDynamic(this, &ADS2LobbyShowroomManager::HandleLobbyStateChanged);
		bBoundToGameState = true;
	}
}

void ADS2LobbyShowroomManager::HandleLobbyStateChanged()
{
	RefreshShowroom();
}

FTransform ADS2LobbyShowroomManager::GetPadWorldTransform(int32 SlotIndex) const
{
	const int32 SafeIndex = PadRelativeTransforms.IsEmpty() ? 0 : FMath::Clamp(SlotIndex, 0, PadRelativeTransforms.Num() - 1);
	const FTransform Rel = PadRelativeTransforms.IsValidIndex(SafeIndex) ? PadRelativeTransforms[SafeIndex] : FTransform::Identity;
	return Rel * GetActorTransform();
}

void ADS2LobbyShowroomManager::DestroyPadSlot(FDS2LobbyPadSlot& PadSlot)
{
	if (PadSlot.PreviewActor)
	{
		PadSlot.PreviewActor->Destroy();
		PadSlot.PreviewActor = nullptr;
	}
	if (PadSlot.NameplateWidget)
	{
		PadSlot.NameplateWidget->DestroyComponent();
		PadSlot.NameplateWidget = nullptr;
	}
}

void ADS2LobbyShowroomManager::ClearAllPads()
{
	for (TPair<int32, FDS2LobbyPadSlot>& Pair : ActivePadsByPlayerId)
	{
		DestroyPadSlot(Pair.Value);
	}
	ActivePadsByPlayerId.Reset();
}

void ADS2LobbyShowroomManager::RefreshShowroom()
{
	BindGameStateIfReady();

	UWorld* World = GetWorld();
	const ADS2LobbyGameState* LobbyGS = World ? World->GetGameState<ADS2LobbyGameState>() : nullptr;
	const UDS2CatalogSubsystem* Catalog = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2CatalogSubsystem>() : nullptr;
	if (!World || !LobbyGS || !Catalog)
	{
		return;
	}

	const TArray<ADS2PlayerState*> Players = LobbyGS->GetSortedLobbyPlayers();
	TSet<int32> ActivePlayerIds;

	for (int32 FallbackIdx = 0; FallbackIdx < Players.Num(); ++FallbackIdx)
	{
		const ADS2PlayerState* PS = Players[FallbackIdx];
		if (!PS)
		{
			continue;
		}

		const int32 PlayerKey = PS->GetPlayerId();
		ActivePlayerIds.Add(PlayerKey);

		const int32 SlotIndex = (PS->GetLobbySlotIndex() >= 0) ? PS->GetLobbySlotIndex() : FallbackIdx;
		const FTransform PadTransform = GetPadWorldTransform(SlotIndex);
		FDS2LobbyPadSlot& PadSlot = ActivePadsByPlayerId.FindOrAdd(PlayerKey);

		if (PadSlot.SlotIndex != SlotIndex)
		{
			PadSlot.SlotIndex = SlotIndex;
			if (PadSlot.PreviewActor)
			{
				PadSlot.PreviewActor->SetActorTransform(PadTransform);
			}
		}

		FDS2VehicleDefinition VehicleDef;
		const bool bHasValidVehicle = Catalog->FindVehicleById(PS->GetSelectedVehicleId(), VehicleDef);
		if (bHasValidVehicle)
		{
			if (!PadSlot.PreviewActor)
			{
				FActorSpawnParameters SpawnParams;
				SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				PadSlot.PreviewActor = World->SpawnActor<ADS2VehiclePreviewActor>(ResolveLobbyCarClass(), PadTransform, SpawnParams);
			}
			if (PadSlot.PreviewActor && PadSlot.DisplayedVehicleId != VehicleDef.VehicleId)
			{
				PadSlot.PreviewActor->ApplyVehicleDefinition(VehicleDef);
				PadSlot.DisplayedVehicleId = VehicleDef.VehicleId;
			}
		}

		const FString VehicleDisplay = bHasValidVehicle ? VehicleDef.DisplayName.ToString() : TEXT("Selecting...");
		UpdateNameplate(PadSlot, PS, VehicleDisplay, PadTransform);
	}

#if !UE_BUILD_SHIPPING
	if (const int32 DebugFill = FMath::Clamp(CVarDS2LobbyDebugFillPads.GetValueOnGameThread(), 0, PadRelativeTransforms.Num()))
	{
		TSet<int32> UsedSlots;
		for (const TPair<int32, FDS2LobbyPadSlot>& Pair : ActivePadsByPlayerId)
		{
			if (ActivePlayerIds.Contains(Pair.Key)) { UsedSlots.Add(Pair.Value.SlotIndex); }
		}
		// Cycle through the catalog so every car's preview (body + wheel placement) can be checked in one view.
		const TArray<FDS2VehicleDefinition> DebugCars = Catalog->GetAllVehicles();
		if (DebugCars.Num() > 0)
		{
			for (int32 Slot = 0; Slot < DebugFill; ++Slot)
			{
				const int32 DebugKey = -1000 - Slot;
				if (UsedSlots.Contains(Slot) && !ActivePadsByPlayerId.Contains(DebugKey)) { continue; }
				ActivePlayerIds.Add(DebugKey);
				FDS2LobbyPadSlot& PadSlot = ActivePadsByPlayerId.FindOrAdd(DebugKey);
				if (!PadSlot.PreviewActor)
				{
					FActorSpawnParameters SpawnParams;
					SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
					PadSlot.PreviewActor = World->SpawnActor<ADS2VehiclePreviewActor>(ResolveLobbyCarClass(), GetPadWorldTransform(Slot), SpawnParams);
					if (PadSlot.PreviewActor) { PadSlot.PreviewActor->ApplyVehicleDefinition(DebugCars[(Slot + CVarDS2LobbyDebugFillOffset.GetValueOnGameThread()) % DebugCars.Num()]); }
					PadSlot.SlotIndex = Slot;
				}
			}
		}
	}
#endif

	// Clean up disconnected/departed players immediately
	TArray<int32> KeysToRemove;
	for (const TPair<int32, FDS2LobbyPadSlot>& Pair : ActivePadsByPlayerId)
	{
		if (!ActivePlayerIds.Contains(Pair.Key))
		{
			KeysToRemove.Add(Pair.Key);
		}
	}
	for (int32 Key : KeysToRemove)
	{
		if (FDS2LobbyPadSlot* PadSlot = ActivePadsByPlayerId.Find(Key))
		{
			DestroyPadSlot(*PadSlot);
		}
		ActivePadsByPlayerId.Remove(Key);
	}

	UpdatePadPresentation();
}

void ADS2LobbyShowroomManager::UpdatePadPresentation()
{
	// A bay counts as occupied once its car preview exists, so lights and markers follow what is actually shown.
	int32 OccupiedMask = 0;
	for (const TPair<int32, FDS2LobbyPadSlot>& Pair : ActivePadsByPlayerId)
	{
		if (Pair.Value.PreviewActor && Pair.Value.SlotIndex >= 0 && Pair.Value.SlotIndex < 31)
		{
			OccupiedMask |= (1 << Pair.Value.SlotIndex);
		}
	}
	if (OccupiedMask == LastOccupiedMask)
	{
		return;
	}
	LastOccupiedMask = OccupiedMask;

	for (int32 Index = 0; Index < PadKeyLights.Num(); ++Index)
	{
		ALight* KeyLight = PadKeyLights[Index];
		ULightComponent* LightComp = KeyLight ? KeyLight->GetLightComponent() : nullptr;
		if (LightComp && PadKeyLightBaseIntensity.IsValidIndex(Index))
		{
			const bool bOccupied = (OccupiedMask & (1 << Index)) != 0;
			LightComp->SetIntensity(PadKeyLightBaseIntensity[Index] * (bOccupied ? 1.0f : EmptyPadLightScale));
		}
	}
	for (int32 Index = 0; Index < EmptyPadMarkers.Num(); ++Index)
	{
		if (AActor* Marker = EmptyPadMarkers[Index])
		{
			Marker->SetActorHiddenInGame((OccupiedMask & (1 << Index)) != 0);
		}
	}
}

void ADS2LobbyShowroomManager::UpdateNameplate(FDS2LobbyPadSlot& PadSlot, const ADS2PlayerState* PS, const FString& VehicleDisplayName, const FTransform& PadTransform)
{
	if (!PS || !GetWorld())
	{
		return;
	}

	if (!PadSlot.NameplateWidget)
	{
		UWidgetComponent* WidgetComp = NewObject<UWidgetComponent>(this);
		WidgetComp->RegisterComponent();
		WidgetComp->AttachToComponent(GetRootComponent(), FAttachmentTransformRules::KeepWorldTransform);
		WidgetComp->SetWidgetSpace(EWidgetSpace::Screen);
		WidgetComp->SetDrawAtDesiredSize(true);
		WidgetComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		PadSlot.NameplateWidget = WidgetComp;
	}

	const FVector LabelLoc = PadTransform.GetLocation() + FVector(0.0, 0.0, NameplateHeight);
	PadSlot.NameplateWidget->SetWorldLocation(LabelLoc);

	UUserWidget* LabelWidget = PadSlot.NameplateWidget->GetUserWidgetObject();

	// Designer-made name tag (WBP_DS2_Nameplate).
	if (!LabelWidget)
	{
		if (UClass* PlateClass = NameplateWidgetClass.TryLoadClass<UDS2NameplateWidget>())
		{
			LabelWidget = CreateWidget<UUserWidget>(GetWorld(), PlateClass);
			PadSlot.NameplateWidget->SetWidget(LabelWidget);
		}
	}
	if (UDS2NameplateWidget* Plate = Cast<UDS2NameplateWidget>(LabelWidget))
	{
		Plate->SetPlate(PS->GetEffectiveDisplayName(), VehicleDisplayName, PS->IsReady(), PS->IsHost());
		return;
	}

	// Fallback when the Widget Blueprint is missing: plain code-built text tag.
	if (!LabelWidget)
	{
		LabelWidget = CreateWidget<UUserWidget>(GetWorld(), UDS2CodeBuiltWidget::StaticClass());
		if (LabelWidget && LabelWidget->WidgetTree)
		{
			UVerticalBox* Box = LabelWidget->WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("LabelBox"));
			LabelWidget->WidgetTree->RootWidget = Box;

			UTextBlock* NameText = LabelWidget->WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("NameText"));
			NameText->SetJustification(ETextJustify::Center);
			Box->AddChildToVerticalBox(NameText);

			UTextBlock* CarText = LabelWidget->WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("CarText"));
			CarText->SetJustification(ETextJustify::Center);
			Box->AddChildToVerticalBox(CarText);

			UTextBlock* ReadyText = LabelWidget->WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("ReadyText"));
			ReadyText->SetJustification(ETextJustify::Center);
			Box->AddChildToVerticalBox(ReadyText);
		}
		PadSlot.NameplateWidget->SetWidget(LabelWidget);
	}

	if (LabelWidget && LabelWidget->WidgetTree)
	{
		if (UTextBlock* NameText = Cast<UTextBlock>(LabelWidget->WidgetTree->FindWidget(TEXT("NameText"))))
		{
			const FString RoleTag = PS->IsHost() ? TEXT(" [HOST]") : TEXT("");
			NameText->SetText(FText::FromString(PS->GetEffectiveDisplayName() + RoleTag));
			NameText->SetColorAndOpacity(FSlateColor(FLinearColor::White));
		}
		if (UTextBlock* CarText = Cast<UTextBlock>(LabelWidget->WidgetTree->FindWidget(TEXT("CarText"))))
		{
			CarText->SetText(FText::FromString(VehicleDisplayName));
			CarText->SetColorAndOpacity(FSlateColor(FLinearColor(0.68f, 0.85f, 0.98f, 1.0f)));
		}
		if (UTextBlock* ReadyText = Cast<UTextBlock>(LabelWidget->WidgetTree->FindWidget(TEXT("ReadyText"))))
		{
			ReadyText->SetText(FText::FromString(PS->IsReady() ? TEXT("READY") : TEXT("NOT READY")));
			ReadyText->SetColorAndOpacity(FSlateColor(PS->IsReady()
				? FLinearColor(0.25f, 0.92f, 0.45f, 1.0f)
				: FLinearColor(1.0f, 0.73f, 0.44f, 1.0f)));
		}
	}
}
