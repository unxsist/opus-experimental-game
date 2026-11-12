#include "SparkFlow.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/GameUserSettings.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "SparkProfile.h"
#include "SparkStory.h"
#include "SparkTypes.h"

namespace
{
	ESparkScreen Current = ESparkScreen::None;
	ESparkScreen Before = ESparkScreen::MainMenu;     // where Back() goes from settings
	ESparkScreen OpenInHub = ESparkScreen::Title;     // which screen the hub opens with
	bool bHub = true;
	bool bEnding = false;
	int32 LevelIdx = 0;
	TWeakObjectPtr<UWorld> World;

	APlayerController* Controller()
	{
		return World.IsValid() ? World->GetFirstPlayerController() : nullptr;
	}

	void Reload()
	{
		if (APlayerController* PC = Controller())
		{
			UGameplayStatics::SetGamePaused(World.Get(), false);
			UGameplayStatics::SetGlobalTimeDilation(World.Get(), 1.0f);
			PC->ConsoleCommand(TEXT("RestartLevel"));
		}
	}
}

ESparkScreen FSparkFlow::Screen() { return Current; }
bool FSparkFlow::IsHub() { return bHub; }
bool FSparkFlow::IsEnding() { return bEnding; }
int32 FSparkFlow::Level() { return LevelIdx; }

FSparkFlow::FOnScreen& FSparkFlow::OnScreen()
{
	static FOnScreen Delegate;
	return Delegate;
}

FSparkFlow::FOnCue& FSparkFlow::OnCue()
{
	static FOnCue Delegate;
	return Delegate;
}

void FSparkFlow::Cue(ECue Which)
{
	OnCue().Broadcast(Which);
}

void FSparkFlow::Bind(UWorld* InWorld, bool bStartInLevel, int32 InLevel)
{
	World = InWorld;
	static bool bParsed = false;
	if (!bParsed)
	{
		// -screen=menu|levels|workbench|settings|intro: which screen the hub opens with (for recordings).
		bParsed = true;
		FString Name;
		if (FParse::Value(FCommandLine::Get(), TEXT("screen="), Name))
		{
			bEnding = Name == TEXT("ending");
			OpenInHub = bEnding ? ESparkScreen::Intro : Name == TEXT("menu") ? ESparkScreen::MainMenu : (Name == TEXT("levels") ? ESparkScreen::LevelSelect : (Name == TEXT("workbench") ? ESparkScreen::Workbench
				: (Name == TEXT("settings") ? ESparkScreen::Settings : (Name == TEXT("intro") ? ESparkScreen::Intro : ESparkScreen::Title))));
		}
	}
	static bool bFirstBind = true;
	if (bStartInLevel || bFirstBind)
	{
		bHub = !bStartInLevel;
		LevelIdx = InLevel;
	}
	bFirstBind = false;
	Spark::LevelIndex = LevelIdx;
	Current = bHub ? OpenInHub : ESparkScreen::None;
	OnScreen().Broadcast(ESparkScreen::None, Current);
}

void FSparkFlow::Show(ESparkScreen To)
{
	if (To == Current)
	{
		return;
	}
	const ESparkScreen From = Current;
	if (To == ESparkScreen::Settings)
	{
		Before = From;
	}
	Current = To;
	Cue(To == ESparkScreen::None ? ECue::Start : ECue::Open);
	OnScreen().Broadcast(From, To);
}

void FSparkFlow::Back()
{
	Cue(ECue::Back);
	switch (Current)
	{
	case ESparkScreen::Settings: FSparkProfile::Get().Save(); Show(Before); break;
	case ESparkScreen::Pause: Resume(); break;
	case ESparkScreen::MainMenu: Show(ESparkScreen::Title); break;
	case ESparkScreen::LevelSelect:
	case ESparkScreen::Workbench:
	case ESparkScreen::Intro: bEnding = false; Show(ESparkScreen::MainMenu); break;
	default: break;
	}
}

void FSparkFlow::Continue()
{
	PlayLevel(FMath::Min(FSparkProfile::Get().LevelsCleared, SparkData::Levels().Num() - 1));
}

void FSparkFlow::NewGame()
{
	FSparkProfile::Get().ResetProgress();
	PlayLevel(0);
}

void FSparkFlow::PlayLevel(int32 LevelIndex)
{
	LevelIdx = FMath::Clamp(LevelIndex, 0, SparkData::Levels().Num() - 1);
	if (bHub && !FSparkProfile::Get().SawIntro(LevelIdx) && SparkStory::Intro(LevelIdx).Num() > 0)
	{
		Show(ESparkScreen::Intro);
		return;
	}
	StartLevelNow();
}

void FSparkFlow::StartLevelNow()
{
	if (bEnding)
	{
		// The ending has been told: back to the menu, with everything still there to play again.
		bEnding = false;
		Show(ESparkScreen::MainMenu);
		return;
	}
	FSparkProfile::Get().MarkIntroSeen(LevelIdx);
	bHub = false;
	Spark::LevelIndex = LevelIdx;
	Cue(ECue::Start);
	Reload();
}

void FSparkFlow::Pause()
{
	if (!bHub && Current == ESparkScreen::None && World.IsValid())
	{
		UGameplayStatics::SetGamePaused(World.Get(), true);
		Show(ESparkScreen::Pause);
	}
}

void FSparkFlow::Resume()
{
	if (World.IsValid())
	{
		UGameplayStatics::SetGamePaused(World.Get(), false);
	}
	Show(ESparkScreen::None);
}

void FSparkFlow::RestartLevel()
{
	Reload();
}

void FSparkFlow::ToHub(ESparkScreen Open)
{
	bHub = true;
	OpenInHub = Open;
	Reload();
}

void FSparkFlow::NextAfterResults()
{
	// The last level: the ending first.
	if (!bHub && LevelIdx == SparkData::Levels().Num() - 1 && SparkStory::Ending().Num() > 0)
	{
		bEnding = true;
		ToHub(ESparkScreen::Intro);
		return;
	}
	// New parts to look at, or lumen to spend: to the workbench. Otherwise the menu.
	const FSparkProfile& Profile = FSparkProfile::Get();
	ToHub(Profile.Unseen.Num() > 0 || Profile.Lumen >= 100 ? ESparkScreen::Workbench : ESparkScreen::MainMenu);
}

void FSparkFlow::QuitGame()
{
	FSparkProfile::Get().Save();
	if (APlayerController* PC = Controller())
	{
		PC->ConsoleCommand(TEXT("quit"));
	}
}

void FSparkFlow::ApplySettings(bool bDisplay)
{
	const FSparkSettings& S = FSparkProfile::Get().Settings;
	Spark::bHighContrast = S.bHighContrast;
	if (IConsoleVariable* Volume = IConsoleManager::Get().FindConsoleVariable(TEXT("spark.Volume")))
	{
		Volume->Set(FMath::Clamp(S.MasterVolume, 0.0f, 1.0f));
	}
	if (UGameUserSettings* User = (bDisplay && GEngine) ? GEngine->GetGameUserSettings() : nullptr)
	{
		const EWindowMode::Type Mode = S.WindowMode == 0 ? EWindowMode::Fullscreen : (S.WindowMode == 2 ? EWindowMode::Windowed : EWindowMode::WindowedFullscreen);
		const bool bChanged = User->GetFullscreenMode() != Mode || User->IsVSyncEnabled() != S.bVSync || User->GetOverallScalabilityLevel() != S.Quality;
		if (bChanged && !IsRunningCommandlet() && !FApp::IsUnattended())
		{
			User->SetFullscreenMode(Mode);
			User->SetVSyncEnabled(S.bVSync);
			User->SetOverallScalabilityLevel(FMath::Clamp(S.Quality, 0, 3));
			User->ApplySettings(false);
		}
	}
}
