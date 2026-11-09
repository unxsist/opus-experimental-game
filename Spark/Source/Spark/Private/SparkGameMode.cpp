#include "SparkGameMode.h"

#include "Engine/Engine.h"
#include "Misc/CommandLine.h"
#include "SparkAudio.h"
#include "SparkCharacter.h"
#include "SparkEnvironment.h"
#include "SparkFx.h"
#include "SparkHUD.h"
#include "SparkLevel.h"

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
	UWorld* World = GetWorld();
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
