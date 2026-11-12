#pragma once

#include "CoreMinimal.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Fonts/SlateFontInfo.h"
#include "Input/CursorReply.h"
#include "Input/Events.h"
#include "Input/Reply.h"
#include "SSparkHud.h"
#include "SparkFlow.h"
#include "Widgets/SLeafWidget.h"

struct FSparkSettings;

/**
 * The front end, painted directly like the HUD: thin lines and light, as if projected by the robot.
 * One widget paints and runs whichever of these FSparkFlow::Screen() says is up:
 *   - Title:        the word SPARK on the right half (the robot on its stand owns the left), each letter
 *                   with its own light, a hairline with a spark running along it, two poster lines,
 *                   "PRESS ANY KEY"
 *   - MainMenu:     the same word; under it CONTINUE (names its level), NEW GAME (asks first when there
 *                   is a save), LEVELS, WORKBENCH, SETTINGS, QUIT on a rail; one line about the selected
 *                   item; lumen and augments found; faint lines from the robot to what it is showing
 *   - LevelSelect:  one tall card per level on a dark sheet: number, a small drawing of the place in
 *                   its own color, name, line, best time and score, salvage chips (found ones lit,
 *                   the rest "?"), or a padlock
 *   - Settings:     SOUND / DISPLAY / PLAY / CONTROLS tabs; rows with sliders, choices and switches;
 *                   the selected row again as a large dial on the right with what it does; RESET
 *                   PROGRESS (asks first); the controls as a table of key caps
 *   - Pause:        the frozen fight sinks into the dark; the level's name, PAUSED, four items
 *
 * Mouse (hover, click, drag, wheel, right button = back), keyboard (arrows or WASD, Enter or Space,
 * Esc, Q and E for the tabs) and gamepad (stick or D-pad, A, B, shoulders for the tabs) each work alone.
 * The stick is read as an axis with its own repeat; the stick-direction key events some devices
 * send as well are swallowed, so one push is never two steps.
 * Everything animates from time gathered in Tick, so it keeps moving while the game is paused.
 * With -tour on the command line it walks its own selection through every item of the screen that
 * is up, one step every 1.2 seconds, never pressing anything (for unattended recordings).
 *
 * Layout is in Slate units on a 1920x1080 reference, anchored to the edges and the center of the
 * local size, like the HUD. Tools/Hud/menu_mock.html is a canvas copy of the paint code.
 * The ASparkHUD actor creates the widget and decides when it is visible and focused.
 */
class SSparkMenu : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SSparkMenu) {}
	SLATE_END_ARGS()

	SSparkMenu();
	void Construct(const FArguments& InArgs);

	/** The screens this widget paints and runs. */
	static bool Handles(ESparkScreen Screen);

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;

	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply OnAnalogValueChanged(const FGeometry& MyGeometry, const FAnalogInputEvent& InAnalogInputEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonDoubleClick(const FGeometry& InMyGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FCursorReply OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const override;

private:
	// ---- tunables (Slate units on the 1920x1080 reference; seconds) ----
	static constexpr float Edge = 72.0f;                 // from the screen edge to the sheets' content
	static constexpr float RobotAtX = 0.28f;             // the robot in the hub, as a fraction of the screen
	static constexpr float RobotAtY = 0.55f;
	static constexpr float WordBase = 318.0f;            // baseline of the word SPARK
	static constexpr float ItemPitch = 60.0f;            // main menu and pause items
	static constexpr float HeadBase = 132.0f;            // baseline of a sheet's name
	static constexpr float TabBase = 226.0f;
	static constexpr float RowPitch = 62.0f;             // settings rows
	static constexpr float RowsTop = 318.0f;
	static constexpr float RowsWidth = 880.0f;
	static constexpr float SliderWidth = 300.0f;
	static constexpr float DialRadius = 104.0f;
	static constexpr float CardGap = 26.0f;
	static constexpr float CardTop = 222.0f;
	static constexpr float CardHeight = 660.0f;
	static constexpr float CardMaxWidth = 392.0f;
	static constexpr float LeaveTime = 0.16f;            // a screen takes this long to go
	static constexpr float PingTime = 0.35f;             // the ring that leaves a marker when the selection lands
	static constexpr float TourStep = 1.2f;
	static constexpr float StickEngage = 0.55f;          // how far the stick has to go to count as a push...
	static constexpr float StickRelease = 0.3f;          // ...and how far back before it can count again
	static constexpr float StickDelay = 0.4f;            // held, it repeats after this long...
	static constexpr float StickRepeat = 0.12f;          // ...and then this often
	static constexpr int32 MaxItems = 8;                 // the longest list on any screen
	static constexpr int32 NumTabs = 4;
	static constexpr int32 TabControls = 3;
	static constexpr uint32 AmberRgb = 0xFF8A2A;         // the other color of the light
	static constexpr uint32 RedRgb = 0xFF3B30;           // danger, as in the HUD
	static constexpr uint32 InkRgb = 0x04070C;           // the dark the sheets are made of

	// The menu's own fonts come after the HUD's in the same table, so the shared key caps still work.
	static constexpr SparkHud::EFont Font_Mega = static_cast<SparkHud::EFont>(SparkHud::Font_Num + 0);    // the word SPARK
	static constexpr SparkHud::EFont Font_Item = static_cast<SparkHud::EFont>(SparkHud::Font_Num + 1);    // menu items
	static constexpr SparkHud::EFont Font_Body = static_cast<SparkHud::EFont>(SparkHud::Font_Num + 2);    // sentences
	static constexpr SparkHud::EFont Font_Row = static_cast<SparkHud::EFont>(SparkHud::Font_Num + 3);     // settings rows, tabs
	static constexpr SparkHud::EFont Font_Name = static_cast<SparkHud::EFont>(SparkHud::Font_Num + 4);    // level names
	static constexpr SparkHud::EFont Font_Value = static_cast<SparkHud::EFont>(SparkHud::Font_Num + 5);   // values
	static constexpr int32 NumFonts = SparkHud::Font_Num + 6;

	enum EMainItem : int32 { Main_Continue, Main_NewGame, Main_Levels, Main_Workbench, Main_Settings, Main_Quit, Main_Num };
	enum EAsk : int32 { Ask_None, Ask_NewGame, Ask_Reset };
	enum ERowKind : int32 { Row_Slider, Row_Choice, Row_Toggle, Row_Danger };
	enum ESetting : int32 { Set_Master, Set_Music, Set_Sfx, Set_Shake, Set_Window, Set_Quality, Set_VSync, Set_Contrast, Set_AimLine, Set_Hints, Set_Reset };
	enum EHitKind : int32 { Hit_None, Hit_Item, Hit_Tab, Hit_Slider, Hit_Prev, Hit_Next, Hit_Ask, Hit_Back, Hit_Accept };

	struct FRow
	{
		const TCHAR* Label;
		int32 Kind;                 // ERowKind
		int32 Field;                // ESetting
		const TCHAR* Line;          // what it does, in the game's voice
	};

	/** Something the mouse can touch, noted while painting (local units). */
	struct FHit
	{
		FVector2f Min = FVector2f::ZeroVector;
		FVector2f Max = FVector2f::ZeroVector;
		int32 Kind = Hit_None;
		int32 Index = 0;
		float TrackFrom = 0.0f;     // sliders: where the track starts and ends
		float TrackTo = 0.0f;
	};

	struct FWordmark
	{
		float Left = 0.0f;          // where the word starts
		float LineY = 0.0f;         // the hairline under it
		float Width = 0.0f;
	};

	struct FPrompt
	{
		const TCHAR* Cap;
		const TCHAR* Caption;
		bool bRound;
		int32 HitKind;
	};

	// ---- state ----
	void Step(float DeltaTime, bool bResumed);
	void Arrive(ESparkScreen To, ESparkScreen From);
	void TourAdvance();
	void StepStick(float DeltaTime);
	int32 Selected() const;
	int32 ItemCount() const;
	int32 MainItems(int32 OutItems[Main_Num]) const;
	void Pick(int32& Target, int32 Value, bool bSound);
	void SwitchTab(int32 To);
	void SyncRows();

	// ---- input ----
	void Nav(int32 DX, int32 DY);
	void Accept();
	void GoBack();
	void ActivateMain(int32 Item);
	void ActivatePause(int32 Index);
	void ActivateRow(int32 Index);
	void AdjustRow(int32 Index, int32 Direction);
	void SetSlider(int32 Index, float Value, bool bSound);
	void SettingsChanged(bool bSound);
	void OpenAsk(int32 Which);
	void CloseAsk();
	const FHit* HitAt(const FVector2f& Local) const;
	FVector2f LocalMouse(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) const;
	bool IsLive() const;

	static int32 RowsOf(int32 TabIndex, const FRow*& OutRows);
	static int32 OptionsOf(int32 Field, const TCHAR* const*& OutNames);
	static float* SliderField(FSparkSettings& Settings, int32 Field);
	static int32* ChoiceField(FSparkSettings& Settings, int32 Field);
	static bool* ToggleField(FSparkSettings& Settings, int32 Field);
	static FString Grouped(int32 Number);
	static FString TitleCase(const TCHAR* Upper);
	static FLinearColor BiomeColor(const TCHAR* Biome, int32 LevelIndex);
	static float Toward(float Current, float Target, float MaxStep);

	// ---- painting ----
	float Soft(float Alpha) const;
	FLinearColor Ink(float Alpha, float Fade) const;
	FLinearColor Lit() const;
	void AddHit(const FVector2f& Min, const FVector2f& Max, int32 Kind, int32 Index, float TrackFrom = 0.0f, float TrackTo = 0.0f) const;
	bool IsHover(int32 Kind, int32 Index) const { return HoverKind == Kind && HoverIndex == Index; }
	static void Ln(SparkHud::FPainter& P, float X0, float Y0, float X1, float Y1, float Thickness, const FLinearColor& From, const FLinearColor& To);
	static void Sheet(SparkHud::FPainter& P, float X, float Y, float Width, float Height, const FLinearColor& From, const FLinearColor& To, bool bDown);
	void Wrap(SparkHud::FPainter& P, const FString& Text, SparkHud::EFont Font, float Width, TArray<FString>& OutLines) const;
	int32 Paragraph(SparkHud::FPainter& P, const FString& Text, SparkHud::EFont Font, float X, float Y, float Width, float Pitch, const FLinearColor& Color, float Align = 0.0f) const;

	void PaintMotes(SparkHud::FPainter& P, const FVector2f& Screen, float A) const;
	void PaintFrame(SparkHud::FPainter& P, const FVector2f& Screen, float A) const;
	void PaintBeam(SparkHud::FPainter& P, const FVector2f& Screen, float ToX, float UpperY, float LowerY, float SelectedY, float A) const;
	void PaintWord(SparkHud::FPainter& P, const FString& Word, SparkHud::EFont Font, float X, float Base, float A, float Spread, float GlowRadius, float Ignite) const;
	FWordmark PaintWordmark(SparkHud::FPainter& P, const FVector2f& Screen, float T, float A, bool bArriving) const;
	float PaintLumen(SparkHud::FPainter& P, float X, float Base, float A, float Align) const;
	void PaintHeader(SparkHud::FPainter& P, const FVector2f& Screen, const TCHAR* Kicker, const TCHAR* Name, float T, float A) const;
	void PaintPrompts(SparkHud::FPainter& P, const FPrompt* Prompts, int32 Num, float X, float Y, float A, float Align) const;
	void PaintBackPrompts(SparkHud::FPainter& P, float X, float Y, float A, float Align, const TCHAR* AcceptCaption) const;
	void PaintItem(SparkHud::FPainter& P, const TCHAR* Label, float X, float Base, float Heat, float A, float In, const FString& Extra) const;
	void PaintTitle(SparkHud::FPainter& P, const FVector2f& Screen, float T, float A, float WordA, bool bWordArrives) const;
	void PaintMain(SparkHud::FPainter& P, const FVector2f& Screen, float T, float A, float WordA, bool bWordArrives) const;
	void PaintLevels(SparkHud::FPainter& P, const FVector2f& Screen, float T, float A) const;
	void PaintEmblem(SparkHud::FPainter& P, const TCHAR* Biome, int32 LevelIndex, const FVector2f& C, float K, const FLinearColor& Color, float A, float Clock) const;
	void PaintSettings(SparkHud::FPainter& P, const FVector2f& Screen, float T, float A) const;
	void PaintControls(SparkHud::FPainter& P, const FVector2f& Screen, float T, float A) const;
	void PaintDial(SparkHud::FPainter& P, const FVector2f& Screen, const FRow& Shown, float RowsRight, float T, float A) const;
	void PaintPause(SparkHud::FPainter& P, const FVector2f& Screen, float T, float A) const;
	void PaintAsk(SparkHud::FPainter& P, const FVector2f& Screen) const;

	// Which screen is painted, and how far along it is.
	ESparkScreen ShownScreen = ESparkScreen::None;
	ESparkScreen NextScreen = ESparkScreen::None;      // where the flow wants to be (differs while the shown one leaves)
	ESparkScreen PrevScreen = ESparkScreen::None;      // what was up before the shown one
	float MenuTime = 0.0f;                             // seconds, never stops
	float ScreenTime = 0.0f;                           // seconds since the shown screen arrived
	float Leaving = 0.0f;                              // 0..1 while the shown screen goes
	float Dimmed = 0.0f;                               // the dark sheet over the world, eased across screens
	uint64 LastFrame = 0;                              // the engine frame of the last tick: a gap means the widget was hidden
	FLinearColor Light;                                // the robot's color

	// Selections.
	int32 SelMain = 0;
	int32 SelLevel = 0;
	int32 SelPause = 0;
	int32 CurTab = 0;
	int32 CurRow = 0;                                  // -1: the tab bar itself
	float SelTime = 10.0f;                             // seconds since the selection last moved
	float HeatOf[MaxItems] = {};                       // how lit each item of the current list is, 0..1
	float TabHeat[NumTabs] = {};
	float RowAnim[MaxItems] = {};                      // switches: where the knob is, 0..1
	float EmblemClock[MaxItems] = {};                  // each level card's drawing runs on its own time (faster when selected)
	float PressFlash = 0.0f;                           // 1 when something was pressed, then gone
	float DenyShake = 0.0f;                            // 1 when something refused, then gone

	// The question before anything is scrapped.
	int32 Asking = Ask_None;
	int32 AskSel = 0;                                  // 0 keep, 1 scrap
	float AskTime = 0.0f;                              // seconds since it came up
	float AskHeat[2] = {};

	// Devices.
	bool bPad = false;                                 // the last input came from a gamepad: prompts show its buttons
	int32 DragRow = -1;                                // the slider being dragged
	float StickX = 0.0f;                               // the left stick as last reported (right and up are positive)
	float StickY = 0.0f;
	int32 StickDX = 0;                                 // the direction it is held in, as steps
	int32 StickDY = 0;
	float StickHold = 0.0f;                            // seconds since its last step
	int32 HoverKind = Hit_None;
	int32 HoverIndex = 0;
	FVector2f LastMouse = FVector2f::ZeroVector;
	mutable TArray<FHit> Hits;                         // rebuilt by every paint

	// -tour
	bool bTour = false;
	float TourClock = 0.0f;
	bool bTourAsked = false;                           // the question has had its turn on this item

	// Fonts and per-character cache, as in the HUD.
	FSlateFontInfo Fonts[NumFonts];
	float Tracking[NumFonts];
	mutable TMap<uint32, SparkHud::FGlyph> Glyphs;
	mutable float GlyphScale = 0.0f;
	mutable FSlateRoundedBoxBrush BoxBrush;
};
