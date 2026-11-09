#include "SparkLevel.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "SparkCharacter.h"
#include "SparkEvents.h"
#include "SparkFx.h"

DEFINE_LOG_CATEGORY_STATIC(LogSparkLevel, Log, All);

namespace
{
	const TCHAR* LevelText =
#include "Levels/Level01.inl"
		;

}

ASparkLevel::ASparkLevel()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	Random.Initialize(2026);
}

ASparkLevel* ASparkLevel::Get(const UObject* WorldContext)
{
	if (const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr)
	{
		for (TActorIterator<ASparkLevel> It(World); It; ++It)
		{
			return *It;
		}
	}
	return nullptr;
}

TCHAR ASparkLevel::Cell(int32 X, int32 Y) const
{
	if (Y < 0 || Y >= Height || X < 0)
	{
		return TEXT(' ');
	}
	const FString& Row = Rows[Y];
	return X < Row.Len() ? Row[X] : TEXT(' ');
}

TCHAR ASparkLevel::CellAt(const FVector& Location) const
{
	return Cell(FMath::FloorToInt(Location.X / Spark::Cell), FMath::FloorToInt(Location.Z / Spark::Cell));
}

UStaticMeshComponent* ASparkLevel::AddMesh(UStaticMesh* Mesh, const FTransform& Transform, UMaterialInterface* Material, bool bCollide, bool bShadow)
{
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
	C->SetStaticMesh(Mesh);
	if (Material)
	{
		const int32 Slots = FMath::Max(1, C->GetNumMaterials());
		for (int32 i = 0; i < Slots; ++i)
		{
			C->SetMaterial(i, Material);
		}
	}
	C->SetMobility(EComponentMobility::Movable);
	C->SetCollisionProfileName(bCollide ? UCollisionProfile::BlockAll_ProfileName : UCollisionProfile::NoCollision_ProfileName);
	C->SetCastShadow(bShadow);
	C->SetupAttachment(GetRootComponent());
	C->RegisterComponent();
	C->SetWorldTransform(Transform);
	return C;
}

UPointLightComponent* ASparkLevel::AddLight(const FVector& Location, const FLinearColor& Color, float Candelas, float Radius, bool bShadow)
{
	UPointLightComponent* L = NewObject<UPointLightComponent>(this);
	L->SetMobility(EComponentMobility::Movable);
	L->SetIntensityUnits(ELightUnits::Candelas);
	L->SetIntensity(Candelas);
	L->SetLightColor(Color);
	L->SetAttenuationRadius(Radius);
	L->SetCastShadows(bShadow);
	L->SetSourceRadius(12.0f);
	L->SetupAttachment(GetRootComponent());
	L->RegisterComponent();
	L->SetWorldLocation(Location);
	return L;
}

void ASparkLevel::Build()
{
	// Parse: the text is drawn top-down; Rows[0] becomes the bottom row.
	TArray<FString> Lines;
	FString(LevelText).ParseIntoArrayLines(Lines, false);
	while (Lines.Num() > 0 && Lines[0].TrimEnd().IsEmpty())
	{
		Lines.RemoveAt(0);
	}
	while (Lines.Num() > 0 && Lines.Last().TrimEnd().IsEmpty())
	{
		Lines.Pop();
	}
	Height = Lines.Num();
	Rows.SetNum(Height);
	for (int32 i = 0; i < Height; ++i)
	{
		Rows[Height - 1 - i] = Lines[i];
		Width = FMath::Max(Width, Lines[i].Len());
	}

	BuildHull();
	BuildThings();
	BuildBackdrop();
	UE_LOG(LogSparkLevel, Display, TEXT("LogSpark: level %dx%d, %d things, %d motes, %d lamps"), Width, Height, Things.Num(), MoteCount, Lamps.Num());
}

void ASparkLevel::BuildHull()
{
	UStaticMesh* Cube = Spark::Shape(TEXT("Cube"));
	UMaterialInterface* Hull[3] = { Spark::Material(TEXT("MI_Hull_Dark")), Spark::Material(TEXT("MI_Hull_Rust")), Spark::Material(TEXT("MI_Hull_Green")) };
	UMaterialInterface* Bare = Spark::Material(TEXT("MI_Metal_Bare"));
	const float Depth = Spark::FrontY - Spark::BackY;
	const float MidY = (Spark::FrontY + Spark::BackY) * 0.5f;

	Plates = NewObject<UInstancedStaticMeshComponent>(this);
	Plates->SetStaticMesh(Cube);
	Plates->SetMaterial(0, Hull[0]);
	Plates->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Plates->SetMobility(EComponentMobility::Movable);
	Plates->SetupAttachment(GetRootComponent());
	Plates->RegisterComponent();

	// Greedy rectangles: fewer, bigger boxes for collision and rendering.
	TArray<bool> Used;
	Used.Init(false, Width * Height);
	for (int32 Y = Height - 1; Y >= 0; --Y)
	{
		for (int32 X = 0; X < Width; ++X)
		{
			if (!IsHull(X, Y) || Used[Y * Width + X])
			{
				continue;
			}
			int32 W = 1;
			while (IsHull(X + W, Y) && !Used[Y * Width + X + W])
			{
				++W;
			}
			int32 H = 1;
			bool bGrow = true;
			while (bGrow && Y - H >= 0)
			{
				for (int32 i = 0; i < W; ++i)
				{
					if (!IsHull(X + i, Y - H) || Used[(Y - H) * Width + X + i])
					{
						bGrow = false;
						break;
					}
				}
				if (bGrow)
				{
					++H;
				}
			}
			for (int32 j = 0; j < H; ++j)
			{
				for (int32 i = 0; i < W; ++i)
				{
					Used[(Y - j) * Width + X + i] = true;
				}
			}
			const FVector Center((X + W * 0.5f) * Spark::Cell, MidY, (Y + 1 - H * 0.5f) * Spark::Cell);
			const FVector Scale(W, Depth / 100.0f, H);
			AddMesh(Cube, FTransform(FQuat::Identity, Center, Scale), Hull[(X / 9 + Y / 5) % 3], true);
		}
	}

	// Relief on the faces the camera sees: plates, ribs and a bright worn lip on every walkable edge.
	TArray<FTransform> PlateXf;
	for (int32 Y = 0; Y < Height; ++Y)
	{
		for (int32 X = 0; X < Width; ++X)
		{
			if (!IsHull(X, Y))
			{
				continue;
			}
			const FVector C = CellCenter(X, Y);
			const uint32 Hash = HashCombine(GetTypeHash(X * 7919), GetTypeHash(Y * 104729));
			if (Hash % 5 != 0)
			{
				const float Out = 3.0f + (Hash % 4) * 3.0f;
				PlateXf.Add(FTransform(FQuat::Identity, FVector(C.X, Spark::FrontY + Out * 0.5f, C.Z), FVector(0.93f, Out / 100.0f, 0.93f)));
			}
			if (Hash % 7 == 0)
			{
				// A vertical rib.
				PlateXf.Add(FTransform(FQuat::Identity, FVector(C.X - 30.0f, Spark::FrontY + 12.0f, C.Z), FVector(0.1f, 0.24f, 1.0f)));
			}
			if (!IsHull(X, Y + 1) && Cell(X, Y + 1) != 'A' && Cell(X, Y + 1) != 'B')
			{
				// Walkable top: a lip that catches the light.
				AddMesh(Cube, FTransform(FQuat::Identity, FVector(C.X, Spark::FrontY + 6.0f, C.Z + 46.0f), FVector(1.0f, 0.1f, 0.05f)), Bare, false, false);
			}
		}
	}
	Plates->AddInstances(PlateXf, false, true);
}

void ASparkLevel::BuildThings()
{
	UStaticMesh* Cube = Spark::Shape(TEXT("Cube"));
	UStaticMesh* Sphere = Spark::Shape(TEXT("Sphere"));
	UStaticMesh* Cone = Spark::Shape(TEXT("Cone"));
	UStaticMesh* Cylinder = Spark::Shape(TEXT("Cylinder"));
	UMaterialInterface* Glow = Spark::Material(TEXT("M_Glow"));
	UMaterialInterface* Holo = Spark::Material(TEXT("M_Holo"));
	UMaterialInterface* Beam = Spark::Material(TEXT("M_Beam"));
	UMaterialInterface* Bare = Spark::Material(TEXT("MI_Metal_Bare"));
	UMaterialInterface* Dark = Spark::Material(TEXT("MI_Hull_Dark"));

	auto MakeMid = [this](UMaterialInterface* Parent, const FLinearColor& Color, float Intensity) -> UMaterialInstanceDynamic*
	{
		if (!Parent)
		{
			return nullptr;
		}
		UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Parent, this);
		Mid->SetVectorParameterValue(TEXT("Color"), Color);
		Mid->SetScalarParameterValue(TEXT("Intensity"), Intensity);
		Mids.Add(Mid);
		return Mid;
	};

	Spikes = NewObject<UInstancedStaticMeshComponent>(this);
	Spikes->SetStaticMesh(Cone);
	Spikes->SetMaterial(0, Bare);
	Spikes->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Spikes->SetMobility(EComponentMobility::Movable);
	Spikes->SetupAttachment(GetRootComponent());
	Spikes->RegisterComponent();
	TArray<FTransform> SpikeXf;

	TArray<bool> Used;
	Used.Init(false, Width * Height);
	for (int32 Y = 0; Y < Height; ++Y)
	{
		for (int32 X = 0; X < Width; ++X)
		{
			const TCHAR Ch = Cell(X, Y);
			const FVector C = CellCenter(X, Y);
			if (Used[Y * Width + X])
			{
				continue;
			}
			FSparkThing T;
			T.Base = C;
			T.Phase = Random.FRandRange(0.0f, 6.28f);
			switch (Ch)
			{
			case 'S':
				Start = C + FVector(0, 0, 10);
				break;

			case 'A':
			case 'B':
			{
				// Light blocks: merge a horizontal run.
				int32 W = 1;
				while (Cell(X + W, Y) == Ch)
				{
					Used[Y * Width + X + W] = true;
					++W;
				}
				T.Type = ESparkThing::PolarityBlock;
				T.Polarity = Ch == 'A' ? ESparkPolarity::Amber : ESparkPolarity::Cyan;
				const FVector Center((X + W * 0.5f) * Spark::Cell, -60.0f, C.Z);
				const FVector Size(W * Spark::Cell, 220.0f, Spark::Cell * 0.5f);
				T.Mid = MakeMid(Holo, Spark::Color(T.Polarity), 1.0f);
				T.Mesh = AddMesh(Cube, FTransform(FQuat::Identity, Center + FVector(0, 0, 25.0f), Size / 100.0f), T.Mid, true, false);
				T.Bounds = FBox::BuildAABB(Center + FVector(0, 0, 25.0f), Size * 0.5f);
				T.Light = AddLight(Center + FVector(0, 120, 25), Spark::Color(T.Polarity), 0.0f, 500.0f);
				Things.Add(T);
				break;
			}

			case 'a':
			case 'b':
			{
				// Light barriers: merge a vertical run.
				int32 H = 1;
				while (Cell(X, Y + H) == Ch)
				{
					Used[(Y + H) * Width + X] = true;
					++H;
				}
				T.Type = ESparkThing::Barrier;
				T.Polarity = Ch == 'a' ? ESparkPolarity::Amber : ESparkPolarity::Cyan;
				const FVector Center(C.X, -100.0f, (Y + H * 0.5f) * Spark::Cell);
				T.Mid = MakeMid(Beam, Spark::Color(T.Polarity), 30.0f);
				T.Mesh = AddMesh(Cube, FTransform(FQuat::Identity, Center, FVector(0.08f, 3.6f, H)), T.Mid, false, false);
				T.Bounds = FBox::BuildAABB(Center, FVector(14.0f, 200.0f, H * Spark::Cell * 0.5f));
				T.Light = AddLight(Center + FVector(0, 150, 0), Spark::Color(T.Polarity), 40.0f, 700.0f);
				// Emitter blocks above and below.
				AddMesh(Cube, FTransform(FQuat::Identity, FVector(C.X, -100.0f, Y * Spark::Cell + 8.0f), FVector(0.5f, 3.8f, 0.16f)), Dark, false);
				AddMesh(Cube, FTransform(FQuat::Identity, FVector(C.X, -100.0f, (Y + H) * Spark::Cell - 8.0f), FVector(0.5f, 3.8f, 0.16f)), Dark, false);
				Things.Add(T);
				break;
			}

			case '^':
			{
				T.Type = ESparkThing::Spike;
				T.Bounds = FBox::BuildAABB(C - FVector(0, 0, 28.0f), FVector(42.0f, 200.0f, 20.0f));
				for (int32 i = 0; i < 3; ++i)
				{
					for (int32 k = 0; k < 4; ++k)
					{
						const float H = Random.FRandRange(0.45f, 0.7f);
						SpikeXf.Add(FTransform(FQuat::Identity, FVector(C.X - 33.0f + i * 33.0f + Random.FRandRange(-5.0f, 5.0f), Spark::FrontY - 40.0f - k * 90.0f, Y * Spark::Cell + H * 50.0f), FVector(0.3f, 0.3f, H)));
					}
				}
				Things.Add(T);
				break;
			}

			case 'o':
			{
				T.Type = ESparkThing::Mote;
				T.Mid = MakeMid(Glow, FLinearColor(1.0f, 0.85f, 0.5f), 14.0f);
				T.Mesh = AddMesh(Sphere, FTransform(FQuat::Identity, C, FVector(0.2f)), T.Mid, false, false);
				T.Bounds = FBox::BuildAABB(C, FVector(38.0f, 200.0f, 38.0f));
				++MoteCount;
				Things.Add(T);
				break;
			}

			case '*':
			{
				T.Type = ESparkThing::Crystal;
				T.Mid = MakeMid(Glow, FLinearColor(0.75f, 0.5f, 1.0f), 30.0f);
				T.Mesh = AddMesh(Cube, FTransform(FRotator(45.0f, 0.0f, 45.0f), C, FVector(0.34f)), T.Mid, false, false);
				T.Bounds = FBox::BuildAABB(C, FVector(55.0f, 200.0f, 55.0f));
				T.Light = AddLight(C + FVector(0, 80, 0), FLinearColor(0.7f, 0.45f, 1.0f), 25.0f, 450.0f);
				Things.Add(T);
				break;
			}

			case 'C':
			{
				T.Type = ESparkThing::Checkpoint;
				T.bActive = false;
				const FVector Foot(C.X, -120.0f, Y * Spark::Cell);
				AddMesh(Cylinder, FTransform(FQuat::Identity, Foot + FVector(0, 0, 90.0f), FVector(0.14f, 0.14f, 1.8f)), Dark, false);
				T.Mid = MakeMid(Glow, FLinearColor::White, 0.3f);
				T.Mesh = AddMesh(Sphere, FTransform(FQuat::Identity, Foot + FVector(0, 0, 200.0f), FVector(0.42f)), T.Mid, false, false);
				T.Bounds = FBox::BuildAABB(C + FVector(0, 0, 50.0f), FVector(50.0f, 200.0f, 110.0f));
				T.Light = AddLight(Foot + FVector(0, 100, 200.0f), FLinearColor::White, 0.0f, 1400.0f);
				Things.Add(T);
				break;
			}

			case 'E':
			{
				T.Type = ESparkThing::Goal;
				const FVector Foot(C.X, -120.0f, Y * Spark::Cell);
				T.Mid = MakeMid(Glow, FLinearColor(1.0f, 1.0f, 1.0f), 25.0f);
				T.Mesh = AddMesh(Cube, FTransform(FQuat::Identity, Foot + FVector(0, 0, 200.0f), FVector(0.3f, 0.3f, 4.0f)), T.Mid, false, false);
				T.Bounds = FBox::BuildAABB(C + FVector(0, 0, 100.0f), FVector(60.0f, 200.0f, 200.0f));
				T.Light = AddLight(Foot + FVector(0, 150, 200.0f), FLinearColor::White, 150.0f, 2200.0f);
				Things.Add(T);
				break;
			}

			default:
				break;
			}
		}
	}
	Spikes->AddInstances(SpikeXf, false, true);
	SetPolarity(Polarity);
}

void ASparkLevel::BuildBackdrop()
{
	UStaticMesh* Cube = Spark::Shape(TEXT("Cube"));
	UStaticMesh* Cylinder = Spark::Shape(TEXT("Cylinder"));
	UStaticMesh* Sphere = Spark::Shape(TEXT("Sphere"));
	UMaterialInterface* Hull[3] = { Spark::Material(TEXT("MI_Hull_Dark")), Spark::Material(TEXT("MI_Hull_Rust")), Spark::Material(TEXT("MI_Hull_Green")) };
	UMaterialInterface* Brass = Spark::Material(TEXT("MI_Metal_Brass"));
	UMaterialInterface* Glow = Spark::Material(TEXT("M_Glow"));
	const float LevelW = Width * Spark::Cell;
	const float LevelH = Height * Spark::Cell;

	// The wall behind the path, set well back so the walkways stand free of it:
	// big panels at different depths, with tall openings into the deep.
	const float WallY = -900.0f;
	UMaterialInterface* WallMat = Spark::Material(TEXT("MI_Wall"));
	UInstancedStaticMeshComponent* Wall = NewObject<UInstancedStaticMeshComponent>(this);
	Wall->SetStaticMesh(Cube);
	Wall->SetMaterial(0, WallMat ? WallMat : Hull[0]);
	Wall->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Wall->SetMobility(EComponentMobility::Movable);
	Wall->SetupAttachment(GetRootComponent());
	Wall->RegisterComponent();
	TArray<FTransform> WallXf;
	for (float X = -2400.0f; X < LevelW + 2400.0f; X += 400.0f)
	{
		const bool bOpening = FMath::Fmod(FMath::Abs(X) / 400.0f + 2.0f, 9.0f) < 3.0f;
		for (float Z = -800.0f; Z < LevelH + 1600.0f; Z += 400.0f)
		{
			if (bOpening && Z > 300.0f && Z < LevelH - 200.0f)
			{
				continue;
			}
			const float Push = Random.FRand() < 0.35f ? Random.FRandRange(30.0f, 160.0f) : 0.0f;
			WallXf.Add(FTransform(FQuat::Identity, FVector(X + 200.0f, WallY - 60.0f + Push, Z + 200.0f), FVector(3.94f, 1.2f, 3.94f)));
		}
	}
	Wall->AddInstances(WallXf, false, true);

	// Pipes between the wall and the walkways.
	for (int32 i = 0; i < 5; ++i)
	{
		const float Z = 250.0f + i * (LevelH / 5.0f) + Random.FRandRange(-80.0f, 80.0f);
		const float R = Random.FRandRange(0.25f, 0.7f);
		AddMesh(Cylinder, FTransform(FRotator(90.0f, 0.0f, 0.0f), FVector(LevelW * 0.5f, WallY + 90.0f + i * 70.0f, Z), FVector(R, R, (LevelW + 5000.0f) / 100.0f)), i % 2 ? Brass : Hull[1], false);
	}

	// Lamps that wake when the light comes near.
	for (float X = 500.0f; X < LevelW; X += Random.FRandRange(700.0f, 1300.0f))
	{
		const int32 CX = FMath::FloorToInt(X / Spark::Cell);
		// Find the walkway under this column and hang the lamp above it.
		int32 Top = Height - 1;
		while (Top > 0 && !IsHull(CX, Top))
		{
			--Top;
		}
		const FVector Loc(X, -900.0f + 150.0f, (Top + 1) * Spark::Cell + Random.FRandRange(260.0f, 520.0f));
		UMaterialInstanceDynamic* Mid = Glow ? UMaterialInstanceDynamic::Create(Glow, this) : nullptr;
		if (Mid)
		{
			Mid->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.0f, 0.75f, 0.45f));
			Mid->SetScalarParameterValue(TEXT("Intensity"), 0.05f);
			Mids.Add(Mid);
		}
		AddMesh(Cube, FTransform(FQuat::Identity, Loc - FVector(0, 30, 0), FVector(0.5f, 0.3f, 0.7f)), Hull[0], false);
		AddMesh(Sphere, FTransform(FQuat::Identity, Loc + FVector(0, 5, 0), FVector(0.3f, 0.2f, 0.45f)), Mid, false, false);
		FLamp Lamp;
		Lamp.Light = AddLight(Loc + FVector(0, 60, 0), FLinearColor(1.0f, 0.7f, 0.4f), 0.0f, 1300.0f);
		Lamp.Mid = Mid;
		Lamp.Location = Loc;
		Lamp.Target = 0.0f;
		Lamp.Level = 0.0f;
		Lamp.Flicker = Random.FRandRange(0.0f, 10.0f);
		Lamps.Add(Lamp);
	}

	// The deep: pillars, slow giant gears and far lights, fading into fog.
	for (float X = -3000.0f; X < LevelW + 3000.0f; X += Random.FRandRange(700.0f, 1500.0f))
	{
		const float Y = Random.FRandRange(-6000.0f, -1700.0f);
		const float W = Random.FRandRange(1.5f, 4.5f);
		AddMesh(Cube, FTransform(FQuat::Identity, FVector(X, Y, LevelH * 0.5f), FVector(W, W, (LevelH + 6000.0f) / 100.0f)), Hull[Random.RandRange(0, 2)], false);
		if (Random.FRand() < 0.6f)
		{
			// A beam between pillars.
			AddMesh(Cube, FTransform(FQuat::Identity, FVector(X + 600.0f, Y + 50.0f, Random.FRandRange(300.0f, LevelH)), FVector(14.0f, 1.2f, 1.2f)), Hull[1], false);
		}
		if (Random.FRand() < 0.45f)
		{
			const float D = Random.FRandRange(6.0f, 16.0f);
			const FVector Loc(X + 300.0f, Y + 400.0f, Random.FRandRange(400.0f, LevelH + 300.0f));
			UStaticMeshComponent* Gear = AddMesh(Cylinder, FTransform(FRotator(0.0f, 0.0f, 90.0f), Loc, FVector(D, D, 0.8f)), Hull[1], false);
			// Teeth and spokes read the rotation.
			for (int32 t = 0; t < 12; ++t)
			{
				UStaticMeshComponent* Tooth = AddMesh(Cube, FTransform::Identity, Hull[1], false);
				Tooth->AttachToComponent(Gear, FAttachmentTransformRules::KeepRelativeTransform);
				const float A = t * (2.0f * PI / 12.0f);
				Tooth->SetRelativeTransform(FTransform(FRotator(0.0f, FMath::RadiansToDegrees(A), 0.0f), FVector(FMath::Cos(A) * 52.0f, FMath::Sin(A) * 52.0f, 0.0f), FVector(0.14f, 0.1f, 1.0f)));
			}
			Spinners.Add({ Gear, FRotator(0.0f, Random.FRandRange(4.0f, 12.0f) * (Random.FRand() < 0.5f ? -1.0f : 1.0f), 0.0f) });
		}
		if (Random.FRand() < 0.7f)
		{
			// A far light.
			UMaterialInstanceDynamic* Mid = Glow ? UMaterialInstanceDynamic::Create(Glow, this) : nullptr;
			const bool bCyan = Random.FRand() < 0.5f;
			const FLinearColor Col = bCyan ? FLinearColor(0.2f, 0.6f, 1.0f) : FLinearColor(1.0f, 0.5f, 0.2f);
			if (Mid)
			{
				Mid->SetVectorParameterValue(TEXT("Color"), Col);
				Mid->SetScalarParameterValue(TEXT("Intensity"), 40.0f);
				Mids.Add(Mid);
			}
			const FVector Loc(X + W * 50.0f + 20.0f, Y + W * 50.0f + 10.0f, Random.FRandRange(300.0f, LevelH + 600.0f));
			AddMesh(Cube, FTransform(FQuat::Identity, Loc, FVector(0.25f, 0.1f, Random.FRandRange(0.5f, 3.0f))), Mid, false, false);
			AddLight(Loc + FVector(0, 80, 0), Col, 400.0f, 2600.0f);
		}
	}

	// Dark shapes close to the camera for depth.
	for (float X = 400.0f; X < LevelW; X += Random.FRandRange(1400.0f, 2600.0f))
	{
		const float R = Random.FRandRange(0.4f, 0.9f);
		AddMesh(Cylinder, FTransform(FQuat::Identity, FVector(X, 620.0f, LevelH * 0.5f), FVector(R, R, (LevelH + 3000.0f) / 100.0f)), Hull[0], false);
	}
}

void ASparkLevel::SetPolarity(ESparkPolarity NewPolarity)
{
	Polarity = NewPolarity;
}

void ASparkLevel::UpdateThing(FSparkThing& T, ASparkCharacter* Player, const FBox& PlayerBox, float DeltaTime)
{
	const bool bTouch = T.Bounds.Intersect(PlayerBox);
	ASparkFx* Fx = ASparkFx::Get(this);
	switch (T.Type)
	{
	case ESparkThing::PolarityBlock:
	{
		const bool bWant = T.Polarity == Polarity;
		// Never turn solid around the player: wait until they've left.
		if (bWant && !T.bSolid && !T.Bounds.ExpandBy(FVector(6.0f, 0.0f, 6.0f)).Intersect(PlayerBox))
		{
			T.bSolid = true;
		}
		else if (!bWant)
		{
			T.bSolid = false;
		}
		T.Mesh->SetCollisionEnabled(T.bSolid ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
		T.Timer = FMath::FInterpTo(T.Timer, T.bSolid ? 1.0f : 0.0f, DeltaTime, 10.0f);
		if (T.Mid)
		{
			T.Mid->SetScalarParameterValue(TEXT("Solid"), T.Timer);
		}
		T.Light->SetIntensity(T.Timer * 22.0f);
		break;
	}
	case ESparkThing::Barrier:
	{
		const float Pulse = 0.8f + 0.2f * FMath::Sin(Time * 9.0f + T.Phase);
		if (T.Mid)
		{
			T.Mid->SetScalarParameterValue(TEXT("Intensity"), 30.0f * Pulse);
		}
		if (bTouch && T.Polarity != Polarity)
		{
			Player->Die();
		}
		else if (bTouch && Fx)
		{
			FSparkEvents::Send(ESparkEvent::BarrierPassed, 0.0f, Player->GetActorLocation());
			Fx->Burst(Player->GetActorLocation(), 2, 100.0f, 500.0f, 0.4f, 5.0f, Spark::Color(T.Polarity) * 20.0f, 0.0f);
		}
		break;
	}
	case ESparkThing::Spike:
		if (bTouch)
		{
			Player->Die();
		}
		break;
	case ESparkThing::Mote:
		if (!T.bActive)
		{
			break;
		}
		T.Mesh->SetWorldLocation(T.Base + FVector(0, 0, FMath::Sin(Time * 2.5f + T.Phase) * 10.0f));
		if (bTouch)
		{
			T.bActive = false;
			T.Mesh->SetVisibility(false);
			Player->CollectMote();
			if (Fx)
			{
				Fx->Burst(T.Base, 24, 150.0f, 700.0f, 0.6f, 5.0f, FLinearColor(1.0f, 0.85f, 0.5f) * 30.0f, 300.0f);
			}
		}
		break;
	case ESparkThing::Crystal:
		T.Mesh->SetWorldRotation(FRotator(45.0f, Time * 90.0f + T.Phase * 57.0f, 45.0f));
		T.Mesh->SetWorldLocation(T.Base + FVector(0, 0, FMath::Sin(Time * 2.0f + T.Phase) * 12.0f));
		if (!T.bActive)
		{
			T.Timer -= DeltaTime;
			if (T.Timer <= 0.0f)
			{
				T.bActive = true;
				T.Mesh->SetVisibility(true);
				T.Light->SetIntensity(25.0f);
			}
		}
		else if (bTouch && Player->RefillDash())
		{
			T.bActive = false;
			T.Timer = 2.5f;
			T.Mesh->SetVisibility(false);
			T.Light->SetIntensity(0.0f);
			if (Fx)
			{
				Fx->Burst(T.Base, 40, 300.0f, 1100.0f, 0.5f, 6.0f, FLinearColor(0.7f, 0.45f, 1.0f) * 30.0f, 0.0f);
			}
		}
		break;
	case ESparkThing::Checkpoint:
		if (!T.bActive && bTouch)
		{
			T.bActive = true;
			T.Polarity = Polarity;
			Player->SetCheckpoint(T.Base + FVector(0, 0, 10.0f));
			if (T.Mid)
			{
				T.Mid->SetVectorParameterValue(TEXT("Color"), Spark::Color(Polarity));
				T.Mid->SetScalarParameterValue(TEXT("Intensity"), 60.0f);
			}
			T.Light->SetLightColor(Spark::Color(Polarity));
			T.Timer = 1.0f;
			if (Fx)
			{
				Fx->Burst(T.Base + FVector(0, 0, 150.0f), 70, 200.0f, 1300.0f, 0.9f, 6.0f, Spark::Color(Polarity) * 30.0f, -300.0f, FVector(0, 0, 500.0f));
			}
		}
		if (T.bActive)
		{
			T.Timer = FMath::Max(0.0f, T.Timer - DeltaTime);
			T.Light->SetIntensity(140.0f + T.Timer * 500.0f);
		}
		break;
	case ESparkThing::Goal:
		if (T.bActive && bTouch)
		{
			T.bActive = false;
			Player->Finish();
			if (Fx)
			{
				Fx->Burst(T.Base + FVector(0, 0, 150.0f), 200, 300.0f, 2000.0f, 1.6f, 7.0f, FLinearColor::White * 30.0f, -200.0f, FVector(0, 0, 600.0f));
			}
		}
		break;
	}
}

void ASparkLevel::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	Time += DeltaTime;

	for (FSpinner& S : Spinners)
	{
		S.Component->AddLocalRotation(S.Rate * DeltaTime);
	}

	ASparkCharacter* Player = Cast<ASparkCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!Player)
	{
		return;
	}
	const FVector P = Player->GetActorLocation();
	const FBox PlayerBox = Player->IsDead() ? FBox(FVector(0, 0, -99999), FVector(1, 1, -99998)) : FBox::BuildAABB(P, FVector(26.0f, 40.0f, 36.0f));
	for (FSparkThing& T : Things)
	{
		UpdateThing(T, Player, PlayerBox, DeltaTime);
	}

	// Lamps wake as the light passes and stay on: the world remembers where you've been.
	const FLinearColor Glow = Spark::Color(Polarity);
	for (FLamp& L : Lamps)
	{
		if (L.Target == 0.0f && FVector::Dist2D(FVector(L.Location.X, 0, 0), FVector(P.X, 0, 0)) < 500.0f && FMath::Abs(L.Location.Z - P.Z) < 900.0f)
		{
			L.Target = 1.0f;
			FSparkEvents::Send(ESparkEvent::LampWoke, 0.0f, L.Location);
			L.Light->SetLightColor(FMath::Lerp(FLinearColor(1.0f, 0.75f, 0.5f), Glow, 0.35f));
			if (ASparkFx* Fx = ASparkFx::Get(this))
			{
				Fx->Burst(L.Location + FVector(0, 30, 0), 14, 80.0f, 420.0f, 0.7f, 4.0f, FLinearColor(1.0f, 0.7f, 0.35f) * 25.0f, -500.0f);
			}
		}
		if (L.Target > 0.0f && L.Level < 0.999f)
		{
			L.Flicker += DeltaTime;
			// Stutter to life like an old tube.
			const float Stutter = L.Level < 0.7f ? (FMath::Sin(L.Flicker * 43.0f) > 0.2f ? 1.0f : 0.25f) : 1.0f;
			L.Level = FMath::FInterpTo(L.Level, 1.0f, DeltaTime, 1.6f);
			L.Light->SetIntensity(220.0f * L.Level * Stutter);
			if (L.Mid)
			{
				L.Mid->SetScalarParameterValue(TEXT("Intensity"), 0.05f + 45.0f * L.Level * Stutter);
			}
		}
	}
}
