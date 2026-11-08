#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "StormLightning.generated.h"

class UDirectionalLightComponent;
class UMaterialInstanceDynamic;
class UProceduralMeshComponent;

/**
 * Lightning around a grown storm: jagged bolts to the polder near the funnel, the storm deck
 * glowing from inside, and the whole landscape flashing cold white. Starts at Code Oranje.
 */
UCLASS()
class CODEROOD_API AStormLightning : public AActor
{
	GENERATED_BODY()

public:
	AStormLightning();

	virtual void Tick(float DeltaTime) override;

	/** The sky's cloud material, so strikes can light the storm deck from within. */
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> CloudMaterial;

protected:
	virtual void BeginPlay() override;

private:
	void Strike(const FVector& StormLocation, float CoreRadius, float FunnelHeight);
	void BuildBolt(const FVector& Top, const FVector& Bottom, const FVector& ViewLocation, int32 Seed);
	static float FlashCurve(float T);

	UPROPERTY(Transient)
	TObjectPtr<UProceduralMeshComponent> Bolt;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> BoltMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UDirectionalLightComponent> Flash;

	FRandomStream Random;
	float NextStrikeTime = 0.0f;
	float StrikeAge = 100.0f;
	float StrikePeak = 0.0f;
	float Time = 0.0f;
	FLinearColor CloudLightningDefault = FLinearColor::Black;
};
