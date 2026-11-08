#include "StormFodderField.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"

AStormFodderField::AStormFodderField()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

UInstancedStaticMeshComponent* AStormFodderField::MakeInstancer(UStaticMesh* Mesh, UMaterialInterface* OverrideMaterial)
{
	UInstancedStaticMeshComponent* ISM = NewObject<UInstancedStaticMeshComponent>(this);
	ISM->SetStaticMesh(Mesh);
	if (OverrideMaterial)
	{
		ISM->SetMaterial(0, OverrideMaterial);
	}
	ISM->SetMobility(EComponentMobility::Movable);
	ISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ISM->SetCastShadow(true);
	ISM->NumCustomDataFloats = 3;
	ISM->SetupAttachment(GetRootComponent());
	ISM->SetUsingAbsoluteLocation(true);
	ISM->SetUsingAbsoluteRotation(true);
	ISM->SetUsingAbsoluteScale(true);
	ISM->RegisterComponent();
	ISM->SetWorldTransform(FTransform::Identity);
	AllInstancers.Add(ISM);
	return ISM;
}

void AStormFodderField::PlantRows(const TArray<UStaticMesh*>& Variants, UMaterialInterface* OverrideMaterial, const FVector& BaseScale, float ZOffset,
	const FVector2D& Size, float RowSpacing, float PlantSpacing, const TArray<FLinearColor>& StripeColors, int32 RowsPerStripe,
	float Jitter, float ScaleMin, float ScaleMax, int32 Seed)
{
	if (Variants.Num() == 0 || StripeColors.Num() == 0)
	{
		return;
	}
	FRandomStream Random(Seed);
	const FTransform ActorXf = GetActorTransform();

	// Gather per chunk, per variant, then add in bulk.
	struct FPending
	{
		TArray<FTransform> Transforms;
		TArray<float> Custom;
	};
	TMap<FIntPoint, TArray<FPending>> Pending;

	const int32 Rows = FMath::Max(1, FMath::FloorToInt(Size.Y / RowSpacing));
	const int32 Cols = FMath::Max(1, FMath::FloorToInt(Size.X / PlantSpacing));
	for (int32 Row = 0; Row < Rows; ++Row)
	{
		const FLinearColor& StripeColor = StripeColors[(Row / FMath::Max(RowsPerStripe, 1)) % StripeColors.Num()];
		const float Y = -Size.Y * 0.5f + (Row + 0.5f) * RowSpacing;
		for (int32 Col = 0; Col < Cols; ++Col)
		{
			const float X = -Size.X * 0.5f + (Col + 0.5f) * PlantSpacing;
			const FVector Local(X + Random.FRandRange(-Jitter, Jitter), Y + Random.FRandRange(-Jitter, Jitter), 0.0f);
			const FVector World = ActorXf.TransformPosition(Local) + FVector(0.0f, 0.0f, ZOffset);
			const float S = Random.FRandRange(ScaleMin, ScaleMax);
			const FRotator Rot(Random.FRandRange(-6.0f, 6.0f), Random.FRandRange(0.0f, 360.0f), Random.FRandRange(-6.0f, 6.0f));
			const int32 Variant = Random.RandRange(0, Variants.Num() - 1);

			const FIntPoint Key(FMath::FloorToInt(World.X / ChunkSize), FMath::FloorToInt(World.Y / ChunkSize));
			TArray<FPending>& PerVariant = Pending.FindOrAdd(Key);
			if (PerVariant.Num() == 0)
			{
				PerVariant.SetNum(Variants.Num());
			}
			FPending& P = PerVariant[Variant];
			P.Transforms.Add(FTransform(Rot, World, BaseScale * S));
			// Slight per-plant variation in hue and value keeps a field alive.
			const float V = float(Random.FRandRange(0.85f, 1.1f));
			const float G = float(Random.FRandRange(0.9f, 1.05f));
			P.Custom.Append({ StripeColor.R * V, StripeColor.G * V * G, StripeColor.B * V });
		}
	}

	for (TPair<FIntPoint, TArray<FPending>>& Pair : Pending)
	{
		int32* Existing = ChunkLookup.Find(Pair.Key);
		int32 ChunkIndex;
		if (Existing)
		{
			ChunkIndex = *Existing;
		}
		else
		{
			ChunkIndex = Chunks.AddDefaulted();
			ChunkLookup.Add(Pair.Key, ChunkIndex);
			Chunks[ChunkIndex].Bounds = FBox(ForceInit);
			for (UStaticMesh* Mesh : Variants)
			{
				Chunks[ChunkIndex].Variants.Add(MakeInstancer(Mesh, OverrideMaterial));
			}
		}
		FChunk& Chunk = Chunks[ChunkIndex];
		for (int32 v = 0; v < Pair.Value.Num() && v < Chunk.Variants.Num(); ++v)
		{
			FPending& P = Pair.Value[v];
			if (P.Transforms.Num() == 0)
			{
				continue;
			}
			UInstancedStaticMeshComponent* ISM = Chunk.Variants[v];
			const int32 First = ISM->GetInstanceCount();
			ISM->AddInstances(P.Transforms, /*bShouldReturnIndices=*/ false, /*bWorldSpace=*/ true);
			for (int32 i = 0; i < P.Transforms.Num(); ++i)
			{
				ISM->SetCustomData(First + i, MakeArrayView(&P.Custom[i * 3], 3), /*bMarkRenderStateDirty=*/ false);
				Chunk.Bounds += P.Transforms[i].GetLocation();
			}
			ISM->MarkRenderStateDirty();
			InstanceCount += P.Transforms.Num();
		}
		Chunk.Bounds = Chunk.Bounds.ExpandBy(FVector(100.0f, 100.0f, 100.0f));
		FieldBounds += Chunk.Bounds;
	}
}

float AStormFodderField::CaptureInSphere(const FVector& Center, float Radius, int32 MaxCount, FFodderCaptureFn OnCapture)
{
	if (InstanceCount == 0 || !FieldBounds.ExpandBy(Radius).IsInsideXY(Center))
	{
		return 0.0f;
	}

	float Mass = 0.0f;
	int32 Captured = 0;
	const FBox Query(Center - FVector(Radius), Center + FVector(Radius));
	for (FChunk& Chunk : Chunks)
	{
		if (Captured >= MaxCount)
		{
			break;
		}
		if (!Chunk.Bounds.IntersectXY(Query))
		{
			continue;
		}
		for (UInstancedStaticMeshComponent* ISM : Chunk.Variants)
		{
			if (!ISM || ISM->GetInstanceCount() == 0)
			{
				continue;
			}
			// Test in 2D: anything under the funnel goes, whatever its height.
			TArray<int32> Hits;
			const int32 Num = ISM->GetInstanceCount();
			const float R2 = Radius * Radius;
			for (int32 i = 0; i < Num && Captured + Hits.Num() < MaxCount; ++i)
			{
				FTransform Xf;
				ISM->GetInstanceTransform(i, Xf, /*bWorldSpace=*/ true);
				if (FVector::DistSquared2D(Xf.GetLocation(), Center) <= R2)
				{
					Hits.Add(i);
				}
			}
			if (Hits.Num() == 0)
			{
				continue;
			}
			const int32 NumCustom = ISM->NumCustomDataFloats;
			for (int32 Index : Hits)
			{
				FTransform Xf;
				ISM->GetInstanceTransform(Index, Xf, true);
				FLinearColor Color = FLinearColor::White;
				if (NumCustom >= 3 && ISM->PerInstanceSMCustomData.Num() >= (Index + 1) * NumCustom)
				{
					const float* C = &ISM->PerInstanceSMCustomData[Index * NumCustom];
					Color = FLinearColor(C[0], C[1], C[2]);
				}
				OnCapture(ISM->GetStaticMesh(), Xf, Color);
			}
			Hits.Sort([](int32 A, int32 B) { return A > B; });
			ISM->RemoveInstances(Hits, /*bInstanceArrayAlreadySortedInReverseOrder=*/ true);
			Captured += Hits.Num();
			Mass += Hits.Num() * MassPerInstanceKg;
		}
	}
	InstanceCount -= Captured;
	return Mass;
}

bool AStormFodderField::GetRandomPlantLocation(FRandomStream& Random, FVector& OutLocation) const
{
	if (InstanceCount <= 0 || Chunks.Num() == 0)
	{
		return false;
	}
	for (int32 Attempt = 0; Attempt < 12; ++Attempt)
	{
		const FChunk& Chunk = Chunks[Random.RandRange(0, Chunks.Num() - 1)];
		for (const TObjectPtr<UInstancedStaticMeshComponent>& ISM : Chunk.Variants)
		{
			if (ISM && ISM->GetInstanceCount() > 0)
			{
				FTransform Xf;
				ISM->GetInstanceTransform(Random.RandRange(0, ISM->GetInstanceCount() - 1), Xf, true);
				OutLocation = Xf.GetLocation();
				return true;
			}
		}
	}
	return false;
}
