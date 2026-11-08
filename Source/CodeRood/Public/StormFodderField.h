#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "StormFodderField.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;

/** Called for every captured instance: mesh, world transform, per-instance color. */
using FFodderCaptureFn = TFunctionRef<void(UStaticMesh*, const FTransform&, const FLinearColor&)>;

/**
 * A field of small things the storm eats by the thousand (tulips, grass, litter).
 * Instances live in spatial chunks of instanced meshes: cheap to render, cheap to query,
 * and removed instance by instance as the storm passes. No physics.
 */
UCLASS()
class CODEROOD_API AStormFodderField : public AActor
{
	GENERATED_BODY()

public:
	AStormFodderField();

	/** Plant rows across a rectangle (local space, centered on the actor), striped by color. */
	void PlantRows(const TArray<UStaticMesh*>& Variants, UMaterialInterface* OverrideMaterial, const FVector& BaseScale, float ZOffset,
		const FVector2D& Size, float RowSpacing, float PlantSpacing, const TArray<FLinearColor>& StripeColors, int32 RowsPerStripe,
		float Jitter, float ScaleMin, float ScaleMax, int32 Seed);

	/** Removes every instance inside the sphere and reports it. Returns captured mass in kg. */
	float CaptureInSphere(const FVector& Center, float Radius, int32 MaxCount, FFodderCaptureFn OnCapture);

	/** World-space bounds of everything planted (for quick rejection). */
	FBox GetFieldBounds() const { return FieldBounds; }

	UPROPERTY(EditAnywhere, Category = "Fodder")
	float MassPerInstanceKg = 0.05f;

	int32 GetInstanceCount() const { return InstanceCount; }

	/** A random spot that still has plants on it (for the autopilot to graze toward). */
	bool GetRandomPlantLocation(FRandomStream& Random, FVector& OutLocation) const;

private:
	struct FChunk
	{
		FBox Bounds;
		TArray<TObjectPtr<UInstancedStaticMeshComponent>> Variants;
	};

	UInstancedStaticMeshComponent* MakeInstancer(UStaticMesh* Mesh, UMaterialInterface* OverrideMaterial);

	TArray<FChunk> Chunks;
	TMap<FIntPoint, int32> ChunkLookup;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> AllInstancers;

	FBox FieldBounds = FBox(ForceInit);
	int32 InstanceCount = 0;

	static constexpr float ChunkSize = 1500.0f;
};
