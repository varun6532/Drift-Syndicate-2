#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Blueprint/UserWidget.h"
#include "DS2LobbyDisplays.generated.h"

class UImage;
class UTextBlock;
class UUserWidget;
class UWidgetComponent;
class UTexture2D;

/** Concrete host for widget trees built in code (UUserWidget itself is abstract and cannot be created). */
UCLASS()
class DS2_API UDS2CodeBuiltWidget : public UUserWidget
{
	GENERATED_BODY()
};

/**
 * World-space text panel for the lobby set dressing (identity wall, bay plaques, entry signage).
 * The widget is built in code at BeginPlay from the editable fields below, so it renders identically
 * on every client without a per-sign Widget Blueprint.
 */
UCLASS()
class DS2_API ADS2LobbySign : public AActor
{
	GENERATED_BODY()

public:
	ADS2LobbySign();

	virtual void BeginPlay() override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Sign")
	FText Kicker;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Sign")
	FText Title;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Sign")
	FText Subtitle;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Sign")
	int32 KickerSize = 28;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Sign")
	int32 TitleSize = 140;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Sign")
	int32 SubtitleSize = 32;

	/** Letter spacing for the title (Slate units: 1/1000 em). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Sign")
	int32 TitleLetterSpacing = 40;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Sign")
	FLinearColor TitleColor = FLinearColor(0.92f, 0.92f, 0.90f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Sign")
	FLinearColor AccentColor = FLinearColor(1.0f, 0.55f, 0.16f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Sign")
	FLinearColor MutedColor = FLinearColor(0.55f, 0.56f, 0.58f, 1.0f);

	/** Panel fill behind the text; alpha 0 = text only (painted-on look). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Sign")
	FLinearColor BackgroundColor = FLinearColor(0.0f, 0.0f, 0.0f, 0.0f);

	/** Amber rule under the title. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Sign")
	bool bShowAccentRule = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Sign")
	bool bCentered = true;

	/** Widget render resolution; world size = DrawSize * actor scale (1 px = 1 cm at scale 1). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Sign")
	FVector2D DrawSize = FVector2D(1600.0, 400.0);

	/** Emissive gain for the unlit panel so it reads at the lobby's fixed exposure. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|Sign", meta = (ClampMin = "0.1"))
	float Brightness = 8.0f;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "DS2|Sign")
	TObjectPtr<UWidgetComponent> Panel;
};

/**
 * In-world "next event" board. Reads the replicated host track choice from ADS2LobbyGameState,
 * resolves it through the DS2 catalog and shows the real track name, preview image, route facts
 * and the host who picked it. Display only: track changes still go through the lobby UI (host only).
 */
UCLASS()
class DS2_API ADS2LobbyTrackBoard : public AActor
{
	GENERATED_BODY()

public:
	ADS2LobbyTrackBoard();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|TrackBoard")
	FVector2D DrawSize = FVector2D(1280.0, 1000.0);

	/** Emissive gain for the unlit screen so it reads at the lobby's fixed exposure. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DS2|TrackBoard", meta = (ClampMin = "0.1"))
	float Brightness = 7.0f;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "DS2|TrackBoard")
	TObjectPtr<UWidgetComponent> Screen;

	UPROPERTY(Transient) TObjectPtr<UTextBlock> TxtTrackName;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> TxtModes;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> TxtRoute;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> TxtFacts;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> TxtHost;
	UPROPERTY(Transient) TObjectPtr<UImage> ImgPreview;

	FTimerHandle PollHandle;
	FName ShownTrackId = NAME_None;
	FString ShownHostName;
	bool bShownOnce = false;

	void BuildWidget();
	void Poll();
};
