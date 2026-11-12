#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "InputActionValue.h"
#include "SparkProfile.h"
#include "SparkTypes.h"
#include "SparkCharacter.generated.h"

class UCameraComponent;
class UInputAction;
class UInputMappingContext;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class UStaticMeshComponent;

/** The robot: a small hovering light. Run, jump, wall-jump, dash as a beam, switch color. */
UCLASS()
class SPARK_API ASparkCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	ASparkCharacter();

	virtual void Tick(float DeltaTime) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void Landed(const FHitResult& Hit) override;

	// Called by the level
	void Die(const TCHAR* Why = TEXT("?"));
	bool RefillDash();
	void CollectMote();
	void SetCheckpoint(const FVector& Location);
	void Finish();
	void Shake(float Amount) { Trauma = FMath::Max(Trauma, Amount); }
	void Updraft(float DeltaTime);
	/** Dashed through or stomped an enemy: the dash comes back, the chain grows. */
	void OnEnemyKilled(const FVector& Where, bool bStomp);
	/** Thrown upward (spring pads). */
	void Launch(float Speed);
	/** Swallowed a bolt of its own color. */
	void AbsorbBolt();
	bool IsDashing() const { return bDashing; }
	/** Dashing, or just out of a dash: still a beam as far as enemies are concerned. */
	bool IsStriking() const { return bDashing || StrikeTime > 0.0f || bSliding || (bGrappling && bGrappleEnemy); }
	bool IsGliding() const { return bGliding; }
	int32 GetChain() const { return Chain; }
	int32 GetKills() const { return Kills; }

	// --- Combat (SparkCombatMoves.cpp) ---
	/** Takes a hit: lose health, get thrown back, a second of mercy. The last one kills. */
	void Hurt(int32 Damage, const FVector& From);
	void Heal(int32 Amount);
	void AddEnergy(float Amount);
	void AddScore(int32 Points) { Score += Points * FMath::Max(1, FMath::Min(Combo, 10)); }
	void GiveWeapon(int32 NewWeapon);
	/** Reads the build from the profile again (after an augment was found or the workbench changed it). */
	void RefreshStats();
	const FSparkStats& GetStats() const { return Stats; }
	void AddLumen(int32 Amount);
	int32 GetLumenRun() const { return LumenRun; }
	/** Bounced off an enemy's head. */
	void StompBounce(bool bKilled);
	int32 GetHealth() const { return Health; }
	int32 GetMaxHealth() const { return MaxHealth; }
	float GetSinceHurt() const { return SinceHurt; }
	float GetEnergy() const { return Energy; }
	int32 GetWeapon() const { return Weapon; }
	int32 GetWeaponsOwned() const { return WeaponsOwned; }
	float GetLanceCharge() const { return LanceCharge; }
	float GetGrappleCooldown() const { return FMath::Clamp(GrappleCooldown / 0.45f, 0.0f, 1.0f); }
	bool IsOverdrive() const { return OverdriveTime > 0.0f; }
	float GetOverdriveLeft() const { return FMath::Clamp(OverdriveTime / 3.2f, 0.0f, 1.0f); }
	FVector GetAimPoint() const { return AimPoint; }
	FVector GetAimDir() const { return AimDir; }
	bool IsGamepadAim() const { return bGamepadAim; }
	int32 GetCombo() const { return Combo; }
	int32 GetBestCombo() const { return BestCombo; }
	float GetComboLeft() const { return FMath::Clamp(ComboTimer / 3.0f, 0.0f, 1.0f); }
	int32 GetScore() const { return Score; }
	FVector GetCheckpoint() const { return Checkpoint; }

	bool IsDead() const { return bDead; }
	bool IsFinished() const { return bFinished; }
	ESparkPolarity GetPolarity() const { return Polarity; }
	int32 GetMotes() const { return Motes; }
	int32 GetDeaths() const { return Deaths; }
	bool HasDash() const { return bDashAvailable; }
	float GetRunTime() const { return RunTime; }

protected:
	virtual void BeginPlay() override;

private:
	void BuildVisual();
	UStaticMeshComponent* AddPart(const TCHAR* KitName, const TCHAR* Fallback, const FVector& Location, const FVector& Scale, UMaterialInterface* Material);
	bool bKitRobot = false;

	UPROPERTY(Transient)
	TObjectPtr<class UMaterialParameterCollection> SparkMPC;
	float CameraDistance = 2450.0f;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> FinL;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> FinR;
	void ApplyPolarity(bool bBurst);
	void DoJump();
	void StartDash();
	void SwitchPolarity();
	void UpdateDash(float DeltaTime);
	void UpdateWalls(float DeltaTime);
	void UpdateVisual(float DeltaTime);
	void UpdateCamera(float DeltaTime);
	void TickAutopilot(float DeltaTime);
	void FinishAutopilot();
	void Respawn();

	void OnMove(const FInputActionValue& Value);
	void OnMoveDone(const FInputActionValue& Value);
	void OnJump(const FInputActionValue& Value);
	void OnJumpDone(const FInputActionValue& Value);
	void OnDash(const FInputActionValue& Value);
	void OnSwitch(const FInputActionValue& Value);
	void OnQuit(const FInputActionValue& Value);
	void OnRestart(const FInputActionValue& Value);

	// --- Combat (SparkCombatMoves.cpp) ---
	void BuildCombatParts();
	void UpdateAim(float DeltaTime);
	void UpdateWeapons(float DeltaTime);
	void UpdateBlade(float DeltaTime);
	void UpdateGrapple(float DeltaTime);
	void UpdateSkills(float DeltaTime);
	void UpdateCombatVisual(float DeltaTime);
	void FireWeapon();
	void StartBlade();
	void StartGrapple();
	void EndGrapple(bool bSling);
	void StartSlide();
	void DoubleJump();
	void CastNova();
	void CastOverdrive();
	void EndOverdrive();
	void CastSwarm();
	void SelectWeapon(int32 NewWeapon);
	bool TickBot(class ASparkLevel* Level, float DeltaTime);
	void OnFire(const FInputActionValue& Value);
	void OnFireDone(const FInputActionValue& Value);
	void OnBlade(const FInputActionValue& Value);
	void OnGrapple(const FInputActionValue& Value);
	void OnNova(const FInputActionValue& Value);
	void OnOverdrive(const FInputActionValue& Value);
	void OnSwarm(const FInputActionValue& Value);
	void OnSlide(const FInputActionValue& Value);
	void OnAimStick(const FInputActionValue& Value);
	void OnAimStickDone(const FInputActionValue& Value);
	void OnWeapon1(const FInputActionValue& Value);
	void OnWeapon2(const FInputActionValue& Value);
	void OnWeapon3(const FInputActionValue& Value);
	void OnWeaponNext(const FInputActionValue& Value);

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> GunOrb;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> BladeArc;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> BeamMesh;       // the grapple tether and the lance beam

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> BladeMid;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> BeamMid;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Ghosts;  // afterimages

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> GhostMids;

	UPROPERTY(Transient)
	TObjectPtr<UPointLightComponent> MuzzleLight;

	// Health and score
	int32 Health = 5;
	int32 MaxHealth = 5;
	float HurtTime = 0.0f;        // seconds of mercy left after a hit
	float SinceHurt = 100.0f;
	float Energy = 0.0f;          // skill charges, 0..3
	int32 Combo = 0;
	int32 BestCombo = 0;
	float ComboTimer = 0.0f;
	int32 Score = 0;
	int32 HitsTaken = 0;
	FSparkStats Stats;
	int32 StatsRevision = -1;
	/** The hub: the robot hangs over its workbench stand, turns to the pointer, and shows what it is made of. */
	bool bHub = false;
	void TickHub(float DeltaTime);
	/** Bolts the installed augments onto the body (and takes off the ones that were removed). */
	void RebuildAugments();
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> AugmentParts;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> RotorBlades;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> CutterPart;
	int32 OrbWeapon = -1;
	bool bAugFins = false;
	float CheckpointDir = 1.0f;       // the way the autopilot was heading when it took the checkpoint
	float RobotLight = 1.0f;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> ShadeDisc;
	int32 LumenRun = 0;
	float MirrorCooldown = 0.0f;
	FVector DashFrom = FVector::ZeroVector;

	// Aim
	FVector AimDir = FVector::ForwardVector;
	FVector AimPoint = FVector::ZeroVector;
	FVector2D AimStick = FVector2D::ZeroVector;
	FVector2D LastMouse = FVector2D(-1.0f, -1.0f);
	bool bGamepadAim = false;
	bool bMouseAim = false;
	bool bCursorReady = false;

	// Weapons
	int32 Weapon = 0;             // 0 pulse, 1 scatter, 2 lance
	int32 WeaponsOwned = 1;
	bool bFireHeld = false;
	float FireCooldown = 0.0f;
	float LanceCharge = 0.0f;
	float BeamShow = 0.0f;        // seconds the beam mesh stays visible
	FVector BeamFrom = FVector::ZeroVector;
	FVector BeamTo = FVector::ZeroVector;
	float BeamWidth = 0.05f;
	float Recoil = 0.0f;
	float MuzzleFlash = 0.0f;

	// Blade
	float BladeTime = 0.0f;       // > 0 while a swing is in the air
	float BladeLength = 0.2f;
	int32 BladeStep = 0;
	float BladeCombo = 0.0f;      // window to chain the next swing
	FVector BladeDir = FVector::ForwardVector;
	bool bBladeCut = false;
	bool bBladeQueued = false;

	// Grapple
	bool bGrappling = false;
	bool bGrappleEnemy = false;
	FVector GrapplePoint = FVector::ZeroVector;
	float GrappleTime = 0.0f;
	float GrappleCooldown = 0.0f;

	// More moves
	int32 AirJumps = 1;
	bool bSliding = false;
	float SlideTime = 0.0f;
	float SlideCooldown = 0.0f;
	float SlideDir = 1.0f;
	float FlipTime = 0.0f;        // the somersault of a double jump
	float OverdriveTime = 0.0f;   // real seconds left
	float GhostClock = 0.0f;
	TArray<float> GhostAge;
	float AimFace = 0.0f;         // seconds the robot keeps facing where it aims
	int32 NextGhost = 0;

	// Autopilot in a fight
	float BotMoveClock = 0.0f;
	float BotGoalX = 0.0f;
	float BotBladeClock = 0.0f;
	float BotJumpClock = 0.0f;
	bool bAllWeapons = false;
	bool bBotFighting = false;
	float BotSwitchClock = 0.0f;
	float BotAim = 0.0f;          // where the autopilot is pointing (radians)
	float BotSavedDir = 1.0f;     // which way the level was going before the fight

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UCameraComponent> Camera;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Visual;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UPointLightComponent> CoreLight;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UPointLightComponent> FillLight;

	/** Lights only the robot itself, so its own powerful core light doesn't bleach it. */
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UPointLightComponent> SelfLight;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Body;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Core;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Ring;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Eye;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> GlowMid;

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> InputContext;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UInputAction>> Actions;

	// State
	ESparkPolarity Polarity = ESparkPolarity::Cyan;
	FLinearColor GlowColor = FLinearColor::White;
	FVector2D MoveInput = FVector2D::ZeroVector;
	float Facing = 1.0f;
	float VisualYaw = 0.0f;
	bool bJumpHeld = false;
	float JumpBuffer = 0.0f;
	float CoyoteTime = 0.0f;
	float WallContact = 0.0f;     // seconds since touching a wall
	float WallSide = 0.0f;        // -1 wall on the left, +1 on the right
	float WallJumpLock = 0.0f;
	bool bDashAvailable = true;
	bool bDashing = false;
	float DashTime = 0.0f;
	float DashCooldown = 0.0f;
	FVector DashDir = FVector::ForwardVector;
	float Flash = 0.0f;           // extra light after dashes, switches, landings
	float Trauma = 0.0f;          // camera shake
	float Squash = 0.0f;
	bool bDead = false;
	float DeadTime = 0.0f;
	bool bFinished = false;
	FVector Checkpoint = FVector::ZeroVector;
	int32 Motes = 0;
	int32 Deaths = 0;
	float RunTime = 0.0f;
	float Clock = 0.0f;
	FVector CameraFocus = FVector::ZeroVector;
	float LookAhead = 0.0f;
	/** 0..1: the view widens while the grinder is on the robot's heels. */
	float ChaseView = 0.0f;
	float RoomView = 0.0f;        // 0..1: framing a locked arena
	FVector RoomCenter = FVector::ZeroVector;
	float BossView = 0.0f;        // 0..1: framing the robot and the boss together
	FVector BossFocus = FVector::ZeroVector;
	float IntroTime = 0.0f;
	float LookUp = 0.0f;          // the view leads up or down with vertical speed
	float Punch = 0.0f;           // a quick zoom kick on kills
	bool bGliding = false;
	float StrikeTime = 0.0f;
	int32 Chain = 0;              // kills since last touching the ground
	int32 Kills = 0;
	bool bIntro = true;
	float FinishClock = 0.0f;

	// Autopilot and capture
	bool bAutopilot = false;
	float AutopilotDuration = 0.0f;
	float AutopilotTime = 0.0f;
	bool bCaptureFrames = false;
	int32 CaptureFrame = 0;
	FIntPoint LastHintCell = FIntPoint(-1, -1);
	float AutoDir = 1.0f;
	float AutoPause = 0.0f;
	float LastProgressZ = 0.0f;
	float TraceClock = 0.0f;
	float StuckTime = 0.0f;
	float LastProgressX = 0.0f;
	float FinishedTime = 0.0f;
	TArray<float> FrameTimes;
};
