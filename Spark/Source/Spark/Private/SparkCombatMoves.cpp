// The robot's fighting kit: health, aim, three guns, the light blade, the grapple, the slide and
// double jump, three skills, and the autopilot's idea of how to use them all.

#include "SparkCharacter.h"

#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "SparkEvents.h"
#include "SparkFx.h"
#include "SparkLevel.h"
#include "SparkProfile.h"

namespace Kit
{
	// Feel. Units: cm, seconds, hit points.
	constexpr float PulseInterval = 0.105f;
	constexpr float PulseSpeed = 5600.0f;
	constexpr float ScatterInterval = 0.42f;
	constexpr int32 ScatterPellets = 7;
	constexpr float ScatterSpread = 0.25f;     // radians to each side
	constexpr float ScatterKick = 560.0f;      // it throws the robot back: a second jump, if you aim down
	constexpr float LanceChargeTime = 0.7f;
	constexpr float BladeRadius = 195.0f;
	constexpr float GrappleRange = 1100.0f;
	constexpr float GrappleMaxSpeed = 3200.0f;
	constexpr float SlideTime = 0.5f;
	constexpr float SlideSpeed = 1180.0f;
	constexpr float DoubleJumpSpeed = 1000.0f;
	constexpr float StompSpeed = 1280.0f;
	constexpr float OverdriveLength = 3.2f;    // real seconds
	constexpr float OverdriveWorld = 0.3f;     // how slow the world gets
	constexpr float GhostLife = 0.26f;
	constexpr float MaxEnergy = 3.0f;
}

void ASparkCharacter::BuildCombatParts()
{
	UMaterialInterface* Glow = Spark::Material(TEXT("M_Glow"));
	auto Make = [this](UStaticMesh* PartMesh) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
		C->SetStaticMesh(PartMesh);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->SetUsingAbsoluteLocation(true);
		C->SetUsingAbsoluteRotation(true);
		C->SetUsingAbsoluteScale(true);
		C->SetupAttachment(GetCapsuleComponent());
		C->RegisterComponent();
		return C;
	};
	auto GlowAll = [](UStaticMeshComponent* C, UMaterialInterface* Material)
	{
		for (int32 i = 0; i < FMath::Max(1, C->GetNumMaterials()); ++i)
		{
			C->SetMaterial(i, Material);
		}
	};

	// The gun: a small emitter that floats beside the robot and points where it aims.
	UStaticMesh* OrbMesh = Spark::KitMesh(TEXT("gun_orb"));
	GunOrb = Make(OrbMesh ? OrbMesh : Spark::Shape(TEXT("Sphere")));
	GunOrb->SetLightingChannels(false, true, false);
	if (OrbMesh)
	{
		if (GlowMid && GunOrb->GetMaterialSlotNames().Contains(FName("Emissive_Core")))
		{
			GunOrb->SetMaterialByName(FName("Emissive_Core"), GlowMid);
		}
	}
	else if (GlowMid)
	{
		GunOrb->SetMaterial(0, GlowMid);
	}

	// The blade: a crescent of light that exists only while it cuts.
	UStaticMesh* ArcMesh = Spark::KitMesh(TEXT("blade_arc"));
	BladeArc = Make(ArcMesh ? ArcMesh : Spark::Shape(TEXT("Cube")));
	BladeMid = Glow ? UMaterialInstanceDynamic::Create(Glow, this) : nullptr;
	if (BladeMid)
	{
		GlowAll(BladeArc, BladeMid);
	}
	BladeArc->SetVisibility(false);

	// One beam of light serves as the grapple's tether and the lance's flash.
	BeamMesh = Make(Spark::Shape(TEXT("Cube")));
	BeamMid = Glow ? UMaterialInstanceDynamic::Create(Glow, this) : nullptr;
	if (BeamMid)
	{
		BeamMesh->SetMaterial(0, BeamMid);
	}
	BeamMesh->SetVisibility(false);

	// Afterimages: copies of the body, made of light, left behind by anything fast.
	UStaticMesh* BodyMesh = Spark::KitMesh(TEXT("robot_body"));
	for (int32 i = 0; i < 7; ++i)
	{
		UStaticMeshComponent* G = Make(BodyMesh ? BodyMesh : Spark::Shape(TEXT("Sphere")));
		UMaterialInstanceDynamic* Mid = Glow ? UMaterialInstanceDynamic::Create(Glow, this) : nullptr;
		if (Mid)
		{
			GlowAll(G, Mid);
		}
		G->SetVisibility(false);
		Ghosts.Add(G);
		GhostMids.Add(Mid);
		GhostAge.Add(10.0f);
	}

	MuzzleLight = NewObject<UPointLightComponent>(this);
	MuzzleLight->SetMobility(EComponentMobility::Movable);
	MuzzleLight->SetIntensityUnits(ELightUnits::Candelas);
	MuzzleLight->SetIntensity(0.0f);
	MuzzleLight->SetAttenuationRadius(1500.0f);
	MuzzleLight->SetCastShadows(false);
	MuzzleLight->SetUsingAbsoluteLocation(true);
	MuzzleLight->SetupAttachment(GetCapsuleComponent());
	MuzzleLight->RegisterComponent();

	bAllWeapons = FParse::Param(FCommandLine::Get(), TEXT("allweapons"));
	RefreshStats();
	Health = MaxHealth;
	float StartEnergy = 0.0f;
	if (FParse::Value(FCommandLine::Get(), TEXT("energy="), StartEnergy))
	{
		Energy = FMath::Clamp(StartEnergy, 0.0f, static_cast<float>(Stats.MaxEnergy));
	}
}

// ---------------------------------------------------------------------------------------------
// The build: what the robot has bolted on decides what it can do

void ASparkCharacter::RefreshStats()
{
	const FSparkProfile& Profile = FSparkProfile::Get();
	Stats = Profile.Stats();
	StatsRevision = Profile.Revision;
	if (bAllWeapons)
	{
		// Test runs: everything on, whatever the watts say.
		Stats.Abilities = 0xFFFFFFFF;
		Stats.MaxHealth = FMath::Max(Stats.MaxHealth, 5);
		Stats.MaxEnergy = 3;
		Stats.AirJumps = FMath::Max(Stats.AirJumps, 1);
	}
	int32 BotHealth = 0;
	if (FParse::Value(FCommandLine::Get(), TEXT("bothp="), BotHealth) && BotHealth > 0)
	{
		Stats.MaxHealth = BotHealth;
	}
	MaxHealth = Stats.MaxHealth;
	Health = FMath::Min(Health, MaxHealth);
	WeaponsOwned = 1 | (Stats.Has(ESparkAbility::Scatter) ? 2 : 0) | (Stats.Has(ESparkAbility::Lance) ? 4 : 0);
	if ((WeaponsOwned & (1 << Weapon)) == 0)
	{
		Weapon = 0;
	}
	Energy = FMath::Min(Energy, static_cast<float>(Stats.MaxEnergy));
	if (Body)
	{
		RebuildAugments();
	}
}

void ASparkCharacter::AddLumen(int32 Amount)
{
	LumenRun += Amount;
	FSparkProfile::Get().AddLumen(Amount);
	FSparkEvents::Send(ESparkEvent::LumenGained, static_cast<float>(Amount), GetActorLocation());
}

// ---------------------------------------------------------------------------------------------
// Health, energy, score

void ASparkCharacter::Hurt(int32 Damage, const FVector& From)
{
	if (bDead || bFinished || HurtTime > 0.0f || IsStriking())
	{
		return;
	}
	if (Stats.bMirror && MirrorCooldown <= 0.0f)
	{
		// The mirror plate: this one goes back where it came from.
		MirrorCooldown = 5.0f;
		HurtTime = 0.35f;
		Flash = 1.0f;
		if (ASparkLevel* Level = ASparkLevel::Get(this))
		{
			const FVector Back = FVector(From.X - GetActorLocation().X, 0.0f, From.Z - GetActorLocation().Z).GetSafeNormal();
			Level->FireShot(GetActorLocation() + Back * 50.0f, Back.IsNearlyZero() ? FVector(Facing, 0, 0) : Back, 2600.0f, 3.0f, Polarity, true, 1.0f, false, 1.6f);
		}
		FSparkEvents::Send(ESparkEvent::MirrorFlash, 0.0f, GetActorLocation());
		return;
	}
	Health -= Damage;
	++HitsTaken;
	SinceHurt = 0.0f;
	HurtTime = 0.8f;
	Combo = 0;
	ComboTimer = 0.0f;
	Trauma = FMath::Max(Trauma, 0.75f);
	Flash = 1.0f;
	LanceCharge = 0.0f;
	if (bGrappling)
	{
		EndGrapple(false);
	}
	if (ASparkFx* Fx = ASparkFx::Get(this))
	{
		Fx->Burst(GetActorLocation(), 50, 200.0f, 1300.0f, 0.5f, 6.0f, FLinearColor(1.0f, 0.2f, 0.1f) * 30.0f, -700.0f);
	}
	FSparkEvents::Send(ESparkEvent::PlayerHurt, static_cast<float>(FMath::Max(Health, 0)), GetActorLocation());
	if (Health <= 0)
	{
		Die(TEXT("hits"));
		return;
	}
	// Thrown back, away from what hit it.
	UCharacterMovementComponent* Move = GetCharacterMovement();
	FVector Away(GetActorLocation().X - From.X, 0.0f, 0.0f);
	Away.X = FMath::Abs(Away.X) < 5.0f ? -Facing : FMath::Sign(Away.X);
	bDashing = false;
	bSliding = false;
	Move->SetMovementMode(MOVE_Falling);
	Move->Velocity = FVector(Away.X * 540.0f, 0.0f, GetActorLocation().Z >= From.Z - 20.0f ? 620.0f : 200.0f);
}

void ASparkCharacter::Heal(int32 Amount)
{
	Health = FMath::Min(MaxHealth, Health + Amount);
	Flash = 1.0f;
	FSparkEvents::Send(ESparkEvent::HealthPickup, static_cast<float>(Health), GetActorLocation());
}

void ASparkCharacter::AddEnergy(float Amount)
{
	const int32 Before = FMath::FloorToInt(Energy);
	Energy = FMath::Min(static_cast<float>(Stats.MaxEnergy), Energy + Amount * Stats.EnergyGain);
	if (FMath::FloorToInt(Energy) > Before)
	{
		FSparkEvents::Send(ESparkEvent::EnergyFull, static_cast<float>(FMath::FloorToInt(Energy)));
	}
}

void ASparkCharacter::GiveWeapon(int32 NewWeapon)
{
	FSparkProfile::Get().Grant(NewWeapon == 1 ? FName("emit_scatter") : FName("emit_lance"));
	RefreshStats();
	if ((WeaponsOwned & (1 << NewWeapon)) != 0)
	{
		Weapon = NewWeapon;
	}
	LanceCharge = 0.0f;
	Flash = 1.0f;
	FSparkEvents::Send(ESparkEvent::WeaponPickup, static_cast<float>(NewWeapon), GetActorLocation());
}

void ASparkCharacter::SelectWeapon(int32 NewWeapon)
{
	if (NewWeapon != Weapon && (WeaponsOwned & (1 << NewWeapon)) != 0)
	{
		Weapon = NewWeapon;
		LanceCharge = 0.0f;
		FSparkEvents::Send(ESparkEvent::WeaponSwitch, static_cast<float>(NewWeapon));
	}
}

void ASparkCharacter::StompBounce(bool bKilled)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->SetMovementMode(MOVE_Falling);
	Move->Velocity.Z = Kit::StompSpeed;
	Squash = -0.45f;
	AirJumps = Stats.AirJumps;
	bDashAvailable = true;
	Trauma = FMath::Max(Trauma, 0.35f);
	FSparkEvents::Send(ESparkEvent::Stomp, bKilled ? 1.0f : 0.0f, GetActorLocation());
}

// ---------------------------------------------------------------------------------------------
// Aim: the mouse pointer on the gameplay plane, or the right stick

void ASparkCharacter::UpdateAim(float DeltaTime)
{
	const FVector P = GetActorLocation();
	AimFace = FMath::Max(0.0f, AimFace - DeltaTime);
	if (bAutopilot)
	{
		return;
	}
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (PC && !bCursorReady && !bHub)
	{
		// A crosshair pointer that stays inside the window and keeps moving while buttons are held.
		bCursorReady = true;
		PC->bShowMouseCursor = true;
		PC->CurrentMouseCursor = EMouseCursor::Crosshairs;
		FInputModeGameAndUI Mode;
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::LockAlways);
		Mode.SetHideCursorDuringCapture(false);
		PC->SetInputMode(Mode);
	}
	if (AimStick.SizeSquared() > 0.16f)
	{
		bGamepadAim = true;
		bMouseAim = false;
		AimDir = FVector(AimStick.X, 0.0f, AimStick.Y).GetSafeNormal();
		AimPoint = P + AimDir * 430.0f;
		return;
	}
	float MouseX = 0.0f;
	float MouseY = 0.0f;
	if (PC && PC->GetMousePosition(MouseX, MouseY))
	{
		const FVector2D Now(MouseX, MouseY);
		if (LastMouse.X >= 0.0f && FVector2D::DistSquared(Now, LastMouse) > 4.0f)
		{
			bMouseAim = true;
			bGamepadAim = false;
		}
		LastMouse = Now;
		FVector Origin;
		FVector Direction;
		if (bMouseAim && PC->DeprojectScreenPositionToWorld(MouseX, MouseY, Origin, Direction) && FMath::Abs(Direction.Y) > 1.e-4f)
		{
			// Where the pointer's ray meets the plane the robot lives on.
			const FVector Hit = Origin + Direction * ((P.Y - Origin.Y) / Direction.Y);
			AimPoint = FVector(Hit.X, P.Y, Hit.Z);
			const FVector To(Hit.X - P.X, 0.0f, Hit.Z - P.Z);
			if (To.SizeSquared() > 900.0f)
			{
				AimDir = To.GetSafeNormal();
			}
			return;
		}
	}
	// No pointer in play: aim where the stick pushes, or where the robot faces.
	const FVector Push(MoveInput.X, 0.0f, MoveInput.Y);
	if (Push.SizeSquared() > 0.3f)
	{
		const float Angle = FMath::RoundToFloat(FMath::Atan2(Push.Z, Push.X) / (PI / 4.0f)) * (PI / 4.0f);
		AimDir = FVector(FMath::Cos(Angle), 0.0f, FMath::Sin(Angle));
	}
	else
	{
		AimDir = FVector(Facing, 0.0f, 0.0f);
	}
	AimPoint = P + AimDir * 430.0f;
}

// ---------------------------------------------------------------------------------------------
// Guns

void ASparkCharacter::FireWeapon()
{
	ASparkLevel* Level = ASparkLevel::Get(this);
	if (!Level)
	{
		return;
	}
	UCharacterMovementComponent* Move = GetCharacterMovement();
	const FVector P = GetActorLocation();
	const FVector Muzzle = P + AimDir * 66.0f + FVector(0, 0, 6.0f);
	const float Angle = FMath::Atan2(AimDir.Z, AimDir.X);
	auto Along = [](float A) { return FVector(FMath::Cos(A), 0.0f, FMath::Sin(A)); };
	ASparkFx* Fx = ASparkFx::Get(this);
	AimFace = 0.4f;
	MuzzleFlash = 1.0f;

	if (Weapon == 0)
	{
		Level->FireShot(Muzzle, Along(Angle + FMath::FRandRange(-0.008f, 0.008f)), Kit::PulseSpeed, Stats.BoltDamage, Polarity, true, 0.7f, false, 1.0f, Stats.bPierce ? 1 : 0);
		FireCooldown = Kit::PulseInterval / Stats.FireRate;
		Recoil = 0.6f;
		Trauma = FMath::Max(Trauma, 0.1f);
	}
	else if (Weapon == 1)
	{
		for (int32 i = 0; i < Stats.ScatterPellets; ++i)
		{
			const float Off = FMath::Lerp(-Kit::ScatterSpread, Kit::ScatterSpread, i / static_cast<float>(Stats.ScatterPellets - 1)) + FMath::FRandRange(-0.03f, 0.03f);
			Level->FireShot(Muzzle, Along(Angle + Off), FMath::FRandRange(3600.0f, 4300.0f), Stats.BoltDamage, Polarity, true, 0.27f, false, 1.25f);
		}
		FireCooldown = Kit::ScatterInterval / Stats.FireRate;
		Recoil = 1.0f;
		Trauma = FMath::Max(Trauma, 0.38f);
		// The kick: in the air it is a push the other way.
		if (Move->IsMovingOnGround())
		{
			Move->Velocity.X -= AimDir.X * 240.0f;
		}
		else
		{
			Move->Velocity -= AimDir * Kit::ScatterKick;
			Move->Velocity.Z = FMath::Min(Move->Velocity.Z, 1300.0f);
		}
		if (Fx)
		{
			Fx->Burst(Muzzle, 22, 200.0f, 1500.0f, 0.25f, 5.0f, GlowColor * 30.0f, 0.0f, AimDir * 900.0f);
		}
	}
	else
	{
		const float Charge = LanceCharge;
		const FVector End = Level->LanceBeam(Muzzle, AimDir, (3.0f + 7.0f * Charge) * Stats.BoltDamage, Polarity, this);
		BeamShow = 0.17f;
		BeamFrom = Muzzle;
		BeamTo = End;
		BeamWidth = 0.14f + 0.3f * Charge;
		FireCooldown = 0.32f;
		Recoil = 1.0f;
		Punch = 1.0f;
		MuzzleFlash = 2.5f;
		Trauma = FMath::Max(Trauma, 0.45f + 0.4f * Charge);
		Move->Velocity -= AimDir * (Move->IsMovingOnGround() ? 200.0f : 300.0f + 420.0f * Charge);
	}
	FSparkEvents::Send(ESparkEvent::Shot, static_cast<float>(Weapon), AimDir);
}

void ASparkCharacter::UpdateWeapons(float DeltaTime)
{
	FireCooldown = FMath::Max(0.0f, FireCooldown - DeltaTime);
	Recoil = FMath::FInterpTo(Recoil, 0.0f, DeltaTime, 14.0f);
	MuzzleFlash = FMath::Max(0.0f, MuzzleFlash - DeltaTime * 12.0f);
	if (bDead || bFinished)
	{
		LanceCharge = 0.0f;
		return;
	}
	const bool bCanFire = !bDashing && !bGrappling && BladeTime <= 0.0f;
	if (Weapon == 2)
	{
		// The lance: hold to charge, let go to fire. It goes off by itself when full and held a moment longer.
		if (bFireHeld && bCanFire && FireCooldown <= 0.0f)
		{
			LanceCharge = FMath::Min(1.0f, LanceCharge + DeltaTime / (Kit::LanceChargeTime * Stats.LanceCharge));
			FSparkEvents::Send(ESparkEvent::LanceCharge, LanceCharge);
			AimFace = 0.3f;
			if (ASparkFx* Fx = ASparkFx::Get(this))
			{
				const FVector Muzzle = GetActorLocation() + AimDir * 66.0f;
				const FVector Off(FMath::FRandRange(-1.0f, 1.0f), FMath::FRandRange(-0.3f, 0.3f), FMath::FRandRange(-1.0f, 1.0f));
				Fx->Emit(Muzzle + Off * 110.0f, Off * -420.0f, 0.24f, 4.0f + 4.0f * LanceCharge, GlowColor * 30.0f, 0.0f, 0.0f);
			}
		}
		else if (LanceCharge > 0.0f)
		{
			if (LanceCharge >= 0.22f && bCanFire)
			{
				FireWeapon();
			}
			LanceCharge = 0.0f;
		}
	}
	else if (bFireHeld && bCanFire && FireCooldown <= 0.0f)
	{
		FireWeapon();
	}
}

// ---------------------------------------------------------------------------------------------
// The blade

void ASparkCharacter::StartBlade()
{
	if (bDead || bFinished || bGrappling || !Stats.Has(ESparkAbility::Blade))
	{
		return;
	}
	if (BladeTime > 0.06f)
	{
		bBladeQueued = true;
		return;
	}
	UCharacterMovementComponent* Move = GetCharacterMovement();
	BladeStep = BladeCombo > 0.0f ? (BladeStep % 3) + 1 : 1;
	BladeLength = BladeStep == 3 ? 0.3f : 0.19f;
	BladeTime = BladeLength;
	BladeDir = AimDir;
	bBladeCut = false;
	bBladeQueued = false;
	LanceCharge = 0.0f;
	AimFace = 0.45f;
	Flash = FMath::Max(Flash, 0.5f);
	// A step into the cut; in the air, a lunge.
	const float Lunge = BladeStep == 3 ? 520.0f : 330.0f;
	if (Move->IsMovingOnGround())
	{
		Move->Velocity.X += BladeDir.X * Lunge;
	}
	else if (!bDashing)
	{
		Move->Velocity += BladeDir * Lunge * 0.8f;
	}
	FSparkEvents::Send(ESparkEvent::BladeSwing, static_cast<float>(BladeStep), BladeDir);
}

void ASparkCharacter::UpdateBlade(float DeltaTime)
{
	BladeCombo = FMath::Max(0.0f, BladeCombo - DeltaTime);
	if (BladeTime <= 0.0f)
	{
		return;
	}
	BladeTime -= DeltaTime;
	const float T = 1.0f - FMath::Max(BladeTime, 0.0f) / BladeLength;
	if (!bBladeCut && T >= 0.22f)
	{
		bBladeCut = true;
		if (ASparkLevel* Level = ASparkLevel::Get(this))
		{
			const bool bFinisher = BladeStep == 3;
			int32 Deflected = 0;
			const int32 Cut = Level->BladeCut(GetActorLocation(), BladeDir, (bFinisher ? Kit::BladeRadius + 45.0f : Kit::BladeRadius) * Stats.BladeReach, FMath::Cos(FMath::DegreesToRadians(bFinisher ? 105.0f : 80.0f)), (bFinisher ? 4.0f : 2.0f) * Stats.BladeDamage, this, Deflected);
			UCharacterMovementComponent* Move = GetCharacterMovement();
			if (Cut > 0)
			{
				Trauma = FMath::Max(Trauma, bFinisher ? 0.55f : 0.32f);
				Punch = FMath::Max(Punch, 0.7f);
				bDashAvailable = true;
				// Cutting in the air holds the robot up: this is how a combo stays off the ground.
				if (!Move->IsMovingOnGround())
				{
					Move->Velocity.Z = FMath::Max(Move->Velocity.Z, 440.0f);
					AirJumps = Stats.AirJumps;
				}
				FSparkEvents::Send(ESparkEvent::BladeHit, static_cast<float>(Cut), GetActorLocation() + BladeDir * 120.0f);
			}
			if (Deflected > 0)
			{
				Flash = 1.0f;
				Punch = 1.0f;
				AddEnergy(0.05f * Deflected);
				FSparkEvents::Send(ESparkEvent::Deflect, static_cast<float>(Deflected), GetActorLocation() + BladeDir * 120.0f);
			}
		}
	}
	if (BladeTime <= 0.0f)
	{
		BladeCombo = 0.5f;
		if (bBladeQueued)
		{
			StartBlade();
		}
	}
}

// ---------------------------------------------------------------------------------------------
// The grapple: a tether of light to whatever it hits, and a fast ride there

void ASparkCharacter::StartGrapple()
{
	if (bDead || bFinished || bGrappling || GrappleCooldown > 0.0f || !Stats.Has(ESparkAbility::Grapple))
	{
		return;
	}
	ASparkLevel* Level = ASparkLevel::Get(this);
	if (!Level)
	{
		return;
	}
	const FVector P = GetActorLocation();
	FVector Point;
	bool bEnemy = false;
	FSparkEvents::Send(ESparkEvent::GrappleFire, 0.0f, AimDir);
	if (Level->GrappleTrace(P, AimDir, Kit::GrappleRange, Point, bEnemy))
	{
		bGrappling = true;
		bGrappleEnemy = bEnemy;
		GrapplePoint = Point;
		GrappleTime = 0.0f;
		bDashing = false;
		bSliding = false;
		LanceCharge = 0.0f;
		Flash = FMath::Max(Flash, 0.6f);
		GetCharacterMovement()->SetMovementMode(MOVE_Flying);
		FSparkEvents::Send(ESparkEvent::GrappleLatch, bEnemy ? 1.0f : 0.0f, Point);
		if (ASparkFx* Fx = ASparkFx::Get(this))
		{
			Fx->Burst(Point, 20, 100.0f, 700.0f, 0.35f, 5.0f, GlowColor * 30.0f, 0.0f);
		}
	}
	else
	{
		// Nothing in reach: the tether snaps out and back.
		BeamShow = 0.12f;
		BeamFrom = P;
		BeamTo = P + AimDir * Kit::GrappleRange;
		BeamWidth = 0.03f;
		GrappleCooldown = 0.25f;
	}
}

void ASparkCharacter::EndGrapple(bool bSling)
{
	if (!bGrappling)
	{
		return;
	}
	UCharacterMovementComponent* Move = GetCharacterMovement();
	bGrappling = false;
	Move->SetMovementMode(MOVE_Falling);
	FVector V = Move->Velocity;
	if (bSling)
	{
		// Let go early: keep the speed and add a hop. This is the sling.
		V = V.GetClampedToMaxSize(1750.0f) + FVector(0, 0, 620.0f);
	}
	else if (bGrappleEnemy)
	{
		V = V.GetClampedToMaxSize(1300.0f);
		StrikeTime = 0.22f;
	}
	else
	{
		V = V.GetClampedToMaxSize(1000.0f) * 0.55f;
		V.Z = FMath::Max(V.Z, 400.0f);
	}
	Move->Velocity = V;
	bGrappleEnemy = false;
	bDashAvailable = true;
	AirJumps = Stats.AirJumps;
	GrappleCooldown = 0.45f;
}

void ASparkCharacter::UpdateGrapple(float DeltaTime)
{
	GrappleCooldown = FMath::Max(0.0f, GrappleCooldown - DeltaTime);
	if (!bGrappling)
	{
		return;
	}
	UCharacterMovementComponent* Move = GetCharacterMovement();
	const FVector P = GetActorLocation();
	const FVector To(GrapplePoint.X - P.X, 0.0f, GrapplePoint.Z - P.Z);
	const float Dist = To.Size();
	// Arrived, timed out, or stopped by something in the way.
	if (Dist < (bGrappleEnemy ? 45.0f : 88.0f) || GrappleTime > 0.9f || (GrappleTime > 0.16f && Move->Velocity.Size() < 300.0f))
	{
		EndGrapple(false);
		return;
	}
	GrappleTime += DeltaTime;
	Move->Velocity = To / Dist * FMath::Min(1400.0f + 5200.0f * GrappleTime, Kit::GrappleMaxSpeed);
	if (FMath::Abs(To.X) > 30.0f)
	{
		Facing = FMath::Sign(To.X);
	}
	if (ASparkFx* Fx = ASparkFx::Get(this))
	{
		for (int32 i = 0; i < 5; ++i)
		{
			Fx->Emit(P + To * FMath::FRand() + FVector(0, FMath::FRandRange(-6.0f, 6.0f), FMath::FRandRange(-6.0f, 6.0f)), FVector(0, 0, FMath::FRandRange(-40.0f, 40.0f)), 0.2f, 4.0f, GlowColor * 26.0f, 0.0f);
		}
	}
}

// ---------------------------------------------------------------------------------------------
// Slide, double jump, skills

void ASparkCharacter::StartSlide()
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (!Stats.Has(ESparkAbility::Slide) || bDead || bFinished || bSliding || bDashing || bGrappling || SlideCooldown > 0.0f || !Move->IsMovingOnGround() || FMath::Abs(Move->Velocity.X) < 220.0f)
	{
		return;
	}
	bSliding = true;
	SlideTime = Kit::SlideTime;
	SlideDir = FMath::Sign(Move->Velocity.X);
	Squash = 0.5f;
}

void ASparkCharacter::DoubleJump()
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	--AirJumps;
	Move->Velocity.Z = Kit::DoubleJumpSpeed;
	FlipTime = 0.42f;
	Squash = -0.3f;
	JumpBuffer = 0.0f;
	FSparkEvents::Send(ESparkEvent::DoubleJump);
	if (ASparkFx* Fx = ASparkFx::Get(this))
	{
		// A ring of light underfoot.
		for (int32 i = 0; i < 26; ++i)
		{
			const float A = i * (2.0f * PI / 26.0f);
			Fx->Emit(GetActorLocation() - FVector(0, 0, 30.0f), FVector(FMath::Cos(A) * 520.0f, FMath::Sin(A) * 200.0f, -80.0f), 0.3f, 5.0f, GlowColor * 26.0f, 0.0f, 3.0f);
		}
	}
}

void ASparkCharacter::CastNova()
{
	if (!Stats.Has(ESparkAbility::Nova) || bDead || bFinished || Energy < 1.0f)
	{
		return;
	}
	Energy -= 1.0f;
	const FVector P = GetActorLocation();
	if (ASparkLevel* Level = ASparkLevel::Get(this))
	{
		Level->Blast(P, 560.0f, 5.0f, 0, true, this);
	}
	HurtTime = FMath::Max(HurtTime, 0.5f);
	Trauma = 0.9f;
	Punch = 1.0f;
	Flash = 1.0f;
	MuzzleFlash = 4.0f;
	if (ASparkFx* Fx = ASparkFx::Get(this))
	{
		for (int32 i = 0; i < 200; ++i)
		{
			const float A = FMath::FRandRange(0.0f, 2.0f * PI);
			const FVector Dir(FMath::Cos(A), FMath::FRandRange(-0.15f, 0.15f), FMath::Sin(A));
			Fx->Emit(P + Dir * 40.0f, Dir * FMath::FRandRange(1500.0f, 2300.0f), FMath::FRandRange(0.25f, 0.45f), 9.0f, FMath::Lerp(GlowColor, FLinearColor::White, 0.4f) * 40.0f, 0.0f, 2.2f);
		}
	}
	FSparkEvents::Send(ESparkEvent::Nova, 0.0f, P);
}

void ASparkCharacter::CastOverdrive()
{
	if (!Stats.Has(ESparkAbility::Overdrive) || bDead || bFinished || Energy < 1.0f || OverdriveTime > 0.0f)
	{
		return;
	}
	Energy -= 1.0f;
	OverdriveTime = Kit::OverdriveLength;
	// The world slows; the robot does not.
	UGameplayStatics::SetGlobalTimeDilation(this, Kit::OverdriveWorld);
	CustomTimeDilation = 0.92f / Kit::OverdriveWorld;
	Flash = 1.0f;
	Punch = 1.0f;
	FSparkEvents::Send(ESparkEvent::Overdrive, 1.0f);
}

void ASparkCharacter::EndOverdrive()
{
	if (OverdriveTime > 0.0f || CustomTimeDilation != 1.0f)
	{
		OverdriveTime = 0.0f;
		UGameplayStatics::SetGlobalTimeDilation(this, 1.0f);
		CustomTimeDilation = 1.0f;
		FSparkEvents::Send(ESparkEvent::Overdrive, 0.0f);
	}
}

void ASparkCharacter::CastSwarm()
{
	if (!Stats.Has(ESparkAbility::Swarm) || bDead || bFinished || Energy < 1.0f)
	{
		return;
	}
	ASparkLevel* Level = ASparkLevel::Get(this);
	if (!Level)
	{
		return;
	}
	Energy -= 1.0f;
	const FVector P = GetActorLocation();
	const float Base = FMath::Atan2(AimDir.Z, AimDir.X);
	for (int32 i = 0; i < 12; ++i)
	{
		// They fan out first, then find their own targets.
		const float A = Base + (i - 5.5f) * 0.3f;
		const FVector Dir(FMath::Cos(A), 0.0f, FMath::Sin(A));
		Level->FireShot(P + Dir * 40.0f, Dir, FMath::FRandRange(700.0f, 1100.0f), 2.0f, Polarity, true, 3.0f, true, 1.3f);
	}
	Flash = 1.0f;
	Trauma = FMath::Max(Trauma, 0.4f);
	FSparkEvents::Send(ESparkEvent::Swarm, 0.0f, P);
}

void ASparkCharacter::UpdateSkills(float DeltaTime)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	HurtTime = FMath::Max(0.0f, HurtTime - DeltaTime);
	MirrorCooldown = FMath::Max(0.0f, MirrorCooldown - DeltaTime);
	SinceHurt += DeltaTime;
	if (StatsRevision != FSparkProfile::Get().Revision)
	{
		RefreshStats();
	}
	SlideCooldown = FMath::Max(0.0f, SlideCooldown - DeltaTime);
	FlipTime = FMath::Max(0.0f, FlipTime - DeltaTime);
	if (ComboTimer > 0.0f)
	{
		ComboTimer -= DeltaTime;
		if (ComboTimer <= 0.0f)
		{
			Combo = 0;
		}
	}
	if (OverdriveTime > 0.0f)
	{
		// Counted in real time: the world's clock is not to be trusted right now.
		OverdriveTime -= FApp::GetDeltaTime();
		if (OverdriveTime <= 0.0f || bDead || bFinished)
		{
			OverdriveTime = FMath::Max(OverdriveTime, 0.001f);
			EndOverdrive();
		}
	}
	if (bSliding)
	{
		SlideTime -= DeltaTime;
		if (!Move->IsMovingOnGround() || SlideTime <= 0.0f || bDead)
		{
			// Jumping out of a slide keeps its speed: the long jump.
			bSliding = false;
			SlideCooldown = 0.3f;
		}
		else
		{
			Move->Velocity.X = SlideDir * FMath::Lerp(820.0f, Kit::SlideSpeed, SlideTime / Kit::SlideTime);
			FSparkEvents::Send(ESparkEvent::Slide);
			if (ASparkFx* Fx = ASparkFx::Get(this))
			{
				Fx->Emit(GetActorLocation() + FVector(-SlideDir * 20.0f, FMath::FRandRange(-20.0f, 20.0f), -36.0f), FVector(-SlideDir * FMath::FRandRange(100.0f, 500.0f), 0, FMath::FRandRange(60.0f, 400.0f)), 0.3f, 4.0f, FLinearColor(1.0f, 0.6f, 0.2f) * 24.0f, -900.0f);
			}
		}
	}
	Move->MaxWalkSpeed = bSliding ? Kit::SlideSpeed + 40.0f : 760.0f;
}

// ---------------------------------------------------------------------------------------------
// What all of that looks like

void ASparkCharacter::UpdateCombatVisual(float DeltaTime)
{
	const FVector P = GetActorLocation();
	const bool bShown = !bDead;
	const FLinearColor Hot = FMath::Lerp(GlowColor, FLinearColor::White, 0.45f);

	// Hurt: the robot flickers while it cannot be hit again.
	if (bShown)
	{
		Visual->SetVisibility(!(HurtTime > 0.0f && FMath::Fmod(HurtTime, 0.1f) > 0.05f), true);
		if (bAugFins)
		{
			// The burner pods replaced the bulb's own fins; they stay off.
			if (FinL) { FinL->SetVisibility(false); }
			if (FinR) { FinR->SetVisibility(false); }
		}
	}

	// The gun floats where the robot aims, kicks back when it fires.
	FRotator AimRot = FRotationMatrix::MakeFromX(AimDir).Rotator();
	FVector OrbAt = P + AimDir * (64.0f - 20.0f * Recoil) + FVector(0.0f, 46.0f, 10.0f + FMath::Sin(Clock * 4.0f) * 3.0f);
	if (bHub)
	{
		// On the bench the emitter is docked at the robot's side, idling.
		OrbAt = P + FVector(58.0f, 62.0f, -40.0f + FMath::Sin(Clock * 1.3f) * 2.0f);
		AimRot = FRotator(6.0f + FMath::Sin(Clock * 0.7f) * 3.0f, 24.0f, 0.0f);
	}
	if (OrbWeapon != Weapon)
	{
		// Each emitter is its own piece of hardware.
		OrbWeapon = Weapon;
		const TCHAR* Names[] = { TEXT("gun_orb"), TEXT("aug_emit_scatter"), TEXT("aug_emit_lance") };
		UStaticMesh* OrbMesh = Spark::KitMesh(Names[FMath::Clamp(Weapon, 0, 2)]);
		OrbMesh = OrbMesh ? OrbMesh : Spark::KitMesh(TEXT("gun_orb"));
		if (OrbMesh)
		{
			GunOrb->SetStaticMesh(OrbMesh);
			if (GlowMid && GunOrb->GetMaterialSlotNames().Contains(FName("Emissive_Core")))
			{
				GunOrb->SetMaterialByName(FName("Emissive_Core"), GlowMid);
			}
		}
	}
	GunOrb->SetVisibility(bShown && !bFinished);
	GunOrb->SetWorldLocationAndRotation(OrbAt, AimRot);   // snapped, not eased: the gun is where the hand is
	GunOrb->SetWorldScale3D(FVector(bKitRobot ? (bHub ? 1.15f : 1.5f) : 0.2f) * (1.0f + 0.25f * FMath::Min(MuzzleFlash, 1.0f) + 0.3f * LanceCharge));
	MuzzleLight->SetWorldLocation(P + AimDir * 90.0f + FVector(0, 120.0f, 0));
	MuzzleLight->SetLightColor(Hot);
	MuzzleLight->SetIntensity(bShown ? 420.0f * MuzzleFlash + 260.0f * LanceCharge + (BladeTime > 0.0f ? 500.0f : 0.0f) : 0.0f);

	// Tether or lance beam.
	if (bGrappling && bShown)
	{
		BeamFrom = P;
		BeamTo = GrapplePoint;
		BeamWidth = 0.035f;
		BeamShow = FMath::Max(BeamShow, 0.02f);
	}
	if (BeamShow > 0.0f && bShown)
	{
		const FVector Span = BeamTo - BeamFrom;
		const float Fade = bGrappling ? 1.0f : FMath::Clamp(BeamShow / 0.17f, 0.0f, 1.0f);
		BeamMesh->SetVisibility(true);
		BeamMesh->SetWorldLocationAndRotation((BeamFrom + BeamTo) * 0.5f + FVector(0, 24.0f, 0), FRotationMatrix::MakeFromX(Span).Rotator());
		BeamMesh->SetWorldScale3D(FVector(Span.Size() / 100.0f, BeamWidth * Fade, BeamWidth * Fade));
		if (BeamMid)
		{
			BeamMid->SetVectorParameterValue(TEXT("Color"), Hot);
			BeamMid->SetScalarParameterValue(TEXT("Intensity"), bGrappling ? 26.0f : 60.0f * Fade);
		}
		BeamShow -= DeltaTime;
	}
	else
	{
		BeamMesh->SetVisibility(false);
	}

	// The blade: a crescent that sweeps through the cut and is gone.
	if (BladeTime > 0.0f && bShown)
	{
		const float T = 1.0f - BladeTime / BladeLength;
		const float Ease = 1.0f - FMath::Square(1.0f - T);
		const float Side = (BladeStep % 2 == 1) ? 1.0f : -1.0f;
		const float Sweep = FMath::Lerp(-58.0f, 58.0f, Ease) * Side;
		const float Size = (BladeStep == 3 ? 1.36f : 1.08f) * (0.8f + 0.3f * Ease);
		const float AimDeg = FMath::RadiansToDegrees(FMath::Atan2(BladeDir.Z, BladeDir.X));
		BladeArc->SetVisibility(true);
		BladeArc->SetWorldLocationAndRotation(P + FVector(0, 34.0f, 0), FRotator(AimDeg + Sweep * 0.45f, 0.0f, 0.0f));
		BladeArc->SetWorldScale3D(Spark::KitMesh(TEXT("blade_arc")) ? FVector(Size, 1.0f, Size * (Side > 0.0f ? 1.0f : -1.0f)) : FVector(2.6f * Size, 0.03f, 0.2f));
		if (BladeMid)
		{
			BladeMid->SetVectorParameterValue(TEXT("Color"), Hot);
			BladeMid->SetScalarParameterValue(TEXT("Intensity"), 55.0f * FMath::Pow(1.0f - T, 1.4f) + 4.0f);
		}
		if (ASparkFx* Fx = ASparkFx::Get(this))
		{
			// Sparks thrown off the edge.
			for (int32 i = 0; i < 6; ++i)
			{
				const float A = FMath::DegreesToRadians(AimDeg + Sweep + FMath::FRandRange(-22.0f, 22.0f));
				const FVector Dir(FMath::Cos(A), 0.0f, FMath::Sin(A));
				Fx->Emit(P + Dir * FMath::FRandRange(120.0f, 190.0f) * Size + FVector(0, 30.0f, 0), Dir * FMath::FRandRange(200.0f, 900.0f), 0.22f, 5.0f, Hot * 34.0f, 0.0f, 3.0f);
			}
		}
	}
	else
	{
		BladeArc->SetVisibility(false);
	}

	// Afterimages behind anything fast.
	GhostClock -= DeltaTime;
	const bool bFast = bShown && (bDashing || bGrappling || bSliding || FlipTime > 0.0f || OverdriveTime > 0.0f || BladeTime > 0.0f);
	if (bFast && GhostClock <= 0.0f && Ghosts.Num() > 0 && Body)
	{
		GhostClock = 0.034f;
		Ghosts[NextGhost]->SetWorldTransform(Body->GetComponentTransform());
		Ghosts[NextGhost]->SetVisibility(true);
		GhostAge[NextGhost] = 0.0f;
		NextGhost = (NextGhost + 1) % Ghosts.Num();
	}
	for (int32 i = 0; i < Ghosts.Num(); ++i)
	{
		if (GhostAge[i] < Kit::GhostLife)
		{
			GhostAge[i] += DeltaTime;
			const float Left = FMath::Max(0.0f, 1.0f - GhostAge[i] / Kit::GhostLife);
			if (GhostMids[i])
			{
				GhostMids[i]->SetVectorParameterValue(TEXT("Color"), GlowColor);
				GhostMids[i]->SetScalarParameterValue(TEXT("Intensity"), 5.0f * Left * Left);
			}
			if (GhostAge[i] >= Kit::GhostLife)
			{
				Ghosts[i]->SetVisibility(false);
			}
		}
	}
}

// ---------------------------------------------------------------------------------------------
// Input

void ASparkCharacter::OnFire(const FInputActionValue& Value)
{
	bFireHeld = true;
	// The first shot leaves the instant the button goes down, not on the next tick of the fire clock.
	if (!bDead && !bFinished && Weapon != 2 && FireCooldown <= 0.03f && !bDashing && !bGrappling && BladeTime <= 0.0f)
	{
		UpdateAim(0.0f);
		FireCooldown = 0.0f;
		FireWeapon();
	}
}
void ASparkCharacter::OnFireDone(const FInputActionValue& Value) { bFireHeld = false; }
void ASparkCharacter::OnBlade(const FInputActionValue& Value) { StartBlade(); }
void ASparkCharacter::OnGrapple(const FInputActionValue& Value) { StartGrapple(); }
void ASparkCharacter::OnNova(const FInputActionValue& Value) { CastNova(); }
void ASparkCharacter::OnOverdrive(const FInputActionValue& Value) { CastOverdrive(); }
void ASparkCharacter::OnSwarm(const FInputActionValue& Value) { CastSwarm(); }
void ASparkCharacter::OnSlide(const FInputActionValue& Value) { StartSlide(); }
void ASparkCharacter::OnAimStick(const FInputActionValue& Value) { AimStick = Value.Get<FVector2D>(); }
void ASparkCharacter::OnAimStickDone(const FInputActionValue& Value) { AimStick = FVector2D::ZeroVector; }
void ASparkCharacter::OnWeapon1(const FInputActionValue& Value) { SelectWeapon(0); }
void ASparkCharacter::OnWeapon2(const FInputActionValue& Value) { SelectWeapon(1); }
void ASparkCharacter::OnWeapon3(const FInputActionValue& Value) { SelectWeapon(2); }

void ASparkCharacter::OnWeaponNext(const FInputActionValue& Value)
{
	const int32 Step = Value.Get<float>() < 0.0f ? 2 : 1;
	for (int32 i = 1; i <= 3; ++i)
	{
		const int32 Next = (Weapon + Step * i) % 3;
		if ((WeaponsOwned & (1 << Next)) != 0)
		{
			SelectWeapon(Next);
			return;
		}
	}
}

// ---------------------------------------------------------------------------------------------
// The autopilot in a fight. Returns true while it is fighting for its life in an arena or with the
// boss (it then moves by its own rules); false when it only shoots things on the way.

bool ASparkCharacter::TickBot(ASparkLevel* Level, float DeltaTime)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	const FVector P = GetActorLocation();
	const bool bGrounded = Move->IsMovingOnGround();
	BotBladeClock -= DeltaTime;

	// Color first: become whatever is about to hit.
	ESparkPolarity Incoming;
	// It sees a bolt late and cannot flip colors again right away: a hard-pressed player, not a perfect one.
	const bool bBolt = Level->BoltNear(P, 150.0f, Incoming);
	BotSwitchClock -= DeltaTime;
	// Nobody concentrates for a whole level: every few seconds its guard drops for a moment
	// (longer and more often the further it has come, where a real player is busiest).
	static const float LapseOf[] = { 0.0f, 1.5f, 1.9f, 1.2f };   // seconds out of every 4.2, per level (tuned so each run shows a fight, not a walkover)
	const float Tired = LapseOf[FMath::Clamp(Spark::LevelIndex, 0, 3)];
	const bool bLapse = Tired > 0.0f && !Level->IsSurgeActive() && !Level->IsChaseActive() && FMath::Fmod(Clock, 4.2f) < Tired;
	if (bBolt && Incoming != Polarity && BotSwitchClock <= 0.0f && !bLapse)
	{
		// Quick, not perfect: it reads a bolt's color late, and cannot flicker between the two.
		SwitchPolarity();
		BotSwitchClock = 0.8f;
	}

	// What to shoot: the nearest thing that can be hit, a barrel with company, or a wall in the way.
	FVector Target = P + FVector(AutoDir * 400.0f, 0.0f, 0.0f);
	bool bShield = false;
	ESparkPolarity ShieldColor = ESparkPolarity::Cyan;
	float TargetHealth = 0.0f;
	// It only fights what it can see on screen, like anyone would.
	bool bTarget = Level->NearestTarget(P + FVector(0, 0, 8.0f), 980.0f, Target, bShield, ShieldColor, TargetHealth);
	bool bSoft = false;
	FVector BarrelAt;
	if (Level->BarrelWorthShooting(P, 980.0f, BarrelAt))
	{
		Target = BarrelAt;
		bTarget = true;
		bShield = false;
		bSoft = true;
	}
	const int32 CellX = FMath::FloorToInt(P.X / Spark::Cell);
	const int32 CellY = FMath::FloorToInt(P.Z / Spark::Cell);
	const int32 Step = AutoDir > 0.0f ? 1 : -1;
	FVector SocketAt;
	if (!bTarget && Level->UnlitSocket(P, 1000.0f, SocketAt))
	{
		Target = SocketAt;
		bTarget = true;
		bSoft = true;
	}
	if (!bTarget && (Level->Cell(CellX + Step, CellY) == '+' || Level->Cell(CellX + 2 * Step, CellY) == '+' || Level->Cell(CellX + 3 * Step, CellY) == '+'))
	{
		bTarget = true;
		bSoft = true;
	}

	bFireHeld = false;
	const float Dist = FVector::Dist(FVector(Target.X, 0, Target.Z), FVector(P.X, 0, P.Z));
	if (bTarget)
	{
		// A hand on a mouse, not a turret: the aim swings to the target and wavers a little.
		const float Wanted = FMath::Atan2(Target.Z - P.Z, Target.X - P.X) + 0.05f * FMath::Sin(Clock * 7.3f) + 0.03f * FMath::Sin(Clock * 17.0f);
		const float Off = FMath::FindDeltaAngleRadians(BotAim, Wanted);
		BotAim += FMath::Clamp(Off, -7.5f * DeltaTime, 7.5f * DeltaTime);
		AimDir = FVector(FMath::Cos(BotAim), 0.0f, FMath::Sin(BotAim));
		AimPoint = Target;
		const bool bOnTarget = FMath::Abs(FMath::FindDeltaAngleRadians(BotAim, Wanted)) < 0.22f;
		if (bShield && ShieldColor == Polarity && !bBolt)
		{
			SwitchPolarity();
		}
		// The right gun for the job.
		int32 Want = 0;
		if ((WeaponsOwned & 2) != 0 && Dist < 440.0f)
		{
			Want = 1;
		}
		else if ((WeaponsOwned & 4) != 0 && TargetHealth >= 6.0f && Dist > 480.0f)
		{
			Want = 2;
		}
		if (Want != Weapon && LanceCharge <= 0.0f)
		{
			SelectWeapon(Want);
		}
		bFireHeld = bOnTarget && (Weapon == 2 ? LanceCharge < 0.97f : true);
		// Close enough to cut.
		if (!bSoft && Dist < 190.0f && BotBladeClock <= 0.0f)
		{
			StartBlade();
			BotBladeClock = 0.24f;
		}
	}
	else
	{
		AimDir = FVector(AutoDir, 0.0f, 0.0f);
		BotAim = AutoDir > 0.0f ? 0.0f : PI;
	}
	// Bolts about to land that cannot be swallowed: send them back.
	if (BotBladeClock <= 0.0f && bBolt && !bLapse && Level->CountShots(P, 200.0f) >= 3)
	{
		StartBlade();
		BotBladeClock = 0.3f;
	}

	// Skills.
	const int32 Close = Level->CountEnemies(P, 470.0f);
	const int32 Storm = Level->CountShots(P, 340.0f);
	if (bLapse)
	{
		// (nothing clever while the guard is down)
	}
	else if (Energy >= 1.0f && (Close >= 3 || Storm >= 8 || (Health <= 2 && (Close >= 1 || Storm >= 3))))
	{
		CastNova();
	}
	else if (Energy >= 2.0f && Level->CountEnemies(P, 1400.0f) >= 5)
	{
		CastSwarm();
	}
	else if (Energy >= 2.0f && OverdriveTime <= 0.0f && Level->CountShots(P, 800.0f) >= (Level->IsBossActive() ? 13 : 20))
	{
		CastOverdrive();
	}
	// Above a knot of them with the dash ready: come down like a hammer.
	// (Never with something rising or grinding after it: down is where that is.)
	if (!Level->IsSurgeActive() && !Level->IsChaseActive()
		&& !bGrounded && bDashAvailable && !bDashing && DashCooldown <= 0.0f && Move->Velocity.Z < 200.0f && Level->CountEnemies(P - FVector(0, 0, 280.0f), 260.0f) >= 2 && Level->CountEnemies(P, 130.0f) == 0)
	{
		const FVector2D Keep = MoveInput;
		MoveInput = FVector2D(0.0f, -1.0f);
		StartDash();
		MoveInput = Keep;
	}

	// In an arena or a boss fight: never stand still.
	FBox Arena;
	bool bFight = Level->GetActiveArena(Arena);
	if (!bFight && Level->IsBossActive())
	{
		bFight = true;
		Arena = FBox(Level->GetBossPos() - FVector(1250.0f, 500.0f, 1500.0f), Level->GetBossPos() + FVector(1250.0f, 500.0f, 600.0f));
	}
	if (!bFight)
	{
		if (bBotFighting)
		{
			// The fight is over: carry on the way the level was going.
			bBotFighting = false;
			AutoDir = BotSavedDir;
		}
		return false;
	}
	if (!bBotFighting)
	{
		bBotFighting = true;
		BotSavedDir = AutoDir;
	}
	BotMoveClock -= DeltaTime;
	if (BotMoveClock <= 0.0f || FMath::Abs(P.X - BotGoalX) < 70.0f)
	{
		BotMoveClock = FMath::FRandRange(0.6f, 1.4f);
		// A brawler: go where the enemies are and work around them at close range. With nothing in sight, roam.
		BotGoalX = FMath::FRandRange(Arena.Min.X + 230.0f, Arena.Max.X - 230.0f);
		if (bTarget && !bSoft)
		{
			BotGoalX = FMath::Clamp(Target.X + FMath::FRandRange(-420.0f, 420.0f), Arena.Min.X + 230.0f, Arena.Max.X - 230.0f);
		}
	}
	AutoDir = BotGoalX >= P.X ? 1.0f : -1.0f;
	MoveInput = FVector2D(AutoDir, 0.0f);
	BotJumpClock -= DeltaTime;
	if (bGrounded && BotJumpClock <= 0.0f)
	{
		JumpBuffer = 0.13f;
		BotJumpClock = FMath::FRandRange(0.45f, 1.1f);
	}
	else if (!bGrounded && AirJumps > 0 && Move->Velocity.Z < 60.0f && Move->Velocity.Z > -500.0f && (Storm >= 2 || BotJumpClock < 0.3f))
	{
		JumpBuffer = 0.13f;
	}
	// A wall or a closed gate in the way: turn around.
	const TCHAR Ahead = Level->Cell(CellX + (AutoDir > 0.0f ? 1 : -1), CellY);
	if (Ahead == '#' || Ahead == '{')
	{
		BotMoveClock = 0.0f;
	}
	// Through anything in line as a beam; without a dash, a slide-kick along the floor.
	FVector EnemyAt;
	if (Level->EnemyAhead(P, AutoDir, 290.0f, EnemyAt))
	{
		if (bDashAvailable && !bDashing && DashCooldown <= 0.0f)
		{
			const FVector2D Keep = MoveInput;
			MoveInput = FVector2D(AutoDir, 0.0f);
			StartDash();
			MoveInput = Keep;
		}
		else if (bGrounded)
		{
			StartSlide();
		}
	}
	bJumpHeld = false;
	StuckTime = 0.0f;
	return true;
}
