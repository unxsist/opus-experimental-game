#include "StormGameMode.h"

#include "EngineUtils.h"
#include "Engine/Engine.h"
#include "Bollenstreek.h"
#include "GreyboxField.h"
#include "Misc/CommandLine.h"
#include "StormEnvironment.h"
#include "StormHUD.h"
#include "StormPawn.h"

AStormGameMode::AStormGameMode()
{
	DefaultPawnClass = AStormPawn::StaticClass();
	HUDClass = AStormHUD::StaticClass();
}

void AStormGameMode::StartPlay()
{
	UWorld* World = GetWorld();
	if (GEngine && !FParse::Param(FCommandLine::Get(), TEXT("screenmessages")))
	{
		// No engine warnings over the picture (F1 brings the developer line back).
		GEngine->bEnableOnScreenDebugMessages = false;
		GAreScreenMessagesEnabled = false;
	}

	if (!TActorIterator<AStormEnvironment>(World))
	{
		World->SpawnActor<AStormEnvironment>(AStormEnvironment::StaticClass(), FTransform::Identity);
	}
	const bool bGreybox = FParse::Param(FCommandLine::Get(), TEXT("greybox"));
	if (bGreybox && !TActorIterator<AGreyboxField>(World))
	{
		World->SpawnActor<AGreyboxField>(AGreyboxField::StaticClass(), FTransform::Identity);
	}
	else if (!bGreybox && !TActorIterator<ABollenstreek>(World))
	{
		World->SpawnActor<ABollenstreek>(ABollenstreek::StaticClass(), FTransform::Identity);
	}

	Super::StartPlay();
}

void AStormGameMode::RestartPlayer(AController* NewPlayer)
{
	if (FindPlayerStart(NewPlayer))
	{
		Super::RestartPlayer(NewPlayer);
		return;
	}
	// No PlayerStart in the level: start in the middle of the field.
	RestartPlayerAtTransform(NewPlayer, FTransform(FRotator::ZeroRotator, FVector(0.0f, 0.0f, 0.0f)));
}
