#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SparkEnvironment.generated.h"

class UDirectionalLightComponent;

/**
 * The light of the place: a key light from far above and behind, the air, the glow beyond, and
 * the camera's grade. In the bright places the lights go down while the gates are shut, so that
 * bolts stay readable and a fight feels like a fight.
 */
UCLASS()
class SPARK_API ASparkEnvironment : public AActor
{
	GENERATED_BODY()

public:
	ASparkEnvironment();
	virtual void Tick(float DeltaTime) override;

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY()
	TObjectPtr<UDirectionalLightComponent> Key;
	UPROPERTY()
	TObjectPtr<UDirectionalLightComponent> Fill;
	float KeyLux = 11.0f;
	float FillLux = 0.0f;
	float FightDim = 1.0f;
	float Dim = 1.0f;
};
