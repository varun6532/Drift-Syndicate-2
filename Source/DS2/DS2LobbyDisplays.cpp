#include "DS2LobbyDisplays.h"

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/WidgetComponent.h"
#include "DS2CatalogSubsystem.h"
#include "DS2LobbyGameState.h"
#include "DS2PlayerState.h"
#include "Engine/Font.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Styling/CoreStyle.h"
#include "TimerManager.h"

namespace DS2LobbyDisplay
{
	// DS2 lobby palette: graphite panels, warm white type, amber accents.
	const FLinearColor Graphite(0.030f, 0.032f, 0.036f, 0.96f);
	const FLinearColor White(0.93f, 0.93f, 0.91f, 1.0f);
	const FLinearColor Muted(0.56f, 0.57f, 0.60f, 1.0f);
	const FLinearColor Amber(1.0f, 0.55f, 0.16f, 1.0f);

	FSlateFontInfo DisplayFont(int32 Size, int32 LetterSpacing)
	{
		// Anton is the DS2 display face (track cards, menus); fall back to the engine face if it is missing.
		static TWeakObjectPtr<UFont> CachedAnton;
		if (!CachedAnton.IsValid())
		{
			CachedAnton = LoadObject<UFont>(nullptr, TEXT("/Game/Fonts/Anton_Font.Anton_Font"));
		}
		FSlateFontInfo Font = CachedAnton.IsValid()
			? FSlateFontInfo(CachedAnton.Get(), Size)
			: FCoreStyle::GetDefaultFontStyle("Bold", Size);
		Font.LetterSpacing = LetterSpacing;
		return Font;
	}

	FSlateFontInfo BodyFont(const FName Weight, int32 Size, int32 LetterSpacing = 0)
	{
		FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle(Weight, Size);
		Font.LetterSpacing = LetterSpacing;
		return Font;
	}

	UTextBlock* Text(UWidgetTree* Tree, const FText& Value, const FSlateFontInfo& Font, const FLinearColor& Color, ETextJustify::Type Justify)
	{
		UTextBlock* TB = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		TB->SetText(Value);
		TB->SetFont(Font);
		TB->SetColorAndOpacity(FSlateColor(Color));
		TB->SetJustification(Justify);
		return TB;
	}

	UWidget* Rule(UWidgetTree* Tree, float Width, float Height, const FLinearColor& Color)
	{
		USizeBox* Box = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		Box->SetWidthOverride(Width);
		Box->SetHeightOverride(Height);
		UBorder* Fill = Tree->ConstructWidget<UBorder>(UBorder::StaticClass());
		Fill->SetBrushColor(Color);
		Box->AddChild(Fill);
		return Box;
	}

	UVerticalBoxSlot* Add(UVerticalBox* Box, UWidget* Child, float TopPad, EHorizontalAlignment HAlign)
	{
		UVerticalBoxSlot* VSlot = Box->AddChildToVerticalBox(Child);
		VSlot->SetPadding(FMargin(0.0f, TopPad, 0.0f, 0.0f));
		VSlot->SetHorizontalAlignment(HAlign);
		return VSlot;
	}

	// A plain native UUserWidget has no designer tree, so give it one to build into.
	UUserWidget* MakeCodeWidget(UWorld* World, const AActor* Owner)
	{
		UUserWidget* Widget = World ? CreateWidget<UUserWidget>(World, UDS2CodeBuiltWidget::StaticClass()) : nullptr;
		if (Widget && !Widget->WidgetTree)
		{
			Widget->WidgetTree = NewObject<UWidgetTree>(Widget, TEXT("WidgetTree"), RF_Transient);
		}
		if (!Widget || !Widget->WidgetTree)
		{
			UE_LOG(LogTemp, Warning, TEXT("DS2Lobby: could not create the display widget for %s"), *GetNameSafe(Owner));
			return nullptr;
		}
		return Widget;
	}

	void SetupPanel(UWidgetComponent* Comp, const FVector2D& Size)
	{
		Comp->SetWidgetSpace(EWidgetSpace::World);
		Comp->SetDrawSize(Size);
		Comp->SetPivot(FVector2D(0.5f, 0.5f));
		Comp->SetBlendMode(EWidgetBlendMode::Transparent);
		Comp->SetTwoSided(false);
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetGenerateOverlapEvents(false);
		Comp->SetCastShadow(false);
		Comp->SetWindowFocusable(false);
	}
}

// ---------------------------------------------------------------------------------------------
// ADS2LobbySign

ADS2LobbySign::ADS2LobbySign()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = false;

	Panel = CreateDefaultSubobject<UWidgetComponent>(TEXT("Panel"));
	SetRootComponent(Panel);
	DS2LobbyDisplay::SetupPanel(Panel, DrawSize);
}

void ADS2LobbySign::BeginPlay()
{
	Super::BeginPlay();

	using namespace DS2LobbyDisplay;
	if (IsRunningDedicatedServer() || !GetWorld())
	{
		return;
	}

	UUserWidget* Widget = MakeCodeWidget(GetWorld(), this);
	if (!Widget)
	{
		return;
	}
	UWidgetTree* Tree = Widget->WidgetTree;
	const ETextJustify::Type Justify = bCentered ? ETextJustify::Center : ETextJustify::Left;
	const EHorizontalAlignment HAlign = bCentered ? HAlign_Center : HAlign_Left;

	UBorder* Root = Tree->ConstructWidget<UBorder>(UBorder::StaticClass());
	Root->SetBrushColor(BackgroundColor);
	Root->SetPadding(FMargin(BackgroundColor.A > 0.0f ? 36.0f : 0.0f));
	Root->SetHorizontalAlignment(HAlign);
	Root->SetVerticalAlignment(VAlign_Center);
	Tree->RootWidget = Root;

	UVerticalBox* Stack = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	Root->SetContent(Stack);

	if (!Kicker.IsEmpty())
	{
		Add(Stack, Text(Tree, Kicker, BodyFont("Bold", KickerSize, 320), AccentColor, Justify), 0.0f, HAlign);
	}
	if (!Title.IsEmpty())
	{
		Add(Stack, Text(Tree, Title, DisplayFont(TitleSize, TitleLetterSpacing), TitleColor, Justify), Kicker.IsEmpty() ? 0.0f : 4.0f, HAlign);
	}
	if (bShowAccentRule)
	{
		Add(Stack, Rule(Tree, FMath::Max(120.0f, TitleSize * 1.6f), FMath::Max(4.0f, TitleSize * 0.045f), AccentColor), TitleSize * 0.12f, HAlign);
	}
	if (!Subtitle.IsEmpty())
	{
		Add(Stack, Text(Tree, Subtitle, BodyFont("Bold", SubtitleSize, 260), MutedColor, Justify), SubtitleSize * 0.6f, HAlign);
	}

	Panel->SetTintColorAndOpacity(FLinearColor(Brightness, Brightness, Brightness, 1.0f));
	Panel->SetDrawSize(DrawSize);
	Panel->SetWidget(Widget);
}

// ---------------------------------------------------------------------------------------------
// ADS2LobbyTrackBoard

ADS2LobbyTrackBoard::ADS2LobbyTrackBoard()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = false;

	Screen = CreateDefaultSubobject<UWidgetComponent>(TEXT("Screen"));
	SetRootComponent(Screen);
	DS2LobbyDisplay::SetupPanel(Screen, DrawSize);
}

void ADS2LobbyTrackBoard::BeginPlay()
{
	Super::BeginPlay();

	if (IsRunningDedicatedServer() || !GetWorld())
	{
		return;
	}
	BuildWidget();
	Poll();
	// GameState and the host PlayerState replicate in after BeginPlay on clients; a light poll keeps the board current.
	GetWorld()->GetTimerManager().SetTimer(PollHandle, this, &ADS2LobbyTrackBoard::Poll, 0.5f, true);
}

void ADS2LobbyTrackBoard::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (GetWorld())
	{
		GetWorld()->GetTimerManager().ClearTimer(PollHandle);
	}
	Super::EndPlay(EndPlayReason);
}

void ADS2LobbyTrackBoard::BuildWidget()
{
	using namespace DS2LobbyDisplay;

	UUserWidget* Widget = MakeCodeWidget(GetWorld(), this);
	if (!Widget)
	{
		return;
	}
	UWidgetTree* Tree = Widget->WidgetTree;

	UBorder* Root = Tree->ConstructWidget<UBorder>(UBorder::StaticClass());
	Root->SetBrushColor(Graphite);
	Root->SetPadding(FMargin(48.0f, 40.0f));
	Tree->RootWidget = Root;

	UVerticalBox* Stack = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	Root->SetContent(Stack);

	// Header: NEXT EVENT .......... HOST SELECTION
	UHorizontalBox* Header = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	Header->AddChildToHorizontalBox(Text(Tree, NSLOCTEXT("DS2Lobby", "BoardKicker", "NEXT EVENT"), BodyFont("Bold", 26, 320), Amber, ETextJustify::Left));
	UHorizontalBoxSlot* Gap = Header->AddChildToHorizontalBox(Tree->ConstructWidget<USpacer>(USpacer::StaticClass()));
	Gap->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	Header->AddChildToHorizontalBox(Text(Tree, NSLOCTEXT("DS2Lobby", "BoardHostPick", "HOST SELECTION"), BodyFont("Bold", 22, 260), Muted, ETextJustify::Right));
	Add(Stack, Header, 0.0f, HAlign_Fill);

	USizeBox* ImageBox = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	ImageBox->SetWidthOverride(1184.0f);
	ImageBox->SetHeightOverride(520.0f);
	ImgPreview = Tree->ConstructWidget<UImage>(UImage::StaticClass());
	ImgPreview->SetColorAndOpacity(FLinearColor(0.08f, 0.085f, 0.09f, 1.0f));
	ImageBox->AddChild(ImgPreview);
	Add(Stack, ImageBox, 22.0f, HAlign_Left);

	TxtTrackName = Text(Tree, NSLOCTEXT("DS2Lobby", "BoardWaiting", "AWAITING TRACK"), DisplayFont(80, 20), White, ETextJustify::Left);
	Add(Stack, TxtTrackName, 22.0f, HAlign_Left);
	Add(Stack, Rule(Tree, 200.0f, 5.0f, Amber), 6.0f, HAlign_Left);

	TxtModes = Text(Tree, FText::GetEmpty(), BodyFont("Bold", 22, 220), Muted, ETextJustify::Left);
	Add(Stack, TxtModes, 18.0f, HAlign_Left);
	TxtRoute = Text(Tree, FText::GetEmpty(), BodyFont("Regular", 22), Muted, ETextJustify::Left);
	TxtRoute->SetAutoWrapText(true);
	Add(Stack, TxtRoute, 8.0f, HAlign_Left);

	UVerticalBoxSlot* Fill = Add(Stack, Tree->ConstructWidget<USpacer>(USpacer::StaticClass()), 0.0f, HAlign_Fill);
	Fill->SetSize(FSlateChildSize(ESlateSizeRule::Fill));

	TxtFacts = Text(Tree, FText::GetEmpty(), BodyFont("Bold", 26, 200), White, ETextJustify::Left);
	Add(Stack, TxtFacts, 0.0f, HAlign_Left);
	TxtHost = Text(Tree, FText::GetEmpty(), BodyFont("Bold", 22, 260), Amber, ETextJustify::Left);
	Add(Stack, TxtHost, 8.0f, HAlign_Left);

	Screen->SetTintColorAndOpacity(FLinearColor(Brightness, Brightness, Brightness, 1.0f));
	Screen->SetDrawSize(DrawSize);
	Screen->SetWidget(Widget);
}

void ADS2LobbyTrackBoard::Poll()
{
	UWorld* World = GetWorld();
	const ADS2LobbyGameState* LobbyGS = World ? World->GetGameState<ADS2LobbyGameState>() : nullptr;
	if (!LobbyGS || !TxtTrackName)
	{
		return;
	}

	FString HostName;
	for (APlayerState* PS : LobbyGS->PlayerArray)
	{
		const ADS2PlayerState* DS2PS = Cast<ADS2PlayerState>(PS);
		if (DS2PS && DS2PS->IsHost())
		{
			HostName = DS2PS->GetEffectiveDisplayName();
			break;
		}
	}

	const FName TrackId = LobbyGS->GetSelectedTrackId();
	if (bShownOnce && TrackId == ShownTrackId && HostName == ShownHostName)
	{
		return;
	}
	bShownOnce = true;
	ShownTrackId = TrackId;
	ShownHostName = HostName;

	TxtHost->SetText(HostName.IsEmpty()
		? NSLOCTEXT("DS2Lobby", "BoardNoHost", "WAITING FOR HOST")
		: FText::Format(NSLOCTEXT("DS2Lobby", "BoardHost", "SELECTED BY HOST  ·  {0}"), FText::FromString(HostName.ToUpper())));

	const UDS2CatalogSubsystem* Catalog = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDS2CatalogSubsystem>() : nullptr;
	FDS2TrackDefinition Track;
	if (TrackId.IsNone() || !Catalog || !Catalog->FindTrackById(TrackId, Track))
	{
		TxtTrackName->SetText(NSLOCTEXT("DS2Lobby", "BoardWaiting", "AWAITING TRACK"));
		TxtModes->SetText(NSLOCTEXT("DS2Lobby", "BoardWaitingSub", "THE HOST PICKS THE NEXT TRACK FROM THE LOBBY MENU"));
		TxtRoute->SetText(FText::GetEmpty());
		TxtFacts->SetText(FText::GetEmpty());
		ImgPreview->SetBrushFromTexture(nullptr);
		ImgPreview->SetColorAndOpacity(FLinearColor(0.08f, 0.085f, 0.09f, 1.0f));
		return;
	}

	TxtTrackName->SetText(FText::FromString(Track.DisplayName.ToString().ToUpper()));
	TxtModes->SetText(Track.GetModesText());
	TxtRoute->SetText(Track.RouteInfo.IsEmpty() ? Track.Description : Track.RouteInfo);
	TxtFacts->SetText(Track.bHasRaceRoute
		? FText::Format(NSLOCTEXT("DS2Lobby", "BoardFactsRace", "{0} LAPS  ·  UP TO {1} DRIVERS"), FText::AsNumber(Track.DefaultLaps), FText::AsNumber(Track.MaxRecommendedPlayers))
		: FText::Format(NSLOCTEXT("DS2Lobby", "BoardFactsFree", "FREE DRIVE  ·  UP TO {0} DRIVERS"), FText::AsNumber(Track.MaxRecommendedPlayers)));

	UTexture2D* Preview = Track.PreviewTexture.LoadSynchronous();
	if (!Preview)
	{
		Preview = Track.LoadingImage.LoadSynchronous();
	}
	if (Preview)
	{
		ImgPreview->SetBrushFromTexture(Preview, false);
		ImgPreview->SetColorAndOpacity(FLinearColor::White);
	}
	else
	{
		ImgPreview->SetBrushFromTexture(nullptr);
		ImgPreview->SetColorAndOpacity(FLinearColor(0.08f, 0.085f, 0.09f, 1.0f));
	}
}
