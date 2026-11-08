#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "StormEnvironment.generated.h"

class ADirectionalLight;
class AExponentialHeightFog;
class APostProcessVolume;
class ASkyAtmosphere;
class ASkyLight;
class AStaticMeshActor;
class AVolumetricCloud;

/**
 * Sky, sun, clouds, fog and ground, built in code. Golden hour over a flat polder.
 * Placeholder for the art-directed levels; good enough to judge feel and performance.
 */
UCLASS()
class CODEROOD_API AStormEnvironment : public AActor
{
	GENERATED_BODY()

public:
	AStormEnvironment();

	/** Sun elevation in degrees. Low = golden hour. */
	UPROPERTY(EditAnywhere, Category = "Environment")
	float SunElevation = 11.0f;

	UPROPERTY(EditAnywhere, Category = "Environment")
	float SunAzimuth = -55.0f;

	/** Side length of the square ground, in meters. */
	UPROPERTY(EditAnywhere, Category = "Environment")
	float GroundSizeMeters = 4000.0f;

	virtual void Tick(float DeltaTime) override;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(Transient)
	TObjectPtr<class UMaterialInstanceDynamic> CloudMaterial;

	float StormCloud = 0.0f;

	UPROPERTY(Transient)
	TObjectPtr<class UDirectionalLightComponent> SunComponent;

private:
	UPROPERTY(Transient)
	TArray<TObjectPtr<AActor>> Spawned;
};
