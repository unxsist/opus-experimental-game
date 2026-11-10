#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SparkTypes.h"
#include "SparkLevel.generated.h"

class ASparkCharacter;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class UStaticMesh;
class UStaticMeshComponent;

enum class ESparkThing : uint8 { Spike, Barrier, Mote, Crystal, Checkpoint, Goal, PolarityBlock, Piston };

/** One interactive piece of the level. */
struct FSparkThing
{
	ESparkThing Type = ESparkThing::Mote;
	FBox Bounds = FBox(ForceInit);
	UStaticMeshComponent* Mesh = nullptr;
	UMaterialInstanceDynamic* Mid = nullptr;
	UPointLightComponent* Light = nullptr;
	ESparkPolarity Polarity = ESparkPolarity::Cyan;
	bool bActive = true;
	bool bSolid = false;
	float Timer = 0.0f;
	float Phase = 0.0f;
	FVector Base = FVector::ZeroVector;
	// Pistons
	USceneComponent* Visual = nullptr;
	float Travel = 0.0f;
	float Drop = 0.0f;       // current distance below the rest position
	int32 State = 0;         // 0 waiting up, 1 slamming, 2 held down, 3 rising
};

/**
 * The level, built from a text map (Levels/Level01.inl):
 *   #  hull            A/B  amber/cyan light block (solid only in that color)
 *   ^  spikes          a/b  amber/cyan light barrier (deadly unless you match)
 *   o  light mote      *    dash crystal          C  checkpoint
 *   S  start           E    exit
 *   f  updraft (fan wind lifts you)     G    the grinder wakes here and chases you to the exit
 *   -  catwalk         P    piston (bottom-left cell of a 2x2 head that slams down to the floor)
 *   j d u x k          autopilot hints: jump, dash right, dash up-right, switch color, wall-kick
 */
UCLASS()
class SPARK_API ASparkLevel : public AActor
{
	GENERATED_BODY()

public:
	ASparkLevel();

	void Build();
	virtual void Tick(float DeltaTime) override;

	static ASparkLevel* Get(const UObject* WorldContext);

	FVector GetStart() const { return Start; }
	TCHAR CellAt(const FVector& Location) const;
	TCHAR Cell(int32 X, int32 Y) const;
	bool IsHull(int32 X, int32 Y) const { return Cell(X, Y) == TEXT('#'); }
	FVector CellCenter(int32 X, int32 Y) const { return FVector((X + 0.5f) * Spark::Cell, 0.0f, (Y + 0.5f) * Spark::Cell); }
	int32 GetWidth() const { return Width; }
	int32 GetMoteCount() const { return MoteCount; }

	void SetPolarity(ESparkPolarity NewPolarity);

	/** For the autopilot: is it safe to walk under the pistons over these columns right now? */
	bool PistonsSafe(int32 X0, int32 X1, float Z) const;

private:
	UStaticMeshComponent* AddMesh(UStaticMesh* Mesh, const FTransform& Transform, UMaterialInterface* Material, bool bCollide, bool bShadow = true);
	UPointLightComponent* AddLight(const FVector& Location, const FLinearColor& Color, float Candelas, float Radius, bool bShadow = false);
	void BuildHull();
	void BuildThings();
	void BuildBackdrop();
	UInstancedStaticMeshComponent* Kit(const TCHAR* Name);
	bool HasKit(const TCHAR* Name) const;
	USceneComponent* AddKit(const TCHAR* Name, const FTransform& Transform, bool bShadow = true);
	void AddLamp(const TCHAR* KitName, const FTransform& Transform, const FVector& LightLocal, float Candelas);
	void AddGearTrain(const FVector& Location, float Scale, float Speed);
	void UpdateThing(FSparkThing& T, ASparkCharacter* Player, const FBox& PlayerBox, float DeltaTime);

	TArray<FString> Rows;   // Rows[0] is the bottom row
	int32 Width = 0;
	int32 Height = 0;
	FVector Start = FVector(200, 0, 600);
	ESparkPolarity Polarity = ESparkPolarity::Cyan;
	int32 MoteCount = 0;

	TArray<FSparkThing> Things;

	struct FSpinner { USceneComponent* Component; FRotator Rate; };
	TArray<FSpinner> Spinners;

	struct FLamp { UPointLightComponent* Light; UMaterialInstanceDynamic* Mid; FVector Location; float Target; float Level; float Flicker; float Candelas; };
	TArray<FLamp> Lamps;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> Mids;

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UInstancedStaticMeshComponent>> KitInstances;

	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> Plates;

	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> Spikes;

	FRandomStream Random;
	float Time = 0.0f;

	// Updrafts
	struct FWind { FBox Box; };
	TArray<FWind> Winds;

	// The grinder
	float ChaseTriggerX = -1.0f;
	bool bChaseActive = false;
	bool bPlayerWasDead = false;
	float GrinderX = 0.0f;
	float GrinderZ = 0.0f;
	float GrinderRadius = 900.0f;
	/** How far behind the robot the teeth may fall; shrinks as the grinder closes in. */
	float GrinderLag = 1700.0f;
	USceneComponent* Grinder = nullptr;
	USceneComponent* GrinderFlank = nullptr;
	UPointLightComponent* GrinderLight = nullptr;
	void UpdateGrinder(ASparkCharacter* Player, float DeltaTime);

public:
	bool IsChaseActive() const { return bChaseActive; }
	float GetGrinderX() const { return GrinderX; }

private:
};
