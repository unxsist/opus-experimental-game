#include "StormPawn.h"

#include "Camera/CameraComponent.h"
#include "DebrisOrbitComponent.h"
#include "Engine/Engine.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/SpringArmComponent.h"
#include "HAL/FileManager.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Dom/JsonObject.h"
#include "StormProp.h"
#include "StormFodderField.h"
#include "EngineUtils.h"
#include "StormSettings.h"
#include "StormVortexComponent.h"
#include "StormFunnelComponent.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialParameterCollection.h"
#include "StormWindSynth.h"
#include "UnrealClient.h"
#include "RHI.h"
#include "RenderCore.h"

DEFINE_LOG_CATEGORY_STATIC(LogStorm, Log, All);

AStormPawn::AStormPawn()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	CameraArm = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraArm"));
	CameraArm->SetupAttachment(Root);
	CameraArm->bUsePawnControlRotation = true;
	CameraArm->bDoCollisionTest = false;
	CameraArm->bEnableCameraLag = true;
	CameraArm->CameraLagSpeed = 4.0f;
	CameraArm->bEnableCameraRotationLag = true;
	CameraArm->CameraRotationLagSpeed = 10.0f;
	CameraArm->TargetArmLength = 1200.0f;

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(CameraArm, USpringArmComponent::SocketName);
	Camera->SetFieldOfView(75.0f);

	Vortex = CreateDefaultSubobject<UStormVortexComponent>(TEXT("Vortex"));
	DebrisOrbit = CreateDefaultSubobject<UDebrisOrbitComponent>(TEXT("DebrisOrbit"));
	Funnel = CreateDefaultSubobject<UStormFunnelComponent>(TEXT("Funnel"));
	Funnel->SetupAttachment(Root);

	WindSynth = CreateDefaultSubobject<UStormWindSynth>(TEXT("WindSynth"));
	WindSynth->SetupAttachment(Root);

}

void AStormPawn::BeginPlay()
{
	Super::BeginPlay();

	static const TCHAR* Names[] = { TEXT("Truus"), TEXT("Henk"), TEXT("Bep"), TEXT("Kees"), TEXT("Joke"), TEXT("Gerrit"), TEXT("Mien"),
		TEXT("Sjaak"), TEXT("Dirkje"), TEXT("Harm"), TEXT("Fenna"), TEXT("Wim"), TEXT("Toos"), TEXT("Ria"), TEXT("Klaas"), TEXT("Annie") };
	RunStats.StormName = FString::Printf(TEXT("Storm %s"), Names[FMath::RandRange(0, UE_ARRAY_COUNT(Names) - 1)]);
	bInfiniteEnergy = FParse::Param(FCommandLine::Get(), TEXT("noenergy"));
	bNoFeed = FParse::Param(FCommandLine::Get(), TEXT("nofeed"));
	FParse::Value(FCommandLine::Get(), TEXT("startenergy="), Energy);
	LastStatsLocation = GetActorLocation();

	float StartMass = 0.0f;
	if (FParse::Value(FCommandLine::Get(), TEXT("startmass="), StartMass) && StartMass > 0.0f)
	{
		AbsorbedKg = StartMass;
		UpdateTier();
	}
	DisplayCoreRadius = TargetCoreRadius();
	if (FParse::Param(FCommandLine::Get(), TEXT("nointro")))
	{
		IntroTime = IntroDuration;
	}
	else
	{
		CameraArm->TargetArmLength = 14000.0f;
	}
	StormMPC = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/Generated/Materials/MPC_Storm.MPC_Storm"));

	if (FParse::Value(FCommandLine::Get(), TEXT("autopilot="), AutopilotDuration) && AutopilotDuration > 0.0f)
	{
		bAutopilot = true;
		bCaptureFrames = FParse::Param(FCommandLine::Get(), TEXT("capture"));
		FrameTimes.Reserve(FMath::CeilToInt(AutopilotDuration * 120.0f));
		UE_LOG(LogStorm, Display, TEXT("Autopilot engaged for %.0f seconds"), AutopilotDuration);
	}

	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		PC->SetControlRotation(FRotator(-7.0f, 0.0f, 0.0f));
		if (PC->PlayerCameraManager)
		{
			PC->PlayerCameraManager->ViewPitchMin = -40.0f;
			PC->PlayerCameraManager->ViewPitchMax = 14.0f;
		}
	}
}

// ---------------------------------------------------------------------------------------------
// Growth

float AStormPawn::GetLiftLimitKg() const
{
	const UStormSettings& S = UStormSettings::Get();
	return S.BaseLiftKg + S.LiftScale * FMath::Pow(FMath::Max(AbsorbedKg, 0.0f), S.LiftExponent);
}

float AStormPawn::TargetCoreRadius() const
{
	const UStormSettings& S = UStormSettings::Get();
	return S.BaseCoreRadius * FMath::Pow(1.0f + AbsorbedKg / FMath::Max(S.CoreRadiusMassScaleKg, 0.01f), S.CoreRadiusExponent);
}

float AStormPawn::GetFunnelHeight() const
{
	// A dust devil is short; a grown tornado reaches the cloud base.
	return FMath::Max(2400.0f, DisplayCoreRadius * FMath::Lerp(9.0f, 10.0f, GetCondensation()));
}

float AStormPawn::GetCondensation() const
{
	return FMath::SmoothStep(120.0f, 2500.0f, AbsorbedKg);
}

void AStormPawn::UpdateMaterialParameters()
{
	if (!StormMPC)
	{
		return;
	}
	const UStormSettings& S = UStormSettings::Get();
	const FVector P = GetActorLocation();
	const float Strength = FMath::Clamp(0.55f + 0.45f * GetCondensation(), 0.0f, 1.0f);
	UKismetMaterialLibrary::SetVectorParameterValue(this, StormMPC, TEXT("StormPos"), FLinearColor(P.X, P.Y, P.Z, DisplayCoreRadius));
	UKismetMaterialLibrary::SetVectorParameterValue(this, StormMPC, TEXT("StormParams"),
		FLinearColor(Strength, DisplayCoreRadius * S.InfluenceRadiusMultiplier * 1.6f, GetFunnelHeight(), float(Tier)));
	UKismetMaterialLibrary::SetVectorParameterValue(this, StormMPC, TEXT("StormVel"), FLinearColor(Velocity.X, Velocity.Y, 0.0f, 0.0f));
}

void AStormPawn::Absorb(float MassKg)
{
	// Something heavy for its size makes the funnel whoosh.
	const float Lift = GetLiftLimitKg();
	if (MassKg > 0.15f * Lift)
	{
		WindSynth->TriggerCapture(FMath::Clamp(MassKg / Lift, 0.3f, 1.0f));
	}
	AbsorbedKg += MassKg;
	UpdateTier();
}

namespace
{
	/** Rough replacement value per thing, for the damage report. */
	float DamageEuros(FName Kind)
	{
		static const TMap<FName, float> Values = {
			{ TEXT("tulip"), 0.6f }, { TEXT("rubber_duck"), 4.0f }, { TEXT("football"), 25.0f }, { TEXT("cardboard_box"), 2.0f },
			{ TEXT("watering_can"), 30.0f }, { TEXT("boots"), 40.0f }, { TEXT("plastic_crate"), 12.0f }, { TEXT("garden_chair"), 15.0f },
			{ TEXT("lifebuoy"), 60.0f }, { TEXT("gnome"), 25.0f }, { TEXT("trashbag"), 0.0f }, { TEXT("ladder"), 120.0f },
			{ TEXT("trash_can"), 90.0f }, { TEXT("tyre"), 20.0f }, { TEXT("crate"), 30.0f }, { TEXT("propane"), 80.0f },
			{ TEXT("garden_set"), 450.0f }, { TEXT("bench"), 350.0f }, { TEXT("picnic_table"), 400.0f }, { TEXT("barrels"), 150.0f },
			{ TEXT("bike"), 450.0f }, { TEXT("bike_b"), 450.0f }, { TEXT("fence"), 60.0f }, { TEXT("farmgate"), 600.0f },
			{ TEXT("haybale"), 70.0f }, { TEXT("haybale_open"), 50.0f }, { TEXT("shed"), 2500.0f }, { TEXT("car"), 18000.0f },
			{ TEXT("street_lamp"), 3000.0f }, { TEXT("willow"), 800.0f }, { TEXT("poplar"), 1200.0f }, { TEXT("greenhouse"), 45000.0f },
			{ TEXT("barn"), 650000.0f }, { TEXT("barn_b"), 650000.0f }, { TEXT("house"), 420000.0f }, { TEXT("house_b"), 420000.0f },
			{ TEXT("house_c"), 420000.0f }, { TEXT("windmill"), 2800000.0f }, { TEXT("windmill_sails"), 250000.0f },
		};
		const float* V = Values.Find(Kind);
		return V ? *V : 50.0f;
	}
}

void AStormPawn::RecordCapture(FName Kind, float MassKg, int32 Count)
{
	if (bDissipating)
	{
		return;
	}
	Absorb(MassKg);
	RunStats.Taken.FindOrAdd(Kind) += Count;
	RunStats.DamageEuros += DamageEuros(Kind) * Count;
	// A storm lives on what it eats: food relative to its size refills it.
	if (!bNoFeed)
	{
		Energy = FMath::Min(1.0f, Energy + MassKg / (0.45f * AbsorbedKg + 25.0f));
	}
}

void AStormPawn::UpdateEnergy(float DeltaTime)
{
	RunStats.DurationSeconds += DeltaTime;
	RunStats.DistanceKm += FVector::Dist2D(GetActorLocation(), LastStatsLocation) / 100000.0f;
	LastStatsLocation = GetActorLocation();
	RunStats.PeakMassKg = FMath::Max(RunStats.PeakMassKg, AbsorbedKg);
	RunStats.PeakTier = FMath::Max(RunStats.PeakTier, Tier);

	if (bDissipating)
	{
		DissipateTime += DeltaTime;
		return;
	}
	if (!bInfiniteEnergy)
	{
		// About two minutes to starve when small, a little faster once it's a full tornado.
		Energy -= DeltaTime / 120.0f * (0.7f + 0.6f * GetCondensation());
	}
	if (Energy <= 0.0f)
	{
		Energy = 0.0f;
		BeginDissipation();
	}
}

void AStormPawn::BeginDissipation()
{
	bDissipating = true;
	DissipateTime = 0.0f;
	UE_LOG(LogStorm, Display, TEXT("%s dissipates: peak %.0f kg, tier %d, %.1f km, EUR %.0f"),
		*RunStats.StormName, RunStats.PeakMassKg, RunStats.PeakTier, RunStats.DistanceKm, RunStats.DamageEuros);
	DebrisOrbit->Collapse();
}

void AStormPawn::RestartRun()
{
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		PC->ConsoleCommand(TEXT("RestartLevel"));
	}
}

void AStormPawn::Bump(const FVector& Direction, float ObstacleMassKg)
{
	// Deflect off things far too big to take. Only a hard, fast hit knocks debris loose.
	const float Speed = Velocity.Size2D();
	const float MaxSpeed = UStormSettings::Get().MaxMoveSpeedBase + UStormSettings::Get().MaxMoveSpeedPerRadius * DisplayCoreRadius;
	const float Impact = FMath::Clamp(Speed / FMath::Max(MaxSpeed, 1.0f), 0.0f, 1.0f);
	Velocity = Direction.GetSafeNormal2D() * FMath::Max(Speed * 0.5f, 300.0f);
	LastBumpTime = GetWorld()->GetTimeSeconds();
	if (Impact < 0.6f)
	{
		return;
	}

	TArray<FReleasedDebris> Shed;
	DebrisOrbit->ReleaseDebris(0.02f * Impact, Shed);
	const float MassBefore = AbsorbedKg;
	for (const FReleasedDebris& D : Shed)
	{
		if (D.MassKg < 0.1f)
		{
			AbsorbedKg = FMath::Max(0.0f, AbsorbedKg - D.MassKg);
			continue;
		}
		AStormProp* Prop = GetWorld()->SpawnActorDeferred<AStormProp>(AStormProp::StaticClass(), D.Transform);
		if (!Prop)
		{
			continue;
		}
		Prop->Configure(D.Mesh, D.Material, D.Transform.GetScale3D(), D.MassKg, 0.0f);
		Prop->FinishSpawning(D.Transform);
		Prop->StormIgnoreUntil = GetWorld()->GetTimeSeconds() + 1.5f;
		Prop->Wake();
		Prop->Mesh->SetPhysicsLinearVelocity(D.OrbitVelocity + Direction * 800.0f);
		AbsorbedKg = FMath::Max(0.0f, AbsorbedKg - D.MassKg);
	}
	UE_LOG(LogStorm, Display, TEXT("Bump: obstacle %.0f kg, impact %.2f, shed %d pieces, %.1f kg"), ObstacleMassKg, Impact, Shed.Num(), MassBefore - AbsorbedKg);
	UpdateTier();
}

FText AStormPawn::GetTierName(int32 InTier)
{
	switch (InTier)
	{
	case 0: return NSLOCTEXT("Storm", "Tier0", "Stofhoos");
	case 1: return NSLOCTEXT("Storm", "Tier1", "Code Geel");
	case 2: return NSLOCTEXT("Storm", "Tier2", "Code Oranje");
	case 3: return NSLOCTEXT("Storm", "Tier3", "Code Rood");
	default: return NSLOCTEXT("Storm", "Tier4", "Windkracht 12");
	}
}

void AStormPawn::UpdateTier()
{
	const TArray<float>& Thresholds = UStormSettings::Get().TierThresholdsKg;
	int32 NewTier = 0;
	for (float T : Thresholds)
	{
		if (AbsorbedKg >= T)
		{
			++NewTier;
		}
	}
	if (NewTier != Tier)
	{
		UE_LOG(LogStorm, Display, TEXT("Tier %d -> %d (%s) at %.0f kg"), Tier, NewTier, *GetTierName(NewTier).ToString(), AbsorbedKg);
		if (NewTier > Tier && GEngine && bShowDebugText)
		{
			GEngine->AddOnScreenDebugMessage(1001, 4.0f, FColor::Orange, FString::Printf(TEXT("%s"), *GetTierName(NewTier).ToString().ToUpper()), true, FVector2D(4.0f, 4.0f));
		}
		Tier = NewTier;
	}
}

// ---------------------------------------------------------------------------------------------
// Movement and camera

void AStormPawn::UpdateMovement(float DeltaTime)
{
	const UStormSettings& S = UStormSettings::Get();

	FVector2D Input = MoveInput;
	if (Input.SizeSquared() > 1.0f)
	{
		Input.Normalize();
	}

	const FRotator Yaw(0.0f, GetControlRotation().Yaw, 0.0f);
	const FVector Forward = Yaw.RotateVector(FVector::ForwardVector);
	const FVector Right = Yaw.RotateVector(FVector::RightVector);
	FVector Wish = Forward * Input.Y + Right * Input.X;

	// A storm is never quite still: a slow wander underneath the player's intent.
	WanderPhase += DeltaTime;
	const FVector Wander(FMath::Sin(WanderPhase * 0.37f) + 0.5f * FMath::Sin(WanderPhase * 1.13f),
		FMath::Cos(WanderPhase * 0.29f) + 0.5f * FMath::Cos(WanderPhase * 0.91f), 0.0f);

	const float MaxSpeed = (S.MaxMoveSpeedBase + S.MaxMoveSpeedPerRadius * DisplayCoreRadius) * (bBoosting ? 1.6f : 1.0f);
	Velocity += (Wish * S.MoveAccel * (bBoosting ? 1.5f : 1.0f) + Wander * 90.0f) * DeltaTime;
	Velocity -= Velocity * FMath::Min(1.0f, S.MoveDrag * DeltaTime * (Wish.IsNearlyZero() ? 1.0f : 0.35f));
	Velocity.Z = 0.0f;
	if (Velocity.Size() > MaxSpeed)
	{
		Velocity = Velocity.GetSafeNormal() * MaxSpeed;
	}

	FVector Location = GetActorLocation() + Velocity * DeltaTime;

	// Hug the ground: storms live at the surface.
	FHitResult Hit;
	FCollisionObjectQueryParams GroundOnly(ECC_WorldStatic);
	if (GetWorld()->LineTraceSingleByObjectType(Hit, Location + FVector(0, 0, 50000), Location - FVector(0, 0, 50000), GroundOnly))
	{
		Location.Z = Hit.ImpactPoint.Z;
	}
	SetActorLocation(Location);
}

void AStormPawn::UpdateCamera(float DeltaTime)
{
	// Pull back as the storm grows. The jumps between tiers should feel like the world shrinking.
	// Big storms need distance: the whole funnel up to the wall cloud should fit, horizon low, sky high.
	const float Arm = 1400.0f + DisplayCoreRadius * FMath::Lerp(9.0f, 18.0f, GetCondensation());
	IntroTime += DeltaTime;
	const float Intro = 1.0f - FMath::SmoothStep(0.0f, 1.0f, IntroTime / IntroDuration);
	if (Intro > 0.0f)
	{
		// Opening shot: from 140 m out and high, gliding down onto the dust devil.
		CameraArm->TargetArmLength = FMath::Lerp(Arm, 14000.0f, Intro);
		if (!bLookedAround && !bAutopilot)
		{
			if (APlayerController* PC = Cast<APlayerController>(GetController()))
			{
				FRotator Rot = PC->GetControlRotation();
				Rot.Pitch = FMath::Lerp(-7.0f, -32.0f, Intro);
				PC->SetControlRotation(Rot);
			}
		}
	}
	else
	{
		CameraArm->TargetArmLength = FMath::FInterpTo(CameraArm->TargetArmLength, Arm, DeltaTime, 1.5f);
	}
	// Keep the camera itself low above the ground whatever the pitch: looking up from a spring arm
	// would otherwise swing the camera under the ground.
	const float Pitch = FRotator::NormalizeAxis(GetControlRotation().Pitch);
	// Rise over buildings and trees that would block the view (never pull in through them).
	const FVector Target = GetActorLocation() + FVector(0.0f, 0.0f, GetFunnelHeight() * 0.3f);
	const FVector Back = -FRotator(0.0f, GetControlRotation().Yaw, 0.0f).Vector();
	const FVector CamGuess = GetActorLocation() + Back * CameraArm->TargetArmLength + FVector(0.0f, 0.0f, 600.0f + CameraArm->TargetArmLength * 0.025f + CameraLift);
	const FVector CamNow = Camera->GetComponentLocation();
	const float Obstacle = FMath::Max(ObstructionHeight(Target, CamGuess), ObstructionHeight(Target, CamNow));
	const float WantLift = FMath::Max(0.0f, Obstacle + 700.0f - (600.0f + CameraArm->TargetArmLength * 0.025f));
	CameraLift = FMath::FInterpTo(CameraLift, WantLift, DeltaTime, WantLift > CameraLift ? 3.0f : 0.6f);
	// During the opening shot the camera starts high above the fields, looking down at the storm.
	const float CameraHeight = 600.0f + CameraArm->TargetArmLength * 0.025f + CameraLift + Intro * 8500.0f;
	const float PivotZ = CameraHeight + CameraArm->TargetArmLength * FMath::Sin(FMath::DegreesToRadians(Pitch));
	CameraArm->SetRelativeLocation(FVector(0.0f, 0.0f, PivotZ));
	const float Fov = FMath::GetMappedRangeValueClamped(FVector2D(150.0f, 5000.0f), FVector2D(75.0f, 90.0f), DisplayCoreRadius);
	Camera->SetFieldOfView(FMath::FInterpTo(Camera->FieldOfView, Fov, DeltaTime, 1.0f));
}

float AStormPawn::ObstructionHeight(const FVector& From, const FVector& To) const
{
	// Tallest standing thing (not flying debris) along the camera's line of sight, as an absolute Z.
	TArray<FHitResult> Hits;
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_PhysicsBody);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(StormCamera), false, this);
	GetWorld()->SweepMultiByObjectType(Hits, To, From, FQuat::Identity, Objects, FCollisionShape::MakeSphere(150.0f), Params);
	float Top = -TNumericLimits<float>::Max();
	auto Consider = [&Top](const AActor* Actor)
	{
		const AStormProp* Prop = Cast<AStormProp>(Actor);
		if (Prop && !Prop->IsAwake() && Prop->MassKg > 200.0f)
		{
			Top = FMath::Max(Top, Prop->GetComponentsBoundingBox().Max.Z);
		}
	};
	for (const FHitResult& Hit : Hits)
	{
		Consider(Hit.GetActor());
	}
	// Anything big right next to the camera counts too, not only what's on the line of sight.
	TArray<FOverlapResult> Near;
	GetWorld()->OverlapMultiByObjectType(Near, To, FQuat::Identity, Objects, FCollisionShape::MakeSphere(700.0f), Params);
	for (const FOverlapResult& O : Near)
	{
		Consider(O.GetActor());
	}
	return Top == -TNumericLimits<float>::Max() ? 0.0f : Top - GetActorLocation().Z;
}

void AStormPawn::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (bAutopilot)
	{
		TickAutopilot(DeltaTime);
	}

	UpdateEnergy(DeltaTime);
	DisplayCoreRadius = FMath::FInterpTo(DisplayCoreRadius, TargetCoreRadius(), DeltaTime, 2.0f);
	if (bDissipating)
	{
		// The storm loses its grip: slows down and stops steering.
		MoveInput = FVector2D::ZeroVector;
		Velocity *= FMath::Max(0.0f, 1.0f - DeltaTime * 0.6f);
	}
	UpdateMovement(DeltaTime);
	UpdateCamera(DeltaTime);

	const UStormSettings& S = UStormSettings::Get();
	DebrisOrbit->Center = GetActorLocation();
	DebrisOrbit->CoreRadius = DisplayCoreRadius;
	DebrisOrbit->FunnelHeight = GetFunnelHeight();
	DebrisOrbit->MaxTangentialSpeed = S.MaxTangentialSpeed;

	Funnel->CoreRadius = DisplayCoreRadius;
	Funnel->FunnelHeight = GetFunnelHeight();
	Funnel->StormVelocity = Velocity;
	Funnel->Condensation = GetCondensation() * (1.0f - GetDissipationProgress());
	Funnel->Fade = 1.0f - FMath::SmoothStep(0.0f, 1.0f, GetDissipationProgress());
	UpdateMaterialParameters();

	UpdateWindSound();

	if (GEngine && bShowDebugText)
	{
		GEngine->AddOnScreenDebugMessage(1000, 0.0f, FColor::White, FString::Printf(
			TEXT("%s   mass %.0f kg   lift %.1f kg   core %.1f m   debris %d   active bodies %d   speed %.0f km/h"),
			*GetTierName(Tier).ToString(), AbsorbedKg, GetLiftLimitKg(), DisplayCoreRadius / 100.0f,
			DebrisOrbit->GetParticleCount(), Vortex->GetActiveBodyCount(), Velocity.Size() * 0.036f));
	}
}

// ---------------------------------------------------------------------------------------------
// Throwing

FVector AStormPawn::GetAimPoint() const
{
	const FVector Start = Camera->GetComponentLocation();
	const FVector Dir = Camera->GetForwardVector();
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(StormAim), false, this);
	if (GetWorld()->LineTraceSingleByChannel(Hit, Start, Start + Dir * 200000.0f, ECC_Visibility, Params))
	{
		return Hit.ImpactPoint;
	}
	return Start + Dir * 8000.0f;
}

void AStormPawn::ThrowDebris()
{
	const UStormSettings& S = UStormSettings::Get();
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now - LastThrowTime < 0.35f)
	{
		return;
	}
	LastThrowTime = Now;

	TArray<FReleasedDebris> Released;
	DebrisOrbit->ReleaseDebris(S.ThrowFraction, Released);
	UE_LOG(LogStorm, Display, TEXT("Throw: %d pieces"), Released.Num());
	const FVector Aim = GetAimPoint();
	if (Released.Num() > 0)
	{
		WindSynth->TriggerThrow(FMath::Clamp(Released.Num() / 40.0f, 0.5f, 1.0f));
	}

	for (const FReleasedDebris& D : Released)
	{
		if (D.MassKg < 0.1f)
		{
			AbsorbedKg = FMath::Max(0.0f, AbsorbedKg - D.MassKg);
			continue;
		}
		AStormProp* Prop = GetWorld()->SpawnActorDeferred<AStormProp>(AStormProp::StaticClass(), D.Transform);
		if (!Prop)
		{
			continue;
		}
		Prop->Configure(D.Mesh, D.Material, D.Transform.GetScale3D(), D.MassKg, 0.0f);
		Prop->FinishSpawning(D.Transform);
		Prop->StormIgnoreUntil = Now + 2.0f;
		Prop->Wake();

		const FVector To = Aim - D.Transform.GetLocation();
		const FVector Spread = FMath::VRand() * 0.06f;
		const FVector Dir = (To.GetSafeNormal() + Spread).GetSafeNormal();
		// Arc a little so long throws land.
		const float Flight = FMath::Max(To.Size() / S.ThrowSpeed, 0.05f);
		const FVector Launch = Dir * S.ThrowSpeed + FVector(0, 0, 0.5f * 980.0f * Flight);
		Prop->Mesh->SetPhysicsLinearVelocity(Launch);
		Prop->Mesh->SetPhysicsAngularVelocityInDegrees(FMath::VRand() * 720.0f);

		AbsorbedKg = FMath::Max(0.0f, AbsorbedKg - D.MassKg);
	}
	UpdateTier();
}

// ---------------------------------------------------------------------------------------------
// Input (created in code so there are no binary input assets)

void AStormPawn::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	MoveAction = NewObject<UInputAction>(this, TEXT("IA_Move"));
	MoveAction->ValueType = EInputActionValueType::Axis2D;
	LookAction = NewObject<UInputAction>(this, TEXT("IA_Look"));
	LookAction->ValueType = EInputActionValueType::Axis2D;
	ThrowAction = NewObject<UInputAction>(this, TEXT("IA_Throw"));
	ThrowAction->ValueType = EInputActionValueType::Boolean;
	BoostAction = NewObject<UInputAction>(this, TEXT("IA_Boost"));
	BoostAction->ValueType = EInputActionValueType::Boolean;
	QuitAction = NewObject<UInputAction>(this, TEXT("IA_Quit"));
	QuitAction->ValueType = EInputActionValueType::Boolean;
	DebugAction = NewObject<UInputAction>(this, TEXT("IA_Debug"));
	DebugAction->ValueType = EInputActionValueType::Boolean;

	InputContext = NewObject<UInputMappingContext>(this, TEXT("IMC_Storm"));

	auto Map = [this](UInputAction* Action, const FKey& Key, bool bSwizzle, bool bNegateX, bool bNegateY)
	{
		FEnhancedActionKeyMapping& Mapping = InputContext->MapKey(Action, Key);
		if (bSwizzle)
		{
			UInputModifierSwizzleAxis* Swizzle = NewObject<UInputModifierSwizzleAxis>(InputContext);
			Swizzle->Order = EInputAxisSwizzle::YXZ;
			Mapping.Modifiers.Add(Swizzle);
		}
		if (bNegateX || bNegateY)
		{
			UInputModifierNegate* Negate = NewObject<UInputModifierNegate>(InputContext);
			Negate->bX = bNegateX;
			Negate->bY = bNegateY;
			Negate->bZ = false;
			Mapping.Modifiers.Add(Negate);
		}
	};

	// WASD: W/S drive Y (forward), A/D drive X (right).
	Map(MoveAction, EKeys::W, true, false, false);
	Map(MoveAction, EKeys::S, true, true, true);
	Map(MoveAction, EKeys::D, false, false, false);
	Map(MoveAction, EKeys::A, false, true, false);
	Map(MoveAction, EKeys::Gamepad_Left2D, false, false, false);

	Map(LookAction, EKeys::Mouse2D, false, false, true);
	Map(LookAction, EKeys::Gamepad_Right2D, false, false, true);

	Map(ThrowAction, EKeys::LeftMouseButton, false, false, false);
	Map(ThrowAction, EKeys::Gamepad_RightTrigger, false, false, false);
	Map(BoostAction, EKeys::SpaceBar, false, false, false);
	Map(BoostAction, EKeys::LeftShift, false, false, false);
	Map(BoostAction, EKeys::Gamepad_LeftTrigger, false, false, false);
	Map(QuitAction, EKeys::Escape, false, false, false);
	Map(QuitAction, EKeys::Gamepad_Special_Right, false, false, false);
	Map(DebugAction, EKeys::F1, false, false, false);

	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
		{
			Subsystem->AddMappingContext(InputContext, 0);
		}
	}

	if (UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		Input->BindAction(MoveAction, ETriggerEvent::Triggered, this, &AStormPawn::OnMove);
		Input->BindAction(MoveAction, ETriggerEvent::Completed, this, &AStormPawn::OnMoveReleased);
		Input->BindAction(LookAction, ETriggerEvent::Triggered, this, &AStormPawn::OnLook);
		Input->BindAction(ThrowAction, ETriggerEvent::Triggered, this, &AStormPawn::OnThrow);
		Input->BindAction(ThrowAction, ETriggerEvent::Started, this, &AStormPawn::OnThrowStarted);
		Input->BindAction(BoostAction, ETriggerEvent::Triggered, this, &AStormPawn::OnBoost);
		Input->BindAction(BoostAction, ETriggerEvent::Completed, this, &AStormPawn::OnBoostReleased);
		Input->BindAction(QuitAction, ETriggerEvent::Started, this, &AStormPawn::OnQuit);
		Input->BindAction(DebugAction, ETriggerEvent::Started, this, &AStormPawn::OnToggleDebug);
	}
}

void AStormPawn::OnMove(const FInputActionValue& Value)
{
	if (!bAutopilot)
	{
		MoveInput = Value.Get<FVector2D>();
	}
}

void AStormPawn::OnMoveReleased(const FInputActionValue& Value)
{
	if (!bAutopilot)
	{
		MoveInput = FVector2D::ZeroVector;
	}
}

void AStormPawn::OnLook(const FInputActionValue& Value)
{
	bLookedAround = true;
	const FVector2D Look = Value.Get<FVector2D>();
	AddControllerYawInput(Look.X);
	AddControllerPitchInput(Look.Y);
}

void AStormPawn::OnThrow(const FInputActionValue& Value)
{
	if (!bDissipating)
	{
		ThrowDebris();
	}
}

void AStormPawn::OnThrowStarted(const FInputActionValue& Value)
{
	// A fresh click, a moment after the results appear, starts a new storm (a held button doesn't skip them).
	if (IsRunOver() && DissipateTime > DissipateDuration + 1.5f)
	{
		RestartRun();
	}
}

void AStormPawn::OnQuit(const FInputActionValue& Value)
{
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		PC->ConsoleCommand(TEXT("quit"));
	}
}

void AStormPawn::OnBoost(const FInputActionValue& Value)
{
	bBoosting = true;
}

void AStormPawn::OnBoostReleased(const FInputActionValue& Value)
{
	bBoosting = false;
}

void AStormPawn::OnToggleDebug(const FInputActionValue& Value)
{
	bShowDebugText = !bShowDebugText;
	if (GEngine)
	{
		// Engine on-screen messages are off by default; the debug line brings them back.
		GEngine->bEnableOnScreenDebugMessages = bShowDebugText;
		GAreScreenMessagesEnabled = bShowDebugText;
		if (!bShowDebugText)
		{
			GEngine->RemoveOnScreenDebugMessage(1000);
		}
	}
}

// ---------------------------------------------------------------------------------------------
// Audio

void AStormPawn::UpdateWindSound()
{
	// Bigger is deeper and louder (size runs from a fresh dust devil to about 40x its radius);
	// each code adds a little violence on top; boosting at full speed is the gustiest it gets.
	const UStormSettings& S = UStormSettings::Get();
	const float Size = FMath::Clamp(FMath::Loge(DisplayCoreRadius / FMath::Max(S.BaseCoreRadius, 1.0f)) / FMath::Loge(40.0f), 0.0f, 1.0f);
	const float MaxSpeed = S.MaxMoveSpeedBase + S.MaxMoveSpeedPerRadius * DisplayCoreRadius;
	WindSynth->SetSize(Size);
	WindSynth->SetIntensity(0.22f + 0.6f * Size + 0.045f * Tier);
	WindSynth->SetSpeed(Velocity.Size2D() / FMath::Max(MaxSpeed * 1.6f, 1.0f));
}

// ---------------------------------------------------------------------------------------------
// Autopilot

FVector AStormPawn::FindAutopilotTarget() const
{
	// Play like a hungry player: head for the most liftable mass nearby, weighted by distance.
	const float SearchRadius = FMath::Min(4000.0f + DisplayCoreRadius * 40.0f, 12000.0f);
	const float Lift = GetLiftLimitKg();
	const FVector Here = GetActorLocation();
	TArray<FOverlapResult> Overlaps;
	FCollisionObjectQueryParams ObjectParams;
	ObjectParams.AddObjectTypesToQuery(ECC_PhysicsBody);
	GetWorld()->OverlapMultiByObjectType(Overlaps, Here, FQuat::Identity, ObjectParams, FCollisionShape::MakeSphere(SearchRadius));

	FVector Best = FVector::ZeroVector;
	float BestScore = 0.0f;
	for (const FOverlapResult& Hit : Overlaps)
	{
		const AStormProp* Prop = Cast<AStormProp>(Hit.GetActor());
		if (!Prop || Prop->MassKg + Prop->AnchorKg > Lift)
		{
			continue;
		}
		const float Dist = FVector::Dist2D(Prop->GetActorLocation(), Here);
		if (Dist < DisplayCoreRadius * 0.5f)
		{
			continue;
		}
		// Prefer heavy things, but don't cross the map for them.
		const float Score = FMath::Pow(Prop->MassKg, 0.6f) / FMath::Pow(Dist + 300.0f, 1.3f);
		if (Score > BestScore)
		{
			BestScore = Score;
			Best = Prop->GetActorLocation();
		}
	}
	// Only chase a prop when it's close or heavy enough to matter; otherwise graze the fields.
	if (BestScore <= 0.0f || FVector::Dist2D(Best, Here) > 2500.0f + DisplayCoreRadius * 6.0f)
	{
		return FVector(FLT_MAX);
	}
	return Best;
}

bool AStormPawn::PickGrazeTarget()
{
	// Nearest field that still has plants, then a random plant in it.
	AStormFodderField* Nearest = nullptr;
	float NearestDist = TNumericLimits<float>::Max();
	for (TActorIterator<AStormFodderField> It(GetWorld()); It; ++It)
	{
		if (It->GetInstanceCount() <= 0 || It->MassPerInstanceKg > GetLiftLimitKg())
		{
			continue;
		}
		const FVector Closest = It->GetFieldBounds().GetClosestPointTo(GetActorLocation());
		const float D = FVector::Dist2D(Closest, GetActorLocation());
		if (D < NearestDist)
		{
			NearestDist = D;
			Nearest = *It;
		}
	}
	return Nearest && Nearest->GetRandomPlantLocation(AutopilotRandom, GrazeTarget);
}

void AStormPawn::TickAutopilot(float DeltaTime)
{
	AutopilotTime += DeltaTime;
	FrameTimes.Add(FApp::GetDeltaTime() * 1000.0f);
	FrameSamples.Add({ AutopilotTime, float(FApp::GetDeltaTime() * 1000.0), float(FPlatformTime::ToMilliseconds(GGameThreadTime)),
		float(FPlatformTime::ToMilliseconds(GRenderThreadTime)), float(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles())),
		Vortex->FrameFodderCaptured, Vortex->FramePropsCaptured, Vortex->FrameWoken, Vortex->GetActiveBodyCount(), DebrisOrbit->GetParticleCount() });

	if (AutopilotTime >= NextTargetSearchTime)
	{
		NextTargetSearchTime = AutopilotTime + 0.5f;
		const FVector Found = FindAutopilotTarget();
		bHasAutopilotTarget = Found.X != FLT_MAX;
		if (bHasAutopilotTarget)
		{
			AutopilotTarget = Found;
		}
	}

	// Steer: back off after a bump, chase a worthwhile prop, else graze the nearest field, else wander outward.
	const bool bRecovering = GetWorld()->GetTimeSeconds() - LastBumpTime < 1.5f;
	if (!bRecovering && !bHasAutopilotTarget)
	{
		const bool bArrived = FVector::Dist2D(GrazeTarget, GetActorLocation()) < DisplayCoreRadius;
		if (!bHasGrazeTarget || bArrived || AutopilotTime >= NextGrazePickTime)
		{
			bHasGrazeTarget = PickGrazeTarget();
			NextGrazePickTime = AutopilotTime + 6.0f;
		}
	}

	FVector2D WorldDir;
	if (bRecovering)
	{
		WorldDir = FVector2D(Velocity).GetSafeNormal();
		NextTargetSearchTime = AutopilotTime + 0.1f;
	}
	else if (bHasAutopilotTarget)
	{
		WorldDir = FVector2D(AutopilotTarget - GetActorLocation()).GetSafeNormal();
	}
	else if (bHasGrazeTarget)
	{
		WorldDir = FVector2D(GrazeTarget - GetActorLocation()).GetSafeNormal();
	}
	else
	{
		const FVector2D Pos(GetActorLocation());
		const FVector2D Outward = Pos.GetSafeNormal();
		WorldDir = (FVector2D(-Outward.Y, Outward.X) + Outward * 0.5f).GetSafeNormal();
	}

	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		// Camera trails behind the storm's heading.
		const float HeadingYaw = FMath::RadiansToDegrees(FMath::Atan2(Velocity.Y, Velocity.X));
		FRotator Rot = PC->GetControlRotation();
		if (Velocity.Size2D() > 100.0f)
		{
			Rot.Yaw = FMath::FixedTurn(Rot.Yaw, HeadingYaw, 40.0f * DeltaTime);
		}
		Rot.Pitch = FMath::Lerp(-7.0f, 6.0f, GetCondensation());
		const float Intro = 1.0f - FMath::SmoothStep(0.0f, 1.0f, IntroTime / IntroDuration);
		Rot.Pitch = FMath::Lerp(Rot.Pitch, -32.0f, Intro);
		PC->SetControlRotation(Rot);
		const FRotator Yaw(0.0f, Rot.Yaw, 0.0f);
		const FVector Local = Yaw.UnrotateVector(FVector(WorldDir.X, WorldDir.Y, 0.0f));
		MoveInput = FVector2D(Local.Y, Local.X) * 0.7f;
	}

	if (AutopilotTime >= NextAutoThrowTime)
	{
		NextAutoThrowTime += 30.0f;
		if (AbsorbedKg > 500.0f && FParse::Param(FCommandLine::Get(), TEXT("autothrow")))
		{
			ThrowDebris();
		}
	}

	if (bCaptureFrames)
	{
		const FString Path = FPaths::ProjectSavedDir() / TEXT("Autopilot") / TEXT("frames") / FString::Printf(TEXT("f_%05d.png"), CaptureFrame++);
		FScreenshotRequest::RequestScreenshot(Path, /*bShowUI=*/ true, /*bAddFilenameSuffix=*/ false);
	}
	else if (AutopilotTime >= NextScreenshotTime && FParse::Param(FCommandLine::Get(), TEXT("shots")))
	{
		// Screenshots stall a frame for ~80 ms, so perf runs only take them on request.
		NextScreenshotTime += 10.0f;
		const FString Path = FPaths::ProjectSavedDir() / TEXT("Autopilot") / FString::Printf(TEXT("shot_%02d.png"), ScreenshotIndex++);
		FScreenshotRequest::RequestScreenshot(Path, /*bShowUI=*/ true, /*bAddFilenameSuffix=*/ false);
	}

	if (AutopilotTime >= AutopilotDuration || (IsRunOver() && DissipateTime > DissipateDuration + 8.0f))
	{
		FinishAutopilot();
	}
}

void AStormPawn::FinishAutopilot()
{
	bAutopilot = false;

	TArray<float> Sorted = FrameTimes;
	Sorted.Sort();
	auto Percentile = [&Sorted](float P) -> float
	{
		if (Sorted.Num() == 0)
		{
			return 0.0f;
		}
		const int32 Index = FMath::Clamp(FMath::FloorToInt(P * (Sorted.Num() - 1)), 0, Sorted.Num() - 1);
		return Sorted[Index];
	};
	float Sum = 0.0f;
	int32 Hitches = 0;
	for (float Ms : FrameTimes)
	{
		Sum += Ms;
		Hitches += Ms > 33.4f ? 1 : 0;
	}
	const float Avg = FrameTimes.Num() > 0 ? Sum / FrameTimes.Num() : 0.0f;

	TSharedRef<FJsonObject> Report = MakeShared<FJsonObject>();
	Report->SetNumberField(TEXT("seconds"), AutopilotTime);
	Report->SetNumberField(TEXT("frames"), FrameTimes.Num());
	Report->SetNumberField(TEXT("avg_ms"), Avg);
	Report->SetNumberField(TEXT("avg_fps"), Avg > 0.0f ? 1000.0f / Avg : 0.0f);
	Report->SetNumberField(TEXT("p50_ms"), Percentile(0.50f));
	Report->SetNumberField(TEXT("p95_ms"), Percentile(0.95f));
	Report->SetNumberField(TEXT("p99_ms"), Percentile(0.99f));
	Report->SetNumberField(TEXT("max_ms"), Percentile(1.0f));
	Report->SetNumberField(TEXT("hitches_over_33ms"), Hitches);
	Report->SetNumberField(TEXT("absorbed_kg"), AbsorbedKg);
	Report->SetNumberField(TEXT("tier"), Tier);
	Report->SetStringField(TEXT("tier_name"), GetTierName(Tier).ToString());
	Report->SetNumberField(TEXT("core_radius_m"), DisplayCoreRadius / 100.0f);
	Report->SetNumberField(TEXT("debris"), DebrisOrbit->GetParticleCount());
	Report->SetStringField(TEXT("storm"), RunStats.StormName);
	Report->SetNumberField(TEXT("energy"), Energy);
	Report->SetBoolField(TEXT("dissipated"), bDissipating);
	Report->SetNumberField(TEXT("damage_eur"), RunStats.DamageEuros);
	Report->SetNumberField(TEXT("distance_km"), RunStats.DistanceKm);
	TSharedRef<FJsonObject> Taken = MakeShared<FJsonObject>();
	for (const TPair<FName, int32>& Pair : RunStats.Taken)
	{
		Taken->SetNumberField(Pair.Key.ToString(), Pair.Value);
	}
	Report->SetObjectField(TEXT("taken"), Taken);

	// The worst frames, with what the storm was doing, to find the cause of hitches.
	TArray<FFrameSample> Worst = FrameSamples;
	Worst.Sort([](const FFrameSample& A, const FFrameSample& B) { return A.FrameMs > B.FrameMs; });
	TArray<TSharedPtr<FJsonValue>> WorstJson;
	for (int32 i = 0; i < FMath::Min(25, Worst.Num()); ++i)
	{
		const FFrameSample& F = Worst[i];
		WorstJson.Add(MakeShared<FJsonValueString>(FString::Printf(TEXT("t=%.1f frame=%.1f game=%.1f render=%.1f gpu=%.1f fodder=%d props=%d woken=%d active=%d debris=%d"),
			F.Time, F.FrameMs, F.GameMs, F.RenderMs, F.GpuMs, F.Fodder, F.Props, F.Woken, F.Active, F.Debris)));
	}
	Report->SetArrayField(TEXT("worst_frames"), WorstJson);
	float SumGame = 0, SumRender = 0, SumGpu = 0;
	for (const FFrameSample& F : FrameSamples) { SumGame += F.GameMs; SumRender += F.RenderMs; SumGpu += F.GpuMs; }
	const float N = FMath::Max(1, FrameSamples.Num());
	Report->SetNumberField(TEXT("avg_game_ms"), SumGame / N);
	Report->SetNumberField(TEXT("avg_render_ms"), SumRender / N);
	Report->SetNumberField(TEXT("avg_gpu_ms"), SumGpu / N);

	FString Json;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Json);
	FJsonSerializer::Serialize(Report, Writer);
	const FString Path = FPaths::ProjectSavedDir() / TEXT("Autopilot") / TEXT("report.json");
	FFileHelper::SaveStringToFile(Json, *Path);
	UE_LOG(LogStorm, Display, TEXT("Autopilot report: %s"), *Json);

	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		PC->ConsoleCommand(TEXT("quit"));
	}
}
