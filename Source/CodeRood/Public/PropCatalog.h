#pragma once

#include "CoreMinimal.h"

class UMaterialInterface;
class UStaticMesh;

/** What the storm can meet, and how heavy it is. */
struct FPropKind
{
	FName Name;
	/** Candidate assets, best first: kit (Blender), Poly Haven, ... */
	TArray<FString> MeshPaths;
	float MassKg = 1.0f;
	float AnchorKg = 0.0f;
	/** Greybox fallback when no asset exists yet. Size in meters. */
	FVector FallbackSize = FVector(1.0f);
	bool bFallbackSphere = false;
	bool bFallbackCylinder = false;
	FLinearColor FallbackColor = FLinearColor::Gray;
};

/** Resolved prop: mesh, optional override material, scale to apply. */
struct FResolvedProp
{
	UStaticMesh* Mesh = nullptr;
	UMaterialInterface* Material = nullptr;
	FVector Scale = FVector::OneVector;
	float MassKg = 1.0f;
	float AnchorKg = 0.0f;
	/** Height of the mesh pivot above its lowest point (greybox shapes are centered). */
	float PivotHeight = 0.0f;
	bool bIsFallback = false;
};

namespace PropCatalog
{
	const FPropKind* Find(FName Kind);
	/** Picks the first existing asset; falls back to a colored engine shape. Cached. */
	FResolvedProp Resolve(FName Kind, UObject* MaterialOuter);
	UStaticMesh* LoadMesh(const FString& Path);
	UMaterialInterface* LoadMaterial(const FString& Name);
}
