#pragma once

#include "CoreMinimal.h"

/**
 * What the robot is made of, and what the player has done.
 *
 * The robot starts as a bare bulb with a pulse emitter and a jump. Everything else is an AUGMENT:
 * a physical part salvaged in the levels and bolted on (it shows on the model). Limbs are permanent
 * once found. Plating, extra emitters and halos draw WATTS from the core's budget, so later on the
 * player cannot run everything at once and has to choose a build. Lumen (from motes, kills and
 * cleared arenas) buys nodes in the FILAMENT, a three-branch skill tree.
 *
 * All of it lives in one profile, saved as JSON in Saved/Profile.json.
 */

/** Moves and powers the robot does not have until an augment grants them. */
enum class ESparkAbility : uint8 { Dash, Slide, Blade, DoubleJump, Glide, Grapple, Scatter, Lance, Nova, Overdrive, Swarm, Count };

enum class ESparkAugmentKind : uint8
{
	Core,      // one installed at a time; sets the watt budget
	Plating,   // armor; one installed at a time, or none
	Limb,      // permanent once found, costs no watts (dash fins, cutter arm, rotor, vanes, tether)
	Emitter,   // guns beyond the pulse emitter
	Halo,      // skills
	Count
};

struct FSparkAugment
{
	FName Id;
	ESparkAugmentKind Kind;
	const TCHAR* Name;          // "THRUSTER FINS"
	const TCHAR* Line;          // one line: what it does, in the game's voice
	const TCHAR* Detail;        // a second, plainer line: numbers and controls
	int32 Watts;                // draw while installed (0 for limbs and the first core)
	int32 Level;                // 1-based level where it is found (0 = from the start)
	const TCHAR* Mesh;          // kit mesh that is bolted onto the robot ("aug_fins"), in robot space (origin = core center)
	uint32 Abilities;           // bit mask of ESparkAbility it grants
	int32 Health;               // extra health cells
	int32 Budget;               // cores: the watt budget they provide
};

struct FSparkNode
{
	FName Id;
	int32 Branch;               // 0 Beam (guns), 1 Edge (blade and movement), 2 Glow (color, skills, defense)
	int32 Tier;                 // 0..5; a node needs the node of the tier below it in its branch
	const TCHAR* Name;
	const TCHAR* Line;
	int32 Cost;                 // lumen
};

/** Everything gameplay needs to know about the robot as it is built right now. */
struct FSparkStats
{
	uint32 Abilities = 0;
	int32 MaxHealth = 3;
	int32 MaxEnergy = 2;                // skill charges
	int32 AirJumps = 0;                 // extra jumps in the air
	int32 WattBudget = 6;
	int32 WattsUsed = 0;
	float FireRate = 1.0f;              // multiplies how often the guns fire
	float BoltDamage = 1.0f;
	float BladeDamage = 1.0f;
	float BladeReach = 1.0f;
	float DashRecharge = 1.0f;          // multiplies the dash cooldown (smaller is faster)
	float LanceCharge = 1.0f;           // multiplies the charge time (smaller is faster)
	float EnergyGain = 1.0f;
	int32 ScatterPellets = 7;
	bool bPierce = false;               // pulse bolts go through one enemy
	bool bSplitOnKill = false;          // a kill throws two homing darts
	bool bGhostStep = false;            // a moment of mercy after every dash
	bool bAfterburn = false;            // the dash leaves a burning trail
	bool bReturnFire = false;           // swallowed bolts fire back
	bool bMirror = false;               // mirror plate: reflects a hit now and then
	bool bHeavy = false;                // bulwark plate: slower dash recharge

	bool Has(ESparkAbility Ability) const { return (Abilities & (1u << static_cast<uint32>(Ability))) != 0; }
};

struct FSparkLevelInfo
{
	const TCHAR* Name;          // "THE SUMP"
	const TCHAR* Tagline;       // one line under the name
	const TCHAR* Biome;         // "sump", "glasshouse", "datacore", "cleanroom": the look of the place
};

struct FSparkSettings
{
	float MasterVolume = 1.0f;          // 0..1
	float MusicVolume = 1.0f;
	float SfxVolume = 1.0f;
	float ScreenShake = 1.0f;           // 0..1
	int32 WindowMode = 1;               // 0 fullscreen, 1 borderless, 2 windowed
	bool bVSync = true;
	int32 Quality = 3;                  // 0 low .. 3 epic
	bool bAimLine = true;               // the faint line from the robot toward the pointer
	bool bShowHints = true;             // the controls list
	bool bHighContrast = false;         // stronger, shape-coded cyan and amber for color-blind play
};

/** The tables: every augment, every node, every level. */
namespace SparkData
{
	SPARK_API TConstArrayView<FSparkAugment> Augments();
	SPARK_API TConstArrayView<FSparkNode> Nodes();
	SPARK_API TConstArrayView<FSparkLevelInfo> Levels();
	SPARK_API const FSparkAugment* FindAugment(FName Id);
	SPARK_API const FSparkNode* FindNode(FName Id);
	SPARK_API const TCHAR* KindName(ESparkAugmentKind Kind);     // "LIMBS"
	SPARK_API const TCHAR* BranchName(int32 Branch);             // "BEAM"
	SPARK_API const TCHAR* BranchLine(int32 Branch);             // what the branch is about
}

/** The player's save. One per machine. Game thread only. */
class SPARK_API FSparkProfile
{
public:
	static FSparkProfile& Get();

	/** Reads Saved/Profile.json (or starts fresh). Called once at startup. */
	void Load();
	void Save() const;
	/** New game: wipes progress, keeps the settings. */
	void ResetProgress();
	bool HasProgress() const { return LevelsCleared > 0 || Owned.Num() > 2 || Lumen > 0; }

	// --- progress ---
	int32 LevelsCleared = 0;                 // level N+1 is unlocked when N are cleared
	int32 Lumen = 0;
	int32 LumenEarned = 0;                   // lifetime
	TArray<FName> Owned;                     // augments found
	TArray<FName> Installed;                 // augments switched on (limbs are always installed once owned)
	TArray<FName> Nodes;                     // filament nodes bought
	TArray<FName> Unseen;                    // augments found but not yet looked at in the workbench
	TArray<float> BestTime;                  // per level, 0 = never finished
	TArray<int32> BestScore;
	TArray<int32> IntrosSeen;                // level indices whose intro has played
	FSparkSettings Settings;

	// --- augments ---
	bool Owns(FName Id) const { return Owned.Contains(Id); }
	bool IsInstalled(FName Id) const { return Installed.Contains(Id); }
	/** Found one in a level: owned from now on, installed at once when the budget allows. Saves. */
	void Grant(FName Id);
	/** Can it be switched on? If not, OutWhy says why ("NEEDS 2 MORE WATTS"). */
	bool CanInstall(FName Id, FString* OutWhy = nullptr) const;
	/** Switches it on (replacing the installed core or plating if it is one). Saves. Returns false if it could not. */
	bool Install(FName Id);
	/** Switches it off. Limbs, the installed core and the pulse emitter cannot be removed. Saves. */
	bool Remove(FName Id);
	bool CanRemove(FName Id) const;
	int32 WattBudget() const;
	int32 WattsUsed() const;

	// --- filament ---
	bool HasNode(FName Id) const { return Nodes.Contains(Id); }
	/** Can it be bought now? If not, OutWhy says why ("NEEDS HOT FILAMENT", "120 LUMEN SHORT"). */
	bool CanBuy(FName Id, FString* OutWhy = nullptr) const;
	bool Buy(FName Id);
	/** Hands back every node's lumen. Saves. */
	void Respec();

	// --- levels ---
	bool IsUnlocked(int32 LevelIndex) const { return LevelIndex <= LevelsCleared; }
	void AddLumen(int32 Amount);
	/** A level was finished. Records bests, unlocks the next. Saves. Returns true if it was a new best time. */
	bool CompleteLevel(int32 LevelIndex, float Time, int32 Score);
	bool SawIntro(int32 LevelIndex) const { return IntrosSeen.Contains(LevelIndex); }
	void MarkIntroSeen(int32 LevelIndex);

	/** The robot as built right now. */
	FSparkStats Stats() const;

	/** Bumped whenever the build changes: the robot on screen rebuilds itself when it sees a new number. */
	int32 Revision = 0;

	/** For automated runs: a robot as it would be when it reaches this level (0-based), nothing saved. */
	void MakeSynthetic(int32 LevelIndex);
	bool bSynthetic = false;

private:
	void Touch();
};
