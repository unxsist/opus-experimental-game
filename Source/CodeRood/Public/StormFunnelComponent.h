#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "StormFunnelComponent.generated.h"

class UMaterialInterface;
class UMaterialInstanceDynamic;
class UProceduralMeshComponent;

/** One translucent shell of the tornado: a surface of revolution with its own radius profile. */
USTRUCT()
struct FFunnelLayer
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TObjectPtr<UProceduralMeshComponent> Mesh;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Material;

	float BaseOpacity = 1.0f;
	/** 0: always fully visible. 1: opacity follows how formed the funnel is. */
	float CondensationWeight = 0.0f;

	/** Radius at the bottom and top, in core radii. */
	float RadiusBottom = 0.4f;
	float RadiusTop = 1.6f;
	/** Profile exponent: >1 keeps it narrow low and flares it near the top. */
	float Profile = 2.0f;
	/** Height as a fraction of the funnel height, and where it starts. */
	float Height = 1.0f;
	float Base = 0.0f;
	/** How strongly this layer follows the sway and lag of the funnel. */
	float Sway = 1.0f;
	/** Extra bulge in the middle (debris sheath), in core radii. */
	float Bulge = 0.0f;
};

/**
 * The visible tornado: condensation funnel, debris sheath, ground dust skirt and wall cloud,
 * rebuilt each frame so the funnel sways, ropes and leans behind the storm's motion.
 */
UCLASS(ClassGroup = (Storm), meta = (BlueprintSpawnableComponent))
class CODEROOD_API UStormFunnelComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UStormFunnelComponent();

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Updated by the storm each tick. */
	float CoreRadius = 150.0f;
	float FunnelHeight = 900.0f;
	FVector StormVelocity = FVector::ZeroVector;
	/** 0..1: how formed the condensation funnel is (a dust devil has almost none). */
	float Condensation = 0.0f;
	/** Overall visibility 0..1 (the storm dissipating). */
	float Fade = 1.0f;

private:
	void AddLayer(const TCHAR* Name, const TCHAR* MaterialPath, float RBottom, float RTop, float Profile, float Height, float Base, float Sway, float Bulge, float CondensationWeight);
	void BuildLayer(FFunnelLayer& Layer, bool bCreate);
	FVector2D CenterOffset(float V) const;

	UPROPERTY(Transient)
	TArray<FFunnelLayer> Layers;

	float Time = 0.0f;
	FVector SmoothedVelocity = FVector::ZeroVector;

	static constexpr int32 Segments = 48;
	static constexpr int32 Rings = 28;
};
