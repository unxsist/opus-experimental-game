// Paints one frame of SSparkMenu with the real paint code and writes the draw calls as JavaScript for replay.html.
//   menu_dump <out.js> <screen: title|main|levels|settings|pause> [w h] [key=value ...]
//   keys: sel, tab, row, ask (1 new game, 2 reset), asksel, t (seconds since the screen arrived), pad, cleared, contrast
#define main RunAllChecks
#include "menu_run.cpp"
#undef main
#include <fstream>
#include <map>

int main(int argc, char** argv)
{
	if (argc < 3) { std::printf("menu_dump <out.js> <screen> [w h] [key=value ...]\n"); return 1; }
	const std::string Name = argv[2];
	float W = 1920.0f, H = 1080.0f;
	std::map<std::string, float> Arg;
	int Positional = 0;
	for (int i = 3; i < argc; ++i)
	{
		const std::string A = argv[i];
		const size_t Eq = A.find('=');
		if (Eq != std::string::npos) Arg[A.substr(0, Eq)] = (float)std::atof(A.substr(Eq + 1).c_str());
		else (Positional++ == 0 ? W : H) = (float)std::atof(A.c_str());
	}
	const auto Get = [&Arg](const char* Key, float Default) { return Arg.count(Key) ? Arg[Key] : Default; };

	// The save the mock shows.
	Seed();
	FSparkProfile& P = FSparkProfile::Get();
	P.LevelsCleared = (int32)Get("cleared", 2.0f);
	static const int Levels[14] = { 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 4 };
	static const char* Ids[14] = { "b0", "b1", "b2", "b3", "b4", "b5", "b6", "b7", "b8", "b9", "b10", "b11", "b12", "b13" };
	static FSparkAugment Table[14];
	P.Owned.Reset();
	for (int i = 0; i < 14; ++i) { Table[i].Id = FName(Ids[i]); Table[i].Level = Levels[i]; if (i < 5 || i == 6) P.Owned.Add(FName(Ids[i])); }
	GDumpAugments = TConstArrayView<FSparkAugment>{ Table, 14 };
	P.Settings.MasterVolume = 0.8f; P.Settings.MusicVolume = 0.6f; P.Settings.ScreenShake = 0.7f; P.Settings.bHighContrast = Get("contrast", 0.0f) > 0.5f;

	// The engine's DPI curve: by the short side.
	const float Scale = std::min(H / 1080.0f, W / 1920.0f * 16.0f / 9.0f >= H / 1080.0f ? H / 1080.0f : W / 1920.0f);
	Geo.Scale = Scale;
	Geo.Size = FVector2f(W / Scale, H / Scale);
	GScreen = Name == "title" ? ESparkScreen::Title : Name == "levels" ? ESparkScreen::LevelSelect : Name == "settings" ? ESparkScreen::Settings : Name == "pause" ? ESparkScreen::Pause : ESparkScreen::MainMenu;

	SSparkMenu M; M.Construct(SSparkMenu::FArguments());
	Frame(M, 440);                                         // the running clock, as in the mock (7.3 s)
	if (GScreen == ESparkScreen::MainMenu) { GScreen = ESparkScreen::Title; Frame(M, 2); GScreen = ESparkScreen::MainMenu; }   // the word was already up
	GFrameCounter += 100; if (GScreen != ESparkScreen::MainMenu) Frame(M, 1);   // arrive afresh
	else Frame(M, 12);
	M.bPad = Get("pad", 0.0f) > 0.5f;
	M.SelMain = M.SelLevel = M.SelPause = (int32)Get("sel", 0.0f);
	if (GScreen == ESparkScreen::Settings) { M.CurTab = (int32)Get("tab", 0.0f); M.CurRow = (int32)Get("row", 0.0f); M.SyncRows(); }
	Frame(M, (int)(Get("t", 4.0f) * 60.0f));
	if (Get("ask", 0.0f) > 0.5f) { M.OpenAsk((int32)Get("ask", 0.0f)); M.AskSel = (int32)Get("asksel", 0.0f); Frame(M, 60); }

	std::string Record;
	char Head[128]; std::snprintf(Head, sizeof(Head), "window.FRAME={w:%d,h:%d,scale:%.5f,screen:'%s',items:[\n", (int)W, (int)H, Scale, Name.c_str());
	Record += Head;
	GStubRecord = &Record;
	M.OnPaint(FPaintArgs(), Geo, FSlateRect(), Elements, 0, FWidgetStyle(), true);
	GStubRecord = nullptr;
	Record += "]};\n";
	std::ofstream(argv[1]) << Record;
	std::printf("%s: %zu bytes\n", argv[1], Record.size());
	return 0;
}
