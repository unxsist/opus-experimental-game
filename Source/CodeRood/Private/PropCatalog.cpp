#include "PropCatalog.h"

#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace
{
	FString Kit(const TCHAR* Name) { return FString::Printf(TEXT("/Game/Generated/Kit/SM_%s.SM_%s"), Name, Name); }
	FString Ph(const TCHAR* Name) { return FString::Printf(TEXT("/Game/Generated/PolyHaven/SM_%s.SM_%s"), Name, Name); }

	TArray<FPropKind> BuildKinds()
	{
		TArray<FPropKind> K;
		auto Add = [&K](const TCHAR* Name, TArray<FString> Paths, float Mass, float Anchor, FVector Size, FLinearColor Color, bool bSphere = false, bool bCylinder = false)
		{
			FPropKind& P = K.AddDefaulted_GetRef();
			P.Name = Name;
			P.MeshPaths = MoveTemp(Paths);
			P.MassKg = Mass;
			P.AnchorKg = Anchor;
			P.FallbackSize = Size;
			P.FallbackColor = Color;
			P.bFallbackSphere = bSphere;
			P.bFallbackCylinder = bCylinder;
		};
		// Yard clutter (Poly Haven scans)
		Add(TEXT("rubber_duck"), { Ph(TEXT("rubber_duck_toy")) }, 0.05f, 0, FVector(0.1), FLinearColor(0.9f, 0.75f, 0.05f));
		Add(TEXT("football"), { Ph(TEXT("football")) }, 0.45f, 0, FVector(0.22), FLinearColor::White, true);
		Add(TEXT("cardboard_box"), { Ph(TEXT("cardboard_box_01")) }, 1.0f, 0, FVector(0.4, 0.3, 0.3), FLinearColor(0.55f, 0.4f, 0.25f));
		Add(TEXT("watering_can"), { Ph(TEXT("watering_can_metal_01")) }, 1.0f, 0, FVector(0.4, 0.15, 0.3), FLinearColor(0.5f, 0.5f, 0.5f));
		Add(TEXT("boots"), { Ph(TEXT("rubber_boots")) }, 2.0f, 0, FVector(0.3, 0.2, 0.4), FLinearColor(0.1f, 0.2f, 0.1f));
		Add(TEXT("plastic_crate"), { Ph(TEXT("plastic_crate_01")) }, 2.0f, 0, FVector(0.5, 0.35, 0.3), FLinearColor(0.1f, 0.3f, 0.6f));
		Add(TEXT("garden_chair"), { Ph(TEXT("plastic_monobloc_chair_01")) }, 2.5f, 0, FVector(0.5, 0.5, 0.8), FLinearColor(0.9f, 0.9f, 0.88f));
		Add(TEXT("lifebuoy"), { Ph(TEXT("lifebuoy")) }, 2.5f, 0, FVector(0.7, 0.7, 0.12), FLinearColor(0.9f, 0.3f, 0.1f));
		Add(TEXT("gnome"), { Ph(TEXT("garden_gnome")) }, 3.0f, 0, FVector(0.2, 0.2, 0.4), FLinearColor(0.8f, 0.1f, 0.1f));
		Add(TEXT("trashbag"), { Ph(TEXT("trashbag")) }, 4.0f, 0, FVector(0.5, 0.5, 0.6), FLinearColor(0.05f, 0.05f, 0.05f), true);
		Add(TEXT("ladder"), { Ph(TEXT("wooden_ladder")) }, 7.0f, 0, FVector(0.5, 0.1, 3.0), FLinearColor(0.5f, 0.35f, 0.2f));
		Add(TEXT("trash_can"), { Ph(TEXT("metal_trash_can")) }, 8.0f, 0, FVector(0.5, 0.5, 0.8), FLinearColor(0.3f, 0.3f, 0.3f), false, true);
		Add(TEXT("tyre"), { Ph(TEXT("old_tyre")) }, 9.0f, 0, FVector(0.7, 0.7, 0.25), FLinearColor(0.03f, 0.03f, 0.03f), false, true);
		Add(TEXT("crate"), { Ph(TEXT("wooden_crate_01")) }, 12.0f, 0, FVector(0.6, 0.6, 0.6), FLinearColor(0.5f, 0.35f, 0.2f));
		Add(TEXT("propane"), { Ph(TEXT("propane_tank")) }, 18.0f, 0, FVector(0.35, 0.35, 0.8), FLinearColor(0.8f, 0.8f, 0.8f), false, true);
		Add(TEXT("garden_set"), { Ph(TEXT("outdoor_table_chair_set_01")) }, 25.0f, 0, FVector(1.5, 1.5, 0.8), FLinearColor(0.6f, 0.6f, 0.6f));
		Add(TEXT("bench"), { Ph(TEXT("painted_wooden_bench")) }, 30.0f, 0, FVector(1.6, 0.5, 0.8), FLinearColor(0.2f, 0.35f, 0.2f));
		Add(TEXT("picnic_table"), { Ph(TEXT("wooden_picnic_table")) }, 45.0f, 0, FVector(1.8, 1.6, 0.8), FLinearColor(0.5f, 0.35f, 0.2f));
		Add(TEXT("barrels"), { Ph(TEXT("wooden_barrels_01")) }, 60.0f, 0, FVector(0.74, 0.74, 0.92), FLinearColor(0.4f, 0.25f, 0.15f));
		// Dutch kit (Blender scripts)
		Add(TEXT("bike"), { Kit(TEXT("bike_omafiets")), Kit(TEXT("bike_omafiets_b")) }, 18.0f, 0, FVector(1.85, 0.12, 1.05), FLinearColor(0.03f, 0.03f, 0.035f));
		Add(TEXT("bike_b"), { Kit(TEXT("bike_omafiets_b")), Kit(TEXT("bike_omafiets")) }, 18.0f, 0, FVector(1.85, 0.12, 1.05), FLinearColor(0.35f, 0.05f, 0.05f));
		Add(TEXT("fence"), { Kit(TEXT("fence_post_wire")) }, 12.0f, 100.0f, FVector(3.0, 0.1, 1.1), FLinearColor(0.35f, 0.22f, 0.12f));
		Add(TEXT("farmgate"), { Kit(TEXT("fence_farmgate")) }, 60.0f, 150.0f, FVector(3.6, 0.15, 1.3), FLinearColor(0.85f, 0.85f, 0.8f));
		Add(TEXT("sheep"), { Kit(TEXT("sheep")) }, 70.0f, 0, FVector(1.1, 0.6, 0.85), FLinearColor(0.85f, 0.83f, 0.75f), true);
		Add(TEXT("haybale"), { Kit(TEXT("haybale_wrapped")) }, 500.0f, 0, FVector(1.2, 1.2, 1.2), FLinearColor(0.92f, 0.92f, 0.9f), false, true);
		Add(TEXT("haybale_open"), { Kit(TEXT("haybale_open")) }, 300.0f, 0, FVector(1.2, 1.2, 1.2), FLinearColor(0.6f, 0.5f, 0.25f), false, true);
		Add(TEXT("shed"), { Kit(TEXT("shed_garden")) }, 500.0f, 0, FVector(2.5, 2.0, 2.3), FLinearColor(0.25f, 0.28f, 0.22f));
		Add(TEXT("cow"), { Kit(TEXT("cow_holstein")) }, 650.0f, 0, FVector(2.3, 0.8, 1.45), FLinearColor(0.08f, 0.07f, 0.07f));
		Add(TEXT("car"), { Ph(TEXT("covered_car")) }, 1300.0f, 0, FVector(4.4, 1.8, 1.45), FLinearColor(0.2f, 0.25f, 0.35f));
		Add(TEXT("street_lamp"), { Ph(TEXT("street_lamp_01")) }, 120.0f, 400.0f, FVector(0.3, 0.3, 5.0), FLinearColor(0.2f, 0.2f, 0.2f), false, true);
		Add(TEXT("willow"), { Kit(TEXT("willow_pollard")) }, 800.0f, 2500.0f, FVector(0.6, 0.6, 4.0), FLinearColor(0.2f, 0.25f, 0.12f), false, true);
		Add(TEXT("poplar"), { Kit(TEXT("poplar")) }, 2000.0f, 3500.0f, FVector(1.2, 1.2, 18.0), FLinearColor(0.12f, 0.2f, 0.07f), false, true);
		Add(TEXT("boat"), { Ph(TEXT("dutch_ship_medium")) }, 8000.0f, 0, FVector(10.0, 3.0, 4.0), FLinearColor(0.3f, 0.2f, 0.12f));
		Add(TEXT("greenhouse"), { Kit(TEXT("greenhouse_module")) }, 2600.0f, 400.0f, FVector(4.0, 8.0, 5.8), FLinearColor(0.7f, 0.8f, 0.8f));
		Add(TEXT("barn"), { Kit(TEXT("farmhouse")) }, 80000.0f, 0, FVector(25.0, 12.0, 9.0), FLinearColor(0.32f, 0.12f, 0.08f));
		Add(TEXT("barn_b"), { Kit(TEXT("farmhouse_tiled")), Kit(TEXT("farmhouse")) }, 80000.0f, 0, FVector(25.0, 12.0, 9.0), FLinearColor(0.32f, 0.12f, 0.08f));
		Add(TEXT("house"), { Kit(TEXT("house_gable_step")), Kit(TEXT("house_terraced")) }, 45000.0f, 0, FVector(5.5, 9.5, 11.0), FLinearColor(0.42f, 0.18f, 0.12f));
		Add(TEXT("house_b"), { Kit(TEXT("house_gable_neck")), Kit(TEXT("house_terraced")) }, 45000.0f, 0, FVector(5.5, 9.5, 11.0), FLinearColor(0.35f, 0.15f, 0.1f));
		Add(TEXT("house_c"), { Kit(TEXT("house_gable_bell")), Kit(TEXT("house_terraced")) }, 45000.0f, 0, FVector(5.5, 9.5, 11.0), FLinearColor(0.45f, 0.22f, 0.15f));
		Add(TEXT("windmill"), { Kit(TEXT("windmill")) }, 90000.0f, 0, FVector(8.0, 8.0, 24.0), FLinearColor(0.22f, 0.2f, 0.18f), false, true);
		Add(TEXT("windmill_sails"), { Kit(TEXT("windmill_sails")) }, 4500.0f, 3000.0f, FVector(1.4, 28.0, 28.0), FLinearColor(0.85f, 0.85f, 0.8f));
		// Fodder meshes
		Add(TEXT("tulip_a"), { Kit(TEXT("tulip_a")) }, 0.05f, 0, FVector(0.05, 0.05, 0.07), FLinearColor::White);
		Add(TEXT("tulip_b"), { Kit(TEXT("tulip_b")), Kit(TEXT("tulip_a")) }, 0.05f, 0, FVector(0.05, 0.05, 0.07), FLinearColor::White);
		Add(TEXT("tulip_c"), { Kit(TEXT("tulip_c")), Kit(TEXT("tulip_a")) }, 0.05f, 0, FVector(0.05, 0.05, 0.07), FLinearColor::White);
		return K;
	}

	const TArray<FPropKind>& Kinds()
	{
		static TArray<FPropKind> Static = BuildKinds();
		return Static;
	}
}

const FPropKind* PropCatalog::Find(FName Kind)
{
	return Kinds().FindByPredicate([Kind](const FPropKind& K) { return K.Name == Kind; });
}

UStaticMesh* PropCatalog::LoadMesh(const FString& Path)
{
	if (!FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(Path)))
	{
		return nullptr;
	}
	return LoadObject<UStaticMesh>(nullptr, *Path);
}

UMaterialInterface* PropCatalog::LoadMaterial(const FString& Name)
{
	const FString Path = FString::Printf(TEXT("/Game/Generated/Materials/Instances/%s.%s"), *Name, *Name);
	return LoadObject<UMaterialInterface>(nullptr, *Path);
}

FResolvedProp PropCatalog::Resolve(FName Kind, UObject* MaterialOuter)
{
	static TMap<FName, FResolvedProp> Cache;
	if (const FResolvedProp* Hit = Cache.Find(Kind))
	{
		return *Hit;
	}

	FResolvedProp R;
	const FPropKind* K = Find(Kind);
	if (!K)
	{
		return R;
	}
	R.MassKg = K->MassKg;
	R.AnchorKg = K->AnchorKg;
	for (const FString& Path : K->MeshPaths)
	{
		if (UStaticMesh* Mesh = LoadMesh(Path))
		{
			Mesh->AddToRoot();
			R.Mesh = Mesh;
			Cache.Add(Kind, R);
			return R;
		}
	}

	// Greybox fallback: a colored engine shape at the object's real size.
	const TCHAR* Shape = K->bFallbackSphere ? TEXT("/Engine/BasicShapes/Sphere.Sphere")
		: (K->bFallbackCylinder ? TEXT("/Engine/BasicShapes/Cylinder.Cylinder") : TEXT("/Engine/BasicShapes/Cube.Cube"));
	R.Mesh = LoadObject<UStaticMesh>(nullptr, Shape);
	R.Scale = K->FallbackSize;
	R.PivotHeight = K->FallbackSize.Z * 50.0f;
	R.bIsFallback = true;
	if (UMaterialInterface* Base = LoadMaterial(TEXT("MI_Plastic_White")))
	{
		UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Base, MaterialOuter ? MaterialOuter : GetTransientPackage());
		Mid->SetVectorParameterValue(TEXT("Tint"), K->FallbackColor);
		Mid->SetScalarParameterValue(TEXT("Roughness"), 0.7f);
		Mid->AddToRoot();
		R.Material = Mid;
	}
	Cache.Add(Kind, R);
	return R;
}
