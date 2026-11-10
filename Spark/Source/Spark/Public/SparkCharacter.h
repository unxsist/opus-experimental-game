#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "InputActionValue.h"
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
	void Die();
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
	bool IsStriking() const { return bDashing || StrikeTime > 0.0f; }
	bool IsGliding() const { return bGliding; }
	int32 GetChain() const { return Chain; }
	int32 GetKills() const { return Kills; }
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
