#include "Bollenstreek.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PropCatalog.h"
#include "StormFodderField.h"
#include "StormProp.h"

DEFINE_LOG_CATEGORY_STATIC(LogBollenstreek, Log, All);

ABollenstreek::ABollenstreek()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

FVector ABollenstreek::ParcelCenter(int32 X, int32 Y) const
{
	// The spawn parcel's center is the world origin.
	const float PitchX = ParcelX + Ditch;
	const float PitchY = ParcelY + Ditch;
	return FVector((X - SpawnParcelX) * PitchX, (Y - SpawnParcelY) * PitchY, 0.0f);
}

FBox2D ABollenstreek::ParcelBox(int32 X, int32 Y, float Inset) const
{
	const FVector C = ParcelCenter(X, Y);
	return FBox2D(FVector2D(C.X - ParcelX * 0.5f + Inset, C.Y - ParcelY * 0.5f + Inset), FVector2D(C.X + ParcelX * 0.5f - Inset, C.Y + ParcelY * 0.5f - Inset));
}

void ABollenstreek::Slab(const FVector& Center, const FVector& SizeCm, UMaterialInterface* Material, bool bCollide)
{
	const FTransform Xf(FRotator::ZeroRotator, Center, SizeCm / 100.0f);
	AStaticMeshActor* A = GetWorld()->SpawnActorDeferred<AStaticMeshActor>(AStaticMeshActor::StaticClass(), Xf);
	UStaticMeshComponent* M = A->GetStaticMeshComponent();
	M->SetMobility(EComponentMobility::Movable);
	M->SetStaticMesh(Cube);
	M->SetMaterial(0, Material);
	M->SetCollisionProfileName(bCollide ? UCollisionProfile::BlockAll_ProfileName : UCollisionProfile::NoCollision_ProfileName);
	// Flat land doesn't need to cast shadows, and huge non-Nanite casters flood the virtual shadow map.
	M->SetCastShadow(false);
	A->FinishSpawning(Xf);
	M->SetCollisionObjectType(ECC_WorldStatic);
}

AStormProp* ABollenstreek::Place(FName Kind, const FVector& Ground, float Yaw)
{
	const FResolvedProp R = PropCatalog::Resolve(Kind, this);
	if (!R.Mesh || (R.bIsFallback && (Kind == FName("sheep") || Kind == FName("cow"))))
	{
		return nullptr;
	}
	const FTransform Xf(FRotator(0.0f, Yaw, 0.0f), Ground + FVector(0.0f, 0.0f, R.PivotHeight + 1.0f), R.Scale);
	AStormProp* P = GetWorld()->SpawnActorDeferred<AStormProp>(AStormProp::StaticClass(), Xf);
	if (!P)
	{
		return nullptr;
	}
	P->Configure(R.Mesh, R.Material, R.Scale, R.MassKg * Random.FRandRange(0.9f, 1.1f), R.AnchorKg);
	P->Kind = Kind;
	P->FinishSpawning(Xf);
	return P;
}

void ABollenstreek::Scatter(FName Kind, int32 Count, const FBox2D& Area, float MinYaw, float MaxYaw)
{
	for (int32 i = 0; i < Count; ++i)
	{
		const FVector P(Random.FRandRange(Area.Min.X, Area.Max.X), Random.FRandRange(Area.Min.Y, Area.Max.Y), 0.0f);
		Place(Kind, P, Random.FRandRange(MinYaw, MaxYaw));
	}
}

void ABollenstreek::Row(FName Kind, const FVector& Start, const FVector& Step, int32 Count, float Yaw, float Jitter)
{
	for (int32 i = 0; i < Count; ++i)
	{
		const FVector J(Random.FRandRange(-Jitter, Jitter), Random.FRandRange(-Jitter, Jitter), 0.0f);
		Place(Kind, Start + Step * i + J, Yaw + Random.FRandRange(-3.0f, 3.0f));
	}
}

UMaterialInterface* ABollenstreek::PetalMaterial(const FLinearColor& Color)
{
	const uint32 Key = Color.ToFColor(false).ToPackedARGB();
	if (UMaterialInterface** Found = PetalMaterials.Find(Key))
	{
		return *Found;
	}
	UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(PropCatalog::LoadMaterial(TEXT("MI_Ground_Soil")), this);
	// Soil carpeted with petals: mostly the flower color, some earth showing through.
	Mid->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.35f, 0.3f, 0.28f) + Color * 2.6f);
	Mid->SetScalarParameterValue(TEXT("MacroStrength"), 0.45f);
	PetalMaterials.Add(Key, Mid);
	Materials.Add(Mid);
	return Mid;
}

void ABollenstreek::TulipField(const FVector& Center, const FVector2D& Size, int32 Palette)
{
	static const FLinearColor Red(0.55f, 0.012f, 0.01f), Yellow(0.85f, 0.55f, 0.01f), Pink(0.8f, 0.12f, 0.3f),
		Orange(0.9f, 0.22f, 0.01f), White(0.85f, 0.83f, 0.78f), Purple(0.22f, 0.02f, 0.25f), Salmon(0.9f, 0.35f, 0.22f);
	const TArray<TArray<FLinearColor>> Palettes = {
		{ Red, Red, Yellow, Yellow },
		{ Pink, White, Pink, Purple },
		{ Orange, Orange, Yellow },
		{ Red },
		{ Yellow },
		{ Purple, White, Salmon },
		{ Pink },
		{ White, Red },
	};

	TArray<UStaticMesh*> Variants;
	FResolvedProp First;
	for (FName Kind : { FName("tulip_a"), FName("tulip_b"), FName("tulip_c") })
	{
		const FResolvedProp R = PropCatalog::Resolve(Kind, this);
		if (R.Mesh && !R.bIsFallback)
		{
			Variants.AddUnique(R.Mesh);
		}
		if (!First.Mesh)
		{
			First = R;
		}
	}
	const bool bFallback = Variants.Num() == 0;

	AStormFodderField* Field = GetWorld()->SpawnActor<AStormFodderField>(AStormFodderField::StaticClass(), FTransform(Center));
	Field->MassPerInstanceKg = 0.02f;
	if (bFallback)
	{
		// Greybox: a colored flower head per plant until the modeled tulip exists.
		UStaticMesh* Head = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		Field->PlantRows({ Head }, PropCatalog::LoadMaterial(TEXT("MI_Tulip_Petal")), FVector(0.05f, 0.05f, 0.07f), 42.0f,
			Size, 30.0f, 30.0f, Palettes[Palette % Palettes.Num()], 12, 5.0f, 0.85f, 1.15f, Random.RandHelper(1 << 30));
	}
	else
	{
		Field->PlantRows(Variants, nullptr, FVector::OneVector, 0.0f,
			Size, 28.0f, 26.0f, Palettes[Palette % Palettes.Num()], 12, 5.0f, 1.1f, 1.4f, Random.RandHelper(1 << 30));
	}

	// Petal-strewn bands under each stripe, so the fields read as ribbons of color from the air.
	const TArray<FLinearColor>& Colors = Palettes[Palette % Palettes.Num()];
	const float StripeWidth = 12 * 28.0f;
	const int32 Stripes = FMath::CeilToInt(Size.Y / StripeWidth);
	for (int32 i = 0; i < Stripes; ++i)
	{
		const float Y0 = -Size.Y * 0.5f + i * StripeWidth;
		const float W = FMath::Min(StripeWidth, Size.Y * 0.5f - Y0);
		Slab(Center + FVector(0.0f, Y0 + W * 0.5f, 0.6f), FVector(Size.X, W, 1.0f), PetalMaterial(Colors[i % Colors.Num()]), false);
	}
}

void ABollenstreek::BuildLand()
{
	UMaterialInterface* Grass = PropCatalog::LoadMaterial(TEXT("MI_Ground_Grass"));
	UMaterialInterface* Water = PropCatalog::LoadMaterial(TEXT("MI_Water"));

	const FVector Min = ParcelCenter(0, 0) - FVector(ParcelX * 0.5f + Ditch, ParcelY * 0.5f + Ditch, 0.0f);
	const FVector Max = ParcelCenter(GridX - 1, GridY - 1) + FVector(ParcelX * 0.5f + Ditch, ParcelY * 0.5f + Ditch, 0.0f);
	const FVector Mid = (Min + Max) * 0.5f;
	const FVector Ext = Max - Min;

	// Water at the bottom of every ditch.
	Slab(FVector(Mid.X, Mid.Y, -135.0f), FVector(Ext.X, Ext.Y, 200.0f), Water);

	// Land out to the horizon around the polder grid.
	const float Far = 2000000.0f;
	Slab(FVector(Mid.X, Max.Y + Far * 0.5f, -50.0f), FVector(Ext.X + Far * 2.0f, Far, 100.0f), Grass);
	Slab(FVector(Mid.X, Min.Y - Far * 0.5f, -50.0f), FVector(Ext.X + Far * 2.0f, Far, 100.0f), Grass);
	Slab(FVector(Max.X + Far * 0.5f, Mid.Y, -50.0f), FVector(Far, Ext.Y, 100.0f), Grass);
	Slab(FVector(Min.X - Far * 0.5f, Mid.Y, -50.0f), FVector(Far, Ext.Y, 100.0f), Grass);
}

void ABollenstreek::BuildRoad(float Y)
{
	UMaterialInterface* Asphalt = PropCatalog::LoadMaterial(TEXT("MI_Ground_Asphalt"));
	UMaterialInterface* Grass = PropCatalog::LoadMaterial(TEXT("MI_Ground_Grass"));
	const FVector A = ParcelCenter(0, RoadRow);
	const FVector B = ParcelCenter(GridX - 1, RoadRow);
	const float Length = (B.X - A.X) + ParcelX + Ditch * 2.0f;
	const float MidX = (A.X + B.X) * 0.5f;
	// A dike road: raised verge with asphalt on top and poplars along both sides.
	Slab(FVector(MidX, Y, -40.0f), FVector(Length, ParcelY + Ditch, 100.0f), Grass);
	Slab(FVector(MidX, Y, 12.0f), FVector(Length, 650.0f, 6.0f), Asphalt);
	Row(TEXT("poplar"), FVector(A.X - ParcelX * 0.5f, Y - 700.0f, 10.0f), FVector(1100.0f, 0, 0), FMath::FloorToInt(Length / 1100.0f), 0.0f, 60.0f);
	Row(TEXT("poplar"), FVector(A.X - ParcelX * 0.5f + 550.0f, Y + 700.0f, 10.0f), FVector(1100.0f, 0, 0), FMath::FloorToInt(Length / 1100.0f), 0.0f, 60.0f);
	Row(TEXT("street_lamp"), FVector(A.X - ParcelX * 0.5f, Y - 420.0f, 10.0f), FVector(3500.0f, 0, 0), FMath::FloorToInt(Length / 3500.0f), 90.0f);
	// Parked cars on the verge.
	for (float X = A.X - ParcelX * 0.5f + 800.0f; X < A.X - ParcelX * 0.5f + Length; X += Random.FRandRange(1800.0f, 5200.0f))
	{
		Place(TEXT("car"), FVector(X, Y + (Random.FRand() < 0.5f ? 470.0f : -470.0f), 10.0f), Random.FRand() < 0.5f ? 0.0f : 180.0f);
	}
}

void ABollenstreek::BuildParcel(int32 X, int32 Y, EParcel Type)
{
	UMaterialInterface* Grass = PropCatalog::LoadMaterial(TEXT("MI_Ground_Grass"));
	UMaterialInterface* Soil = PropCatalog::LoadMaterial(TEXT("MI_Ground_Soil"));
	UMaterialInterface* Klinker = PropCatalog::LoadMaterial(TEXT("MI_Ground_Klinker"));
	UMaterialInterface* Gravel = PropCatalog::LoadMaterial(TEXT("MI_Ground_Gravel"));
	const FVector C = ParcelCenter(X, Y);
	const FBox2D Inner = ParcelBox(X, Y, 250.0f);

	Slab(C - FVector(0, 0, 50.0f), FVector(ParcelX, ParcelY, 100.0f), Type == EParcel::Tulips ? Soil : Grass);

	switch (Type)
	{
	case EParcel::Tulips:
		TulipField(C, FVector2D(ParcelX - 300.0f, ParcelY - 300.0f), X * 7 + Y * 3);
		break;

	case EParcel::Meadow:
	{
		const int32 Flavor = (X + Y * 3) % 3;
		if (Flavor == 0)
		{
			Scatter(TEXT("cow"), 8, Inner);
		}
		else if (Flavor == 1)
		{
			Scatter(TEXT("sheep"), 14, Inner);
		}
		else
		{
			Scatter(TEXT("haybale"), 10, Inner);
		}
		// Rows of wrapped bales along the field edge.
		Row(TEXT("haybale"), FVector(Inner.Min.X + 400.0f, Inner.Max.Y - 250.0f, 0), FVector(160.0f, 0, 0), 6 + Random.RandRange(0, 8), 0.0f, 15.0f);
		// Fence along the near ditch, pollard willows along the far one.
		Row(TEXT("fence"), FVector(Inner.Min.X, Inner.Min.Y, 0), FVector(311.0f, 0, 0), FMath::FloorToInt((Inner.Max.X - Inner.Min.X) / 311.0f), 0.0f);
		Scatter(TEXT("haybale_open"), 3, Inner);
		Row(TEXT("willow"), FVector(Inner.Min.X + 300.0f, Inner.Max.Y + 120.0f, 0), FVector(900.0f, 0, 0), 10, 0.0f, 80.0f);
		Place(TEXT("farmgate"), FVector(Inner.Min.X - 100.0f, C.Y, 0), 90.0f);
		break;
	}

	case EParcel::Farm:
	{
		// The storm is born here, in a farm yard full of small things.
		Slab(FVector(C.X + 2200.0f, C.Y, 2.0f), FVector(3200.0f, 2600.0f, 6.0f), Klinker, false);
		Place(C.IsNearlyZero() || Random.FRand() < 0.5f ? FName("barn") : FName("barn_b"), FVector(C.X + 3400.0f, C.Y + 300.0f, 0), 0.0f);
		Place(TEXT("shed"), FVector(C.X + 1200.0f, C.Y + 1300.0f, 0), 15.0f);
		const FBox2D Yard(FVector2D(C.X - 1500.0f, C.Y - 1200.0f), FVector2D(C.X + 1500.0f, C.Y + 1200.0f));
		for (FName Kind : { FName("rubber_duck"), FName("football"), FName("cardboard_box"), FName("watering_can"), FName("boots"),
			FName("plastic_crate"), FName("garden_chair"), FName("gnome"), FName("trashbag"), FName("lifebuoy") })
		{
			Scatter(Kind, 6, Yard);
		}
		Scatter(TEXT("garden_chair"), 10, Yard);
		Scatter(TEXT("trash_can"), 4, Yard);
		Scatter(TEXT("crate"), 6, Yard);
		Scatter(TEXT("tyre"), 4, Yard);
		Scatter(TEXT("ladder"), 2, Yard);
		Scatter(TEXT("propane"), 2, Yard);
		Place(TEXT("garden_set"), FVector(C.X - 900.0f, C.Y + 600.0f, 0), 20.0f);
		Place(TEXT("picnic_table"), FVector(C.X + 600.0f, C.Y - 800.0f, 0), -10.0f);
		Place(TEXT("bench"), FVector(C.X + 1300.0f, C.Y + 900.0f, 0), 180.0f);
		Place(TEXT("barrels"), FVector(C.X + 1700.0f, C.Y - 400.0f, 0), 0.0f);
		Row(TEXT("bike"), FVector(C.X - 2200.0f, C.Y - 1500.0f, 0), FVector(0, 65.0f, 0), 8, 90.0f);
		Row(TEXT("bike_b"), FVector(C.X - 2200.0f, C.Y - 900.0f, 0), FVector(0, 65.0f, 0), 5, 90.0f);
		Scatter(TEXT("haybale"), 6, FBox2D(FVector2D(C.X - 4500.0f, C.Y - 1400.0f), FVector2D(C.X - 3000.0f, C.Y + 1400.0f)));
		Place(TEXT("car"), FVector(C.X + 1800.0f, C.Y - 1200.0f, 0), 75.0f);
		Row(TEXT("willow"), FVector(Inner.Min.X, Inner.Max.Y + 120.0f, 0), FVector(900.0f, 0, 0), 11, 0.0f, 80.0f);
		break;
	}

	case EParcel::Village:
	{
		// Terraced canal houses in a continuous row facing the road, klinker pavement, bikes everywhere.
		const bool bNorth = Y > RoadRow;
		const float Edge = bNorth ? C.Y - ParcelY * 0.5f : C.Y + ParcelY * 0.5f;
		const float Toward = bNorth ? 1.0f : -1.0f;     // away from the road
		Slab(FVector(C.X, Edge + Toward * 300.0f, 3.0f), FVector(ParcelX, 600.0f, 6.0f), Klinker, false);
		const float Yaw = bNorth ? -90.0f : 90.0f;      // facade (+X) faces the road
		const float HouseY = Edge + Toward * (650.0f + 543.0f);
		const FName Houses[] = { TEXT("house"), TEXT("house_b"), TEXT("house_c") };
		const int32 Count = FMath::FloorToInt((ParcelX - 400.0f) / 560.0f);
		for (int32 i = 0; i < Count; ++i)
		{
			const float HX = C.X - ParcelX * 0.5f + 480.0f + i * 560.0f;
			Place(Houses[Random.RandRange(0, 2)], FVector(HX, HouseY, 0), Yaw);
			if (Random.FRand() < 0.7f)
			{
				Place(Random.FRand() < 0.6f ? FName("bike") : FName("bike_b"), FVector(HX + Random.FRandRange(-150.0f, 150.0f), Edge + Toward * 450.0f, 0), Yaw + 90.0f + Random.FRandRange(-8.0f, 8.0f));
			}
			if (Random.FRand() < 0.25f)
			{
				Place(TEXT("trash_can"), FVector(HX + 200.0f, Edge + Toward * 560.0f, 0), 0.0f);
			}
			// Back gardens: sheds, chairs, a bike.
			const float GardenY = HouseY + Toward * 900.0f;
			if (Random.FRand() < 0.5f)
			{
				Place(TEXT("shed"), FVector(HX, GardenY + Toward * 300.0f, 0), Yaw + 180.0f);
			}
			if (Random.FRand() < 0.6f)
			{
				Place(TEXT("garden_chair"), FVector(HX + Random.FRandRange(-150.0f, 150.0f), GardenY, 0), Random.FRandRange(0.0f, 360.0f));
			}
			if (Random.FRand() < 0.3f)
			{
				Place(TEXT("gnome"), FVector(HX + 120.0f, GardenY - Toward * 120.0f, 0), Random.FRandRange(0.0f, 360.0f));
			}
		}
		break;
	}

	case EParcel::Greenhouses:
	{
		const int32 NX = FMath::FloorToInt((ParcelX - 400.0f) / 400.0f);
		const int32 NY = FMath::FloorToInt((ParcelY - 400.0f) / 800.0f);
		for (int32 gx = 0; gx < NX; ++gx)
		{
			for (int32 gy = 0; gy < NY; ++gy)
			{
				Place(TEXT("greenhouse"), FVector(C.X - (NX - 1) * 200.0f + gx * 400.0f, C.Y - (NY - 1) * 400.0f + gy * 800.0f, 0), 0.0f);
			}
		}
		break;
	}

	case EParcel::Mill:
	{
		// The mill, sails turning slowly into the wind until the storm takes them.
		const FVector MillPos(C.X + ParcelX * 0.35f, C.Y, 0);
		const float MillYaw = 30.0f;
		Place(TEXT("windmill"), MillPos, MillYaw);
		const FResolvedProp Sails = PropCatalog::Resolve(TEXT("windmill_sails"), this);
		if (Sails.Mesh && !Sails.bIsFallback)
		{
			const FVector Hub = MillPos + FRotator(0.0f, MillYaw, 0.0f).RotateVector(FVector(352.0f, 0.0f, 2176.0f));
			const FTransform Xf(FRotator(8.0f, MillYaw, 0.0f), Hub);
			AStormProp* P = GetWorld()->SpawnActorDeferred<AStormProp>(AStormProp::StaticClass(), Xf);
			P->Configure(Sails.Mesh, nullptr, FVector::OneVector, Sails.MassKg, Sails.AnchorKg);
			P->Kind = TEXT("windmill_sails");
			P->FinishSpawning(Xf);
			P->SetSpin(-22.0f);
		}
		Scatter(TEXT("sheep"), 8, Inner);
		Row(TEXT("willow"), FVector(Inner.Min.X, Inner.Min.Y - 120.0f, 0), FVector(900.0f, 0, 0), 10, 0.0f, 80.0f);
		break;
	}
	}
}

void ABollenstreek::BeginPlay()
{
	Super::BeginPlay();
	Random.Initialize(Seed);
	Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));

	BuildLand();

	for (int32 X = 0; X < GridX; ++X)
	{
		for (int32 Y = 0; Y < GridY; ++Y)
		{
			if (Y == RoadRow)
			{
				continue;
			}
			EParcel Type = EParcel::Meadow;
			const int32 DX = X - SpawnParcelX;
			const int32 DY = Y - SpawnParcelY;
			if (DX == 0 && DY == 0)
			{
				Type = EParcel::Farm;
			}
			else if (Y == RoadRow - 1 || Y == RoadRow + 1)
			{
				Type = (X >= 2 && X <= 5) ? EParcel::Village : EParcel::Meadow;
			}
			else if (FMath::Abs(DY) <= 2 && FMath::Abs(DX) <= 1)
			{
				Type = EParcel::Tulips;
			}
			else if (X == 6 && Y == 4)
			{
				Type = EParcel::Greenhouses;
			}
			else if ((X == 0 && Y == 19) || (X == 5 && Y == 8))
			{
				Type = EParcel::Mill;
			}
			else if (X >= 5 && Random.FRand() < 0.2f)
			{
				Type = EParcel::Tulips;
			}
			else if (Random.FRand() < 0.12f)
			{
				Type = EParcel::Farm;
			}
			BuildParcel(X, Y, Type);
		}
	}
	BuildRoad(ParcelCenter(0, RoadRow).Y);

	UE_LOG(LogBollenstreek, Display, TEXT("Bollenstreek built"));
}
