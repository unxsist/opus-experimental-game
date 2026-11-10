#pragma once

#include "CoreMinimal.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Fonts/ShapedTextFwd.h"
#include "Fonts/SlateFontInfo.h"
#include "SparkEvents.h"
#include "SparkTypes.h"
#include "Widgets/SLeafWidget.h"

namespace SparkHud
{
	class FPainter;

	enum EFont : int32
	{
		Font_Title, Font_Sub, Font_Count, Font_CountTotal, Font_Label, Font_Timer, Font_Notice, Font_Key,
		Font_Kicker, Font_Hero, Font_Stat, Font_StatSmall, Font_Rating, Font_Goal, Font_Prompt,
		Font_Num
	};

	/** One shaped character, cached per font and render scale. */
	struct FGlyph
	{
		FShapedGlyphSequencePtr Glyphs;
		float Advance = 0.0f;
		float Height = 0.0f;
		float Ascent = 0.0f;
	};
}

/** What the HUD needs to know about the run, pushed every frame by ASparkHUD. */
struct FSparkHudFrame
{
	bool bValid = false;
	ESparkPolarity Polarity = ESparkPolarity::Cyan;
	bool bHasDash = true;
	bool bDead = false;
	bool bFinished = false;
	int32 Motes = 0;
	int32 MoteTotal = 0;
	int32 Deaths = 0;
	float RunTime = 0.0f;
	float Speed = 0.0f;
	int32 LevelWidth = 0;                              // in cells; sets the par time on the end card
	int32 Chain = 0;                                   // kills since last touching the ground
	int32 Cells = 0;
	int32 CellTotal = 0;

	// --- Combat ---
	int32 Health = 5;
	int32 MaxHealth = 5;
	float SinceHurt = 100.0f;                          // seconds since the robot last took a hit
	float Energy = 0.0f;                               // skill charges, 0..MaxEnergy (fractional while filling)
	int32 MaxEnergy = 3;
	int32 Weapon = 0;                                  // 0 pulse, 1 scatter, 2 lance
	int32 WeaponsOwned = 1;                            // bit mask: bit N set = weapon N found
	float LanceCharge = 0.0f;                          // 0..1 while the lance charges
	float GrappleCooldown = 0.0f;                      // 0 = ready, 1 = just used
	float OverdriveLeft = 0.0f;                        // 0..1 of the time-slow remaining (0 = off)
	bool bHasAim = false;                              // the robot is aiming somewhere (mouse or stick)
	FVector2f AimScreen = FVector2f(0.6f, 0.5f);       // where it aims, as a fraction of the viewport
	bool bGamepadAim = false;                          // aiming with the stick: draw the reticle (the mouse has the OS crosshair)
	int32 Combo = 0;                                   // kills in a row without a long pause
	float ComboLeft = 0.0f;                            // 0..1 of the combo's time remaining
	int32 Score = 0;
	bool bArena = false;                               // locked in an arena
	int32 Wave = 0;
	int32 Waves = 0;
	int32 EnemiesLeft = 0;                             // in the current wave
	bool bBoss = false;
	float BossHealth = 0.0f;                           // 0..1
	int32 BossPhase = 1;
	FVector2f PlayerScreen = FVector2f(0.5f, 0.56f);   // the robot on screen, as a fraction of the viewport
};

/**
 * The HUD, painted directly: thin lines and light, as if projected by the robot itself.
 *   - title:        "SPARK" with a hairline and a subtitle, leaving as the player first moves
 *   - top left:     motes collected / total, a hairline gauge; collected motes fly in as sparks
 *   - top right:    run time
 *   - bottom:       the dash ring (empties, refills with a flash) between the two light pips
 *   - above that:   the controls, each fading once the player has used it (first run only)
 *   - notices:      "CHECKPOINT" and the like, small, below the top edge
 *   - death:        a short flicker of the light's color around the screen edge
 *   - finish:       the end card: time, motes, deaths, three goals and a rating
 *
 * Layout is in Slate units on a 1920x1080 reference; the game viewport applies the engine's DPI
 * curve (1.0 at 1080p, 1.333 at 1440p, 2.0 at 2160p). Everything is anchored to the edges or the
 * center of the local size, so other aspect ratios work. Tools/Hud/hud_mock.html is a canvas copy
 * of the paint code for checking the layout without the engine.
 */
class SSparkHud : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SSparkHud) {}
	SLATE_END_ARGS()

	SSparkHud();
	void Construct(const FArguments& InArgs);

	void SetFrame(const FSparkHudFrame& InFrame) { Frame = InFrame; }
	void HandleEvent(ESparkEvent Type, float Value);

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;

private:
	void Advance(float DeltaTime);
	void ShowNotice(const TCHAR* Text);
	float DeathAmount() const;

	void PaintDeath(SparkHud::FPainter& P, const FVector2f& Screen) const;
	void PaintLive(SparkHud::FPainter& P, const FVector2f& Screen) const;
	void PaintHints(SparkHud::FPainter& P, const FVector2f& Screen, float Alpha) const;
	void PaintNotice(SparkHud::FPainter& P, const FVector2f& Screen) const;
	void PaintTitle(SparkHud::FPainter& P, const FVector2f& Screen) const;
	void PaintFinish(SparkHud::FPainter& P, const FVector2f& Screen) const;

	FSparkHudFrame Frame;

	// Clocks and animated values. Everything is 0..1 unless noted.
	float HudTime = 0.0f;                 // seconds
	FLinearColor Light;                   // the robot's color, eased on a switch
	float TitleIn = 0.0f;
	float TitleOut = 0.0f;
	float HudIn = 0.0f;
	bool bMoved = false;
	bool bFirstRun = true;

	// Controls hint: move, jump, dash, light.
	bool bHints = true;
	bool bUsed[4] = { false, false, false, false };
	float UsedTime[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	float HintAlpha[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	float HintTime = 0.0f;                // seconds the hints have been up

	// Dash and light
	bool bHadDash = true;
	float DashFill = 1.0f;
	float DashFlash = 0.0f;
	float DashRipple = 1.0f;
	float SwitchBloom = 0.0f;

	// Motes
	struct FFly
	{
		bool bActive = false;
		FVector2f From = FVector2f::ZeroVector;   // fraction of the screen
		float T = 0.0f;
	};
	FFly Flies[8];
	int32 ShownMotes = 0;
	float MotePulse = 0.0f;
	float ChainPulse = 0.0f;
	float ChainShow = 0.0f;
	int32 ChainShown = 0;
	bool bAllMotesAnnounced = false;

	// Notices
	FString Notice;
	float NoticeTime = 100.0f;            // seconds
	TArray<FString> NoticeQueue;

	// Death and respawn
	float SinceDeath = 100.0f;            // seconds
	FLinearColor DeathColor;
	float RespawnFlash = 0.0f;

	// Finish
	bool bFinished = false;
	float SinceFinish = 0.0f;             // seconds
	float FinalTime = 0.0f;
	int32 FinalMotes = 0;
	int32 FinalTotal = 0;
	int32 FinalDeaths = 0;
	float ParSeconds = 90.0f;

	// Fonts and per-character cache (text is laid out glyph by glyph, with our own tracking).
	FSlateFontInfo Fonts[SparkHud::Font_Num];
	float Tracking[SparkHud::Font_Num];   // em / 1000
	mutable TMap<uint32, SparkHud::FGlyph> Glyphs;
	mutable float GlyphScale = 0.0f;

	/** Reused for every rounded box; draw elements copy what they need, so it can change per draw. */
	mutable FSlateRoundedBoxBrush BoxBrush;
};
