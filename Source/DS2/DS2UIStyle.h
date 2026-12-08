#pragma once

#include "CoreMinimal.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "DS2UIStyle.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnDS2TaggedButtonClicked, int32, Index, FName, TagId);

/**
 * Lightweight UObject callback proxy allowing dynamic UMG buttons to carry an Index + FName tag.
 */
UCLASS()
class DS2_API UDS2ButtonActionTag : public UObject
{
	GENERATED_BODY()

public:
	int32 Index = INDEX_NONE;
	FName TagId = NAME_None;

	UPROPERTY()
	FOnDS2TaggedButtonClicked OnTaggedClicked;

	UFUNCTION()
	void HandleClicked()
	{
		OnTaggedClicked.Broadcast(Index, TagId);
	}
};

namespace DS2UIStyle
{
	inline const FLinearColor PanelBg(0.025f, 0.035f, 0.045f, 0.94f);
	inline const FLinearColor CardBg(0.055f, 0.080f, 0.105f, 0.92f);
	inline const FLinearColor ButtonDefault(0.12f, 0.19f, 0.24f, 1.0f);
	inline const FLinearColor ButtonPrimary(0.14f, 0.36f, 0.52f, 1.0f);
	inline const FLinearColor ButtonSuccess(0.14f, 0.44f, 0.25f, 1.0f);
	inline const FLinearColor ButtonDanger(0.42f, 0.13f, 0.15f, 1.0f);
	inline const FLinearColor TextPrimary(0.95f, 0.97f, 0.99f, 1.0f);
	inline const FLinearColor TextMuted(0.68f, 0.76f, 0.84f, 1.0f);
	inline const FLinearColor TextAccent(0.42f, 0.80f, 0.98f, 1.0f);
	inline const FLinearColor TextAmber(1.0f, 0.73f, 0.44f, 1.0f);
	inline const FLinearColor TextGreen(0.32f, 0.92f, 0.48f, 1.0f);
	inline const FLinearColor TextError(1.0f, 0.38f, 0.38f, 1.0f);

	inline UTextBlock* MakeText(UWidgetTree* Tree, const FString& Text, int32 FontSize, const FLinearColor& Color, bool bAutoWrap = true)
	{
		UTextBlock* TB = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		TB->SetText(FText::FromString(Text));
		TB->SetColorAndOpacity(FSlateColor(Color));
		TB->SetAutoWrapText(bAutoWrap);
		FSlateFontInfo Font = TB->GetFont();
		Font.Size = FontSize;
		TB->SetFont(Font);
		return TB;
	}

	inline UButton* MakeButton(UWidgetTree* Tree, const FString& Label, const FLinearColor& BgColor, int32 FontSize = 14, TObjectPtr<UTextBlock>* OutLabel = nullptr)
	{
		UButton* Btn = Tree->ConstructWidget<UButton>(UButton::StaticClass());
		Btn->SetBackgroundColor(BgColor);

		UTextBlock* TB = MakeText(Tree, Label, FontSize, TextPrimary, false);
		TB->SetJustification(ETextJustify::Center);
		Btn->AddChild(TB);

		if (OutLabel)
		{
			*OutLabel = TB;
		}
		return Btn;
	}

	inline UBorder* MakePanelBorder(UWidgetTree* Tree, const FLinearColor& BgColor, const FMargin& Padding = FMargin(18.0f, 14.0f))
	{
		UBorder* Border = Tree->ConstructWidget<UBorder>(UBorder::StaticClass());
		Border->SetBrushColor(BgColor);
		Border->SetPadding(Padding);
		return Border;
	}
}
