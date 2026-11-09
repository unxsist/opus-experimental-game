#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Bollenstreek.generated.h"

class UMaterialInterface;
class UStaticMesh;

/**
 * The vertical-slice region, built in code: a polder of raised parcels between water-filled
 * ditches, striped tulip fields, a farm yard where the storm is born, meadows, a village
 * along a poplar road, a greenhouse block and a windmill by the water.
 */
UCLASS()
class CODEROOD_API ABollenstreek : public AActor
{
	GENERATED_BODY()

public:
	ABollenstreek();

	UPROPERTY(EditAnywhere, Category = "Layout")
	int32 Seed = 1637;

protected:
	virtual void BeginPlay() override;

private:
	enum class EParcel : uint8 { Tulips, Meadow, Farm, Village, Greenhouses, Mill };

	void BuildLand();
	void BuildParcel(int32 X, int32 Y, EParcel Type);
	void BuildRoad(float Y);

	void Slab(const FVector& Center, const FVector& SizeCm, UMaterialInterface* Material, bool bCollide = true);
	class AStormProp* Place(FName Kind, const FVector& Ground, float Yaw);
	void Scatter(FName Kind, int32 Count, const FBox2D& Area, float MinYaw = 0.0f, float MaxYaw = 360.0f);
	void Row(FName Kind, const FVector& Start, const FVector& Step, int32 Count, float Yaw, float Jitter = 0.0f);
	void TulipField(const FVector& Center, const FVector2D& Size, int32 Palette);
	UMaterialInterface* PetalMaterial(const FLinearColor& Color);
	TMap<uint32, UMaterialInterface*> PetalMaterials;

	FVector ParcelCenter(int32 X, int32 Y) const;
	FBox2D ParcelBox(int32 X, int32 Y, float Inset) const;

	FRandomStream Random;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> Cube;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInterface>> Materials;

	// Parcel grid (cm).
	static constexpr int32 GridX = 8;
	static constexpr int32 GridY = 22;
	static constexpr float ParcelX = 10000.0f;
	static constexpr float ParcelY = 3600.0f;
	static constexpr float Ditch = 400.0f;
	static constexpr int32 RoadRow = 15;
	int32 SpawnParcelX = 3;
	int32 SpawnParcelY = 11;
};
