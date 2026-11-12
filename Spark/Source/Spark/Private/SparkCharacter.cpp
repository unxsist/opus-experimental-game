#include "SparkCharacter.h"

#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "SparkEvents.h"
#include "SparkFlow.h"
#include "SparkFx.h"
#include "SparkLevel.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogSparkPlayer, Log, All);

namespace Tune
{
	// Feel. Units: cm, seconds.
	constexpr float RunSpeed = 760.0f;
	constexpr float JumpSpeed = 1100.0f;
	constexpr float Gravity = 2.6f;
	constexpr float JumpCut = 0.45f;        // velocity kept when the button is released early
	constexpr float CoyoteTime = 0.10f;
	constexpr float JumpBuffer = 0.13f;
	constexpr float WallSlideSpeed = 240.0f;
	constexpr float WallJumpX = 720.0f;
	constexpr float WallJumpZ = 1000.0f;
	constexpr float WallJumpLock = 0.16f;
	constexpr float DashSpeed = 2300.0f;
	constexpr float DashDuration = 0.15f;
	constexpr float DashExitSpeed = 760.0f;
	constexpr float DashCooldown = 0.12f;
	constexpr float GlideFall = 170.0f;     // sink rate while holding jump in the air
	constexpr float StompBounce = 1280.0f;
	constexpr float CameraDistance = 2150.0f;
	constexpr float CameraFov = 42.0f;
	const FVector RotorPivot(4.5f, 0.0f, 39.8f);   // where the lift rotor's blades spin, in the body's space (aug_rotor_blades.pivot_in_body in Art/Export/manifest.json)
	constexpr float CoreCandelas = 700.0f;
	constexpr float FillCandelas = 260.0f;
}

ASparkCharacter::ASparkCharacter()
{
	PrimaryActorTick.bCanEverTick = true;

	GetCapsuleComponent()->InitCapsuleSize(32.0f, 40.0f);

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->GravityScale = Tune::Gravity;
	Move->MaxWalkSpeed = Tune::RunSpeed;
	Move->MaxAcceleration = 5200.0f;
	Move->BrakingDecelerationWalking = 4800.0f;
	Move->GroundFriction = 9.0f;
	Move->AirControl = 0.9f;
	Move->BrakingDecelerationFalling = 600.0f;
	Move->FallingLateralFriction = 0.6f;
	Move->MaxFlySpeed = 4000.0f;
	Move->BrakingDecelerationFlying = 0.0f;
	Move->bOrientRotationToMovement = false;
	Move->SetPlaneConstraintEnabled(true);
	Move->SetPlaneConstraintNormal(FVector(0.0f, 1.0f, 0.0f));
	Move->bConstrainToPlane = true;
	Move->MaxStepHeight = 20.0f;
	bUseControllerRotationYaw = false;

	Visual = CreateDefaultSubobject<USceneComponent>(TEXT("Visual"));
	Visual->SetupAttachment(GetCapsuleComponent());

	CoreLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("CoreLight"));
	CoreLight->SetupAttachment(GetCapsuleComponent());
	CoreLight->SetRelativeLocation(FVector(0.0f, 185.0f, 30.0f));
	CoreLight->SetIntensityUnits(ELightUnits::Candelas);
	CoreLight->SetIntensity(Tune::CoreCandelas);
	CoreLight->SetAttenuationRadius(2400.0f);
	CoreLight->SetSourceRadius(14.0f);
	CoreLight->SetCastShadows(true);
	CoreLight->SetVolumetricScatteringIntensity(2.0f);

	// A soft light from the camera side, so the faces we look at never go flat black.
	FillLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("FillLight"));
	FillLight->SetupAttachment(GetCapsuleComponent());
	FillLight->SetRelativeLocation(FVector(0.0f, 520.0f, 160.0f));
	FillLight->SetIntensityUnits(ELightUnits::Candelas);
	FillLight->SetIntensity(Tune::FillCandelas);
	FillLight->SetAttenuationRadius(2600.0f);
	FillLight->SetSourceRadius(60.0f);
	FillLight->SetCastShadows(false);
	FillLight->SetVolumetricScatteringIntensity(0.0f);

	FillLight->SetLightingChannels(true, true, false);

	SelfLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("SelfLight"));
	SelfLight->SetupAttachment(GetCapsuleComponent());
	SelfLight->SetRelativeLocation(FVector(40.0f, 170.0f, 90.0f));
	SelfLight->SetIntensityUnits(ELightUnits::Candelas);
	SelfLight->SetIntensity(9.0f);
	SelfLight->SetAttenuationRadius(500.0f);
	SelfLight->SetSourceRadius(30.0f);
	SelfLight->SetCastShadows(false);
	SelfLight->SetVolumetricScatteringIntensity(0.0f);
	SelfLight->SetLightingChannels(false, true, false);

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(GetCapsuleComponent());
	Camera->SetUsingAbsoluteLocation(true);
	Camera->SetUsingAbsoluteRotation(true);
	Camera->SetFieldOfView(Tune::CameraFov);

	AutoPossessPlayer = EAutoReceiveInput::Disabled;
}

UStaticMeshComponent* ASparkCharacter::AddPart(const TCHAR* KitName, const TCHAR* Fallback, const FVector& Location, const FVector& Scale, UMaterialInterface* Material)
{
	UStaticMesh* PartMesh = KitName ? Spark::KitMesh(KitName) : nullptr;
	const bool bKit = PartMesh != nullptr;
	if (!PartMesh)
	{
		PartMesh = Spark::Shape(Fallback);
	}
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
	C->SetStaticMesh(PartMesh);
	if (bKit)
	{
		// The glowing parts follow the robot's color.
		if (GlowMid && C->GetMaterialSlotNames().Contains(FName("Emissive_Core")))
		{
			C->SetMaterialByName(FName("Emissive_Core"), GlowMid);
		}
	}
	else if (Material)
	{
		C->SetMaterial(0, Material);
	}
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetCastShadow(false);
	C->SetLightingChannels(false, true, false);
	C->SetupAttachment(Visual);
	C->RegisterComponent();
	C->SetRelativeLocation(Location);
	C->SetRelativeScale3D(Scale);
	return C;
}

void ASparkCharacter::BuildVisual()
{
	UMaterialInterface* Shell = Spark::Material(TEXT("MI_Robot_Shell"));
	if (UMaterialInterface* Glow = Spark::Material(TEXT("M_Glow")))
	{
		GlowMid = UMaterialInstanceDynamic::Create(Glow, this);
	}
	bKitRobot = Spark::KitMesh(TEXT("robot_body")) != nullptr;
	if (bKitRobot)
	{
		// The modeled robot: every part shares the core center as origin; pivots from the kit manifest (cm).
		const FVector One = FVector::OneVector;
		Body = AddPart(TEXT("robot_body"), TEXT("Sphere"), FVector::ZeroVector, One, nullptr);
		Core = AddPart(TEXT("robot_core"), TEXT("Sphere"), FVector::ZeroVector, One, nullptr);
		Ring = AddPart(TEXT("robot_ring"), TEXT("Cylinder"), FVector(-9.02f, 0.0f, -27.77f), One, nullptr);
		FinL = AddPart(TEXT("robot_fin_l"), TEXT("Cube"), FVector(-18.07f, 10.55f, 10.43f), One, nullptr);
		FinR = AddPart(TEXT("robot_fin_r"), TEXT("Cube"), FVector(-18.07f, -10.55f, 10.43f), One, nullptr);
		return;
	}
	Body = AddPart(nullptr, TEXT("Sphere"), FVector(0, 0, 0), FVector(0.62f, 0.52f, 0.6f), Shell);
	Core = AddPart(nullptr, TEXT("Sphere"), FVector(4.0f, 17.0f, -2.0f), FVector(0.3f), GlowMid);
	Eye = AddPart(nullptr, TEXT("Sphere"), FVector(23.0f, 12.0f, 12.0f), FVector(0.13f), GlowMid);
	Ring = AddPart(nullptr, TEXT("Cylinder"), FVector(0, 0, -4.0f), FVector(0.86f, 0.86f, 0.025f), GlowMid);
	AddPart(nullptr, TEXT("Cube"), FVector(-22.0f, 0.0f, 22.0f), FVector(0.22f, 0.06f, 0.16f), Shell)->SetRelativeRotation(FRotator(35.0f, 0.0f, 0.0f));
	AddPart(nullptr, TEXT("Cube"), FVector(-26.0f, 0.0f, -8.0f), FVector(0.2f, 0.06f, 0.12f), Shell)->SetRelativeRotation(FRotator(-20.0f, 0.0f, 0.0f));
}

void ASparkCharacter::BeginPlay()
{
	Super::BeginPlay();
	bHub = FSparkFlow::IsHub();
	BuildVisual();
	BuildCombatParts();
	RebuildAugments();
	if (bHub)
	{
		// On the stand: no gravity, no input, nothing to fight.
		GetCharacterMovement()->SetMovementMode(MOVE_None);
		GetCharacterMovement()->GravityScale = 0.0f;
		CoreLight->SetAttenuationRadius(900.0f);
		SetActorLocation(GetActorLocation() + FVector(0.0f, 0.0f, 52.0f));
		bIntro = false;
	}
	CoreLight->SetVolumetricScatteringIntensity(Spark::Palette().RobotHaze);
	RobotLight = Spark::Palette().RobotLight;
	if (Spark::Palette().RobotShade > 0.0f && !bHub)
	{
		// A soft patch of dark that travels behind the robot, just in front of the scenery.
		if (UMaterialInterface* Shade = Spark::Material(TEXT("M_Shade")))
		{
			ShadeDisc = NewObject<UStaticMeshComponent>(this);
			ShadeDisc->SetStaticMesh(Spark::Shape(TEXT("Plane")));
			ShadeDisc->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			ShadeDisc->SetCastShadow(false);
			ShadeDisc->SetupAttachment(GetCapsuleComponent());
			ShadeDisc->RegisterComponent();
			ShadeDisc->SetRelativeLocation(FVector(0.0f, -70.0f, 8.0f));
			ShadeDisc->SetRelativeRotation(FRotator(0.0f, 0.0f, 90.0f));
			ShadeDisc->SetRelativeScale3D(FVector(4.6f, 4.6f, 1.0f));
			UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Shade, this);
			Mid->SetScalarParameterValue(TEXT("Strength"), Spark::Palette().RobotShade);
			ShadeDisc->SetMaterial(0, Mid);
		}
	}
	SparkMPC = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/Generated/Materials/MPC_Spark.MPC_Spark"));
	ApplyPolarity(false);
	CameraDistance = Tune::CameraDistance;
	if (FParse::Value(FCommandLine::Get(), TEXT("camdist="), CameraDistance) || FParse::Param(FCommandLine::Get(), TEXT("nointro")))
	{
		bIntro = false;
	}
	Checkpoint = GetActorLocation();
	CameraFocus = GetActorLocation();
	LastProgressX = GetActorLocation().X;

	if (FParse::Value(FCommandLine::Get(), TEXT("autopilot="), AutopilotDuration) && AutopilotDuration > 0.0f)
	{
		bAutopilot = true;
		bCaptureFrames = FParse::Param(FCommandLine::Get(), TEXT("capture"));
		FrameTimes.Reserve(FMath::CeilToInt(AutopilotDuration * 120.0f));
	}
}

// ---------------------------------------------------------------------------------------------
// Light and color

void ASparkCharacter::ApplyPolarity(bool bBurst)
{
	GlowColor = Spark::Color(Polarity);
	CoreLight->SetLightColor(GlowColor);
	FillLight->SetLightColor(FMath::Lerp(GlowColor, FLinearColor::White, 0.35f));
	SelfLight->SetLightColor(FMath::Lerp(GlowColor, FLinearColor::White, 0.75f));
	if (GlowMid)
	{
		GlowMid->SetVectorParameterValue(TEXT("Color"), GlowColor);
	}
	if (ASparkLevel* Level = ASparkLevel::Get(this))
	{
		Level->SetPolarity(Polarity);
	}
	if (ASparkFx* Fx = ASparkFx::Get(this))
	{
		Fx->AmbientColor = FMath::Lerp(GlowColor, FLinearColor::White, 0.3f) * 6.0f;
		if (bBurst)
		{
			Fx->Burst(GetActorLocation(), 60, 300.0f, 1500.0f, 0.5f, 6.0f, GlowColor * 30.0f, 0.0f);
		}
	}
}

void ASparkCharacter::SwitchPolarity()
{
	if (bDead || bFinished)
	{
		return;
	}
	Polarity = Spark::Other(Polarity);
	Flash = 1.0f;
	Trauma = FMath::Max(Trauma, 0.25f);
	ApplyPolarity(true);
	FSparkEvents::Send(ESparkEvent::Switch, Polarity == ESparkPolarity::Amber ? 1.0f : 0.0f);
}

// ---------------------------------------------------------------------------------------------
// Moves

void ASparkCharacter::DoJump()
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	ASparkFx* Fx = ASparkFx::Get(this);
	const FVector Feet = GetActorLocation() - FVector(0, 0, 36.0f);
	if (CoyoteTime > 0.0f)
	{
		Move->Velocity.Z = Tune::JumpSpeed;
		Move->SetMovementMode(MOVE_Falling);
		Squash = -0.35f;
		FSparkEvents::Send(ESparkEvent::Jump);
		if (Fx)
		{
			Fx->Burst(Feet, 12, 80.0f, 380.0f, 0.35f, 4.0f, GlowColor * 18.0f, -200.0f, FVector(0, 0, -150.0f));
		}
	}
	else
	{
		// Wall jump: kick away from the wall.
		Move->Velocity = FVector(-WallSide * Tune::WallJumpX, 0.0f, Tune::WallJumpZ);
		Move->SetMovementMode(MOVE_Falling);
		WallJumpLock = Tune::WallJumpLock;
		Facing = -WallSide;
		Squash = -0.3f;
		FSparkEvents::Send(ESparkEvent::WallJump, WallSide);
		if (Fx)
		{
			Fx->Burst(GetActorLocation() + FVector(WallSide * 30.0f, 0, 0), 16, 100.0f, 520.0f, 0.4f, 4.0f, GlowColor * 22.0f, -300.0f, FVector(-WallSide * 250.0f, 0, 100.0f));
		}
	}
	CoyoteTime = 0.0f;
	JumpBuffer = 0.0f;
	WallContact = 1.0f;
	AirJumps = Stats.AirJumps;
	bSliding = false;
}

void ASparkCharacter::StartDash()
{
	if (!Stats.Has(ESparkAbility::Dash) || !bDashAvailable || bDashing || bGrappling || DashCooldown > 0.0f || bDead || bFinished)
	{
		return;
	}
	bSliding = false;
	DashFrom = GetActorLocation();
	FVector Dir(MoveInput.X, 0.0f, MoveInput.Y);
	if (Dir.SizeSquared() < 0.2f)
	{
		Dir = FVector(Facing, 0.0f, 0.0f);
	}
	// Snap to eight directions: dashes should be predictable.
	const float Angle = FMath::RoundToFloat(FMath::Atan2(Dir.Z, Dir.X) / (PI / 4.0f)) * (PI / 4.0f);
	DashDir = FVector(FMath::Cos(Angle), 0.0f, FMath::Sin(Angle));
	bDashing = true;
	bDashAvailable = false;
	DashTime = Tune::DashDuration;
	Flash = 1.0f;
	Trauma = FMath::Max(Trauma, 0.45f);
	if (FMath::Abs(DashDir.X) > 0.1f)
	{
		Facing = FMath::Sign(DashDir.X);
	}
	GetCharacterMovement()->SetMovementMode(MOVE_Flying);
	GetCharacterMovement()->Velocity = DashDir * Tune::DashSpeed;
	FSparkEvents::Send(ESparkEvent::DashStart, 0.0f, DashDir);
	if (ASparkFx* Fx = ASparkFx::Get(this))
	{
		Fx->Burst(GetActorLocation(), 45, 200.0f, 1100.0f, 0.45f, 6.0f, GlowColor * 30.0f, 0.0f, -DashDir * 500.0f);
	}
}

void ASparkCharacter::UpdateDash(float DeltaTime)
{
	DashCooldown = FMath::Max(0.0f, DashCooldown - DeltaTime);
	StrikeTime = FMath::Max(0.0f, StrikeTime - DeltaTime);
	if (!bDashing)
	{
		return;
	}
	UCharacterMovementComponent* Move = GetCharacterMovement();
	DashTime -= DeltaTime;
	Move->Velocity = DashDir * Tune::DashSpeed;
	// A dash straight down into the floor is a slam: a shockwave where it lands.
	if (DashDir.Z < -0.9f)
	{
		ASparkLevel* SlamLevel = ASparkLevel::Get(this);
		const FVector Feet = GetActorLocation() - FVector(0, 0, 62.0f);
		if (SlamLevel && SlamLevel->IsHull(FMath::FloorToInt(Feet.X / Spark::Cell), FMath::FloorToInt(Feet.Z / Spark::Cell)))
		{
			DashTime = 0.0f;
			SlamLevel->Blast(GetActorLocation(), 330.0f, 3.0f, 0, false, this);
			Trauma = FMath::Max(Trauma, 0.7f);
			Punch = 1.0f;
			if (ASparkFx* SlamFx = ASparkFx::Get(this))
			{
				for (float Side : { -1.0f, 1.0f })
				{
					SlamFx->Burst(Feet + FVector(0, 0, 30.0f), 40, 300.0f, 1500.0f, 0.4f, 6.0f, GlowColor * 30.0f, -300.0f, FVector(Side * 900.0f, 0, 150.0f));
				}
			}
			FSparkEvents::Send(ESparkEvent::Slam, 1.0f, Feet);
		}
	}
	if (ASparkFx* Fx = ASparkFx::Get(this))
	{
		// The beam: a dense line of light along the path.
		const FVector P = GetActorLocation();
		for (int32 i = 0; i < 14; ++i)
		{
			const FVector Back = P - DashDir * (i / 14.0f) * Tune::DashSpeed * DeltaTime;
			Fx->Emit(Back + FVector(FMath::FRandRange(-6.0f, 6.0f), FMath::FRandRange(-10.0f, 10.0f), FMath::FRandRange(-14.0f, 14.0f)),
				DashDir * FMath::FRandRange(20.0f, 160.0f), FMath::FRandRange(0.25f, 0.55f), FMath::FRandRange(5.0f, 11.0f),
				FMath::Lerp(GlowColor, FLinearColor::White, 0.4f) * 35.0f, 0.0f, 2.0f);
		}
	}
	if (DashTime <= 0.0f)
	{
		bDashing = false;
		StrikeTime = 0.14f;
		// The dash takes a moment to come back (a kill hands it back at once).
		DashCooldown = 0.3f * Stats.DashRecharge;
		if (Stats.bGhostStep)
		{
			HurtTime = FMath::Max(HurtTime, 0.35f);
		}
		if (Stats.bAfterburn)
		{
			if (ASparkLevel* BurnLevel = ASparkLevel::Get(this))
			{
				BurnLevel->Burn(DashFrom, GetActorLocation());
			}
		}
		FSparkEvents::Send(ESparkEvent::DashEnd);
		Move->SetMovementMode(MOVE_Falling);
		FVector Exit = DashDir * Tune::DashExitSpeed;
		if (Exit.Z > 0.0f)
		{
			Exit.Z *= 0.75f;
		}
		Move->Velocity = Exit;
	}
}

void ASparkCharacter::UpdateWalls(float DeltaTime)
{
	WallContact += DeltaTime;
	WallJumpLock = FMath::Max(0.0f, WallJumpLock - DeltaTime);
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (Move->IsMovingOnGround() || bDashing)
	{
		return;
	}
	const FVector P = GetActorLocation();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SparkWall), false, this);
	for (float Side : { -1.0f, 1.0f })
	{
		FHitResult Hit;
		const bool bHigh = GetWorld()->LineTraceSingleByChannel(Hit, P + FVector(0, 0, 20.0f), P + FVector(Side * 44.0f, 0, 20.0f), ECC_Visibility, Params);
		const bool bLow = GetWorld()->LineTraceSingleByChannel(Hit, P - FVector(0, 0, 20.0f), P + FVector(Side * 44.0f, 0, -20.0f), ECC_Visibility, Params);
		if (bHigh && bLow)
		{
			WallContact = 0.0f;
			WallSide = Side;
			// Slide when pressing into the wall while falling.
			if (MoveInput.X * Side > 0.3f && Move->Velocity.Z < -Tune::WallSlideSpeed)
			{
				Move->Velocity.Z = -Tune::WallSlideSpeed;
				FSparkEvents::Send(ESparkEvent::WallSlide, Side);
				if (ASparkFx* Fx = ASparkFx::Get(this))
				{
					Fx->Emit(P + FVector(Side * 30.0f, 0, FMath::FRandRange(-30.0f, 20.0f)), FVector(-Side * FMath::FRandRange(40.0f, 200.0f), 0, FMath::FRandRange(50.0f, 300.0f)),
						0.35f, 4.0f, FLinearColor(1.0f, 0.6f, 0.2f) * 22.0f, -900.0f);
				}
			}
		}
	}
}

void ASparkCharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	const float Impact = FMath::Clamp(-GetCharacterMovement()->Velocity.Z / 1800.0f, 0.0f, 1.0f);
	Squash = 0.2f + 0.3f * Impact;
	Chain = 0;
	Trauma = FMath::Max(Trauma, Impact * 0.3f);
	FSparkEvents::Send(ESparkEvent::Land, Impact);
	if (ASparkFx* Fx = ASparkFx::Get(this))
	{
		Fx->Burst(GetActorLocation() - FVector(0, 0, 36.0f), 6 + int32(Impact * 26.0f), 80.0f, 300.0f + 500.0f * Impact, 0.4f, 4.0f, GlowColor * 16.0f, -300.0f, FVector(0, 0, 120.0f));
	}
}

// ---------------------------------------------------------------------------------------------
// Called by the level

void ASparkCharacter::Die(const TCHAR* Why)
{
	if (bDead || bFinished)
	{
		return;
	}
	UE_LOG(LogSparkPlayer, Display, TEXT("LogSpark: death by %s at %.1f,%.1f health %d vz %.0f dir %.0f"), Why, GetActorLocation().X / Spark::Cell, GetActorLocation().Z / Spark::Cell,
		Health, GetCharacterMovement()->Velocity.Z, AutoDir);
	bDead = true;
	DeadTime = 0.55f;
	EndOverdrive();
	bGrappling = false;
	bSliding = false;
	LanceCharge = 0.0f;
	BladeTime = 0.0f;
	Combo = 0;
	Health = 0;
	FSparkEvents::Send(ESparkEvent::Die, 0.0f, GetActorLocation());
	++Deaths;
	bDashing = false;
	Trauma = 0.8f;
	Visual->SetVisibility(false, true);
	CoreLight->SetIntensity(Tune::CoreCandelas * 0.15f);
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
	if (ASparkFx* Fx = ASparkFx::Get(this))
	{
		Fx->Burst(GetActorLocation(), 120, 200.0f, 1600.0f, 0.8f, 7.0f, GlowColor * 30.0f, -900.0f);
	}
	UE_LOG(LogSparkPlayer, Display, TEXT("LogSpark: died at x=%.0f z=%.0f (deaths %d)"), GetActorLocation().X, GetActorLocation().Z, Deaths);
}

void ASparkCharacter::Respawn()
{
	bDead = false;
	SetActorLocation(Checkpoint, false, nullptr, ETeleportType::TeleportPhysics);
	GetCharacterMovement()->SetMovementMode(MOVE_Falling);
	GetCharacterMovement()->Velocity = FVector::ZeroVector;
	Visual->SetVisibility(true, true);
	bDashAvailable = true;
	Flash = 1.0f;
	Health = MaxHealth;
	HurtTime = 1.2f;
	AirJumps = Stats.AirJumps;
	FSparkEvents::Send(ESparkEvent::Respawn);
	LastHintCell = FIntPoint(-1, -1);
	AutoDir = CheckpointDir;
	LastProgressX = Checkpoint.X;
	LastProgressZ = Checkpoint.Z;
	StuckTime = 0.0f;
	Chain = 0;
	AutoPause = 0.0f;
	if (ASparkFx* Fx = ASparkFx::Get(this))
	{
		Fx->Burst(Checkpoint, 50, 100.0f, 700.0f, 0.5f, 5.0f, GlowColor * 30.0f, 0.0f);
	}
}

void ASparkCharacter::Updraft(float DeltaTime)
{
	if (bDead || bDashing)
	{
		return;
	}
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (Move->IsMovingOnGround())
	{
		Move->SetMovementMode(MOVE_Falling);
	}
	Move->Velocity.Z = FMath::FInterpTo(Move->Velocity.Z, 1000.0f, DeltaTime, 6.0f);
	bDashAvailable = true;
	AirJumps = Stats.AirJumps;
}

void ASparkCharacter::OnEnemyKilled(const FVector& Where, bool bStomp)
{
	++Chain;
	++Kills;
	++Combo;
	BestCombo = FMath::Max(BestCombo, Combo);
	ComboTimer = 3.0f;
	AirJumps = Stats.AirJumps;
	AddLumen(3);
	if (Stats.bSplitOnKill)
	{
		// Refraction: what dies becomes two darts with somewhere to be.
		if (ASparkLevel* SplitLevel = ASparkLevel::Get(this))
		{
			for (float Side : { -1.0f, 1.0f })
			{
				SplitLevel->FireShot(Where, FVector(Side * 0.6f, 0.0f, 0.8f), 800.0f, 1.5f, Polarity, true, 2.2f, true, 1.1f);
			}
		}
	}
	bDashAvailable = true;
	DashCooldown = 0.0f;
	Flash = 1.0f;
	Punch = 1.0f;
	Trauma = FMath::Max(Trauma, 0.4f);
	FSparkEvents::Send(ESparkEvent::EnemyKilled, static_cast<float>(FMath::Max(Chain, FMath::Min(Combo, 8))), Where);
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (bStomp)
	{
		Move->SetMovementMode(MOVE_Falling);
		Move->Velocity.Z = Tune::StompBounce;
		Squash = -0.45f;
		FSparkEvents::Send(ESparkEvent::Stomp, 0.0f, Where);
	}
	else if (bDashing)
	{
		// Punch through: the beam carries a little further.
		DashTime += 0.04f;
	}
}

void ASparkCharacter::Launch(float Speed)
{
	if (bDead)
	{
		return;
	}
	UCharacterMovementComponent* Move = GetCharacterMovement();
	bDashing = false;
	Move->SetMovementMode(MOVE_Falling);
	Move->Velocity.Z = Speed;
	bDashAvailable = true;
	AirJumps = Stats.AirJumps;
	bGrappling = false;
	CoyoteTime = 0.0f;
	Squash = -0.6f;
	Flash = 0.7f;
	Trauma = FMath::Max(Trauma, 0.3f);
	FSparkEvents::Send(ESparkEvent::PadBounce, 0.0f, GetActorLocation());
}

void ASparkCharacter::AbsorbBolt()
{
	bDashAvailable = true;
	Flash = FMath::Max(Flash, 0.6f);
	AddEnergy(0.06f);
	if (Stats.bReturnFire)
	{
		if (ASparkLevel* ReturnLevel = ASparkLevel::Get(this))
		{
			ReturnLevel->FireShot(GetActorLocation(), AimDir, 1200.0f, 2.0f, Polarity, true, 2.5f, true, 1.2f);
		}
	}
	FSparkEvents::Send(ESparkEvent::BoltAbsorbed, 0.0f, GetActorLocation());
	if (ASparkFx* Fx = ASparkFx::Get(this))
	{
		Fx->Burst(GetActorLocation(), 9, 80.0f, 600.0f, 0.4f, 5.0f, GlowColor * 34.0f, 0.0f);
	}
}

bool ASparkCharacter::RefillDash()
{
	if (bDashAvailable || bDashing)
	{
		return false;
	}
	bDashAvailable = true;
	AirJumps = Stats.AirJumps;
	Flash = 0.6f;
	FSparkEvents::Send(ESparkEvent::CrystalUsed, 0.0f, GetActorLocation());
	return true;
}

void ASparkCharacter::CollectMote()
{
	++Motes;
	AddEnergy(0.04f);
	AddLumen(10);
	FSparkEvents::Send(ESparkEvent::MoteCollected, static_cast<float>(Motes), GetActorLocation());
	Flash = FMath::Max(Flash, 0.35f);
}

void ASparkCharacter::SetCheckpoint(const FVector& Location)
{
	Checkpoint = Location;
	CheckpointDir = bBotFighting ? BotSavedDir : AutoDir;
	Flash = 1.0f;
	FSparkEvents::Send(ESparkEvent::CheckpointLit, 0.0f, Location);
}

void ASparkCharacter::Finish()
{
	if (bFinished)
	{
		return;
	}
	bFinished = true;
	Flash = 1.0f;
	AddLumen(100);
	FSparkProfile::Get().CompleteLevel(Spark::LevelIndex, RunTime, Score);
	FSparkEvents::Send(ESparkEvent::Finish);
	UE_LOG(LogSparkPlayer, Display, TEXT("LogSpark: finished in %.1f s, %d deaths, %d motes"), RunTime, Deaths, Motes);
}

// ---------------------------------------------------------------------------------------------
// Tick

void ASparkCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	Clock += DeltaTime;
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (bHub)
	{
		TickHub(DeltaTime);
		return;
	}

	if (bAutopilot)
	{
		TickAutopilot(DeltaTime);
	}

	if (bDead)
	{
		DeadTime -= DeltaTime;
		if (DeadTime <= 0.0f)
		{
			Respawn();
		}
		UpdateSkills(DeltaTime);
		UpdateWeapons(DeltaTime);
		UpdateCombatVisual(DeltaTime);
		UpdateCamera(DeltaTime);
		return;
	}
	UpdateAim(DeltaTime);
	if (!bFinished)
	{
		RunTime += DeltaTime;
	}
	else
	{
		FinishClock += DeltaTime;
	}

	const bool bGrounded = Move->IsMovingOnGround();
	if (bGrounded)
	{
		CoyoteTime = Tune::CoyoteTime;
		AirJumps = Stats.AirJumps;
		if (!bDashing && DashCooldown <= 0.0f)
		{
			bDashAvailable = true;
		}
	}
	else
	{
		CoyoteTime -= DeltaTime;
	}

	UpdateWalls(DeltaTime);

	JumpBuffer -= DeltaTime;
	if (JumpBuffer > 0.0f && !bDashing && !bGrappling && !bFinished && (CoyoteTime > 0.0f || WallContact < 0.12f))
	{
		DoJump();
	}
	else if (JumpBuffer > 0.0f && !bDashing && !bGrappling && !bFinished && AirJumps > 0 && !bGrounded)
	{
		// A second jump in the air, with a somersault.
		DoubleJump();
	}

	UpdateDash(DeltaTime);
	UpdateGrapple(DeltaTime);
	UpdateSkills(DeltaTime);
	UpdateWeapons(DeltaTime);
	UpdateBlade(DeltaTime);

	// Glide: hold jump in the air and the fins spread; the fall slows to a drift.
	bGliding = Stats.Has(ESparkAbility::Glide) && !bGrounded && !bDashing && !bGrappling && !bFinished && bJumpHeld && Move->Velocity.Z < -Tune::GlideFall * 0.6f;
	if (bGliding)
	{
		// A hard floor on the sink rate (not an ease: that would depend on the frame rate).
		Move->Velocity.Z = FMath::Max(Move->Velocity.Z, -Tune::GlideFall) + Move->GetGravityZ() * -DeltaTime * 0.85f;
		FSparkEvents::Send(ESparkEvent::Glide);
		if (ASparkFx* Fx = ASparkFx::Get(this))
		{
			for (float Side : { -1.0f, 1.0f })
			{
				Fx->Emit(GetActorLocation() + FVector(-Facing * 26.0f, Side * 34.0f, 22.0f), FVector(-Move->Velocity.X * 0.3f, 0, FMath::FRandRange(40.0f, 140.0f)), 0.45f, 3.5f, GlowColor * 16.0f, 0.0f, 1.5f, true);
			}
		}
	}

	if (!bDashing && !bGrappling)
	{
		const float X = bFinished ? 0.0f : (WallJumpLock > 0.0f ? -WallSide : (bSliding ? SlideDir : MoveInput.X));
		AddMovementInput(FVector(1.0f, 0.0f, 0.0f), X);
		if (FMath::Abs(X) > 0.2f)
		{
			Facing = FMath::Sign(X);
		}
		// Pushing down while running: slide.
		if (MoveInput.Y < -0.7f && FMath::Abs(MoveInput.X) > 0.3f && bGrounded)
		{
			StartSlide();
		}
	}
	// While shooting or cutting, the robot looks where it aims, whichever way it runs.
	if (AimFace > 0.0f && FMath::Abs(AimDir.X) > 0.15f && !bDashing && !bGrappling)
	{
		Facing = FMath::Sign(AimDir.X);
	}

	if (GetActorLocation().Z < -400.0f)
	{
		Die(TEXT("pit"));
	}

	if (ASparkFx* Fx = ASparkFx::Get(this))
	{
		Fx->AmbientCenter = GetActorLocation();
		// A faint trail of light whenever it moves.
		const float Speed = Move->Velocity.Size();
		if (Speed > 200.0f && FMath::FRand() < 0.6f)
		{
			Fx->Emit(GetActorLocation() + FVector(-Facing * 20.0f, FMath::FRandRange(-10.0f, 10.0f), FMath::FRandRange(-20.0f, 10.0f)),
				FVector(-Facing * 40.0f, 0, FMath::FRandRange(-20.0f, 60.0f)), FMath::FRandRange(0.3f, 0.7f), FMath::FRandRange(2.5f, 5.0f), GlowColor * 14.0f, 60.0f, 1.0f, true);
		}
	}

	UpdateVisual(DeltaTime);
	UpdateCombatVisual(DeltaTime);
	UpdateCamera(DeltaTime);
}

void ASparkCharacter::TickHub(float DeltaTime)
{
	if (StatsRevision != FSparkProfile::Get().Revision)
	{
		RefreshStats();
		Flash = 1.0f;
	}
	if (bAutopilot)
	{
		// A recorded visit to the hub: nothing to play, just the clock and the frames.
		AutopilotTime += DeltaTime;
		FrameTimes.Add(FApp::GetDeltaTime() * 1000.0f);
		if (bCaptureFrames)
		{
			FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Autopilot") / TEXT("frames") / FString::Printf(TEXT("f_%05d.png"), CaptureFrame++), true, false);
		}
		if (AutopilotTime >= AutopilotDuration)
		{
			FinishAutopilot();
		}
		// With nobody at the mouse, the robot looks around on its own.
		AimDir = FVector(FMath::Cos(Clock * 0.5f), 0.0f, FMath::Sin(Clock * 0.83f) * 0.6f).GetSafeNormal();
	}
	UpdateAim(DeltaTime);
	Facing = 1.0f;
	UpdateVisual(DeltaTime);
	UpdateCombatVisual(DeltaTime);
	// A close, still shot with the robot left of center (the screens live on the right), breathing a little.
	const FVector P = GetActorLocation();
	const float Breath = FMath::Sin(Clock * 0.35f);
	Camera->SetWorldLocation(FVector(P.X + 112.0f + Breath * 7.0f, 650.0f, P.Z + 42.0f + Breath * 3.0f));
	Camera->SetWorldRotation(FRotator(-3.0f, -90.0f, 0.0f));
}

void ASparkCharacter::RebuildAugments()
{
	for (UStaticMeshComponent* Part : AugmentParts)
	{
		if (Part)
		{
			Part->DestroyComponent();
		}
	}
	AugmentParts.Reset();
	RotorBlades = nullptr;
	CutterPart = nullptr;
	if (!bKitRobot)
	{
		return;
	}
	const FSparkProfile& Profile = FSparkProfile::Get();
	bool bFins = false;
	for (const FSparkAugment& A : SparkData::Augments())
	{
		// Emitters ride beside the robot as the gun; everything else is bolted to the body, in the body's own space.
		if (!A.Mesh || A.Kind == ESparkAugmentKind::Emitter || !Profile.IsInstalled(A.Id) || !Spark::KitMesh(A.Mesh))
		{
			continue;
		}
		UStaticMeshComponent* Part = AddPart(A.Mesh, TEXT("Cube"), FVector::ZeroVector, FVector::OneVector, nullptr);
		AugmentParts.Add(Part);
		if (A.Id == FName("limb_cutter"))
		{
			CutterPart = Part;
		}
		bFins |= A.Id == FName("limb_fins");
		if (A.Id == FName("limb_rotor") && Spark::KitMesh(TEXT("aug_rotor_blades")))
		{
			RotorBlades = AddPart(TEXT("aug_rotor_blades"), TEXT("Cube"), Tune::RotorPivot, FVector::OneVector, nullptr);
			AugmentParts.Add(RotorBlades);
		}
	}
	for (UStaticMeshComponent* Part : AugmentParts)
	{
		// Whatever glows on a part glows in the robot's color.
		if (GlowMid && Part->GetMaterialSlotNames().Contains(FName("Emissive_Core")))
		{
			Part->SetMaterialByName(FName("Emissive_Core"), GlowMid);
		}
	}
	// The courier's burner pods sit where the bulb's own little fins were.
	bAugFins = bFins;
	if (FinL) { FinL->SetVisibility(!bFins); }
	if (FinR) { FinR->SetVisibility(!bFins); }
}

void ASparkCharacter::UpdateVisual(float DeltaTime)
{
	const FVector V = GetCharacterMovement()->Velocity;
	Flash = FMath::Max(0.0f, Flash - DeltaTime * 2.2f);
	Squash = FMath::FInterpTo(Squash, 0.0f, DeltaTime, 9.0f);

	// Turn through the camera side so we see the face swing around.
	VisualYaw = FMath::FInterpTo(VisualYaw, Facing > 0.0f ? 0.0f : 180.0f, DeltaTime, 14.0f);
	const float Lean = FMath::Clamp(V.X / Tune::RunSpeed, -1.5f, 1.5f) * -14.0f * Facing;
	const float Bob = FMath::Sin(Clock * 3.2f) * 4.0f;
	const float Stretch = bDashing || bGrappling ? 0.45f : (bSliding ? -0.35f : FMath::Clamp(FMath::Abs(V.Z) / 2600.0f, 0.0f, 0.3f) - Squash);
	// It is never still: a somersault on the second jump, a drill roll in a dash, a whirl with the blade,
	// nose-down in a slam, laid back in a slide, leaning into a tether.
	float Pitch = Lean;
	float Roll = 0.0f;
	float Whirl = 0.0f;
	if (FlipTime > 0.0f)
	{
		Pitch -= (1.0f - FlipTime / 0.42f) * 360.0f;
	}
	if (bDashing)
	{
		Roll = Clock * 1500.0f;
		Pitch += DashDir.Z * -70.0f * Facing * Facing;
	}
	if (bGrappling)
	{
		Pitch -= 28.0f;
		Roll = Clock * 700.0f;
	}
	if (bSliding)
	{
		Pitch += 32.0f;
	}
	if (BladeTime > 0.0f)
	{
		Whirl = (1.0f - BladeTime / BladeLength) * 360.0f * ((BladeStep % 2 == 1) ? 1.0f : -1.0f);
	}
	Visual->SetRelativeLocation(FVector(0.0f, 0.0f, (bKitRobot ? 18.0f : 6.0f) + (bSliding ? -14.0f : Bob)));
	if (bHub)
	{
		// Three-quarters to the camera, and it follows the pointer with its whole body.
		Pitch = FMath::FInterpTo(static_cast<float>(Visual->GetRelativeRotation().Pitch), static_cast<float>(AimDir.Z) * 13.0f, DeltaTime, 5.0f);
		Whirl = 34.0f - static_cast<float>(AimDir.X) * 16.0f + FMath::Sin(Clock * 0.6f) * 3.0f;
	}
	if (CutterPart)
	{
		// The arm is modeled on one flank: mirror it so it is always on the side the camera sees.
		CutterPart->SetRelativeScale3D(FVector(1.0f, VisualYaw > 90.0f && !bHub ? -1.0f : 1.0f, 1.0f));
	}
	if (RotorBlades)
	{
		// The rotor idles on the ground and screams in the air.
		RotorBlades->AddLocalRotation(FRotator(0.0f, (GetCharacterMovement()->IsMovingOnGround() || bHub ? 500.0f : 2400.0f) * DeltaTime, 0.0f));
	}
	Visual->SetRelativeRotation(FRotator(Pitch, -VisualYaw + Whirl, Roll));
	Visual->SetRelativeScale3D(FVector(1.0f - Stretch * 0.4f, 1.0f - Stretch * 0.4f, 1.0f + Stretch) * 1.32f);
	if (bKitRobot)
	{
		// Halo spins around the leaning body axis; fins flutter harder the faster it flies.
		const FVector SpinAxis = FVector(0.309f, 0.0f, 0.9511f);
		Ring->SetRelativeRotation(FQuat(SpinAxis, Clock * 5.0f));
		const float Flutter = FMath::Sin(Clock * (9.0f + V.Size() * 0.01f)) * (0.12f + FMath::Min(V.Size() / 2500.0f, 0.4f)) + (bDashing ? -0.6f : 0.0f) + (bGliding ? 0.75f : 0.0f);
		FinL->SetRelativeRotation(FQuat(FVector(0.608f, -0.1215f, 0.7845f), Flutter));
		FinR->SetRelativeRotation(FQuat(FVector(0.608f, 0.1215f, 0.7845f), -Flutter));
		Core->SetRelativeScale3D(FVector(1.0f + 0.06f * FMath::Sin(Clock * 6.0f) + 0.1f * Flash));
	}
	else
	{
		Ring->SetRelativeRotation(FRotator(18.0f * FMath::Sin(Clock * 1.7f), Clock * 240.0f, 14.0f * FMath::Cos(Clock * 1.3f)));
		Core->SetRelativeScale3D(FVector(0.3f * (1.0f + 0.08f * FMath::Sin(Clock * 6.0f) + 0.5f * Flash)));
	}

	if (SparkMPC)
	{
		const FVector P = GetActorLocation();
		UKismetMaterialLibrary::SetVectorParameterValue(this, SparkMPC, TEXT("PlayerPos"), FLinearColor(P.X, P.Y, P.Z, 0.0f));
		UKismetMaterialLibrary::SetVectorParameterValue(this, SparkMPC, TEXT("PlayerColor"), GlowColor);
	}

	const float Pulse = 1.0f + 0.06f * FMath::Sin(Clock * 6.0f) + 2.5f * Flash;
	// In the workshop the robot is lit by the work lights; its own glow is an accent, not the sun.
	CoreLight->SetIntensity(Tune::CoreCandelas * Pulse * (bHub ? 0.16f : RobotLight));
	FillLight->SetIntensity(Tune::FillCandelas * (1.0f + Flash) * (bHub ? 0.0f : 1.0f));
	if (GlowMid)
	{
		GlowMid->SetScalarParameterValue(TEXT("Intensity"), (bDashAvailable ? 9.0f : 2.0f) * Pulse);
	}
}

void ASparkCharacter::UpdateCamera(float DeltaTime)
{
	const FVector P = GetActorLocation();
	const ASparkLevel* ChaseLevel = ASparkLevel::Get(this);
	const bool bChased = ChaseLevel && (ChaseLevel->IsChaseActive() || ChaseLevel->IsSurgeActive() || ChaseLevel->IsArenaActive() || ChaseLevel->IsBossActive()) && !bFinished;
	ChaseView = FMath::FInterpTo(ChaseView, bChased ? 1.0f : 0.0f, DeltaTime, 1.2f);
	LookAhead = FMath::FInterpTo(LookAhead, Facing * FMath::Lerp(260.0f, 40.0f, ChaseView), DeltaTime, 1.6f);
	// The opening: start close on the little light, then pull back to show where it is.
	IntroTime += DeltaTime;
	const float Close = bIntro ? 1.0f - FMath::SmoothStep(0.8f, 4.5f, IntroTime) : 0.0f;
	Punch = FMath::Max(0.0f, Punch - DeltaTime * 5.0f);
	const float Distance = FMath::Lerp(CameraDistance, 760.0f, Close) * (1.0f + 0.24f * ChaseView + 0.2f * RoomView + 0.34f * BossView) * (1.0f - 0.035f * Punch * Punch);
	const float Zoom = Distance / Tune::CameraDistance;
	// Lead the view up or down when the robot travels that way for a while.
	const float VelZ = bDead ? 0.0f : static_cast<float>(GetCharacterMovement()->Velocity.Z);
	LookUp = FMath::FInterpTo(LookUp, FMath::Clamp(VelZ * 0.2f, -260.0f, 280.0f), DeltaTime, 1.8f);
	// The view never follows the pointer: a camera that drifts under the mouse makes aiming feel like steering a boat.
	FVector Target = P + FVector(LookAhead * Zoom, 0.0f, (130.0f + LookUp) * Zoom);
	// Locked in an arena: frame the room, not just the robot.
	FBox Room;
	const bool bRoom = ChaseLevel && ChaseLevel->GetActiveArena(Room) && !bDead;
	RoomView = FMath::FInterpTo(RoomView, bRoom ? 1.0f : 0.0f, DeltaTime, 1.5f);
	if (bRoom)
	{
		RoomCenter = FVector(Room.GetCenter().X, 0.0f, Room.Min.Z + 560.0f);
	}
	Target = FMath::Lerp(Target, FVector(FMath::Lerp(static_cast<float>(P.X), static_cast<float>(RoomCenter.X), 0.45f), 0.0f, FMath::Lerp(static_cast<float>(P.Z) + 130.0f, static_cast<float>(RoomCenter.Z), 0.5f)), RoomView);
	// The boss: hold the robot and the Warden in one frame.
	const bool bBossShot = ChaseLevel && ChaseLevel->IsBossActive() && !bDead;
	BossView = FMath::FInterpTo(BossView, bBossShot ? 1.0f : 0.0f, DeltaTime, 1.4f);
	if (bBossShot)
	{
		BossFocus = ChaseLevel->GetBossPos();
	}
	Target = FMath::Lerp(Target, FVector(FMath::Lerp(static_cast<float>(P.X), static_cast<float>(BossFocus.X), 0.5f), 0.0f, FMath::Lerp(static_cast<float>(P.Z), static_cast<float>(BossFocus.Z), 0.5f) + 40.0f), BossView);
	// Follow tightly sideways, lazily up and down so jumps don't bounce the view, but never lose the robot.
	CameraFocus.X = FMath::FInterpTo(CameraFocus.X, Target.X, DeltaTime, 6.0f);
	const float Off = FMath::Abs(static_cast<float>(Target.Z - CameraFocus.Z));
	CameraFocus.Z = FMath::FInterpTo(CameraFocus.Z, Target.Z, DeltaTime, FMath::Lerp(3.0f, 9.0f, FMath::Clamp((Off - 140.0f) / 260.0f, 0.0f, 1.0f)));

	Trauma = FMath::Max(0.0f, Trauma - DeltaTime * 1.8f);
	// How hard the world kicks is the player's call (Settings: SCREEN SHAKE).
	const float Kick = FMath::Clamp(FSparkProfile::Get().Settings.ScreenShake, 0.0f, 1.0f);
	const float Shake = Trauma * Trauma * 26.0f * Kick;
	const FVector Jitter(FMath::Sin(Clock * 71.0f) * Shake, 0.0f, FMath::Cos(Clock * 83.0f) * Shake);
	Camera->SetWorldLocation(FVector(CameraFocus.X, Distance, CameraFocus.Z + Distance * 0.025f) + Jitter);
	Camera->SetWorldRotation(FRotator(-1.2f, -90.0f, FMath::Sin(Clock * 59.0f) * Trauma * Trauma * 0.8f * Kick));
}

// ---------------------------------------------------------------------------------------------
// Input (built in code: no binary input assets)

void ASparkCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	auto MakeAction = [this](const TCHAR* Name, EInputActionValueType Type)
	{
		UInputAction* A = NewObject<UInputAction>(this, Name);
		A->ValueType = Type;
		Actions.Add(A);
		return A;
	};
	UInputAction* Move = MakeAction(TEXT("IA_Move"), EInputActionValueType::Axis2D);
	UInputAction* Jump = MakeAction(TEXT("IA_Jump"), EInputActionValueType::Boolean);
	UInputAction* Dash = MakeAction(TEXT("IA_Dash"), EInputActionValueType::Boolean);
	UInputAction* Switch = MakeAction(TEXT("IA_Switch"), EInputActionValueType::Boolean);
	UInputAction* Quit = MakeAction(TEXT("IA_Quit"), EInputActionValueType::Boolean);
	UInputAction* Restart = MakeAction(TEXT("IA_Restart"), EInputActionValueType::Boolean);
	UInputAction* Fire = MakeAction(TEXT("IA_Fire"), EInputActionValueType::Boolean);
	UInputAction* Blade = MakeAction(TEXT("IA_Blade"), EInputActionValueType::Boolean);
	UInputAction* Grapple = MakeAction(TEXT("IA_Grapple"), EInputActionValueType::Boolean);
	UInputAction* Nova = MakeAction(TEXT("IA_Nova"), EInputActionValueType::Boolean);
	UInputAction* Overdrive = MakeAction(TEXT("IA_Overdrive"), EInputActionValueType::Boolean);
	UInputAction* Swarm = MakeAction(TEXT("IA_Swarm"), EInputActionValueType::Boolean);
	UInputAction* Slide = MakeAction(TEXT("IA_Slide"), EInputActionValueType::Boolean);
	UInputAction* AimAxis = MakeAction(TEXT("IA_Aim"), EInputActionValueType::Axis2D);
	UInputAction* Weapon1 = MakeAction(TEXT("IA_Weapon1"), EInputActionValueType::Boolean);
	UInputAction* Weapon2 = MakeAction(TEXT("IA_Weapon2"), EInputActionValueType::Boolean);
	UInputAction* Weapon3 = MakeAction(TEXT("IA_Weapon3"), EInputActionValueType::Boolean);
	UInputAction* WeaponNext = MakeAction(TEXT("IA_WeaponNext"), EInputActionValueType::Axis1D);

	InputContext = NewObject<UInputMappingContext>(this, TEXT("IMC_Spark"));
	auto Map = [this](UInputAction* Action, const FKey& Key, bool bSwizzle = false, bool bNegate = false)
	{
		FEnhancedActionKeyMapping& Mapping = InputContext->MapKey(Action, Key);
		if (bSwizzle)
		{
			UInputModifierSwizzleAxis* Swizzle = NewObject<UInputModifierSwizzleAxis>(InputContext);
			Swizzle->Order = EInputAxisSwizzle::YXZ;
			Mapping.Modifiers.Add(Swizzle);
		}
		if (bNegate)
		{
			UInputModifierNegate* Negate = NewObject<UInputModifierNegate>(InputContext);
			Mapping.Modifiers.Add(Negate);
		}
	};
	Map(Move, EKeys::D); Map(Move, EKeys::Right);
	Map(Move, EKeys::A, false, true); Map(Move, EKeys::Left, false, true);
	Map(Move, EKeys::W, true); Map(Move, EKeys::Up, true);
	Map(Move, EKeys::S, true, true); Map(Move, EKeys::Down, true, true);
	Map(Move, EKeys::Gamepad_Left2D);
	Map(Jump, EKeys::SpaceBar); Map(Jump, EKeys::Gamepad_FaceButton_Bottom);
	Map(Fire, EKeys::LeftMouseButton); Map(Fire, EKeys::Gamepad_RightTrigger); Map(Fire, EKeys::J);
	Map(Blade, EKeys::RightMouseButton); Map(Blade, EKeys::Gamepad_RightShoulder); Map(Blade, EKeys::K);
	Map(Dash, EKeys::LeftShift); Map(Dash, EKeys::Gamepad_LeftTrigger);
	Map(Grapple, EKeys::Q); Map(Grapple, EKeys::MiddleMouseButton); Map(Grapple, EKeys::Gamepad_LeftShoulder);
	Map(Switch, EKeys::E); Map(Switch, EKeys::Gamepad_FaceButton_Top);
	Map(Nova, EKeys::F); Map(Nova, EKeys::Gamepad_FaceButton_Left);
	Map(Overdrive, EKeys::R); Map(Overdrive, EKeys::Gamepad_FaceButton_Right);
	Map(Swarm, EKeys::C); Map(Swarm, EKeys::Gamepad_RightThumbstick);
	Map(Slide, EKeys::LeftControl); Map(Slide, EKeys::Gamepad_LeftThumbstick);
	Map(AimAxis, EKeys::Gamepad_Right2D);
	Map(Weapon1, EKeys::One); Map(Weapon2, EKeys::Two); Map(Weapon3, EKeys::Three);
	Map(WeaponNext, EKeys::MouseWheelAxis); Map(WeaponNext, EKeys::Gamepad_DPad_Right); Map(WeaponNext, EKeys::Gamepad_DPad_Left, false, true);
	Map(Quit, EKeys::Escape); Map(Quit, EKeys::Gamepad_Special_Right);
	Map(Restart, EKeys::F5); Map(Restart, EKeys::Gamepad_Special_Left);

	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
		{
			Subsystem->AddMappingContext(InputContext, 0);
		}
	}
	if (UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		Input->BindAction(Move, ETriggerEvent::Triggered, this, &ASparkCharacter::OnMove);
		Input->BindAction(Move, ETriggerEvent::Completed, this, &ASparkCharacter::OnMoveDone);
		Input->BindAction(Jump, ETriggerEvent::Started, this, &ASparkCharacter::OnJump);
		Input->BindAction(Jump, ETriggerEvent::Completed, this, &ASparkCharacter::OnJumpDone);
		Input->BindAction(Dash, ETriggerEvent::Started, this, &ASparkCharacter::OnDash);
		Input->BindAction(Switch, ETriggerEvent::Started, this, &ASparkCharacter::OnSwitch);
		Input->BindAction(Quit, ETriggerEvent::Started, this, &ASparkCharacter::OnQuit);
		Input->BindAction(Restart, ETriggerEvent::Started, this, &ASparkCharacter::OnRestart);
		Input->BindAction(Fire, ETriggerEvent::Started, this, &ASparkCharacter::OnFire);
		Input->BindAction(Fire, ETriggerEvent::Completed, this, &ASparkCharacter::OnFireDone);
		Input->BindAction(Blade, ETriggerEvent::Started, this, &ASparkCharacter::OnBlade);
		Input->BindAction(Grapple, ETriggerEvent::Started, this, &ASparkCharacter::OnGrapple);
		Input->BindAction(Nova, ETriggerEvent::Started, this, &ASparkCharacter::OnNova);
		Input->BindAction(Overdrive, ETriggerEvent::Started, this, &ASparkCharacter::OnOverdrive);
		Input->BindAction(Swarm, ETriggerEvent::Started, this, &ASparkCharacter::OnSwarm);
		Input->BindAction(Slide, ETriggerEvent::Started, this, &ASparkCharacter::OnSlide);
		Input->BindAction(AimAxis, ETriggerEvent::Triggered, this, &ASparkCharacter::OnAimStick);
		Input->BindAction(AimAxis, ETriggerEvent::Completed, this, &ASparkCharacter::OnAimStickDone);
		Input->BindAction(Weapon1, ETriggerEvent::Started, this, &ASparkCharacter::OnWeapon1);
		Input->BindAction(Weapon2, ETriggerEvent::Started, this, &ASparkCharacter::OnWeapon2);
		Input->BindAction(Weapon3, ETriggerEvent::Started, this, &ASparkCharacter::OnWeapon3);
		Input->BindAction(WeaponNext, ETriggerEvent::Started, this, &ASparkCharacter::OnWeaponNext);
	}
}

void ASparkCharacter::OnMove(const FInputActionValue& Value)
{
	if (!bAutopilot)
	{
		MoveInput = Value.Get<FVector2D>();
	}
}

void ASparkCharacter::OnMoveDone(const FInputActionValue& Value)
{
	if (!bAutopilot)
	{
		MoveInput = FVector2D::ZeroVector;
	}
}

void ASparkCharacter::OnJump(const FInputActionValue& Value)
{
	if (bFinished && FinishClock > 2.0f)
	{
		// Back to the workbench with whatever was found (the menu from there leads on).
		FSparkFlow::NextAfterResults();
		return;
	}
	if (bGrappling)
	{
		// Letting go of the tether early is the sling.
		EndGrapple(true);
		return;
	}
	bJumpHeld = true;
	JumpBuffer = Tune::JumpBuffer;
}

void ASparkCharacter::OnJumpDone(const FInputActionValue& Value)
{
	bJumpHeld = false;
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (!bDashing && Move->Velocity.Z > 0.0f && WallJumpLock <= 0.0f)
	{
		Move->Velocity.Z *= Tune::JumpCut;
	}
}

void ASparkCharacter::OnDash(const FInputActionValue& Value)
{
	StartDash();
}

void ASparkCharacter::OnSwitch(const FInputActionValue& Value)
{
	SwitchPolarity();
}

void ASparkCharacter::OnQuit(const FInputActionValue& Value)
{
	// Esc pauses (the pause screen has the way out). In the hub the screens handle their own keys.
	if (!bHub)
	{
		FSparkFlow::Pause();
	}
}

void ASparkCharacter::OnRestart(const FInputActionValue& Value)
{
	if (!bHub)
	{
		FSparkFlow::RestartLevel();
	}
}

// ---------------------------------------------------------------------------------------------
// Autopilot: plays the level from hints in the map, for captures and timing runs

void ASparkCharacter::TickAutopilot(float DeltaTime)
{
	AutopilotTime += DeltaTime;
	FrameTimes.Add(FApp::GetDeltaTime() * 1000.0f);

	ASparkLevel* Level = ASparkLevel::Get(this);
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (Level && !bDead && !bFinished)
	{
		const FVector P = GetActorLocation();
		const FIntPoint CellXY(FMath::FloorToInt(P.X / Spark::Cell), FMath::FloorToInt(P.Z / Spark::Cell));
		const TCHAR Here = Level->Cell(CellXY.X, CellXY.Y);
		const bool bGrounded = Move->IsMovingOnGround();
		auto Dash = [this](float X, float Z)
		{
			MoveInput = FVector2D(X, Z);
			StartDash();
		};
		const bool bFighting = TickBot(Level, DeltaTime);
		bool bWaiting = false;
		if (!bFighting)
		{
		if (CellXY != LastHintCell)
		{
			LastHintCell = CellXY;
			switch (Here)
			{
			case 'j': JumpBuffer = Tune::JumpBuffer; break;
			case 'r': AimDir = FVector(AutoDir * 0.7071f, 0.0f, 0.7071f); StartGrapple(); break;
			case 'e': AimDir = FVector(0.0f, 0.0f, 1.0f); StartGrapple(); break;
			case 'q': AimDir = FVector(AutoDir, 0.0f, 0.0f); StartGrapple(); break;
			case 'o': break;
			case 'x': SwitchPolarity(); break;
			case '(': if (Polarity != ESparkPolarity::Cyan) { SwitchPolarity(); } break;
			case ')': if (Polarity != ESparkPolarity::Amber) { SwitchPolarity(); } break;
			case '<': AutoDir = -1.0f; break;
			case '>': AutoDir = 1.0f; break;
			case 'p': AutoPause = 0.55f; break;
			case 'd': Dash(1.0f, 0.0f); break;
			case 's': Dash(-1.0f, 0.0f); break;
			case 'i': Dash(0.0f, 1.0f); break;
			case 'n': Dash(0.0f, -1.0f); break;
			case 'u': Dash(1.0f, 1.0f); break;
			case 'y': Dash(-1.0f, 1.0f); break;
			case 'c': Dash(1.0f, -1.0f); break;
			default: break;
			}
		}
		MoveInput = FVector2D(AutoDir, 0.0f);
		bJumpHeld = Here == 'g';
		AutoPause -= DeltaTime;
		bWaiting = AutoPause > 0.0f;
		// Wall-kick zones: climb a sheer face by kicking off it again and again.
		if (Here == 'k' && !bGrounded && WallContact < 0.05f && Move->Velocity.Z < 150.0f)
		{
			JumpBuffer = Tune::JumpBuffer;
		}
		// Wait for pistons: never walk under one that is about to fall.
		const int32 Step = AutoDir > 0.0f ? 1 : -1;
		if (!Level->PistonsSafe(FMath::Min(CellXY.X + Step, CellXY.X + 3 * Step), FMath::Max(CellXY.X + Step, CellXY.X + 3 * Step), P.Z) && Level->PistonsSafe(CellXY.X, CellXY.X, P.Z))
		{
			bWaiting = true;
		}
		// Wait for saws and lasers to clear the way ahead, and for lifts to arrive.
		if (Here == 'W' && bGrounded)
		{
			const FBox Corridor(FVector(P.X + (AutoDir > 0.0f ? 20.0f : -440.0f), -50.0f, P.Z - 40.0f), FVector(P.X + (AutoDir > 0.0f ? 440.0f : -20.0f), 50.0f, P.Z + 60.0f));
			bWaiting |= !Level->HazardFree(Corridor, 0.95f);
		}
		if (Here == 'L' && bGrounded)
		{
			bWaiting |= !Level->LiftAt(P + FVector(AutoDir * 135.0f, 0.0f, -40.0f));
		}
		if (bWaiting)
		{
			MoveInput = FVector2D::ZeroVector;
			StuckTime = 0.0f;
		}
		// Enemies in the way: go through them as a beam.
		FVector EnemyAt;
		if (!bWaiting && bDashAvailable && !bDashing && DashCooldown <= 0.0f && Level->EnemyAhead(P, AutoDir, 290.0f, EnemyAt))
		{
			Dash(AutoDir, 0.0f);
			MoveInput = FVector2D(AutoDir, 0.0f);
		}
		// Falling into a pit (nothing underneath, all the way down): kick off a wall, jump again, dash, or spread the fins.
		if (!bGrounded && !bDashing && !bGrappling && Move->Velocity.Z < -150.0f && Here != 'g')
		{
			bool bFloor = false;
			for (int32 Down = 0; Down <= CellXY.Y && !bFloor; ++Down)
			{
				const TCHAR Under = Level->Cell(CellXY.X, CellXY.Y - Down);
				bFloor = Under == '#' || Under == '-' || Under == '~' || Under == '%' || Under == 'A' || Under == 'B' || Under == 'f';
			}
			if (!bFloor)
			{
				if (WallContact < 0.05f || AirJumps > 0)
				{
					JumpBuffer = Tune::JumpBuffer;
				}
				else if (bDashAvailable && DashCooldown <= 0.0f)
				{
					Dash(AutoDir, 1.0f);
					MoveInput = FVector2D(AutoDir, 0.0f);
				}
				else
				{
					bJumpHeld = true;
				}
			}
		}
		// A wall too high for one jump, with a top within reach: jump again in the air, or kick off the face.
		if (!bGrounded && !bDashing && !bGrappling && !bWaiting && Here != 'g' && Here != 'k' && Move->Velocity.Z < 120.0f && Move->Velocity.Z > -600.0f
			&& Level->Cell(CellXY.X + Step, CellXY.Y) == '#' && (AirJumps > 0 || WallContact < 0.05f))
		{
			for (int32 Up = 1; Up <= 4; ++Up)
			{
				if (Level->Cell(CellXY.X + Step, CellXY.Y + Up) != '#')
				{
					JumpBuffer = Tune::JumpBuffer;
					break;
				}
			}
		}
		if (bGrounded && !bWaiting && Here != 'W' && Level->SawAhead(P, AutoDir, 250.0f))
		{
			JumpBuffer = Tune::JumpBuffer;
		}
		if (bGrounded && !bWaiting && Here != '_')
		{
			// Jump at walls and ledges without being told.
			const TCHAR Ahead = Level->Cell(CellXY.X + Step, CellXY.Y);
			const TCHAR Mine = Polarity == ESparkPolarity::Amber ? 'A' : 'B';
			const bool bWall = Ahead == '#' || Ahead == '^';
			// A real gap, not a small step down: nothing to land on within three cells below.
			bool bGap = true;
			for (int32 Down = 1; Down <= 3 && bGap; ++Down)
			{
				const TCHAR Under = Level->Cell(CellXY.X + Step, CellXY.Y - Down);
				bGap = Under != '#' && Under != '-' && Under != '~' && Under != '%' && Under != Mine;
			}
			// A lift deck is ground too. Riding one: stay aboard until there is floor to step onto.
			if (bGap && (Level->LiftAt(P + FVector(AutoDir * 135.0f, 0.0f, -40.0f)) || Level->LiftAt(P + FVector(AutoDir * 70.0f, 0.0f, -40.0f))))
			{
				bGap = false;
			}
			float InCell = FMath::Fmod(P.X, Spark::Cell);
			if (AutoDir < 0.0f)
			{
				InCell = Spark::Cell - InCell;
			}
			float DeckLeft = 0.0f, DeckRight = 0.0f;
			if (Level->LiftUnder(P + FVector(0.0f, 0.0f, -40.0f), DeckLeft, DeckRight))
			{
				// Walk to the front of the deck and wait there until it meets the floor beyond.
				const float Edge = AutoDir > 0.0f ? DeckRight : DeckLeft;
				const TCHAR Beyond = Level->Cell(FMath::FloorToInt((Edge + AutoDir * 40.0f) / Spark::Cell), CellXY.Y - 1);
				if (Beyond != '#' && Beyond != '-' && (Edge - P.X) * AutoDir < 62.0f)
				{
					MoveInput = FVector2D::ZeroVector;
				}
				StuckTime = 0.0f;
			}
			else if ((bWall && InCell > 20.0f) || (bGap && InCell > 55.0f))
			{
				JumpBuffer = Tune::JumpBuffer;
			}
		}
		}
		// Unstick.
		if (FMath::Abs(P.X - LastProgressX) > 30.0f || FMath::Abs(P.Z - LastProgressZ) > 60.0f)
		{
			LastProgressX = P.X;
			LastProgressZ = P.Z;
			StuckTime = 0.0f;
		}
		else
		{
			StuckTime += DeltaTime;
			if (StuckTime > 1.2f && bGrounded)
			{
				JumpBuffer = Tune::JumpBuffer;
			}
			if (StuckTime > 6.0f && !bFighting)
			{
				UE_LOG(LogSparkPlayer, Display, TEXT("LogSpark: autopilot stuck at x=%.0f z=%.0f"), P.X, P.Z);
				Die(TEXT("stuck"));
			}
		}
		TraceClock -= DeltaTime;
		if (TraceClock <= 0.0f)
		{
			TraceClock = 0.5f;
			UE_LOG(LogSparkPlayer, Display, TEXT("LogSpark: t=%.1f x=%.0f z=%.0f %s%s"), AutopilotTime, P.X, P.Z, bGrounded ? TEXT("ground") : TEXT("air"), bWaiting ? TEXT(" waiting") : TEXT(""));
		}
	}
	else
	{
		MoveInput = FVector2D::ZeroVector;
		bFireHeld = false;
	}

	if (bCaptureFrames)
	{
		const FString Path = FPaths::ProjectSavedDir() / TEXT("Autopilot") / TEXT("frames") / FString::Printf(TEXT("f_%05d.png"), CaptureFrame++);
		FScreenshotRequest::RequestScreenshot(Path, true, false);
	}
	if (bFinished)
	{
		FinishedTime += DeltaTime;
	}
	if (AutopilotTime >= AutopilotDuration || FinishedTime > 7.5f)
	{
		FinishAutopilot();
	}
}

void ASparkCharacter::FinishAutopilot()
{
	bAutopilot = false;
	TArray<float> Sorted = FrameTimes;
	Sorted.Sort();
	float Sum = 0.0f;
	int32 Hitches = 0;
	for (float Ms : FrameTimes)
	{
		Sum += Ms;
		Hitches += Ms > 33.4f ? 1 : 0;
	}
	const float Avg = FrameTimes.Num() > 0 ? Sum / FrameTimes.Num() : 0.0f;
	const ASparkLevel* Level = ASparkLevel::Get(this);

	TSharedRef<FJsonObject> Report = MakeShared<FJsonObject>();
	Report->SetNumberField(TEXT("seconds"), AutopilotTime);
	Report->SetNumberField(TEXT("frames"), FrameTimes.Num());
	Report->SetNumberField(TEXT("avg_fps"), Avg > 0.0f ? 1000.0f / Avg : 0.0f);
	Report->SetNumberField(TEXT("p99_ms"), Sorted.Num() > 0 ? Sorted[FMath::Clamp(int32(Sorted.Num() * 0.99f), 0, Sorted.Num() - 1)] : 0.0f);
	Report->SetNumberField(TEXT("hitches_over_33ms"), Hitches);
	Report->SetBoolField(TEXT("finished"), bFinished);
	Report->SetNumberField(TEXT("run_time"), RunTime);
	Report->SetNumberField(TEXT("deaths"), Deaths);
	Report->SetNumberField(TEXT("motes"), Motes);
	Report->SetNumberField(TEXT("kills"), Kills);
	Report->SetNumberField(TEXT("best_combo"), BestCombo);
	Report->SetNumberField(TEXT("score"), Score);
	Report->SetNumberField(TEXT("health"), Health);
	Report->SetNumberField(TEXT("hits_taken"), HitsTaken);
	Report->SetNumberField(TEXT("reached_cell_z"), GetActorLocation().Z / Spark::Cell);
	Report->SetNumberField(TEXT("cells"), Level ? Level->GetCellsTaken() : 0);
	Report->SetNumberField(TEXT("motes_total"), Level ? Level->GetMoteCount() : 0);
	Report->SetNumberField(TEXT("reached_cell_x"), GetActorLocation().X / Spark::Cell);
	Report->SetNumberField(TEXT("level_width"), Level ? Level->GetWidth() : 0);

	FString Json;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Json);
	FJsonSerializer::Serialize(Report, Writer);
	FFileHelper::SaveStringToFile(Json, *(FPaths::ProjectSavedDir() / TEXT("Autopilot") / TEXT("report.json")));
	UE_LOG(LogSparkPlayer, Display, TEXT("LogSpark: autopilot report %s"), *Json);
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		PC->ConsoleCommand(TEXT("quit"));
	}
}
