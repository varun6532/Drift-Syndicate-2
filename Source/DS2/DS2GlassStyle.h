#pragma once

#include "CoreMinimal.h"

class UUserWidget;

/**
 * Glassmorphism look shared by every DS2 menu screen (the same style as WBP_MainMenu):
 *  - every UDS2NavItemWidget becomes a rounded glass button (bGlassStyle),
 *  - Border_LeftShade becomes an inset frosted panel (BackgroundBlur + white tint + thin white edge), Border_LeftEdge is hidden,
 *  - content panels (Border_Panel, Border_Track, Border_Stats, Panel_Current, Panel_Locked) become rounded glass,
 *  - list rows (Border_Bg) become rounded translucent cards; their dark *Bg colours are turned into white glass tints.
 * Safe to call more than once. Screens that already have a BackgroundBlur (hand-built glass) only get the button/row part.
 */
namespace DS2Glass
{
	DS2_API void ApplyToScreen(UUserWidget* Screen);
	DS2_API void ApplyToRow(UUserWidget* Row, float CornerRadius = 12.0f);
}
