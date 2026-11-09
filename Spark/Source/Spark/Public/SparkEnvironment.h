#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SparkEnvironment.generated.h"

/** The dark: a cold light from far above and behind, thick air, and the camera's grade. */
UCLASS()
class SPARK_API ASparkEnvironment : public AActor
{
	GENERATED_BODY()

public:
	ASparkEnvironment();

protected:
	virtual void BeginPlay() override;
};
