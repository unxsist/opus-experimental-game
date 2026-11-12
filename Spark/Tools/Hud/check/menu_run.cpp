// Runs SSparkMenu against the stub engine: every screen, every input, the tour, under the sanitizers.
#include <cassert>
#include <cstdlib>
#include <set>
#include <string>
#include "CoreMinimal.h"
#define private public
#include "SSparkMenu.cpp"
#undef private

// ---- stub engine state ----
#define K(Name, Id) const FKey EKeys::Name{ Id };
K(Up, 1) K(Down, 2) K(Left, 3) K(Right, 4) K(W, 5) K(A, 6) K(S, 7) K(D, 8) K(Q, 9) K(E, 10) K(Enter, 11) K(SpaceBar, 12) K(Escape, 13) K(BackSpace, 14) K(Tab, 15) K(PageUp, 16) K(PageDown, 17)
K(LeftMouseButton, 20) K(RightMouseButton, 21)
K(Gamepad_DPad_Up, 100) K(Gamepad_DPad_Down, 101) K(Gamepad_DPad_Left, 102) K(Gamepad_DPad_Right, 103) K(Gamepad_LeftStick_Up, 104) K(Gamepad_LeftStick_Down, 105) K(Gamepad_LeftStick_Left, 106) K(Gamepad_LeftStick_Right, 107)
K(Gamepad_FaceButton_Bottom, 108) K(Gamepad_FaceButton_Right, 109) K(Gamepad_LeftShoulder, 110) K(Gamepad_RightShoulder, 111) K(Gamepad_Special_Right, 112) K(Gamepad_LeftX, 113) K(Gamepad_LeftY, 114)

static ESparkScreen GScreen = ESparkScreen::Title;
static ESparkScreen GBefore = ESparkScreen::MainMenu;
static int GCues[16] = {};
static int GApplied = 0, GSaved = 0, GPlayed = -1, GQuit = 0, GNewGame = 0, GResets = 0;
ESparkScreen FSparkFlow::Screen() { return GScreen; }
bool FSparkFlow::IsHub() { return GScreen != ESparkScreen::Pause; }
int32 FSparkFlow::Level() { return 1; }
void FSparkFlow::Cue(ECue Which) { ++GCues[(int)Which]; }
void FSparkFlow::Show(ESparkScreen To) { if (To == GScreen) return; if (To == ESparkScreen::Settings) GBefore = GScreen; GScreen = To; Cue(ECue::Open); }
void FSparkFlow::Back()
{
	Cue(ECue::Back);
	switch (GScreen)
	{
	case ESparkScreen::Settings: ++GSaved; Show(GBefore); break;
	case ESparkScreen::Pause: Resume(); break;
	case ESparkScreen::MainMenu: Show(ESparkScreen::Title); break;
	case ESparkScreen::LevelSelect: case ESparkScreen::Workbench: case ESparkScreen::Intro: Show(ESparkScreen::MainMenu); break;
	default: break;
	}
}
void FSparkFlow::Continue() { PlayLevel(FSparkProfile::Get().LevelsCleared); }
void FSparkFlow::NewGame() { ++GNewGame; FSparkProfile::Get().ResetProgress(); PlayLevel(0); }
void FSparkFlow::PlayLevel(int32 LevelIndex) { GPlayed = LevelIndex; Show(ESparkScreen::Intro); }
void FSparkFlow::Resume() { Show(ESparkScreen::None); }
void FSparkFlow::RestartLevel() { Show(ESparkScreen::None); }
void FSparkFlow::ToHub(ESparkScreen Open) { Show(Open); }
void FSparkFlow::QuitGame() { ++GQuit; }
void FSparkFlow::ApplySettings() { ++GApplied; }

FSparkProfile& FSparkProfile::Get() { static FSparkProfile P; return P; }
void FSparkProfile::ResetProgress() { ++GResets; LevelsCleared = 0; Lumen = 0; Owned.Reset(); Owned.Add(FName("core_pilot")); Owned.Add(FName("emit_pulse")); }
static const FSparkLevelInfo GLevels[] = { { u"THE SUMP", u"Where dead machines are thrown. You woke up here.", u"sump" }, { u"THE GLASSHOUSE", u"The machine's garden. It kept growing after the lights went out.", u"glasshouse" },
	{ u"THE DATA CORE", u"Every thought the machine ever had. Still running. Still angry.", u"datacore" }, { u"THE CLEANROOM", u"White. Silent. Guarded.", u"cleanroom" } };
static FSparkAugment GAugments[12];
TConstArrayView<FSparkLevelInfo> SparkData::Levels() { return TConstArrayView<FSparkLevelInfo>{ GLevels, 4 }; }
static TConstArrayView<FSparkAugment> GDumpAugments;   // menu_dump.cpp swaps in the save the mock shows
TConstArrayView<FSparkAugment> SparkData::Augments() { return GDumpAugments.Num() > 0 ? GDumpAugments : TConstArrayView<FSparkAugment>{ GAugments, 12 }; }

// ---- driving the widget ----
static FGeometry Geo;
static FSlateWindowElementList Elements;
static void Frame(SSparkMenu& M, int N = 1)
{
	for (int i = 0; i < N; ++i)
	{
		++GFrameCounter;
		M.Tick(Geo, 0.0, 0.016f);
		M.OnPaint(FPaintArgs(), Geo, FSlateRect(), Elements, 0, FWidgetStyle(), true);
	}
}
static void Press(SSparkMenu& M, const FKey& Key, bool bRepeat = false) { FKeyEvent E; E.K = Key; E.bRep = bRepeat; M.OnKeyDown(Geo, E); }
static void Stick(SSparkMenu& M, float X, float Y) { FAnalogInputEvent E; E.K = EKeys::Gamepad_LeftX; E.V = X; M.OnAnalogValueChanged(Geo, E); E.K = EKeys::Gamepad_LeftY; E.V = Y; M.OnAnalogValueChanged(Geo, E); }
static void Move(SSparkMenu& M, float X, float Y) { FPointerEvent E; E.Pos = FVector2f(X, Y); M.OnMouseMove(Geo, E); }
static void Click(SSparkMenu& M, float X, float Y, const FKey& Button = EKeys::LeftMouseButton) { FPointerEvent E; E.Pos = FVector2f(X, Y); E.B = Button; Move(M, X, Y); M.OnMouseButtonDown(Geo, E); M.OnMouseButtonUp(Geo, E); }
static void Wheel(SSparkMenu& M, float Delta) { FPointerEvent E; E.Wheel = Delta; E.Pos = M.LastMouse; M.OnMouseWheel(Geo, E); }
#define CHECK(Cond) do { if (!(Cond)) { std::printf("FAILED line %d: %s\n", __LINE__, #Cond); ++Failures; } } while (0)
static int Failures = 0;
static const SSparkMenu::FHit* FindHit(const SSparkMenu& M, int Kind, int Index) { for (const auto& H : M.Hits) if (H.Kind == Kind && H.Index == Index) return &H; return nullptr; }
static FVector2f Mid(const SSparkMenu::FHit& H) { return (H.Min + H.Max) * 0.5f; }

static void Seed()
{
	FSparkProfile& P = FSparkProfile::Get();
	P.LevelsCleared = 2; P.Lumen = 1240; P.Owned.Reset();
	static const char* Ids[12] = { "a0", "a1", "a2", "a3", "a4", "a5", "a6", "a7", "a8", "a9", "a10", "a11" };
	for (int i = 0; i < 12; ++i) { GAugments[i].Id = FName(Ids[i]); GAugments[i].Level = i < 2 ? 0 : 1 + (i % 4); if (i < 5) P.Owned.Add(FName(Ids[i])); }
	P.BestTime.Reset(); P.BestScore.Reset();
	for (int i = 0; i < 4; ++i) { P.BestTime.Add(i < 2 ? 83.4f + i * 40 : 0.0f); P.BestScore.Add(i < 2 ? 152800 - i * 50000 : 0); }
	P.Settings = FSparkSettings();
}

int main()
{
	Seed();
	// ---- keyboard: title, main menu, levels ----
	{
		SSparkMenu M; M.Construct(SSparkMenu::FArguments());
		GScreen = ESparkScreen::Title;
		Frame(M, 120);
		CHECK(M.ShownScreen == ESparkScreen::Title);
		Press(M, EKeys::D);                                   // any key
		CHECK(GScreen == ESparkScreen::MainMenu);
		Frame(M, 5); CHECK(M.Leaving > 0.0f && M.ShownScreen == ESparkScreen::Title);
		Press(M, EKeys::Down);                                // swallowed between screens
		Frame(M, 60); CHECK(M.ShownScreen == ESparkScreen::MainMenu && M.SelMain == 0 && M.HeatOf[0] > 0.99f);
		for (int i = 0; i < 6; ++i) { Press(M, EKeys::S); Frame(M, 3); }
		CHECK(M.SelMain == 0);                                // six items, wraps
		Press(M, EKeys::Up); CHECK(M.SelMain == 5);
		Press(M, EKeys::Enter); CHECK(GQuit == 1);
		Press(M, EKeys::Down); Press(M, EKeys::Down); Press(M, EKeys::Down); CHECK(M.SelMain == 2);
		Press(M, EKeys::Enter, true); CHECK(GScreen == ESparkScreen::MainMenu);   // a held key does not press
		Press(M, EKeys::SpaceBar); CHECK(GScreen == ESparkScreen::LevelSelect);
		Frame(M, 60); CHECK(M.ShownScreen == ESparkScreen::LevelSelect && M.SelLevel == 2 && M.Dimmed > 0.87f);
		Press(M, EKeys::Right); Press(M, EKeys::Right); CHECK(M.SelLevel == 3);
		const int Denied = GCues[(int)FSparkFlow::ECue::Deny];
		Press(M, EKeys::Enter); CHECK(GCues[(int)FSparkFlow::ECue::Deny] == Denied + 1 && GScreen == ESparkScreen::LevelSelect);
		Frame(M, 30);
		Press(M, EKeys::Escape); Frame(M, 60); CHECK(M.ShownScreen == ESparkScreen::MainMenu && M.SelMain == 2 && M.Dimmed < 0.01f);
		Press(M, EKeys::Down); Press(M, EKeys::Down);          // settings
		Press(M, EKeys::Enter); Frame(M, 60); CHECK(M.ShownScreen == ESparkScreen::Settings && M.CurTab == 0 && M.CurRow == 0);

		// ---- settings by keyboard ----
		FSparkSettings& S = FSparkProfile::Get().Settings;
		for (int i = 0; i < 30; ++i) Press(M, EKeys::Left, i > 0);
		CHECK(S.MasterVolume == 0.0f);
		for (int i = 0; i < 7; ++i) Press(M, EKeys::D);
		CHECK(std::fabs(S.MasterVolume - 0.35f) < 0.001f && GApplied > 0);
		Press(M, EKeys::Up); CHECK(M.CurRow == -1);            // the tab bar
		Press(M, EKeys::Right); Frame(M, 10); CHECK(M.CurTab == 1 && M.CurRow == -1);
		Press(M, EKeys::Down); CHECK(M.CurRow == 0);
		Press(M, EKeys::Right); CHECK(S.WindowMode == 2); Press(M, EKeys::Right); CHECK(S.WindowMode == 2);
		Press(M, EKeys::Enter); CHECK(S.WindowMode == 0);
		Press(M, EKeys::Down); Press(M, EKeys::Down); Press(M, EKeys::Enter); CHECK(!S.bVSync);
		Press(M, EKeys::Right); CHECK(S.bVSync);
		Press(M, EKeys::E); Frame(M, 10); CHECK(M.CurTab == 2 && M.CurRow == 0);
		Press(M, EKeys::Down); Press(M, EKeys::Down); Press(M, EKeys::Down); Press(M, EKeys::Down); CHECK(M.CurRow == 3);
		Press(M, EKeys::Enter); Frame(M, 30); CHECK(M.Asking == SSparkMenu::Ask_Reset && M.AskSel == 0);
		Press(M, EKeys::Enter); CHECK(M.Asking == SSparkMenu::Ask_None && GResets == 0);   // "keep" is the default
		Press(M, EKeys::Enter); Press(M, EKeys::Right); Frame(M, 20); Press(M, EKeys::Escape); CHECK(M.Asking == SSparkMenu::Ask_None && GResets == 0 && GScreen == ESparkScreen::Settings);
		Press(M, EKeys::Enter); Press(M, EKeys::D); Press(M, EKeys::Enter); CHECK(GResets == 1 && GScreen == ESparkScreen::Settings);
		Press(M, EKeys::E); Frame(M, 20); CHECK(M.CurTab == 3 && M.CurRow == -1);
		Press(M, EKeys::Down); CHECK(M.CurRow == -1);
		Press(M, EKeys::E); Frame(M, 5); CHECK(M.CurTab == 0);
		Press(M, EKeys::Q); Press(M, EKeys::Q); CHECK(M.CurTab == 2);
		Press(M, EKeys::Escape); CHECK(GSaved == 1 && GScreen == ESparkScreen::MainMenu);
		Frame(M, 60); CHECK(M.ShownScreen == ESparkScreen::MainMenu);
		int32 Items[SSparkMenu::Main_Num]; CHECK(M.MainItems(Items) == 5 && M.SelMain <= 4);   // no save any more: no CONTINUE
		Press(M, EKeys::Escape); Frame(M, 60); CHECK(M.ShownScreen == ESparkScreen::Title);
		Seed();
	}
	// ---- gamepad: pause, settings from pause, and back ----
	{
		SSparkMenu M; M.Construct(SSparkMenu::FArguments());
		GScreen = ESparkScreen::None; Frame(M, 30); CHECK(M.Hits.Num() == 0);
		GScreen = ESparkScreen::Pause; GFrameCounter += 500; Frame(M, 60);
		CHECK(M.ShownScreen == ESparkScreen::Pause && M.SelPause == 0 && M.bPad == false);
		Press(M, EKeys::Gamepad_DPad_Down); CHECK(M.SelPause == 1 && M.bPad);
		// The stick: one push is one step (the direction keys some devices also send do nothing), held it repeats, let go it stops.
		Stick(M, 0.1f, -0.9f); Press(M, EKeys::Gamepad_LeftStick_Down); Frame(M, 3); CHECK(M.SelPause == 2);
		Frame(M, 15); CHECK(M.SelPause == 2);
		Frame(M, 30); CHECK(M.SelPause != 2);
		Stick(M, 0.0f, -0.4f); Frame(M, 2); const int32 Held = M.SelPause; Frame(M, 9); CHECK(M.SelPause != Held);   // still past the release point: it keeps repeating
		Stick(M, 0.0f, 0.0f); Frame(M, 2); const int32 Rest = M.SelPause; Frame(M, 60); CHECK(M.SelPause == Rest);
		while (M.SelPause != 2) { Stick(M, 0.0f, 1.0f); Frame(M, 2); Stick(M, 0.0f, 0.0f); Frame(M, 2); }
		Press(M, EKeys::Gamepad_FaceButton_Bottom); Frame(M, 60); CHECK(M.ShownScreen == ESparkScreen::Settings && M.Dimmed > 0.8f);
		Press(M, EKeys::Gamepad_RightShoulder); Press(M, EKeys::Gamepad_RightShoulder); Frame(M, 10); CHECK(M.CurTab == 2);
		Press(M, EKeys::Gamepad_LeftShoulder); CHECK(M.CurTab == 1);
		Press(M, EKeys::Gamepad_FaceButton_Right); Frame(M, 60); CHECK(M.ShownScreen == ESparkScreen::Pause && M.SelPause == 2);
		Press(M, EKeys::Gamepad_Special_Right); CHECK(GScreen == ESparkScreen::None);
		Frame(M, 60); CHECK(M.ShownScreen == ESparkScreen::None);
		GScreen = ESparkScreen::Pause; Frame(M, 60); CHECK(M.ShownScreen == ESparkScreen::Pause && M.SelPause == 0);
		Press(M, EKeys::Gamepad_DPad_Up); Press(M, EKeys::Gamepad_FaceButton_Bottom); CHECK(GScreen == ESparkScreen::MainMenu);   // quit to menu
	}
	// ---- mouse alone ----
	{
		SSparkMenu M; M.Construct(SSparkMenu::FArguments());
		GScreen = ESparkScreen::Title; Frame(M, 100);
		Click(M, 300, 300); CHECK(GScreen == ESparkScreen::MainMenu);
		Frame(M, 60);
		const SSparkMenu::FHit* H = FindHit(M, SSparkMenu::Hit_Item, 4); CHECK(H != nullptr);
		Move(M, Mid(*H).X, Mid(*H).Y); CHECK(M.SelMain == 4);
		Wheel(M, -1.0f); CHECK(M.SelMain == 5); Wheel(M, 1.0f); CHECK(M.SelMain == 4);
		Click(M, Mid(*H).X, Mid(*H).Y); Frame(M, 60); CHECK(M.ShownScreen == ESparkScreen::Settings);
		H = FindHit(M, SSparkMenu::Hit_Slider, 1); CHECK(H != nullptr);
		{
			FPointerEvent E; E.B = EKeys::LeftMouseButton; E.Pos = FVector2f(H->TrackFrom + 0.25f * (H->TrackTo - H->TrackFrom), Mid(*H).Y);
			Move(M, E.Pos.X, E.Pos.Y); M.OnMouseButtonDown(Geo, E); CHECK(M.DragRow == 1 && std::fabs(FSparkProfile::Get().Settings.MusicVolume - 0.25f) < 0.011f);
			Frame(M, 2); Move(M, H->TrackTo + 500.0f, 20.0f); CHECK(FSparkProfile::Get().Settings.MusicVolume == 1.0f);
			Move(M, H->TrackFrom + 0.5f * (H->TrackTo - H->TrackFrom), 900.0f); CHECK(std::fabs(FSparkProfile::Get().Settings.MusicVolume - 0.5f) < 0.011f);
			M.OnMouseButtonUp(Geo, E); CHECK(M.DragRow == -1);
		}
		Frame(M, 2); H = FindHit(M, SSparkMenu::Hit_Slider, 2); Move(M, Mid(*H).X, Mid(*H).Y); Wheel(M, -1.0f); CHECK(std::fabs(FSparkProfile::Get().Settings.SfxVolume - 0.95f) < 0.001f);
		H = FindHit(M, SSparkMenu::Hit_Tab, 1); Click(M, Mid(*H).X, Mid(*H).Y); Frame(M, 20); CHECK(M.CurTab == 1);
		H = FindHit(M, SSparkMenu::Hit_Prev, 1); CHECK(H != nullptr); Click(M, Mid(*H).X, Mid(*H).Y); CHECK(FSparkProfile::Get().Settings.Quality == 2);
		H = FindHit(M, SSparkMenu::Hit_Next, 1); Click(M, Mid(*H).X, Mid(*H).Y); Click(M, Mid(*H).X, Mid(*H).Y); CHECK(FSparkProfile::Get().Settings.Quality == 3);
		H = FindHit(M, SSparkMenu::Hit_Item, 3); Click(M, H->Min.X + 60.0f, Mid(*H).Y); CHECK(FSparkProfile::Get().Settings.bHighContrast);
		H = FindHit(M, SSparkMenu::Hit_Tab, 3); Click(M, Mid(*H).X, Mid(*H).Y); Frame(M, 20); CHECK(M.CurTab == 3);
		H = FindHit(M, SSparkMenu::Hit_Back, 0); CHECK(H != nullptr); Click(M, Mid(*H).X, Mid(*H).Y); Frame(M, 60); CHECK(M.ShownScreen == ESparkScreen::MainMenu);
		H = FindHit(M, SSparkMenu::Hit_Item, 1); Click(M, Mid(*H).X, Mid(*H).Y); Frame(M, 30); CHECK(M.Asking == SSparkMenu::Ask_NewGame);   // new game, with a save
		CHECK(FindHit(M, SSparkMenu::Hit_Item, 0) == nullptr);                                                                      // the question owns the pointer
		H = FindHit(M, SSparkMenu::Hit_Ask, 0); Click(M, Mid(*H).X, Mid(*H).Y); CHECK(M.Asking == SSparkMenu::Ask_None && GNewGame == 0);
		Frame(M, 5); H = FindHit(M, SSparkMenu::Hit_Item, 2); Click(M, Mid(*H).X, Mid(*H).Y); Frame(M, 60); CHECK(M.ShownScreen == ESparkScreen::LevelSelect);
		H = FindHit(M, SSparkMenu::Hit_Item, 1); Move(M, Mid(*H).X, Mid(*H).Y); CHECK(M.SelLevel == 1);
		Click(M, 5, 5, EKeys::RightMouseButton); Frame(M, 60); CHECK(M.ShownScreen == ESparkScreen::MainMenu);
		Frame(M, 5); H = FindHit(M, SSparkMenu::Hit_Item, 2); Click(M, Mid(*H).X, Mid(*H).Y); Frame(M, 60);
		H = FindHit(M, SSparkMenu::Hit_Item, 1); Click(M, Mid(*H).X, Mid(*H).Y); CHECK(GPlayed == 1);
		Seed();
	}
	// ---- the tour: every state, nothing pressed ----
	{
		GStubTour = true;
		const int Presses = GCues[(int)FSparkFlow::ECue::Press], Applied = GApplied, Resets = GResets;
		const ESparkScreen Screens[] = { ESparkScreen::Title, ESparkScreen::MainMenu, ESparkScreen::LevelSelect, ESparkScreen::Settings, ESparkScreen::Pause };
		for (ESparkScreen Screen : Screens)
		{
			SSparkMenu M; M.Construct(SSparkMenu::FArguments());
			GScreen = Screen;
			std::set<std::string> Seen;
			for (int i = 0; i < 60 * 45; ++i)
			{
				Frame(M);
				char Buffer[64]; std::snprintf(Buffer, sizeof(Buffer), "%d/%d/%d", M.CurTab * (Screen == ESparkScreen::Settings), M.Selected(), M.Asking * 10 + (M.Asking ? M.AskSel : 0));
				Seen.insert(Buffer);
			}
			std::printf("tour screen %d: %d states:", (int)Screen, (int)Seen.size());
			for (const std::string& State : Seen) std::printf(" %s", State.c_str());
			std::printf("\n");
			CHECK(GScreen == Screen);
		}
		CHECK(GCues[(int)FSparkFlow::ECue::Press] == Presses && GApplied == Applied && GResets == Resets);
		GStubTour = false;
	}
	// ---- other shapes of screen, and a storm of input ----
	{
		const float Widths[] = { 1440.0f, 1920.0f, 2580.0f, 1.0f, 640.0f };
		std::srand(7);
		const FKey Keys[] = { EKeys::Up, EKeys::Down, EKeys::Left, EKeys::Right, EKeys::W, EKeys::A, EKeys::S, EKeys::D, EKeys::Q, EKeys::E, EKeys::Enter, EKeys::SpaceBar, EKeys::Escape, EKeys::BackSpace, EKeys::Tab, EKeys::PageUp,
			EKeys::PageDown, EKeys::Gamepad_DPad_Up, EKeys::Gamepad_DPad_Down, EKeys::Gamepad_DPad_Left, EKeys::Gamepad_DPad_Right, EKeys::Gamepad_FaceButton_Bottom, EKeys::Gamepad_FaceButton_Right, EKeys::Gamepad_LeftShoulder,
			EKeys::Gamepad_RightShoulder, EKeys::Gamepad_Special_Right };
		const ESparkScreen All[] = { ESparkScreen::None, ESparkScreen::Title, ESparkScreen::MainMenu, ESparkScreen::LevelSelect, ESparkScreen::Workbench, ESparkScreen::Settings, ESparkScreen::Intro, ESparkScreen::Pause, ESparkScreen::Results };
		for (float Width : Widths)
		{
			Geo.Size = FVector2f(Width, Width < 2.0f ? 0.0f : 1080.0f);
			SSparkMenu M; M.Construct(SSparkMenu::FArguments());
			GScreen = ESparkScreen::Title;
			for (int i = 0; i < 60000; ++i)
			{
				const int Roll = std::rand() % 100;
				if (Roll < 30) Press(M, Keys[std::rand() % (sizeof(Keys) / sizeof(Keys[0]))], std::rand() % 5 == 0);
				else if (Roll < 45) Move(M, (float)(std::rand() % 2600), (float)(std::rand() % 1100));
				else if (Roll < 55) Click(M, (float)(std::rand() % 2600), (float)(std::rand() % 1100), std::rand() % 6 ? EKeys::LeftMouseButton : EKeys::RightMouseButton);
				else if (Roll < 60 && M.Hits.Num() > 0) { const auto& H = M.Hits[std::rand() % M.Hits.Num()]; Click(M, Mid(H).X, Mid(H).Y); }
				else if (Roll < 64) Wheel(M, std::rand() % 2 ? 1.0f : -1.0f);
				else if (Roll < 65) Stick(M, (std::rand() % 21 - 10) / 10.0f, (std::rand() % 21 - 10) / 10.0f);
				else if (Roll < 67) GScreen = All[std::rand() % 9];
				else if (Roll < 68) GFrameCounter += 100;
				else if (Roll < 69) { if (std::rand() % 2) Seed(); else FSparkProfile::Get().ResetProgress(); }
				else Frame(M, 1 + std::rand() % 4);
				const FSparkSettings& S = FSparkProfile::Get().Settings;
				if (!(S.MasterVolume >= 0 && S.MasterVolume <= 1 && S.ScreenShake >= 0 && S.ScreenShake <= 1 && S.WindowMode >= 0 && S.WindowMode <= 2 && S.Quality >= 0 && S.Quality <= 3)) { CHECK(false); break; }
				if (!(M.CurTab >= 0 && M.CurTab < 4 && M.CurRow >= -1 && M.CurRow < 4 && M.SelPause >= 0 && M.SelPause < 4 && M.SelLevel >= 0 && M.SelLevel < 4 && M.SelMain >= 0 && M.SelMain < 6)) { CHECK(false); break; }
			}
		}
		Geo.Size = FVector2f(1920.0f, 1080.0f);
	}
	std::printf(Failures ? "%d FAILED\n" : "all passed\n", Failures);
	return Failures ? 1 : 0;
}
