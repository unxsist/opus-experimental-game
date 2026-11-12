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
 * Combat (SparkCombat.cpp):
 *   z  swarmer pack     M  bomber     X  brute (shield changes color)     T  storm turret (spirals)
 *   &  explosive barrel +  breakable block   N  spawner hatch   {  arena gate   Q  the boss (The Warden)
 *   J  scatter gun      I  lance      h  health cell
 *   A line that starts with ';' is a directive, not map:   ;arena x0 x1 y0 y1 wave|wave|wave
 *   (each wave is a string of enemy letters: m v w t T z M X)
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
	// --- Combat: called by the robot ---
	void FireShot(const FVector& From, const FVector& Dir, float Speed, float Damage, ESparkPolarity Color, bool bFriendly, float Life = 3.0f, bool bHoming = false, float Size = 1.0f, int32 Pierce = 0);
	/** Afterburn: the air stays on fire for a moment along this line. */
	void Burn(const FVector& From, const FVector& To);
	/** The lance: everything on the line is hit at once. Returns where the beam ends. */
	FVector LanceBeam(const FVector& From, const FVector& Dir, float Damage, ESparkPolarity Color, ASparkCharacter* Player);
	/** The blade: cuts enemies and blocks in an arc, sends enemy bolts back. Returns the number of things cut. */
	int32 BladeCut(const FVector& Center, const FVector& Dir, float Radius, float CosHalfAngle, float Damage, ASparkCharacter* Player, int32& OutDeflected);
	/** A shockwave: the nova, a slam, an explosion. */
	void Blast(const FVector& Center, float Radius, float EnemyDamage, int32 PlayerDamage, bool bClearShots, ASparkCharacter* Player);
	bool GrappleTrace(const FVector& From, const FVector& Dir, float Range, FVector& OutPoint, bool& bOutEnemy) const;
	// --- Combat: asked by the autopilot, the HUD and the sound ---
	bool NearestTarget(const FVector& From, float Range, FVector& OutPos, bool& bOutShield, ESparkPolarity& OutShield, float& OutHealth) const;
	int32 CountEnemies(const FVector& From, float Range) const;
	int32 CountShots(const FVector& From, float Range) const;
	bool BarrelWorthShooting(const FVector& From, float Range, FVector& OutPos) const;
	/** A dark socket in sight, to light with a bolt. */
	bool UnlitSocket(const FVector& From, float Range, FVector& OutPos) const;
	bool GetActiveArena(FBox& OutBounds) const;
	bool IsArenaActive() const { return ActiveArena >= 0; }
	int32 GetWave() const { return ActiveArena >= 0 ? Arenas[ActiveArena].Wave : 0; }
	int32 GetWaves() const { return ActiveArena >= 0 ? Arenas[ActiveArena].Waves.Num() : 0; }
	int32 GetEnemiesLeft() const;
	bool IsBossActive() const { return Boss.bActive && !Boss.bDead; }
	bool IsBossDead() const { return Boss.bDead; }
	bool HasBoss() const { return Boss.bPresent; }
	FVector GetBossPos() const { return Boss.Pos; }
	float GetBossHealth() const { return Boss.MaxHealth > 0.0f ? FMath::Max(Boss.Health, 0.0f) / Boss.MaxHealth : 0.0f; }
	int32 GetBossPhase() const { return Boss.Phase; }
	/** 0..1: how hot the fight is right now (drives the music). */
	float GetCombatHeat() const { return CombatHeat; }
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
	void BuildHub();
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
	enum class EEnemy : uint8 { Mite, Sentry, Hunter, Turret, Storm, Swarmer, Bomber, Brute };
	struct FEnemy
	{
		EEnemy Kind = EEnemy::Mite;
		FVector Home = FVector::ZeroVector;
		FVector Pos = FVector::ZeroVector;
		FVector Vel = FVector::ZeroVector;   // knockback, and the flyers' own motion
		float Dir = 1.0f;
		float MinX = 0.0f, MaxX = 0.0f;
		bool bAlive = true;
		bool bDynamic = false;           // spawned by an arena or the boss: never respawns
		int32 Arena = -1;
		float Health = 1.0f;
		float MaxHealth = 1.0f;
		float Respawn = 0.0f;
		float Spawn = 0.0f;              // > 0: still materializing, harmless
		float Timer = 0.0f;
		float Timer2 = 0.0f;
		float Phase = 0.0f;
		float Aim = 0.0f;                // head angle (radians, 0 = +X)
		int32 Shots = 0;
		float Flash = 0.0f;              // hit flash
		float Fuse = -1.0f;              // bombers: counting down to the bang
		bool bShield = false;
		ESparkPolarity Shield = ESparkPolarity::Cyan;
		float Scale = 1.0f;
		USceneComponent* Body = nullptr;
		USceneComponent* Part = nullptr; // wheel, rotor, turret head or brute torso
		UMaterialInstanceDynamic* Eye = nullptr;
		UMaterialInstanceDynamic* Band = nullptr;   // the brute's shield band
		UPointLightComponent* Light = nullptr;
	};
	/** Every bolt in the air: the robot's and the enemies'. Drawn as instances of one glowing mesh. */
	struct FShot
	{
		bool bActive = false;
		bool bFriendly = false;
		bool bHoming = false;
		FVector Pos = FVector::ZeroVector;
		FVector Vel = FVector::ZeroVector;
		ESparkPolarity Color = ESparkPolarity::Cyan;
		float Life = 0.0f;
		float Damage = 1.0f;
		float Size = 1.0f;
		int32 Pierce = 0;                // enemies it may still pass through
		int32 LastHit = -1;              // the enemy it is passing through right now
	};
	struct FBarrel { FVector Pos; bool bAlive = true; float Fuse = -1.0f; USceneComponent* Mesh = nullptr; };
	struct FBreakable { int32 X = 0; int32 Y = 0; float Health = 2.0f; bool bAlive = true; UStaticMeshComponent* Box = nullptr; USceneComponent* Visual = nullptr; };
	struct FPickup { int32 Type = 0; FVector Pos; bool bTaken = false; bool bDynamic = false; float Phase = 0.0f; USceneComponent* Mesh = nullptr; UPointLightComponent* Light = nullptr; };
	struct FDebris { FVector Pos; FVector Vel; FVector Spin; FRotator Rot; float Life = 0.0f; float Size = 1.0f; };
	struct FFlash { UPointLightComponent* Light = nullptr; float Time = 0.0f; float Length = 0.3f; float Candelas = 0.0f; };
	struct FArena
	{
		FBox Bounds = FBox(ForceInit);
		TArray<FString> Waves;
		TArray<FVector> Hatches;
		UPointLightComponent* Alarm = nullptr;
		float Glow = 0.0f;
		int32 State = 0;                 // 0 waiting, 1 fighting, 2 cleared
		int32 Wave = 0;
		float Timer = 0.0f;
		float Clock = 0.0f;              // how long this wave has been going (a wave that drags gets logged)
		float NextLog = 30.0f;
	};
	struct FBoss
	{
		bool bPresent = false;
		bool bActive = false;
		bool bDead = false;
		FVector Home = FVector::ZeroVector;
		FVector Pos = FVector::ZeroVector;
		float Health = 1.0f;
		float MaxHealth = 1.0f;
		int32 Phase = 1;
		float Clock = 0.0f;
		float Ring = 0.0f;               // ring angle (radians)
		float Orbit = 0.0f;              // shield orbit angle
		float Flash = 0.0f;
		float Death = 0.0f;              // seconds into the death sequence
		float TimerA = 0.0f, TimerB = 0.0f, TimerC = 0.0f, TimerD = 0.0f;
		float Spiral = 0.0f;
		int32 Volleys = 0;
		int32 Said = 0;                  // how many of its lines it has spoken this attempt
		float SaidAt = -100.0f;
		USceneComponent* Core = nullptr;
		USceneComponent* RingMesh = nullptr;
		USceneComponent* Shields[3] = { nullptr, nullptr, nullptr };
		UMaterialInstanceDynamic* ShieldMids[3] = { nullptr, nullptr, nullptr };
		ESparkPolarity ShieldColors[3] = { ESparkPolarity::Cyan, ESparkPolarity::Amber, ESparkPolarity::Cyan };
		UMaterialInstanceDynamic* Eye = nullptr;
		UPointLightComponent* Light = nullptr;
	};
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
	TArray<FShot> Shots;
	TArray<FTransform> ShotXf;
	int32 NextShot = 0;
	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> ShotInstances;
	TArray<FBarrel> Barrels;
	TArray<FBreakable> Breakables;
	TMap<int32, int32> BreakableAt;      // cell (Y * Width + X) -> index
	TArray<FPickup> Pickups;
	/** An augment waiting to be found: the part itself, turning in a column of light. */
	struct FGift { FName Id; int32 Index = 0; FVector Pos; bool bTaken = false; float Phase = 0.0f; USceneComponent* Mesh = nullptr; UPointLightComponent* Light = nullptr; };
	TArray<FGift> Gifts;
	/** A place where the lamp has something to say. */
	struct FSay { FVector Pos; int32 Line = 0; bool bSaid = false; };
	TArray<FSay> Says;
	static constexpr int32 DebrisKinds = 3;
	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> DebrisInstances[3];
	TArray<FDebris> Debris[DebrisKinds];
	TArray<FTransform> DebrisXf[DebrisKinds];
	int32 NextDebris[DebrisKinds] = { 0, 0, 0 };
	TArray<FFlash> Flashes;
	int32 NextFlash = 0;
	TArray<FArena> Arenas;
	int32 ActiveArena = -1;
	FBoss Boss;
	TArray<FString> Directives;
	float CombatHeat = 0.0f;
	float ShotSoundClock = 0.0f;
	struct FBurn { FVector A; FVector B; float Life = 0.0f; float Tick = 0.0f; };
	TArray<FBurn> Burns;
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
	// --- Combat (SparkCombat.cpp) ---
	void BuildCombat();
	void UpdateCombat(ASparkCharacter* Player, const FBox& PlayerBox, float DeltaTime);
	void ResetCombat();
	int32 SpawnEnemy(EEnemy Kind, const FVector& At, bool bDynamic, int32 Arena = -1, float Delay = 0.0f);
	void BuildEnemyVisual(FEnemy& E);
	void ShowEnemy(FEnemy& E, bool bShow);
	bool DamageEnemy(FEnemy& E, float Damage, const FVector& Impulse, ESparkPolarity Color, bool bShot, ASparkCharacter* Player);
	void EnemyFire(const FVector& From, float Angle, float Speed, ESparkPolarity Color);
	void UpdateShots(ASparkCharacter* Player, const FBox& PlayerBox, float DeltaTime);
	void UpdateArenas(ASparkCharacter* Player, float DeltaTime);
	void UpdateBoss(ASparkCharacter* Player, const FBox& PlayerBox, float DeltaTime);
	void DamageBoss(float Damage, ASparkCharacter* Player);
	void Explode(const FVector& Center, float Size, ASparkCharacter* Player);
	void BreakBlock(FBreakable& B, const FVector& Push);
	void SpawnDebris(const FVector& At, int32 Count, float Speed, const FVector& Bias);
	void FlashLight(const FVector& At, const FLinearColor& Color, float Candelas, float Radius, float Length);
	void DropPickup(int32 Type, const FVector& At);
	bool ClearLine(const FVector& From, const FVector& To) const;
	bool IsFightColumn(float X) const;
	void LightSocket(FSocket& S);
	float FloorBelow(float X, float Z) const;
	void ResetPlay();
	FVector SawAt(const FSaw& S, float AtTime) const;
	bool LaserOn(const FLaser& L, float AtTime) const;
	bool IsSolidCell(int32 X, int32 Y) const;
	UMaterialInstanceDynamic* NewGlow(const FLinearColor& Color, float Intensity);
	USceneComponent* KitOr(const TCHAR* Name, const TCHAR* Fallback, const FTransform& Xf, bool bShadow = true);
};
