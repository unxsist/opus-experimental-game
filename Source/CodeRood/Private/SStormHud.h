#pragma once

#include "CoreMinimal.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Fonts/SlateFontInfo.h"
#include "Widgets/SLeafWidget.h"

class AStormPawn;
namespace StormHud { class FPainter; }

/**
 * The storm HUD, styled as a (fictional) Dutch weather-warning broadcast and painted directly so
 * every element can be animated freely:
 *   - bottom left: the warning card (code, carried mass, progress to the next code)
 *   - top right:   wind speed and the number of things in the air
 *   - tier-up:     a full-width banner that sweeps in, holds and sweeps out, plus a screen-edge flash
 *
 * Layout is in Slate units on a 1920x1080 reference. The game viewport applies the engine's DPI
 * curve (1.0 at 1080p, 1.333 at 1440p, 2.0 at 2160p), so the whole HUD scales with the screen and
 * text is rasterized at the final size.
 */
class SStormHud : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SStormHud) {}
	SLATE_END_ARGS()

	SStormHud();
	void Construct(const FArguments& InArgs);

	void SetStorm(AStormPawn* InStorm);

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;

private:
	void Advance(float DeltaTime);
	void OnTierChanged(int32 NewTier);
	void StartBanner(int32 BannerTier);

	void PaintEdgeFlash(StormHud::FPainter& P, const FVector2f& Screen) const;
	void PaintPanel(StormHud::FPainter& P, const FVector2f& Pos, const FVector2f& Size, float Alpha, const FLinearColor& Glow, float GlowAmount) const;
	void PaintCard(StormHud::FPainter& P, const FVector2f& Screen) const;
	void PaintReadout(StormHud::FPainter& P, const FVector2f& Screen) const;
	void PaintBanner(StormHud::FPainter& P, const FVector2f& Screen) const;

	TWeakObjectPtr<AStormPawn> Storm;

	// Live values, smoothed for display.
	bool bHasStorm = false;
	int32 Tier = 0;
	float MassKg = 0.0f;
	float DisplayMassKg = 0.0f;
	float Progress = 0.0f;
	float DisplayProgress = 0.0f;
	float NextThresholdKg = 0.0f;
	float DisplayWindKmh = 0.0f;
	float DisplayDebris = 0.0f;

	// Animation clocks (seconds).
	float HudTime = 0.0f;
	float StormTime = 0.0f;        // since this storm was first seen; drives the intro
	float SinceTierChange = 100.0f;
	float SinceTierUp = 100.0f;
	FLinearColor PreviousAccent;

	// Banner
	int32 AnnouncedTier = -1;
	bool bBannerActive = false;
	int32 BannerTier = 0;
	float BannerTime = 0.0f;
	int32 PendingBannerTier = -1;
	int32 BannerLine = 0;
	float FlashTime = 100.0f;
	FLinearColor FlashColor;

	// Fonts
	FSlateFontInfo KickerFont;
	FSlateFontInfo PrefixFont;
	FSlateFontInfo WordFont;
	FSlateFontInfo NumberFont;
	FSlateFontInfo UnitFont;
	FSlateFontInfo FooterFont;
	FSlateFontInfo FooterStrongFont;
	FSlateFontInfo TagFont;
	FSlateFontInfo BannerPrefixFont;
	FSlateFontInfo BannerWordFont;
	FSlateFontInfo BannerSubFont;
	FSlateFontInfo CaptionFont;

	/** Reused for every rounded box; draw elements copy what they need, so it can change per draw. */
	mutable FSlateRoundedBoxBrush BoxBrush;
};
