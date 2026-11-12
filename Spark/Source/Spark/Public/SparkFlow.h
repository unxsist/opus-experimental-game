#pragma once

#include "CoreMinimal.h"

/**
 * Which screen is up, and the buttons the screens press.
 *
 * The game has two kinds of world: the HUB (the robot on its workbench stand: the backdrop of the
 * title, the menus and the workbench) and a LEVEL. Screens are Slate widgets owned by the HUD actor;
 * they never load anything themselves, they call these functions.
 */
enum class ESparkScreen : uint8
{
	None,          // playing: only the HUD
	Title,         // "SPARK", press any key (hub)
	MainMenu,      // continue, new game, levels, workbench, settings, quit (hub)
	LevelSelect,   // the levels, with bests and what is still to be found in each (hub)
	Workbench,     // install augments, buy filament nodes (hub)
	Settings,      // sound, display, play (hub, or over a paused level)
	Intro,         // the story panels before a level (hub)
	Pause,         // over a level: resume, restart, settings, workbench is NOT here, quit to menu
	Results,       // the end card of a level: then on to the workbench
	Count
};

struct SPARK_API FSparkFlow
{
	DECLARE_MULTICAST_DELEGATE_TwoParams(FOnScreen, ESparkScreen /*From*/, ESparkScreen /*To*/);

	static ESparkScreen Screen();
	static bool IsHub();
	/** The Intro screen is showing the ending (after the last level) instead of a level's intro. */
	static bool IsEnding();
	/** Which level the intro, the results and "play" are about (0-based). */
	static int32 Level();

	/** Switches screen (within the current world). Plays the matching UI sound. */
	static void Show(ESparkScreen To);
	/** One step back: settings to where it was opened from, level select to the menu, pause to the game... */
	static void Back();
	static FOnScreen& OnScreen();
	/** Called by the game mode when a world starts: remembers the world and opens the first screen. */
	static void Bind(class UWorld* InWorld, bool bStartInLevel, int32 InLevel);

	// --- buttons ---
	static void Continue();                      // the next unfinished level (through its intro if not seen yet)
	static void NewGame();                       // wipes progress, then Continue
	static void PlayLevel(int32 LevelIndex);     // intro first if it has not been seen, then the level
	static void StartLevelNow();                 // from the intro screen: load the level
	static void Pause();
	static void Resume();
	static void RestartLevel();
	static void ToHub(ESparkScreen Open);        // leave the level for the hub, opening this screen there
	static void NextAfterResults();              // from the end card: to the workbench (first time with new parts) or the menu
	static void QuitGame();
	/** Pushes FSparkProfile::Settings to the engine: volumes, window mode, vsync, quality. Call after changing any. */
	static void ApplySettings(bool bDisplay = true);   // bDisplay false: sound and colors only (startup leaves the window alone)

	// --- for the screens' sounds (handled by the audio actor) ---
	enum class ECue : uint8 { Hover, Press, Back, Open, Deny, Install, Remove, Buy, PanelIn, PanelText, Start };
	static void Cue(ECue Which);
	DECLARE_MULTICAST_DELEGATE_OneParam(FOnCue, ECue);
	static FOnCue& OnCue();
};
