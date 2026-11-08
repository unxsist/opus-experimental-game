#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "InputActionValue.h"
#include "StormPawn.generated.h"

class UCameraComponent;
class UDebrisOrbitComponent;
class UInputAction;
class UInputMappingContext;
class USpringArmComponent;
class UStormVortexComponent;
class UStormFunnelComponent;
class UMaterialParameterCollection;
class UStormWindSynth;

/** You. A storm with no body: a point on the ground, a wind field and the debris it carries. */
UCLASS()
class CODEROOD_API AStormPawn : public APawn
{
	GENERATED_BODY()

public:
	AStormPawn();

	virtual void Tick(float DeltaTime) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

	// Growth
	float GetAbsorbedKg() const { return AbsorbedKg; }
	float GetLiftLimitKg() const;
	float GetCoreRadius() const { return DisplayCoreRadius; }
	float GetFunnelHeight() const;
	/** 0..1: how formed the condensation funnel is. */
	float GetCondensation() const;
	int32 GetTier() const { return Tier; }
	static FText GetTierName(int32 InTier);

	void Absorb(float MassKg);
	void Bump(const FVector& Direction, float ObstacleMassKg);

	FVector GetStormVelocity() const { return Velocity; }
	UDebrisOrbitComponent* GetDebrisOrbit() const { return DebrisOrbit; }

protected:
	virtual void BeginPlay() override;

private:
	float TargetCoreRadius() const;
	void UpdateMovement(float DeltaTime);
	void UpdateCamera(float DeltaTime);
	void UpdateTier();
	void ThrowDebris();
	FVector GetAimPoint() const;

	void OnMove(const FInputActionValue& Value);
	void OnMoveReleased(const FInputActionValue& Value);
	void OnLook(const FInputActionValue& Value);
	void OnThrow(const FInputActionValue& Value);
	void OnBoost(const FInputActionValue& Value);
	void OnBoostReleased(const FInputActionValue& Value);
	void OnToggleDebug(const FInputActionValue& Value);

	// Audio: maps size, tier and speed onto the wind synth.
	void UpdateWindSound();

	// Autopilot: scripted flight for automated captures and performance runs.
	void TickAutopilot(float DeltaTime);
	FVector FindAutopilotTarget() const;
	void FinishAutopilot();

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USpringArmComponent> CameraArm;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UCameraComponent> Camera;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStormVortexComponent> Vortex;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UDebrisOrbitComponent> DebrisOrbit;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStormFunnelComponent> Funnel;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialParameterCollection> StormMPC;

	void UpdateMaterialParameters();

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStormWindSynth> WindSynth;

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> InputContext;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> MoveAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> LookAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> ThrowAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> BoostAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> DebugAction;

	float AbsorbedKg = 0.0f;
	float DisplayCoreRadius = 150.0f;
	int32 Tier = 0;
	FVector Velocity = FVector::ZeroVector;
	FVector2D MoveInput = FVector2D::ZeroVector;
	bool bBoosting = false;
	float LastThrowTime = -100.0f;
	float LastBumpTime = -100.0f;
	float WanderPhase = 0.0f;
	bool bShowDebugText = false;   // F1: the developer readout line

	// Autopilot state
	bool bAutopilot = false;
	float AutopilotDuration = 0.0f;
	float AutopilotTime = 0.0f;
	float NextScreenshotTime = 0.0f;
	float NextAutoThrowTime = 8.0f;
	int32 ScreenshotIndex = 0;
	bool bCaptureFrames = false;   // -capture: save every frame (run with -benchmark -fps=30)
	int32 CaptureFrame = 0;
	TArray<float> FrameTimes;
	struct FFrameSample { float Time, FrameMs, GameMs, RenderMs, GpuMs; int32 Fodder, Props, Woken, Active, Debris; };
	TArray<FFrameSample> FrameSamples;
	FVector AutopilotTarget = FVector::ZeroVector;
	FVector GrazeTarget = FVector::ZeroVector;
	bool bHasGrazeTarget = false;
	float NextGrazePickTime = 0.0f;
	FRandomStream AutopilotRandom = FRandomStream(1953);
	bool PickGrazeTarget();
	bool bHasAutopilotTarget = false;
	float NextTargetSearchTime = 0.0f;
};
