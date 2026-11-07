#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GreyboxField.generated.h"

class UMaterialInterface;
class UStaticMesh;

/**
 * Greybox stand-in for the Bollenstreek: grey shapes with the masses of the real things,
 * laid out in rings so a fresh dust devil can grow from petals to houses.
 * Colors hint at what each shape will become (tulip petals are tulip colored).
 */
UCLASS()
class CODEROOD_API AGreyboxField : public AActor
{
	GENERATED_BODY()

public:
	AGreyboxField();

	UPROPERTY(EditAnywhere, Category = "Greybox")
	int32 Seed = 1953;

protected:
	virtual void BeginPlay() override;

private:
	struct FPropKind
	{
		const TCHAR* Name;
		bool bSphere;
		bool bCylinder;
		FVector Size;          // meters
		float MassMin;
		float MassMax;
		float AnchorKg;
		FLinearColor Color;
	};

	void SpawnProp(const FPropKind& Kind, const FVector& GroundLocation, float Yaw, UMaterialInterface* Material);
	UMaterialInterface* MakeMaterial(const FLinearColor& Color);

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> Cube;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> Sphere;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> Cylinder;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> BaseMaterial;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInterface>> Materials;

	FRandomStream Random;
	int32 SpawnedCount = 0;
};
