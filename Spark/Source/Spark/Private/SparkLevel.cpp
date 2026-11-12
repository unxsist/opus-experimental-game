#include "SparkLevel.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "SparkCharacter.h"
#include "SparkEvents.h"
#include "SparkFlow.h"
#include "SparkFx.h"

DEFINE_LOG_CATEGORY_STATIC(LogSparkLevel, Log, All);

namespace
{
	const TCHAR* LevelTexts[Spark::LevelCount] = {
#include "Levels/Level01.inl"
		,
#include "Levels/Level02.inl"
		,
#include "Levels/Level03.inl"
		,
#include "Levels/Level04.inl"
	};

	// The hub: a strip of workshop floor. The robot hangs over the stand at S.
	const TCHAR* HubText = TEXT(R"LEVEL(
#                                          #
#                                          #
#                                          #
#                                          #
#                                          #
#                                          #
#                                          #
#                                          #
#                                          #
#                                          #
#                   S                      #
############################################
############################################
############################################
############################################
)LEVEL");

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

bool ASparkLevel::HasKit(const TCHAR* Name) const
{
	return Spark::KitMesh(Name) != nullptr;
}

UInstancedStaticMeshComponent* ASparkLevel::Kit(const TCHAR* Name)
{
	if (TObjectPtr<UInstancedStaticMeshComponent>* Found = KitInstances.Find(Name))
	{
		return *Found;
	}
	UStaticMesh* Mesh = Spark::KitMesh(Name);
	if (!Mesh)
	{
		return nullptr;
	}
	UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this);
	C->SetStaticMesh(Mesh);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetMobility(EComponentMobility::Movable);
	C->SetupAttachment(GetRootComponent());
	C->RegisterComponent();
	KitInstances.Add(Name, C);
	return C;
}

USceneComponent* ASparkLevel::AddKit(const TCHAR* Name, const FTransform& Transform, bool bShadow)
{
	UStaticMesh* Mesh = Spark::KitMesh(Name);
	return Mesh ? AddMesh(Mesh, Transform, nullptr, false, bShadow) : nullptr;
}

void ASparkLevel::AddLamp(const TCHAR* KitName, const FTransform& Transform, const FVector& LightLocal, float Candelas)
{
	UMaterialInterface* Glow = Spark::Material(TEXT("M_Glow"));
	UMaterialInstanceDynamic* Mid = Glow ? UMaterialInstanceDynamic::Create(Glow, this) : nullptr;
	if (Mid)
	{
		Mid->SetVectorParameterValue(TEXT("Color"), Spark::Palette().Lamp);
		Mid->SetScalarParameterValue(TEXT("Intensity"), 0.03f);
		Mids.Add(Mid);
	}
	if (UStaticMeshComponent* Mesh = Cast<UStaticMeshComponent>(AddKit(KitName, Transform)))
	{
		if (Mid && Mesh->GetMaterialSlotNames().Contains(FName("Emissive_Lamp")))
		{
			Mesh->SetMaterialByName(FName("Emissive_Lamp"), Mid);
		}
	}
	const FVector LightLoc = Transform.TransformPosition(LightLocal);
	FLamp Lamp;
	Lamp.Light = AddLight(LightLoc + FVector(0, 40, 0), Spark::Palette().Lamp, 0.0f, 1500.0f);
	Lamp.Mid = Mid;
	Lamp.Location = LightLoc;
	Lamp.Target = 0.0f;
	Lamp.Level = 0.0f;
	Lamp.Flicker = Random.FRandRange(0.0f, 10.0f);
	Lamp.Candelas = Candelas;
	Lamps.Add(Lamp);
}

void ASparkLevel::AddGearTrain(const FVector& Location, float Scale, float Speed)
{
	// A large gear driving a medium one: same tooth module, so they mesh at the sum of the pitch radii.
	USceneComponent* Large = AddKit(TEXT("gear_large"), FTransform(FQuat::Identity, Location, FVector(Scale)));
	if (!Large)
	{
		return;
	}
	Spinners.Add({ Large, FRotator(Speed, 0.0f, 0.0f) });
	const float Angle = Random.FRandRange(0.0f, 2.0f * PI);
	const FVector Offset = FVector(FMath::Cos(Angle), 0.0f, FMath::Sin(Angle)) * (285.0f + 135.0f) * Scale;
	if (USceneComponent* Medium = AddKit(TEXT("gear_medium"), FTransform(FRotator(10.0f, 0.0f, 0.0f), Location + Offset + FVector(0, 20.0f * Scale, 0), FVector(Scale))))
	{
		Spinners.Add({ Medium, FRotator(-Speed * 38.0f / 18.0f, 0.0f, 0.0f) });
	}
}

void ASparkLevel::Build()
{
	// Parse: the text is drawn top-down; Rows[0] becomes the bottom row.
	TArray<FString> Lines;
	const bool bHub = FSparkFlow::IsHub();
	FString Text(bHub ? HubText : LevelTexts[FMath::Clamp(Spark::LevelIndex, 0, Spark::LevelCount - 1)]);
	// -levelfile=<path>: try a level without rebuilding the game.
	FString Override;
	if (!bHub && FParse::Value(FCommandLine::Get(), TEXT("levelfile="), Override))
	{
		FString Loaded;
		if (FFileHelper::LoadFileToString(Loaded, *Override))
		{
			Text = Loaded;
			UE_LOG(LogSparkLevel, Display, TEXT("LogSpark: level from %s"), *Override);
		}
		else
		{
			UE_LOG(LogSparkLevel, Warning, TEXT("LogSpark: cannot read %s"), *Override);
		}
	}
	Text.ParseIntoArrayLines(Lines, false);
	while (Lines.Num() > 0 && Lines[0].TrimEnd().IsEmpty())
	{
		Lines.RemoveAt(0);
	}
	while (Lines.Num() > 0 && Lines.Last().TrimEnd().IsEmpty())
	{
		Lines.Pop();
	}
	// Lines that start with ';' are directives (arenas), not map.
	for (int32 i = Lines.Num() - 1; i >= 0; --i)
	{
		if (Lines[i].StartsWith(TEXT(";")))
		{
			Directives.Add(Lines[i].TrimEnd());
			Lines.RemoveAt(i);
		}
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
	BuildPlay();
	if (bHub)
	{
		BuildHub();
	}
	else
	{
		BuildBackdrop();
	}
	UE_LOG(LogSparkLevel, Display, TEXT("LogSpark: level %dx%d, %d things, %d motes, %d lamps"), Width, Height, Things.Num(), MoteCount, Lamps.Num());
}

void ASparkLevel::BuildHull()
{
	UStaticMesh* Cube = Spark::Shape(TEXT("Cube"));
	UMaterialInterface* Hull[3] = { Spark::Material(TEXT("MI_Hull_Dark")), Spark::Material(TEXT("MI_Hull_Rust")), Spark::Material(TEXT("MI_Hull_Green")) };
	const float Depth = Spark::FrontY - Spark::BackY;
	const float MidY = (Spark::FrontY + Spark::BackY) * 0.5f;
	const bool bKit = HasKit(TEXT("hull_block_1x1"));

	// Collision: greedy rectangles, invisible when the modeled tiles are there to be seen instead.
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
			UStaticMeshComponent* Box = AddMesh(Cube, FTransform(FQuat::Identity, Center, FVector(W, Depth / 100.0f, H)), Hull[(X / 9 + Y / 5) % 3], true);
			if (bKit)
			{
				// Still casts the block's shadow and stops light leaking between tiles, but isn't drawn.
				Box->SetVisibility(false);
				Box->SetHiddenInGame(true);
				Box->bCastHiddenShadow = true;
			}
		}
	}
	if (!bKit)
	{
		return;
	}

	// Looks: cover every hull cell with the biggest modeled tile that fits, varied by position.
	struct FTile { const TCHAR* Name; int32 W; int32 H; };
	const FTile Tiles[] = {
		{ TEXT("hull_block_4x2_a"), 4, 2 }, { TEXT("hull_block_4x2_b"), 4, 2 }, { TEXT("hull_block_2x2_a"), 2, 2 }, { TEXT("hull_block_2x2_b"), 2, 2 },
		{ TEXT("hull_block_4x1"), 4, 1 }, { TEXT("hull_block_2x1"), 2, 1 }, { TEXT("hull_block_1x1"), 1, 1 } };
	TMap<FName, TArray<FTransform>> Placed;
	Used.Init(false, Width * Height);
	for (int32 Y = 0; Y < Height; ++Y)
	{
		for (int32 X = 0; X < Width; ++X)
		{
			if (!IsHull(X, Y) || Used[Y * Width + X])
			{
				continue;
			}
			const uint32 Hash = HashCombine(GetTypeHash(X * 7919), GetTypeHash(Y * 104729));
			for (int32 t = 0; t < UE_ARRAY_COUNT(Tiles); ++t)
			{
				const FTile& T = Tiles[t];
				// Skip some candidates by position so big set pieces don't repeat in a rhythm.
				if (T.W * T.H > 1 && (Hash >> (t * 3)) % 4 == 0)
				{
					continue;
				}
				bool bFits = true;
				for (int32 j = 0; j < T.H && bFits; ++j)
				{
					for (int32 i = 0; i < T.W && bFits; ++i)
					{
						bFits = IsHull(X + i, Y + j) && !Used[(Y + j) * Width + X + i];
					}
				}
				if (!bFits)
				{
					continue;
				}
				for (int32 j = 0; j < T.H; ++j)
				{
					for (int32 i = 0; i < T.W; ++i)
					{
						Used[(Y + j) * Width + X + i] = true;
					}
				}
				Placed.FindOrAdd(T.Name).Add(FTransform(FVector(X * Spark::Cell, 0.0f, Y * Spark::Cell)));
				break;
			}
		}
	}

	// Walkways on top, pilasters on exposed sides.
	for (int32 Y = 0; Y < Height; ++Y)
	{
		for (int32 X = 0; X < Width; ++X)
		{
			if (!IsHull(X, Y))
			{
				continue;
			}
			const TCHAR Above = Cell(X, Y + 1);
			if (Above != '#' && Above != 'A' && Above != 'B' && Above != '^')
			{
				Placed.FindOrAdd(TEXT("hull_top_trim_1")).Add(FTransform(FVector(X * Spark::Cell, 0.0f, (Y + 1) * Spark::Cell)));
			}
			if (!IsHull(X + 1, Y) && X + 1 < Width)
			{
				Placed.FindOrAdd(TEXT("hull_edge_cap")).Add(FTransform(FVector((X + 1) * Spark::Cell - 16.0f, 0.0f, Y * Spark::Cell)));
			}
			if (!IsHull(X - 1, Y) && X > 0)
			{
				Placed.FindOrAdd(TEXT("hull_edge_cap_l")).Add(FTransform(FVector(X * Spark::Cell + 16.0f, 0.0f, Y * Spark::Cell)));
			}
		}
	}
	for (TPair<FName, TArray<FTransform>>& Pair : Placed)
	{
		if (UInstancedStaticMeshComponent* Instances = Kit(*Pair.Key.ToString()))
		{
			Instances->AddInstances(Pair.Value, false, true);
		}
	}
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

	// Puts a kit mesh in place of a placeholder shape and routes one of its slots to a glow material.
	auto KitThing = [this](const TCHAR* Name, const FTransform& Xf, const TCHAR* Slot, UMaterialInstanceDynamic* Mid) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* C = Cast<UStaticMeshComponent>(AddKit(Name, Xf, false));
		if (C && Mid && C->GetMaterialSlotNames().Contains(FName(Slot)))
		{
			C->SetMaterialByName(FName(Slot), Mid);
		}
		return C;
	};
	const bool bKitThings = HasKit(TEXT("mote_lantern"));

	Spikes = NewObject<UInstancedStaticMeshComponent>(this);
	Spikes->SetStaticMesh(Cone);
	Spikes->SetMaterial(0, Bare);
	Spikes->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Spikes->SetMobility(EComponentMobility::Movable);
	Spikes->SetupAttachment(GetRootComponent());
	Spikes->RegisterComponent();
	TArray<FTransform> SpikeXf;
	TArray<FTransform> KitSpikes;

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
				T.Mesh = AddMesh(Cube, FTransform(FQuat::Identity, Center, FVector(0.05f, 3.6f, H)), T.Mid, false, false);
				T.Bounds = FBox::BuildAABB(Center, FVector(14.0f, 200.0f, H * Spark::Cell * 0.5f));
				T.Light = AddLight(Center + FVector(0, 150, 0), Spark::Color(T.Polarity), 40.0f, 700.0f);
				// Projector below, receiver above.
				if (bKitThings)
				{
					for (float EY : { 40.0f, -100.0f, -240.0f })
					{
						AddKit(TEXT("emitter_laser"), FTransform(FQuat::Identity, FVector(C.X, EY, Y * Spark::Cell), FVector(1.0f, 1.3f, 1.0f)));
						AddKit(TEXT("emitter_laser"), FTransform(FRotator(180.0f, 0.0f, 0.0f), FVector(C.X, EY, (Y + H) * Spark::Cell), FVector(1.0f, 1.3f, 1.0f)));
					}
				}
				else
				{
					AddMesh(Cube, FTransform(FQuat::Identity, FVector(C.X, -100.0f, Y * Spark::Cell + 8.0f), FVector(0.5f, 3.8f, 0.16f)), Dark, false);
					AddMesh(Cube, FTransform(FQuat::Identity, FVector(C.X, -100.0f, (Y + H) * Spark::Cell - 8.0f), FVector(0.5f, 3.8f, 0.16f)), Dark, false);
				}
				Things.Add(T);
				break;
			}

			case '^':
			{
				T.Type = ESparkThing::Spike;
				T.Bounds = FBox::BuildAABB(C - FVector(0, 0, 28.0f), FVector(42.0f, 200.0f, 20.0f));
				if (bKitThings)
				{
					for (float SY : { 50.0f, -50.0f, -150.0f, -250.0f })
					{
						KitSpikes.Add(FTransform(FVector(X * Spark::Cell, SY, Y * Spark::Cell)));
					}
				}
				for (int32 i = 0; i < 3 && !bKitThings; ++i)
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

			case '-':
			{
				// Catwalk: a thin grating you can stand on. Merge a horizontal run.
				int32 W = 1;
				while (Cell(X + W, Y) == Ch)
				{
					Used[Y * Width + X + W] = true;
					++W;
				}
				const float Top = (Y + 1) * Spark::Cell;
				UStaticMeshComponent* Box = AddMesh(Cube, FTransform(FQuat::Identity, FVector((X + W * 0.5f) * Spark::Cell, 0.0f, Top - 15.0f), FVector(W, 2.0f, 0.3f)), Dark, true);
				if (HasKit(TEXT("platform_grate_2")))
				{
					Box->SetVisibility(false);
					Box->SetHiddenInGame(true);
					Box->bCastHiddenShadow = true;
					// Cover the run with 4, 3 and 2 m pieces.
					int32 Left = W;
					float PX = X * Spark::Cell;
					while (Left > 0)
					{
						const int32 Piece = Left >= 4 && Left != 5 ? 4 : (Left >= 3 ? 3 : 2);
						const TCHAR* Name = Piece == 4 ? TEXT("platform_grate_4") : (Piece == 3 ? TEXT("platform_grate_3") : TEXT("platform_grate_2"));
						const float Scale = Left == 1 ? 0.5f : 1.0f;
						AddKit(Name, FTransform(FQuat::Identity, FVector(PX, 0.0f, Top), FVector(Scale, 1.0f, 1.0f)));
						PX += Piece * Spark::Cell * Scale;
						Left -= Left == 1 ? 1 : Piece;
					}
				}
				break;
			}

			case 'P':
			{
				// Piston: a 2x2 head that slams down until it meets the hull below.
				T.Type = ESparkThing::Piston;
				int32 Below = Y - 1;
				while (Below >= 0 && !IsHull(X, Below))
				{
					--Below;
				}
				T.Travel = (Y - (Below + 1)) * Spark::Cell;
				T.Base = FVector(X * Spark::Cell, 0.0f, Y * Spark::Cell);
				T.Phase = X * 0.11f;
				T.Timer = 0.6f + FMath::Fmod(X * 0.37f, 1.0f);
				// Solid head (invisible box) with the modeled block and a shaft riding on it.
				T.Mesh = AddMesh(Cube, FTransform(FQuat::Identity, T.Base + FVector(100.0f, -100.0f, 100.0f), FVector(2.0f, 4.0f, 2.0f)), Dark, true);
				if (USceneComponent* Head = AddKit(TEXT("hull_block_2x2_b"), FTransform(T.Base)))
				{
					T.Visual = Head;
					T.Mesh->SetVisibility(false);
					T.Mesh->SetHiddenInGame(true);
					T.Mesh->bCastHiddenShadow = true;
					for (int32 i = 0; i < 2; ++i)
					{
						if (USceneComponent* Shaft = AddKit(TEXT("pillar_8"), FTransform(FQuat::Identity, T.Base + FVector(100.0f, -100.0f, 200.0f + i * 800.0f), FVector(0.9f, 0.9f, 1.0f))))
						{
							Shaft->AttachToComponent(Head, FAttachmentTransformRules::KeepWorldTransform);
						}
					}
				}
				T.Light = AddLight(T.Base + FVector(100.0f, 160.0f, 20.0f), FLinearColor(1.0f, 0.25f, 0.1f), 0.0f, 600.0f);
				T.Bounds = FBox(T.Base + FVector(0, -200, 0), T.Base + FVector(200, 200, 200));
				Things.Add(T);
				break;
			}

			case 'G':
				ChaseTriggerX = C.X;
				break;

			case 'f':
			{
				// Updraft: merge the column (and its neighbor) into one wind box with a fan underneath.
				int32 W = 1;
				while (Cell(X + W, Y) == 'f')
				{
					++W;
				}
				int32 H = 1;
				while (Cell(X, Y + H) == 'f' || Cell(X, Y + H) == 'x')
				{
					++H;
				}
				for (int32 j = 0; j < H; ++j)
				{
					for (int32 i = 0; i < W; ++i)
					{
						Used[(Y + j) * Width + X + i] = true;
					}
				}
				FWind Wind;
				Wind.Box = FBox(FVector(X * Spark::Cell, -200.0f, Y * Spark::Cell), FVector((X + W) * Spark::Cell, 200.0f, (Y + H) * Spark::Cell));
				Winds.Add(Wind);
				const FVector FanAt((X + W * 0.5f) * Spark::Cell, -60.0f, Y * Spark::Cell + 22.0f);
				const float FanScale = W * Spark::Cell / 300.0f * 1.05f;
				AddKit(TEXT("fan_large"), FTransform(FRotator(0.0f, 0.0f, 90.0f), FanAt, FVector(FanScale)));
				if (USceneComponent* Blades = AddKit(TEXT("fan_large_blades"), FTransform(FRotator(0.0f, 0.0f, 90.0f), FanAt, FVector(FanScale))))
				{
					Spinners.Add({ Blades, FRotator(520.0f, 0.0f, 0.0f) });
				}
				AddLight(FanAt + FVector(0, 150, 120), FLinearColor(0.6f, 0.85f, 1.0f), 60.0f, 700.0f);
				break;
			}

			case 'o':
			{
				T.Type = ESparkThing::Mote;
				T.Mid = MakeMid(Glow, FLinearColor(1.0f, 0.82f, 0.45f), 14.0f);
				T.Mesh = bKitThings ? KitThing(TEXT("mote_lantern"), FTransform(FQuat::Identity, C, FVector(1.9f)), TEXT("Emissive_Core"), T.Mid)
					: AddMesh(Sphere, FTransform(FQuat::Identity, C, FVector(0.2f)), T.Mid, false, false);
				T.Light = AddLight(C + FVector(0, 60, 0), FLinearColor(1.0f, 0.8f, 0.45f), 6.0f, 260.0f);
				T.Bounds = FBox::BuildAABB(C, FVector(38.0f, 200.0f, 38.0f));
				++MoteCount;
				Things.Add(T);
				break;
			}

			case '*':
			{
				T.Type = ESparkThing::Crystal;
				T.Mid = MakeMid(Glow, FLinearColor(0.75f, 0.5f, 1.0f), 30.0f);
				T.Mesh = bKitThings ? KitThing(TEXT("crystal_dash"), FTransform(FQuat::Identity, C, FVector(1.5f)), TEXT("Crystal"), T.Mid)
					: AddMesh(Cube, FTransform(FRotator(45.0f, 0.0f, 45.0f), C, FVector(0.34f)), T.Mid, false, false);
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
				T.Mid = MakeMid(Glow, FLinearColor::White, 0.3f);
				if (bKitThings)
				{
					T.Mesh = KitThing(TEXT("checkpoint_beacon"), FTransform(FQuat::Identity, Foot, FVector(1.25f)), TEXT("Emissive_Lamp"), T.Mid);
				}
				else
				{
					AddMesh(Cylinder, FTransform(FQuat::Identity, Foot + FVector(0, 0, 90.0f), FVector(0.14f, 0.14f, 1.8f)), Dark, false);
					T.Mesh = AddMesh(Sphere, FTransform(FQuat::Identity, Foot + FVector(0, 0, 200.0f), FVector(0.42f)), T.Mid, false, false);
				}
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
				T.Mesh = bKitThings ? Cast<UStaticMeshComponent>(AddKit(TEXT("gate_exit"), FTransform(FQuat::Identity, FVector(C.X, -140.0f, Y * Spark::Cell), FVector(1.15f))))
					: AddMesh(Cube, FTransform(FQuat::Identity, Foot + FVector(0, 0, 200.0f), FVector(0.3f, 0.3f, 4.0f)), T.Mid, false, false);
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
	if (ChaseTriggerX >= 0.0f)
	{
		Grinder = AddKit(TEXT("gear_large"), FTransform(FQuat::Identity, FVector(-100000.0f, -90.0f, 0.0f), FVector(GrinderRadius / 300.0f)));
		GrinderFlank = AddKit(TEXT("gear_medium"), FTransform(FQuat::Identity, FVector(-100000.0f, -90.0f, 0.0f), FVector(GrinderRadius / 300.0f)));
		GrinderLight = AddLight(FVector(-100000.0f, 200.0f, 0.0f), FLinearColor(1.0f, 0.18f, 0.05f), 0.0f, 3200.0f);
	}
	Spikes->AddInstances(SpikeXf, false, true);
	if (UInstancedStaticMeshComponent* SpikeKit = Kit(TEXT("spikes_1")))
	{
		SpikeKit->AddInstances(KitSpikes, false, true);
	}
	SetPolarity(Polarity);
}

void ASparkLevel::BuildBackdrop()
{
	UStaticMesh* Cube = Spark::Shape(TEXT("Cube"));
	UMaterialInterface* Hull[3] = { Spark::Material(TEXT("MI_Hull_Dark")), Spark::Material(TEXT("MI_Hull_Rust")), Spark::Material(TEXT("MI_Hull_Green")) };
	UMaterialInterface* Glow = Spark::Material(TEXT("M_Glow"));
	const float LevelW = Width * Spark::Cell;
	const float LevelH = Height * Spark::Cell;
	const float WallY = -1500.0f;
	const Spark::FPalette Palette = Spark::Palette();
	// A place with its own kit (the glasshouse, the data core, the cleanroom) is dressed from that kit;
	// without one this is the dark hall.
	const bool bPlace = Spark::Biome() != 0 && HasKit(TEXT("prop_a"));
	auto GroundTop = [this](int32 X) -> int32
	{
		for (int32 Y = Height - 2; Y >= 0; --Y)
		{
			if (IsHull(X, Y) && !IsHull(X, Y + 1))
			{
				return Y + 1;
			}
		}
		return -1;
	};

	// The wall behind the path, set well back so the walkways stand free of it: the same machinery,
	// two and a half times the size, with tall openings into the deep.
	auto IsOpening = [](float X) { return FMath::Fmod(FMath::Abs(X) / 500.0f + 2.0f, 8.0f) < 2.0f; };
	if (Spark::Biome() != 0 && Spark::KitMesh(TEXT("bg_wall_panel_8x8")) != Spark::KitMesh(TEXT("bg_wall_panel_8x8"), false))
	{
		// The place's own wall: eight-meter panels, doubled, with the same tall openings.
		const float S = 2.0f;
		TArray<FTransform> Panels;
		for (float Z = -1600.0f; Z < LevelH + 2400.0f; Z += 800.0f * S)
		{
			for (float X = -3200.0f; X < LevelW + 3200.0f; X += 800.0f * S)
			{
				if (!(IsOpening(X + 400.0f * S) && Z > 0.0f && Z < LevelH - 400.0f))
				{
					Panels.Add(FTransform(FQuat::Identity, FVector(X, WallY, Z), FVector(S)));
				}
			}
		}
		if (UInstancedStaticMeshComponent* Wall = Kit(TEXT("bg_wall_panel_8x8")))
		{
			Wall->AddInstances(Panels, false, true);
		}
	}
	else
	{
		const float S = 3.5f;
		const TCHAR* Big[] = { TEXT("hull_block_4x2_a"), TEXT("hull_block_4x2_b"), TEXT("hull_block_2x2_a"), TEXT("hull_block_2x2_b") };
		TMap<FName, TArray<FTransform>> Placed;
		for (float Z = -1000.0f; Z < LevelH + 2000.0f; Z += 200.0f * S)
		{
			for (float X = -3000.0f; X < LevelW + 3000.0f;)
			{
				const int32 Pick = Random.RandRange(0, 3);
				const float W = (Pick < 2 ? 400.0f : 200.0f) * S;
				if (!(IsOpening(X) && Z > 200.0f && Z < LevelH - 400.0f))
				{
					Placed.FindOrAdd(Big[Pick]).Add(FTransform(FQuat::Identity, FVector(X, WallY - 100.0f * S, Z), FVector(S)));
				}
				X += W;
			}
		}
		for (TPair<FName, TArray<FTransform>>& Pair : Placed)
		{
			// A second instancer per tile so the wall can differ from the walkways later if needed.
			if (UStaticMesh* Mesh = Spark::KitMesh(*Pair.Key.ToString(), false))
			{
				UInstancedStaticMeshComponent* Wall = NewObject<UInstancedStaticMeshComponent>(this);
				Wall->SetStaticMesh(Mesh);
				Wall->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Wall->SetMobility(EComponentMobility::Movable);
				Wall->SetupAttachment(GetRootComponent());
				Wall->RegisterComponent();
				Wall->AddInstances(Pair.Value, false, true);
			}
		}
	}

	// Shafts of cold light falling through the openings.
	for (float X = -1000.0f; X < LevelW + 1000.0f; X += 500.0f)
	{
		if (!IsOpening(X) || IsOpening(X - 500.0f))
		{
			continue;
		}
		USpotLightComponent* Shaft = NewObject<USpotLightComponent>(this);
		Shaft->SetMobility(EComponentMobility::Movable);
		Shaft->SetIntensityUnits(ELightUnits::Candelas);
		Shaft->SetIntensity(Palette.ShaftCandelas);
		// The data core's shafts come in two colors, turn about.
		Shaft->SetLightColor(Spark::Biome() == 2 && FMath::RoundToInt(X / 4000.0f) % 2 == 0 ? FLinearColor(0.2f, 0.85f, 1.0f) : Palette.Shaft);
		Shaft->SetAttenuationRadius(6500.0f);
		Shaft->SetInnerConeAngle(10.0f);
		Shaft->SetOuterConeAngle(19.0f);
		Shaft->SetCastShadows(true);
		Shaft->SetVolumetricScatteringIntensity(5.0f);
		Shaft->SetupAttachment(GetRootComponent());
		Shaft->RegisterComponent();
		// From high up behind the wall, slanting down and forward across the walkway.
		Shaft->SetWorldLocation(FVector(X + 500.0f, WallY - 1400.0f, LevelH + 2600.0f));
		Shaft->SetWorldRotation(FRotator(-52.0f, 78.0f, 0.0f));
	}

	// Pipe runs along the wall, with a valve now and then.
	TArray<FTransform> PipeXf;
	for (int32 i = 0; i < (bPlace ? 0 : 4); ++i)
	{
		const float Z = 350.0f + i * (LevelH / 4.0f) + Random.FRandRange(-80.0f, 80.0f);
		const float Y = WallY + 130.0f + i * 45.0f;
		for (float X = -2000.0f; X < LevelW + 2000.0f; X += 400.0f)
		{
			if (Random.FRand() < 0.07f)
			{
				AddKit(TEXT("pipe_valve"), FTransform(FVector(X, Y, Z)));
				AddKit(TEXT("pipe_straight_4"), FTransform(FQuat::Identity, FVector(X + 100.0f, Y, Z), FVector(0.75f, 1.0f, 1.0f)));
			}
			else
			{
				PipeXf.Add(FTransform(FVector(X, Y, Z)));
			}
		}
	}
	if (UInstancedStaticMeshComponent* Pipes = Kit(TEXT("pipe_straight_4")))
	{
		Pipes->AddInstances(PipeXf, false, true);
	}

	// Wall dressing: vents, fans turning slowly, bulkhead lamps that wake.
	for (float X = 300.0f; X < LevelW && !bPlace; X += Random.FRandRange(500.0f, 1100.0f))
	{
		if (IsOpening(X - 200.0f) || IsOpening(X + 200.0f))
		{
			continue;
		}
		const float Z = Random.FRandRange(500.0f, LevelH - 200.0f);
		const float Pick = Random.FRand();
		if (Pick < 0.3f)
		{
			AddKit(TEXT("vent_grille"), FTransform(FQuat::Identity, FVector(X, WallY + 30.0f, Z), FVector(2.0f)));
		}
		else if (Pick < 0.5f)
		{
			AddKit(TEXT("fan_large"), FTransform(FVector(X, WallY + 60.0f, Z + 200.0f)));
			if (USceneComponent* Blades = AddKit(TEXT("fan_large_blades"), FTransform(FVector(X, WallY + 60.0f, Z + 200.0f))))
			{
				Spinners.Add({ Blades, FRotator(Random.FRandRange(25.0f, 70.0f), 0.0f, 0.0f) });
			}
		}
		else
		{
			AddLamp(TEXT("lamp_wall"), FTransform(FQuat::Identity, FVector(X, WallY + 30.0f, Z), FVector(1.6f)), FVector(0, 16, 0), 260.0f);
		}
	}

	// Lamp posts along the walkways: pools of warm light that come on as you pass.
	for (int32 X = 6; X < Width - 3; X += Random.RandRange(7, 12))
	{
		int32 Top = Height - 2;
		while (Top > 0 && !IsHull(X, Top))
		{
			--Top;
		}
		// Needs open air above and a flat stretch around it.
		if (Top <= 0 || Cell(X, Top + 1) == '^' || !IsHull(X - 1, Top) || !IsHull(X + 1, Top) || IsHull(X - 1, Top + 1) || IsHull(X + 1, Top + 1))
		{
			continue;
		}
		bool bClear = true;
		for (int32 j = 1; j <= 3; ++j)
		{
			bClear = bClear && Cell(X, Top + j) != '#';
		}
		if (bClear)
		{
			AddLamp(TEXT("lamp_post"), FTransform(FVector((X + 0.5f) * Spark::Cell, -210.0f, (Top + 1) * Spark::Cell)), FVector(0, 0, 224), 330.0f);
		}
	}

	if (bPlace)
	{
		// The middle distance of a place: its big things, standing just behind the walkways on the same ground.
		const TCHAR* Props[] = { TEXT("prop_a"), TEXT("prop_b"), TEXT("prop_c"), TEXT("prop_d") };
		int32 Turn = Random.RandRange(0, 3);
		for (int32 X = 5; X < Width - 5; X += Random.RandRange(7, 13))
		{
			const int32 Top = GroundTop(X);
			if (Top < 0 || GroundTop(X - 1) != Top || GroundTop(X + 1) != Top)
			{
				continue;
			}
			const float WX = (X + 0.5f) * Spark::Cell;
			// Big ones stay out from behind a fight; the eye needs a calm wall to read bolts against.
			const bool bFight = IsFightColumn(WX);
			const float Y = bFight ? Random.FRandRange(-1250.0f, -1000.0f) : Random.FRandRange(-900.0f, -480.0f);
			AddKit(Props[Turn++ % 4], FTransform(FRotator(0.0f, Random.FRandRange(-25.0f, 25.0f), 0.0f), FVector(WX, Y, Top * Spark::Cell - 30.0f), FVector(Random.FRandRange(0.9f, 1.25f))));
		}
		// Things hanging from a roof that is too high to see.
		const TCHAR* Hang[] = { TEXT("hang_a"), TEXT("hang_b") };
		for (float X = 400.0f; X < LevelW; X += Random.FRandRange(600.0f, 1300.0f))
		{
			AddKit(Hang[Random.RandRange(0, 1)], FTransform(FRotator(0.0f, Random.FRandRange(0.0f, 360.0f), 0.0f),
				FVector(X, Random.FRandRange(-1200.0f, -420.0f), LevelH + Random.FRandRange(-500.0f, 300.0f)), FVector(Random.FRandRange(1.2f, 2.0f))));
		}
		// Small things along the walkways, behind the path.
		const TCHAR* Deco[] = { TEXT("deco_a"), TEXT("deco_b"), TEXT("deco_c") };
		TMap<FName, TArray<FTransform>> Small;
		for (int32 X = 3; X < Width - 3; ++X)
		{
			const int32 Top = GroundTop(X);
			if (Top < 0 || Random.FRand() > 0.3f)
			{
				continue;
			}
			Small.FindOrAdd(Deco[Random.RandRange(0, 2)]).Add(FTransform(FRotator(0.0f, Random.FRandRange(0.0f, 360.0f), 0.0f),
				FVector(X * Spark::Cell + Random.FRandRange(10.0f, 90.0f), Random.FRandRange(-265.0f, -150.0f), Top * Spark::Cell), FVector(Random.FRandRange(0.85f, 1.2f))));
		}
		for (TPair<FName, TArray<FTransform>>& Pair : Small)
		{
			if (UInstancedStaticMeshComponent* Instances = Kit(*Pair.Key.ToString()))
			{
				Instances->AddInstances(Pair.Value, false, true);
			}
		}
	}
	// The middle distance: heavy columns, girders, and gear trains turning in the gloom.
	for (float X = -3000.0f; X < LevelW + 3000.0f && !bPlace; X += Random.FRandRange(900.0f, 1700.0f))
	{
		const float Y = Random.FRandRange(-1300.0f, -500.0f);
		const float S = Random.FRandRange(1.6f, 3.2f);
		for (float Z = -1600.0f; Z < LevelH + 2400.0f; Z += 800.0f * S)
		{
			AddKit(TEXT("pillar_8"), FTransform(FQuat::Identity, FVector(X, Y, Z), FVector(S)));
		}
		if (Random.FRand() < 0.6f)
		{
			const float Z = Random.FRandRange(200.0f, LevelH);
			for (int32 i = 0; i < 4; ++i)
			{
				AddKit(TEXT("girder_4"), FTransform(FQuat::Identity, FVector(X + i * 400.0f * 2.0f, Y + 60.0f, Z), FVector(2.0f)));
			}
		}
		// Never behind a fight: the eye needs a calm wall to read bolts against.
		if (Random.FRand() < 0.3f && !IsFightColumn(X + 700.0f))
		{
			AddGearTrain(FVector(X + Random.FRandRange(500.0f, 900.0f), FMath::Min(Y + Random.FRandRange(200.0f, 500.0f), -800.0f), Random.FRandRange(300.0f, LevelH + 200.0f)),
				Random.FRandRange(1.0f, 2.2f), Random.FRandRange(3.0f, 9.0f) * (Random.FRand() < 0.5f ? -1.0f : 1.0f));
		}
		if (Random.FRand() < 0.75f)
		{
			// A far light.
			UMaterialInstanceDynamic* Mid = Glow ? UMaterialInstanceDynamic::Create(Glow, this) : nullptr;
			const FLinearColor Col = Random.FRand() < 0.5f ? FLinearColor(0.2f, 0.6f, 1.0f) : FLinearColor(1.0f, 0.5f, 0.2f);
			if (Mid)
			{
				Mid->SetVectorParameterValue(TEXT("Color"), Col);
				Mid->SetScalarParameterValue(TEXT("Intensity"), 40.0f);
				Mids.Add(Mid);
			}
			const FVector Loc(X + S * 50.0f + 20.0f, Y + S * 62.0f, Random.FRandRange(300.0f, LevelH + 600.0f));
			AddMesh(Cube, FTransform(FQuat::Identity, Loc, FVector(0.25f, 0.1f, Random.FRandRange(0.5f, 3.0f))), Mid, false, false);
			AddLight(Loc + FVector(0, 120, 0), Col, 500.0f, 3000.0f);
		}
	}
	// One enormous gear, far away.
	if (!bPlace)
	{
		AddGearTrain(FVector(LevelW * 0.35f, -6500.0f, LevelH * 0.6f), 7.0f, 1.2f);
		AddGearTrain(FVector(LevelW * 0.8f, -7000.0f, LevelH * 0.3f), 8.0f, -1.0f);
	}

	// Overgrowth: the place has been still for a very long time (and the garden never stopped).
	if (Spark::Biome() <= 1)
	{
		TMap<FName, TArray<FTransform>> Green;
		for (int32 Y = 0; Y < Height; ++Y)
		{
			for (int32 X = 2; X < Width - 2; ++X)
			{
				if (!IsHull(X, Y))
				{
					continue;
				}
				const float WX = X * Spark::Cell;
				const TCHAR Above = Cell(X, Y + 1);
				const bool bTop = Above != '#' && Above != '^' && Above != 'A' && Above != 'B';
				// Patches of growth, not an even carpet.
				const float Patch = FMath::Sin(X * 0.21f) + FMath::Sin(X * 0.057f + Y * 0.4f);
				if (bTop && Patch > 0.5f)
				{
					const float Top = (Y + 1) * Spark::Cell;
					if (Random.FRand() < 0.55f)
					{
						Green.FindOrAdd(TEXT("moss_clump_b")).Add(FTransform(FRotator(0.0f, 0.0f, 0.0f), FVector(WX + Random.FRandRange(10.0f, 90.0f), Spark::FrontY, Top), FVector(Random.FRandRange(0.9f, 1.5f))));
					}
					if (Random.FRand() < 0.5f)
					{
						Green.FindOrAdd(Random.FRand() < 0.5f ? FName("fern_a") : FName("fern_b")).Add(FTransform(FRotator(0.0f, Random.FRandRange(0.0f, 360.0f), 0.0f),
							FVector(WX + Random.FRandRange(0.0f, 100.0f), Random.FRandRange(-260.0f, -110.0f), Top), FVector(Random.FRandRange(0.8f, 1.5f))));
					}
					if (Random.FRand() < 0.6f)
					{
						Green.FindOrAdd(TEXT("grass_tuft")).Add(FTransform(FRotator(0.0f, Random.FRandRange(0.0f, 360.0f), 0.0f),
							FVector(WX + Random.FRandRange(0.0f, 100.0f), Random.FRandRange(-250.0f, 80.0f) < -60.0f ? Random.FRandRange(-250.0f, -90.0f) : Random.FRandRange(60.0f, 90.0f), Top), FVector(Random.FRandRange(0.7f, 1.3f))));
					}
					if (Random.FRand() < 0.35f)
					{
						Green.FindOrAdd(TEXT("moss_clump_a")).Add(FTransform(FRotator(0.0f, Random.FRandRange(0.0f, 360.0f), 0.0f),
							FVector(WX + 50.0f, Random.FRandRange(-240.0f, -100.0f), Top), FVector(Random.FRandRange(0.8f, 1.6f))));
					}
				}
				// Vines hang from the undersides of overhangs.
				const TCHAR Below = Cell(X, Y - 1);
				if (Y > 0 && Below != '#' && Below != 'P' && Patch < -0.3f && Random.FRand() < 0.5f)
				{
					Green.FindOrAdd(Random.FRand() < 0.5f ? FName("vine_hanging_a") : FName("vine_hanging_b")).Add(FTransform(FRotator(0.0f, Random.FRandRange(-25.0f, 25.0f), 0.0f),
						FVector(WX + Random.FRandRange(0.0f, 100.0f), Random.FRand() < 0.6f ? Spark::FrontY + 6.0f : Random.FRandRange(-250.0f, -120.0f), Y * Spark::Cell), FVector(Random.FRandRange(0.8f, 1.3f))));
				}
			}
		}
		for (TPair<FName, TArray<FTransform>>& Pair : Green)
		{
			if (UInstancedStaticMeshComponent* Instances = Kit(*Pair.Key.ToString()))
			{
				Instances->AddInstances(Pair.Value, false, true);
			}
		}
	}

	// Far beyond the wall: towers, tanks and bridges of the greater machine, seen through the openings.
	for (float X = -4000.0f; X < LevelW + 4000.0f; X += Random.FRandRange(2200.0f, 4200.0f))
	{
		const float Y = Random.FRandRange(-9000.0f, -3800.0f);
		const float Pick = Random.FRand();
		const TCHAR* Name = bPlace ? (Pick < 0.4f ? TEXT("bg_a") : (Pick < 0.7f ? TEXT("bg_b") : TEXT("bg_c")))
			: (Pick < 0.4f ? TEXT("bg_tower") : (Pick < 0.7f ? TEXT("bg_tank") : TEXT("bg_arch")));
		const float S = bPlace ? Random.FRandRange(1.0f, 1.5f) : Random.FRandRange(1.2f, 2.2f);
		AddKit(Name, FTransform(FRotator(0.0f, Random.FRandRange(-20.0f, 20.0f), 0.0f), FVector(X, Y, Random.FRandRange(-1800.0f, -300.0f)), FVector(S)));
		const FLinearColor Col = bPlace ? Palette.Shaft : (Random.FRand() < 0.5f ? FLinearColor(0.3f, 0.6f, 1.0f) : FLinearColor(1.0f, 0.55f, 0.25f));
		AddLight(FVector(X, Y + 900.0f, Random.FRandRange(600.0f, LevelH)), Col, 2500.0f, 5000.0f);
	}

	// What lies beyond everything: in the bright places, a glow from horizon to zenith (lamp haze, never open sky).
	if (Palette.SkyGlow > 0.0f && Glow)
	{
		const int32 Bands = 14;
		const float Bottom = -6000.0f, Top = LevelH + 16000.0f;
		for (int32 i = 0; i < Bands; ++i)
		{
			const float T = (i + 0.5f) / Bands;
			UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Glow, this);
			// Pale and bright at the horizon, deeper overhead.
			Mid->SetVectorParameterValue(TEXT("Color"), FMath::Lerp(FMath::Lerp(FLinearColor::White, Palette.Sky, 0.25f), Palette.Sky, FMath::Pow(T, 0.7f)));
			Mid->SetScalarParameterValue(TEXT("Intensity"), Palette.SkyGlow * FMath::Lerp(1.25f, 0.8f, T));
			Mids.Add(Mid);
			const float H = (Top - Bottom) / Bands;
			AddMesh(Cube, FTransform(FQuat::Identity, FVector(LevelW * 0.5f, -15000.0f, Bottom + H * (i + 0.5f)), FVector((LevelW + 60000.0f) / 100.0f, 0.1f, H / 100.0f + 0.02f)), Mid, false, false);
		}
	}

	// Close to the camera: chains, cables and the odd column, dark and out of the light.
	for (float X = 500.0f; X < LevelW; X += Random.FRandRange(900.0f, 2000.0f))
	{
		const float Pick = Random.FRand();
		if (IsFightColumn(X))
		{
			continue;   // nothing between the camera and a fight
		}
		if (bPlace)
		{
			if (Pick < 0.4f)
			{
				// Low and small: it frames the bottom edge of the picture and never hides the floor the robot runs on.
				const int32 Top = FMath::Max(GroundTop(FMath::FloorToInt(X / Spark::Cell)), 0);
				AddKit(TEXT("fg_a"), FTransform(FRotator(0.0f, Random.FRandRange(-20.0f, 20.0f), 0.0f), FVector(X, Random.FRandRange(520.0f, 700.0f), Top * Spark::Cell - 560.0f), FVector(Random.FRandRange(0.9f, 1.15f))));
			}
		}
		else if (Pick < 0.45f)
		{
			const float Top = LevelH + Random.FRandRange(-300.0f, 400.0f);
			for (int32 i = 0; i < 3; ++i)
			{
				AddKit(TEXT("chain_4"), FTransform(FQuat::Identity, FVector(X, 520.0f, Top - i * 389.0f * 1.5f), FVector(1.5f)));
			}
		}
		else if (Pick < 0.8f)
		{
			AddKit(TEXT("cable_hanging_6"), FTransform(FQuat::Identity, FVector(X, 480.0f, LevelH * Random.FRandRange(0.55f, 0.95f)), FVector(2.2f)));
		}
		else
		{
			for (float Z = -800.0f; Z < LevelH + 1600.0f; Z += 800.0f)
			{
				AddKit(TEXT("pillar_8"), FTransform(FVector(X, 700.0f, Z)));
			}
		}
	}
}

void ASparkLevel::BuildHub()
{
	// The workshop: the stand the robot is built on, two tool arms, a wall of parts, and the dark beyond.
	const FVector Floor(Start.X, 0.0f, FMath::FloorToFloat(Start.Z / Spark::Cell) * Spark::Cell);
	AddKit(TEXT("hub_stand"), FTransform(FRotator(0.0f, 0.0f, 0.0f), Floor + FVector(0.0f, -30.0f, 0.0f)));
	AddKit(TEXT("hub_arm"), FTransform(FRotator(0.0f, 25.0f, 0.0f), Floor + FVector(-215.0f, -120.0f, 0.0f)));
	AddKit(TEXT("hub_arm"), FTransform(FRotator(0.0f, 150.0f, 0.0f), Floor + FVector(205.0f, -170.0f, 0.0f)));
	if (UInstancedStaticMeshComponent* Wall = Kit(TEXT("hub_wall")))
	{
		TArray<FTransform> Panels;
		for (int32 Row = 0; Row < 3; ++Row)
		{
			for (int32 Col = -5; Col < 5; ++Col)
			{
				Panels.Add(FTransform(Floor + FVector(Col * 400.0f, Spark::BackY, Row * 400.0f)));
			}
		}
		Wall->AddInstances(Panels, false, true);
	}
	// Work lights: a warm one over the bench, a cool edge from behind, and small practicals along the wall.
	auto Spot = [this](const FVector& At, const FVector& Toward, const FLinearColor& Color, float Candelas, float Cone, bool bShadow)
	{
		USpotLightComponent* L = NewObject<USpotLightComponent>(this);
		L->SetMobility(EComponentMobility::Movable);
		L->SetIntensityUnits(ELightUnits::Candelas);
		L->SetIntensity(Candelas);
		L->SetLightColor(Color);
		L->SetAttenuationRadius(2600.0f);
		L->SetInnerConeAngle(Cone * 0.55f);
		L->SetOuterConeAngle(Cone);
		L->SetCastShadows(bShadow);
		L->SetVolumetricScatteringIntensity(0.8f);
		L->SetupAttachment(GetRootComponent());
		L->RegisterComponent();
		L->SetWorldLocation(At);
		L->SetWorldRotation((Toward - At).Rotation());
	};
	const FVector Robot = Floor + FVector(0.0f, 0.0f, 150.0f);
	// The light is on the robot and its stand; the room behind stays in the half-dark so the screens can be read over it.
	Spot(Robot + FVector(-240.0f, 520.0f, 430.0f), Robot, FLinearColor(1.0f, 0.82f, 0.60f), 5600.0f, 15.0f, true);
	Spot(Robot + FVector(420.0f, -240.0f, 380.0f), Robot, FLinearColor(0.45f, 0.70f, 1.0f), 6500.0f, 20.0f, false);
	Spot(Robot + FVector(0.0f, -60.0f, 760.0f), Floor + FVector(0.0f, 20.0f, 0.0f), FLinearColor(1.0f, 0.74f, 0.46f), 5200.0f, 21.0f, true);
	for (int32 i = -2; i <= 3; ++i)
	{
		AddLight(Floor + FVector(i * 520.0f + 130.0f, Spark::BackY + 90.0f, 330.0f + 60.0f * (i & 1)), FLinearColor(1.0f, 0.70f, 0.42f), 16.0f, 620.0f);
	}
	// The rest of the room: columns, a pipe run, a fan turning slowly, cables in front of the lens.
	for (float X : { -1500.0f, -900.0f, 1300.0f, 1900.0f })
	{
		for (float Z = -400.0f; Z < 2000.0f; Z += 800.0f)
		{
			AddKit(TEXT("pillar_8"), FTransform(FQuat::Identity, Floor + FVector(X, Spark::BackY - 260.0f, Z)));
		}
	}
	TArray<FTransform> PipeXf;
	for (float X = -2400.0f; X < 2800.0f; X += 400.0f)
	{
		PipeXf.Add(FTransform(Floor + FVector(X, Spark::BackY + 40.0f, 1260.0f)));
		PipeXf.Add(FTransform(Floor + FVector(X, Spark::BackY + 90.0f, 1330.0f)));
	}
	if (UInstancedStaticMeshComponent* Pipes = Kit(TEXT("pipe_straight_4")))
	{
		Pipes->AddInstances(PipeXf, false, true);
	}
	AddKit(TEXT("fan_large"), FTransform(Floor + FVector(900.0f, Spark::BackY - 200.0f, 900.0f)));
	if (USceneComponent* Blades = AddKit(TEXT("fan_large_blades"), FTransform(Floor + FVector(900.0f, Spark::BackY - 200.0f, 900.0f))))
	{
		Spinners.Add({ Blades, FRotator(18.0f, 0.0f, 0.0f) });
	}
	AddKit(TEXT("cable_hanging_6"), FTransform(FQuat::Identity, Floor + FVector(-420.0f, 380.0f, 760.0f), FVector(1.6f)));
	AddKit(TEXT("cable_hanging_6"), FTransform(FQuat::Identity, Floor + FVector(760.0f, 330.0f, 820.0f), FVector(1.9f)));
	AddLamp(TEXT("lamp_post"), FTransform(Floor + FVector(560.0f, -215.0f, 0.0f)), FVector(0, 0, 224), 330.0f);
}

bool ASparkLevel::IsFightColumn(float X) const
{
	for (const FArena& A : Arenas)
	{
		if (X > A.Bounds.Min.X - 500.0f && X < A.Bounds.Max.X + 500.0f)
		{
			return true;
		}
	}
	return Boss.bPresent && FMath::Abs(X - Boss.Home.X) < 3000.0f;
}

void ASparkLevel::SetPolarity(ESparkPolarity NewPolarity)
{
	Polarity = NewPolarity;
}

bool ASparkLevel::PistonsSafe(int32 X0, int32 X1, float Z) const
{
	for (const FSparkThing& T : Things)
	{
		if (T.Type != ESparkThing::Piston)
		{
			continue;
		}
		const int32 PX = FMath::RoundToInt(T.Base.X / Spark::Cell);
		if (PX + 1 < X0 || PX > X1 || Z > T.Base.Z + 200.0f || Z < T.Base.Z - T.Travel - 50.0f)
		{
			continue;
		}
		// Safe only while it is rising, or resting with time to spare.
		const bool bSafe = (T.State == 3 && T.Drop < T.Travel * 0.2f) || (T.State == 0 && T.Timer > 0.6f);
		if (!bSafe)
		{
			return false;
		}
	}
	return true;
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
			Player->Hurt(1, FVector(T.Bounds.GetCenter().X, 0.0f, Player->GetActorLocation().Z));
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
			Player->Hurt(1, T.Bounds.GetCenter() - FVector(0, 0, 60.0f));
		}
		break;
	case ESparkThing::Mote:
		if (!T.bActive)
		{
			break;
		}
		T.Mesh->SetWorldLocation(T.Base + FVector(0, 0, FMath::Sin(Time * 2.5f + T.Phase) * 10.0f));
		T.Mesh->SetWorldRotation(FRotator(0.0f, Time * 120.0f + T.Phase * 57.0f, 0.0f));
		if (bTouch)
		{
			T.bActive = false;
			T.Mesh->SetVisibility(false);
			T.Light->SetIntensity(0.0f);
			Player->CollectMote();
			if (Fx)
			{
				Fx->Burst(T.Base, 24, 150.0f, 700.0f, 0.6f, 5.0f, FLinearColor(1.0f, 0.85f, 0.5f) * 30.0f, 300.0f);
			}
		}
		break;
	case ESparkThing::Crystal:
		T.Mesh->SetWorldRotation(FRotator(0.0f, Time * 70.0f + T.Phase * 57.0f, 0.0f));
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
	case ESparkThing::Piston:
	{
		// Wait, slam, hold, rise. The slam is what kills.
		const float SlamTime = 0.16f;
		const float PrevDrop = T.Drop;
		T.Timer -= DeltaTime;
		switch (T.State)
		{
		case 0:
			// A warning glow builds just before it falls.
			T.Light->SetIntensity(T.Timer < 0.45f ? 60.0f * (1.0f - T.Timer / 0.45f) : 0.0f);
			if (T.Timer <= 0.0f) { T.State = 1; T.Timer = SlamTime; }
			break;
		case 1:
			T.Drop = T.Travel * FMath::Square(1.0f - FMath::Max(T.Timer, 0.0f) / SlamTime);
			if (T.Timer <= 0.0f)
			{
				T.Drop = T.Travel;
				T.State = 2;
				T.Timer = 0.5f;
				const FVector Hit = T.Base + FVector(100.0f, 0.0f, -T.Travel);
				if (Fx)
				{
					Fx->Burst(Hit + FVector(-90.0f, 0, 0), 26, 200.0f, 1100.0f, 0.5f, 5.0f, FLinearColor(1.0f, 0.55f, 0.2f) * 28.0f, -900.0f, FVector(-400.0f, 0, 250.0f));
					Fx->Burst(Hit + FVector(90.0f, 0, 0), 26, 200.0f, 1100.0f, 0.5f, 5.0f, FLinearColor(1.0f, 0.55f, 0.2f) * 28.0f, -900.0f, FVector(400.0f, 0, 250.0f));
				}
				const float Dist = FVector::Dist(Hit, Player->GetActorLocation());
				Player->Shake(FMath::Clamp(1.0f - Dist / 2200.0f, 0.0f, 1.0f) * 0.6f);
			}
			break;
		case 2:
			T.Light->SetIntensity(120.0f * T.Timer);
			if (T.Timer <= 0.0f) { T.State = 3; T.Timer = 1.1f; }
			break;
		default:
			T.Drop = T.Travel * FMath::SmoothStep(0.0f, 1.0f, FMath::Max(T.Timer, 0.0f) / 1.1f);
			if (T.Timer <= 0.0f) { T.Drop = 0.0f; T.State = 0; T.Timer = 1.25f; }
			break;
		}
		const FVector Loc = T.Base - FVector(0, 0, T.Drop);
		T.Bounds = FBox(Loc + FVector(0, -200, 0), Loc + FVector(200, 200, 200));
		// Crushed: caught under the head while it comes down.
		const FBox Swept(Loc + FVector(8, -200, -4), T.Base - FVector(-192, -200, PrevDrop - 12.0f));
		if (T.State == 1 && Swept.Intersect(PlayerBox))
		{
			Player->Die(TEXT("piston"));
		}
		T.Mesh->SetCollisionEnabled(T.State == 1 ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
		T.Mesh->SetWorldLocation(Loc + FVector(100.0f, -100.0f, 100.0f));
		if (T.Visual)
		{
			T.Visual->SetWorldLocation(Loc);
		}
		break;
	}
	case ESparkThing::Goal:
		if (T.bActive && bTouch && Boss.bPresent && !Boss.bDead)
		{
			// Not while the Warden lives.
		}
		else if (T.bActive && bTouch && CellsTaken < Cells.Num())
		{
			// Locked: the gate wants its power cells.
			T.Timer -= DeltaTime;
			if (T.Timer <= 0.0f)
			{
				T.Timer = 3.0f;
				FSparkEvents::Send(ESparkEvent::Hint, 5.0f);
			}
		}
		else if (T.bActive && bTouch)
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

	// Updrafts lift the robot; streaks of dust show the wind.
	ASparkFx* WindFx = ASparkFx::Get(this);
	for (const FWind& Wind : Winds)
	{
		if (!Player->IsDead() && Wind.Box.IsInsideOrOn(P))
		{
			Player->Updraft(DeltaTime);
		}
		if (WindFx && FMath::Abs(Wind.Box.GetCenter().X - P.X) < 2600.0f)
		{
			for (int32 i = 0; i < 3; ++i)
			{
				const FVector At(FMath::FRandRange(Wind.Box.Min.X + 10.0f, Wind.Box.Max.X - 10.0f), FMath::FRandRange(-160.0f, 90.0f), FMath::FRandRange(Wind.Box.Min.Z, Wind.Box.Max.Z));
				WindFx->Emit(At, FVector(0, 0, FMath::FRandRange(700.0f, 1300.0f)), FMath::FRandRange(0.25f, 0.6f), FMath::FRandRange(2.0f, 4.0f), FLinearColor(0.6f, 0.85f, 1.0f) * 5.0f, 0.0f, 0.0f);
			}
		}
	}
	UpdateGrinder(Player, DeltaTime);
	UpdatePlay(Player, PlayerBox, DeltaTime);

	// Lamps wake as the light passes and stay on: the world remembers where you've been.
	const FLinearColor Glow = Spark::Color(Polarity);
	for (FLamp& L : Lamps)
	{
		if (L.Target == 0.0f && FVector::Dist2D(FVector(L.Location.X, 0, 0), FVector(P.X, 0, 0)) < 550.0f && FMath::Abs(L.Location.Z - P.Z) < 900.0f)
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
			L.Light->SetIntensity(L.Candelas * L.Level * Stutter);
			if (L.Mid)
			{
				L.Mid->SetScalarParameterValue(TEXT("Intensity"), 0.03f + 30.0f * L.Level * Stutter);
			}
		}
	}
}

void ASparkLevel::UpdateGrinder(ASparkCharacter* Player, float DeltaTime)
{
	if (!Grinder || ChaseTriggerX < 0.0f)
	{
		return;
	}
	const FVector P = Player->GetActorLocation();
	if (!bChaseActive)
	{
		if (P.X > ChaseTriggerX && !Player->IsDead())
		{
			bChaseActive = true;
			GrinderLag = 1700.0f;
			GrinderX = P.X - GrinderLag;
			GrinderZ = P.Z + 250.0f;
			Player->Shake(0.7f);
			FSparkEvents::Send(ESparkEvent::ChaseStart, 0.0f, P);
		}
		return;
	}
	if (Player->IsFinished())
	{
		// It grinds to a halt at the door.
		GrinderLight->SetIntensity(FMath::FInterpTo(GrinderLight->Intensity, 0.0f, DeltaTime, 1.0f));
		return;
	}
	if (Player->IsDead())
	{
		bPlayerWasDead = true;
	}
	else if (bPlayerWasDead)
	{
		// Back off behind the checkpoint and come again.
		bPlayerWasDead = false;
		GrinderLag = 1500.0f;
		GrinderX = FMath::Min(GrinderX, Player->GetCheckpoint().X - GrinderLag);
	}
	else
	{
		// Relentless: slower than a clean run, but always in sight. It rolls in from the dark,
		// then sits on the robot's heels and eats every hesitation.
		GrinderLag = FMath::FInterpConstantTo(GrinderLag, 820.0f, DeltaTime, 300.0f);
		GrinderX = FMath::Max(GrinderX + 480.0f * DeltaTime, P.X - GrinderLag);
		if (P.X < GrinderX + 30.0f)
		{
			Player->Die(TEXT("grinder"));
		}
	}
	GrinderZ = FMath::FInterpTo(GrinderZ, P.Z + 250.0f, DeltaTime, 1.5f);
	const FVector Center(GrinderX - GrinderRadius, -90.0f, GrinderZ);
	Grinder->SetWorldLocation(Center);
	Grinder->AddLocalRotation(FRotator(-150.0f * DeltaTime, 0.0f, 0.0f));
	if (GrinderFlank)
	{
		// A second wheel meshed above the first, turning the other way (38 teeth drive 18).
		const float Reach = GrinderRadius * (2.85f + 1.35f) / 3.0f;
		const float Angle = FMath::DegreesToRadians(104.0f);
		GrinderFlank->SetWorldLocation(Center + FVector(FMath::Cos(Angle), 0.0f, FMath::Sin(Angle)) * Reach);
		GrinderFlank->AddLocalRotation(FRotator(150.0f * 38.0f / 18.0f * DeltaTime, 0.0f, 0.0f));
	}
	GrinderLight->SetWorldLocation(FVector(GrinderX - 150.0f, 260.0f, P.Z + 60.0f));
	GrinderLight->SetIntensity(1500.0f + 450.0f * FMath::Sin(Time * 23.0f));
	if (ASparkFx* Fx = ASparkFx::Get(this))
	{
		// Sparks where the teeth bite, level with the robot.
		for (int32 i = 0; i < 6; ++i)
		{
			const float A = FMath::FRandRange(-0.5f, 0.5f);
			const FVector Rim = Center + FVector(FMath::Cos(A), 0.0f, FMath::Sin(A)) * GrinderRadius + FVector(0, FMath::FRandRange(-60.0f, 160.0f), P.Z - GrinderZ - 30.0f);
			Fx->Emit(Rim, FVector(FMath::FRandRange(200.0f, 1100.0f), FMath::FRandRange(-100.0f, 200.0f), FMath::FRandRange(100.0f, 900.0f)), FMath::FRandRange(0.3f, 0.7f), FMath::FRandRange(4.0f, 8.0f),
				FLinearColor(1.0f, 0.4f, 0.1f) * 30.0f, -1400.0f, 0.5f);
		}
	}
	const float Near = FMath::Clamp(1.0f - (P.X - GrinderX) / 2200.0f, 0.0f, 1.0f);
	Player->Shake(0.12f + 0.28f * Near);
}
