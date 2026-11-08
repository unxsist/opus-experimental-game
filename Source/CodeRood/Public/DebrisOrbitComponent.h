#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DebrisOrbitComponent.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMesh;
class UMaterialInterface;

/** One piece of carried debris. Lives as an instance, not a physics body. */
struct FOrbitParticle
{
	float MassKg = 0.0f;
	FVector Scale = FVector::OneVector;
	float RadiusFrac = 1.0f;     // orbit radius relative to the funnel radius at its height
	float HeightFrac = 0.5f;     // 0 = ground, 1 = funnel top
	float Angle = 0.0f;          // radians around the storm
	float SpeedScale = 1.0f;     // per-particle variation of angular speed
	float BobPhase = 0.0f;
	float BobRate = 1.0f;
	FVector SpinAxis = FVector::UpVector;
	float SpinAngle = 0.0f;
	float SpinRate = 0.0f;
	FVector CaptureLocation = FVector::ZeroVector;
	FQuat CaptureRotation = FQuat::Identity;
	float Blend = 0.0f;          // 0 = at capture location, 1 = in orbit
	FLinearColor Color = FLinearColor::White;  // per-instance custom data (tulip color)
	FVector FallVelocity = FVector::ZeroVector;
	float FallDelay = 0.0f;
};

/** Debris released from the orbit, ready to become a physics prop again. */
struct FReleasedDebris
{
	UStaticMesh* Mesh = nullptr;
	UMaterialInterface* Material = nullptr;
	FTransform Transform;
	float MassKg = 0.0f;
	FVector OrbitVelocity = FVector::ZeroVector;
	FLinearColor Color = FLinearColor::White;
};

/**
 * Carries everything the storm has taken, as instanced meshes on a funnel-shaped orbit.
 * Thousands of pieces cost one draw per mesh/material pair and no physics.
 */
UCLASS(ClassGroup = (Storm), meta = (BlueprintSpawnableComponent))
class CODEROOD_API UDebrisOrbitComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDebrisOrbitComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	void AddDebris(UStaticMesh* Mesh, UMaterialInterface* Material, const FTransform& WorldTransform, float MassKg, float LiftLimitKg,
		const FLinearColor& Color = FLinearColor::White);

	/** Removes about Fraction of the carried pieces, heaviest-biased, and returns them. */
	void ReleaseDebris(float Fraction, TArray<FReleasedDebris>& OutReleased);

	int32 GetParticleCount() const { return TotalParticles; }

	/** The storm died: debris stops orbiting and rains down, then disappears. */
	void Collapse();

	/** Funnel shape, updated by the storm each tick. */
	FVector Center = FVector::ZeroVector;
	float CoreRadius = 150.0f;
	float FunnelHeight = 900.0f;
	float MaxTangentialSpeed = 2200.0f;

private:
	struct FGroup
	{
		TObjectPtr<UInstancedStaticMeshComponent> Instances;
		TArray<FOrbitParticle> Particles;
		TArray<FTransform> Transforms;
	};

	int32 FindOrAddGroup(UStaticMesh* Mesh, UMaterialInterface* Material);
	void RemoveParticle(int32 GroupIndex, int32 ParticleIndex);
	FVector OrbitLocation(const FOrbitParticle& P) const;
	FVector OrbitVelocity(const FOrbitParticle& P) const;
	void EnforceCap();

	TArray<FGroup> Groups;
	TMap<TPair<UStaticMesh*, UMaterialInterface*>, int32> GroupLookup;

	/** Keeps the instance components alive for GC. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> InstanceComponents;

	int32 TotalParticles = 0;
	FRandomStream Random;
	bool bCollapsing = false;
	float CollapseTime = 0.0f;
};
