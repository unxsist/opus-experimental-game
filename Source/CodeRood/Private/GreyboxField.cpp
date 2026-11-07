#include "GreyboxField.h"

#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "StormProp.h"

DEFINE_LOG_CATEGORY_STATIC(LogGreybox, Log, All);

AGreyboxField::AGreyboxField()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

UMaterialInterface* AGreyboxField::MakeMaterial(const FLinearColor& Color)
{
	UMaterialInstanceDynamic* Mat = UMaterialInstanceDynamic::Create(BaseMaterial, this);
	Mat->SetVectorParameterValue(TEXT("Color"), Color);
	Materials.Add(Mat);
	return Mat;
}

void AGreyboxField::SpawnProp(const FPropKind& Kind, const FVector& GroundLocation, float Yaw, UMaterialInterface* Material)
{
	UStaticMesh* Mesh = Kind.bSphere ? Sphere.Get() : (Kind.bCylinder ? Cylinder.Get() : Cube.Get());
	// Engine basic shapes are 1 m; scale is the size in meters.
	const FVector Scale = Kind.Size;
	const FVector Location = GroundLocation + FVector(0.0f, 0.0f, Kind.Size.Z * 50.0f + 1.0f);
	const FTransform Transform(FRotator(0.0f, Yaw, 0.0f), Location, Scale);

	AStormProp* Prop = GetWorld()->SpawnActorDeferred<AStormProp>(AStormProp::StaticClass(), Transform);
	if (!Prop)
	{
		return;
	}
	Prop->Configure(Mesh, Material, Scale, Random.FRandRange(Kind.MassMin, Kind.MassMax), Kind.AnchorKg);
	Prop->FinishSpawning(Transform);
	++SpawnedCount;
}

void AGreyboxField::BeginPlay()
{
	Super::BeginPlay();
	Random.Initialize(Seed);

	Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	BaseMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (!Cube || !Sphere || !Cylinder || !BaseMaterial)
	{
		UE_LOG(LogGreybox, Error, TEXT("Engine basic shapes missing"));
		return;
	}

	//                 name       sphere cyl    size (m)                 mass min  max     anchor  color
	const FPropKind Petal   { TEXT("petal"),  false, false, FVector(0.06, 0.04, 0.01),  0.01f,   0.03f,    0.0f, FLinearColor::White };
	const FPropKind Leaf    { TEXT("leaf"),   false, false, FVector(0.15, 0.10, 0.02),  0.05f,   0.15f,    0.0f, FLinearColor(0.20f, 0.30f, 0.06f) };
	const FPropKind Litter  { TEXT("litter"), false, false, FVector(0.30, 0.20, 0.15),  0.3f,    0.8f,     0.0f, FLinearColor(0.55f, 0.52f, 0.45f) };
	const FPropKind Chair   { TEXT("chair"),  false, false, FVector(0.50, 0.50, 0.80),  3.0f,    6.0f,     0.0f, FLinearColor(0.80f, 0.80f, 0.78f) };
	const FPropKind Bike    { TEXT("bike"),   false, false, FVector(1.70, 0.10, 1.00),  12.0f,   18.0f,    0.0f, FLinearColor(0.05f, 0.05f, 0.06f) };
	const FPropKind Fence   { TEXT("fence"),  false, false, FVector(2.50, 0.08, 1.10),  20.0f,   30.0f,  100.0f, FLinearColor(0.35f, 0.22f, 0.12f) };
	const FPropKind Sheep   { TEXT("sheep"),  true,  false, FVector(1.10, 0.70, 0.80),  60.0f,   80.0f,    0.0f, FLinearColor(0.85f, 0.83f, 0.75f) };
	const FPropKind Shed    { TEXT("shed"),   false, false, FVector(2.50, 2.00, 2.20),  400.0f,  800.0f,   0.0f, FLinearColor(0.25f, 0.28f, 0.22f) };
	const FPropKind Cow     { TEXT("cow"),    false, false, FVector(2.20, 0.80, 1.40),  550.0f,  700.0f,   0.0f, FLinearColor(0.10f, 0.09f, 0.08f) };
	const FPropKind Car     { TEXT("car"),    false, false, FVector(4.40, 1.80, 1.45),  1200.0f, 1600.0f,  0.0f, FLinearColor(0.15f, 0.25f, 0.45f) };
	const FPropKind Tree    { TEXT("tree"),   false, true,  FVector(0.60, 0.60, 9.00),  1500.0f, 2500.0f, 3000.0f, FLinearColor(0.16f, 0.12f, 0.08f) };
	const FPropKind Barn    { TEXT("barn"),   false, false, FVector(16.0, 10.0, 8.00),  20000.0f, 30000.0f, 0.0f, FLinearColor(0.30f, 0.10f, 0.07f) };
	const FPropKind House   { TEXT("house"),  false, false, FVector(9.00, 7.00, 9.00),  40000.0f, 50000.0f, 0.0f, FLinearColor(0.42f, 0.18f, 0.12f) };
	const FPropKind Mill    { TEXT("mill"),   false, true,  FVector(7.00, 7.00, 26.0),  120000.0f, 120000.0f, 500000.0f, FLinearColor(0.22f, 0.20f, 0.18f) };

	// Tulip field around the spawn: stripes of color, the way the Bollenstreek looks from above.
	const FLinearColor TulipColors[] = {
		FLinearColor(0.80f, 0.02f, 0.02f), FLinearColor(0.95f, 0.70f, 0.02f), FLinearColor(0.85f, 0.20f, 0.45f),
		FLinearColor(0.95f, 0.35f, 0.02f), FLinearColor(0.90f, 0.88f, 0.85f), FLinearColor(0.40f, 0.05f, 0.35f) };
	TArray<UMaterialInterface*> TulipMats;
	for (const FLinearColor& C : TulipColors)
	{
		TulipMats.Add(MakeMaterial(C));
	}
	const int32 Stripes = 12;
	const float StripeWidth = 400.0f;
	for (int32 s = 0; s < Stripes; ++s)
	{
		UMaterialInterface* Mat = TulipMats[s % TulipMats.Num()];
		const float X0 = (s - Stripes / 2) * StripeWidth;
		for (int32 i = 0; i < 220; ++i)
		{
			const FVector P(X0 + Random.FRandRange(40.0f, StripeWidth - 40.0f), Random.FRandRange(-2400.0f, 2400.0f), 0.0f);
			SpawnProp(Petal, P, Random.FRandRange(0.0f, 360.0f), Mat);
		}
	}

	auto Scatter = [this](const FPropKind& Kind, int32 Count, float MinRadius, float MaxRadius, UMaterialInterface* Mat)
	{
		for (int32 i = 0; i < Count; ++i)
		{
			const float Angle = Random.FRandRange(0.0f, 2.0f * PI);
			const float R = FMath::Sqrt(Random.FRandRange(MinRadius * MinRadius, MaxRadius * MaxRadius));
			SpawnProp(Kind, FVector(FMath::Cos(Angle) * R, FMath::Sin(Angle) * R, 0.0f), Random.FRandRange(0.0f, 360.0f), Mat);
		}
	};

	Scatter(Leaf, 800, 0.0f, 4000.0f, MakeMaterial(Leaf.Color));
	Scatter(Litter, 400, 1000.0f, 6000.0f, MakeMaterial(Litter.Color));
	Scatter(Chair, 150, 2500.0f, 7000.0f, MakeMaterial(Chair.Color));

	// Bike racks: tight rows, the Dutch way.
	UMaterialInterface* BikeMat = MakeMaterial(Bike.Color);
	for (int32 Rack = 0; Rack < 10; ++Rack)
	{
		const float Angle = Random.FRandRange(0.0f, 2.0f * PI);
		const float R = Random.FRandRange(5000.0f, 9000.0f);
		const FVector Base(FMath::Cos(Angle) * R, FMath::Sin(Angle) * R, 0.0f);
		const float Yaw = Random.FRandRange(0.0f, 180.0f);
		const FVector Along = FRotator(0.0f, Yaw + 90.0f, 0.0f).RotateVector(FVector::ForwardVector);
		for (int32 b = 0; b < 30; ++b)
		{
			SpawnProp(Bike, Base + Along * (b * 45.0f), Yaw + Random.FRandRange(-6.0f, 6.0f), BikeMat);
		}
	}

	// Fences along field edges.
	UMaterialInterface* FenceMat = MakeMaterial(Fence.Color);
	for (int32 Line = 0; Line < 10; ++Line)
	{
		const float Angle = Random.FRandRange(0.0f, 2.0f * PI);
		const float R = Random.FRandRange(7000.0f, 14000.0f);
		const FVector Base(FMath::Cos(Angle) * R, FMath::Sin(Angle) * R, 0.0f);
		const float Yaw = Random.FRandRange(0.0f, 180.0f);
		const FVector Along = FRotator(0.0f, Yaw, 0.0f).RotateVector(FVector::ForwardVector);
		for (int32 f = 0; f < 30; ++f)
		{
			SpawnProp(Fence, Base + Along * (f * 255.0f), Yaw, FenceMat);
		}
	}

	Scatter(Sheep, 60, 8000.0f, 16000.0f, MakeMaterial(Sheep.Color));
	Scatter(Shed, 30, 10000.0f, 20000.0f, MakeMaterial(Shed.Color));
	Scatter(Cow, 40, 12000.0f, 24000.0f, MakeMaterial(Cow.Color));
	Scatter(Car, 40, 14000.0f, 28000.0f, MakeMaterial(Car.Color));

	// Tree rows (populieren) along imaginary roads.
	UMaterialInterface* TreeMat = MakeMaterial(Tree.Color);
	for (int32 Row = 0; Row < 6; ++Row)
	{
		const float Angle = Row * (PI / 3.0f) + Random.FRandRange(-0.2f, 0.2f);
		const FVector Dir(FMath::Cos(Angle), FMath::Sin(Angle), 0.0f);
		for (int32 t = 0; t < 20; ++t)
		{
			SpawnProp(Tree, Dir * (16000.0f + t * 900.0f), 0.0f, TreeMat);
		}
	}

	Scatter(Barn, 8, 26000.0f, 36000.0f, MakeMaterial(Barn.Color));

	// A village: houses in a cluster with a mill at its edge.
	UMaterialInterface* HouseMat = MakeMaterial(House.Color);
	const FVector Village(38000.0f, 12000.0f, 0.0f);
	for (int32 h = 0; h < 12; ++h)
	{
		const FVector Offset((h % 4) * 1400.0f, (h / 4) * 1300.0f, 0.0f);
		SpawnProp(House, Village + Offset, Random.FRandRange(-4.0f, 4.0f), HouseMat);
	}
	SpawnProp(Mill, Village + FVector(-2500.0f, 5000.0f, 0.0f), 0.0f, MakeMaterial(Mill.Color));

	UE_LOG(LogGreybox, Display, TEXT("Greybox field spawned %d props"), SpawnedCount);
}
