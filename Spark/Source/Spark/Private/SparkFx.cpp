#include "SparkFx.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "SparkFlow.h"
#include "SparkProfile.h"
#include "SparkTypes.h"

int32 Spark::LevelIndex = 0;
bool Spark::bHighContrast = false;

int32 Spark::Biome()
{
	static int32 Forced = -2;
	if (Forced == -2)
	{
		Forced = -1;
		FParse::Value(FCommandLine::Get(), TEXT("biome="), Forced);
	}
	if (FSparkFlow::IsHub())
	{
		return 4;   // the workshop behind the menus
	}
	if (Forced >= 0)
	{
		return FMath::Clamp(Forced, 0, 3);
	}
	const TConstArrayView<FSparkLevelInfo> Levels = SparkData::Levels();
	const FString Name = Levels.IsValidIndex(LevelIndex) ? Levels[LevelIndex].Biome : TEXT("sump");
	return Name == TEXT("glasshouse") ? 1 : (Name == TEXT("datacore") ? 2 : (Name == TEXT("cleanroom") ? 3 : 0));
}

const TCHAR* Spark::BiomePrefix()
{
	static const TCHAR* Prefixes[] = { TEXT(""), TEXT("gh_"), TEXT("dc_"), TEXT("cr_"), TEXT("") };
	return Prefixes[Biome()];
}

UStaticMesh* Spark::Shape(const TCHAR* Name)
{
	return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"), Name, Name));
}

UMaterialInterface* Spark::Material(const TCHAR* Name)
{
	const FString Path = FString::Printf(TEXT("/Game/Generated/Materials/%s"), Name);
	if (!FPackageName::DoesPackageExist(Path))
	{
		return nullptr;
	}
	return LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("%s.%s"), *Path, Name));
}

UStaticMesh* Spark::KitMesh(const TCHAR* Name, bool bThemed)
{
	// Looked up many times; the answer never changes while the game runs.
	static TMap<FString, TWeakObjectPtr<UStaticMesh>> Known;
	auto Find = [](const FString& Short) -> UStaticMesh*
	{
		if (const TWeakObjectPtr<UStaticMesh>* Found = Known.Find(Short))
		{
			if (Found->IsValid() || Found->IsExplicitlyNull())
			{
				return Found->Get();
			}
		}
		const FString Path = FString::Printf(TEXT("/Game/Generated/Kit/SM_%s"), *Short);
		UStaticMesh* Mesh = FPackageName::DoesPackageExist(Path) ? LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("%s.SM_%s"), *Path, *Short)) : nullptr;
		Known.Add(Short, Mesh);
		return Mesh;
	};
	// The place's own version of the piece first ("gh_lamp_post"), then the dark-hall original.
	const TCHAR* Prefix = BiomePrefix();
	if (bThemed && Prefix[0] != 0)
	{
		if (UStaticMesh* Themed = Find(FString(Prefix) + Name))
		{
			return Themed;
		}
	}
	return Find(Name);
}

ASparkFx::ASparkFx()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	Instances = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Instances"));
	SetRootComponent(Instances);
	Instances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Instances->SetCastShadow(false);
	Instances->NumCustomDataFloats = 3;
	Instances->SetMobility(EComponentMobility::Movable);
	Random.Initialize(7);
}

ASparkFx* ASparkFx::Get(const UObject* WorldContext)
{
	if (const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr)
	{
		for (TActorIterator<ASparkFx> It(World); It; ++It)
		{
			return *It;
		}
	}
	return nullptr;
}

void ASparkFx::BeginPlay()
{
	Super::BeginPlay();
	Instances->SetStaticMesh(Spark::Shape(TEXT("Sphere")));
	if (UMaterialInterface* Mat = Spark::Material(TEXT("M_GlowInst")))
	{
		Instances->SetMaterial(0, Mat);
	}
	Particles.SetNum(PoolSize);
	Transforms.Init(FTransform(FQuat::Identity, FVector(0, 0, -100000), FVector::ZeroVector), PoolSize);
	Instances->AddInstances(Transforms, false, true);
}

void ASparkFx::Emit(const FVector& Location, const FVector& Velocity, float Life, float Size, const FLinearColor& Color, float Gravity, float Drag, bool bSoft)
{
	if (Particles.Num() == 0)
	{
		return;
	}
	FParticle& P = Particles[Next];
	P.Pos = Location;
	P.Vel = Velocity;
	P.Age = 0.0f;
	P.Life = Life;
	P.Size = Size;
	P.Gravity = Gravity;
	P.Drag = Drag;
	P.bSoft = bSoft;
	const float Custom[3] = { Color.R, Color.G, Color.B };
	Instances->SetCustomData(Next, MakeArrayView(Custom, 3), false);
	Next = (Next + 1) % PoolSize;
}

void ASparkFx::Burst(const FVector& Location, int32 Count, float SpeedMin, float SpeedMax, float Life, float Size, const FLinearColor& Color, float Gravity, const FVector& Bias)
{
	for (int32 i = 0; i < Count; ++i)
	{
		// Mostly in the gameplay plane, with a little depth.
		FVector Dir(Random.FRandRange(-1.0f, 1.0f), Random.FRandRange(-0.35f, 0.35f), Random.FRandRange(-1.0f, 1.0f));
		Dir.Normalize();
		const float Tint = Random.FRandRange(0.6f, 1.4f);
		Emit(Location, Dir * Random.FRandRange(SpeedMin, SpeedMax) + Bias, Life * Random.FRandRange(0.5f, 1.2f), Size * Random.FRandRange(0.6f, 1.3f), Color * Tint, Gravity, 1.5f);
	}
}

void ASparkFx::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (Particles.Num() == 0)
	{
		return;
	}

	// Ambient dust drifting in the light.
	AmbientTimer += DeltaTime;
	while (AmbientTimer > 0.02f)
	{
		AmbientTimer -= 0.02f;
		const FVector Offset(Random.FRandRange(-1400.0f, 1400.0f), Random.FRandRange(-320.0f, 260.0f), Random.FRandRange(-500.0f, 700.0f));
		const FVector Vel(Random.FRandRange(-14.0f, 14.0f), Random.FRandRange(-6.0f, 6.0f), Random.FRandRange(2.0f, 22.0f));
		Emit(AmbientCenter + Offset, Vel, Random.FRandRange(3.0f, 6.0f), Random.FRandRange(1.2f, 3.0f), AmbientColor * Random.FRandRange(0.3f, 1.0f), 0.0f, 0.0f, true);
	}

	for (int32 i = 0; i < PoolSize; ++i)
	{
		FParticle& P = Particles[i];
		if (P.Life <= 0.0f)
		{
			continue;
		}
		P.Age += DeltaTime;
		if (P.Age >= P.Life)
		{
			P.Life = 0.0f;
			Transforms[i].SetScale3D(FVector::ZeroVector);
			continue;
		}
		P.Vel.Z += P.Gravity * DeltaTime;
		P.Vel *= FMath::Max(0.0f, 1.0f - P.Drag * DeltaTime);
		P.Pos += P.Vel * DeltaTime;
		const float T = P.Age / P.Life;
		// Soft motes breathe in and out; sparks start hot and shrink.
		const float Fade = P.bSoft ? FMath::Sin(T * PI) : (1.0f - T * T);
		const float S = P.Size * Fade * 0.01f;
		const float Speed = P.Vel.Size();
		const float Stretch = P.bSoft ? 1.0f : 1.0f + FMath::Min(Speed * 0.006f, 7.0f);
		const FQuat Rot = Speed > 1.0f ? FRotationMatrix::MakeFromX(P.Vel).ToQuat() : FQuat::Identity;
		Transforms[i] = FTransform(Rot, P.Pos, FVector(S * Stretch, S, S));
	}
	Instances->BatchUpdateInstancesTransforms(0, Transforms, true, true, true);
}
