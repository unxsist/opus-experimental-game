#include "SSparkMenu.h"

#include "Fonts/FontCache.h"
#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "SparkPaint.h"
#include "SparkProfile.h"

using namespace SparkHud;

SSparkMenu::SSparkMenu()
	: BoxBrush(FLinearColor::White, 0.0f)
{
}

void SSparkMenu::Construct(const FArguments& InArgs)
{
	const auto Set = [this](EFont Font, const ANSICHAR* Typeface, float Size, float Track)
	{
		Fonts[Font] = FCoreStyle::GetDefaultFontStyle(Typeface, Size);
		Tracking[Font] = Track;
	};
	// The HUD's set, unchanged (the shared key caps and badges index into it)...
	Set(Font_Title,      "Light",   80.0f, 520.0f);
	Set(Font_Sub,        "Regular", 11.0f, 620.0f);
	Set(Font_Count,      "Light",   30.0f, 20.0f);
	Set(Font_CountTotal, "Regular", 13.0f, 40.0f);
	Set(Font_Label,      "Bold",    8.0f,  460.0f);
	Set(Font_Timer,      "Light",   22.0f, 30.0f);
	Set(Font_Notice,     "Medium",  12.0f, 640.0f);
	Set(Font_Key,        "Medium",  10.0f, 80.0f);
	Set(Font_Kicker,     "Bold",    10.0f, 700.0f);
	Set(Font_Hero,       "Light",   92.0f, 10.0f);
	Set(Font_Stat,       "Light",   32.0f, 20.0f);
	Set(Font_StatSmall,  "Regular", 15.0f, 40.0f);
	Set(Font_Rating,     "Light",   24.0f, 560.0f);
	Set(Font_Goal,       "Bold",    8.0f,  380.0f);
	Set(Font_Prompt,     "Bold",    9.0f,  420.0f);
	Set(Font_Tiny,       "Bold",    7.5f,  240.0f);
	Set(Font_Combo,      "Light",   44.0f, 0.0f);
	Set(Font_Moment,     "Light",   50.0f, 380.0f);
	// ...then the menu's own.
	//  font         face       pt      tracking (em/1000)
	Set(Font_Mega,  "Light",   124.0f, 240.0f);
	Set(Font_Item,  "Light",   28.0f,  320.0f);
	Set(Font_Body,  "Regular", 12.5f,  50.0f);
	Set(Font_Row,   "Medium",  12.0f,  300.0f);
	Set(Font_Name,  "Light",   21.0f,  180.0f);
	Set(Font_Value, "Medium",  11.0f,  260.0f);

	Light = LightColor(ESparkPolarity::Cyan);
	bTour = FParse::Param(FCommandLine::Get(), TEXT("tour"));
}

bool SSparkMenu::Handles(ESparkScreen Screen)
{
	return Screen == ESparkScreen::Title || Screen == ESparkScreen::MainMenu || Screen == ESparkScreen::LevelSelect
		|| Screen == ESparkScreen::Settings || Screen == ESparkScreen::Pause;
}

FVector2D SSparkMenu::ComputeDesiredSize(float LayoutScaleMultiplier) const
{
	return FVector2D(1920.0, 1080.0);
}

// ---------------------------------------------------------------------------------------------
// Tables and small helpers

int32 SSparkMenu::RowsOf(int32 TabIndex, const FRow*& OutRows)
{
	static const FRow Sound[] = {
		{ TEXT("MASTER VOLUME"), Row_Slider, Set_Master, TEXT("Everything at once.") },
		{ TEXT("MUSIC"), Row_Slider, Set_Music, TEXT("The machine's heartbeat.") },
		{ TEXT("EFFECTS"), Row_Slider, Set_Sfx, TEXT("Bolts, blades and things exploding.") },
	};
	static const FRow Display[] = {
		{ TEXT("WINDOW MODE"), Row_Choice, Set_Window, TEXT("Fullscreen is fastest. Borderless plays nicest with other windows.") },
		{ TEXT("QUALITY"), Row_Choice, Set_Quality, TEXT("Epic, if the hardware can take it.") },
		{ TEXT("VSYNC"), Row_Toggle, Set_VSync, TEXT("No tearing. A hair more delay between your hand and the robot.") },
		{ TEXT("HIGH CONTRAST"), Row_Toggle, Set_Contrast, TEXT("Stronger, shape-coded cyan and amber, and brighter small print. Built for color-blind play.") },
	};
	static const FRow Play[] = {
		{ TEXT("SCREEN SHAKE"), Row_Slider, Set_Shake, TEXT("How hard the world kicks when you hit it.") },
		{ TEXT("AIM LINE"), Row_Toggle, Set_AimLine, TEXT("A faint line from the robot to the pointer.") },
		{ TEXT("HINTS"), Row_Toggle, Set_Hints, TEXT("The controls list, for the first minutes of a run.") },
		{ TEXT("RESET PROGRESS"), Row_Danger, Set_Reset, TEXT("Scrap every augment, every lumen and every best time. Your settings stay.") },
	};
	switch (TabIndex)
	{
	case 0: OutRows = Sound; return static_cast<int32>(UE_ARRAY_COUNT(Sound));
	case 1: OutRows = Display; return static_cast<int32>(UE_ARRAY_COUNT(Display));
	case 2: OutRows = Play; return static_cast<int32>(UE_ARRAY_COUNT(Play));
	default: OutRows = nullptr; return 0;
	}
}

int32 SSparkMenu::OptionsOf(int32 Field, const TCHAR* const*& OutNames)
{
	static const TCHAR* const Window[] = { TEXT("FULLSCREEN"), TEXT("BORDERLESS"), TEXT("WINDOWED") };
	static const TCHAR* const Quality[] = { TEXT("LOW"), TEXT("MEDIUM"), TEXT("HIGH"), TEXT("EPIC") };
	if (Field == Set_Window)
	{
		OutNames = Window;
		return static_cast<int32>(UE_ARRAY_COUNT(Window));
	}
	OutNames = Quality;
	return static_cast<int32>(UE_ARRAY_COUNT(Quality));
}

float* SSparkMenu::SliderField(FSparkSettings& Settings, int32 Field)
{
	switch (Field)
	{
	case Set_Master: return &Settings.MasterVolume;
	case Set_Music: return &Settings.MusicVolume;
	case Set_Sfx: return &Settings.SfxVolume;
	case Set_Shake: return &Settings.ScreenShake;
	default: return nullptr;
	}
}

int32* SSparkMenu::ChoiceField(FSparkSettings& Settings, int32 Field)
{
	switch (Field)
	{
	case Set_Window: return &Settings.WindowMode;
	case Set_Quality: return &Settings.Quality;
	default: return nullptr;
	}
}

bool* SSparkMenu::ToggleField(FSparkSettings& Settings, int32 Field)
{
	switch (Field)
	{
	case Set_VSync: return &Settings.bVSync;
	case Set_Contrast: return &Settings.bHighContrast;
	case Set_AimLine: return &Settings.bAimLine;
	case Set_Hints: return &Settings.bShowHints;
	default: return nullptr;
	}
}

/** "152 800" */
FString SSparkMenu::Grouped(int32 Number)
{
	const FString Digits = FString::FromInt(FMath::Max(Number, 0));
	FString Out;
	for (int32 i = 0; i < Digits.Len(); ++i)
	{
		if (i > 0 && (Digits.Len() - i) % 3 == 0)
		{
			Out.AppendChar(TEXT(' '));
		}
		Out.AppendChar(Digits[i]);
	}
	return Out;
}

/** "THE DATA CORE" as "The Data Core", for use inside a sentence. */
FString SSparkMenu::TitleCase(const TCHAR* Upper)
{
	FString Out;
	bool bStart = true;
	for (const TCHAR* Ch = Upper; Ch && *Ch; ++Ch)
	{
		Out.AppendChar(bStart ? *Ch : FChar::ToLower(*Ch));
		bStart = *Ch == TEXT(' ');
	}
	return Out;
}

FLinearColor SSparkMenu::BiomeColor(const TCHAR* Biome, int32 LevelIndex)
{
	static const TCHAR* const Names[4] = { TEXT("sump"), TEXT("glasshouse"), TEXT("datacore"), TEXT("cleanroom") };
	static const uint32 Rgb[4] = { 0x5FA8FF, 0x5DF2A6, 0xB07CFF, 0xFF5A48 };
	for (int32 i = 0; i < 4; ++i)
	{
		if (Biome && FCString::Stricmp(Biome, Names[i]) == 0)
		{
			return Srgb(Rgb[i]);
		}
	}
	return Srgb(Rgb[((LevelIndex % 4) + 4) % 4]);
}

float SSparkMenu::Toward(float Current, float Target, float MaxStep)
{
	return Current + FMath::Clamp(Target - Current, -MaxStep, MaxStep);
}

float SSparkMenu::Soft(float Alpha) const
{
	// Secondary text gets brighter with the high-contrast setting.
	return FSparkProfile::Get().Settings.bHighContrast ? FMath::Lerp(Alpha, 1.0f, 0.5f) : Alpha;
}

FLinearColor SSparkMenu::Ink(float Alpha, float Fade) const
{
	return White(Soft(Alpha) * Fade);
}

FLinearColor SSparkMenu::Lit() const
{
	return Mix(Light, FLinearColor::White, 0.45f);
}

// ---------------------------------------------------------------------------------------------
// State

int32 SSparkMenu::MainItems(int32 OutItems[Main_Num]) const
{
	int32 Count = 0;
	if (FSparkProfile::Get().HasProgress())
	{
		OutItems[Count++] = Main_Continue;
	}
	for (int32 Item = Main_NewGame; Item < Main_Num; ++Item)
	{
		OutItems[Count++] = Item;
	}
	return Count;
}

int32 SSparkMenu::ItemCount() const
{
	switch (ShownScreen)
	{
	case ESparkScreen::MainMenu:
	{
		int32 Items[Main_Num];
		return MainItems(Items);
	}
	case ESparkScreen::LevelSelect:
		return FMath::Min(static_cast<int32>(SparkData::Levels().Num()), MaxItems);
	case ESparkScreen::Pause:
		return 4;
	case ESparkScreen::Settings:
	{
		const FRow* Rows = nullptr;
		return RowsOf(CurTab, Rows);
	}
	default:
		return 0;
	}
}

int32 SSparkMenu::Selected() const
{
	switch (ShownScreen)
	{
	case ESparkScreen::MainMenu: return SelMain;
	case ESparkScreen::LevelSelect: return SelLevel;
	case ESparkScreen::Pause: return SelPause;
	case ESparkScreen::Settings: return CurRow;
	default: return -1;
	}
}

bool SSparkMenu::IsLive() const
{
	return Handles(ShownScreen) && ShownScreen == FSparkFlow::Screen() && Leaving <= 0.0f;
}

void SSparkMenu::Pick(int32& Target, int32 Value, bool bSound)
{
	if (Target != Value)
	{
		Target = Value;
		SelTime = 0.0f;
		if (bSound)
		{
			FSparkFlow::Cue(FSparkFlow::ECue::Hover);
		}
	}
}

void SSparkMenu::SyncRows()
{
	const FRow* Rows = nullptr;
	const int32 Count = RowsOf(CurTab, Rows);
	FSparkSettings& Settings = FSparkProfile::Get().Settings;
	for (int32 i = 0; i < MaxItems; ++i)
	{
		const bool* Flag = i < Count ? ToggleField(Settings, Rows[i].Field) : nullptr;
		RowAnim[i] = Flag && *Flag ? 1.0f : 0.0f;
		HeatOf[i] = 0.0f;
	}
}

void SSparkMenu::SwitchTab(int32 To)
{
	const int32 Wrapped = ((To % NumTabs) + NumTabs) % NumTabs;
	if (Wrapped == CurTab)
	{
		return;
	}
	CurTab = Wrapped;
	const FRow* Rows = nullptr;
	const int32 Count = RowsOf(CurTab, Rows);
	CurRow = (CurRow >= 0 && Count > 0) ? 0 : -1;
	SelTime = 0.0f;
	DragRow = -1;
	bTourAsked = false;
	SyncRows();
	FSparkFlow::Cue(FSparkFlow::ECue::Hover);
}

void SSparkMenu::Arrive(ESparkScreen To, ESparkScreen From)
{
	PrevScreen = From;
	ShownScreen = To;
	NextScreen = To;
	ScreenTime = 0.0f;
	Leaving = 0.0f;
	SelTime = 0.0f;
	PressFlash = 0.0f;
	DenyShake = 0.0f;
	Asking = Ask_None;
	DragRow = -1;
	HoverKind = Hit_None;
	TourClock = 0.0f;
	bTourAsked = false;
	for (float& Value : HeatOf)
	{
		Value = 0.0f;
	}

	switch (To)
	{
	case ESparkScreen::MainMenu:
	{
		int32 Items[Main_Num];
		const int32 Count = MainItems(Items);
		// Back from the levels or the settings: stay on that item. Fresh from the title: the first one.
		SelMain = (From == ESparkScreen::Title || From == ESparkScreen::None) ? 0 : FMath::Clamp(SelMain, 0, Count - 1);
		break;
	}
	case ESparkScreen::LevelSelect:
		// The level "continue" would go to.
		SelLevel = FMath::Clamp(FMath::Min(FSparkProfile::Get().LevelsCleared, static_cast<int32>(SparkData::Levels().Num()) - 1), 0, MaxItems - 1);
		break;
	case ESparkScreen::Settings:
		CurTab = 0;
		CurRow = 0;
		SyncRows();
		break;
	case ESparkScreen::Pause:
		if (From != ESparkScreen::Settings)
		{
			SelPause = 0;
		}
		break;
	default:
		break;
	}
}

void SSparkMenu::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SLeafWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	// Engine frame time rather than Slate's wall clock, as in the HUD: fixed-step captures animate at the
	// right speed, and it keeps running while the game is paused.
	const float DeltaTime = FMath::Clamp(static_cast<float>(FApp::GetDeltaTime()), 0.0f, 0.1f);
	// A hidden widget is not ticked: a gap in the frame count means it has just come back.
	const bool bResumed = GFrameCounter > LastFrame + 2;
	LastFrame = GFrameCounter;
	Step(DeltaTime, bResumed);
	Invalidate(EInvalidateWidgetReason::Paint);
}

void SSparkMenu::Step(float DeltaTime, bool bResumed)
{
	MenuTime += DeltaTime;
	ScreenTime += DeltaTime;
	SelTime += DeltaTime;
	AskTime += DeltaTime;
	PressFlash = FMath::Max(0.0f, PressFlash - DeltaTime * 5.0f);
	DenyShake = FMath::Max(0.0f, DenyShake - DeltaTime * 4.0f);

	// Screens: the shown one leaves (short), then the wanted one arrives.
	const ESparkScreen Wanted = FSparkFlow::Screen();
	NextScreen = Wanted;
	if (bResumed)
	{
		// Back from being hidden: whatever is up arrives afresh, even if it is the screen that was up before.
		Dimmed = 0.0f;
		StickX = 0.0f;
		StickY = 0.0f;
		StickDX = 0;
		StickDY = 0;
		Arrive(Wanted, ESparkScreen::None);
	}
	else if (ShownScreen != Wanted)
	{
		if (!Handles(ShownScreen))
		{
			Arrive(Wanted, ShownScreen);
		}
		else
		{
			Leaving += DeltaTime / LeaveTime;
			if (Leaving >= 1.0f)
			{
				Arrive(Wanted, ShownScreen);
			}
		}
	}
	else
	{
		Leaving = FMath::Max(0.0f, Leaving - DeltaTime / LeaveTime);
	}

	// The dark sheet over the world follows the wanted screen, so it does not blink between two dark screens.
	float DimTarget = 0.0f;
	switch (Wanted)
	{
	case ESparkScreen::LevelSelect: DimTarget = 0.88f; break;
	case ESparkScreen::Settings: DimTarget = 0.86f; break;
	case ESparkScreen::Pause: DimTarget = 0.84f; break;
	default: break;
	}
	Dimmed = Toward(Dimmed, DimTarget, DeltaTime * 4.5f);

	// Lit states: quick to light, slower to cool.
	const int32 Current = Leaving > 0.0f ? -2 : Selected();
	for (int32 i = 0; i < MaxItems; ++i)
	{
		HeatOf[i] = Toward(HeatOf[i], i == Current ? 1.0f : 0.0f, DeltaTime / (i == Current ? 0.09f : 0.24f));
		// A selected level's drawing runs at full speed, the others idle.
		EmblemClock[i] += DeltaTime * FMath::Lerp(0.25f, 1.0f, HeatOf[i]);
	}
	for (int32 i = 0; i < NumTabs; ++i)
	{
		TabHeat[i] = Toward(TabHeat[i], i == CurTab ? 1.0f : 0.0f, DeltaTime / 0.14f);
	}
	for (int32 i = 0; i < 2; ++i)
	{
		AskHeat[i] = Toward(AskHeat[i], i == AskSel ? 1.0f : 0.0f, DeltaTime / 0.1f);
	}
	if (ShownScreen == ESparkScreen::Settings)
	{
		const FRow* Rows = nullptr;
		const int32 Count = RowsOf(CurTab, Rows);
		FSparkSettings& Settings = FSparkProfile::Get().Settings;
		for (int32 i = 0; i < Count && i < MaxItems; ++i)
		{
			if (const bool* Flag = ToggleField(Settings, Rows[i].Field))
			{
				RowAnim[i] = Toward(RowAnim[i], *Flag ? 1.0f : 0.0f, DeltaTime / 0.12f);
			}
		}
	}

	StepStick(DeltaTime);

	// -tour: the widget shows itself, one step at a time.
	if (bTour && IsLive())
	{
		TourClock += DeltaTime;
		if (TourClock >= TourStep)
		{
			TourClock -= TourStep;
			TourAdvance();
		}
	}
}

void SSparkMenu::StepStick(float DeltaTime)
{
	// The left stick: a push is one step; held, it repeats. The stronger axis wins.
	const float Threshold = (StickDX != 0 || StickDY != 0) ? StickRelease : StickEngage;
	int32 WantX = 0;
	int32 WantY = 0;
	if (FMath::Abs(StickY) >= FMath::Abs(StickX))
	{
		WantY = StickY > Threshold ? -1 : (StickY < -Threshold ? 1 : 0);   // up on the stick is up the list
	}
	else
	{
		WantX = StickX > Threshold ? 1 : (StickX < -Threshold ? -1 : 0);
	}
	bool bStep = false;
	if (WantX != StickDX || WantY != StickDY)
	{
		StickDX = WantX;
		StickDY = WantY;
		StickHold = 0.0f;
		bStep = WantX != 0 || WantY != 0;
	}
	else if (WantX != 0 || WantY != 0)
	{
		StickHold += DeltaTime;
		if (StickHold >= StickDelay)
		{
			StickHold -= StickRepeat;
			bStep = true;
		}
	}
	if (bStep && IsLive() && ShownScreen != ESparkScreen::Title)
	{
		bPad = true;
		Nav(WantX, WantY);
	}
}

void SSparkMenu::TourAdvance()
{
	// The question is shown too (keep, then scrap, then gone), but never answered.
	if (Asking != Ask_None)
	{
		if (AskSel == 0)
		{
			Pick(AskSel, 1, true);
		}
		else
		{
			CloseAsk();
		}
		return;
	}
	const int32 Count = ItemCount();
	switch (ShownScreen)
	{
	case ESparkScreen::MainMenu:
	{
		int32 Items[Main_Num];
		MainItems(Items);
		const int32 At = FMath::Clamp(SelMain, 0, Count - 1);
		if (Items[At] == Main_NewGame && FSparkProfile::Get().HasProgress() && !bTourAsked)
		{
			bTourAsked = true;
			OpenAsk(Ask_NewGame);
			return;
		}
		bTourAsked = false;
		Pick(SelMain, (At + 1) % Count, true);
		break;
	}
	case ESparkScreen::LevelSelect:
		if (Count > 0)
		{
			Pick(SelLevel, (SelLevel + 1) % Count, true);
		}
		break;
	case ESparkScreen::Pause:
		Pick(SelPause, (SelPause + 1) % Count, true);
		break;
	case ESparkScreen::Settings:
	{
		const FRow* Rows = nullptr;
		RowsOf(CurTab, Rows);
		if (CurRow >= 0 && CurRow < Count && Rows[CurRow].Kind == Row_Danger && !bTourAsked)
		{
			bTourAsked = true;
			OpenAsk(Ask_Reset);
			return;
		}
		if (CurRow + 1 < Count)
		{
			Pick(CurRow, CurRow + 1, true);
		}
		else
		{
			// Through the tabs, each from its first row (the controls page has none).
			CurRow = 0;
			SwitchTab(CurTab + 1);
		}
		break;
	}
	default:
		break;
	}
}

// ---------------------------------------------------------------------------------------------
// Input

void SSparkMenu::OpenAsk(int32 Which)
{
	Asking = Which;
	AskSel = 0;
	AskTime = 0.0f;
	AskHeat[0] = 1.0f;
	AskHeat[1] = 0.0f;
	DragRow = -1;
	FSparkFlow::Cue(FSparkFlow::ECue::Open);
}

void SSparkMenu::CloseAsk()
{
	Asking = Ask_None;
	FSparkFlow::Cue(FSparkFlow::ECue::Back);
}

void SSparkMenu::Nav(int32 DX, int32 DY)
{
	if (Asking != Ask_None)
	{
		if (DX != 0)
		{
			Pick(AskSel, DX > 0 ? 1 : 0, true);
		}
		return;
	}
	const int32 Count = ItemCount();
	switch (ShownScreen)
	{
	case ESparkScreen::MainMenu:
		if (DY != 0 && Count > 0)
		{
			Pick(SelMain, (FMath::Clamp(SelMain, 0, Count - 1) + DY + Count) % Count, true);
		}
		break;
	case ESparkScreen::Pause:
		if (DY != 0)
		{
			Pick(SelPause, (SelPause + DY + Count) % Count, true);
		}
		break;
	case ESparkScreen::LevelSelect:
	{
		// Cards sit side by side; up and down work too, so a wheel or a stick in any direction gets there.
		const int32 Move = DX != 0 ? DX : DY;
		if (Move != 0 && Count > 0)
		{
			Pick(SelLevel, FMath::Clamp(SelLevel + Move, 0, Count - 1), true);
		}
		break;
	}
	case ESparkScreen::Settings:
		if (DY != 0)
		{
			// Row -1 is the tab bar.
			Pick(CurRow, FMath::Clamp(CurRow + DY, -1, Count - 1), true);
		}
		else if (DX != 0)
		{
			if (CurRow < 0)
			{
				SwitchTab(CurTab + DX);
			}
			else
			{
				AdjustRow(CurRow, DX);
			}
		}
		break;
	default:
		break;
	}
}

void SSparkMenu::Accept()
{
	if (Asking != Ask_None)
	{
		if (AskSel != 1)
		{
			CloseAsk();
			return;
		}
		const int32 Which = Asking;
		Asking = Ask_None;
		PressFlash = 1.0f;
		FSparkFlow::Cue(FSparkFlow::ECue::Press);
		if (Which == Ask_NewGame)
		{
			FSparkFlow::NewGame();
		}
		else
		{
			FSparkProfile::Get().ResetProgress();
		}
		return;
	}
	switch (ShownScreen)
	{
	case ESparkScreen::Title:
		FSparkFlow::Cue(FSparkFlow::ECue::Press);
		FSparkFlow::Show(ESparkScreen::MainMenu);
		break;
	case ESparkScreen::MainMenu:
	{
		int32 Items[Main_Num];
		const int32 Count = MainItems(Items);
		ActivateMain(Items[FMath::Clamp(SelMain, 0, Count - 1)]);
		break;
	}
	case ESparkScreen::LevelSelect:
		if (FSparkProfile::Get().IsUnlocked(SelLevel))
		{
			PressFlash = 1.0f;
			FSparkFlow::Cue(FSparkFlow::ECue::Press);
			FSparkFlow::PlayLevel(SelLevel);
		}
		else
		{
			DenyShake = 1.0f;
			FSparkFlow::Cue(FSparkFlow::ECue::Deny);
		}
		break;
	case ESparkScreen::Pause:
		ActivatePause(SelPause);
		break;
	case ESparkScreen::Settings:
		if (CurRow >= 0)
		{
			ActivateRow(CurRow);
		}
		break;
	default:
		break;
	}
}

void SSparkMenu::GoBack()
{
	if (Asking != Ask_None)
	{
		CloseAsk();
		return;
	}
	// The flow plays the sound and, leaving the settings, saves them.
	FSparkFlow::Back();
}

void SSparkMenu::ActivateMain(int32 Item)
{
	PressFlash = 1.0f;
	FSparkFlow::Cue(FSparkFlow::ECue::Press);
	switch (Item)
	{
	case Main_Continue:
		FSparkFlow::Continue();
		break;
	case Main_NewGame:
		if (FSparkProfile::Get().HasProgress())
		{
			OpenAsk(Ask_NewGame);
		}
		else
		{
			FSparkFlow::NewGame();
		}
		break;
	case Main_Levels:
		FSparkFlow::Show(ESparkScreen::LevelSelect);
		break;
	case Main_Workbench:
		FSparkFlow::Show(ESparkScreen::Workbench);
		break;
	case Main_Settings:
		FSparkFlow::Show(ESparkScreen::Settings);
		break;
	case Main_Quit:
		FSparkFlow::QuitGame();
		break;
	default:
		break;
	}
}

void SSparkMenu::ActivatePause(int32 Index)
{
	PressFlash = 1.0f;
	FSparkFlow::Cue(FSparkFlow::ECue::Press);
	switch (Index)
	{
	case 0: FSparkFlow::Resume(); break;
	case 1: FSparkFlow::RestartLevel(); break;
	case 2: FSparkFlow::Show(ESparkScreen::Settings); break;
	case 3: FSparkFlow::ToHub(ESparkScreen::MainMenu); break;
	default: break;
	}
}

void SSparkMenu::SettingsChanged(bool bSound)
{
	FSparkFlow::ApplySettings();
	if (bSound)
	{
		PressFlash = 1.0f;
		FSparkFlow::Cue(FSparkFlow::ECue::Press);
	}
}

void SSparkMenu::ActivateRow(int32 Index)
{
	const FRow* Rows = nullptr;
	const int32 Count = RowsOf(CurTab, Rows);
	if (Index < 0 || Index >= Count)
	{
		return;
	}
	FSparkSettings& Settings = FSparkProfile::Get().Settings;
	const FRow& Hit = Rows[Index];
	if (Hit.Kind == Row_Toggle)
	{
		if (bool* Flag = ToggleField(Settings, Hit.Field))
		{
			*Flag = !*Flag;
			SettingsChanged(true);
		}
	}
	else if (Hit.Kind == Row_Choice)
	{
		// Enter walks through the options and starts over.
		const TCHAR* const* Names = nullptr;
		const int32 Options = OptionsOf(Hit.Field, Names);
		if (int32* Choice = ChoiceField(Settings, Hit.Field))
		{
			*Choice = (FMath::Clamp(*Choice, 0, Options - 1) + 1) % Options;
			SettingsChanged(true);
		}
	}
	else if (Hit.Kind == Row_Danger)
	{
		PressFlash = 1.0f;
		FSparkFlow::Cue(FSparkFlow::ECue::Press);
		OpenAsk(Ask_Reset);
	}
}

void SSparkMenu::AdjustRow(int32 Index, int32 Direction)
{
	const FRow* Rows = nullptr;
	const int32 Count = RowsOf(CurTab, Rows);
	if (Index < 0 || Index >= Count || Direction == 0)
	{
		return;
	}
	FSparkSettings& Settings = FSparkProfile::Get().Settings;
	const FRow& Hit = Rows[Index];
	bool bRefused = false;
	if (Hit.Kind == Row_Slider)
	{
		if (const float* Value = SliderField(Settings, Hit.Field))
		{
			// Steps of five.
			const float Stepped = FMath::RoundToFloat(*Value * 20.0f + static_cast<float>(Direction)) / 20.0f;
			bRefused = Stepped < -0.001f || Stepped > 1.001f;
			SetSlider(Index, Stepped, true);
		}
	}
	else if (Hit.Kind == Row_Choice)
	{
		const TCHAR* const* Names = nullptr;
		const int32 Options = OptionsOf(Hit.Field, Names);
		if (int32* Choice = ChoiceField(Settings, Hit.Field))
		{
			const int32 To = FMath::Clamp(*Choice, 0, Options - 1) + Direction;
			if (To < 0 || To >= Options)
			{
				bRefused = true;
			}
			else
			{
				*Choice = To;
				SettingsChanged(true);
			}
		}
	}
	else if (Hit.Kind == Row_Toggle)
	{
		if (bool* Flag = ToggleField(Settings, Hit.Field))
		{
			if (*Flag != (Direction > 0))
			{
				*Flag = Direction > 0;
				SettingsChanged(true);
			}
		}
	}
	if (bRefused)
	{
		DenyShake = 1.0f;
		FSparkFlow::Cue(FSparkFlow::ECue::Deny);
	}
}

void SSparkMenu::SetSlider(int32 Index, float Value, bool bSound)
{
	const FRow* Rows = nullptr;
	const int32 Count = RowsOf(CurTab, Rows);
	if (Index < 0 || Index >= Count)
	{
		return;
	}
	if (float* Field = SliderField(FSparkProfile::Get().Settings, Rows[Index].Field))
	{
		const float Clamped = FMath::Clamp(Value, 0.0f, 1.0f);
		if (FMath::Abs(Clamped - *Field) > 0.0005f)
		{
			// A drag ticks once per step of five rather than on every pixel.
			const bool bStep = FMath::FloorToInt(Clamped * 20.0f + 0.001f) != FMath::FloorToInt(*Field * 20.0f + 0.001f);
			*Field = Clamped;
			SettingsChanged(bSound || bStep);
		}
	}
}

const SSparkMenu::FHit* SSparkMenu::HitAt(const FVector2f& Local) const
{
	// The last one painted is on top.
	for (int32 i = Hits.Num() - 1; i >= 0; --i)
	{
		const FHit& Hit = Hits[i];
		if (Local.X >= Hit.Min.X && Local.X <= Hit.Max.X && Local.Y >= Hit.Min.Y && Local.Y <= Hit.Max.Y)
		{
			return &Hit;
		}
	}
	return nullptr;
}

FVector2f SSparkMenu::LocalMouse(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) const
{
	const FVector2f Local = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition());
	return Local;
}

FReply SSparkMenu::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (!Handles(FSparkFlow::Screen()))
	{
		return FReply::Unhandled();
	}
	const FKey Pressed = InKeyEvent.GetKey();
	// Alt+Enter, Alt+F4 and the like belong to the window.
	if (Pressed.IsModifierKey() || InKeyEvent.IsAltDown())
	{
		return FReply::Unhandled();
	}
	bPad = Pressed.IsGamepadKey();
	const bool bRepeat = InKeyEvent.IsRepeat();
	if (!IsLive())
	{
		return FReply::Handled();   // between two screens
	}
	if (ShownScreen == ESparkScreen::Title)
	{
		if (!bRepeat)
		{
			Accept();
		}
		return FReply::Handled();
	}

	if (Pressed == EKeys::Gamepad_LeftStick_Up || Pressed == EKeys::Gamepad_LeftStick_Down || Pressed == EKeys::Gamepad_LeftStick_Left || Pressed == EKeys::Gamepad_LeftStick_Right)
	{
		// The stick is read as an axis (OnAnalogValueChanged): these would make every push count twice.
	}
	else if (Pressed == EKeys::Up || Pressed == EKeys::W || Pressed == EKeys::Gamepad_DPad_Up)
	{
		Nav(0, -1);
	}
	else if (Pressed == EKeys::Down || Pressed == EKeys::S || Pressed == EKeys::Gamepad_DPad_Down)
	{
		Nav(0, 1);
	}
	else if (Pressed == EKeys::Left || Pressed == EKeys::A || Pressed == EKeys::Gamepad_DPad_Left)
	{
		Nav(-1, 0);
	}
	else if (Pressed == EKeys::Right || Pressed == EKeys::D || Pressed == EKeys::Gamepad_DPad_Right)
	{
		Nav(1, 0);
	}
	else if (Pressed == EKeys::Enter || Pressed == EKeys::SpaceBar || Pressed == EKeys::Gamepad_FaceButton_Bottom)
	{
		if (!bRepeat)
		{
			Accept();
		}
	}
	else if (Pressed == EKeys::Escape || Pressed == EKeys::BackSpace || Pressed == EKeys::Gamepad_FaceButton_Right
		|| (Pressed == EKeys::Gamepad_Special_Right && ShownScreen == ESparkScreen::Pause))
	{
		if (!bRepeat)
		{
			GoBack();
		}
	}
	else if (ShownScreen == ESparkScreen::Settings && Asking == Ask_None
		&& (Pressed == EKeys::Q || Pressed == EKeys::PageUp || Pressed == EKeys::Gamepad_LeftShoulder))
	{
		SwitchTab(CurTab - 1);
	}
	else if (ShownScreen == ESparkScreen::Settings && Asking == Ask_None
		&& (Pressed == EKeys::E || Pressed == EKeys::PageDown || Pressed == EKeys::Tab || Pressed == EKeys::Gamepad_RightShoulder))
	{
		SwitchTab(CurTab + 1);
	}
	else
	{
		return FReply::Unhandled();
	}
	return FReply::Handled();
}

FReply SSparkMenu::OnAnalogValueChanged(const FGeometry& MyGeometry, const FAnalogInputEvent& InAnalogInputEvent)
{
	if (!Handles(FSparkFlow::Screen()))
	{
		return FReply::Unhandled();
	}
	// Only remembered here; StepStick turns it into steps, with its own repeat.
	const FKey Axis = InAnalogInputEvent.GetKey();
	if (Axis == EKeys::Gamepad_LeftX)
	{
		StickX = InAnalogInputEvent.GetAnalogValue();
	}
	else if (Axis == EKeys::Gamepad_LeftY)
	{
		StickY = InAnalogInputEvent.GetAnalogValue();
	}
	else
	{
		return FReply::Unhandled();
	}
	return FReply::Handled();
}

FReply SSparkMenu::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (!Handles(FSparkFlow::Screen()))
	{
		return FReply::Unhandled();
	}
	const FVector2f Local = LocalMouse(MyGeometry, MouseEvent);
	if (FMath::Abs(Local.X - LastMouse.X) + FMath::Abs(Local.Y - LastMouse.Y) < 0.01f)
	{
		return FReply::Handled();   // the pointer did not move (a synthetic move): leave the selection alone
	}
	LastMouse = Local;
	bPad = false;
	if (!IsLive())
	{
		return FReply::Handled();
	}
	if (DragRow >= 0)
	{
		// Dragging a slider: the value follows the pointer along the track.
		for (const FHit& Hit : Hits)
		{
			if (Hit.Kind == Hit_Slider && Hit.Index == DragRow && Hit.TrackTo > Hit.TrackFrom)
			{
				SetSlider(DragRow, FMath::RoundToFloat((Local.X - Hit.TrackFrom) / (Hit.TrackTo - Hit.TrackFrom) * 100.0f) / 100.0f, false);
				break;
			}
		}
		return FReply::Handled();
	}

	const FHit* Hit = HitAt(Local);
	HoverKind = Hit ? Hit->Kind : Hit_None;
	HoverIndex = Hit ? Hit->Index : 0;
	if (Hit)
	{
		if (Hit->Kind == Hit_Ask)
		{
			Pick(AskSel, Hit->Index, true);
		}
		else if (Hit->Kind == Hit_Item || Hit->Kind == Hit_Slider || Hit->Kind == Hit_Prev || Hit->Kind == Hit_Next)
		{
			switch (ShownScreen)
			{
			case ESparkScreen::MainMenu: Pick(SelMain, Hit->Index, true); break;
			case ESparkScreen::LevelSelect: Pick(SelLevel, Hit->Index, true); break;
			case ESparkScreen::Pause: Pick(SelPause, Hit->Index, true); break;
			case ESparkScreen::Settings: Pick(CurRow, Hit->Index, true); break;
			default: break;
			}
		}
	}
	return FReply::Handled();
}

FReply SSparkMenu::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (!Handles(FSparkFlow::Screen()))
	{
		return FReply::Unhandled();
	}
	bPad = false;
	if (!IsLive())
	{
		return FReply::Handled();
	}
	const FKey Button = MouseEvent.GetEffectingButton();
	if (ShownScreen == ESparkScreen::Title)
	{
		Accept();   // any click
		return FReply::Handled();
	}
	if (Button == EKeys::RightMouseButton)
	{
		GoBack();
		return FReply::Handled();
	}
	if (Button != EKeys::LeftMouseButton)
	{
		return FReply::Handled();
	}

	const FVector2f Local = LocalMouse(MyGeometry, MouseEvent);
	const FHit* Found = HitAt(Local);
	if (!Found)
	{
		return FReply::Handled();
	}
	// Copy: what follows may repaint the list.
	const FHit Hit = *Found;
	switch (Hit.Kind)
	{
	case Hit_Ask:
		Pick(AskSel, Hit.Index, false);
		Accept();
		break;
	case Hit_Back:
		GoBack();
		break;
	case Hit_Accept:
		Accept();
		break;
	case Hit_Tab:
		SwitchTab(Hit.Index);
		break;
	case Hit_Slider:
		Pick(CurRow, Hit.Index, false);
		DragRow = Hit.Index;
		if (Hit.TrackTo > Hit.TrackFrom)
		{
			SetSlider(Hit.Index, FMath::RoundToFloat((Local.X - Hit.TrackFrom) / (Hit.TrackTo - Hit.TrackFrom) * 100.0f) / 100.0f, true);
		}
		return FReply::Handled().CaptureMouse(SharedThis(this));
	case Hit_Prev:
	case Hit_Next:
		Pick(CurRow, Hit.Index, false);
		AdjustRow(Hit.Index, Hit.Kind == Hit_Prev ? -1 : 1);
		break;
	case Hit_Item:
		switch (ShownScreen)
		{
		case ESparkScreen::MainMenu: Pick(SelMain, Hit.Index, false); Accept(); break;
		case ESparkScreen::LevelSelect: Pick(SelLevel, Hit.Index, false); Accept(); break;
		case ESparkScreen::Pause: Pick(SelPause, Hit.Index, false); Accept(); break;
		case ESparkScreen::Settings: Pick(CurRow, Hit.Index, false); ActivateRow(Hit.Index); break;
		default: break;
		}
		break;
	default:
		break;
	}
	return FReply::Handled();
}

FReply SSparkMenu::OnMouseButtonDoubleClick(const FGeometry& InMyGeometry, const FPointerEvent& InMouseEvent)
{
	// The second click of a quick pair is still a click.
	return OnMouseButtonDown(InMyGeometry, InMouseEvent);
}

FReply SSparkMenu::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (DragRow >= 0)
	{
		DragRow = -1;
		return FReply::Handled().ReleaseMouseCapture();
	}
	return Handles(FSparkFlow::Screen()) ? FReply::Handled() : FReply::Unhandled();
}

FReply SSparkMenu::OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (!Handles(FSparkFlow::Screen()))
	{
		return FReply::Unhandled();
	}
	const float Delta = MouseEvent.GetWheelDelta();
	if (!IsLive() || FMath::Abs(Delta) < 0.01f || ShownScreen == ESparkScreen::Title)
	{
		return FReply::Handled();
	}
	const int32 Direction = Delta > 0.0f ? 1 : -1;   // up or away is +1
	if (ShownScreen == ESparkScreen::Settings && Asking == Ask_None && CurRow >= 0)
	{
		const FRow* Rows = nullptr;
		const int32 Count = RowsOf(CurTab, Rows);
		if (CurRow < Count && Rows[CurRow].Kind == Row_Slider)
		{
			AdjustRow(CurRow, Direction);   // over a slider the wheel turns it
			return FReply::Handled();
		}
	}
	if (Asking != Ask_None)
	{
		Nav(-Direction, 0);
	}
	else
	{
		Nav(0, -Direction);
	}
	return FReply::Handled();
}

FCursorReply SSparkMenu::OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const
{
	// The game uses a crosshair; the menus want the plain arrow.
	return FCursorReply::Cursor(EMouseCursor::Default);
}

// ---------------------------------------------------------------------------------------------
// Painting: shared pieces

void SSparkMenu::AddHit(const FVector2f& Min, const FVector2f& Max, int32 Kind, int32 Index, float TrackFrom, float TrackTo) const
{
	FHit Hit;
	Hit.Min = Min;
	Hit.Max = Max;
	Hit.Kind = Kind;
	Hit.Index = Index;
	Hit.TrackFrom = TrackFrom;
	Hit.TrackTo = TrackTo;
	Hits.Add(Hit);
}

void SSparkMenu::Ln(FPainter& P, float X0, float Y0, float X1, float Y1, float Thickness, const FLinearColor& From, const FLinearColor& To)
{
	P.Line(FVector2f(X0, Y0), FVector2f(X1, Y1), Thickness, From, To);
}

void SSparkMenu::Sheet(FPainter& P, float X, float Y, float Width, float Height, const FLinearColor& From, const FLinearColor& To, bool bDown)
{
	// A rectangle whose color runs from one side to the other (or from top to bottom).
	if (Width <= 0.0f || Height <= 0.0f || (From.A <= 0.002f && To.A <= 0.002f))
	{
		return;
	}
	const FVector2f Points[4] = { FVector2f(X, Y), FVector2f(X + Width, Y), FVector2f(X + Width, Y + Height), FVector2f(X, Y + Height) };
	const FLinearColor Colors[4] = { From, bDown ? From : To, To, bDown ? To : From };
	P.Poly(Points, Colors, 4);
}

void SSparkMenu::Wrap(FPainter& P, const FString& Text, EFont Font, float Width, TArray<FString>& OutLines) const
{
	// Greedy word wrap.
	TArray<FString> Words;
	Text.ParseIntoArray(Words, TEXT(" "), true);
	FString Line;
	for (const FString& Word : Words)
	{
		const FString Longer = Line.IsEmpty() ? Word : Line + TEXT(" ") + Word;
		if (!Line.IsEmpty() && P.Measure(Longer, Font) > Width)
		{
			OutLines.Add(Line);
			Line = Word;
		}
		else
		{
			Line = Longer;
		}
	}
	if (!Line.IsEmpty())
	{
		OutLines.Add(Line);
	}
}

int32 SSparkMenu::Paragraph(FPainter& P, const FString& Text, EFont Font, float X, float Y, float Width, float Pitch, const FLinearColor& Color, float Align) const
{
	TArray<FString> Lines;
	Wrap(P, Text, Font, Width, Lines);
	for (int32 i = 0; i < Lines.Num(); ++i)
	{
		P.Text(Lines[i], Font, X, Y + i * Pitch, Color, Align);
	}
	return Lines.Num();
}

void SSparkMenu::PaintMotes(FPainter& P, const FVector2f& Screen, float A) const
{
	// Motes drifting up through the projection: sparse, slow, each with its own twinkle. Every fifth is the other color.
	if (A <= 0.002f)
	{
		return;
	}
	const FLinearColor Amber = Srgb(AmberRgb);
	for (int32 i = 0; i < 28; ++i)
	{
		const auto Rand = [i](float N) { return FMath::Frac(FMath::Sin(i * 127.1f + N * 311.7f) * 43758.5453f); };
		const float X = Screen.X * (0.3f + 0.7f * Rand(2.0f)) + FMath::Sin(MenuTime * (0.2f + 0.3f * Rand(3.0f)) + i) * 24.0f;
		const float Y = Screen.Y - FMath::Fmod(MenuTime * (8.0f + 18.0f * Rand(1.0f)) + Rand(4.0f) * Screen.Y, Screen.Y);
		const float Twinkle = 0.5f + 0.5f * FMath::Sin(MenuTime * (1.0f + 2.0f * Rand(5.0f)) + i * 1.7f);
		const float Am = A * Twinkle * FMath::Min3(1.0f, Y / 160.0f, (Screen.Y - Y) / 160.0f);
		P.Glow(FVector2f(X, Y), 9.0f + 6.0f * Rand(6.0f), i % 5 == 0 ? Amber : Light, 0.5f * Am);
		P.Disc(FVector2f(X, Y), 1.1f, White(0.8f * Am));
	}
}

void SSparkMenu::PaintFrame(FPainter& P, const FVector2f& Screen, float A) const
{
	// The corners of the projection.
	const float Inset = 28.0f;
	const float Length = 22.0f;
	const FLinearColor Color = White(0.3f * A);
	for (int32 i = 0; i < 4; ++i)
	{
		const float SX = (i & 1) ? -1.0f : 1.0f;
		const float SY = (i & 2) ? -1.0f : 1.0f;
		const float X = SX > 0.0f ? Inset : Screen.X - Inset;
		const float Y = SY > 0.0f ? Inset : Screen.Y - Inset;
		Ln(P, X, Y, X + SX * Length, Y, 1.0f, Color, Color);
		Ln(P, X, Y, X, Y + SY * Length, 1.0f, Color, Color);
	}
}

void SSparkMenu::PaintBeam(FPainter& P, const FVector2f& Screen, float ToX, float UpperY, float LowerY, float SelectedY, float A) const
{
	// The projector: faint lines from the robot's bulb to what it is showing. They start well clear of the robot.
	const float FromX = Screen.X * RobotAtX;
	const float FromY = Screen.Y * RobotAtY - 20.0f;
	const float Skip = FMath::Clamp(190.0f / FMath::Max(ToX - FromX, 1.0f), 0.26f, 0.9f);
	const float StartX = FMath::Lerp(FromX, ToX, Skip);
	const FLinearColor Clear = WithAlpha(Light, 0.0f);
	Ln(P, StartX, FMath::Lerp(FromY, UpperY, Skip), ToX, UpperY, 1.0f, Clear, WithAlpha(Light, 0.16f * A));
	Ln(P, StartX, FMath::Lerp(FromY, LowerY, Skip), ToX, LowerY, 1.0f, Clear, WithAlpha(Light, 0.16f * A));
	Ln(P, StartX, FMath::Lerp(FromY, SelectedY, Skip), ToX, SelectedY, 1.0f, Clear, WithAlpha(Lit(), 0.5f * A));
}

void SSparkMenu::PaintWord(FPainter& P, const FString& Word, EFont Font, float X, float Base, float A, float Spread, float GlowRadius, float Ignite) const
{
	// A word whose letters each carry their own light: a slow wave runs through them, and now and then one stutters like a tube.
	// When the word arrives (Ignite: seconds since), the letters strike one after another, each with a flash and a stumble.
	if (A <= 0.002f)
	{
		return;
	}
	const float LetterGap = P.TrackingOf(Font) + Spread;
	const float Cap = CapHeight(Fonts[Font].Size);
	const int32 Beat = FMath::FloorToInt(MenuTime * 9.0f);
	float Pen = X;
	for (int32 i = 0; i < Word.Len(); ++i)
	{
		const FString Letter = FString::Chr(Word[i]);
		const float Width = P.Measure(Letter, Font);
		const float Wave = 0.5f + 0.5f * FMath::Sin(MenuTime * 1.7f - i * 0.9f);
		const float Stutter = ((Beat * 7 + i * 13) % 61 == 0) ? 0.45f : 1.0f;
		const float Since = Ignite - 0.15f - i * 0.11f;
		const float Struck = Since < 0.0f ? 0.0f : (Since < 0.05f ? 1.0f : (Since < 0.09f ? 0.2f : (Since < 0.17f ? 1.0f : (Since < 0.2f ? 0.55f : 1.0f))));
		const float Burst = Since < 0.0f ? 0.0f : FMath::Exp(-9.0f * Since);
		const FVector2f Middle(Pen + 0.5f * Width, Base - 0.5f * Cap);
		P.Glow(Middle, GlowRadius * 1.5f, GlowRadius, Light, A * Struck * ((0.1f + 0.16f * Wave) * Stutter + 0.55f * Burst));
		P.Text(Letter, Font, Pen, Base, WithAlpha(Mix(Light, FLinearColor::White, FMath::Min(0.72f + 0.28f * Wave + Burst, 1.0f)), A * Struck * (0.8f + 0.2f * Wave) * Stutter));
		Pen += Width + LetterGap;
	}
}

SSparkMenu::FWordmark SSparkMenu::PaintWordmark(FPainter& P, const FVector2f& Screen, float T, float A, bool bArriving) const
{
	FWordmark Out;
	Out.Left = FMath::Min(Screen.X - 760.0f, Screen.X * 0.62f);
	Out.LineY = WordBase + 40.0f;
	const float In = bArriving ? EaseOut(Phase(T, 0.05f, 0.8f)) : 1.0f;
	// The right side of the hub goes dark so the light reads; the robot keeps the left.
	const FLinearColor Dark = Srgb(InkRgb);
	// (On a narrow screen the dark starts later and rises faster, so it never reaches the robot.)
	const float Fade = FMath::Clamp(Out.Left - (Screen.X * RobotAtX + 150.0f), 120.0f, 420.0f);
	{
		// One shape with three stops (clear, dark at the word's left edge, darker at the screen's): two sheets side by
		// side would overlap by their feathered edges and leave a seam. The fan from the first corner keeps every
		// triangle's color running left to right.
		const float Top = -2.0f;
		const float Bottom = Screen.Y + 2.0f;
		const FLinearColor Clear = WithAlpha(Dark, 0.0f);
		const FLinearColor Knee = WithAlpha(Dark, 0.72f * A);
		const FLinearColor Deep = WithAlpha(Dark, 0.86f * A);
		const FVector2f Points[6] = { FVector2f(Out.Left, Top), FVector2f(Screen.X + 2.0f, Top), FVector2f(Screen.X + 2.0f, Bottom),
			FVector2f(Out.Left, Bottom), FVector2f(Out.Left - Fade, Bottom), FVector2f(Out.Left - Fade, Top) };
		const FLinearColor Colors[6] = { Knee, Deep, Deep, Knee, Clear, Clear };
		if (A > 0.002f)
		{
			P.Poly(Points, Colors, 6);
		}
	}
	PaintMotes(P, Screen, A);
	PaintFrame(P, Screen, A);

	const FString Word(TEXT("SPARK"));
	PaintWord(P, Word, Font_Mega, Out.Left - 8.0f, WordBase, A, 60.0f * FMath::Square(1.0f - In), 78.0f, bArriving ? T : 100.0f);
	Out.Width = P.Measure(Word, Font_Mega);
	const float Reach = Out.Width * (bArriving ? EaseOut(Phase(T, 0.45f, 0.6f)) : 1.0f);
	Ln(P, Out.Left, Out.LineY, Out.Left + Reach, Out.LineY, 1.0f, White(0.75f * A), White(0.1f * A));
	// A spark runs along the hairline.
	const float Run = FMath::Frac(MenuTime * 0.23f);
	const float RunA = FMath::Sin(Run * PI);
	const FVector2f Runner(Out.Left + Reach * Run, Out.LineY);
	P.Glow(Runner, 22.0f, Light, 0.8f * A * RunA);
	P.Disc(Runner, 1.6f, White(A * RunA));
	const FVector2f Origin(Out.Left, Out.LineY);
	P.Glow(Origin, 16.0f, Light, 0.9f * A);
	P.Spark(Origin, 6.0f, White(A), MenuTime * 0.35f);
	return Out;
}

float SSparkMenu::PaintLumen(FPainter& P, float X, float Base, float A, float Align) const
{
	const FLinearColor Amber = Srgb(AmberRgb);
	const FString Number = Grouped(FSparkProfile::Get().Lumen);
	const FString Caption(TEXT("LUMEN"));
	const float NumberWidth = P.Measure(Number, Font_Timer);
	const float Total = 26.0f + NumberWidth + 12.0f + P.Measure(Caption, Font_Label);
	const float X0 = X - Total * Align;
	const FVector2f Icon(X0 + 8.0f, Base - 10.0f);
	P.Glow(Icon, 16.0f, Amber, 0.7f * A);
	P.Spark(Icon, 8.0f, WithAlpha(Mix(Amber, FLinearColor::White, 0.6f), A), MenuTime * 0.5f);
	P.Text(Number, Font_Timer, X0 + 26.0f, Base, White(0.95f * A));
	P.Text(Caption, Font_Label, X0 + 26.0f + NumberWidth + 12.0f, Base, Ink(0.5f, A));
	return Total;
}

void SSparkMenu::PaintHeader(FPainter& P, const FVector2f& Screen, const TCHAR* Kicker, const TCHAR* Name, float T, float A) const
{
	// The head of a sheet screen: kicker, name, a hairline drawing in from the left; lumen on the right.
	const FLinearColor Lt = Lit();
	const float In = EaseOut(Phase(T, 0.0f, 0.35f));
	P.Vignette(Screen, FLinearColor::Black, 0.5f * A, 0.4f);
	PaintFrame(P, Screen, A);
	P.Text(Kicker, Font_Kicker, Edge, HeadBase - 62.0f, WithAlpha(Lt, A * Phase(T, 0.1f, 0.25f)));
	P.Text(Name, Font_Moment, Edge - 3.0f, HeadBase, White(A * In), 0.0f, 26.0f * (1.0f - In) + 14.0f * (1.0f - A));
	const float Y = HeadBase + 30.0f;
	Ln(P, Edge, Y, Edge + (Screen.X - 2.0f * Edge) * In, Y, 1.0f, White(0.5f * A), White(0.06f * A));
	Ln(P, Edge, Y, Edge + 150.0f * In, Y, 2.0f, WithAlpha(Lt, A), WithAlpha(Light, 0.0f));
	P.Glow(FVector2f(Edge, Y), 14.0f, Light, 0.8f * A);
	P.Spark(FVector2f(Edge, Y), 6.0f, White(A), MenuTime * 0.35f);
	PaintLumen(P, Screen.X - Edge, HeadBase - 4.0f, A * Phase(T, 0.2f, 0.3f), 1.0f);
}

void SSparkMenu::PaintPrompts(FPainter& P, const FPrompt* Prompts, int32 Num, float X, float Y, float A, float Align) const
{
	// Key caps with what they do; the ones that can be clicked say so by lighting under the pointer.
	const float Gap = 34.0f;
	const float Tight = 6.0f;   // between two caps that share a caption
	float Total = 0.0f;
	for (int32 i = 0; i < Num; ++i)
	{
		const bool bBare = Prompts[i].Caption[0] == 0;
		Total += KeyWidth(P, Prompts[i].Cap, Prompts[i].bRound) + (bBare ? Tight : 10.0f + P.Measure(Prompts[i].Caption, Font_Prompt) + (i + 1 < Num ? Gap : 0.0f));
	}
	float Pen = X - Total * Align;
	for (int32 i = 0; i < Num; ++i)
	{
		const FPrompt& Prompt = Prompts[i];
		const bool bBare = Prompt.Caption[0] == 0;
		const bool bHot = Prompt.HitKind != Hit_None && IsHover(Prompt.HitKind, 0);
		const float Start = Pen;
		Key(P, Prompt.Cap, Pen, Y, Prompt.bRound, A);
		Pen += KeyWidth(P, Prompt.Cap, Prompt.bRound);
		if (bBare)
		{
			Pen += Tight;
			continue;
		}
		Pen += 10.0f;
		Pen += P.Text(Prompt.Caption, Font_Prompt, Pen, Y + 0.5f * CapHeight(9.0f), bHot ? White(A) : Ink(0.62f, A));
		if (Prompt.HitKind != Hit_None)
		{
			if (bHot)
			{
				Ln(P, Start, Y + 19.0f, Pen, Y + 19.0f, 1.0f, WithAlpha(Lit(), A), WithAlpha(Lit(), A));
			}
			AddHit(FVector2f(Start - 10.0f, Y - 22.0f), FVector2f(Pen + 10.0f, Y + 22.0f), Prompt.HitKind, 0);
		}
		Pen += Gap;
	}
}

void SSparkMenu::PaintBackPrompts(FPainter& P, float X, float Y, float A, float Align, const TCHAR* AcceptCaption) const
{
	FPrompt Prompts[2];
	int32 Num = 0;
	if (AcceptCaption)
	{
		Prompts[Num++] = { bPad ? TEXT("A") : TEXT("ENTER"), AcceptCaption, bPad, Hit_Accept };
	}
	Prompts[Num++] = { bPad ? TEXT("B") : TEXT("ESC"), TEXT("BACK"), bPad, Hit_Back };
	PaintPrompts(P, Prompts, Num, X, Y, A, Align);
}

void SSparkMenu::PaintItem(FPainter& P, const TCHAR* Label, float X, float Base, float Heat, float A, float In, const FString& Extra) const
{
	// One line of a list, lit by how selected it is.
	const FLinearColor Lt = Lit();
	const float CenterY = Base - 0.5f * CapHeight(28.0f);
	if (Heat > 0.002f)
	{
		const float Hot = Heat * A;
		Sheet(P, X - 46.0f, CenterY - 26.0f, 640.0f, 52.0f, WithAlpha(Light, (0.2f + 0.3f * PressFlash) * Hot), WithAlpha(Light, 0.0f), false);
		Ln(P, X - 46.0f, CenterY - 26.0f, X - 46.0f, CenterY + 26.0f, 2.0f, WithAlpha(Lt, Hot), WithAlpha(Lt, Hot));
		Ln(P, X - 46.0f, CenterY + 26.0f, X + 480.0f, CenterY + 26.0f, 1.0f, WithAlpha(Lt, 0.7f * Hot), WithAlpha(Lt, 0.0f));
		P.Glow(FVector2f(X - 22.0f, CenterY), 26.0f + 14.0f * PressFlash, Light, 0.85f * Hot);
		P.Spark(FVector2f(X - 22.0f, CenterY), 9.0f, White(Hot), MenuTime * 0.9f);
		if (Heat > 0.5f && SelTime < PingTime)
		{
			// The selection has just landed here: a ring leaves the marker.
			const float Ping = SelTime / PingTime;
			P.Ring(FVector2f(X - 22.0f, CenterY), 9.0f + 24.0f * EaseOut(Ping), 1.2f, WithAlpha(Lt, Hot * (1.0f - Ping)));
		}
	}
	const float TextX = X + 14.0f * Heat + 30.0f * (1.0f - In);
	const float Width = P.Text(Label, Font_Item, TextX, Base, White(A * In * FMath::Lerp(Soft(0.5f), 1.0f, Heat)), 0.0f, 2.5f * Heat + 10.0f * (1.0f - In));
	if (!Extra.IsEmpty())
	{
		P.Text(Extra, Font_Label, TextX + Width + 26.0f, Base - 3.0f, WithAlpha(Lt, A * In * FMath::Lerp(0.55f, 1.0f, Heat)));
	}
}

// ---------------------------------------------------------------------------------------------
// Painting: the screens

int32 SSparkMenu::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	Hits.Reset();
	if (!Handles(ShownScreen) || !FSlateApplication::IsInitialized() || !FSlateApplication::Get().GetRenderer())
	{
		return LayerId;
	}

	const FVector2f Screen = AllottedGeometry.GetLocalSize();
	if (Screen.X < 1.0f || Screen.Y < 1.0f)
	{
		return LayerId;
	}
	int32 Layer = LayerId;
	OutDrawElements.PushClip(FSlateClippingZone(AllottedGeometry));
	{
		FPainter P(AllottedGeometry, OutDrawElements, LayerId, BoxBrush, Fonts, Tracking, Glyphs, GlyphScale);
		const float A = 1.0f - Smooth(FMath::Clamp(Leaving, 0.0f, 1.0f));
		// Between the title and the main menu the word stays where it is.
		const bool bWordStays = Leaving > 0.0f && (NextScreen == ESparkScreen::Title || NextScreen == ESparkScreen::MainMenu);
		const bool bWordArrives = !(PrevScreen == ESparkScreen::Title || PrevScreen == ESparkScreen::MainMenu);
		const float WordA = bWordStays ? 1.0f : A;

		P.Box(FVector2f::ZeroVector, Screen, Srgb(InkRgb, Dimmed), 0.0f);
		switch (ShownScreen)
		{
		case ESparkScreen::Title: PaintTitle(P, Screen, ScreenTime, A, WordA, bWordArrives); break;
		case ESparkScreen::MainMenu: PaintMain(P, Screen, ScreenTime, A, WordA, bWordArrives); break;
		case ESparkScreen::LevelSelect: PaintLevels(P, Screen, ScreenTime, A); break;
		case ESparkScreen::Settings: PaintSettings(P, Screen, ScreenTime, A); break;
		case ESparkScreen::Pause: PaintPause(P, Screen, ScreenTime, A); break;
		default: break;
		}
		if (Asking != Ask_None)
		{
			PaintAsk(P, Screen);
		}
		// The painter flushes its last batch when it goes out of scope, before the clip is popped.
		Layer = P.Layer + 1;
	}
	OutDrawElements.PopClip();
	return Layer;
}

void SSparkMenu::PaintTitle(FPainter& P, const FVector2f& Screen, float T, float A, float WordA, bool bWordArrives) const
{
	const FWordmark Wm = PaintWordmark(P, Screen, T, WordA, bWordArrives);
	const FLinearColor Amber = Srgb(AmberRgb);
	const float X = Wm.Left + 2.0f;

	// Two lines like a poster: the second one in the other color of the light.
	const float In1 = EaseOut(Phase(T, 0.7f, 0.5f));
	const float In2 = EaseOut(Phase(T, 0.85f, 0.5f));
	P.Text(TEXT("THE LAST LIGHT"), Font_Item, X, Wm.LineY + 78.0f, White(A * Phase(T, 0.7f, 0.5f)), 0.0f, 14.0f * (1.0f - In1));
	P.Glow(FVector2f(Wm.Left + 170.0f, Wm.LineY + 112.0f), 300.0f, 46.0f, Amber, 0.28f * A * In2);
	P.Text(TEXT("BITES BACK"), Font_Item, X, Wm.LineY + 126.0f, WithAlpha(Mix(Amber, FLinearColor::White, 0.3f), A * Phase(T, 0.85f, 0.4f)), 0.0f, 14.0f * (1.0f - In2));
	Paragraph(P, TEXT("A dead machine the size of a world. One small robot it forgot to switch off."), Font_Body, X, Wm.LineY + 176.0f, 520.0f, 24.0f,
		Ink(0.66f, A * Phase(T, 1.0f, 0.5f)));

	const float A2 = A * Phase(T, 1.3f, 0.5f);
	const float Pulse = 0.5f + 0.5f * FMath::Sin(MenuTime * 2.6f);
	const float PromptY = Wm.LineY + 330.0f;
	const FVector2f Pip(Wm.Left + 6.0f, PromptY - 0.5f * CapHeight(12.0f));
	P.Glow(Pip, 18.0f + 8.0f * Pulse, Amber, A2 * (0.4f + 0.5f * Pulse));
	P.Diamond(Pip, 4.5f, White(A2 * (0.5f + 0.5f * Pulse)), true);
	P.Text(bPad ? TEXT("PRESS ANY BUTTON") : TEXT("PRESS ANY KEY"), Font_Notice, Wm.Left + 30.0f, PromptY, White(A2 * (0.6f + 0.4f * Pulse)));
	Ln(P, Wm.Left + 30.0f, PromptY + 16.0f, Wm.Left + 30.0f + 300.0f * EaseOut(Phase(T, 1.3f, 0.6f)), PromptY + 16.0f, 1.0f, White(0.4f * A2), White(0.0f));

	PaintBeam(P, Screen, Wm.Left - 30.0f, WordBase - 150.0f, Wm.LineY + 190.0f, Wm.LineY, A * Phase(T, 0.5f, 0.8f));
}

void SSparkMenu::PaintMain(FPainter& P, const FVector2f& Screen, float T, float A, float WordA, bool bWordArrives) const
{
	static const TCHAR* const Labels[Main_Num] = { TEXT("CONTINUE"), TEXT("NEW GAME"), TEXT("LEVELS"), TEXT("WORKBENCH"), TEXT("SETTINGS"), TEXT("QUIT") };
	static const TCHAR* const Lines[Main_Num] = {
		TEXT(""),
		TEXT("Wake up in the Sump with nothing but a spark and a grudge."),
		TEXT("Pick your fight. Beat your best."),
		TEXT("Bolt on what you tore off. Burn lumen in the filament."),
		TEXT("Sound, picture, and how hard the world kicks."),
		TEXT("Lights out. The machine will wait."),
	};

	const FWordmark Wm = PaintWordmark(P, Screen, T, WordA, bWordArrives);
	const FSparkProfile& Profile = FSparkProfile::Get();
	const TConstArrayView<FSparkLevelInfo> Levels = SparkData::Levels();
	const FLinearColor Lt = Lit();
	const float X0 = Wm.Left + 4.0f;
	const float Top = Wm.LineY + 86.0f;
	const float HalfCap = 0.5f * CapHeight(28.0f);
	int32 Items[Main_Num];
	const int32 Count = MainItems(Items);
	const int32 Sel = FMath::Clamp(SelMain, 0, Count - 1);
	const int32 NextLevel = FMath::Clamp(FMath::Min(Profile.LevelsCleared, static_cast<int32>(Levels.Num()) - 1), 0, FMath::Max(static_cast<int32>(Levels.Num()) - 1, 0));
	const TCHAR* NextName = Levels.Num() > 0 ? Levels[NextLevel].Name : TEXT("");

	// The rail the selection rides on.
	const float RailA = A * Phase(T, 0.1f, 0.4f);
	Ln(P, X0 - 46.0f, Top - 58.0f, X0 - 46.0f, Top + (Count - 1) * ItemPitch + 26.0f, 1.0f, White(0.05f * RailA), White(0.24f * RailA));
	float BeamY = 0.0f;
	float BeamWeight = 0.0f;
	for (int32 i = 0; i < Count; ++i)
	{
		const float Base = Top + i * ItemPitch;
		const float Heat = Smooth(HeatOf[i]);
		Ln(P, X0 - 46.0f, Base - HalfCap, X0 - 38.0f, Base - HalfCap, 1.0f, White(0.4f * RailA), White(0.4f * RailA));
		const FString Extra = Items[i] == Main_Continue ? FString::Printf(TEXT("LEVEL %02d  /  %s"), NextLevel + 1, NextName) : FString();
		PaintItem(P, Labels[Items[i]], X0, Base, Heat, A, A * EaseOut(Phase(T, 0.06f + i * 0.045f, 0.3f)), Extra);
		AddHit(FVector2f(X0 - 46.0f, Base - HalfCap - 0.5f * ItemPitch), FVector2f(X0 + 594.0f, Base - HalfCap + 0.5f * ItemPitch), Hit_Item, i);
		BeamY += (Base - HalfCap) * (Heat + 0.001f);
		BeamWeight += Heat + 0.001f;
	}

	// What the selected one does.
	const float LineBase = Top + Count * ItemPitch + 8.0f;
	const float LineA = A * Phase(SelTime, 0.0f, 0.2f) * Phase(T, 0.4f, 0.3f);
	Ln(P, X0, LineBase - 26.0f, X0 + 520.0f, LineBase - 26.0f, 1.0f, White(0.22f * A), White(0.0f));
	const FString Line = Items[Sel] == Main_Continue
		? FString::Printf(TEXT("Back into %s. It has not forgotten you."), *TitleCase(NextName))
		: FString(Lines[Items[Sel]]);
	P.Text(Line, Font_Body, X0 + 8.0f * (1.0f - EaseOut(Phase(SelTime, 0.0f, 0.25f))), LineBase, Ink(0.74f, LineA));

	// The save, in two numbers.
	const float StatBase = Screen.Y - 108.0f;
	const float StatA = A * Phase(T, 0.45f, 0.4f);
	const float AugX = X0 + PaintLumen(P, X0, StatBase, StatA, 0.0f) + 44.0f;
	Ln(P, AugX - 22.0f, StatBase - 22.0f, AugX - 22.0f, StatBase + 6.0f, 1.0f, White(0.0f), White(0.3f * StatA));
	const FVector2f Icon(AugX + 8.0f, StatBase - 10.0f);
	P.Glow(Icon, 16.0f, Light, 0.7f * StatA);
	P.Diamond(Icon, 6.0f, WithAlpha(Lt, StatA), false, 1.5f);
	P.Diamond(Icon, 2.5f, White(StatA), true);
	const float W1 = P.Text(FString::FromInt(Profile.Owned.Num()), Font_Timer, AugX + 26.0f, StatBase, White(0.95f * StatA));
	const float W2 = P.Text(FString::Printf(TEXT(" / %d"), static_cast<int32>(SparkData::Augments().Num())), Font_StatSmall, AugX + 26.0f + W1, StatBase, Ink(0.5f, StatA));
	P.Text(TEXT("AUGMENTS"), Font_Label, AugX + 26.0f + W1 + W2 + 12.0f, StatBase, Ink(0.5f, StatA));

	PaintBackPrompts(P, X0, Screen.Y - 56.0f, StatA, 0.0f, TEXT("SELECT"));
	PaintBeam(P, Screen, Wm.Left - 50.0f, Wm.LineY + 40.0f, Top + (Count - 1) * ItemPitch + 14.0f, BeamY / BeamWeight, A * Phase(T, 0.2f, 0.6f));
}

void SSparkMenu::PaintEmblem(FPainter& P, const TCHAR* Biome, int32 LevelIndex, const FVector2f& C, float K, const FLinearColor& Color, float A, float Clock) const
{
	// Each place as a small drawing of light: pipes that drip, a glass vault with a shoot, a spinning core, an eye.
	static const TCHAR* const Names[4] = { TEXT("sump"), TEXT("glasshouse"), TEXT("datacore"), TEXT("cleanroom") };
	int32 Kind = ((LevelIndex % 4) + 4) % 4;
	for (int32 i = 0; i < 4; ++i)
	{
		if (Biome && FCString::Stricmp(Biome, Names[i]) == 0)
		{
			Kind = i;
		}
	}
	const FLinearColor Lt = Mix(Color, FLinearColor::White, 0.5f);
	const auto At = [&C, K](float DX, float DY) { return FVector2f(C.X + DX * K, C.Y + DY * K); };
	P.Glow(C, 150.0f * K, 100.0f * K, Color, 0.22f * A);
	if (Kind == 0)
	{
		static const float Lengths[5] = { 64.0f, 96.0f, 44.0f, 82.0f, 56.0f };
		for (int32 i = 0; i < 5; ++i)
		{
			const float DX = -72.0f + i * 36.0f;
			P.Line(At(DX, -78.0f), At(DX, -78.0f + Lengths[i]), 1.5f, WithAlpha(Lt, 0.25f * A), WithAlpha(Lt, 0.9f * A));
			P.Ring(At(DX, -74.0f + Lengths[i]), 4.0f * K, 1.2f, WithAlpha(Lt, 0.9f * A));
			const float Drop = FMath::Frac(Clock * 0.55f + i * 0.37f);
			P.Disc(At(DX, -70.0f + Lengths[i] + Drop * (112.0f - Lengths[i])), 2.0f * K, White(A * (1.0f - Drop)));
		}
		P.FadeLine(At(0.0f, 46.0f), 130.0f * K, 1.0f, WithAlpha(Lt, 0.9f * A));
		P.FadeLine(At(0.0f, 56.0f), 90.0f * K, 1.0f, WithAlpha(Lt, 0.4f * A));
		P.FadeLine(At(0.0f, 64.0f), 50.0f * K, 1.0f, WithAlpha(Lt, 0.2f * A));
	}
	else if (Kind == 1)
	{
		P.Ring(At(0.0f, 40.0f), 96.0f * K, 1.5f, WithAlpha(Lt, 0.9f * A), -0.25f, 0.25f);
		P.Ring(At(0.0f, 40.0f), 66.0f * K, 1.0f, WithAlpha(Lt, 0.45f * A), -0.25f, 0.25f);
		for (int32 i = -2; i <= 2; ++i)
		{
			const float Angle = i * 0.52f;
			P.Line(At(0.0f, 40.0f), At(FMath::Sin(Angle) * 96.0f, 40.0f - FMath::Cos(Angle) * 96.0f), 1.0f, WithAlpha(Lt, 0.1f * A), WithAlpha(Lt, 0.5f * A));
		}
		P.FadeLine(At(0.0f, 40.0f), 130.0f * K, 1.0f, WithAlpha(Lt, 0.9f * A));
		const float Sway = FMath::Sin(Clock * 1.3f) * 5.0f;
		const FVector2f Tip = At(Sway * 0.4f, 4.0f);
		P.Line(At(0.0f, 40.0f), Tip, 1.5f, White(0.9f * A), White(0.9f * A));
		P.Line(Tip, At(-20.0f + Sway, -16.0f), 1.5f, White(0.9f * A), White(0.3f * A));
		P.Line(Tip, At(20.0f + Sway, -18.0f), 1.5f, White(0.9f * A), White(0.3f * A));
		P.Glow(Tip, 20.0f * K, Color, 0.8f * A);
	}
	else if (Kind == 2)
	{
		const FVector2f Mid = At(0.0f, -4.0f);
		for (int32 r = 0; r < 4; ++r)
		{
			const int32 Arcs = 3 + r;
			const float Turn = ((r % 2) ? -1.0f : 1.0f) * Clock * (0.09f - r * 0.012f);
			for (int32 k = 0; k < Arcs; ++k)
			{
				const float From = static_cast<float>(k) / Arcs + Turn;
				P.Ring(Mid, (26.0f + r * 22.0f) * K, r == 0 ? 2.0f : 1.25f, WithAlpha(Lt, (0.95f - r * 0.18f) * A), From, From + 0.62f / Arcs);
			}
		}
		P.Glow(Mid, 26.0f * K, Color, 0.9f * A);
		P.Diamond(Mid, 7.0f * K, White(A), true);
		P.FadeLine(Mid, 150.0f * K, 1.0f, WithAlpha(Lt, 0.35f * A));
	}
	else
	{
		const FVector2f Mid = At(0.0f, -4.0f);
		const float Blink = 0.5f + 0.5f * FMath::Sin(Clock * 2.1f);
		P.Ring(Mid, 86.0f * K, 1.0f, White(0.5f * A), 0.27f, 0.73f);
		P.Ring(Mid, 86.0f * K, 1.0f, White(0.5f * A), -0.23f, 0.23f);
		P.Ring(Mid, 54.0f * K, 1.5f, White(0.9f * A));
		P.Ring(Mid, 30.0f * K, 1.25f, WithAlpha(Lt, 0.9f * A));
		P.Glow(Mid, (40.0f + 10.0f * Blink) * K, Color, (0.7f + 0.3f * Blink) * A);
		P.Disc(Mid, 9.0f * K, WithAlpha(Mix(Color, FLinearColor::White, 0.5f + 0.3f * Blink), A));
		P.FadeLine(Mid, 150.0f * K, 1.0f, White(0.5f * A));
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			P.Line(At(Side * 100.0f, -16.0f), At(Side * 100.0f, 8.0f), 1.5f, White(0.8f * A), White(0.8f * A));
		}
	}
}

void SSparkMenu::PaintLevels(FPainter& P, const FVector2f& Screen, float T, float A) const
{
	PaintHeader(P, Screen, TEXT("PICK YOUR FIGHT"), TEXT("LEVELS"), T, A);

	const FSparkProfile& Profile = FSparkProfile::Get();
	const TConstArrayView<FSparkLevelInfo> Levels = SparkData::Levels();
	const TConstArrayView<FSparkAugment> Augments = SparkData::Augments();
	const int32 Count = FMath::Min(static_cast<int32>(Levels.Num()), MaxItems);
	if (Count <= 0)
	{
		return;
	}
	const float CardWidth = FMath::Min(CardMaxWidth, (Screen.X - 2.0f * Edge - (Count - 1) * CardGap) / Count);
	const float Left = 0.5f * (Screen.X - (Count * CardWidth + (Count - 1) * CardGap));
	const float Pad = CardWidth < 340.0f ? 20.0f : 28.0f;
	const float Inner = CardWidth - 2.0f * Pad;
	const float BestDrop = CardHeight - 176.0f;      // baseline of the bests, from the card's top
	const float NameDrop = 384.0f;                   // baseline of the name when nothing pushes it up

	// Every card keeps its name on the same line: the longest text decides how far all of them move up.
	TArray<FString> NameLines[MaxItems];
	TArray<FString> TagLines[MaxItems];
	float Lift = 0.0f;
	for (int32 i = 0; i < Count; ++i)
	{
		const FString TagText = Profile.IsUnlocked(i) || i == 0
			? FString(Levels[i].Tagline)
			: FString::Printf(TEXT("Clear %s to open the way."), *TitleCase(Levels[i - 1].Name));
		Wrap(P, Levels[i].Name, Font_Name, Inner, NameLines[i]);
		Wrap(P, TagText, Font_Body, Inner, TagLines[i]);
		const FString Blurb = Profile.IsUnlocked(i) || i == 0
			? FString(Levels[i].Tagline)
			: FString::Printf(TEXT("Clear %s to open the way."), *TitleCase(Levels[i - 1].Name));
		Wrap(P, Levels[i].Name, Font_Name, Inner, NameLines[i]);
		Wrap(P, Blurb, Font_Body, Inner, TagLines[i]);
		Lift = FMath::Max(Lift, NameDrop + NameLines[i].Num() * 34.0f + TagLines[i].Num() * 24.0f - (BestDrop - 66.0f));
	}

	for (int32 i = 0; i < Count; ++i)
	{
		const float In = A * EaseOut(Phase(T, 0.1f + i * 0.07f, 0.4f));   // (times A: a card leaves the way it came)
		const float Ac = A * In;
		const float Heat = Smooth(HeatOf[i]);
		const bool bOpen = Profile.IsUnlocked(i);
		const float Shake = i == SelLevel ? FMath::Sin(MenuTime * 70.0f) * 7.0f * DenyShake : 0.0f;
		const float X = Left + i * (CardWidth + CardGap) + Shake;
		const float Y = CardTop - 12.0f * Heat + 30.0f * (1.0f - In);
		const float MidX = X + 0.5f * CardWidth;
		const FLinearColor Color = bOpen ? BiomeColor(Levels[i].Biome, i) : Srgb(0x96A0AF);
		const FLinearColor Lt = Mix(Color, FLinearColor::White, 0.5f);
		const float Faint = bOpen ? 1.0f : 0.45f;
		AddHit(FVector2f(X, Y), FVector2f(X + CardWidth, Y + CardHeight), Hit_Item, i);

		// The card: dark glass, a hairline, the place's own light along the top.
		P.Glow(FVector2f(MidX, Y + 0.5f * CardHeight), CardWidth * 0.9f, CardHeight * 0.72f, bOpen ? Color : FLinearColor::White, (0.16f + 0.2f * PressFlash) * Heat * Ac);
		P.Box(FVector2f(X, Y), FVector2f(CardWidth, CardHeight), Srgb(0x090D14, FMath::Lerp(0.8f, 0.92f, Heat) * Ac), 10.0f,
			WithAlpha(Mix(FLinearColor::White, Lt, Heat), FMath::Lerp(0.16f, 0.95f, Heat) * Ac), 1.0f + 0.5f * Heat);
		Sheet(P, X + 2.0f, Y + 2.0f, CardWidth - 4.0f, 250.0f, WithAlpha(Color, FMath::Lerp(0.09f, 0.2f, Heat) * Ac * Faint), WithAlpha(Color, 0.0f), true);
		Ln(P, X + 10.0f, Y, X + CardWidth - 10.0f, Y, 2.0f, WithAlpha(Lt, FMath::Lerp(0.5f, 1.0f, Heat) * Ac * Faint), WithAlpha(Lt, FMath::Lerp(0.5f, 1.0f, Heat) * Ac * Faint));
		P.Text(FString::Printf(TEXT("%02d"), i + 1), Font_Hero, X + Pad - 5.0f, Y + 118.0f, White(FMath::Lerp(0.5f, 0.95f, Heat) * Ac * Faint));
		P.Text(TEXT("LEVEL"), Font_Label, X + CardWidth - Pad, Y + 44.0f, WithAlpha(Lt, 0.9f * Ac * Faint), 1.0f);

		// The place itself, or the lock on it.
		// (between the number and the name; smaller when long names leave it less room)
		const float Room = NameDrop - 30.0f - Lift - 126.0f;
		const float PictureScale = FMath::Clamp(0.5f * Room / 90.0f, 0.55f, 1.0f);
		const FVector2f Picture(MidX, Y + 126.0f + 0.5f * Room + 6.0f);
		if (bOpen)
		{
			PaintEmblem(P, Levels[i].Biome, i, Picture, PictureScale, Color, Ac * FMath::Lerp(0.6f, 1.0f, Heat), EmblemClock[i]);
		}
		else
		{
			const float Lock = 0.7f * Ac;
			P.Glow(Picture, 90.0f, FLinearColor::White, 0.06f * Ac);
			P.Ring(Picture + FVector2f(0.0f, -9.0f), 8.0f, 1.5f, White(Lock), -0.25f, 0.25f);
			Ln(P, Picture.X - 8.0f, Picture.Y - 9.0f, Picture.X - 8.0f, Picture.Y - 2.0f, 1.5f, White(Lock), White(Lock));
			Ln(P, Picture.X + 8.0f, Picture.Y - 9.0f, Picture.X + 8.0f, Picture.Y - 2.0f, 1.5f, White(Lock), White(Lock));
			P.Box(Picture + FVector2f(-12.0f, -2.0f), FVector2f(24.0f, 18.0f), Srgb(InkRgb, 0.6f * Lock), 3.0f, White(Lock), 1.5f);
			P.Disc(Picture + FVector2f(0.0f, 6.0f), 2.0f, White(Lock));
			P.Text(TEXT("LOCKED"), Font_Notice, MidX, Picture.Y + 30.0f + 24.0f * PictureScale, White(0.7f * Ac), 0.5f);
		}

		// Name and line.
		float TextY = Y + NameDrop - Lift;
		for (const FString& NameLine : NameLines[i])
		{
			P.Text(NameLine, Font_Name, X + Pad - 1.0f, TextY, White(Ac * (bOpen ? 1.0f : 0.6f)));
			TextY += 34.0f;
		}
		for (const FString& TagLine : TagLines[i])
		{
			P.Text(TagLine, Font_Body, X + Pad, TextY, Ink(bOpen ? 0.66f : 0.45f, Ac));
			TextY += 24.0f;
		}

		// Bests.
		const float BestBase = Y + BestDrop;
		const float BestTime = Profile.BestTime.IsValidIndex(i) ? Profile.BestTime[i] : 0.0f;
		const int32 BestScore = Profile.BestScore.IsValidIndex(i) ? Profile.BestScore[i] : 0;
		Ln(P, X + Pad, BestBase - 40.0f, X + CardWidth - Pad, BestBase - 40.0f, 1.0f, White(0.25f * Ac), White(0.05f * Ac));
		P.Text(BestTime > 0.0f ? FormatTime(BestTime) : FString(TEXT("-:--.-")), Font_Timer, X + Pad, BestBase, White((BestTime > 0.0f ? 0.95f : 0.3f) * Ac));
		P.Text(TEXT("BEST TIME"), Font_Label, X + Pad, BestBase + 20.0f, Ink(0.46f, Ac));
		P.Text(BestScore > 0 ? Grouped(BestScore) : FString(TEXT("-")), Font_Timer, X + CardWidth - Pad, BestBase,
			BestScore > 0 ? WithAlpha(Lt, 0.95f * Ac) : White(0.3f * Ac), 1.0f);
		P.Text(TEXT("BEST SCORE"), Font_Label, X + CardWidth - Pad, BestBase + 20.0f, Ink(0.46f, Ac), 1.0f);

		// Salvage: what was found here is lit, what is still out there is a dark chip.
		const float ChipY = Y + CardHeight - 78.0f;
		int32 Chips = 0;
		int32 Missing = 0;
		for (const FSparkAugment& Augment : Augments)
		{
			if (Augment.Level != i + 1)
			{
				continue;
			}
			const bool bFound = Profile.Owns(Augment.Id);
			Missing += bFound ? 0 : 1;
			if (Chips >= 7)
			{
				continue;
			}
			const FVector2f Corner(X + Pad + Chips * 38.0f, ChipY);
			const FVector2f Center = Corner + FVector2f(15.0f, 15.0f);
			if (bFound)
			{
				P.Glow(Center, 22.0f, Color, 0.6f * Ac);
				P.Box(Corner, FVector2f(30.0f, 30.0f), WithAlpha(Color, 0.16f * Ac), 6.0f, WithAlpha(Lt, 0.9f * Ac), 1.0f);
				P.Diamond(Center, 5.0f, White(Ac), true);
			}
			else
			{
				P.Box(Corner, FVector2f(30.0f, 30.0f), Black(0.5f * Ac), 6.0f, White(0.24f * Ac), 1.0f);
				P.Text(TEXT("?"), Font_Value, Center.X, Center.Y + 0.5f * CapHeight(11.0f), White(0.5f * Ac), 0.5f);
			}
			++Chips;
		}
		P.Text(TEXT("SALVAGE"), Font_Label, X + Pad, ChipY - 16.0f, Ink(0.46f, Ac));
		if (Chips == 0)
		{
			P.Text(TEXT("NOTHING TO FIND"), Font_Label, X + CardWidth - Pad, ChipY - 16.0f, Ink(0.4f, Ac), 1.0f);
		}
		else if (Missing == 0)
		{
			P.Text(TEXT("ALL FOUND"), Font_Label, X + CardWidth - Pad, ChipY - 16.0f, WithAlpha(Lt, 0.9f * Ac), 1.0f);
		}
		else
		{
			P.Text(FString::Printf(TEXT("%d STILL OUT THERE"), Missing), Font_Label, X + CardWidth - Pad, ChipY - 16.0f, Ink(0.5f, Ac), 1.0f);
		}

		// The selected card: corner ticks, and the way in.
		if (Heat > 0.002f)
		{
			const float Hot = Heat * Ac;
			const float TickLength = 16.0f;
			for (int32 Corner = 0; Corner < 4; ++Corner)
			{
				const float SX = (Corner & 1) ? -1.0f : 1.0f;
				const float SY = (Corner & 2) ? -1.0f : 1.0f;
				const float TickX = SX > 0.0f ? X - 7.0f : X + CardWidth + 7.0f;
				const float TickY = SY > 0.0f ? Y - 7.0f : Y + CardHeight + 7.0f;
				Ln(P, TickX, TickY, TickX + SX * TickLength, TickY, 1.5f, White(Hot), White(Hot));
				Ln(P, TickX, TickY, TickX, TickY + SY * TickLength, 1.5f, White(Hot), White(Hot));
			}
			const float Pulse = 0.5f + 0.5f * FMath::Sin(MenuTime * 3.0f);
			if (bOpen)
			{
				P.Text(TEXT("ENTER"), Font_Kicker, MidX, Y + CardHeight + 44.0f, WithAlpha(Lt, Hot * (0.7f + 0.3f * Pulse)), 0.5f);
				P.FadeLine(FVector2f(MidX, Y + CardHeight + 56.0f), 60.0f + 14.0f * Pulse, 1.0f, WithAlpha(Lt, Hot));
			}
			else
			{
				P.Text(TEXT("LOCKED"), Font_Kicker, MidX, Y + CardHeight + 44.0f, White(0.5f * Hot), 0.5f);
			}
		}
	}
	PaintBackPrompts(P, Edge, Screen.Y - 56.0f, A * Phase(T, 0.4f, 0.3f), 0.0f, TEXT("SELECT"));
}

void SSparkMenu::PaintSettings(FPainter& P, const FVector2f& Screen, float T, float A) const
{
	static const TCHAR* const TabNames[NumTabs] = { TEXT("SOUND"), TEXT("DISPLAY"), TEXT("PLAY"), TEXT("CONTROLS") };
	PaintHeader(P, Screen, TEXT("TUNE THE MACHINE"), TEXT("SETTINGS"), T, A);
	const FLinearColor Lt = Lit();
	const FLinearColor Red = Srgb(RedRgb);

	// Tabs, with the keys that turn them.
	{
		const float TabA = A * Phase(T, 0.12f, 0.3f);
		const TCHAR* CapPrev = bPad ? TEXT("LB") : TEXT("Q");
		const TCHAR* CapNext = bPad ? TEXT("RB") : TEXT("E");
		float Pen = Edge;
		Key(P, CapPrev, Pen, TabBase - 5.0f, bPad, 0.8f * TabA);
		Pen += KeyWidth(P, CapPrev, bPad) + 26.0f;
		for (int32 i = 0; i < NumTabs; ++i)
		{
			const float Heat = Smooth(TabHeat[i]);
			const float Width = P.Measure(TabNames[i], Font_Row);
			const float MidX = Pen + 0.5f * Width;
			const bool bFocus = i == CurTab && CurRow < 0;
			const bool bHot = IsHover(Hit_Tab, i);
			P.Text(TabNames[i], Font_Row, Pen, TabBase, White(TabA * FMath::Lerp(bHot ? 0.85f : Soft(0.5f), 1.0f, Heat)));
			if (Heat > 0.002f)
			{
				const float Half = (0.5f * Width + 4.0f) * Heat;
				Ln(P, MidX - Half, TabBase + 16.0f, MidX + Half, TabBase + 16.0f, 2.0f, WithAlpha(Lt, TabA * Heat), WithAlpha(Lt, TabA * Heat));
				P.Glow(FVector2f(MidX, TabBase + 16.0f), Width * 0.8f, 16.0f, Light, 0.6f * TabA * Heat);
			}
			if (bFocus)
			{
				P.Glow(FVector2f(MidX, TabBase - 5.0f), Width, 30.0f, Light, 0.35f * TabA);
				P.Spark(FVector2f(Pen - 16.0f, TabBase - 5.0f), 7.0f, White(TabA), MenuTime * 0.9f);
			}
			AddHit(FVector2f(Pen - 26.0f, TabBase - 30.0f), FVector2f(Pen + Width + 26.0f, TabBase + 24.0f), Hit_Tab, i);
			Pen += Width + 56.0f;
		}
		Key(P, CapNext, Pen - 30.0f, TabBase - 5.0f, bPad, 0.8f * TabA);
	}

	const float PromptA = A * Phase(T, 0.4f, 0.3f);
	if (CurTab == TabControls)
	{
		PaintControls(P, Screen, T, A);
		PaintBackPrompts(P, Edge, Screen.Y - 56.0f, PromptA, 0.0f, nullptr);
		return;
	}

	const FRow* Rows = nullptr;
	const int32 Count = RowsOf(CurTab, Rows);
	FSparkSettings& Settings = FSparkProfile::Get().Settings;
	const float X0 = Edge;
	const float X1 = Edge + FMath::Min(RowsWidth, Screen.X - 2.0f * Edge - 380.0f);
	for (int32 i = 0; i < Count; ++i)
	{
		const FRow& Shown = Rows[i];
		const float In = A * EaseOut(Phase(T, 0.14f + i * 0.05f, 0.3f));
		const float Ac = A * In;
		const float Heat = Smooth(HeatOf[i]);
		const float CenterY = RowsTop + i * RowPitch;
		const float Base = CenterY + 0.5f * CapHeight(12.0f);
		const bool bDanger = Shown.Kind == Row_Danger;
		const FLinearColor Hot = bDanger ? Red : Light;
		const FLinearColor HotLt = Mix(Hot, FLinearColor::White, 0.45f);
		const float Nudge = i == CurRow ? FMath::Sin(MenuTime * 70.0f) * 5.0f * DenyShake : 0.0f;
		AddHit(FVector2f(X0 - 24.0f, CenterY - 0.5f * RowPitch), FVector2f(X1 + 36.0f, CenterY + 0.5f * RowPitch), Hit_Item, i);

		if (Heat > 0.002f)
		{
			Sheet(P, X0 - 24.0f, CenterY - 25.0f, X1 - X0 + 60.0f, 50.0f, WithAlpha(Hot, (0.2f + 0.2f * PressFlash) * Heat * Ac), WithAlpha(Hot, 0.02f * Heat * Ac), false);
			Ln(P, X0 - 24.0f, CenterY - 25.0f, X0 - 24.0f, CenterY + 25.0f, 2.0f, WithAlpha(HotLt, Heat * Ac), WithAlpha(HotLt, Heat * Ac));
			P.Glow(FVector2f(X0 - 24.0f, CenterY), 30.0f, Hot, 0.5f * Heat * Ac);
		}
		Ln(P, X0, CenterY + 31.0f, X1, CenterY + 31.0f, 1.0f, White(0.1f * Ac), White(0.03f * Ac));
		P.Text(Shown.Label, Font_Row, X0 + 10.0f * Heat + 20.0f * (1.0f - In), Base,
			WithAlpha(bDanger ? Mix(Red, FLinearColor::White, FMath::Lerp(0.35f, 0.7f, Heat)) : FLinearColor::White, Ac * FMath::Lerp(Soft(0.62f), 1.0f, Heat)));

		if (Shown.Kind == Row_Slider)
		{
			const float* Field = SliderField(Settings, Shown.Field);
			const float Value = Field ? FMath::Clamp(*Field, 0.0f, 1.0f) : 0.0f;
			const float TrackX = X1 - 64.0f - SliderWidth + Nudge;
			const FVector2f Tip(TrackX + SliderWidth * Value, CenterY);
			const bool bHeld = DragRow == i;
			Ln(P, TrackX, CenterY, TrackX + SliderWidth, CenterY, 1.0f, White(0.3f * Ac), White(0.3f * Ac));
			for (int32 k = 0; k <= 10; ++k)
			{
				const float TickX = TrackX + SliderWidth * k / 10.0f;
				Ln(P, TickX, CenterY + 5.0f, TickX, CenterY + ((k % 5) ? 8.0f : 11.0f), 1.0f, White(0.28f * Ac), White(0.28f * Ac));
			}
			Ln(P, TrackX, CenterY, Tip.X, CenterY, 2.0f, WithAlpha(Hot, FMath::Lerp(0.45f, 0.7f, Heat) * Ac), WithAlpha(Mix(Hot, HotLt, Heat), FMath::Lerp(0.7f, 1.0f, Heat) * Ac));
			P.Glow(Tip, FMath::Lerp(10.0f, 20.0f, Heat) + (bHeld ? 10.0f : 0.0f), Hot, FMath::Lerp(0.5f, 0.9f, Heat) * Ac);
			P.Diamond(Tip, FMath::Lerp(5.0f, 6.5f, Heat) + (bHeld ? 1.5f : 0.0f), WithAlpha(Mix(HotLt, FLinearColor::White, Heat), Ac), true);
			P.Text(FString::FromInt(FMath::RoundToInt(Value * 100.0f)), Font_Value, X1, Base, White(Ac * FMath::Lerp(0.7f, 1.0f, Heat)), 1.0f);
			AddHit(FVector2f(TrackX - 16.0f, CenterY - 20.0f), FVector2f(TrackX + SliderWidth + 16.0f, CenterY + 20.0f), Hit_Slider, i, TrackX, TrackX + SliderWidth);
		}
		else if (Shown.Kind == Row_Choice)
		{
			const TCHAR* const* Names = nullptr;
			const int32 Options = OptionsOf(Shown.Field, Names);
			const int32* Field = ChoiceField(Settings, Shown.Field);
			const int32 Value = Field ? FMath::Clamp(*Field, 0, Options - 1) : 0;
			const float MidX = X1 - 150.0f + Nudge;
			P.Text(Names[Value], Font_Value, MidX, Base, White(Ac * FMath::Lerp(0.75f, 1.0f, Heat)), 0.5f);
			for (int32 Side = -1; Side <= 1; Side += 2)
			{
				const float ArrowX = MidX + Side * 130.0f;
				const bool bCan = Side < 0 ? Value > 0 : Value < Options - 1;
				const bool bHot = IsHover(Side < 0 ? Hit_Prev : Hit_Next, i);
				const FLinearColor Arrow = White(Ac * (bCan ? (bHot ? 1.0f : FMath::Lerp(0.5f, 0.9f, Heat)) : 0.15f));
				Ln(P, ArrowX + Side * 5.0f, CenterY, ArrowX - Side * 3.0f, CenterY - 7.0f, 1.5f, Arrow, Arrow);
				Ln(P, ArrowX + Side * 5.0f, CenterY, ArrowX - Side * 3.0f, CenterY + 7.0f, 1.5f, Arrow, Arrow);
				AddHit(FVector2f(ArrowX - 22.0f, CenterY - 22.0f), FVector2f(ArrowX + 22.0f, CenterY + 22.0f), Side < 0 ? Hit_Prev : Hit_Next, i);
			}
			for (int32 k = 0; k < Options; ++k)
			{
				const FVector2f Pip(MidX + (k - 0.5f * (Options - 1)) * 14.0f, CenterY + 19.0f);
				if (k == Value)
				{
					P.Glow(Pip, 8.0f, Hot, 0.8f * Ac);
					P.Diamond(Pip, 3.0f, WithAlpha(HotLt, Ac), true);
				}
				else
				{
					P.Diamond(Pip, 2.5f, White(0.3f * Ac), false, 1.0f);
				}
			}
		}
		else if (Shown.Kind == Row_Toggle)
		{
			const bool* Field = ToggleField(Settings, Shown.Field);
			const bool bOn = Field && *Field;
			const float Knob = Smooth(FMath::Clamp(RowAnim[i], 0.0f, 1.0f));
			const float BoxX = X1 - 52.0f;
			const FVector2f KnobAt(FMath::Lerp(X1 - 39.0f, X1 - 13.0f, Knob), CenterY);
			P.Text(bOn ? TEXT("ON") : TEXT("OFF"), Font_Value, BoxX - 16.0f, Base, White(Ac * (bOn ? FMath::Lerp(0.8f, 1.0f, Heat) : 0.45f)), 1.0f);
			P.Box(FVector2f(BoxX, CenterY - 13.0f), FVector2f(52.0f, 26.0f), Mix(Black(0.4f * Ac), WithAlpha(Hot, 0.22f * Ac), Knob), 13.0f,
				Mix(White(0.35f * Ac), WithAlpha(HotLt, 0.95f * Ac), Knob), 1.0f);
			P.Glow(KnobAt, 20.0f, Hot, 0.9f * Ac * Knob);
			P.Disc(KnobAt, 8.0f, WithAlpha(Mix(Srgb(0x788291), FLinearColor::White, Knob), Ac));
		}
		else
		{
			const FLinearColor Warn = WithAlpha(Mix(Red, FLinearColor::White, 0.5f), Ac * FMath::Lerp(0.4f, 1.0f, Heat));
			P.Text(TEXT("HOLD NOTHING BACK"), Font_Label, X1 - 34.0f, Base - 1.0f, Warn, 1.0f);
			Ln(P, X1 - 22.0f, CenterY, X1 - 4.0f, CenterY, 1.5f, Warn, Warn);
			Ln(P, X1 - 10.0f, CenterY - 6.0f, X1 - 4.0f, CenterY, 1.5f, Warn, Warn);
			Ln(P, X1 - 10.0f, CenterY + 6.0f, X1 - 4.0f, CenterY, 1.5f, Warn, Warn);
		}
	}

	// The selected row, large: a dial on the right, and what it does.
	if (CurRow >= 0 && CurRow < Count)
	{
		PaintDial(P, Screen, Rows[CurRow], X1, T, A);
	}

	// What the keys do on this row.
	const int32 Kind = CurRow >= 0 && CurRow < Count ? Rows[CurRow].Kind : -1;
	FPrompt Prompts[4];
	int32 Num = 0;
	if (Kind == Row_Slider || Kind == Row_Choice)
	{
		if (bPad)
		{
			Prompts[Num++] = { TEXT("D-PAD"), TEXT("ADJUST"), false, Hit_None };
		}
		else
		{
			Prompts[Num++] = { TEXT("A"), TEXT(""), false, Hit_None };
			Prompts[Num++] = { TEXT("D"), TEXT("ADJUST"), false, Hit_None };
		}
	}
	else if (Kind == Row_Toggle || Kind == Row_Danger)
	{
		Prompts[Num++] = { bPad ? TEXT("A") : TEXT("ENTER"), Kind == Row_Danger ? TEXT("RESET") : TEXT("SWITCH"), bPad, Hit_Accept };
	}
	else
	{
		Prompts[Num++] = { bPad ? TEXT("D-PAD") : TEXT("A"), bPad ? TEXT("TAB") : TEXT(""), false, Hit_None };
		if (!bPad)
		{
			Prompts[Num++] = { TEXT("D"), TEXT("TAB"), false, Hit_None };
		}
	}
	Prompts[Num++] = { bPad ? TEXT("B") : TEXT("ESC"), TEXT("BACK"), bPad, Hit_Back };
	PaintPrompts(P, Prompts, Num, Edge, Screen.Y - 56.0f, PromptA, 0.0f);
}

void SSparkMenu::PaintDial(FPainter& P, const FVector2f& Screen, const FRow& Shown, float RowsRight, float T, float A) const
{
	FSparkSettings& Settings = FSparkProfile::Get().Settings;
	const bool bDanger = Shown.Kind == Row_Danger;
	const FLinearColor Hot = bDanger ? Srgb(RedRgb) : Light;
	const FLinearColor HotLt = Mix(Hot, FLinearColor::White, 0.45f);
	const FVector2f C(0.5f * (RowsRight + Screen.X - Edge) + 20.0f, RowsTop + 150.0f);
	const float Ac = A * Phase(SelTime, 0.0f, 0.2f) * Phase(T, 0.3f, 0.3f);
	const float R = DialRadius;
	if (Ac <= 0.002f)
	{
		return;
	}

	P.Glow(C, 190.0f, Hot, 0.12f * Ac);
	P.Ring(C, R, 1.0f, White(0.2f * Ac));
	P.Ring(C, R - 14.0f, 1.0f, White(0.08f * Ac));
	for (int32 k = 0; k < 40; ++k)
	{
		const float Angle = k / 40.0f * 2.0f * PI;
		const FVector2f Dir(FMath::Sin(Angle), -FMath::Cos(Angle));
		P.Line(C + Dir * (R + 8.0f), C + Dir * (R + ((k % 5) ? 12.0f : 17.0f)), 1.0f, White(0.25f * Ac), White(0.25f * Ac));
	}

	FString Big;
	FString Small(Shown.Label);
	float BigAlpha = 1.0f;
	if (Shown.Kind == Row_Slider)
	{
		const float* Field = SliderField(Settings, Shown.Field);
		const float Value = Field ? FMath::Clamp(*Field, 0.0f, 1.0f) : 0.0f;
		// The arc sweeps up to the value when the row is picked.
		const float Sweep = Value * EaseOut(Phase(SelTime, 0.0f, 0.4f));
		const float Angle = Sweep * 2.0f * PI;
		const FVector2f Tip = C + FVector2f(FMath::Sin(Angle), -FMath::Cos(Angle)) * R;
		P.Ring(C, R, 3.0f, WithAlpha(HotLt, Ac), 0.0f, Sweep);
		P.Glow(Tip, 22.0f, Hot, Ac);
		P.Disc(Tip, 3.5f, White(Ac));
		// Nothing is OFF and everything is MAX; in between, the number.
		const int32 Percent = FMath::RoundToInt(Value * 100.0f);
		Big = Percent <= 0 ? FString(TEXT("OFF")) : (Percent >= 100 ? FString(TEXT("MAX")) : FString::FromInt(Percent));
		BigAlpha = Percent <= 0 ? 0.45f : 1.0f;
	}
	else if (Shown.Kind == Row_Choice)
	{
		const TCHAR* const* Names = nullptr;
		const int32 Options = OptionsOf(Shown.Field, Names);
		const int32* Field = ChoiceField(Settings, Shown.Field);
		const int32 Value = Field ? FMath::Clamp(*Field, 0, Options - 1) : 0;
		for (int32 k = 0; k < Options; ++k)
		{
			const FLinearColor Segment = k <= Value ? WithAlpha(HotLt, (k == Value ? 1.0f : 0.55f) * Ac) : White(0.25f * Ac);
			P.Ring(C, R, k == Value ? 3.0f : 1.5f, Segment, static_cast<float>(k) / Options + 0.012f, static_cast<float>(k + 1) / Options - 0.012f);
		}
		P.Text(Names[Value], Font_Row, C.X, C.Y + 0.5f * CapHeight(12.0f), White(Ac), 0.5f);
		Small = FString::Printf(TEXT("%d OF %d"), Value + 1, Options);
	}
	else if (Shown.Kind == Row_Toggle)
	{
		const bool* Field = ToggleField(Settings, Shown.Field);
		const bool bOn = Field && *Field;
		if (bOn)
		{
			P.Ring(C, R, 3.0f, WithAlpha(HotLt, Ac));
			P.Glow(C, 120.0f, Hot, 0.2f * Ac);
		}
		Big = bOn ? TEXT("ON") : TEXT("OFF");
		BigAlpha = bOn ? 1.0f : 0.45f;
	}
	else
	{
		const float Pulse = 0.5f + 0.5f * FMath::Sin(MenuTime * 4.0f);
		P.Ring(C, R, 3.0f, WithAlpha(HotLt, Ac * (0.6f + 0.4f * Pulse)));
		Big = TEXT("!");
		Small = TEXT("NO WAY BACK");
	}
	if (!Big.IsEmpty())
	{
		// Numbers in the large face; words in the tracked one, which still fits the ring.
		const bool bWord = Shown.Kind == Row_Toggle || Big.Len() > 2;
		const EFont Face = bWord ? Font_Moment : Font_Hero;
		P.Text(Big, Face, C.X, C.Y + 0.5f * CapHeight(bWord ? 50.0f : 92.0f), White(Ac * BigAlpha), 0.5f);
	}
	P.Text(Small, Font_Kicker, C.X, C.Y + R + 58.0f, WithAlpha(HotLt, Ac), 0.5f);
	Paragraph(P, Shown.Line, Font_Body, C.X, C.Y + R + 96.0f, FMath::Min(380.0f, Screen.X - Edge - RowsRight - 40.0f), 24.0f, Ink(0.72f, Ac), 0.5f);
}

void SSparkMenu::PaintControls(FPainter& P, const FVector2f& Screen, float T, float A) const
{
	// The controls, from the table in the README: what, the keys, the pad, and a word where one helps.
	struct FControl
	{
		const TCHAR* What;
		const TCHAR* Note;
		const TCHAR* Keys[4];
		const TCHAR* Pad;
	};
	static const FControl Controls[] = {
		{ TEXT("MOVE"), nullptr, { TEXT("A"), TEXT("D"), nullptr, nullptr }, TEXT("L STICK") },
		{ TEXT("AIM"), nullptr, { TEXT("MOUSE"), nullptr, nullptr, nullptr }, TEXT("R STICK") },
		{ TEXT("FIRE"), TEXT("Hold."), { TEXT("LMB"), nullptr, nullptr, nullptr }, TEXT("RT") },
		{ TEXT("BLADE"), nullptr, { TEXT("RMB"), nullptr, nullptr, nullptr }, TEXT("RB") },
		{ TEXT("JUMP"), TEXT("Again in the air. Hold to glide."), { TEXT("SPACE"), nullptr, nullptr, nullptr }, TEXT("A") },
		{ TEXT("DASH"), TEXT("Eight directions. Down in the air is a slam."), { TEXT("SHIFT"), nullptr, nullptr, nullptr }, TEXT("LT") },
		{ TEXT("GRAPPLE"), TEXT("Toward the aim."), { TEXT("Q"), TEXT("MMB"), nullptr, nullptr }, TEXT("LB") },
		{ TEXT("SLIDE"), TEXT("While running."), { TEXT("S"), TEXT("CTRL"), nullptr, nullptr }, TEXT("L DOWN") },
		{ TEXT("SWITCH LIGHT"), nullptr, { TEXT("E"), nullptr, nullptr, nullptr }, TEXT("Y") },
		{ TEXT("NOVA"), nullptr, { TEXT("F"), nullptr, nullptr, nullptr }, TEXT("X") },
		{ TEXT("OVERDRIVE"), nullptr, { TEXT("R"), nullptr, nullptr, nullptr }, TEXT("B") },
		{ TEXT("SWARM"), nullptr, { TEXT("C"), nullptr, nullptr, nullptr }, TEXT("R3") },
		{ TEXT("WEAPONS"), nullptr, { TEXT("1"), TEXT("2"), TEXT("3"), TEXT("WHEEL") }, TEXT("D-PAD") },
		{ TEXT("RESTART LEVEL"), nullptr, { TEXT("F5"), nullptr, nullptr, nullptr }, TEXT("VIEW") },
		{ TEXT("PAUSE"), nullptr, { TEXT("ESC"), nullptr, nullptr, nullptr }, TEXT("MENU") },
	};
	const float Top = 304.0f;
	const float Pitch = 43.0f;
	const float KeysX = Edge + FMath::Min(520.0f, Screen.X * 0.3f);
	const float PadX = KeysX + FMath::Min(420.0f, Screen.X * 0.24f);
	const float Right = FMath::Min(Screen.X - Edge, PadX + 520.0f);
	const float HeadA = A * Phase(T, 0.14f, 0.3f);
	const bool bNotes = Screen.X > 1700.0f;
	P.Text(TEXT("KEYBOARD AND MOUSE"), Font_Label, KeysX, Top - 34.0f, WithAlpha(Lit(), HeadA));
	P.Text(TEXT("GAMEPAD"), Font_Label, PadX, Top - 34.0f, WithAlpha(Lit(), HeadA));
	const int32 NumControls = static_cast<int32>(UE_ARRAY_COUNT(Controls));
	for (int32 i = 0; i < NumControls; ++i)
	{
		const FControl& Control = Controls[i];
		const float Ac = A * EaseOut(Phase(T, 0.14f + i * 0.02f, 0.3f));
		const float CenterY = Top + i * Pitch;
		Ln(P, Edge, CenterY - 0.5f * Pitch, Right, CenterY - 0.5f * Pitch, 1.0f, White(0.12f * Ac), White(0.03f * Ac));
		P.Text(Control.What, Font_Row, Edge, CenterY + 0.5f * CapHeight(12.0f), White(0.92f * Ac));
		if (Control.Note && bNotes)
		{
			P.Text(Control.Note, Font_Body, PadX + 150.0f, CenterY + 0.5f * CapHeight(12.5f), Ink(0.5f, Ac));
		}
		float Pen = KeysX;
		for (const TCHAR* KeyLabel : Control.Keys)
		{
			if (KeyLabel)
			{
				Key(P, KeyLabel, Pen, CenterY, false, Ac);
				Pen += KeyWidth(P, KeyLabel, false) + 6.0f;
			}
		}
		Key(P, Control.Pad, PadX, CenterY, FCString::Strlen(Control.Pad) <= 2, Ac);
	}
}

void SSparkMenu::PaintPause(FPainter& P, const FVector2f& Screen, float T, float A) const
{
	static const TCHAR* const Labels[4] = { TEXT("RESUME"), TEXT("RESTART LEVEL"), TEXT("SETTINGS"), TEXT("QUIT TO MENU") };
	static const TCHAR* const Lines[4] = {
		TEXT("Back into the noise."),
		TEXT("From the top. Faster this time."),
		TEXT("Sound, picture, and how hard the world kicks."),
		TEXT("Walk away. This run is scrap."),
	};
	const FLinearColor Lt = Lit();
	const float CenterX = 0.5f * Screen.X;
	const float Base = 352.0f;
	const float In = EaseOut(Phase(T, 0.0f, 0.3f));

	// The frozen fight sinks: the sheet (already down), a pool of dark behind the words, darker bands
	// above and below, the corners gone. No blur to be had here, so contrast does the work.
	{
		const float Sink = A * Phase(T, 0.0f, 0.2f);
		P.Glow(FVector2f(CenterX, 0.5f * Screen.Y - 20.0f), 760.0f, 470.0f, FLinearColor::Black, 0.7f * Sink);
		Sheet(P, -2.0f, -2.0f, Screen.X + 4.0f, 302.0f, Black(0.55f * Sink), Black(0.0f), true);
		Sheet(P, -2.0f, Screen.Y - 300.0f, Screen.X + 4.0f, 302.0f, Black(0.0f), Black(0.55f * Sink), true);
		P.Vignette(Screen, FLinearColor::Black, 0.7f * Sink, 0.3f);
		PaintFrame(P, Screen, A);
	}

	const TConstArrayView<FSparkLevelInfo> Levels = SparkData::Levels();
	const int32 Level = FSparkFlow::Level();
	P.Glow(FVector2f(CenterX, Base - 30.0f), 520.0f, 200.0f, Light, 0.1f * A);
	if (Level >= 0 && Level < Levels.Num())
	{
		P.Text(FString::Printf(TEXT("LEVEL %02d  /  %s"), Level + 1, Levels[Level].Name), Font_Kicker, CenterX, Base - 92.0f, WithAlpha(Lt, A * Phase(T, 0.1f, 0.25f)), 0.5f);
	}
	P.Text(TEXT("PAUSED"), Font_Moment, CenterX, Base, White(A * In), 0.5f, 30.0f * FMath::Square(1.0f - In) + 14.0f * (1.0f - A));
	const FVector2f Mid(CenterX, Base + 34.0f);
	P.FadeLine(Mid, 300.0f * In, 1.0f, White(0.75f * A));
	P.Glow(Mid, 16.0f, Light, 0.9f * A);
	P.Spark(Mid, 6.0f, White(A), MenuTime * 0.35f);

	for (int32 i = 0; i < 4; ++i)
	{
		const float Ac = A * EaseOut(Phase(T, 0.08f + i * 0.045f, 0.3f));
		const float Heat = Smooth(HeatOf[i]);
		const float Y = Base + 128.0f + i * ItemPitch;
		const float CenterY = Y - 0.5f * CapHeight(28.0f);
		const float Spread = 2.5f * Heat + 8.0f * (1.0f - A);
		const float Half = 0.5f * P.Measure(Labels[i], Font_Item, Spread) + 34.0f;
		AddHit(FVector2f(CenterX - 330.0f, CenterY - 0.5f * ItemPitch), FVector2f(CenterX + 330.0f, CenterY + 0.5f * ItemPitch), Hit_Item, i);
		if (Heat > 0.002f)
		{
			// Two lines open outward from the word, a spark at each end of it.
			const float Hot = Heat * Ac;
			const float Reach = 150.0f * Heat + 40.0f * PressFlash;
			P.Glow(FVector2f(CenterX, CenterY), Half + 150.0f, 44.0f, Light, (0.3f + 0.3f * PressFlash) * Hot);
			Ln(P, CenterX - Half - Reach, CenterY, CenterX - Half, CenterY, 1.0f, WithAlpha(Lt, 0.0f), WithAlpha(Lt, Hot));
			Ln(P, CenterX + Half, CenterY, CenterX + Half + Reach, CenterY, 1.0f, WithAlpha(Lt, Hot), WithAlpha(Lt, 0.0f));
			P.Glow(FVector2f(CenterX - Half, CenterY), 16.0f, Light, 0.9f * Hot);
			P.Glow(FVector2f(CenterX + Half, CenterY), 16.0f, Light, 0.9f * Hot);
			P.Spark(FVector2f(CenterX - Half, CenterY), 8.0f, White(Hot), MenuTime * 0.9f);
			P.Spark(FVector2f(CenterX + Half, CenterY), 8.0f, White(Hot), -MenuTime * 0.9f);
			if (Heat > 0.5f && SelTime < PingTime)
			{
				const float Ping = SelTime / PingTime;
				P.Ring(FVector2f(CenterX - Half, CenterY), 8.0f + 24.0f * EaseOut(Ping), 1.2f, WithAlpha(Lt, Hot * (1.0f - Ping)));
				P.Ring(FVector2f(CenterX + Half, CenterY), 8.0f + 24.0f * EaseOut(Ping), 1.2f, WithAlpha(Lt, Hot * (1.0f - Ping)));
			}
		}
		P.Text(Labels[i], Font_Item, CenterX, Y, White(Ac * FMath::Lerp(Soft(0.5f), 1.0f, Heat)), 0.5f, Spread);
	}
	const int32 Sel = FMath::Clamp(SelPause, 0, 3);
	P.Text(Lines[Sel], Font_Body, CenterX, Base + 128.0f + 4.0f * ItemPitch + 18.0f, Ink(0.74f, A * Phase(SelTime, 0.0f, 0.2f) * Phase(T, 0.4f, 0.3f)), 0.5f);
	PaintBackPrompts(P, CenterX, Screen.Y - 72.0f, A * Phase(T, 0.4f, 0.3f), 0.5f, TEXT("SELECT"));
}

void SSparkMenu::PaintAsk(FPainter& P, const FVector2f& Screen) const
{
	// The question before anything is scrapped. It owns the pointer while it is up.
	static const TCHAR* const Buttons[2] = { TEXT("KEEP MY SAVE"), TEXT("SCRAP IT") };
	Hits.Reset();
	const FLinearColor Red = Srgb(RedRgb);
	const float In = EaseOut(Phase(AskTime, 0.0f, 0.25f));
	const FVector2f C(0.5f * Screen.X, 0.5f * Screen.Y - 20.0f);
	const float HalfWidth = 400.0f * In;
	const float HalfHeight = 170.0f;
	P.Box(FVector2f::ZeroVector, Screen, Black(0.78f * In), 0.0f);
	P.Glow(C, 700.0f, 300.0f, Red, 0.12f * In);
	P.Box(C - FVector2f(HalfWidth, HalfHeight), FVector2f(2.0f * HalfWidth, 2.0f * HalfHeight), Srgb(0x0A080A, 0.985f * In), 12.0f, WithAlpha(Mix(Red, FLinearColor::White, 0.3f), 0.6f * In), 1.0f);
	Ln(P, C.X - HalfWidth + 12.0f, C.Y - HalfHeight, C.X + HalfWidth - 12.0f, C.Y - HalfHeight, 2.0f, WithAlpha(Mix(Red, FLinearColor::White, 0.4f), In), WithAlpha(Mix(Red, FLinearColor::White, 0.4f), In));

	const float TextA = Phase(AskTime, 0.12f, 0.25f);
	P.Text(TEXT("NO WAY BACK"), Font_Kicker, C.X, C.Y - 98.0f, WithAlpha(Mix(Red, FLinearColor::White, 0.45f), TextA), 0.5f);
	P.Text(Asking == Ask_Reset ? TEXT("RESET PROGRESS?") : TEXT("START OVER?"), Font_Rating, C.X, C.Y - 44.0f, White(TextA), 0.5f, 10.0f * (1.0f - EaseOut(TextA)));
	P.Text(TEXT("Every augment, every lumen, every best time: scrap."), Font_Body, C.X, C.Y + 2.0f, Ink(0.74f, TextA), 0.5f);
	for (int32 i = 0; i < 2; ++i)
	{
		const float Heat = Smooth(AskHeat[i]);
		const FVector2f Mid(C.X + (i ? 170.0f : -170.0f), C.Y + 86.0f);
		const FLinearColor Color = i ? Red : Light;
		const FLinearColor Lt = Mix(Color, FLinearColor::White, 0.45f);
		P.Glow(Mid, 200.0f, 60.0f, Color, 0.4f * Heat * TextA);
		P.Box(Mid - FVector2f(150.0f, 27.0f), FVector2f(300.0f, 54.0f), WithAlpha(Color, 0.24f * Heat * TextA), 27.0f,
			WithAlpha(Mix(FLinearColor::White, Lt, Heat), FMath::Lerp(0.28f, 1.0f, Heat) * TextA), 1.0f + 0.5f * Heat);
		P.Text(Buttons[i], Font_Row, Mid.X, Mid.Y + 0.5f * CapHeight(12.0f), White(TextA * FMath::Lerp(Soft(0.55f), 1.0f, Heat)), 0.5f);
		AddHit(Mid - FVector2f(150.0f, 27.0f), Mid + FVector2f(150.0f, 27.0f), Hit_Ask, i);
	}
}
