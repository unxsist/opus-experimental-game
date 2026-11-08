#include "StormGameMode.h"

#include "EngineUtils.h"
#include "GreyboxField.h"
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

	if (!TActorIterator<AStormEnvironment>(World))
	{
		World->SpawnActor<AStormEnvironment>(AStormEnvironment::StaticClass(), FTransform::Identity);
	}
	if (!TActorIterator<AGreyboxField>(World))
	{
		World->SpawnActor<AGreyboxField>(AGreyboxField::StaticClass(), FTransform::Identity);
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
