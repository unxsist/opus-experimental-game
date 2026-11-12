#include "SparkGameMode.h"
#include "SparkFlow.h"
#include "SparkProfile.h"

#include "Engine/Engine.h"
#include "Misc/CommandLine.h"
#include "SparkAudio.h"
#include "SparkCharacter.h"
#include "SparkEnvironment.h"
#include "SparkFx.h"
#include "SparkHUD.h"
#include "SparkLevel.h"
#include "SparkTypes.h"

ASparkGameMode::ASparkGameMode()
{
	DefaultPawnClass = ASparkCharacter::StaticClass();
	HUDClass = ASparkHUD::StaticClass();
}

void ASparkGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	if (GEngine && !FParse::Param(FCommandLine::Get(), TEXT("screenmessages")))
	{
		GEngine->bEnableOnScreenDebugMessages = false;
		GAreScreenMessagesEnabled = false;
	}
	static bool bParsedLevel = false;
	if (!bParsedLevel)
	{
		bParsedLevel = true;
		int32 OneBased = 1;
		if (FParse::Value(FCommandLine::Get(), TEXT("level="), OneBased))
		{
			Spark::LevelIndex = FMath::Clamp(OneBased - 1, 0, Spark::LevelCount - 1);
		}
	}
	static bool bLoadedProfile = false;
	if (!bLoadedProfile)
	{
		bLoadedProfile = true;
		FSparkProfile::Get().Load();
		// Automated runs play with the robot as it would be on arriving at this level, and save nothing.
		int32 Progress = Spark::LevelIndex;
		const bool bAsked = FParse::Value(FCommandLine::Get(), TEXT("progress="), Progress);
		if (bAsked || FCString::Strifind(FCommandLine::Get(), TEXT("-autopilot=")) != nullptr || FCString::Strifind(FCommandLine::Get(), TEXT("-levelfile=")) != nullptr)
		{
			FSparkProfile::Get().MakeSynthetic(FMath::Clamp(Progress, 0, 9));
		}
	}
	UWorld* World = GetWorld();
	// The game opens on the title, in the hub. A run that names a level (or sends the autopilot) goes straight in.
	static bool bFirstWorld = true;
	const TCHAR* Cmd = FCommandLine::Get();
	const bool bStraightIn = bFirstWorld && !FParse::Param(Cmd, TEXT("hub"))
		&& (FCString::Strifind(Cmd, TEXT("-autopilot=")) || FCString::Strifind(Cmd, TEXT("-level=")) || FCString::Strifind(Cmd, TEXT("-levelfile=")));
	if (bFirstWorld)
	{
		// Sound and colors from the save; the window stays as the player's machine has it until they change it in Settings.
		FSparkFlow::ApplySettings(false);
	}
	bFirstWorld = false;
	FSparkFlow::Bind(World, bStraightIn, Spark::LevelIndex);
	World->SpawnActor<ASparkFx>(ASparkFx::StaticClass(), FTransform::Identity);
	World->SpawnActor<ASparkAudio>(ASparkAudio::StaticClass(), FTransform::Identity);
	ASparkLevel* Level = World->SpawnActor<ASparkLevel>(ASparkLevel::StaticClass(), FTransform::Identity);
	Level->Build();
	World->SpawnActor<ASparkEnvironment>(ASparkEnvironment::StaticClass(), FTransform::Identity);
}

void ASparkGameMode::RestartPlayer(AController* NewPlayer)
{
	const ASparkLevel* Level = ASparkLevel::Get(this);
	RestartPlayerAtTransform(NewPlayer, FTransform(Level ? Level->GetStart() : FVector(200.0f, 0.0f, 600.0f)));
}
