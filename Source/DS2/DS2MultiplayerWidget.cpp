#include "DS2MultiplayerWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "DS2CatalogSubsystem.h"
#include "DS2PlayerProfileSubsystem.h"
#include "DS2GarageShowroom.h"
#include "DS2MenuPlayerController.h"
#include "DS2UIStyle.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"

TSharedRef<SWidget> UDS2MultiplayerWidget::RebuildWidget()
{
	if (!IsDesignTime())
	{
		BuildDynamicUI();
	}
	return Super::RebuildWidget();
}

void UDS2MultiplayerWidget::OnWidgetRebuilt()
{
	Super::OnWidgetRebuilt();

	if (!IsDesignTime())
	{
		BindOnlineDelegates();
		ReadLegacyNetworkSessionError();
		SetActivePage(IsInGameplayRaceWorld() ? EDS2MultiplayerPage::InRacePause : EDS2MultiplayerPage::MainMenu);
		RefreshAuthControls();
	}
}

void UDS2MultiplayerWidget::NativeConstruct()
{
	Super::NativeConstruct();

	BindOnlineDelegates();
	ReadLegacyNetworkSessionError();
	SetActivePage(IsInGameplayRaceWorld() ? EDS2MultiplayerPage::InRacePause : EDS2MultiplayerPage::MainMenu);
	RefreshAuthControls();
}

void UDS2MultiplayerWidget::NativeDestruct()
{
	UnbindOnlineDelegates();
	Super::NativeDestruct();
}

bool UDS2MultiplayerWidget::IsInGameplayRaceWorld() const
{
	const UWorld* World = GetWorld();
	const UDS2OnlineSubsystem* OnlineSub = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2OnlineSubsystem>() : nullptr;
	if (!World || !OnlineSub)
	{
		return false;
	}

	const FString CurrentPackage = World->GetOutermost()->GetName();
	const FString MenuPackage = OnlineSub->GetMainMenuMapPath();
	return !CurrentPackage.EndsWith(TEXT("DS2_MainMenu")) && CurrentPackage != MenuPackage;
}

void UDS2MultiplayerWidget::BuildDynamicUI()
{
	if (bUIBuilt || !WidgetTree)
	{
		return;
	}
	bUIBuilt = true;

	UCanvasPanel* RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("DS2RootCanvas"));
	WidgetTree->RootWidget = RootCanvas;

	MainPanelBorder = DS2UIStyle::MakePanelBorder(WidgetTree, DS2UIStyle::PanelBg, FMargin(22.0f, 18.0f));
	UCanvasPanelSlot* PanelSlot = RootCanvas->AddChildToCanvas(MainPanelBorder);

	if (IsInGameplayRaceWorld())
	{
		PanelSlot->SetAnchors(FAnchors(0.5f, 0.5f, 0.5f, 0.5f));
		PanelSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		PanelSlot->SetSize(FVector2D(460.0f, 340.0f));
	}
	else
	{
		// Anchored cleanly on the left so the live 3D garage showcase car remains visible on the right.
		PanelSlot->SetAnchors(FAnchors(0.0f, 0.5f, 0.0f, 0.5f));
		PanelSlot->SetAlignment(FVector2D(0.0f, 0.5f));
		PanelSlot->SetPosition(FVector2D(48.0f, 0.0f));
		PanelSlot->SetSize(FVector2D(490.0f, 640.0f));
	}

	RootContentBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	MainPanelBorder->SetContent(RootContentBox);

	auto AddVBoxItem = [](UVerticalBox* Box, UWidget* Child, const FMargin& Pad = FMargin(0.0f, 4.0f)) -> UVerticalBoxSlot*
	{
		UVerticalBoxSlot* S = Box->AddChildToVerticalBox(Child);
		S->SetPadding(Pad);
		return S;
	};

	HeaderTitleText = DS2UIStyle::MakeText(WidgetTree, TEXT("DRIFT SYNDICATE 2"), 22, DS2UIStyle::TextPrimary);
	AddVBoxItem(RootContentBox, HeaderTitleText, FMargin(0.0f, 2.0f));

	EOSStatusText = DS2UIStyle::MakeText(WidgetTree, TEXT("Checking EOS status..."), 12, DS2UIStyle::TextAccent);
	AddVBoxItem(RootContentBox, EOSStatusText, FMargin(0.0f, 2.0f, 0.0f, 10.0f));

	// ---------------- PAGE 1: MAIN MENU ----------------
	PageMainMenu = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	AddVBoxItem(RootContentBox, PageMainMenu, FMargin(0.0f, 6.0f));

	BtnLoginEOS = DS2UIStyle::MakeButton(WidgetTree, TEXT("Login to EOS"), DS2UIStyle::ButtonPrimary, 15, &TxtLoginEOS);
	BtnLoginEOS->OnClicked.AddDynamic(this, &UDS2MultiplayerWidget::OnLoginClicked);
	AddVBoxItem(PageMainMenu, BtnLoginEOS, FMargin(0.0f, 6.0f));

	BtnPlayMultiplayer = DS2UIStyle::MakeButton(WidgetTree, TEXT("Play Multiplayer"), DS2UIStyle::ButtonSuccess, 16);
	BtnPlayMultiplayer->OnClicked.AddDynamic(this, &UDS2MultiplayerWidget::OnPlayMultiplayerClicked);
	AddVBoxItem(PageMainMenu, BtnPlayMultiplayer, FMargin(0.0f, 6.0f));

	BtnSoloRace = DS2UIStyle::MakeButton(WidgetTree, TEXT("Play Solo"), DS2UIStyle::ButtonDefault, 14);
	BtnSoloRace->OnClicked.AddDynamic(this, &UDS2MultiplayerWidget::OnSoloRaceClicked);
	AddVBoxItem(PageMainMenu, BtnSoloRace, FMargin(0.0f, 6.0f));

	BtnLogoutEOS = DS2UIStyle::MakeButton(WidgetTree, TEXT("Sign Out of EOS"), DS2UIStyle::ButtonDanger, 13);
	BtnLogoutEOS->OnClicked.AddDynamic(this, &UDS2MultiplayerWidget::OnLogoutClicked);
	AddVBoxItem(PageMainMenu, BtnLogoutEOS, FMargin(0.0f, 10.0f));

	// ---------------- PAGE 2: MULTIPLAYER GARAGE ----------------
	PageGarage = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	AddVBoxItem(RootContentBox, PageGarage, FMargin(0.0f, 4.0f));

	AddVBoxItem(PageGarage, DS2UIStyle::MakeText(WidgetTree, TEXT("MULTIPLAYER GARAGE — CHOOSE YOUR CAR"), 14, DS2UIStyle::TextAccent), FMargin(0.0f, 4.0f));

	VehicleListContainer = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	AddVBoxItem(PageGarage, VehicleListContainer, FMargin(0.0f, 4.0f));

	UBorder* SpecsCard = DS2UIStyle::MakePanelBorder(WidgetTree, DS2UIStyle::CardBg, FMargin(12.0f, 10.0f));
	AddVBoxItem(PageGarage, SpecsCard, FMargin(0.0f, 8.0f));
	UVerticalBox* SpecsBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	SpecsCard->SetContent(SpecsBox);

	VehicleNameText = DS2UIStyle::MakeText(WidgetTree, TEXT("Vehicle"), 16, DS2UIStyle::TextPrimary);
	AddVBoxItem(SpecsBox, VehicleNameText, FMargin(0.0f, 2.0f));
	VehicleDescText = DS2UIStyle::MakeText(WidgetTree, TEXT(""), 11, DS2UIStyle::TextMuted);
	AddVBoxItem(SpecsBox, VehicleDescText, FMargin(0.0f, 2.0f));
	VehicleStatsText = DS2UIStyle::MakeText(WidgetTree, TEXT(""), 12, DS2UIStyle::TextAccent);
	AddVBoxItem(SpecsBox, VehicleStatsText, FMargin(0.0f, 4.0f));

	BtnConfirmVehicle = DS2UIStyle::MakeButton(WidgetTree, TEXT("Lock Selection & Continue"), DS2UIStyle::ButtonSuccess, 15);
	BtnConfirmVehicle->OnClicked.AddDynamic(this, &UDS2MultiplayerWidget::OnConfirmVehicleClicked);
	AddVBoxItem(PageGarage, BtnConfirmVehicle, FMargin(0.0f, 8.0f));

	BtnGarageBack = DS2UIStyle::MakeButton(WidgetTree, TEXT("Back to Main Menu"), DS2UIStyle::ButtonDefault, 13);
	BtnGarageBack->OnClicked.AddDynamic(this, &UDS2MultiplayerWidget::OnGarageBackClicked);
	AddVBoxItem(PageGarage, BtnGarageBack, FMargin(0.0f, 4.0f));

	// ---------------- PAGE 3: HOST / JOIN LOBBY BROWSER ----------------
	PageMatchmaking = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	AddVBoxItem(RootContentBox, PageMatchmaking, FMargin(0.0f, 4.0f));

	LockedCarSummaryText = DS2UIStyle::MakeText(WidgetTree, TEXT("Selected Car: None"), 13, DS2UIStyle::TextAccent);
	AddVBoxItem(PageMatchmaking, LockedCarSummaryText, FMargin(0.0f, 4.0f));

	UHorizontalBox* HostRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	AddVBoxItem(PageMatchmaking, HostRow, FMargin(0.0f, 6.0f));

	BtnCycleMaxPlayers = DS2UIStyle::MakeButton(WidgetTree, TEXT("Max: 8"), DS2UIStyle::ButtonDefault, 13, &TxtMaxPlayers);
	BtnCycleMaxPlayers->OnClicked.AddDynamic(this, &UDS2MultiplayerWidget::OnCycleMaxPlayersClicked);
	UHorizontalBoxSlot* MaxSlot = HostRow->AddChildToHorizontalBox(BtnCycleMaxPlayers);
	MaxSlot->SetPadding(FMargin(0.0f, 0.0f, 8.0f, 0.0f));

	BtnHostLobby = DS2UIStyle::MakeButton(WidgetTree, TEXT("Create Lobby"), DS2UIStyle::ButtonSuccess, 14);
	BtnHostLobby->OnClicked.AddDynamic(this, &UDS2MultiplayerWidget::OnHostLobbyClicked);
	UHorizontalBoxSlot* HostSlot = HostRow->AddChildToHorizontalBox(BtnHostLobby);
	HostSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));

	BtnFindLobbies = DS2UIStyle::MakeButton(WidgetTree, TEXT("Search Available Lobbies"), DS2UIStyle::ButtonPrimary, 14);
	BtnFindLobbies->OnClicked.AddDynamic(this, &UDS2MultiplayerWidget::OnFindLobbiesClicked);
	AddVBoxItem(PageMatchmaking, BtnFindLobbies, FMargin(0.0f, 6.0f));

	SessionListScroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass());
	UVerticalBoxSlot* ScrollSlot = AddVBoxItem(PageMatchmaking, SessionListScroll, FMargin(0.0f, 6.0f));
	ScrollSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));

	BtnMatchmakingBack = DS2UIStyle::MakeButton(WidgetTree, TEXT("Change Car (Return to Garage)"), DS2UIStyle::ButtonDefault, 13);
	BtnMatchmakingBack->OnClicked.AddDynamic(this, &UDS2MultiplayerWidget::OnMatchmakingBackClicked);
	AddVBoxItem(PageMatchmaking, BtnMatchmakingBack, FMargin(0.0f, 6.0f));

	// ---------------- PAGE 4: IN-RACE PAUSE ----------------
	PageInRacePause = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	AddVBoxItem(RootContentBox, PageInRacePause, FMargin(0.0f, 6.0f));

	BtnResumeDriving = DS2UIStyle::MakeButton(WidgetTree, TEXT("Resume Driving"), DS2UIStyle::ButtonPrimary, 15);
	BtnResumeDriving->OnClicked.AddDynamic(this, &UDS2MultiplayerWidget::OnResumeDrivingClicked);
	AddVBoxItem(PageInRacePause, BtnResumeDriving, FMargin(0.0f, 6.0f));

	BtnLeaveToMenu = DS2UIStyle::MakeButton(WidgetTree, TEXT("Leave Session & Return to Main Menu"), DS2UIStyle::ButtonDanger, 14);
	BtnLeaveToMenu->OnClicked.AddDynamic(this, &UDS2MultiplayerWidget::OnLeaveToMenuClicked);
	AddVBoxItem(PageInRacePause, BtnLeaveToMenu, FMargin(0.0f, 6.0f));

	// ---------------- STATUS BANNER ----------------
	StatusBannerText = DS2UIStyle::MakeText(WidgetTree, TEXT(""), 12, DS2UIStyle::TextAmber);
	AddVBoxItem(RootContentBox, StatusBannerText, FMargin(0.0f, 10.0f, 0.0f, 2.0f));
}

void UDS2MultiplayerWidget::BindOnlineDelegates()
{
	if (bDelegatesBound)
	{
		return;
	}
	if (UDS2OnlineSubsystem* OnlineSub = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2OnlineSubsystem>() : nullptr)
	{
		OnlineSub->OnEOSLoginComplete.AddDynamic(this, &UDS2MultiplayerWidget::HandleEOSLoginComplete);
		OnlineSub->OnEOSLogoutComplete.AddDynamic(this, &UDS2MultiplayerWidget::HandleEOSLogoutComplete);
		OnlineSub->OnHostComplete.AddDynamic(this, &UDS2MultiplayerWidget::HandleHostComplete);
		OnlineSub->OnSessionSearchComplete.AddDynamic(this, &UDS2MultiplayerWidget::HandleSessionSearchComplete);
		OnlineSub->OnJoinComplete.AddDynamic(this, &UDS2MultiplayerWidget::HandleJoinComplete);
		OnlineSub->OnConnectionStatus.AddDynamic(this, &UDS2MultiplayerWidget::HandleConnectionStatus);
		bDelegatesBound = true;
	}
}

void UDS2MultiplayerWidget::UnbindOnlineDelegates()
{
	if (!bDelegatesBound)
	{
		return;
	}
	if (UDS2OnlineSubsystem* OnlineSub = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2OnlineSubsystem>() : nullptr)
	{
		OnlineSub->OnEOSLoginComplete.RemoveDynamic(this, &UDS2MultiplayerWidget::HandleEOSLoginComplete);
		OnlineSub->OnEOSLogoutComplete.RemoveDynamic(this, &UDS2MultiplayerWidget::HandleEOSLogoutComplete);
		OnlineSub->OnHostComplete.RemoveDynamic(this, &UDS2MultiplayerWidget::HandleHostComplete);
		OnlineSub->OnSessionSearchComplete.RemoveDynamic(this, &UDS2MultiplayerWidget::HandleSessionSearchComplete);
		OnlineSub->OnJoinComplete.RemoveDynamic(this, &UDS2MultiplayerWidget::HandleJoinComplete);
		OnlineSub->OnConnectionStatus.RemoveDynamic(this, &UDS2MultiplayerWidget::HandleConnectionStatus);
	}
	bDelegatesBound = false;
}

void UDS2MultiplayerWidget::SetActivePage(EDS2MultiplayerPage NewPage)
{
	CurrentPage = NewPage;

	if (PageMainMenu) PageMainMenu->SetVisibility(NewPage == EDS2MultiplayerPage::MainMenu ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	if (PageGarage) PageGarage->SetVisibility(NewPage == EDS2MultiplayerPage::Garage ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	if (PageMatchmaking) PageMatchmaking->SetVisibility(NewPage == EDS2MultiplayerPage::Matchmaking ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	if (PageInRacePause) PageInRacePause->SetVisibility(NewPage == EDS2MultiplayerPage::InRacePause ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);

	if (NewPage == EDS2MultiplayerPage::Garage)
	{
		PopulateVehicleCards();
		if (PreviewedVehicleId.IsNone())
		{
			const UDS2OnlineSubsystem* OnlineSub = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2OnlineSubsystem>() : nullptr;
			const UDS2CatalogSubsystem* Catalog = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2CatalogSubsystem>() : nullptr;
			FName Initial = (OnlineSub && OnlineSub->HasValidSelectedVehicle())
				? OnlineSub->GetSelectedVehicleId()
				: (Catalog ? Catalog->GetDefaultVehicleId() : FName(TEXT("tyae8")));
			SelectGarageVehicle(Initial);
		}
		else
		{
			SelectGarageVehicle(PreviewedVehicleId);
		}
	}
	else if (NewPage == EDS2MultiplayerPage::Matchmaking)
	{
		RefreshMatchmakingHeader();
		PopulateSessionResults(CachedSessions);
	}
}

void UDS2MultiplayerWidget::SetStatusMessage(const FString& Message, bool bIsError)
{
	if (StatusBannerText)
	{
		StatusBannerText->SetText(FText::FromString(Message));
		StatusBannerText->SetColorAndOpacity(FSlateColor(bIsError ? DS2UIStyle::TextError : DS2UIStyle::TextAmber));
	}
}

void UDS2MultiplayerWidget::RefreshAuthControls()
{
	const UDS2OnlineSubsystem* OnlineSub = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2OnlineSubsystem>() : nullptr;
	const bool bEOSReady = OnlineSub && OnlineSub->IsEOSSubsystemAvailable();
	const bool bLoggedIn = OnlineSub && OnlineSub->IsEOSLoggedIn();

	if (EOSStatusText)
	{
		if (!bEOSReady)
		{
			EOSStatusText->SetText(FText::FromString(TEXT("EOS Status: OnlineSubsystemEOS Unavailable")));
			EOSStatusText->SetColorAndOpacity(FSlateColor(DS2UIStyle::TextError));
		}
		else if (bLoggedIn)
		{
			EOSStatusText->SetText(FText::FromString(FString::Printf(TEXT("EOS Connected: %s"), *OnlineSub->GetPlayerDisplayNickname())));
			EOSStatusText->SetColorAndOpacity(FSlateColor(DS2UIStyle::TextGreen));
		}
		else
		{
			EOSStatusText->SetText(FText::FromString(TEXT("EOS Ready — Sign in to unlock Multiplayer")));
			EOSStatusText->SetColorAndOpacity(FSlateColor(DS2UIStyle::TextAmber));
		}
	}

	if (BtnLoginEOS)
	{
		BtnLoginEOS->SetVisibility(bLoggedIn ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
		BtnLoginEOS->SetIsEnabled(bEOSReady);
	}
	if (BtnPlayMultiplayer)
	{
		BtnPlayMultiplayer->SetIsEnabled(bLoggedIn);
	}
	if (BtnLogoutEOS)
	{
		BtnLogoutEOS->SetVisibility(bLoggedIn ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
}

void UDS2MultiplayerWidget::PopulateVehicleCards()
{
	if (!VehicleListContainer || !WidgetTree)
	{
		return;
	}

	VehicleListContainer->ClearChildren();
	ActionProxies.Reset();

	const UDS2CatalogSubsystem* Catalog = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2CatalogSubsystem>() : nullptr;
	if (!Catalog)
	{
		return;
	}

	// Multiplayer offers only the cars this player owns (saved profile); buying happens in the garage.
	const UDS2PlayerProfileSubsystem* Profile = GetGameInstance()->GetSubsystem<UDS2PlayerProfileSubsystem>();
	TArray<FDS2VehicleDefinition> Vehicles = Catalog->GetGarageVehicles();
	Vehicles.RemoveAll([Profile](const FDS2VehicleDefinition& V) { return !Profile || !Profile->IsVehicleOwned(V.VehicleId); });
	for (int32 Idx = 0; Idx < Vehicles.Num(); ++Idx)
	{
		const FDS2VehicleDefinition& V = Vehicles[Idx];
		const bool bIsSelected = (V.VehicleId == PreviewedVehicleId);
		const FString Label = FString::Printf(TEXT("%s  [%s]"), *V.DisplayName.ToString(), *V.CategoryLabel.ToString());
		UButton* CardBtn = DS2UIStyle::MakeButton(
			WidgetTree,
			Label,
			bIsSelected ? DS2UIStyle::ButtonPrimary : DS2UIStyle::ButtonDefault,
			14);

		UDS2ButtonActionTag* Proxy = NewObject<UDS2ButtonActionTag>(this);
		Proxy->Index = Idx;
		Proxy->TagId = V.VehicleId;
		Proxy->OnTaggedClicked.AddDynamic(this, &UDS2MultiplayerWidget::OnGarageVehicleCardClicked);
		CardBtn->OnClicked.AddDynamic(Proxy, &UDS2ButtonActionTag::HandleClicked);
		ActionProxies.Add(Proxy);

		UVerticalBoxSlot* CardSlot = VehicleListContainer->AddChildToVerticalBox(CardBtn);
		CardSlot->SetPadding(FMargin(0.0f, 3.0f));
	}
}

void UDS2MultiplayerWidget::SelectGarageVehicle(FName VehicleId)
{
	const UDS2CatalogSubsystem* Catalog = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2CatalogSubsystem>() : nullptr;
	if (!Catalog)
	{
		return;
	}

	FDS2VehicleDefinition VehicleDef;
	if (!Catalog->FindVehicleById(VehicleId, VehicleDef))
	{
		return;
	}

	PreviewedVehicleId = VehicleDef.VehicleId;
	PopulateVehicleCards();

	if (VehicleNameText)
	{
		VehicleNameText->SetText(VehicleDef.DisplayName);
	}
	if (VehicleDescText)
	{
		VehicleDescText->SetText(VehicleDef.Description);
	}
	if (VehicleStatsText)
	{
		const FString StatsStr = FString::Printf(
			TEXT("Top Speed: %.0f km/h  |  Accel: %.0f  |  Steering: %.0f  |  Gears: %d\nFeatures: %s%s%s"),
			VehicleDef.MaxSpeedKMH,
			VehicleDef.Acceleration,
			VehicleDef.SteeringPower,
			VehicleDef.Gears,
			VehicleDef.bHasTurbo ? TEXT("Turbo ") : TEXT(""),
			VehicleDef.bHasBackfire ? TEXT("Anti-Lag ") : TEXT(""),
			VehicleDef.bGripMode ? TEXT("Grip-Tuned") : TEXT("Drift-Tuned"));
		VehicleStatsText->SetText(FText::FromString(StatsStr));
	}

	if (ADS2MenuPlayerController* MenuPC = Cast<ADS2MenuPlayerController>(GetOwningPlayer()))
	{
		MenuPC->PreviewVehicleInGarage(VehicleDef.VehicleId);
	}
	else if (ADS2GarageShowroom* Showroom = Cast<ADS2GarageShowroom>(UGameplayStatics::GetActorOfClass(this, ADS2GarageShowroom::StaticClass())))
	{
		Showroom->PreviewVehicleById(VehicleDef.VehicleId);
	}
}

void UDS2MultiplayerWidget::RefreshMatchmakingHeader()
{
	const UDS2OnlineSubsystem* OnlineSub = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2OnlineSubsystem>() : nullptr;
	const UDS2CatalogSubsystem* Catalog = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2CatalogSubsystem>() : nullptr;
	FString CarDisplay = TEXT("None");
	if (OnlineSub && Catalog)
	{
		FDS2VehicleDefinition Def;
		if (Catalog->FindVehicleById(OnlineSub->GetSelectedVehicleId(), Def))
		{
			CarDisplay = Def.DisplayName.ToString();
		}
	}

	if (LockedCarSummaryText)
	{
		LockedCarSummaryText->SetText(FText::FromString(
			FString::Printf(TEXT("Garage Car: %s  (Locked once you enter a lobby)"), *CarDisplay)));
	}
	if (TxtMaxPlayers)
	{
		TxtMaxPlayers->SetText(FText::FromString(FString::Printf(TEXT("Max: %d"), SelectedMaxPlayers)));
	}
}

void UDS2MultiplayerWidget::PopulateSessionResults(const TArray<FDS2SessionInfo>& Results)
{
	if (!SessionListScroll || !WidgetTree)
	{
		return;
	}

	SessionListScroll->ClearChildren();

	if (Results.IsEmpty())
	{
		SessionListScroll->AddChild(DS2UIStyle::MakeText(
			WidgetTree, TEXT("No lobbies found yet. Click 'Search Available Lobbies' or 'Create Lobby'."), 12, DS2UIStyle::TextMuted));
		return;
	}

	for (const FDS2SessionInfo& Info : Results)
	{
		UBorder* RowBorder = DS2UIStyle::MakePanelBorder(WidgetTree, DS2UIStyle::CardBg, FMargin(10.0f, 8.0f));
		UHorizontalBox* RowBox = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		RowBorder->SetContent(RowBox);

		const FString Summary = FString::Printf(
			TEXT("%s's Lobby\nTrack: %s  |  Players: %d/%d  |  %s"),
			*Info.HostName,
			*Info.TrackName,
			Info.CurrentPlayers,
			Info.MaxPlayers,
			*Info.LobbyState);
		UTextBlock* InfoTxt = DS2UIStyle::MakeText(WidgetTree, Summary, 12, DS2UIStyle::TextPrimary);
		UHorizontalBoxSlot* InfoSlot = RowBox->AddChildToHorizontalBox(InfoTxt);
		InfoSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		InfoSlot->SetPadding(FMargin(0.0f, 0.0f, 8.0f, 0.0f));

		const bool bCanJoin = Info.OpenSlots > 0 && !Info.LobbyState.Equals(TEXT("InRace"), ESearchCase::IgnoreCase);
		UButton* JoinBtn = DS2UIStyle::MakeButton(
			WidgetTree,
			bCanJoin ? TEXT("Join") : TEXT("In Race"),
			bCanJoin ? DS2UIStyle::ButtonSuccess : DS2UIStyle::ButtonDefault,
			13);
		JoinBtn->SetIsEnabled(bCanJoin);

		UDS2ButtonActionTag* Proxy = NewObject<UDS2ButtonActionTag>(this);
		Proxy->Index = Info.SearchResultIndex;
		Proxy->OnTaggedClicked.AddDynamic(this, &UDS2MultiplayerWidget::OnJoinSessionRowClicked);
		JoinBtn->OnClicked.AddDynamic(Proxy, &UDS2ButtonActionTag::HandleClicked);
		ActionProxies.Add(Proxy);

		RowBox->AddChildToHorizontalBox(JoinBtn);
		SessionListScroll->AddChild(RowBorder);
	}
}

void UDS2MultiplayerWidget::RestoreInGameDrivingInput()
{
	if (APlayerController* PC = GetOwningPlayer())
	{
		PC->bShowMouseCursor = false;
		FInputModeGameOnly InputMode;
		InputMode.SetConsumeCaptureMouseDown(true);
		PC->SetInputMode(InputMode);
	}
	RemoveFromParent();
}

void UDS2MultiplayerWidget::ReadLegacyNetworkSessionError()
{
	UGameInstance* GI = GetGameInstance();
	if (!GI)
	{
		return;
	}

	if (FBoolProperty* NeedsProp = FindFProperty<FBoolProperty>(GI->GetClass(), TEXT("NeedsConnectionMenu")))
	{
		const bool bNeedsMenu = NeedsProp->GetPropertyValue_InContainer(GI);
		if (bNeedsMenu)
		{
			if (FStrProperty* MsgProp = FindFProperty<FStrProperty>(GI->GetClass(), TEXT("ConnectionMessage")))
			{
				const FString Msg = MsgProp->GetPropertyValue_InContainer(GI);
				if (!Msg.IsEmpty())
				{
					SetStatusMessage(Msg, true);
				}
				MsgProp->SetPropertyValue_InContainer(GI, FString());
			}
			NeedsProp->SetPropertyValue_InContainer(GI, false);
		}
	}
}

void UDS2MultiplayerWidget::OnLoginClicked()
{
	if (UDS2OnlineSubsystem* OnlineSub = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2OnlineSubsystem>() : nullptr)
	{
		SetStatusMessage(TEXT("Opening EOS Account Portal login..."));
		OnlineSub->LoginToEOS();
	}
}

void UDS2MultiplayerWidget::OnLogoutClicked()
{
	if (UDS2OnlineSubsystem* OnlineSub = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2OnlineSubsystem>() : nullptr)
	{
		SetStatusMessage(TEXT("Signing out of EOS..."));
		OnlineSub->LogoutFromEOS();
	}
}

void UDS2MultiplayerWidget::OnPlayMultiplayerClicked()
{
	const UDS2OnlineSubsystem* OnlineSub = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2OnlineSubsystem>() : nullptr;
	if (!OnlineSub || !OnlineSub->IsEOSLoggedIn())
	{
		SetStatusMessage(TEXT("Please login to EOS before entering Multiplayer."), true);
		return;
	}
	SetStatusMessage(TEXT("Select your car in the Multiplayer Garage."));
	SetActivePage(EDS2MultiplayerPage::Garage);
}

void UDS2MultiplayerWidget::OnSoloRaceClicked()
{
	if (UDS2OnlineSubsystem* OnlineSub = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2OnlineSubsystem>() : nullptr)
	{
		SetStatusMessage(TEXT("Loading solo track..."));
		OnlineSub->StartSoloRace();
	}
}

void UDS2MultiplayerWidget::OnGarageVehicleCardClicked(int32 Index, FName VehicleId)
{
	SelectGarageVehicle(VehicleId);
}

void UDS2MultiplayerWidget::OnConfirmVehicleClicked()
{
	UDS2OnlineSubsystem* OnlineSub = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2OnlineSubsystem>() : nullptr;
	if (!OnlineSub || !OnlineSub->SetSelectedVehicleId(PreviewedVehicleId))
	{
		SetStatusMessage(TEXT("Please select a valid vehicle."), true);
		return;
	}

	SetStatusMessage(TEXT("Vehicle selected. Create a lobby or search for one to join."));
	SetActivePage(EDS2MultiplayerPage::Matchmaking);
}

void UDS2MultiplayerWidget::OnGarageBackClicked()
{
	SetActivePage(EDS2MultiplayerPage::MainMenu);
}

void UDS2MultiplayerWidget::OnCycleMaxPlayersClicked()
{
	SelectedMaxPlayers += 2;
	if (SelectedMaxPlayers > 8)
	{
		SelectedMaxPlayers = 2;
	}
	RefreshMatchmakingHeader();
}

void UDS2MultiplayerWidget::OnHostLobbyClicked()
{
	if (UDS2OnlineSubsystem* OnlineSub = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2OnlineSubsystem>() : nullptr)
	{
		SetStatusMessage(TEXT("Creating EOS lobby..."));
		OnlineSub->HostLobbySession(SelectedMaxPlayers);
	}
}

void UDS2MultiplayerWidget::OnFindLobbiesClicked()
{
	if (UDS2OnlineSubsystem* OnlineSub = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2OnlineSubsystem>() : nullptr)
	{
		SetStatusMessage(TEXT("Searching EOS lobbies..."));
		OnlineSub->FindSessions(50);
	}
}

void UDS2MultiplayerWidget::OnJoinSessionRowClicked(int32 SearchResultIndex, FName TagId)
{
	if (UDS2OnlineSubsystem* OnlineSub = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2OnlineSubsystem>() : nullptr)
	{
		SetStatusMessage(TEXT("Joining EOS lobby..."));
		OnlineSub->JoinSessionByIndex(SearchResultIndex);
	}
}

void UDS2MultiplayerWidget::OnMatchmakingBackClicked()
{
	SetActivePage(EDS2MultiplayerPage::Garage);
}

void UDS2MultiplayerWidget::OnResumeDrivingClicked()
{
	RestoreInGameDrivingInput();
}

void UDS2MultiplayerWidget::OnLeaveToMenuClicked()
{
	if (UDS2OnlineSubsystem* OnlineSub = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2OnlineSubsystem>() : nullptr)
	{
		SetStatusMessage(TEXT("Leaving session and returning to Main Menu..."));
		OnlineSub->ReturnToMainMenu();
	}
}

void UDS2MultiplayerWidget::HandleEOSLoginComplete(bool bWasSuccessful, const FString& PlayerID)
{
	RefreshAuthControls();
	if (bWasSuccessful)
	{
		SetStatusMessage(FString::Printf(TEXT("Signed in to EOS (%s)."), *PlayerID));
	}
	else
	{
		SetStatusMessage(FString::Printf(TEXT("EOS Login failed: %s"), *PlayerID), true);
	}
}

void UDS2MultiplayerWidget::HandleEOSLogoutComplete(bool bWasSuccessful, const FString& ErrorMessage)
{
	RefreshAuthControls();
	SetActivePage(EDS2MultiplayerPage::MainMenu);
	SetStatusMessage(bWasSuccessful ? TEXT("Signed out of EOS.") : ErrorMessage, !bWasSuccessful);
}

void UDS2MultiplayerWidget::HandleHostComplete(bool bWasSuccessful, const FString& ErrorMessage)
{
	SetStatusMessage(ErrorMessage, !bWasSuccessful);
}

void UDS2MultiplayerWidget::HandleSessionSearchComplete(bool bWasSuccessful, const TArray<FDS2SessionInfo>& Results, const FString& ErrorMessage)
{
	CachedSessions = Results;
	PopulateSessionResults(CachedSessions);
	if (bWasSuccessful)
	{
		SetStatusMessage(FString::Printf(TEXT("Found %d lobby(s)."), Results.Num()));
	}
	else
	{
		SetStatusMessage(ErrorMessage, true);
	}
}

void UDS2MultiplayerWidget::HandleJoinComplete(bool bWasSuccessful, const FString& ErrorMessage)
{
	SetStatusMessage(ErrorMessage, !bWasSuccessful);
}

void UDS2MultiplayerWidget::HandleConnectionStatus(EDS2ConnectionState State, const FString& Message)
{
	const bool bErr = (State == EDS2ConnectionState::Failed || State == EDS2ConnectionState::Disconnected);
	SetStatusMessage(Message, bErr);
}
