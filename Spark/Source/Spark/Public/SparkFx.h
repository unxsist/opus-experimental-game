#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SparkFx.generated.h"

class UInstancedStaticMeshComponent;

/** Glowing sparks, motes and trails: a fixed pool of emissive instances simulated on the CPU. */
UCLASS()
class SPARK_API ASparkFx : public AActor
{
	GENERATED_BODY()

public:
	ASparkFx();

	virtual void Tick(float DeltaTime) override;

	static ASparkFx* Get(const UObject* WorldContext);

	void Emit(const FVector& Location, const FVector& Velocity, float Life, float Size, const FLinearColor& Color, float Gravity = -500.0f, float Drag = 1.0f, bool bSoft = false);
	void Burst(const FVector& Location, int32 Count, float SpeedMin, float SpeedMax, float Life, float Size, const FLinearColor& Color, float Gravity = -500.0f, const FVector& Bias = FVector::ZeroVector);

	/** Slow dust motes drift around this point (the player). */
	FVector AmbientCenter = FVector::ZeroVector;
	FLinearColor AmbientColor = FLinearColor(0.3f, 0.5f, 0.6f);

protected:
	virtual void BeginPlay() override;

private:
	struct FParticle
	{
		FVector Pos = FVector::ZeroVector;
		FVector Vel = FVector::ZeroVector;
		float Age = 0.0f;
		float Life = 0.0f;
		float Size = 0.0f;
		float Gravity = 0.0f;
		float Drag = 0.0f;
		bool bSoft = false;
	};

	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> Instances;

	TArray<FParticle> Particles;
	TArray<FTransform> Transforms;
	int32 Next = 0;
	float AmbientTimer = 0.0f;
	FRandomStream Random;

	static constexpr int32 PoolSize = 3500;
};
