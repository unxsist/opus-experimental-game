#pragma once

#include "CoreMinimal.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Fonts/SlateFontInfo.h"
#include "Widgets/SLeafWidget.h"

class AStormPawn;
struct FStormRunStats;
namespace StormHud { class FPainter; }

/**
 * The storm HUD, styled as a (fictional) Dutch weather-warning broadcast and painted directly so
 * every element can be animated freely:
 *   - bottom left: the warning card (storm name, code, carried mass, progress to the next code, energy)
 *   - top right:   wind speed and the number of things in the air
 *   - tier-up:     a full-width banner that sweeps in, holds and sweeps out, plus a screen-edge flash
 *   - collapse:    the live HUD winds down and a last banner says the storm has raged out
 *   - run over:    the results broadcast, a full end card with what the storm did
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
	void AdvanceEnergy(float NewEnergy, float DeltaTime);
	void OnTierChanged(int32 NewTier);
	void StartBanner(int32 BannerTier);
	void BuildResults(const FStormRunStats& Stats);

	/** How far the live HUD has faded out for the collapse, 0..1. The readout lingers to show the wind dying. */
	float CardOut() const;
	float ReadoutOut() const;

	void PaintEdgeFlash(StormHud::FPainter& P, const FVector2f& Screen) const;
	void PaintPanel(StormHud::FPainter& P, const FVector2f& Pos, const FVector2f& Size, float Alpha, const FLinearColor& Glow, float GlowAmount) const;
	void PaintCard(StormHud::FPainter& P, const FVector2f& Screen) const;
	void PaintEnergy(StormHud::FPainter& P, float X, float Right, float Baseline, float Alpha) const;
	void PaintReadout(StormHud::FPainter& P, const FVector2f& Screen) const;
	void PaintBanner(StormHud::FPainter& P, const FVector2f& Screen) const;
	void PaintResults(StormHud::FPainter& P, const FVector2f& Screen) const;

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
	FString StormLabel;            // "STORM TRUUS"

	// Energy: the storm lives on what it eats.
	float Energy = 1.0f;
	float DisplayEnergy = 1.0f;
	float FeedGlow = 0.0f;         // brightens the gauge's leading edge while the storm eats
	bool bLowEnergy = false;
	float LowBlend = 0.0f;         // 0..1 into the "weakened" look
	float LowPhase = 0.0f;         // heartbeat of the weakened warning, in beats

	// Animation clocks (seconds).
	float HudTime = 0.0f;
	float StormTime = 0.0f;        // since this storm was first seen; drives the intro
	float SinceTierChange = 100.0f;
	float SinceTierUp = 100.0f;
	FLinearColor PreviousAccent;

	// Banner
	int32 AnnouncedTier = -1;
	bool bBannerActive = false;
	int32 BannerTier = 0;          // 0..4 a warning code, or StormHud::EndOfStorm
	float BannerTime = 0.0f;
	int32 PendingBannerTier = -1;
	int32 BannerLine = 0;
	float FlashTime = 100.0f;
	FLinearColor FlashColor;

	// The end of the storm.
	bool bDissipating = false;
	float SinceDissipation = 0.0f;
	bool bEndBannerShown = false;
	int32 PeakTier = 0;
	bool bRunOver = false;
	float SinceRunOver = 0.0f;

	struct FTallyLine
	{
		int64 Count = 0;
		FString Noun;
	};
	struct FResults
	{
		FString Name;              // "STORM TRUUS"
		FString Date;              // "ZONDAG 8 NOVEMBER"
		int32 Tier = 0;
		float Seconds = 0.0f;
		float Km = 0.0f;
		float MassKg = 0.0f;
		double Euros = 0.0;
		TArray<FTallyLine> Tally;  // the most notable things taken, biggest impact first
		FString Closing;           // one deadpan line for the outcome
	};
	FResults Results;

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
	FSlateFontInfo StatNumberFont;
	FSlateFontInfo StatUnitFont;
	FSlateFontInfo CodeTagFont;

	/** Reused for every rounded box; draw elements copy what they need, so it can change per draw. */
	mutable FSlateRoundedBoxBrush BoxBrush;
};
