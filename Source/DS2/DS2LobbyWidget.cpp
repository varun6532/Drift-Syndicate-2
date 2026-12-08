#include "DS2LobbyWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "DS2CatalogSubsystem.h"
#include "DS2LobbyGameState.h"
#include "DS2LobbyPlayerController.h"
#include "DS2PlayerState.h"
#include "DS2UIStyle.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "TimerManager.h"

TSharedRef<SWidget> UDS2LobbyWidget::RebuildWidget()
{
	if (!IsDesignTime())
	{
		BuildLobbyLayout();
	}
	return Super::RebuildWidget();
}

void UDS2LobbyWidget::OnWidgetRebuilt()
{
	Super::OnWidgetRebuilt();

	if (!IsDesignTime())
	{
		TryBindGameState();
		RefreshLobbyUI();
	}
}

void UDS2LobbyWidget::NativeConstruct()
{
	Super::NativeConstruct();

	TryBindGameState();
	RefreshLobbyUI();

	if (GetWorld() && !GetWorld()->GetTimerManager().IsTimerActive(RefreshTimerHandle))
	{
		GetWorld()->GetTimerManager().SetTimer(
			RefreshTimerHandle,
			this,
			&UDS2LobbyWidget::RefreshLobbyUI,
			0.5f,
			true);
	}
}

void UDS2LobbyWidget::NativeDestruct()
{
	if (GetWorld())
	{
		GetWorld()->GetTimerManager().ClearTimer(RefreshTimerHandle);
	}
	if (bBoundGameState && GetWorld())
	{
		if (ADS2LobbyGameState* LobbyGS = GetWorld()->GetGameState<ADS2LobbyGameState>())
		{
			LobbyGS->OnLobbyStateChanged.RemoveDynamic(this, &UDS2LobbyWidget::HandleLobbyStateChanged);
		}
	}
	bBoundGameState = false;
	Super::NativeDestruct();
}

void UDS2LobbyWidget::BuildLobbyLayout()
{
	if (bUIBuilt || !WidgetTree)
	{
		return;
	}
	bUIBuilt = true;

	UCanvasPanel* RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("LobbyCanvas"));
	WidgetTree->RootWidget = RootCanvas;

	// Top Header Bar
	UBorder* TopBar = DS2UIStyle::MakePanelBorder(WidgetTree, DS2UIStyle::PanelBg, FMargin(20.0f, 12.0f));
	UCanvasPanelSlot* TopSlot = RootCanvas->AddChildToCanvas(TopBar);
	TopSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 0.0f));
	TopSlot->SetOffsets(FMargin(24.0f, 18.0f, 24.0f, 76.0f));

	UHorizontalBox* HeaderRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	TopBar->SetContent(HeaderRow);

	UTextBlock* Title = DS2UIStyle::MakeText(WidgetTree, TEXT("MULTIPLAYER LOBBY"), 20, DS2UIStyle::TextPrimary, false);
	UHorizontalBoxSlot* TitleSlot = HeaderRow->AddChildToHorizontalBox(Title);
	TitleSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));

	CapacityText = DS2UIStyle::MakeText(WidgetTree, TEXT("Drivers: 0 / 8"), 15, DS2UIStyle::TextAccent, false);
	UHorizontalBoxSlot* CapSlot = HeaderRow->AddChildToHorizontalBox(CapacityText);
	CapSlot->SetPadding(FMargin(16.0f, 0.0f));

	ActiveTrackHeaderText = DS2UIStyle::MakeText(WidgetTree, TEXT("Track: -"), 15, DS2UIStyle::TextAmber, false);
	HeaderRow->AddChildToHorizontalBox(ActiveTrackHeaderText);

	// Left Roster Panel
	UBorder* LeftPanel = DS2UIStyle::MakePanelBorder(WidgetTree, DS2UIStyle::PanelBg, FMargin(16.0f, 14.0f));
	UCanvasPanelSlot* LeftSlot = RootCanvas->AddChildToCanvas(LeftPanel);
	LeftSlot->SetAnchors(FAnchors(0.0f, 0.5f, 0.0f, 0.5f));
	LeftSlot->SetAlignment(FVector2D(0.0f, 0.5f));
	LeftSlot->SetPosition(FVector2D(24.0f, 0.0f));
	LeftSlot->SetSize(FVector2D(370.0f, 440.0f));

	UVerticalBox* LeftBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	LeftPanel->SetContent(LeftBox);
	LeftBox->AddChildToVerticalBox(DS2UIStyle::MakeText(WidgetTree, TEXT("DRIVERS IN LOBBY"), 14, DS2UIStyle::TextAccent));

	LocalLockInfoText = DS2UIStyle::MakeText(WidgetTree, TEXT("Your vehicle is locked for this lobby."), 11, DS2UIStyle::TextMuted);
	UVerticalBoxSlot* LockSlot = LeftBox->AddChildToVerticalBox(LocalLockInfoText);
	LockSlot->SetPadding(FMargin(0.0f, 4.0f, 0.0f, 8.0f));

	PlayerRosterScroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass());
	UVerticalBoxSlot* RosterSlot = LeftBox->AddChildToVerticalBox(PlayerRosterScroll);
	RosterSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));

	// Right Track & Race Settings Panel
	UBorder* RightPanel = DS2UIStyle::MakePanelBorder(WidgetTree, DS2UIStyle::PanelBg, FMargin(16.0f, 14.0f));
	UCanvasPanelSlot* RightSlot = RootCanvas->AddChildToCanvas(RightPanel);
	RightSlot->SetAnchors(FAnchors(1.0f, 0.5f, 1.0f, 0.5f));
	RightSlot->SetAlignment(FVector2D(1.0f, 0.5f));
	RightSlot->SetPosition(FVector2D(-24.0f, 0.0f));
	RightSlot->SetSize(FVector2D(360.0f, 440.0f));

	UVerticalBox* RightBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	RightPanel->SetContent(RightBox);

	RightBox->AddChildToVerticalBox(DS2UIStyle::MakeText(WidgetTree, TEXT("RACE TRACK SELECTION"), 14, DS2UIStyle::TextAccent));
	TrackRoleNoticeText = DS2UIStyle::MakeText(WidgetTree, TEXT("Checking host permissions..."), 11, DS2UIStyle::TextMuted);
	UVerticalBoxSlot* NoticeSlot = RightBox->AddChildToVerticalBox(TrackRoleNoticeText);
	NoticeSlot->SetPadding(FMargin(0.0f, 4.0f, 0.0f, 8.0f));

	TrackListContainer = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	UVerticalBoxSlot* TrackSlot = RightBox->AddChildToVerticalBox(TrackListContainer);
	TrackSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));

	LobbyPhaseText = DS2UIStyle::MakeText(WidgetTree, TEXT("Waiting for players..."), 12, DS2UIStyle::TextAmber);
	RightBox->AddChildToVerticalBox(LobbyPhaseText);

	// Bottom Action Bar
	UBorder* BottomBar = DS2UIStyle::MakePanelBorder(WidgetTree, DS2UIStyle::PanelBg, FMargin(18.0f, 12.0f));
	UCanvasPanelSlot* BottomSlot = RootCanvas->AddChildToCanvas(BottomBar);
	BottomSlot->SetAnchors(FAnchors(0.0f, 1.0f, 1.0f, 1.0f));
	BottomSlot->SetAlignment(FVector2D(0.0f, 1.0f));
	BottomSlot->SetOffsets(FMargin(24.0f, -18.0f, 24.0f, 84.0f));

	UHorizontalBox* ActionRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	BottomBar->SetContent(ActionRow);

	BtnLeaveLobby = DS2UIStyle::MakeButton(WidgetTree, TEXT("Leave Lobby"), DS2UIStyle::ButtonDanger, 14);
	BtnLeaveLobby->OnClicked.AddDynamic(this, &UDS2LobbyWidget::OnLeaveLobbyClicked);
	UHorizontalBoxSlot* LeaveSlot = ActionRow->AddChildToHorizontalBox(BtnLeaveLobby);
	LeaveSlot->SetPadding(FMargin(0.0f, 0.0f, 12.0f, 0.0f));

	FeedbackText = DS2UIStyle::MakeText(WidgetTree, TEXT(""), 12, DS2UIStyle::TextAmber);
	UHorizontalBoxSlot* FbSlot = ActionRow->AddChildToHorizontalBox(FeedbackText);
	FbSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	FbSlot->SetPadding(FMargin(8.0f, 0.0f));

	BtnToggleReady = DS2UIStyle::MakeButton(WidgetTree, TEXT("Ready Up"), DS2UIStyle::ButtonPrimary, 15, &TxtToggleReady);
	BtnToggleReady->OnClicked.AddDynamic(this, &UDS2LobbyWidget::OnReadyClicked);
	UHorizontalBoxSlot* ReadySlot = ActionRow->AddChildToHorizontalBox(BtnToggleReady);
	ReadySlot->SetPadding(FMargin(8.0f, 0.0f));

	BtnStartRace = DS2UIStyle::MakeButton(WidgetTree, TEXT("Start Race"), DS2UIStyle::ButtonSuccess, 15);
	BtnStartRace->OnClicked.AddDynamic(this, &UDS2LobbyWidget::OnStartRaceClicked);
	UHorizontalBoxSlot* StartSlot = ActionRow->AddChildToHorizontalBox(BtnStartRace);
	StartSlot->SetPadding(FMargin(8.0f, 0.0f, 0.0f, 0.0f));
}

void UDS2LobbyWidget::TryBindGameState()
{
	if (bBoundGameState || !GetWorld())
	{
		return;
	}
	if (ADS2LobbyGameState* LobbyGS = GetWorld()->GetGameState<ADS2LobbyGameState>())
	{
		LobbyGS->OnLobbyStateChanged.RemoveDynamic(this, &UDS2LobbyWidget::HandleLobbyStateChanged);
		LobbyGS->OnLobbyStateChanged.AddDynamic(this, &UDS2LobbyWidget::HandleLobbyStateChanged);
		bBoundGameState = true;
	}
}

void UDS2LobbyWidget::HandleLobbyStateChanged()
{
	RefreshLobbyUI();
}

void UDS2LobbyWidget::ShowFeedbackMessage(const FString& Message, bool bIsError)
{
	if (FeedbackText)
	{
		FeedbackText->SetText(FText::FromString(Message));
		FeedbackText->SetColorAndOpacity(FSlateColor(bIsError ? DS2UIStyle::TextError : DS2UIStyle::TextAmber));
	}
}

void UDS2LobbyWidget::RefreshLobbyUI()
{
	TryBindGameState();

	const UWorld* World = GetWorld();
	const ADS2LobbyGameState* LobbyGS = World ? World->GetGameState<ADS2LobbyGameState>() : nullptr;
	const UDS2CatalogSubsystem* Catalog = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2CatalogSubsystem>() : nullptr;
	const APlayerController* OwningPC = GetOwningPlayer();
	const ADS2PlayerState* LocalPS = OwningPC ? OwningPC->GetPlayerState<ADS2PlayerState>() : nullptr;
	if (!LobbyGS || !Catalog)
	{
		return;
	}

	const bool bLocalIsHost = LocalPS && LocalPS->IsHost();

	if (CapacityText)
	{
		CapacityText->SetText(FText::FromString(FString::Printf(
			TEXT("Drivers: %d / %d"),
			LobbyGS->GetCurrentPlayerCount(),
			LobbyGS->GetMaxLobbyPlayers())));
	}

	FDS2TrackDefinition SelectedTrackDef;
	const bool bHasTrack = Catalog->FindTrackById(LobbyGS->GetSelectedTrackId(), SelectedTrackDef);
	if (ActiveTrackHeaderText)
	{
		ActiveTrackHeaderText->SetText(FText::FromString(FString::Printf(
			TEXT("Track: %s"),
			bHasTrack ? *SelectedTrackDef.DisplayName.ToString() : TEXT("Selecting..."))));
	}

	if (LobbyPhaseText)
	{
		LobbyPhaseText->SetText(FText::FromString(LobbyGS->GetLobbyStatusMessage()));
		LobbyPhaseText->SetColorAndOpacity(FSlateColor(LobbyGS->CanStartRace() ? DS2UIStyle::TextGreen : DS2UIStyle::TextAmber));
	}

	if (LocalLockInfoText && LocalPS)
	{
		FDS2VehicleDefinition MyVeh;
		const bool bHasVeh = Catalog->FindVehicleById(LocalPS->GetSelectedVehicleId(), MyVeh);
		LocalLockInfoText->SetText(FText::FromString(FString::Printf(
			TEXT("Locked Car: %s (Leave lobby to switch vehicles)"),
			bHasVeh ? *MyVeh.DisplayName.ToString() : TEXT("Validating..."))));
	}

	// Rebuild player roster
	if (PlayerRosterScroll && WidgetTree)
	{
		PlayerRosterScroll->ClearChildren();
		const TArray<ADS2PlayerState*> Players = LobbyGS->GetSortedLobbyPlayers();
		for (const ADS2PlayerState* PS : Players)
		{
			if (!PS) continue;

			FDS2VehicleDefinition VehDef;
			const bool bFoundVeh = Catalog->FindVehicleById(PS->GetSelectedVehicleId(), VehDef);
			const FString CarName = bFoundVeh ? VehDef.DisplayName.ToString() : TEXT("Validating...");

			UBorder* RowBorder = DS2UIStyle::MakePanelBorder(WidgetTree, DS2UIStyle::CardBg, FMargin(10.0f, 8.0f));
			UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
			RowBorder->SetContent(Row);

			const FString HostTag = PS->IsHost() ? TEXT(" [HOST]") : TEXT("");
			const FString LeftText = FString::Printf(TEXT("%s%s\n%s"), *PS->GetEffectiveDisplayName(), *HostTag, *CarName);
			UTextBlock* PlayerTxt = DS2UIStyle::MakeText(WidgetTree, LeftText, 12, DS2UIStyle::TextPrimary);
			UHorizontalBoxSlot* PSlot = Row->AddChildToHorizontalBox(PlayerTxt);
			PSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));

			UTextBlock* ReadyTxt = DS2UIStyle::MakeText(
				WidgetTree,
				PS->IsReady() ? TEXT("READY") : TEXT("NOT READY"),
				12,
				PS->IsReady() ? DS2UIStyle::TextGreen : DS2UIStyle::TextAmber,
				false);
			Row->AddChildToHorizontalBox(ReadyTxt);

			PlayerRosterScroll->AddChild(RowBorder);
		}
	}

	// Rebuild track selection list
	if (TrackListContainer && WidgetTree)
	{
		TrackListContainer->ClearChildren();
		TrackActionProxies.Reset();

		if (TrackRoleNoticeText)
		{
			TrackRoleNoticeText->SetText(FText::FromString(bLocalIsHost
				? TEXT("Host Controls: Select a DS2 racing map.")
				: TEXT("Host controls track selection (read-only).")));
		}

		const TArray<FDS2TrackDefinition> Tracks = Catalog->GetAllTracks();
		for (int32 Idx = 0; Idx < Tracks.Num(); ++Idx)
		{
			const FDS2TrackDefinition& Track = Tracks[Idx];
			const bool bSelected = (Track.TrackId == LobbyGS->GetSelectedTrackId());
			const FString Label = FString::Printf(TEXT("%s%s"),
				bSelected ? TEXT("> ") : TEXT(""),
				*Track.DisplayName.ToString());

			UButton* TrackBtn = DS2UIStyle::MakeButton(
				WidgetTree,
				Label,
				bSelected ? DS2UIStyle::ButtonPrimary : DS2UIStyle::ButtonDefault,
				13);
			TrackBtn->SetIsEnabled(bLocalIsHost && LobbyGS->GetLobbyPhase() != EDS2LobbyPhase::StartingRace);

			UDS2ButtonActionTag* Proxy = NewObject<UDS2ButtonActionTag>(this);
			Proxy->Index = Idx;
			Proxy->TagId = Track.TrackId;
			Proxy->OnTaggedClicked.AddDynamic(this, &UDS2LobbyWidget::OnTrackButtonClicked);
			TrackBtn->OnClicked.AddDynamic(Proxy, &UDS2ButtonActionTag::HandleClicked);
			TrackActionProxies.Add(Proxy);

			UVerticalBoxSlot* TSlot = TrackListContainer->AddChildToVerticalBox(TrackBtn);
			TSlot->SetPadding(FMargin(0.0f, 4.0f));
		}
	}

	// Ready & Start controls
	if (BtnToggleReady && TxtToggleReady)
	{
		const bool bReady = LocalPS && LocalPS->IsReady();
		TxtToggleReady->SetText(FText::FromString(bReady ? TEXT("Cancel Ready") : TEXT("Ready Up")));
		BtnToggleReady->SetBackgroundColor(bReady ? DS2UIStyle::ButtonSuccess : DS2UIStyle::ButtonPrimary);
		BtnToggleReady->SetIsEnabled(LobbyGS->GetLobbyPhase() != EDS2LobbyPhase::StartingRace);
	}

	if (BtnStartRace)
	{
		BtnStartRace->SetVisibility(bLocalIsHost ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
		BtnStartRace->SetIsEnabled(bLocalIsHost && LobbyGS->CanStartRace() && LobbyGS->GetLobbyPhase() != EDS2LobbyPhase::StartingRace);
	}
}

void UDS2LobbyWidget::OnReadyClicked()
{
	if (ADS2LobbyPlayerController* LobbyPC = Cast<ADS2LobbyPlayerController>(GetOwningPlayer()))
	{
		LobbyPC->ToggleReady();
	}
}

void UDS2LobbyWidget::OnStartRaceClicked()
{
	if (ADS2LobbyPlayerController* LobbyPC = Cast<ADS2LobbyPlayerController>(GetOwningPlayer()))
	{
		ShowFeedbackMessage(TEXT("Validating lobby and starting race..."));
		LobbyPC->StartRace();
	}
}

void UDS2LobbyWidget::OnLeaveLobbyClicked()
{
	if (ADS2LobbyPlayerController* LobbyPC = Cast<ADS2LobbyPlayerController>(GetOwningPlayer()))
	{
		ShowFeedbackMessage(TEXT("Leaving lobby..."));
		LobbyPC->LeaveLobby();
	}
}

void UDS2LobbyWidget::OnTrackButtonClicked(int32 Index, FName TrackId)
{
	if (ADS2LobbyPlayerController* LobbyPC = Cast<ADS2LobbyPlayerController>(GetOwningPlayer()))
	{
		LobbyPC->SelectTrack(TrackId);
	}
}
