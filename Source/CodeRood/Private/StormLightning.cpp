#include "StormLightning.h"

#include "Components/DirectionalLightComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "StormPawn.h"

AStormLightning::AStormLightning()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));

	Bolt = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Bolt"));
	Bolt->SetupAttachment(GetRootComponent());
	Bolt->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Bolt->SetCastShadow(false);
	Bolt->SetVisibility(false);

	// A second, cold sun from high above that only exists for a fraction of a second.
	Flash = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Flash"));
	Flash->SetupAttachment(GetRootComponent());
	Flash->SetMobility(EComponentMobility::Movable);
	Flash->SetIntensity(0.0f);
	Flash->SetLightColor(FLinearColor(0.78f, 0.86f, 1.0f));
	Flash->SetCastShadows(false);
	Flash->SetAtmosphereSunLight(false);
	Flash->SetRelativeRotation(FRotator(-62.0f, 40.0f, 0.0f));
}

void AStormLightning::BeginPlay()
{
	Super::BeginPlay();
	Random.Initialize(int32(FPlatformTime::Cycles()));
	if (UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Generated/Materials/M_Bolt.M_Bolt")))
	{
		BoltMaterial = UMaterialInstanceDynamic::Create(Mat, this);
		Bolt->SetMaterial(0, BoltMaterial);
	}
	if (CloudMaterial)
	{
		CloudMaterial->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Storm_LightningColor")), CloudLightningDefault);
	}
	NextStrikeTime = 6.0f;
}

float AStormLightning::FlashCurve(float T)
{
	// Return strokes: bright, dip, bright again, fading flicker. T in seconds since the strike.
	if (T < 0.0f || T > 0.55f)
	{
		return 0.0f;
	}
	if (T < 0.06f) return 1.0f;
	if (T < 0.11f) return 0.15f;
	if (T < 0.17f) return 0.85f;
	if (T < 0.22f) return 0.1f;
	if (T < 0.30f) return 0.5f;
	return FMath::Lerp(0.3f, 0.0f, (T - 0.30f) / 0.25f);
}

void AStormLightning::BuildBolt(const FVector& Top, const FVector& Bottom, const FVector& ViewLocation, int32 Seed)
{
	FRandomStream R(Seed);
	TArray<FVector> Verts;
	TArray<int32> Tris;
	TArray<FVector> Normals;
	TArray<FVector2D> UVs;
	TArray<FLinearColor> Colors;
	TArray<FProcMeshTangent> Tangents;

	auto AddStrand = [&](TArray<FVector> Points, float Width)
	{
		for (int32 i = 0; i < Points.Num(); ++i)
		{
			const FVector Dir = (Points[FMath::Min(i + 1, Points.Num() - 1)] - Points[FMath::Max(i - 1, 0)]).GetSafeNormal();
			const FVector ToView = (ViewLocation - Points[i]).GetSafeNormal();
			const FVector Side = FVector::CrossProduct(Dir, ToView).GetSafeNormal() * Width * (1.0f - 0.5f * float(i) / Points.Num());
			const int32 Base = Verts.Num();
			Verts.Add(Points[i] - Side);
			Verts.Add(Points[i] + Side);
			Normals.Add(ToView);
			Normals.Add(ToView);
			UVs.Add(FVector2D(float(i) / Points.Num(), 0.0f));
			UVs.Add(FVector2D(float(i) / Points.Num(), 1.0f));
			if (i > 0)
			{
				Tris.Append({ Base - 2, Base, Base - 1, Base - 1, Base, Base + 1 });
			}
		}
	};

	// Main channel: jagged steps down from the cloud base.
	TArray<FVector> Main;
	const int32 Steps = 28;
	FVector P = Top;
	const float Length = FVector::Dist(Top, Bottom);
	for (int32 i = 0; i <= Steps; ++i)
	{
		const float A = float(i) / Steps;
		const FVector Ideal = FMath::Lerp(Top, Bottom, A);
		const float Jitter = Length * 0.035f;
		P = FMath::Lerp(P, Ideal, 0.55f) + FVector(R.FRandRange(-Jitter, Jitter), R.FRandRange(-Jitter, Jitter), 0.0f);
		if (i == Steps)
		{
			P = Bottom;
		}
		Main.Add(P);
	}
	const float Width = FMath::Clamp(Length * 0.004f, 40.0f, 400.0f);
	AddStrand(Main, Width);

	// A few forks peeling off the upper half.
	const int32 Forks = R.RandRange(2, 4);
	for (int32 f = 0; f < Forks; ++f)
	{
		const int32 From = R.RandRange(2, Steps / 2);
		TArray<FVector> Fork;
		FVector Q = Main[From];
		const FVector Away = FVector(R.FRandRange(-1.0f, 1.0f), R.FRandRange(-1.0f, 1.0f), -1.2f).GetSafeNormal();
		for (int32 i = 0; i < 9; ++i)
		{
			Fork.Add(Q);
			Q += Away * Length * 0.03f + FVector(R.FRandRange(-1.0f, 1.0f), R.FRandRange(-1.0f, 1.0f), 0.0f) * Length * 0.02f;
		}
		AddStrand(Fork, Width * 0.45f);
	}

	Bolt->ClearMeshSection(0);
	Bolt->CreateMeshSection_LinearColor(0, Verts, Tris, Normals, UVs, Colors, Tangents, false);
}

void AStormLightning::Strike(const FVector& StormLocation, float CoreRadius, float FunnelHeight)
{
	// Strike the polder some distance from the funnel, on the camera's side more often than not.
	const float Angle = Random.FRandRange(0.0f, 2.0f * PI);
	const float Dist = Random.FRandRange(CoreRadius * 4.0f, CoreRadius * 14.0f);
	const FVector Ground = StormLocation + FVector(FMath::Cos(Angle) * Dist, FMath::Sin(Angle) * Dist, 0.0f);
	const FVector Cloud = Ground + FVector(Random.FRandRange(-1.0f, 1.0f) * Dist * 0.3f, Random.FRandRange(-1.0f, 1.0f) * Dist * 0.3f, FunnelHeight * 1.1f);
	FVector View = Ground;
	if (APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0))
	{
		View = Cam->GetCameraLocation();
	}
	BuildBolt(Cloud, Ground, View, Random.RandHelper(1 << 30));
	StrikeAge = 0.0f;
	StrikePeak = Random.FRandRange(0.6f, 1.0f);
	Bolt->SetVisibility(true);
}

void AStormLightning::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	Time += DeltaTime;

	const AStormPawn* Storm = Cast<AStormPawn>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!Storm)
	{
		return;
	}

	// Lightning starts at Code Oranje and gets frequent at Code Rood.
	const float Activity = Storm->IsDissipating() ? 0.0f : FMath::Clamp((Storm->GetAbsorbedKg() - 4000.0f) / 56000.0f, 0.0f, 1.0f);
	if (Activity > 0.0f && Time >= NextStrikeTime)
	{
		Strike(Storm->GetActorLocation(), Storm->GetCoreRadius(), Storm->GetFunnelHeight());
		NextStrikeTime = Time + FMath::Lerp(14.0f, 3.5f, Activity) * Random.FRandRange(0.6f, 1.4f);
	}
	else if (Activity <= 0.0f)
	{
		NextStrikeTime = FMath::Max(NextStrikeTime, Time + 2.0f);
	}

	StrikeAge += DeltaTime;
	const float F = FlashCurve(StrikeAge) * StrikePeak;
	Flash->SetIntensity(F * 9.0f);
	if (BoltMaterial)
	{
		BoltMaterial->SetScalarParameterValue(TEXT("Brightness"), F * 60.0f);
	}
	if (CloudMaterial)
	{
		CloudMaterial->SetVectorParameterValue(TEXT("Storm_LightningColor"), CloudLightningDefault + FLinearColor(1.0f, 1.1f, 1.4f) * F * 8.0f);
	}
	if (StrikeAge > 0.6f && Bolt->IsVisible())
	{
		Bolt->SetVisibility(false);
	}
}
