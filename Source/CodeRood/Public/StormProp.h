#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "StormProp.generated.h"

class UStaticMeshComponent;

/**
 * Anything the storm can pull, lift, carry and throw.
 *
 * Props start asleep (no physics simulation) so thousands of them cost nothing.
 * The vortex wakes them when it reaches them. Anchored props (trees, fences)
 * stay put until the storm's lift limit exceeds their anchor strength.
 */
UCLASS()
class CODEROOD_API AStormProp : public AActor
{
	GENERATED_BODY()

public:
	AStormProp();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Storm")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Storm")
	float MassKg = 1.0f;

	/** Extra lift needed before an anchored prop tears loose (kg equivalent). 0 = loose. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Storm")
	float AnchorKg = 0.0f;

	/** Sets mesh, material, scale and mass in one go (used by spawners). */
	void Configure(UStaticMesh* InMesh, UMaterialInterface* InMaterial, const FVector& InScale, float InMassKg, float InAnchorKg);

	/** Starts physics simulation if it is not running yet. */
	void Wake();

	bool IsAwake() const { return bAwake; }

	/** World time before which the storm ignores this prop (freshly thrown debris). */
	float StormIgnoreUntil = 0.0f;

	/** Catalog kind ("bike", "house", ...), for the damage report. */
	FName Kind;

	/** Seconds this prop has spent close to the core; lingering long enough means it gets taken. */
	float NearCoreTime = 0.0f;

	/** Spin about the local X axis (windmill sails) until physics takes over. Degrees per second. */
	void SetSpin(float DegreesPerSecond);

	virtual void Tick(float DeltaSeconds) override;

	UStaticMesh* GetStaticMesh() const;
	UMaterialInterface* GetMaterial() const;

protected:
	virtual void BeginPlay() override;

private:
	bool bAwake = false;
	float SpinRate = 0.0f;
};
