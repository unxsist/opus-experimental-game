#pragma once

#include "CoreMinimal.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/Texture2D.h"
#include "Fonts/SlateFontInfo.h"
#include "Input/CursorReply.h"
#include "Input/Events.h"
#include "Input/Reply.h"
#include "SparkFlow.h"
#include "SSparkHud.h"
#include "Styling/SlateBrush.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SLeafWidget.h"

/**
 * The story before a level, as a motion comic.
 *
 *   - the card:   the level's number, name and tagline, for a breath
 *   - the panels: SparkStory::Intro(level), each a painted picture shown full-bleed (cropped to fill),
 *                 drifting and pushing in slowly over its time. A panel arrives with a hard cut: the
 *                 gutters slam open from the middle and a white frame is gone in a blink
 *   - the caption: set by the game in a narration box in a bottom corner (left, then right, turn
 *                 about; cyan, then amber), its words landing one by one
 *   - the frame:  letterbox bars; in them the level's name, a dash per panel, "02 / 04", the time left
 *                 on the panel as a hairline, and the prompts (SPACE: NEXT, ESC: SKIP; SKIP can be clicked)
 *
 * Any confirm key or click moves on; after the last panel, or on skip, the level starts
 * (FSparkFlow::StartLevelNow). A picture that is missing becomes a dark gradient, so the screen
 * always works. Tools/Hud/workbench_mock.html (?view=intro, ?view=card) is a canvas copy.
 */
class SSparkIntro : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SSparkIntro) {}
	SLATE_END_ARGS()

	SSparkIntro();
	void Construct(const FArguments& InArgs);
	static bool Handles(ESparkScreen Screen) { return Screen == ESparkScreen::Intro; }

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonDoubleClick(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FCursorReply OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const override;

private:
	/** A panel's picture: the texture (kept alive here), the brush that draws it, its size in texels. */
	struct FArt
	{
		TStrongObjectPtr<UTexture2D> Texture;
		FSlateBrush Brush;
		FVector2f Size = FVector2f(16.0f, 9.0f);
	};

	void Restart();
	void BeginPanel(int32 Index);
	void Next();
	void Finish();
	void Advance(float DeltaTime);
	bool OverSkip(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) const;

	void PaintCard(SparkHud::FPainter& P, const FVector2f& Screen) const;
	void PaintBackdrop(SparkHud::FPainter& P, const FVector2f& Screen, const FLinearColor& Tint) const;
	void PaintCaption(SparkHud::FPainter& P, const FVector2f& Screen, float Bar, const FLinearColor& Tint) const;
	void PaintFrame(SparkHud::FPainter& P, const FVector2f& Screen, float Bar, const FLinearColor& Tint) const;

	int32 ShownLevel = 0;                 // the level this intro is for
	int32 Stage = -1;                     // -1 the card, then the panel's index
	float StageClock = 0.0f;              // seconds into the card or the panel
	float Hold = 6.0f;                    // seconds this panel stays before it moves on by itself
	float Clock = 0.0f;
	float DoneClock = 0.0f;               // seconds since the level was asked for
	bool bDone = false;
	bool bPad = false;                    // the last input came from a gamepad
	bool bSkipHot = false;                // the pointer is over SKIP
	double LastTick = 0.0;                // wall clock of the last tick: a gap means the screen was reopened
	bool bEverTicked = false;
	TArray<float> LineTimes;              // when each line of the caption starts (for the sound)
	int32 LinesCued = 0;
	TArray<FArt> Art;                     // one per panel

	mutable FVector2f SkipMin = FVector2f::ZeroVector;   // where SKIP was painted
	mutable FVector2f SkipMax = FVector2f::ZeroVector;

	FSlateFontInfo Fonts[SparkHud::Font_Num];
	float Tracking[SparkHud::Font_Num];
	mutable TMap<uint32, SparkHud::FGlyph> Glyphs;
	mutable float GlyphScale = 0.0f;
	mutable FSlateRoundedBoxBrush BoxBrush;
};
