#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "DS2LobbyWidget.generated.h"

class ADS2LobbyGameState;
class UButton;
class UScrollBox;
class UTextBlock;
class UVerticalBox;
class UDS2ButtonActionTag;

/**
 * Multiplayer Lobby HUD showing lobby capacity, player list, locked cars, readiness,
 * host-controlled track selection, and authoritative Start Race / Leave controls.
 */
UCLASS()
class DS2_API UDS2LobbyWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void OnWidgetRebuilt() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	UFUNCTION(BlueprintCallable, Category = "DS2|Lobby")
	void RefreshLobbyUI();

	UFUNCTION(BlueprintCallable, Category = "DS2|Lobby")
	void ShowFeedbackMessage(const FString& Message, bool bIsError = false);

protected:
	UPROPERTY(Transient) TObjectPtr<UTextBlock> CapacityText = nullptr;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> ActiveTrackHeaderText = nullptr;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> LobbyPhaseText = nullptr;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> LocalLockInfoText = nullptr;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> FeedbackText = nullptr;

	UPROPERTY(Transient) TObjectPtr<UScrollBox> PlayerRosterScroll = nullptr;
	UPROPERTY(Transient) TObjectPtr<UVerticalBox> TrackListContainer = nullptr;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> TrackRoleNoticeText = nullptr;

	UPROPERTY(Transient) TObjectPtr<UButton> BtnToggleReady = nullptr;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> TxtToggleReady = nullptr;
	UPROPERTY(Transient) TObjectPtr<UButton> BtnStartRace = nullptr;
	UPROPERTY(Transient) TObjectPtr<UButton> BtnLeaveLobby = nullptr;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UDS2ButtonActionTag>> TrackActionProxies;

	FTimerHandle RefreshTimerHandle;
	bool bUIBuilt = false;
	bool bBoundGameState = false;

	void BuildLobbyLayout();
	void TryBindGameState();

	UFUNCTION() void HandleLobbyStateChanged();
	UFUNCTION() void OnReadyClicked();
	UFUNCTION() void OnStartRaceClicked();
	UFUNCTION() void OnLeaveLobbyClicked();
	UFUNCTION() void OnTrackButtonClicked(int32 Index, FName TrackId);
};
