#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "StormGameMode.generated.h"

/**
 * Spawns the storm. If the level has no environment or field of its own, builds the
 * greybox test world in code, so the prototype needs no level assets at all.
 */
UCLASS()
class CODEROOD_API AStormGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AStormGameMode();

	virtual void StartPlay() override;
	virtual void RestartPlayer(AController* NewPlayer) override;
};
