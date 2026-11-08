#include "StormFunnelComponent.h"

#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

UStormFunnelComponent::UStormFunnelComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

void UStormFunnelComponent::BeginPlay()
{
	Super::BeginPlay();

	// A dust devil is a tall, twisting column of dust; a tornado adds the condensation funnel and wall cloud.
	//        name              material                 rBot   rTop   prof  height base    sway  bulge  condensation
	AddLayer(TEXT("DustColumn"), TEXT("MI_Funnel_Sheath"),   0.70f, 2.60f, 1.8f, 1.00f, 0.00f,  1.0f, 0.15f, 0.0f);
	AddLayer(TEXT("Core"),      TEXT("MI_Funnel_Core"),      0.30f, 1.70f, 2.4f, 1.00f, 0.00f,  1.0f, 0.0f,  1.0f);
	// Ground debris cloud: a billowing dome, widest at the ground.
	AddLayer(TEXT("Dust"),      TEXT("MI_Funnel_Dust"),      3.00f, 0.90f, 0.55f, 0.16f, -0.01f, 0.25f, 0.5f, 0.0f);
	AddLayer(TEXT("WallCloud"), TEXT("MI_Funnel_WallCloud"), 2.20f, 7.50f, 0.5f, 0.12f, 0.93f,  0.4f, -0.6f, 1.0f);

	for (FFunnelLayer& Layer : Layers)
	{
		BuildLayer(Layer, true);
	}
}

void UStormFunnelComponent::AddLayer(const TCHAR* Name, const TCHAR* MaterialPath, float RBottom, float RTop, float Profile, float Height, float Base, float Sway, float Bulge, float CondensationWeight)
{
	FFunnelLayer& Layer = Layers.AddDefaulted_GetRef();
	Layer.RadiusBottom = RBottom;
	Layer.RadiusTop = RTop;
	Layer.Profile = Profile;
	Layer.Height = Height;
	Layer.Base = Base;
	Layer.Sway = Sway;
	Layer.Bulge = Bulge;
	Layer.CondensationWeight = CondensationWeight;

	UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(GetOwner(), Name);
	Mesh->SetupAttachment(this);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCastShadow(false);
	Mesh->bUseAsyncCooking = true;
	Mesh->RegisterComponent();
	const FString Path = FString::Printf(TEXT("/Game/Generated/Materials/Instances/%s.%s"), MaterialPath, MaterialPath);
	if (UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, *Path))
	{
		Layer.Material = UMaterialInstanceDynamic::Create(Mat, this);
		float Opacity = 1.0f;
		Mat->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Opacity")), Opacity);
		Layer.BaseOpacity = Opacity;
		Mesh->SetMaterial(0, Layer.Material);
	}
	Layer.Mesh = Mesh;
}

FVector2D UStormFunnelComponent::CenterOffset(float V) const
{
	// Ropey sway: two slow waves travelling up the funnel, growing with height,
	// plus the top lagging behind the storm's motion like a real tornado tilting.
	const float W = CoreRadius;
	const float Amp = W * 1.6f * FMath::Pow(V, 1.3f);
	const float X = FMath::Sin(Time * 0.7f + V * 3.1f) * Amp + FMath::Sin(Time * 1.9f + V * 7.0f) * Amp * 0.25f;
	const float Y = FMath::Cos(Time * 0.53f + V * 2.6f) * Amp + FMath::Cos(Time * 1.6f + V * 6.0f) * Amp * 0.25f;
	const FVector2D Lag = -FVector2D(SmoothedVelocity) * 0.6f * FMath::Pow(V, 1.2f);
	return FVector2D(X, Y) + Lag;
}

void UStormFunnelComponent::BuildLayer(FFunnelLayer& Layer, bool bCreate)
{
	if (!Layer.Mesh)
	{
		return;
	}

	TArray<FVector> Vertices;
	TArray<FVector> Normals;
	TArray<FVector2D> UVs;
	TArray<FLinearColor> Colors;
	TArray<FProcMeshTangent> Tangents;
	TArray<int32> Triangles;
	const int32 Cols = Segments + 1;
	Vertices.Reserve(Cols * (Rings + 1));
	Normals.Reserve(Cols * (Rings + 1));
	UVs.Reserve(Cols * (Rings + 1));

	const float H = FunnelHeight * Layer.Height;
	const float Base = FunnelHeight * Layer.Base;
	for (int32 r = 0; r <= Rings; ++r)
	{
		const float V = float(r) / Rings;
		const float FunnelV = (Base + V * H) / FMath::Max(FunnelHeight, 1.0f);
		const float Radius = CoreRadius * (Layer.RadiusBottom + (Layer.RadiusTop - Layer.RadiusBottom) * FMath::Pow(V, Layer.Profile)
			+ Layer.Bulge * FMath::Sin(V * PI));
		const FVector2D Center = CenterOffset(FMath::Clamp(FunnelV, 0.0f, 1.0f)) * Layer.Sway;
		const float Z = Base + V * H;
		// Slope of the profile for normals.
		const float dR = CoreRadius * (Layer.RadiusTop - Layer.RadiusBottom) * Layer.Profile * FMath::Pow(FMath::Max(V, 0.001f), Layer.Profile - 1.0f) / FMath::Max(H, 1.0f);
		for (int32 s = 0; s <= Segments; ++s)
		{
			const float U = float(s) / Segments;
			const float A = U * 2.0f * PI;
			const FVector2D Dir(FMath::Cos(A), FMath::Sin(A));
			Vertices.Add(FVector(Center.X + Dir.X * Radius, Center.Y + Dir.Y * Radius, Z));
			Normals.Add(FVector(Dir.X, Dir.Y, -dR).GetSafeNormal());
			UVs.Add(FVector2D(U, V));
		}
	}
	if (bCreate)
	{
		Triangles.Reserve(Segments * Rings * 6);
		for (int32 r = 0; r < Rings; ++r)
		{
			for (int32 s = 0; s < Segments; ++s)
			{
				const int32 A = r * Cols + s;
				const int32 B = A + 1;
				const int32 C = A + Cols;
				const int32 D = C + 1;
				Triangles.Append({ A, C, B, B, C, D });
			}
		}
		Layer.Mesh->CreateMeshSection_LinearColor(0, Vertices, Triangles, Normals, UVs, Colors, Tangents, false);
	}
	else
	{
		Layer.Mesh->UpdateMeshSection_LinearColor(0, Vertices, Normals, UVs, Colors, Tangents);
	}
}

void UStormFunnelComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	Time += DeltaTime;
	SmoothedVelocity = FMath::VInterpTo(SmoothedVelocity, StormVelocity, DeltaTime, 0.8f);

	for (int32 i = 0; i < Layers.Num(); ++i)
	{
		FFunnelLayer& Layer = Layers[i];
		// The condensation funnel and wall cloud only form once the storm is a real tornado.
		const float Visibility = FMath::Lerp(1.0f, FMath::SmoothStep(0.0f, 1.0f, Condensation), Layer.CondensationWeight) * Fade;
		const bool bLayerVisible = Visibility > 0.01f;
		Layer.Mesh->SetVisibility(bLayerVisible);
		if (bLayerVisible)
		{
			if (Layer.Material)
			{
				Layer.Material->SetScalarParameterValue(TEXT("Opacity"), Layer.BaseOpacity * Visibility);
			}
			BuildLayer(Layer, false);
		}
	}
}
