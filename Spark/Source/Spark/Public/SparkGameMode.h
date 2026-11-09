#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "SparkGameMode.generated.h"

/** Builds the world in code (effects, atmosphere, level) and drops the robot at the start. */
UCLASS()
class SPARK_API ASparkGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ASparkGameMode();

	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void RestartPlayer(AController* NewPlayer) override;
};
