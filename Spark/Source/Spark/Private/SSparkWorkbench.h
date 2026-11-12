#pragma once

#include "CoreMinimal.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Fonts/SlateFontInfo.h"
#include "Input/CursorReply.h"
#include "Input/Events.h"
#include "Input/Reply.h"
#include "SparkFlow.h"
#include "SSparkHud.h"
#include "Widgets/SLeafWidget.h"

/**
 * The workbench: where the robot is built. Painted directly, like the HUD, as if the robot's own
 * bulb projects it: a ruled edge left of the panel with two rays back to the bulb.
 *
 *   - header:   two tabs (AUGMENTS, FILAMENT), the lumen count, the watt meter (always there:
 *               cells used of the budget, previewing what the selected part would do)
 *   - AUGMENTS: the parts as sockets, one row per kind; installed ones are lit, parts not found yet
 *               are dashed outlines named "???"; a callout runs from the selected part to the robot
 *   - FILAMENT: three coiled wires (BEAM, EDGE, GLOW) rising from the core, six nodes each; a wire
 *               burns up to what is bought and a bead of current climbs it
 *   - detail:   right column: the selected part or node on a stage, its name, its two lines, and
 *               the one thing Enter does to it (or why it cannot)
 *   - build:    what it all adds up to: health cells, skill charges, watts, air jumps, perks
 *   - footer:   BACK, RESPEC (filament, with a confirm), PLAY NEXT: <level>
 *
 * The hub's robot stands in the left 42% of the screen; nothing but the rays and the callout goes there.
 * Mouse (hover, click, wheel), keyboard (arrows/WASD, Enter/Space, Tab or Q/E, Esc, P, R) and gamepad
 * (stick/D-pad, A, B, shoulders, Y, X) each work alone. With -tour on the command line the selection
 * walks through everything by itself, pressing nothing.
 *
 * Layout is in Slate units on a 1920x1080 reference, anchored to the right edge (see SSparkHud).
 * Tools/Hud/workbench_mock.html is a canvas copy of the paint code.
 */
class SSparkWorkbench : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SSparkWorkbench) {}
	SLATE_END_ARGS()

	SSparkWorkbench();
	void Construct(const FArguments& InArgs);
	static bool Handles(ESparkScreen Screen) { return Screen == ESparkScreen::Workbench; }

	/** A part as line art, centered on C (Size is half its height): the HUD shows it when the part is found. */
	static void DrawPart(SparkHud::FPainter& P, FName Id, const FVector2f& C, float Size, float Thickness, const FLinearColor& Color);

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply OnAnalogValueChanged(const FGeometry& MyGeometry, const FAnalogInputEvent& InAnalogInputEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonDoubleClick(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FCursorReply OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const override;

private:
	/** Something that can be pointed at: where it is, and what it is. Rebuilt by every paint. */
	struct FItem
	{
		int32 Kind = 0;                       // EItem in the .cpp
		int32 Index = 0;
		FVector2f Min = FVector2f::ZeroVector;
		FVector2f Max = FVector2f::ZeroVector;
		FVector2f Anchor = FVector2f::ZeroVector;   // where it counts as being, for moving between items
	};

	/** The widths and edges everything hangs on, from the local size. */
	struct FLayout
	{
		float W = 1920.0f;
		float H = 1080.0f;
		float X0 = 806.0f;                    // left edge of the panel
		float X1 = 1864.0f;                   // right edge
		float XD = 1386.0f;                   // left edge of the detail column
		float DetailW = 478.0f;
	};

	static FLayout MakeLayout(const FVector2f& Screen);
	static FVector2f SocketAt(const FLayout& L, int32 AugmentIndex);

	void Advance(float DeltaTime);
	void Reopen();
	void Select(int32 Kind, int32 Index, bool bSound);
	void SetTab(int32 NewTab, bool bSound);
	void Move(int32 Dx, int32 Dy);
	void Step(int32 Delta);
	void Press(int32 Kind, int32 Index);
	void PressAugment(int32 Index);
	void PressNode(int32 Index);
	void Deny(const FString& Why);
	void GoBack();
	const FItem* FindItem(int32 Kind, int32 Index) const;
	const FItem* ItemAt(const FVector2f& Local) const;
	static FVector2f LocalPoint(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent);
	void AddItem(int32 Kind, int32 Index, const FVector2f& Min, const FVector2f& Max, const FVector2f& Anchor) const;
	/** What pressing the selected part would do to the watts. */
	void WattPreview(int32& OutUsed, int32& OutThen, int32& OutBudget, int32& OutBudgetThen) const;

	void PaintBackdrop(SparkHud::FPainter& P, const FLayout& L, float A) const;
	void PaintHeader(SparkHud::FPainter& P, const FLayout& L, float A) const;
	void PaintWatts(SparkHud::FPainter& P, const FLayout& L, float A) const;
	void PaintAugments(SparkHud::FPainter& P, const FLayout& L, float A) const;
	void PaintAugmentDetail(SparkHud::FPainter& P, const FLayout& L, float A) const;
	void PaintFilament(SparkHud::FPainter& P, const FLayout& L, float A) const;
	void PaintNodeDetail(SparkHud::FPainter& P, const FLayout& L, float A) const;
	void PaintStage(SparkHud::FPainter& P, const FVector2f& C, const FLinearColor& Color, float A, bool bLit) const;
	void PaintAction(SparkHud::FPainter& P, const FLayout& L, const FString& Label, int32 State, float A, int32 Cost, const TCHAR* Advice) const;
	void PaintSummary(SparkHud::FPainter& P, const FLayout& L, float A) const;
	void PaintFooter(SparkHud::FPainter& P, const FLayout& L, float A) const;
	float PaintFootButton(SparkHud::FPainter& P, int32 Kind, float X, float Y, const FString& Label, const TCHAR* KeyLabel, bool bPrimary, bool bAlignRight, float A) const;
	void PaintConfirm(SparkHud::FPainter& P, const FLayout& L, float A) const;

	static constexpr int32 MaxParts = 32;
	static constexpr int32 MaxNodes = 32;

	// What is selected.
	int32 Tab = 0;                        // 0 augments, 1 filament
	int32 SelKind = 0;
	int32 SelIndex = 0;
	int32 PartSel = 0;                    // the augment the detail column shows
	int32 NodeSel = 0;                    // the node it shows
	bool bConfirm = false;                // the respec question is up
	bool bPad = false;                    // the last input came from a gamepad: show its buttons

	// Clocks, in seconds unless noted.
	float Clock = 0.0f;
	float OpenClock = 0.0f;               // since the screen came up
	float TabClock = 10.0f;               // since the tab changed
	float SelClock = 10.0f;               // since the selection changed
	float DenyClock = 10.0f;              // since something was refused
	float ConfirmClock = 10.0f;
	FString DenyText;
	double LastTick = 0.0;                // wall clock of the last tick: a gap means the screen was reopened
	bool bEverTicked = false;

	// Things that flash when they change (1 falling to 0).
	float PartFlash[MaxParts] = {};
	float NodeFlash[MaxNodes] = {};
	float NodeBurn[MaxNodes] = {};        // seconds since a node was bought (its wire burns up to it)
	bool bWasNew[MaxParts] = {};          // was marked NEW when it was first looked at: the mark fades out
	float SinceSeen[MaxParts] = {};
	float ShownLumen = 0.0f;              // counts down to the real number
	float LumenPulse = 0.0f;
	float BuildFlash = 0.0f;              // the build strip, when the build changes
	float RespecFlash = 0.0f;
	int32 SeenRevision = -1;

	// Stick navigation.
	float StickX = 0.0f;
	float StickY = 0.0f;
	float StickWait = 0.0f;               // seconds until the held stick moves again
	bool bStickHeld = false;

	// -tour: the selection walks by itself.
	bool bTour = false;
	float TourClock = 0.0f;
	int32 TourStep = 0;

	mutable TArray<FItem> Items;

	FSlateFontInfo Fonts[SparkHud::Font_Num];
	float Tracking[SparkHud::Font_Num];
	mutable TMap<uint32, SparkHud::FGlyph> Glyphs;
	mutable float GlyphScale = 0.0f;
	mutable FSlateRoundedBoxBrush BoxBrush;
};
