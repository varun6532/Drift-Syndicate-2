#include "DS2GlassStyle.h"

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/BackgroundBlur.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "DS2ScreenWidgets.h"
#include "Styling/SlateBrush.h"
#include "UObject/UnrealType.h"

namespace DS2Glass
{
	const FLinearColor PanelTint(0.012f, 0.013f, 0.018f, 0.82f);
}

namespace
{
	FSlateBrush MakeGlassBrush(float Radius, float OutlineAlpha, float OutlineWidth)
	{
		FSlateBrush B;
		B.DrawAs = ESlateBrushDrawType::RoundedBox;
		B.TintColor = FSlateColor(FLinearColor::White);
		B.OutlineSettings = FSlateBrushOutlineSettings(FVector4(Radius, Radius, Radius, Radius), FSlateColor(FLinearColor(1.0f, 1.0f, 1.0f, OutlineAlpha)), OutlineWidth);
		B.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		return B;
	}

	/** Frosted blur placed directly behind Target in the same canvas, with the same layout. */
	void AddBlurBehind(UUserWidget* Screen, UBorder* Target)
	{
		UCanvasPanel* Canvas = Cast<UCanvasPanel>(Target->GetParent());
		UCanvasPanelSlot* TargetSlot = Cast<UCanvasPanelSlot>(Target->Slot);
		if (!Canvas || !TargetSlot || !Screen->WidgetTree) return;
		UBackgroundBlur* Blur = Screen->WidgetTree->ConstructWidget<UBackgroundBlur>(UBackgroundBlur::StaticClass());
		Blur->SetBlurStrength(20.0f);
		Blur->SetApplyAlphaToBlur(true);
		Blur->SetCornerRadius(FVector4(24.0, 24.0, 24.0, 24.0));
		Blur->SetVisibility(ESlateVisibility::HitTestInvisible);
		const int32 Index = Canvas->GetChildIndex(Target);
		// Draw order: blur, then the tinted panel, then the content (z 0) - never blur on top of the text.
		const int32 Z = TargetSlot->GetZOrder();
		TargetSlot->SetZOrder(Z - 1);
		if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(Canvas->InsertChildAt(Index, Blur)))
		{
			S->SetLayout(TargetSlot->GetLayout());
			S->SetZOrder(Z - 2);
		}
	}

	void MakeGlassPanel(UUserWidget* Screen, UBorder* Panel, bool bInset)
	{
		if (!Panel) return;
		if (bInset)
		{
			// The full-height dark strip becomes a floating panel with a 40 px margin, like the main menu.
			if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(Panel->Slot))
			{
				FAnchorData L = S->GetLayout();
				if (L.Anchors.Minimum.Y == 0.0f && L.Anchors.Maximum.Y == 1.0f && L.Offsets.Left < 1.0f)
				{
					L.Offsets.Left = 40.0f;
					L.Offsets.Top = 40.0f;
					L.Offsets.Right = FMath::Max(200.0f, L.Offsets.Right - 20.0f); // width
					L.Offsets.Bottom = 40.0f;
					S->SetLayout(L);
				}
			}
		}
		Panel->SetBrush(MakeGlassBrush(24.0f, 0.40f, 1.5f));
		Panel->SetBrushColor(DS2Glass::PanelTint);
		AddBlurBehind(Screen, Panel);
	}

	/** Adds a dark glass panel (with blur) behind a content box that floats over the 3D scene, so its text stands out. */
	void AddBacking(UUserWidget* Screen, UWidget* Content, const FAnchorData* Override, float Margin)
	{
		UCanvasPanel* Canvas = Content ? Cast<UCanvasPanel>(Content->GetParent()) : nullptr;
		UCanvasPanelSlot* CS = Content ? Cast<UCanvasPanelSlot>(Content->Slot) : nullptr;
		if (!Canvas || !CS) return;
		FAnchorData L = Override ? *Override : CS->GetLayout();
		if (!Override)
		{
			const bool bStretchX = L.Anchors.Minimum.X != L.Anchors.Maximum.X;
			const bool bStretchY = L.Anchors.Minimum.Y != L.Anchors.Maximum.Y;
			L.Offsets.Left -= Margin; L.Offsets.Top -= Margin;
			L.Offsets.Right += bStretchX ? -Margin : Margin * 2.0f;
			L.Offsets.Bottom += bStretchY ? -Margin : Margin * 2.0f;
		}
		UBorder* Panel = Screen->WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		Panel->SetVisibility(ESlateVisibility::HitTestInvisible);
		if (UCanvasPanelSlot* PS = Cast<UCanvasPanelSlot>(Canvas->InsertChildAt(Canvas->GetChildIndex(Content), Panel)))
		{
			PS->SetLayout(L);
			PS->SetZOrder(0);
		}
		MakeGlassPanel(Screen, Panel, false); // tint + edge + blur, ordered behind the content
	}

	/** Dark row colours (IdleBg, SelectedBg, LocalBg, RowBg, ...) -> white glass tints; highlighted ones stay brighter. */
	void GlassifyRowColours(UUserWidget* Row)
	{
		for (TFieldIterator<FStructProperty> It(Row->GetClass()); It; ++It)
		{
			FStructProperty* P = *It;
			if (P->Struct != TBaseStructure<FLinearColor>::Get() || !P->GetName().EndsWith(TEXT("Bg"))) continue;
			FLinearColor* C = P->ContainerPtrToValuePtr<FLinearColor>(Row);
			const bool bDark = C->GetLuminance() < 0.2f;
			if (!bDark) continue; // already glass (or intentionally bright)
			const FString N = P->GetName();
			const bool bHighlight = N.Contains(TEXT("Selected")) || N.Contains(TEXT("Active")) || N.Contains(TEXT("Hover")) || N.Contains(TEXT("Local"));
			if (C->A <= 0.01f) continue;
			*C = bHighlight ? FLinearColor(0.16f, 0.17f, 0.20f, 0.85f) : FLinearColor(0.015f, 0.016f, 0.022f, 0.85f);
		}
	}
}

void DS2Glass::ApplyToRow(UUserWidget* Row, float CornerRadius)
{
	if (!Row || !Row->WidgetTree) return;
	GlassifyRowColours(Row);
	if (UBorder* Bg = Cast<UBorder>(Row->WidgetTree->FindWidget(TEXT("Border_Bg"))))
	{
		const FLinearColor Keep = Bg->GetBrushColor();
		Bg->SetBrush(MakeGlassBrush(CornerRadius, 0.28f, 1.0f));
		Bg->SetBrushColor(Keep.GetLuminance() < 0.2f && Keep.A > 0.01f ? FLinearColor(0.015f, 0.016f, 0.022f, 0.85f) : Keep);
	}
}

void DS2Glass::ApplyToScreen(UUserWidget* Screen)
{
	if (!Screen || !Screen->WidgetTree) return;
	bool bHasGlass = false;
	Screen->WidgetTree->ForEachWidget([&bHasGlass](UWidget* W) { if (W && W->IsA<UBackgroundBlur>()) bHasGlass = true; });

	// Buttons: every nav item in the screen.
	Screen->WidgetTree->ForEachWidget([](UWidget* W)
	{
		if (UDS2NavItemWidget* Nav = Cast<UDS2NavItemWidget>(W)) Nav->EnableGlassStyle();
	});
	if (bHasGlass) return; // hand-built glass (WBP_MainMenu) or already converted

	// Full-screen dimmers go to the very back, so they never darken the glass panels drawn above them.
	for (const TCHAR* Name : { TEXT("Border_Dim"), TEXT("Border_Shade") })
	{
		if (UWidget* Dim = Screen->WidgetTree->FindWidget(FName(Name)))
		{
			if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(Dim->Slot)) S->SetZOrder(-10);
		}
	}
	if (UBorder* Shade = Cast<UBorder>(Screen->WidgetTree->FindWidget(TEXT("Border_LeftShade"))))
	{
		if (Shade->GetVisibility() != ESlateVisibility::Collapsed) MakeGlassPanel(Screen, Shade, true);
	}
	if (UWidget* Edge = Screen->WidgetTree->FindWidget(TEXT("Border_LeftEdge"))) Edge->SetVisibility(ESlateVisibility::Collapsed);
	for (const TCHAR* Name : { TEXT("Border_Panel"), TEXT("Border_Track"), TEXT("Border_Stats") })
	{
		MakeGlassPanel(Screen, Cast<UBorder>(Screen->WidgetTree->FindWidget(FName(Name))), false);
	}
	// Text boxes that sit straight on the 3D garage get their own dark glass backing.
	AddBacking(Screen, Screen->WidgetTree->FindWidget(TEXT("VB_Info")), nullptr, 20.0f); // Track Select: track details
	if (UWidget* Car = Screen->WidgetTree->FindWidget(TEXT("VB_Car")))                  // Garage: car name / description
	{
		FAnchorData L;
		L.Anchors = FAnchors(0.0f, 0.0f);
		L.Offsets = FMargin(56.0f, 146.0f, 860.0f, 346.0f); // left, top, width, height
		AddBacking(Screen, Car, &L, 0.0f);
	}
	// Garage header ("MY CARS 01/06") and the credits box sit in front of the wall logos.
	if (Screen->WidgetTree->FindWidget(TEXT("VB_Car")))
	{
		FAnchorData H;
		H.Anchors = FAnchors(0.0f, 0.0f);
		H.Offsets = FMargin(56.0f, 30.0f, 480.0f, 100.0f); // just around "MY CARS  01 / 06"
		AddBacking(Screen, Screen->WidgetTree->FindWidget(TEXT("VB_Head")), &H, 0.0f);
	}
	if (UWidget* Wallet = Screen->WidgetTree->FindWidget(TEXT("Panel_Wallet")))
	{
		UCanvasPanelSlot* WS = Cast<UCanvasPanelSlot>(Wallet->Slot);
		if (WS && !WS->GetAutoSize() && Screen->WidgetTree->FindWidget(TEXT("VB_Car"))) AddBacking(Screen, Wallet, nullptr, 16.0f);
	}
}
