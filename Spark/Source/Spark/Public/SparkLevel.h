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
 *   m  mite (crawls its ledge)          v  sentry drone (hovers)      w  hunter drone (comes for you)
 *   t  turret (fires colored bolts: your own color is harmless)
 *   O  saw, riding its track:  =  horizontal track   :  vertical track
 *   l  red laser (blinks; deadly in any color)       %  spring pad    ~  brittle plate (crumbles)
 *   1 2 3  light sockets of group 1..3               ! @ $  the doors those groups open
 *   H  lift on a = track       V  lift on a : track  (3 wide; the letter is its left cell)
 *   K  power cell (the exit needs them all)          R  the surge wakes here and rises after you
 *   5 6 7 8 9  HUD hints 1..5
 * Autopilot hints (never shown):
 *   ( become cyan   ) become amber
 *   j jump   x switch color   k wall-kick zone   g glide zone   p pause   W wait for hazards   L wait for a lift
 *   < > walk left / right     dashes: d right  s left  i up  n down  u up-right  y up-left  c down-right  z down-left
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

	// --- Enemies, traps and puzzles (SparkLevelPlay.cpp) ---
	/** For the autopilot: will saws and lasers stay clear of this box for the next Horizon seconds? */
	bool HazardFree(const FBox& Corridor, float Horizon) const;
	/** For the autopilot: is a lift deck within reach at this spot (to step on)? */
	bool LiftAt(const FVector& Spot) const;
	bool LiftUnder(const FVector& Spot, float& OutLeft, float& OutRight) const;
	/** For the autopilot: a living enemy to dash at, within Range along Dir. */
	bool EnemyAhead(const FVector& From, float Dir, float Range, FVector& OutAt) const;
	/** For the autopilot: the nearest incoming bolt within Range. */
	bool BoltNear(const FVector& From, float Range, ESparkPolarity& OutColor) const;
	/** For the autopilot: a saw on the floor ahead, to jump over. */
	bool SawAhead(const FVector& From, float Dir, float Range) const;
	int32 GetCellCount() const { return Cells.Num(); }
	int32 GetCellsTaken() const { return CellsTaken; }
	bool IsSurgeActive() const { return bSurgeActive; }
	float GetSurgeZ() const { return SurgeZ; }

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
	// --- Enemies, traps and puzzles (SparkLevelPlay.cpp) ---
	enum class EEnemy : uint8 { Mite, Sentry, Hunter, Turret };
	struct FEnemy
	{
		EEnemy Kind = EEnemy::Mite;
		FVector Home = FVector::ZeroVector;
		FVector Pos = FVector::ZeroVector;
		float Dir = 1.0f;
		float MinX = 0.0f, MaxX = 0.0f;
		bool bAlive = true;
		float Respawn = 0.0f;
		float Timer = 0.0f;
		float Phase = 0.0f;
		float Aim = 0.0f;                // turret head angle (radians, 0 = +X)
		int32 Shots = 0;
		USceneComponent* Body = nullptr;
		USceneComponent* Part = nullptr; // wheel, rotor or turret head
		UMaterialInstanceDynamic* Eye = nullptr;
		UPointLightComponent* Light = nullptr;
	};
	struct FBolt { bool bActive = false; FVector Pos; FVector Vel; ESparkPolarity Color; float Life = 0.0f; UStaticMeshComponent* Mesh = nullptr; UMaterialInstanceDynamic* Mid = nullptr; };
	struct FSaw { FVector A; FVector B; float Period = 2.0f; float Phase = 0.0f; FVector Pos; USceneComponent* Mesh = nullptr; UPointLightComponent* Light = nullptr; };
	struct FLaser { FBox Bounds; float Phase = 0.0f; UStaticMeshComponent* Mesh = nullptr; UMaterialInstanceDynamic* Mid = nullptr; UPointLightComponent* Light = nullptr; };
	struct FPad { FVector Base; float Kick = 0.0f; USceneComponent* Top = nullptr; UPointLightComponent* Light = nullptr; };
	struct FCrumble { FVector Base; int32 W = 1; int32 State = 0; float Timer = 0.0f; float Fall = 0.0f; UStaticMeshComponent* Box = nullptr; TArray<USceneComponent*> Visuals; };
	struct FSocket { int32 Group = 0; FVector Pos; bool bLit = false; bool bLocked = false; float Timer = 0.0f; float Glow = 0.0f; UMaterialInstanceDynamic* Mid = nullptr; UPointLightComponent* Light = nullptr; };
	struct FDoor { int32 Group = 0; FVector Base; int32 H = 1; bool bOpen = false; float Open = 0.0f; UStaticMeshComponent* Box = nullptr; USceneComponent* Visual = nullptr; UPointLightComponent* Light = nullptr; };
	struct FLift { FVector A; FVector B; float Period = 4.0f; float Phase = 0.0f; FVector Pos; UStaticMeshComponent* Box = nullptr; USceneComponent* Visual = nullptr; };
	struct FPowerCell { FVector Pos; bool bTaken = false; float Phase = 0.0f; USceneComponent* Mesh = nullptr; UPointLightComponent* Light = nullptr; };
	struct FHintSpot { FVector Pos; int32 Id = 0; bool bShown = false; };

	TArray<FEnemy> Enemies;
	TArray<FBolt> Bolts;
	TArray<FSaw> Saws;
	TArray<FLaser> Lasers;
	TArray<FPad> Pads;
	TArray<FCrumble> Crumbles;
	TArray<FSocket> Sockets;
	TArray<FDoor> Doors;
	TArray<FLift> Lifts;
	TArray<FPowerCell> Cells;
	TArray<FHintSpot> HintSpots;
	int32 CellsTaken = 0;
	bool bPlayWasDead = false;

	// The surge: molten light rising from below (the vertical chase)
	float SurgeTriggerZ = -1.0f;
	bool bSurgeActive = false;
	float SurgeZ = 0.0f;
	float SurgeLag = 1600.0f;
	UStaticMeshComponent* SurgeMesh = nullptr;
	UPointLightComponent* SurgeLight = nullptr;

	void BuildPlay();
	void UpdatePlay(ASparkCharacter* Player, const FBox& PlayerBox, float DeltaTime);
	void UpdateEnemies(ASparkCharacter* Player, const FBox& PlayerBox, float DeltaTime);
	void UpdateSurge(ASparkCharacter* Player, float DeltaTime);
	void KillEnemy(FEnemy& E, ASparkCharacter* Player, bool bStomp);
	void FireBolt(const FVector& From, const FVector& Dir, ESparkPolarity Color);
	void ResetPlay();
	FVector SawAt(const FSaw& S, float AtTime) const;
	bool LaserOn(const FLaser& L, float AtTime) const;
	bool IsSolidCell(int32 X, int32 Y) const;
	UMaterialInstanceDynamic* NewGlow(const FLinearColor& Color, float Intensity);
	USceneComponent* KitOr(const TCHAR* Name, const TCHAR* Fallback, const FTransform& Xf, bool bShadow = true);
};
