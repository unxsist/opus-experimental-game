#pragma once

#include "CoreMinimal.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Fonts/ShapedTextFwd.h"
#include "Fonts/SlateFontInfo.h"
#include "SparkEvents.h"
#include "SparkProfile.h"
#include "SparkTypes.h"
#include "Widgets/SLeafWidget.h"

namespace SparkHud
{
	class FPainter;

	enum EFont : int32
	{
		Font_Title, Font_Sub, Font_Count, Font_CountTotal, Font_Label, Font_Timer, Font_Notice, Font_Key,
		Font_Kicker, Font_Hero, Font_Stat, Font_StatSmall, Font_Rating, Font_Goal, Font_Prompt,
		Font_Tiny, Font_Combo, Font_Moment,
		// The screens (workbench, story): tab titles, a part's name, running text, small print, a story caption.
		Font_Tab, Font_Name, Font_Body, Font_Small, Font_Caption,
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
	// --- Progression ---
	bool bHub = false;                                 // in the hub (menus, workbench): the play HUD stays hidden
	float Shade = 0.0f;                  // 0..1: how much dark the HUD needs behind it (bright places)
	uint32 Abilities = 0xFFFFFFFF;                     // bit mask of ESparkAbility the robot has: hide what it has not got
	int32 Lumen = 0;                                   // the profile's lumen (currency), including what this run has earned
	int32 LumenRun = 0;                                // earned in this run so far
	int32 WattsUsed = 0;
	int32 WattBudget = 0;
	int32 Kills = 0;                                   // enemies destroyed this run (end card)
	int32 BestCombo = 0;                               // the longest combo this run (end card)
	FVector2f PlayerScreen = FVector2f(0.5f, 0.56f);   // the robot on screen, as a fraction of the viewport
};

/**
 * The HUD, painted directly: thin lines and light, as if projected by the robot itself.
 *   - title:        "SPARK" with a hairline and a subtitle, leaving as the player first moves
 *   - top left:     motes collected / total, a hairline gauge; collected motes fly in as sparks; beside
 *                   them the lumen, ticking up with a "+N" as it comes in
 *   - top right:    run time and score; under them the combo, hotter and less steady as it climbs
 *   - top center:   the boss bar (with a damage ghost and phase marks); the arena's wave and enemies left
 *   - bottom:       one instrument: the dash ring (empties, refills with a flash) between the two light
 *                   pips, the grapple as an arc over it and overdrive as an arc under it; health cells
 *                   to its left, energy charges to its right; weapons far left, skills far right
 *   - at the robot: the chain counter, the weapon's name on a switch, the aim line (mouse) or the
 *                   reticle (stick), the lance's charge arc around the aim point
 *   - lower left:   the controls, six rows at a time, each leaving once the player has used it (first run only)
 *   - notices:      "CHECKPOINT" and the like, small, below the top edge
 *   - moments:      "LOCKDOWN", "CLEAR", a weapon found, the boss: big, short, across the screen
 *   - a part found: the biggest moment: the part itself in a ring, its name, its line, how to use it
 *   - the lamps:    a line of speech low on the screen, above the instrument, typed on
 *   - edges:        a flicker of the light's color on death, a hard red pulse on a hit, a slow red
 *                   pulse on the last cell of health, a cool tint during overdrive
 *   - finish:       the end card: time, motes, kills, score, best combo, deaths, three goals, a rating
 *                   and the lumen the run brought in
 *
 * Nothing is painted in the hub (Frame.bHub), and only what the robot has (Frame.Abilities) is shown:
 * no dash ring without the fins, no grapple arc without the tether, only the emitters and halos it carries.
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

	/** The one type scale every SPARK screen draws with: fills Font_Num fonts and their tracking (em / 1000). */
	static void SetupFonts(FSlateFontInfo* OutFonts, float* OutTracking);

	void SetFrame(const FSparkHudFrame& InFrame) { Frame = InFrame; }
	void HandleEvent(ESparkEvent Type, float Value);

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;

private:
	void Advance(float DeltaTime);
	void ShowNotice(const TCHAR* Text);
	void ShowMoment(int32 Kind, const FString& Text, const FString& Sub, int32 Weapon = 0);
	void ShowLamp(int32 Number);
	bool HasAbility(ESparkAbility Ability) const { return (Frame.Abilities & (1u << static_cast<uint32>(Ability))) != 0; }
	float DeathAmount() const;
	float HurtAmount() const;

	void PaintEdges(SparkHud::FPainter& P, const FVector2f& Screen) const;
	void PaintLive(SparkHud::FPainter& P, const FVector2f& Screen) const;
	void PaintScore(SparkHud::FPainter& P, const FVector2f& Screen, float Alpha) const;
	void PaintArena(SparkHud::FPainter& P, const FVector2f& Screen, float Alpha) const;
	void PaintBoss(SparkHud::FPainter& P, const FVector2f& Screen, float Alpha) const;
	void PaintCluster(SparkHud::FPainter& P, const FVector2f& Screen, float Alpha) const;
	void PaintAim(SparkHud::FPainter& P, const FVector2f& Screen, float Alpha) const;
	void PaintHints(SparkHud::FPainter& P, const FVector2f& Screen, float Alpha) const;
	void PaintNotice(SparkHud::FPainter& P, const FVector2f& Screen) const;
	void PaintMoment(SparkHud::FPainter& P, const FVector2f& Screen) const;
	void PaintLumen(SparkHud::FPainter& P, float Alpha) const;
	void PaintAugment(SparkHud::FPainter& P, const FVector2f& Screen) const;
	void PaintLamp(SparkHud::FPainter& P, const FVector2f& Screen) const;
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

	// Controls: a list of rows (see EHint in the .cpp), a few at a time.
	static constexpr int32 NumHints = 16;
	bool bHints = true;
	bool bUsed[NumHints] = {};
	bool bHintDone[NumHints] = {};        // shown and gone
	float UsedTime[NumHints] = {};        // how long the row had been up when its move was used (seconds)
	float HintShown[NumHints] = {};       // seconds each row has been up
	float HintAlpha[NumHints] = {};
	float HintSlot[NumHints] = {};        // the row's place in the list, eased as rows above it leave

	// Health: cells of light.
	static constexpr int32 MaxCells = 8;
	int32 ShownHealth = -1;               // -1 until the first frame
	float CellLost[MaxCells] = { 100.0f, 100.0f, 100.0f, 100.0f, 100.0f, 100.0f, 100.0f, 100.0f };   // seconds since each went dark
	float CellGain[MaxCells] = {};        // flash when one comes back
	float SinceHurt = 100.0f;             // seconds

	// Energy and skills
	static constexpr int32 MaxCharges = 4;
	int32 ShownCharges = -1;
	float EnergyFlash[MaxCharges] = {};
	float SkillFlash[3] = {};
	float OverdriveIn = 0.0f;

	// Weapon, aim and grapple
	int32 ShownWeapon = -1;
	float WeaponFlash = 0.0f;
	float WeaponNameTime = 100.0f;        // seconds since the last switch (the name shows at the robot)
	bool bLanceFull = false;
	float LanceSnap = 0.0f;
	bool bGrappleReady = true;
	float GrappleFlash = 0.0f;
	float AimReticle = 0.0f;
	float AimLine = 0.0f;

	// Combo and score
	int32 ComboShown = 0;
	float ComboShow = 0.0f;               // seconds the counter lingers
	float ComboPulse = 0.0f;
	float ShownScore = 0.0f;              // counts up to the real score
	int32 LastScore = 0;
	float ScorePulse = 0.0f;
	int32 KillsSeen = 0;
	int32 BestComboSeen = 0;

	// Arena
	float ArenaIn = 0.0f;
	float WaveFlash = 0.0f;
	int32 ShownWave = 0;
	int32 ShownWaves = 0;
	int32 ShownEnemies = 0;

	// Boss
	float BossIn = 0.0f;
	float BossHealthShown = 1.0f;
	float BossGhost = 1.0f;               // trails the real health
	float BossGhostHold = 0.0f;           // seconds the ghost waits after a hit
	float BossHit = 0.0f;
	int32 BossPhaseShown = 1;
	bool bBossDown = false;
	float SinceBossDown = 0.0f;           // seconds

	// Moments: one big word across the screen (see EMoment in the .cpp).
	int32 MomentKind = 0;
	FString MomentText;
	FString MomentSub;
	int32 MomentWeapon = 0;
	float MomentTime = 100.0f;            // seconds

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

	// Progression: lumen, a part found, the lamps speaking, the mirror plate.
	float ShownLumen = -1.0f;             // counts up to the real number; -1 until the first frame
	float LumenPulse = 0.0f;
	int32 LumenGain = 0;                  // what the "+N" beside the counter says
	float LumenGainTime = 100.0f;         // seconds since lumen last came in
	int32 FoundAugment = -1;              // index into SparkData::Augments()
	float FoundTime = 100.0f;             // seconds
	FString LampText;
	FString LampSpeaker;
	float LampTime = 100.0f;              // seconds
	float LampLength = 0.0f;              // how long the line stays (by its length)
	TArray<int32> LampQueue;              // lines waiting for the one that is up
	float MirrorTime = 100.0f;            // seconds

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
	bool bTitleCut = false;               // a found part pushed the level title off early
	int32 FinalMotes = 0;
	int32 FinalTotal = 0;
	int32 FinalDeaths = 0;
	int32 FinalKills = 0;
	int32 FinalBestCombo = 0;
	int32 FinalScore = 0;
	int32 FinalLumen = 0;
	float ParSeconds = 90.0f;

	// Fonts and per-character cache (text is laid out glyph by glyph, with our own tracking).
	FSlateFontInfo Fonts[SparkHud::Font_Num];
	float Tracking[SparkHud::Font_Num];   // em / 1000
	mutable TMap<uint32, SparkHud::FGlyph> Glyphs;
	mutable float GlyphScale = 0.0f;

	/** Reused for every rounded box; draw elements copy what they need, so it can change per draw. */
	mutable FSlateRoundedBoxBrush BoxBrush;
};
