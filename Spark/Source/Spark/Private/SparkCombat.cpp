// The fight: enemies with health, every bolt in the air, blasts, barrels, breakable walls, debris,
// arenas that lock until their waves are dead, and the boss. Built from the same text map as the
// rest (legend in SparkLevel.h).

#include "SparkLevel.h"
#include "SparkProfile.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "SparkCharacter.h"
#include "SparkEvents.h"
#include "SparkFx.h"

namespace Fight
{
	// Units: cm, seconds, hit points (a pulse bolt does 1).
	constexpr int32 ShotPool = 900;
	constexpr int32 DebrisPool = 170;
	constexpr float EnemyScale = 1.34f;        // drawn a third larger than modeled, like the robot
	constexpr float MiteWheel = 40.0f;
	constexpr float MiteSpeed = 260.0f;
	constexpr float MiteCharge = 660.0f;
	constexpr float HunterSpeed = 370.0f;
	constexpr float SwarmerSpeed = 690.0f;
	constexpr float BomberSpeed = 350.0f;
	constexpr float BruteSpeed = 120.0f;
	constexpr float Sight = 1700.0f;
	constexpr float BoltSpeed = 650.0f;
	constexpr float StormBoltSpeed = 430.0f;
	constexpr float StrikeDamage = 3.0f;       // a dash, slide or stomp
	constexpr float BossHealth = 340.0f;
	constexpr float BossRadius = 150.0f;

	const FLinearColor Red(1.0f, 0.1f, 0.05f);
	const FLinearColor Ember(1.0f, 0.42f, 0.1f);
	const FLinearColor Smoke(0.02f, 0.02f, 0.025f);

	struct FKind { float Health; FVector Half; float CenterZ; float Energy; int32 Score; };
	const FKind& Of(int32 Kind)
	{
		static const FKind Kinds[] = {
			/* Mite    */ { 3.0f, FVector(44.0f, 200.0f, 42.0f), 8.0f, 0.2f, 100 },
			/* Sentry  */ { 4.0f, FVector(44.0f, 200.0f, 40.0f), 0.0f, 0.22f, 150 },
			/* Hunter  */ { 4.0f, FVector(44.0f, 200.0f, 40.0f), 0.0f, 0.22f, 150 },
			/* Turret  */ { 8.0f, FVector(50.0f, 200.0f, 48.0f), 48.0f, 0.3f, 250 },
			/* Storm   */ { 16.0f, FVector(70.0f, 200.0f, 68.0f), 68.0f, 0.5f, 500 },
			/* Swarmer */ { 1.0f, FVector(30.0f, 200.0f, 28.0f), 0.0f, 0.09f, 50 },
			/* Bomber  */ { 2.0f, FVector(46.0f, 200.0f, 46.0f), 0.0f, 0.2f, 120 },
			/* Brute   */ { 26.0f, FVector(92.0f, 200.0f, 118.0f), 118.0f, 0.8f, 1000 },
		};
		return Kinds[Kind];
	}

	void SetSlot(USceneComponent* Component, const TCHAR* Slot, UMaterialInterface* Material)
	{
		UStaticMeshComponent* Mesh = Cast<UStaticMeshComponent>(Component);
		if (Mesh && Material && Mesh->GetMaterialSlotNames().Contains(FName(Slot)))
		{
			Mesh->SetMaterialByName(FName(Slot), Material);
		}
	}

	FVector Dir2(float Angle) { return FVector(FMath::Cos(Angle), 0.0f, FMath::Sin(Angle)); }
	float Dist2(const FVector& A, const FVector& B) { return FMath::Sqrt(FMath::Square(A.X - B.X) + FMath::Square(A.Z - B.Z)); }
}

// ---------------------------------------------------------------------------------------------
// Small helpers

bool ASparkLevel::ClearLine(const FVector& From, const FVector& To) const
{
	const float Dist = Fight::Dist2(From, To);
	for (float Along = 40.0f; Along < Dist - 30.0f; Along += 45.0f)
	{
		const FVector At = FMath::Lerp(From, To, Along / Dist);
		const TCHAR C = CellAt(At);
		if (C == '#' || C == '+')
		{
			return false;
		}
	}
	return true;
}

float ASparkLevel::FloorBelow(float X, float Z) const
{
	const int32 CX = FMath::FloorToInt(X / Spark::Cell);
	for (int32 CY = FMath::FloorToInt(Z / Spark::Cell); CY >= 0; --CY)
	{
		if (IsSolidCell(CX, CY - 1) && !IsHull(CX, CY))
		{
			return CY * Spark::Cell;
		}
	}
	return -1.0f;
}

void ASparkLevel::FlashLight(const FVector& At, const FLinearColor& Color, float Candelas, float Radius, float Length)
{
	if (Flashes.Num() == 0)
	{
		return;
	}
	FFlash& F = Flashes[NextFlash];
	NextFlash = (NextFlash + 1) % Flashes.Num();
	F.Time = 0.0f;
	F.Length = Length;
	F.Candelas = Candelas;
	F.Light->SetWorldLocation(At + FVector(0, 160.0f, 0));
	F.Light->SetLightColor(Color);
	F.Light->SetAttenuationRadius(Radius);
	F.Light->SetIntensity(Candelas);
}

void ASparkLevel::SpawnDebris(const FVector& At, int32 Count, float Speed, const FVector& Bias)
{
	for (int32 i = 0; i < Count; ++i)
	{
		const int32 Kind = Random.RandRange(0, DebrisKinds - 1);
		if (Debris[Kind].Num() == 0)
		{
			continue;
		}
		FDebris& D = Debris[Kind][NextDebris[Kind]];
		NextDebris[Kind] = (NextDebris[Kind] + 1) % Debris[Kind].Num();
		D.Pos = At + FVector(Random.FRandRange(-30.0f, 30.0f), Random.FRandRange(-60.0f, 60.0f), Random.FRandRange(-20.0f, 30.0f));
		FVector Dir(Random.FRandRange(-1.0f, 1.0f), Random.FRandRange(-0.25f, 0.45f), Random.FRandRange(-0.3f, 1.0f));
		Dir.Normalize();
		D.Vel = Dir * Random.FRandRange(0.35f, 1.0f) * Speed + Bias;
		D.Spin = FVector(Random.FRandRange(-700.0f, 700.0f), Random.FRandRange(-700.0f, 700.0f), Random.FRandRange(-700.0f, 700.0f));
		D.Rot = FRotator(Random.FRandRange(0.0f, 360.0f), Random.FRandRange(0.0f, 360.0f), 0.0f);
		D.Life = Random.FRandRange(1.6f, 3.0f);
		D.Size = Random.FRandRange(0.8f, 1.7f);
	}
}

void ASparkLevel::DropPickup(int32 Type, const FVector& At)
{
	FPickup* Slot = nullptr;
	for (FPickup& K : Pickups)
	{
		if (K.bDynamic && K.bTaken && K.Type == Type)
		{
			Slot = &K;
			break;
		}
	}
	if (!Slot)
	{
		FPickup K;
		K.Type = Type;
		K.bDynamic = true;
		K.Phase = Random.FRandRange(0.0f, 6.28f);
		const TCHAR* Names[] = { TEXT("pickup_health"), TEXT("pickup_scatter"), TEXT("pickup_lance") };
		K.Mesh = HasKit(Names[Type]) ? AddKit(Names[Type], FTransform(FQuat::Identity, At, FVector(1.5f)), false)
			: AddKit(TEXT("mote_lantern"), FTransform(FQuat::Identity, At, FVector(Type == 0 ? 1.4f : 2.0f)), false);
		K.Light = AddLight(At + FVector(0, 80.0f, 0), Type == 0 ? FLinearColor(0.4f, 1.0f, 0.6f) : FLinearColor(1.0f, 0.9f, 0.7f), 40.0f, 520.0f);
		Pickups.Add(K);
		Slot = &Pickups.Last();
	}
	Slot->Pos = At;
	Slot->bTaken = false;
	if (Slot->Mesh)
	{
		Slot->Mesh->SetVisibility(true, true);
	}
}

// ---------------------------------------------------------------------------------------------
// Enemies

void ASparkLevel::ShowEnemy(FEnemy& E, bool bShow)
{
	if (E.Body) { E.Body->SetVisibility(bShow, true); }
	if (E.Part) { E.Part->SetVisibility(bShow, true); }
	if (E.Light && !bShow) { E.Light->SetIntensity(0.0f); }
}

void ASparkLevel::BuildEnemyVisual(FEnemy& E)
{
	UStaticMesh* Sphere = Spark::Shape(TEXT("Sphere"));
	UStaticMesh* Cube = Spark::Shape(TEXT("Cube"));
	UMaterialInterface* Shell = Spark::Material(TEXT("MI_Kit_Enemy_Shell"));
	if (!Shell)
	{
		Shell = Spark::Material(TEXT("MI_Hull_Dark"));
	}
	E.Eye = NewGlow(Fight::Red, 9.0f);
	const FVector S(Fight::EnemyScale * E.Scale);
	const FVector At = E.Pos;
	switch (E.Kind)
	{
	case EEnemy::Mite:
		if (HasKit(TEXT("mite_body")))
		{
			E.Body = AddKit(TEXT("mite_body"), FTransform(FQuat::Identity, At, S));
			E.Part = AddKit(TEXT("mite_wheel"), FTransform(FQuat::Identity, At, S));
		}
		else
		{
			E.Body = AddMesh(Sphere, FTransform(FQuat::Identity, At, FVector(0.85f, 0.7f, 0.6f)), Shell, false);
		}
		break;
	case EEnemy::Turret:
	case EEnemy::Storm:
		if (HasKit(TEXT("turret_base")))
		{
			E.Body = AddKit(TEXT("turret_base"), FTransform(FQuat::Identity, At, S));
			E.Part = AddKit(TEXT("turret_head"), FTransform(FQuat::Identity, At + FVector(0, 0, 40.0f) * S, S));
		}
		else
		{
			E.Body = AddMesh(Cube, FTransform(FQuat::Identity, At + FVector(0, 0, 22.0f), FVector(0.9f, 0.9f, 0.44f) * E.Scale), Shell, false);
			E.Part = AddMesh(Sphere, FTransform(FQuat::Identity, At + FVector(0, 0, 62.0f), FVector(0.55f * E.Scale)), E.Eye, false, false);
		}
		break;
	case EEnemy::Swarmer:
		E.Body = HasKit(TEXT("swarmer_body")) ? AddKit(TEXT("swarmer_body"), FTransform(FQuat::Identity, At, S), false)
			: (HasKit(TEXT("drone_body")) ? AddKit(TEXT("drone_body"), FTransform(FQuat::Identity, At, S * 0.6f), false) : AddMesh(Sphere, FTransform(FQuat::Identity, At, FVector(0.4f)), Shell, false, false));
		break;
	case EEnemy::Bomber:
		E.Body = HasKit(TEXT("bomber_body")) ? AddKit(TEXT("bomber_body"), FTransform(FQuat::Identity, At, S), false)
			: AddMesh(Sphere, FTransform(FQuat::Identity, At, FVector(0.85f)), E.Eye, false, false);
		break;
	case EEnemy::Brute:
		if (HasKit(TEXT("brute_body")))
		{
			E.Body = AddKit(TEXT("brute_base"), FTransform(FQuat::Identity, At, FVector(E.Scale)));
			E.Part = AddKit(TEXT("brute_body"), FTransform(FQuat::Identity, At + FVector(0, 0, 66.0f * E.Scale), FVector(E.Scale)));
		}
		else
		{
			E.Body = AddMesh(Cube, FTransform(FQuat::Identity, At + FVector(0, 0, 45.0f), FVector(1.7f, 1.4f, 0.9f)), Shell, false);
			E.Part = AddMesh(Sphere, FTransform(FQuat::Identity, At + FVector(0, 0, 150.0f), FVector(1.5f, 1.2f, 1.4f)), Shell, false);
		}
		E.Band = NewGlow(Spark::Color(E.Shield), 12.0f);
		Fight::SetSlot(E.Part, TEXT("Emissive_Core"), E.Band);
		break;
	default:
		if (HasKit(TEXT("drone_body")))
		{
			E.Body = AddKit(TEXT("drone_body"), FTransform(FQuat::Identity, At, S * 1.1f));
			E.Part = AddKit(TEXT("drone_rotor"), FTransform(FQuat::Identity, At + FVector(-3.0f, 0, 21.5f) * S * 1.1f, S * 1.1f));
			if (E.Part)
			{
				E.Part->AttachToComponent(E.Body, FAttachmentTransformRules::KeepWorldTransform);
			}
		}
		else
		{
			E.Body = AddMesh(Sphere, FTransform(FQuat::Identity, At, FVector(0.7f, 0.6f, 0.5f)), Shell, false);
		}
		break;
	}
	Fight::SetSlot(E.Body, TEXT("Emissive_Enemy"), E.Eye);
	Fight::SetSlot(E.Part, TEXT("Emissive_Enemy"), E.Eye);
	// Every one of them carries a red light: a fight has to be seen, even at the edge of the screen.
	E.Light = AddLight(At + FVector(0, 90.0f, 30.0f), Fight::Red, 0.0f, E.Kind == EEnemy::Brute || E.Kind == EEnemy::Storm ? 800.0f : (E.Kind == EEnemy::Swarmer ? 330.0f : 460.0f));
}

int32 ASparkLevel::SpawnEnemy(EEnemy Kind, const FVector& At, bool bDynamic, int32 Arena, float Delay)
{
	// Reuse a dead one of the same kind before making new components.
	int32 Index = INDEX_NONE;
	if (bDynamic)
	{
		for (int32 i = 0; i < Enemies.Num(); ++i)
		{
			if (Enemies[i].bDynamic && !Enemies[i].bAlive && Enemies[i].Kind == Kind && Enemies[i].Respawn <= 0.0f)
			{
				Index = i;
				break;
			}
		}
	}
	const bool bNew = Index == INDEX_NONE;
	if (bNew)
	{
		Index = Enemies.AddDefaulted();
	}
	FEnemy& E = Enemies[Index];
	const Fight::FKind& K = Fight::Of(static_cast<int32>(Kind));
	E.Kind = Kind;
	E.bDynamic = bDynamic;
	E.Arena = Arena;
	E.bAlive = true;
	E.Health = E.MaxHealth = K.Health;
	E.Spawn = Delay;
	E.Vel = FVector::ZeroVector;
	E.Timer = Random.FRandRange(0.4f, 1.6f);
	E.Timer2 = 0.0f;
	E.Fuse = -1.0f;
	E.Flash = 0.0f;
	E.Shots = Random.RandRange(0, 1);
	E.Phase = Random.FRandRange(0.0f, 6.28f);
	E.Scale = Kind == EEnemy::Storm ? 1.5f : (Kind == EEnemy::Brute ? 1.15f : 1.0f);
	E.Pos = At;
	const bool bGround = Kind == EEnemy::Mite || Kind == EEnemy::Turret || Kind == EEnemy::Storm || Kind == EEnemy::Brute;
	if (bGround)
	{
		const float Floor = FloorBelow(At.X, At.Z);
		E.Pos.Z = (Floor >= 0.0f ? Floor : At.Z - 50.0f) + (Kind == EEnemy::Mite ? Fight::MiteWheel : 0.0f);
		// How far it can roam: as far as there is floor and no wall.
		const int32 Y = FMath::FloorToInt((E.Pos.Z + 10.0f) / Spark::Cell);
		const int32 X = FMath::FloorToInt(At.X / Spark::Cell);
		auto Open = [this, Y](int32 AtX)
		{
			const TCHAR C = Cell(AtX, Y);
			return C != '#' && C != '^' && C != '!' && C != '@' && C != '$' && C != '{' && C != '+' && C != 'C' && C != 'S' && C != '%' && IsSolidCell(AtX, Y - 1);
		};
		int32 L = X, R = X;
		while (Open(L - 1) && X - L < 14) { --L; }
		while (Open(R + 1) && R - X < 14) { ++R; }
		E.MinX = L * Spark::Cell + 50.0f;
		E.MaxX = (R + 1) * Spark::Cell - 50.0f;
		E.Dir = (X % 2 == 0) ? 1.0f : -1.0f;
	}
	E.bShield = Kind == EEnemy::Brute;
	E.Shield = (Index % 2 == 0) ? ESparkPolarity::Amber : ESparkPolarity::Cyan;
	E.Home = E.Pos;
	if (bNew)
	{
		BuildEnemyVisual(E);
	}
	ShowEnemy(E, Delay <= 0.0f);
	return Index;
}

void ASparkLevel::KillEnemy(FEnemy& E, ASparkCharacter* Player, bool bStomp)
{
	E.bAlive = false;
	E.Respawn = 0.0f;
	ShowEnemy(E, false);
	const Fight::FKind& K = Fight::Of(static_cast<int32>(E.Kind));
	const float Big = E.Kind == EEnemy::Brute ? 3.0f : (E.Kind == EEnemy::Swarmer ? 0.45f : (E.Kind == EEnemy::Storm ? 2.0f : 1.0f));
	if (ASparkFx* Fx = ASparkFx::Get(this))
	{
		// It bursts: hot shards and a puff of the robot's own light.
		Fx->Burst(E.Pos, int32(60 * Big), 250.0f, 1500.0f + 400.0f * Big, 0.7f, 6.0f, Fight::Ember * 32.0f, -1100.0f, FVector(0, 0, 250.0f));
		Fx->Burst(E.Pos, int32(34 * Big), 100.0f, 900.0f, 0.5f, 7.0f, Spark::Color(Polarity) * 34.0f, 0.0f);
		Fx->Burst(E.Pos, int32(10 * Big), 60.0f, 260.0f, 1.1f, 9.0f, Fight::Smoke, -700.0f);
	}
	SpawnDebris(E.Pos, int32(4 * Big) + 1, 700.0f, E.Vel * 0.5f + FVector(0, 0, 300.0f));
	FlashLight(E.Pos, Fight::Ember, 1500.0f * Big, 1100.0f, 0.22f);
	if (Player)
	{
		Player->OnEnemyKilled(E.Pos, bStomp);
		Player->AddEnergy(K.Energy);
		Player->AddScore(K.Score);
		// Now and then it leaves a little light behind, more often when the robot needs it.
		const float Chance = (E.Kind == EEnemy::Brute ? 1.0f : 0.07f) * (Player->GetHealth() < Player->GetMaxHealth() ? 1.6f : 0.0f);
		if (Random.FRand() < Chance)
		{
			DropPickup(0, E.Pos + FVector(0, 0, 20.0f));
		}
	}
	if (E.Kind == EEnemy::Bomber || E.Kind == EEnemy::Brute)
	{
		Explode(E.Pos, E.Kind == EEnemy::Brute ? 1.0f : 0.7f, Player);
	}
}

bool ASparkLevel::DamageEnemy(FEnemy& E, float Damage, const FVector& Impulse, ESparkPolarity Color, bool bShot, ASparkCharacter* Player)
{
	if (!E.bAlive || E.Spawn > 0.0f)
	{
		return false;
	}
	ASparkFx* Fx = ASparkFx::Get(this);
	// A shield swallows light of its own color. Change color, or get close and cut.
	if (bShot && E.bShield && E.Shield == Color)
	{
		if (Fx)
		{
			Fx->Burst(E.Pos + FVector(0, 0, 60.0f), 5, 80.0f, 420.0f, 0.3f, 4.0f, Spark::Color(E.Shield) * 30.0f, 0.0f);
		}
		return false;
	}
	E.Health -= Damage;
	E.Flash = 1.0f;
	const float Weight = E.Kind == EEnemy::Brute ? 0.06f : (E.Kind == EEnemy::Turret || E.Kind == EEnemy::Storm ? 0.0f : 1.0f);
	E.Vel += Impulse * Weight;
	if (E.Health <= 0.0f)
	{
		KillEnemy(E, Player, false);
		return true;
	}
	if (Fx)
	{
		Fx->Burst(E.Pos, 6, 100.0f, 600.0f, 0.3f, 4.0f, Fight::Ember * 26.0f, -600.0f);
	}
	FSparkEvents::Send(ESparkEvent::EnemyHit, 0.0f, E.Pos);
	return false;
}

void ASparkLevel::EnemyFire(const FVector& From, float Angle, float Speed, ESparkPolarity Color)
{
	// The machine learns: its bolts fly faster in every place the robot gets to (the robot is stronger there too).
	const float Threat = 1.0f + 0.14f * FMath::Clamp(Spark::LevelIndex, 0, 3);
	FireShot(From, Fight::Dir2(Angle), Speed * Threat, 1.0f, Color, false, 6.0f, false, 1.0f);
	// A storm of them is a texture, not a hundred events.
	if (ShotSoundClock <= 0.0f)
	{
		ShotSoundClock = 0.07f;
		FSparkEvents::Send(ESparkEvent::EnemyShot, Color == ESparkPolarity::Amber ? 1.0f : 0.0f, From);
	}
}

void ASparkLevel::UpdateEnemies(ASparkCharacter* Player, const FBox& PlayerBox, float DeltaTime)
{
	ASparkFx* Fx = ASparkFx::Get(this);
	const FVector P = Player->GetActorLocation();
	const FVector V = Player->GetVelocity();
	const bool bPlayerLive = !Player->IsDead() && !Player->IsFinished();
	const FBox StrikeBox = PlayerBox.ExpandBy(FVector(30.0f, 0.0f, 30.0f));

	for (int32 Index = 0; Index < Enemies.Num(); ++Index)
	{
		FEnemy& E = Enemies[Index];
		if (!E.bAlive)
		{
			continue;
		}
		if (E.Spawn > 0.0f)
		{
			// Materializing: a red glare where it will be.
			E.Spawn -= DeltaTime;
			if (Fx && FMath::FRand() < 0.6f)
			{
				Fx->Emit(E.Pos + FVector(FMath::FRandRange(-60.0f, 60.0f), 0, FMath::FRandRange(-60.0f, 60.0f)), FVector(0, 0, 60.0f), 0.25f, 5.0f, Fight::Red * 24.0f, 0.0f);
			}
			if (E.Spawn <= 0.0f)
			{
				ShowEnemy(E, true);
				if (Fx)
				{
					Fx->Burst(E.Pos, 24, 100.0f, 700.0f, 0.4f, 5.0f, Fight::Red * 28.0f, 0.0f);
				}
			}
			continue;
		}

		const Fight::FKind& K = Fight::Of(static_cast<int32>(E.Kind));
		E.Flash = FMath::Max(0.0f, E.Flash - DeltaTime * 6.0f);
		E.Timer2 = FMath::Max(0.0f, E.Timer2 - DeltaTime);
		FVector Center = E.Pos + FVector(0, 0, K.CenterZ);
		float Pulse = 0.75f + 0.25f * FMath::Sin(Time * 5.0f + E.Phase);
		const FVector ToPlayer = P - Center;
		const float Dist = Fight::Dist2(P, Center);
		const bool bNear = bPlayerLive && Dist < Fight::Sight;
		const float Face = (P.X >= Center.X) ? 22.0f : 158.0f;
		// The machine learns: in every later place its aimed shots lead a moving robot a little better.
		// (Not while something chases the robot: a race is no place to be sniped.)
		const float Lead = (bSurgeActive || bChaseActive) ? 0.0f : 0.3f * FMath::Clamp(Spark::LevelIndex, 0, 3);
		const FVector Ahead = ToPlayer + Player->GetVelocity() * (Lead * Dist / (Fight::BoltSpeed * (1.0f + 0.14f * FMath::Clamp(Spark::LevelIndex, 0, 3))));
		const float LeadAngle = FMath::Atan2(static_cast<float>(Ahead.Z), static_cast<float>(Ahead.X));

		switch (E.Kind)
		{
		case EEnemy::Mite:
		{
			// Patrols; when the robot is close and level with it, it lowers its head and charges.
			E.Timer -= DeltaTime;
			const bool bCharging = E.Timer > 100.0f;
			if (!bCharging && E.Timer <= 0.0f && bNear && FMath::Abs(ToPlayer.X) < 560.0f && FMath::Abs(ToPlayer.Z) < 90.0f)
			{
				E.Timer = 100.75f;   // 0.75 s of charge
				E.Dir = ToPlayer.X >= 0.0f ? 1.0f : -1.0f;
			}
			else if (bCharging && E.Timer <= 100.0f)
			{
				E.Timer = 1.3f;
			}
			const float Speed = bCharging ? Fight::MiteCharge : Fight::MiteSpeed;
			E.Pos.X += (E.Dir * Speed + E.Vel.X) * DeltaTime;
			E.Vel *= FMath::Max(0.0f, 1.0f - 5.0f * DeltaTime);
			if (E.Pos.X > E.MaxX) { E.Pos.X = E.MaxX; E.Dir = -1.0f; }
			if (E.Pos.X < E.MinX) { E.Pos.X = E.MinX; E.Dir = 1.0f; }
			if (bCharging)
			{
				Pulse = 1.6f;
			}
			if (E.Body)
			{
				E.Body->SetWorldLocationAndRotation(E.Pos + FVector(0, 0, FMath::Sin(Time * 31.0f + E.Phase) * 1.5f),
					FRotator((bCharging ? -12.0f : 0.0f) + FMath::Sin(Time * 7.0f + E.Phase) * 4.0f, E.Dir > 0.0f ? 24.0f : 156.0f, 0.0f));
			}
			if (E.Part)
			{
				E.Part->SetWorldLocation(E.Pos);
				E.Part->AddLocalRotation(FRotator(-E.Dir * Speed / Fight::MiteWheel * 57.3f * DeltaTime, 0.0f, 0.0f));
			}
			if (Fx && FMath::FRand() < (bCharging ? 0.9f : 0.25f))
			{
				Fx->Emit(E.Pos + FVector(-E.Dir * 20.0f, FMath::FRandRange(-20.0f, 20.0f), -Fight::MiteWheel), FVector(-E.Dir * FMath::FRandRange(80.0f, 300.0f), 0, FMath::FRandRange(60.0f, 260.0f)), 0.3f, 3.0f, Fight::Ember * 20.0f, -900.0f);
			}
			Center = E.Pos + FVector(0, 0, K.CenterZ);
			break;
		}
		case EEnemy::Sentry:
		case EEnemy::Hunter:
		{
			FVector Goal = E.Home + FVector(FMath::Sin(Time * 0.9f + E.Phase) * 60.0f, 0.0f, FMath::Sin(Time * 2.1f + E.Phase) * 30.0f);
			float Speed = 130.0f;
			if (E.Kind == EEnemy::Hunter && bNear && Dist < 1100.0f)
			{
				Goal = P;
				Speed = Fight::HunterSpeed;
				Pulse = 0.8f + 0.5f * FMath::Abs(FMath::Sin(Time * 11.0f));
			}
			const FVector Step = ((Goal - E.Pos).GetClampedToMaxSize(Speed) + E.Vel) * DeltaTime;
			E.Vel *= FMath::Max(0.0f, 1.0f - 4.0f * DeltaTime);
			if (!IsHull(FMath::FloorToInt((E.Pos.X + Step.X) / Spark::Cell), FMath::FloorToInt((E.Pos.Z + Step.Z) / Spark::Cell)))
			{
				E.Pos += Step;
			}
			Center = E.Pos;
			// Hunters spit a bolt now and then as they come.
			if (E.Kind == EEnemy::Hunter && bNear && Dist < 900.0f)
			{
				E.Timer -= DeltaTime;
				if (E.Timer <= 0.0f && ClearLine(Center, P))
				{
					EnemyFire(Center, LeadAngle, Fight::BoltSpeed, (E.Shots++ % 2 == 0) ? ESparkPolarity::Cyan : ESparkPolarity::Amber);
					E.Timer = 1.4f;
				}
			}
			// Sentries shoot: aimed bolts, their color shown in the eye beforehand.
			if (E.Kind == EEnemy::Sentry)
			{
				const ESparkPolarity Next = (E.Shots % 2 == 0) ? ESparkPolarity::Amber : ESparkPolarity::Cyan;
				const bool bSees = bNear && Dist < 1500.0f && ClearLine(Center, P);
				E.Timer = bSees ? E.Timer - DeltaTime : FMath::Max(E.Timer, 0.7f);
				const float Charge = bSees ? FMath::Clamp(1.0f - E.Timer / 0.5f, 0.0f, 1.0f) : 0.0f;
				if (E.Eye)
				{
					E.Eye->SetVectorParameterValue(TEXT("Color"), FMath::Lerp(Fight::Red, Spark::Color(Next), FMath::Clamp(Charge * 3.0f, 0.0f, 1.0f)));
				}
				Pulse += 3.0f * Charge;
				if (bSees && E.Timer <= 0.0f)
				{
					// A burst of three, then a breath.
					EnemyFire(Center, LeadAngle, Fight::BoltSpeed, Next);
					E.Fuse = E.Fuse < 2.0f ? E.Fuse + 1.0f : -1.0f;
					E.Timer = E.Fuse >= 0.0f ? 0.16f : 1.2f;
					E.Shots += E.Fuse < 0.0f ? 1 : 0;
				}
			}
			if (E.Body)
			{
				E.Body->SetWorldLocationAndRotation(Center, FRotator(FMath::Sin(Time * 1.7f + E.Phase) * 7.0f, Face, 0.0f));
			}
			if (E.Part)
			{
				E.Part->AddLocalRotation(FRotator(0.0f, 1500.0f * DeltaTime, 0.0f));
			}
			break;
		}
		case EEnemy::Swarmer:
		{
			// A pack circles the robot and darts in.
			const FVector Orbit(FMath::Cos(Time * 1.6f + E.Phase) * 230.0f, 0.0f, FMath::Sin(Time * 2.3f + E.Phase * 1.7f) * 170.0f + 70.0f);
			const FVector Goal = bNear ? P + Orbit * (0.35f + 0.65f * FMath::Abs(FMath::Sin(Time * 0.7f + E.Phase))) : E.Home + Orbit * 0.4f;
			const FVector Want = (Goal - E.Pos).GetClampedToMaxSize(1.0f) * Fight::SwarmerSpeed;
			E.Vel = FMath::VInterpTo(E.Vel, Want, DeltaTime, 4.0f);
			const FVector Step = E.Vel * DeltaTime;
			if (!IsHull(FMath::FloorToInt((E.Pos.X + Step.X) / Spark::Cell), FMath::FloorToInt((E.Pos.Z + Step.Z) / Spark::Cell)))
			{
				E.Pos += Step;
			}
			else
			{
				E.Vel *= -0.6f;
			}
			Center = E.Pos;
			Pulse = 2.4f;
			if (Fx && FMath::FRand() < 0.5f)
			{
				// A red thread behind each one: a pack reads as a pack.
				Fx->Emit(E.Pos - E.Vel * 0.03f, -E.Vel * 0.1f, 0.22f, 5.0f, Fight::Red * 26.0f, 0.0f, 1.0f);
			}
			if (E.Body)
			{
				E.Body->SetWorldLocationAndRotation(Center, FRotator(FMath::RadiansToDegrees(FMath::Atan2(E.Vel.Z, FMath::Abs(E.Vel.X) + 1.0f)) * 0.6f, E.Vel.X >= 0.0f ? 15.0f : 165.0f, FMath::Sin(Time * 30.0f + E.Phase) * 12.0f));
			}
			break;
		}
		case EEnemy::Bomber:
		{
			if (E.Fuse >= 0.0f)
			{
				// Lit: it swells, screams and goes.
				E.Fuse -= DeltaTime;
				Pulse = 3.0f + 3.0f * FMath::Abs(FMath::Sin(Time * 40.0f));
				if (E.Fuse <= 0.0f)
				{
					E.Health = 0.0f;
					KillEnemy(E, nullptr, false);
					continue;
				}
			}
			else
			{
				const FVector Goal = bNear && Dist < 1300.0f ? P : E.Home + FVector(0, 0, FMath::Sin(Time * 1.5f + E.Phase) * 25.0f);
				const FVector Step = ((Goal - E.Pos).GetClampedToMaxSize(bNear ? Fight::BomberSpeed : 90.0f) + E.Vel) * DeltaTime;
				E.Vel *= FMath::Max(0.0f, 1.0f - 4.0f * DeltaTime);
				if (!IsHull(FMath::FloorToInt((E.Pos.X + Step.X) / Spark::Cell), FMath::FloorToInt((E.Pos.Z + Step.Z) / Spark::Cell)))
				{
					E.Pos += Step;
				}
				if (bNear && Dist < 175.0f)
				{
					E.Fuse = 0.45f;
				}
				Pulse = 1.0f + 0.8f * FMath::Abs(FMath::Sin(Time * (bNear ? 9.0f : 3.0f) + E.Phase));
			}
			Center = E.Pos;
			if (E.Body)
			{
				const float Swell = E.Fuse >= 0.0f ? 1.0f + 0.5f * (1.0f - E.Fuse / 0.45f) : 1.0f;
				E.Body->SetWorldLocationAndRotation(Center, FRotator(Time * 40.0f, Time * 65.0f + E.Phase * 57.0f, 0.0f));
				E.Body->SetWorldScale3D(FVector(Fight::EnemyScale * Swell));
			}
			break;
		}
		case EEnemy::Turret:
		case EEnemy::Storm:
		{
			const FVector Muzzle = E.Home + FVector(0, 0, 40.0f * Fight::EnemyScale * E.Scale);
			const FVector To = P - Muzzle;
			const bool bSees = bNear && ClearLine(Muzzle, P);
			const ESparkPolarity Next = (E.Shots % 2 == 0) ? ESparkPolarity::Amber : ESparkPolarity::Cyan;
			float Charge = 0.0f;
			if (E.Kind == EEnemy::Turret)
			{
				// A fan of three, its color shown in the eye beforehand.
				if (bSees)
				{
					E.Aim = FMath::FInterpTo(E.Aim, FMath::Atan2(To.Z, To.X), DeltaTime, 7.0f);
					E.Timer -= DeltaTime;
					if (E.Timer <= 0.0f)
					{
						for (float Off : { -0.34f, -0.17f, 0.0f, 0.17f, 0.34f })
						{
							EnemyFire(Muzzle + Fight::Dir2(E.Aim) * 55.0f, E.Aim + Off, Fight::BoltSpeed, Next);
						}
						++E.Shots;
						E.Timer = 1.5f;
					}
				}
				else
				{
					E.Timer = FMath::Max(E.Timer, 0.8f);
				}
				Charge = bSees ? FMath::Clamp(1.0f - E.Timer / 0.55f, 0.0f, 1.0f) : 0.0f;
			}
			else if (bNear)
			{
				// The storm: two arms of light turning, one of each color. Find the gaps, or become the color.
				E.Aim += 1.9f * DeltaTime;
				E.Timer -= DeltaTime;
				if (E.Timer <= 0.0f)
				{
					E.Timer = 0.1f;
					EnemyFire(Muzzle, E.Aim, Fight::StormBoltSpeed, ESparkPolarity::Amber);
					EnemyFire(Muzzle, E.Aim + PI, Fight::StormBoltSpeed, ESparkPolarity::Cyan);
				}
				Charge = 0.6f;
			}
			if (E.Eye)
			{
				E.Eye->SetVectorParameterValue(TEXT("Color"), FMath::Lerp(Fight::Red, Spark::Color(Next), FMath::Clamp(Charge * 3.0f, 0.0f, 1.0f)));
			}
			Pulse += 4.0f * Charge;
			if (E.Part)
			{
				E.Part->SetWorldRotation(FRotator(FMath::RadiansToDegrees(E.Aim), 0.0f, 0.0f));
			}
			break;
		}
		case EEnemy::Brute:
		{
			// Slow, armored, relentless. Its shield band shows the color that cannot hurt it.
			E.Timer -= DeltaTime;
			E.Fuse -= DeltaTime;
			if (E.Fuse < -5.0f)
			{
				E.Fuse = 0.0f;
				E.Shield = Spark::Other(E.Shield);
			}
			const float Want = bNear && FMath::Abs(ToPlayer.X) > 260.0f ? (ToPlayer.X > 0.0f ? 1.0f : -1.0f) : 0.0f;
			E.Pos.X = FMath::Clamp(E.Pos.X + (Want * Fight::BruteSpeed + E.Vel.X) * DeltaTime, E.MinX + 40.0f, E.MaxX - 40.0f);
			E.Vel *= FMath::Max(0.0f, 1.0f - 6.0f * DeltaTime);
			Center = E.Pos + FVector(0, 0, K.CenterZ);
			const FVector Muzzle = Center + FVector(ToPlayer.X > 0.0f ? 70.0f : -70.0f, 0, 20.0f);
			if (bNear && E.Timer <= 0.0f && ClearLine(Muzzle, P))
			{
				// A wall of five bolts in its own color.
				const float Aim = FMath::Atan2(P.Z - Muzzle.Z, P.X - Muzzle.X);
				for (int32 i = -2; i <= 2; ++i)
				{
					EnemyFire(Muzzle, Aim + i * 0.16f, Fight::BoltSpeed * 0.9f, E.Shield);
				}
				E.Timer = 2.1f;
			}
			// Up close it stamps: a shock along the floor.
			if (bNear && Dist < 250.0f && E.Timer2 <= 0.0f)
			{
				E.Timer2 = 1.8f;
				E.Flash = 1.0f;
				Blast(E.Pos, 300.0f, 0.0f, 1, false, Player);
				if (Fx)
				{
					Fx->Burst(E.Pos, 60, 200.0f, 1300.0f, 0.5f, 6.0f, Fight::Ember * 28.0f, -500.0f, FVector(0, 0, 200.0f));
				}
				Player->Shake(0.5f);
			}
			if (E.Band)
			{
				E.Band->SetVectorParameterValue(TEXT("Color"), Spark::Color(E.Shield));
				E.Band->SetScalarParameterValue(TEXT("Intensity"), 5.0f + 2.0f * FMath::Sin(Time * 6.0f));
			}
			if (E.Body)
			{
				E.Body->SetWorldLocation(E.Pos + FVector(0, 0, FMath::Abs(FMath::Sin(Time * 5.0f)) * (Want != 0.0f ? 5.0f : 0.0f)));
			}
			if (E.Part)
			{
				E.Part->SetWorldLocationAndRotation(E.Pos + FVector(0, 0, 66.0f * E.Scale + FMath::Sin(Time * 2.0f) * 3.0f), FRotator(0.0f, ToPlayer.X >= 0.0f ? 14.0f : 166.0f, 0.0f));
			}
			break;
		}
		}

		// Eye and light: brighter when charging, white-hot for an instant when hit.
		if (E.Eye)
		{
			E.Eye->SetScalarParameterValue(TEXT("Intensity"), 9.0f * Pulse + 70.0f * E.Flash);
			if (E.Kind != EEnemy::Sentry && E.Kind != EEnemy::Turret && E.Kind != EEnemy::Storm)
			{
				E.Eye->SetVectorParameterValue(TEXT("Color"), FMath::Lerp(Fight::Red, FLinearColor::White, E.Flash));
			}
		}
		if (E.Light)
		{
			E.Light->SetWorldLocation(Center + FVector(0, 110.0f, 20.0f));
			E.Light->SetIntensity((E.Kind == EEnemy::Swarmer ? 26.0f : 42.0f) * Pulse + 260.0f * E.Flash);
		}
		if (Fx && K.Half.Z < 60.0f && FMath::Abs(Center.X - P.X) < 2600.0f)
		{
			// And a faint red haze behind the small ones, so their silhouette never sinks into the dark.
			Fx->Emit(Center + FVector(0, -60.0f, 0), FVector::ZeroVector, 0.14f, K.Half.Z * 2.0f, Fight::Red * (0.45f + 4.0f * E.Flash), 0.0f, 0.0f, true);
		}

		if (!bPlayerLive)
		{
			continue;
		}
		const FBox Box = FBox::BuildAABB(Center, K.Half * (E.Kind == EEnemy::Storm ? 1.0f : 1.0f));
		if (Player->IsStriking())
		{
			if (E.Timer2 <= 0.0f && Box.Intersect(StrikeBox))
			{
				E.Timer2 = 0.3f;
				E.Pos = E.Kind == EEnemy::Mite ? E.Pos : Center - FVector(0, 0, K.CenterZ);
				DamageEnemy(E, Fight::StrikeDamage, V.GetSafeNormal() * 500.0f, Polarity, false, Player);
			}
		}
		else if (Box.Intersect(PlayerBox))
		{
			// From above while falling: a stomp. Anything else hurts.
			if (V.Z < -120.0f && P.Z - 22.0f > Center.Z)
			{
				const bool bKilled = DamageEnemy(E, Fight::StrikeDamage, FVector(0, 0, -200.0f), Polarity, false, Player);
				Player->StompBounce(bKilled);
			}
			else
			{
				Player->Hurt(1, Center);
				if (E.Kind == EEnemy::Swarmer)
				{
					E.Vel = (E.Pos - P).GetSafeNormal() * 800.0f;
				}
			}
		}
	}
}

// ---------------------------------------------------------------------------------------------
// Shots

void ASparkLevel::Burn(const FVector& From, const FVector& To)
{
	FBurn B;
	B.A = From;
	B.B = To;
	B.Life = 1.5f;
	Burns.Add(B);
}

void ASparkLevel::FireShot(const FVector& From, const FVector& Dir, float Speed, float Damage, ESparkPolarity Color, bool bFriendly, float Life, bool bHoming, float Size, int32 Pierce)
{
	if (Shots.Num() == 0)
	{
		return;
	}
	// Take the next free slot; when the air is full, the oldest goes.
	int32 Index = NextShot;
	for (int32 Tries = 0; Tries < 24 && Shots[Index].bActive; ++Tries)
	{
		Index = (Index + 1) % Shots.Num();
	}
	NextShot = (Index + 1) % Shots.Num();
	FShot& S = Shots[Index];
	S.bActive = true;
	S.bFriendly = bFriendly;
	S.bHoming = bHoming;
	S.Pos = FVector(From.X, 0.0f, From.Z);
	S.Vel = Dir * Speed;
	S.Color = Color;
	S.Life = Life;
	S.Damage = Damage;
	S.Size = Size;
	S.Pierce = Pierce;
	S.LastHit = -1;
	const FLinearColor C = bFriendly ? FMath::Lerp(Spark::Color(Color), FLinearColor::White, 0.45f) * 34.0f : Spark::Color(Color) * 26.0f;
	const float Custom[3] = { C.R, C.G, C.B };
	ShotInstances->SetCustomData(Index, MakeArrayView(Custom, 3), false);
}

void ASparkLevel::UpdateShots(ASparkCharacter* Player, const FBox& PlayerBox, float DeltaTime)
{
	ASparkFx* Fx = ASparkFx::Get(this);
	const FVector P = Player->GetActorLocation();
	const bool bPlayerLive = !Player->IsDead() && !Player->IsFinished();
	const FBox Catch = PlayerBox.ExpandBy(FVector(8.0f, 0.0f, 8.0f));
	ShotSoundClock -= DeltaTime;

	for (int32 Index = 0; Index < Shots.Num(); ++Index)
	{
		FShot& S = Shots[Index];
		if (!S.bActive)
		{
			continue;
		}
		if (S.bHoming)
		{
			// Darts: turn toward the nearest enemy.
			float Best = FMath::Square(1600.0f);
			FVector Goal = S.Pos + S.Vel;
			for (const FEnemy& E : Enemies)
			{
				const float D = E.bAlive && E.Spawn <= 0.0f ? FVector::DistSquared(E.Pos, S.Pos) : BIG_NUMBER;
				if (D < Best)
				{
					Best = D;
					Goal = E.Pos + FVector(0, 0, Fight::Of(static_cast<int32>(E.Kind)).CenterZ);
				}
			}
			if (IsBossActive() && FVector::DistSquared(Boss.Pos, S.Pos) < Best)
			{
				Goal = Boss.Pos;
			}
			const float Speed = FMath::Min(S.Vel.Size() + 2600.0f * DeltaTime, 2300.0f);
			S.Vel = FMath::VInterpNormalRotationTo(S.Vel.GetSafeNormal(), (Goal - S.Pos).GetSafeNormal(), DeltaTime, 520.0f) * Speed;
		}
		FVector Prev = S.Pos;
		S.Life -= DeltaTime;
		const FLinearColor Color = Spark::Color(S.Color);
		bool bGone = S.Life <= 0.0f;
		// The robot's bolts are fast: move them in short steps so nothing thin is skipped.
		const int32 Steps = S.bFriendly ? FMath::Clamp(FMath::CeilToInt(S.Vel.Size() * DeltaTime / 45.0f), 1, 8) : 1;
		for (int32 StepIndex = 0; StepIndex < Steps && !bGone; ++StepIndex)
		{
			Prev = S.Pos;
			S.Pos += S.Vel * (DeltaTime / Steps);

			// Walls, and walls that break.
			const int32 CX = FMath::FloorToInt(S.Pos.X / Spark::Cell);
			const int32 CY = FMath::FloorToInt(S.Pos.Z / Spark::Cell);
			const TCHAR Here = Cell(CX, CY);
			if (!bGone && Here == '#')
			{
				bGone = true;
			}
			else if (!bGone && Here == '+')
			{
				if (const int32* Found = BreakableAt.Find(CY * Width + CX))
				{
					FBreakable& B = Breakables[*Found];
					if (B.bAlive)
					{
						bGone = true;
						B.Health -= S.bFriendly ? S.Damage : 0.34f;
						if (B.Health <= 0.0f)
						{
							BreakBlock(B, S.Vel.GetSafeNormal() * 500.0f);
						}
					}
				}
			}

			if (!bGone && S.bFriendly)
			{
				// The robot's bolts: enemies, barrels, the boss.
				for (int32 EnemyIndex = 0; EnemyIndex < Enemies.Num(); ++EnemyIndex)
				{
					FEnemy& E = Enemies[EnemyIndex];
					if (!E.bAlive || E.Spawn > 0.0f || EnemyIndex == S.LastHit)
					{
						continue;
					}
					const Fight::FKind& K = Fight::Of(static_cast<int32>(E.Kind));
					const FVector Center = E.Pos + FVector(0, 0, K.CenterZ);
					if (FMath::Abs(S.Pos.X - Center.X) < K.Half.X + 14.0f && FMath::Abs(S.Pos.Z - Center.Z) < K.Half.Z + 14.0f)
					{
						DamageEnemy(E, S.Damage, S.Vel.GetSafeNormal() * 160.0f * S.Damage, S.Color, true, Player);
						// A piercing bolt carries on through the first thing it meets.
						if (S.Pierce > 0)
						{
							--S.Pierce;
							S.LastHit = EnemyIndex;
						}
						else
						{
							bGone = true;
						}
						break;
					}
				}
				// A bolt lights a socket as well as a touch does.
				for (FSocket& Socket : Sockets)
				{
					if (!bGone && !Socket.bLit && Fight::Dist2(Socket.Pos, S.Pos) < 52.0f)
					{
						LightSocket(Socket);
						bGone = true;
					}
				}
				for (FBarrel& B : Barrels)
				{
					if (!bGone && B.bAlive && FMath::Abs(S.Pos.X - B.Pos.X) < 46.0f && S.Pos.Z > B.Pos.Z - 6.0f && S.Pos.Z < B.Pos.Z + 118.0f)
					{
						B.Fuse = B.Fuse < 0.0f ? 0.02f : B.Fuse;
						bGone = true;
					}
				}
				if (!bGone && IsBossActive() && Boss.Death <= 0.0f)
				{
					const FVector To = S.Pos - Boss.Pos;
					const float D = Fight::Dist2(S.Pos, Boss.Pos);
					if (D < 250.0f)
					{
						// The orbiting plates swallow bolts of their own color.
						bool bBlocked = false;
						const float Angle = FMath::Atan2(To.Z, To.X);
						for (int32 i = 0; i < 3 && D > Fight::BossRadius; ++i)
						{
							const float Plate = Boss.Orbit + i * (2.0f * PI / 3.0f);
							if (FMath::Abs(FMath::FindDeltaAngleRadians(Angle, Plate)) < 0.72f && Boss.ShieldColors[i] == S.Color)
							{
								bBlocked = true;
							}
						}
						if (bBlocked)
						{
							bGone = true;
							if (Fx)
							{
								Fx->Burst(S.Pos, 5, 80.0f, 500.0f, 0.3f, 4.0f, Color * 30.0f, 0.0f);
							}
						}
						else if (D < Fight::BossRadius + 10.0f)
						{
							bGone = true;
							DamageBoss(S.Damage, Player);
						}
					}
				}
				if (Fx && !bGone && FMath::FRand() < 0.25f)
				{
					Fx->Emit(S.Pos, -S.Vel * 0.05f, 0.18f, 4.0f, Color * 22.0f, 0.0f, 2.0f);
				}
			}
			else if (!bGone && bPlayerLive && Catch.IsInsideOrOn(FVector(S.Pos.X, P.Y, S.Pos.Z)))
			{
				// The enemies' bolts: the robot's own color is food, the other color bites.
				bGone = true;
				if (S.Color == Polarity)
				{
					Player->AbsorbBolt();
				}
				else if (!Player->IsStriking())
				{
					Player->Hurt(1, Prev);
				}
			}

		}

		if (bGone)
		{
			S.bActive = false;
			ShotXf[Index].SetScale3D(FVector::ZeroVector);
			ShotXf[Index].SetLocation(FVector(0, 0, -100000.0f));
			if (Fx && FMath::Abs(S.Pos.X - P.X) < 2400.0f)
			{
				Fx->Burst(Prev, S.bFriendly ? 4 : 6, 80.0f, 520.0f, 0.3f, 4.0f, Color * 26.0f, -300.0f);
			}
			continue;
		}
		const float Speed = S.Vel.Size();
		const FQuat Rot = Speed > 1.0f ? FRotationMatrix::MakeFromX(S.Vel).ToQuat() : FQuat::Identity;
		const float Throb = 1.0f + 0.12f * FMath::Sin(Time * 18.0f + Index);
		ShotXf[Index] = S.bFriendly ? FTransform(Rot, S.Pos, FVector(0.5f, 0.1f, 0.1f) * S.Size)
			: FTransform(Rot, S.Pos, FVector(0.36f, 0.27f, 0.27f) * S.Size * Throb);
	}
	ShotInstances->BatchUpdateInstancesTransforms(0, ShotXf, true, true, true);
}

FVector ASparkLevel::LanceBeam(const FVector& From, const FVector& Dir, float Damage, ESparkPolarity Color, ASparkCharacter* Player)
{
	ASparkFx* Fx = ASparkFx::Get(this);
	// The beam runs until it meets the hull; breakable blocks on the way are simply gone.
	FVector End = From;
	for (float Along = 0.0f; Along < 3200.0f; Along += 25.0f)
	{
		End = From + Dir * Along;
		const int32 CX = FMath::FloorToInt(End.X / Spark::Cell);
		const int32 CY = FMath::FloorToInt(End.Z / Spark::Cell);
		const TCHAR Here = Cell(CX, CY);
		if (Here == '#')
		{
			break;
		}
		if (Here == '+')
		{
			if (const int32* Found = BreakableAt.Find(CY * Width + CX))
			{
				if (Breakables[*Found].bAlive)
				{
					BreakBlock(Breakables[*Found], Dir * 700.0f);
				}
			}
		}
		if (Fx && FMath::Fmod(Along, 50.0f) < 1.0f)
		{
			Fx->Emit(End + FVector(0, FMath::FRandRange(-8.0f, 8.0f), FMath::FRandRange(-8.0f, 8.0f)), Dir * FMath::FRandRange(100.0f, 600.0f), FMath::FRandRange(0.25f, 0.6f), 9.0f, FMath::Lerp(Spark::Color(Color), FLinearColor::White, 0.5f) * 40.0f, 0.0f, 2.0f);
		}
	}
	const float Length = FVector::Dist(From, End);
	auto OnBeam = [&](const FVector& Point, float Radius)
	{
		const float Along = FVector::DotProduct(Point - From, Dir);
		return Along > -Radius && Along < Length + Radius && FVector::Dist(From + Dir * FMath::Clamp(Along, 0.0f, Length), FVector(Point.X, From.Y, Point.Z)) < Radius;
	};
	for (FEnemy& E : Enemies)
	{
		const Fight::FKind& K = Fight::Of(static_cast<int32>(E.Kind));
		if (E.bAlive && E.Spawn <= 0.0f && OnBeam(E.Pos + FVector(0, 0, K.CenterZ), K.Half.Z + 40.0f))
		{
			DamageEnemy(E, Damage, Dir * 600.0f, Color, true, Player);
		}
	}
	for (FBarrel& B : Barrels)
	{
		if (B.bAlive && B.Fuse < 0.0f && OnBeam(B.Pos + FVector(0, 0, 55.0f), 75.0f))
		{
			B.Fuse = 0.03f;
		}
	}
	if (IsBossActive() && Boss.Death <= 0.0f && OnBeam(Boss.Pos, Fight::BossRadius + 30.0f))
	{
		DamageBoss(Damage, Player);
	}
	FlashLight(From + Dir * FMath::Min(Length * 0.5f, 600.0f), Spark::Color(Color), 2400.0f, 1800.0f, 0.22f);
	return End;
}

int32 ASparkLevel::BladeCut(const FVector& Center, const FVector& Dir, float Radius, float CosHalfAngle, float Damage, ASparkCharacter* Player, int32& OutDeflected)
{
	ASparkFx* Fx = ASparkFx::Get(this);
	int32 Cut = 0;
	OutDeflected = 0;
	auto InArc = [&](const FVector& Point, float Extra)
	{
		const FVector To(Point.X - Center.X, 0.0f, Point.Z - Center.Z);
		const float D = To.Size();
		return D < Radius + Extra && (D < 70.0f || FVector::DotProduct(To / D, Dir) > CosHalfAngle);
	};
	for (FEnemy& E : Enemies)
	{
		const Fight::FKind& K = Fight::Of(static_cast<int32>(E.Kind));
		if (E.bAlive && E.Spawn <= 0.0f && InArc(E.Pos + FVector(0, 0, K.CenterZ), K.Half.X))
		{
			DamageEnemy(E, Damage, Dir * 900.0f + FVector(0, 0, 250.0f), Polarity, false, Player);
			++Cut;
		}
	}
	for (FBarrel& B : Barrels)
	{
		if (B.bAlive && B.Fuse < 0.0f && InArc(B.Pos + FVector(0, 0, 55.0f), 40.0f))
		{
			B.Fuse = 0.25f;   // time to get clear
			++Cut;
		}
	}
	for (FBreakable& B : Breakables)
	{
		if (B.bAlive && InArc(CellCenter(B.X, B.Y), 50.0f))
		{
			BreakBlock(B, Dir * 600.0f);
			++Cut;
		}
	}
	if (IsBossActive() && Boss.Death <= 0.0f && InArc(Boss.Pos, Fight::BossRadius))
	{
		DamageBoss(Damage, Player);
		++Cut;
	}
	// Bolts in the arc go back the way the blade points.
	for (FShot& S : Shots)
	{
		if (S.bActive && !S.bFriendly && InArc(S.Pos, 40.0f))
		{
			S.bFriendly = true;
			S.Damage = 2.0f;
			S.Life = 2.0f;
			const float Spread = FMath::FRandRange(-0.12f, 0.12f);
			S.Vel = Fight::Dir2(FMath::Atan2(Dir.Z, Dir.X) + Spread) * FMath::Max(S.Vel.Size() * 2.2f, 1700.0f);
			++OutDeflected;
			if (Fx)
			{
				Fx->Burst(S.Pos, 8, 100.0f, 700.0f, 0.3f, 5.0f, FLinearColor::White * 30.0f, 0.0f);
			}
		}
	}
	return Cut;
}

void ASparkLevel::Blast(const FVector& Center, float Radius, float EnemyDamage, int32 PlayerDamage, bool bClearShots, ASparkCharacter* Player)
{
	ASparkFx* Fx = ASparkFx::Get(this);
	if (EnemyDamage > 0.0f)
	{
		for (FEnemy& E : Enemies)
		{
			const Fight::FKind& K = Fight::Of(static_cast<int32>(E.Kind));
			const FVector At = E.Pos + FVector(0, 0, K.CenterZ);
			const float D = Fight::Dist2(At, Center);
			if (E.bAlive && E.Spawn <= 0.0f && D < Radius + K.Half.X)
			{
				const float Falloff = FMath::Lerp(1.0f, 0.5f, FMath::Clamp(D / Radius, 0.0f, 1.0f));
				DamageEnemy(E, EnemyDamage * Falloff, (At - Center).GetSafeNormal() * 1100.0f * Falloff + FVector(0, 0, 300.0f), Polarity, false, Player);
			}
		}
		for (FBarrel& B : Barrels)
		{
			const float D = Fight::Dist2(B.Pos + FVector(0, 0, 55.0f), Center);
			if (B.bAlive && B.Fuse < 0.0f && D < Radius + 40.0f)
			{
				B.Fuse = 0.09f + D * 0.0004f;   // chain reactions ripple outward
			}
		}
		for (FBreakable& B : Breakables)
		{
			if (B.bAlive && Fight::Dist2(CellCenter(B.X, B.Y), Center) < Radius + 30.0f)
			{
				BreakBlock(B, (CellCenter(B.X, B.Y) - Center).GetSafeNormal() * 700.0f);
			}
		}
		if (IsBossActive() && Boss.Death <= 0.0f && Fight::Dist2(Boss.Pos, Center) < Radius + Fight::BossRadius)
		{
			DamageBoss(EnemyDamage, Player);
		}
	}
	if (bClearShots)
	{
		for (int32 i = 0; i < Shots.Num(); ++i)
		{
			FShot& S = Shots[i];
			if (S.bActive && !S.bFriendly && Fight::Dist2(S.Pos, Center) < Radius * 1.2f)
			{
				S.bActive = false;
				ShotXf[i].SetScale3D(FVector::ZeroVector);
				if (Fx)
				{
					Fx->Burst(S.Pos, 4, 60.0f, 400.0f, 0.3f, 4.0f, Spark::Color(S.Color) * 24.0f, 0.0f);
				}
			}
		}
	}
	if (PlayerDamage > 0 && Player && !Player->IsDead() && Fight::Dist2(Player->GetActorLocation(), Center) < Radius * 0.8f)
	{
		Player->Hurt(PlayerDamage, Center);
	}
}

void ASparkLevel::Explode(const FVector& Center, float Size, ASparkCharacter* Player)
{
	Blast(Center, 250.0f + 130.0f * Size, 3.0f + 4.0f * Size, 1, false, Player);
	if (ASparkFx* Fx = ASparkFx::Get(this))
	{
		Fx->Burst(Center, int32(160 * Size), 300.0f, 2400.0f * Size + 600.0f, 0.8f, 9.0f, Fight::Ember * 36.0f, -900.0f, FVector(0, 0, 300.0f));
		Fx->Burst(Center, int32(70 * Size), 100.0f, 1100.0f, 0.5f, 14.0f, FLinearColor(1.0f, 0.85f, 0.6f) * 40.0f, 0.0f);
		Fx->Burst(Center, int32(40 * Size), 80.0f, 520.0f, 1.6f, 16.0f, Fight::Smoke, 120.0f);
	}
	SpawnDebris(Center, int32(14 * Size), 1500.0f * Size + 400.0f, FVector(0, 0, 500.0f));
	FlashLight(Center, FLinearColor(1.0f, 0.6f, 0.25f), 5000.0f * Size, 3000.0f, 0.4f);
	if (Player)
	{
		Player->Shake(FMath::Clamp(1.2f - Fight::Dist2(Player->GetActorLocation(), Center) / 2600.0f, 0.0f, 1.0f) * (0.4f + 0.6f * Size));
	}
	FSparkEvents::Send(ESparkEvent::Explosion, Size, Center);
}

void ASparkLevel::BreakBlock(FBreakable& B, const FVector& Push)
{
	B.bAlive = false;
	B.Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (B.Visual)
	{
		B.Visual->SetVisibility(false, true);
	}
	else
	{
		B.Box->SetVisibility(false);
	}
	Rows[B.Y][B.X] = TEXT(' ');
	const FVector At = CellCenter(B.X, B.Y);
	SpawnDebris(At, 7, 800.0f, Push);
	if (ASparkFx* Fx = ASparkFx::Get(this))
	{
		Fx->Burst(At, 22, 100.0f, 900.0f, 0.5f, 5.0f, Fight::Ember * 20.0f, -900.0f, Push * 0.5f);
		Fx->Burst(At, 10, 60.0f, 300.0f, 1.0f, 12.0f, Fight::Smoke, -100.0f);
	}
	FSparkEvents::Send(ESparkEvent::Break, 0.0f, At);
}

bool ASparkLevel::GrappleTrace(const FVector& From, const FVector& Dir, float Range, FVector& OutPoint, bool& bOutEnemy) const
{
	bOutEnemy = false;
	for (float Along = 90.0f; Along < Range; Along += 22.0f)
	{
		const FVector At = From + Dir * Along;
		for (const FEnemy& E : Enemies)
		{
			const Fight::FKind& K = Fight::Of(static_cast<int32>(E.Kind));
			if (E.bAlive && E.Spawn <= 0.0f && Fight::Dist2(E.Pos + FVector(0, 0, K.CenterZ), At) < K.Half.X + 18.0f)
			{
				OutPoint = E.Pos + FVector(0, 0, K.CenterZ);
				bOutEnemy = true;
				return true;
			}
		}
		const TCHAR C = CellAt(At);
		if (C == '#' || C == '+' || C == '-')
		{
			if (Along < 170.0f)
			{
				return false;   // too close to be worth a tether
			}
			OutPoint = From + Dir * (Along - 34.0f);
			return true;
		}
	}
	return false;
}

// ---------------------------------------------------------------------------------------------
// Questions from the autopilot, the HUD and the sound

bool ASparkLevel::NearestTarget(const FVector& From, float Range, FVector& OutPos, bool& bOutShield, ESparkPolarity& OutShield, float& OutHealth) const
{
	float Best = Range;
	bool bFound = false;
	for (const FEnemy& E : Enemies)
	{
		if (!E.bAlive || E.Spawn > 0.0f)
		{
			continue;
		}
		const FVector At = E.Pos + FVector(0, 0, Fight::Of(static_cast<int32>(E.Kind)).CenterZ);
		const float D = Fight::Dist2(At, From);
		if (D < Best && ClearLine(From, At))
		{
			Best = D;
			OutPos = At;
			bOutShield = E.bShield;
			OutShield = E.Shield;
			OutHealth = E.Health;
			bFound = true;
		}
	}
	if (IsBossActive() && Boss.Death <= 0.0f && (!bFound || Best > 700.0f) && Fight::Dist2(Boss.Pos, From) < Range * 1.6f)
	{
		OutPos = Boss.Pos;
		bOutShield = false;
		OutHealth = Boss.Health;
		// Which plate is in the way? Its color cannot be used.
		const float Angle = FMath::Atan2(From.Z - Boss.Pos.Z, From.X - Boss.Pos.X);
		for (int32 i = 0; i < 3; ++i)
		{
			if (FMath::Abs(FMath::FindDeltaAngleRadians(Angle, Boss.Orbit + i * (2.0f * PI / 3.0f))) < 0.8f)
			{
				bOutShield = true;
				OutShield = Boss.ShieldColors[i];
			}
		}
		bFound = true;
	}
	return bFound;
}

int32 ASparkLevel::CountEnemies(const FVector& From, float Range) const
{
	int32 Count = 0;
	for (const FEnemy& E : Enemies)
	{
		Count += (E.bAlive && E.Spawn <= 0.0f && Fight::Dist2(E.Pos, From) < Range) ? 1 : 0;
	}
	return Count;
}

int32 ASparkLevel::CountShots(const FVector& From, float Range) const
{
	int32 Count = 0;
	for (const FShot& S : Shots)
	{
		Count += (S.bActive && !S.bFriendly && Fight::Dist2(S.Pos, From) < Range) ? 1 : 0;
	}
	return Count;
}

bool ASparkLevel::BarrelWorthShooting(const FVector& From, float Range, FVector& OutPos) const
{
	for (const FBarrel& B : Barrels)
	{
		const FVector At = B.Pos + FVector(0, 0, 55.0f);
		const float D = Fight::Dist2(At, From);
		if (B.bAlive && B.Fuse < 0.0f && D < Range && D > 420.0f && CountEnemies(At, 330.0f) >= 1 && ClearLine(From, At))
		{
			OutPos = At;
			return true;
		}
	}
	return false;
}

bool ASparkLevel::GetActiveArena(FBox& OutBounds) const
{
	if (ActiveArena >= 0)
	{
		OutBounds = Arenas[ActiveArena].Bounds;
		return true;
	}
	return false;
}

int32 ASparkLevel::GetEnemiesLeft() const
{
	int32 Count = 0;
	for (const FEnemy& E : Enemies)
	{
		Count += (E.bAlive && E.bDynamic && E.Arena == ActiveArena && ActiveArena >= 0) ? 1 : 0;
	}
	return Count;
}

// ---------------------------------------------------------------------------------------------
// Arenas: the gates slam, the waves come, the gates open

void ASparkLevel::UpdateArenas(ASparkCharacter* Player, float DeltaTime)
{
	const FVector P = Player->GetActorLocation();
	const bool bPlayerLive = !Player->IsDead() && !Player->IsFinished();
	auto SetGates = [this](int32 ArenaIndex, bool bOpen)
	{
		for (FDoor& D : Doors)
		{
			if (D.Group == 100 + ArenaIndex)
			{
				D.bOpen = bOpen;
			}
		}
	};
	auto SpawnWave = [this](int32 ArenaIndex)
	{
		FArena& A = Arenas[ArenaIndex];
		const FString& Wave = A.Waves[A.Wave - 1];
		int32 Hatch = 0;
		for (int32 i = 0; i < Wave.Len(); ++i)
		{
			EEnemy Kind = EEnemy::Swarmer;
			switch (Wave[i])
			{
			case 'm': Kind = EEnemy::Mite; break;
			case 'v': Kind = EEnemy::Sentry; break;
			case 'w': Kind = EEnemy::Hunter; break;
			case 't': Kind = EEnemy::Turret; break;
			case 'T': Kind = EEnemy::Storm; break;
			case 'M': Kind = EEnemy::Bomber; break;
			case 'X': Kind = EEnemy::Brute; break;
			default: break;
			}
			const bool bGround = Kind == EEnemy::Mite || Kind == EEnemy::Turret || Kind == EEnemy::Storm || Kind == EEnemy::Brute;
			FVector At;
			if (bGround)
			{
				// Somewhere on the arena floor, not on top of the robot.
				At = FVector(Random.FRandRange(A.Bounds.Min.X + 150.0f, A.Bounds.Max.X - 150.0f), 0.0f, A.Bounds.Min.Z + 60.0f);
				At.Z = FMath::Max(FloorBelow(At.X, A.Bounds.Min.Z + 250.0f), A.Bounds.Min.Z) + 50.0f;
			}
			else if (A.Hatches.Num() > 0 && i % 3 != 2)
			{
				At = A.Hatches[Hatch++ % A.Hatches.Num()] + FVector(Random.FRandRange(-70.0f, 70.0f), 0.0f, Random.FRandRange(-70.0f, 70.0f));
			}
			else
			{
				At = FVector(Random.FRandRange(A.Bounds.Min.X + 150.0f, A.Bounds.Max.X - 150.0f), 0.0f, Random.FRandRange(A.Bounds.GetCenter().Z, A.Bounds.Max.Z - 120.0f));
			}
			const int32 Spawned = SpawnEnemy(Kind, At, true, ArenaIndex, 0.45f + 0.045f * i);
			if (Kind == EEnemy::Sentry && Enemies.IsValidIndex(Spawned))
			{
				// Sentries come down from the hatches to a post within reach, instead of camping under the roof.
				Enemies[Spawned].Home = FVector(FMath::Clamp(At.X + Random.FRandRange(-300.0f, 300.0f), A.Bounds.Min.X + 200.0f, A.Bounds.Max.X - 200.0f), 0.0f, A.Bounds.Min.Z + Random.FRandRange(330.0f, 640.0f));
			}
		}
		FSparkEvents::Send(ESparkEvent::WaveStart, static_cast<float>(A.Wave));
	};

	for (int32 Index = 0; Index < Arenas.Num(); ++Index)
	{
		FArena& A = Arenas[Index];
		// Lockdown lighting: the room turns red and throbs until the last one is dead, then breathes out green.
		A.Glow = FMath::FInterpTo(A.Glow, A.State == 1 ? 1.0f : 0.0f, DeltaTime, A.State == 1 ? 5.0f : 1.2f);
		if (A.Alarm)
		{
			A.Alarm->SetLightColor(A.State == 2 ? FLinearColor(0.3f, 1.0f, 0.5f) : Fight::Red);
			A.Alarm->SetIntensity(A.Glow * (1500.0f + 900.0f * FMath::Sin(Time * 7.0f)) * Spark::Palette().Alarm);
		}
		if (A.State == 0)
		{
			if (bPlayerLive && ActiveArena < 0 && P.X > A.Bounds.Min.X + 190.0f && P.X < A.Bounds.Max.X - 190.0f && P.Z > A.Bounds.Min.Z && P.Z < A.Bounds.Max.Z)
			{
				A.State = 1;
				A.Wave = 1;
				ActiveArena = Index;
				SetGates(Index, false);
				Player->Shake(0.6f);
				FSparkEvents::Send(ESparkEvent::ArenaStart, static_cast<float>(A.Waves.Num()));
				SpawnWave(Index);
			}
		}
		else if (A.State == 1)
		{
			// A wave that will not end is a bug in the level or the enemy: say what is still standing.
			A.Clock += DeltaTime;
			if (A.Clock > A.NextLog)
			{
				A.NextLog += 15.0f;
				for (const FEnemy& E : Enemies)
				{
					if (E.bAlive && E.bDynamic && E.Arena == ActiveArena)
					{
						UE_LOG(LogTemp, Display, TEXT("LogSpark: arena %d wave %d drags (%.0f s): kind %d at %.1f,%.1f health %.1f shield %d spawn %.1f, robot at %.1f,%.1f"), Index, A.Wave, A.Clock,
							static_cast<int32>(E.Kind), E.Pos.X / Spark::Cell, E.Pos.Z / Spark::Cell, E.Health, E.bShield ? 1 + static_cast<int32>(E.Shield) : 0, E.Spawn, P.X / Spark::Cell, P.Z / Spark::Cell);
					}
				}
			}
			if (GetEnemiesLeft() == 0)
			{
				A.Timer += DeltaTime;
				if (A.Timer > 0.9f)
				{
					A.Timer = 0.0f;
					A.Clock = 0.0f;
					A.NextLog = 30.0f;
					if (A.Wave < A.Waves.Num())
					{
						++A.Wave;
						SpawnWave(Index);
					}
					else
					{
						A.State = 2;
						ActiveArena = -1;
						SetGates(Index, true);
						Player->AddEnergy(0.5f);
						Player->AddScore(2000);
						Player->AddLumen(40);
						DropPickup(0, FVector(A.Bounds.GetCenter().X, 0.0f, A.Bounds.Min.Z + 160.0f));
						FSparkEvents::Send(ESparkEvent::ArenaClear);
					}
				}
			}
			else
			{
				A.Timer = 0.0f;
			}
		}
	}
}

// ---------------------------------------------------------------------------------------------
// The boss: The Warden

void ASparkLevel::DamageBoss(float Damage, ASparkCharacter* Player)
{
	if (!Boss.bActive || Boss.bDead || Boss.Death > 0.0f)
	{
		return;
	}
	Boss.Health -= Damage;
	Boss.Flash = 1.0f;
	if (ASparkFx* Fx = ASparkFx::Get(this))
	{
		Fx->Burst(Boss.Pos + FVector(FMath::FRandRange(-90.0f, 90.0f), 0, FMath::FRandRange(-90.0f, 90.0f)), 5, 100.0f, 700.0f, 0.3f, 5.0f, Fight::Ember * 28.0f, -500.0f);
	}
	if (Player)
	{
		Player->AddEnergy(0.012f * Damage);
	}
	if (Boss.Health <= 0.0f)
	{
		Boss.Health = 0.0f;
		Boss.Death = 0.001f;
	}
}

void ASparkLevel::UpdateBoss(ASparkCharacter* Player, const FBox& PlayerBox, float DeltaTime)
{
	if (!Boss.bPresent || Boss.bDead)
	{
		return;
	}
	ASparkFx* Fx = ASparkFx::Get(this);
	const FVector P = Player->GetActorLocation();
	const bool bPlayerLive = !Player->IsDead() && !Player->IsFinished();
	auto SetGates = [this](bool bOpen)
	{
		for (FDoor& D : Doors)
		{
			if (D.Group == 99)
			{
				D.bOpen = bOpen;
			}
		}
	};

	if (!Boss.bActive)
	{
		// Asleep: a dim eye in the dark, until the robot comes close.
		if (Boss.Eye)
		{
			Boss.Eye->SetScalarParameterValue(TEXT("Intensity"), 1.5f + FMath::Sin(Time * 1.3f));
		}
		if (bPlayerLive && FMath::Abs(P.X - Boss.Home.X) < 1250.0f && FMath::Abs(P.Z - Boss.Home.Z) < 1300.0f)
		{
			Boss.bActive = true;
			Boss.Health = Boss.MaxHealth;
			Boss.Phase = 1;
			Boss.Clock = 0.0f;
			Boss.TimerA = 2.4f;
			Boss.TimerB = 3.2f;
			Boss.TimerC = 0.0f;
			Boss.TimerD = 5.0f;
			SetGates(false);
			Player->Shake(1.0f);
			FSparkEvents::Send(ESparkEvent::BossStart);
			Boss.Said = 1;
			Boss.SaidAt = 0.0f;
			FSparkEvents::Send(ESparkEvent::LampLine, 1.0f, Boss.Pos);
			FlashLight(Boss.Pos, Fight::Red, 9000.0f, 4000.0f, 1.2f);
		}
		return;
	}

	Boss.Clock += DeltaTime;
	Boss.Flash = FMath::Max(0.0f, Boss.Flash - DeltaTime * 5.0f);

	// Dying: it comes apart in a chain of explosions, then one great one.
	if (Boss.Death > 0.0f)
	{
		const float Before = Boss.Death;
		Boss.Death += DeltaTime;
		if (FMath::FloorToInt(Before / 0.16f) != FMath::FloorToInt(Boss.Death / 0.16f))
		{
			Explode(Boss.Pos + FVector(FMath::FRandRange(-260.0f, 260.0f), 0, FMath::FRandRange(-260.0f, 260.0f)), FMath::FRandRange(0.3f, 0.7f), nullptr);
			Player->Shake(0.7f);
		}
		for (FShot& S : Shots)
		{
			S.Life = S.bFriendly ? S.Life : FMath::Min(S.Life, 0.2f);
		}
		if (Boss.Core)
		{
			Boss.Core->SetWorldLocation(Boss.Pos + FVector(FMath::Sin(Time * 70.0f) * 9.0f, 0, FMath::Sin(Time * 83.0f) * 9.0f - 40.0f * Boss.Death));
		}
		if (Boss.Eye)
		{
			Boss.Eye->SetScalarParameterValue(TEXT("Intensity"), 30.0f + 60.0f * FMath::Abs(FMath::Sin(Time * 30.0f)));
		}
		if (Boss.Death > 3.0f)
		{
			Boss.bDead = true;
			for (float Off : { -220.0f, 0.0f, 220.0f })
			{
				Explode(Boss.Pos + FVector(Off, 0, FMath::FRandRange(-80.0f, 80.0f)), 1.0f, nullptr);
			}
			SpawnDebris(Boss.Pos, 60, 2200.0f, FVector(0, 0, 600.0f));
			FlashLight(Boss.Pos, FLinearColor(1.0f, 0.8f, 0.6f), 14000.0f, 6000.0f, 1.2f);
			if (Boss.Core) { Boss.Core->SetVisibility(false, true); }
			if (Boss.RingMesh) { Boss.RingMesh->SetVisibility(false, true); }
			for (USceneComponent* Shield : Boss.Shields)
			{
				if (Shield) { Shield->SetVisibility(false, true); }
			}
			Boss.Light->SetIntensity(0.0f);
			for (FEnemy& E : Enemies)
			{
				if (E.bAlive && E.bDynamic)
				{
					KillEnemy(E, nullptr, false);
				}
			}
			SetGates(true);
			Player->Shake(1.0f);
			Player->AddScore(10000);
			FSparkEvents::Send(ESparkEvent::BossDown, 0.0f, Boss.Pos);
		}
		return;
	}

	// Phases: at two thirds and one third it changes its mind.
	const float Part = Boss.Health / Boss.MaxHealth;
	const int32 Want = Part > 0.66f ? 1 : (Part > 0.33f ? 2 : 3);
	if (Want > Boss.Phase)
	{
		Boss.Phase = Want;
		Boss.TimerA = 2.0f;
		Boss.TimerB = 2.6f;
		Boss.TimerD = 1.0f;
		Blast(Boss.Pos, 2400.0f, 0.0f, 0, true, Player);
		Player->Shake(0.9f);
		FlashLight(Boss.Pos, Fight::Red, 14000.0f, 5000.0f, 0.8f);
		if (Fx)
		{
			Fx->Burst(Boss.Pos, 220, 400.0f, 2600.0f, 0.9f, 8.0f, Fight::Red * 34.0f, 0.0f);
		}
		FSparkEvents::Send(ESparkEvent::BossPhase, static_cast<float>(Want));
	}
	const int32 Ph = Boss.Phase;
	// It talks as it loses: eight lines, each when the fight has got that far, never on top of each other.
	if (Boss.Said >= 1 && Boss.Said < 8 && Boss.Clock - Boss.SaidAt > 5.5f)
	{
		const float Due[] = { 2.0f, 2.0f, 0.84f, 0.66f, 0.5f, 0.33f, 0.18f, 0.07f };
		if (Boss.Said == 1 ? Boss.Clock > 8.0f : Part <= Due[Boss.Said])
		{
			++Boss.Said;
			Boss.SaidAt = Boss.Clock;
			FSparkEvents::Send(ESparkEvent::LampLine, static_cast<float>(Boss.Said), Boss.Pos);
		}
	}

	// It drifts, wider and faster as it gets angrier.
	const float Sway = Ph == 1 ? 160.0f : (Ph == 2 ? 420.0f : 680.0f);
	Boss.Pos = Boss.Home + FVector(FMath::Sin(Boss.Clock * (0.35f + 0.12f * Ph)) * Sway, 0.0f, FMath::Sin(Boss.Clock * 0.9f) * 70.0f);
	Boss.Ring += DeltaTime * (0.5f + 0.45f * Ph);
	Boss.Orbit += DeltaTime * (0.6f + 0.35f * Ph);
	if (FMath::FloorToInt((Boss.Clock - DeltaTime) / 6.0f) != FMath::FloorToInt(Boss.Clock / 6.0f))
	{
		for (ESparkPolarity& C : Boss.ShieldColors)
		{
			C = Spark::Other(C);
		}
	}

	if (bPlayerLive)
	{
		// A: rings of bolts from the nozzles, each ring one color, alternating. Match it or thread it.
		Boss.TimerA -= DeltaTime;
		if (Boss.TimerA <= 0.0f)
		{
			Boss.TimerA = Ph == 1 ? 2.1f : (Ph == 2 ? 1.7f : 1.3f);
			const int32 Count = Ph == 1 ? 16 : (Ph == 2 ? 20 : 24);
			const ESparkPolarity Color = (Boss.Volleys++ % 2 == 0) ? ESparkPolarity::Amber : ESparkPolarity::Cyan;
			// Every third ring is woven from both colors: no single light swallows it.
			const bool bWoven = Boss.Volleys % 3 == 0;
			for (int32 i = 0; i < Count; ++i)
			{
				const float Angle = Boss.Ring + i * (2.0f * PI / Count);
				EnemyFire(Boss.Pos + Fight::Dir2(Angle) * 250.0f, Angle, 330.0f + 50.0f * Ph, bWoven && i % 2 == 1 ? Spark::Other(Color) : Color);
			}
		}
		// B: aimed bursts.
		Boss.TimerB -= DeltaTime;
		if (Boss.TimerB <= 0.0f)
		{
			Boss.TimerB = Ph == 1 ? 1.7f : (Ph == 2 ? 1.3f : 0.95f);
			const float Aim = FMath::Atan2(P.Z - Boss.Pos.Z, P.X - Boss.Pos.X);
			// It learns: the aimed bolts come in the color the robot is not wearing.
			const ESparkPolarity Color = Spark::Other(Polarity);
			const int32 Half = Ph == 3 ? 2 : 1;
			for (int32 i = -Half; i <= Half; ++i)
			{
				EnemyFire(Boss.Pos + Fight::Dir2(Aim) * 150.0f, Aim + i * 0.13f, 700.0f, Color);
			}
		}
		// C: from the second phase on, spiral arms, a few seconds on and a few off.
		if (Ph >= 2 && FMath::Fmod(Boss.Clock, 6.5f) < 3.6f)
		{
			Boss.TimerC -= DeltaTime;
			if (Boss.TimerC <= 0.0f)
			{
				Boss.TimerC = Ph == 2 ? 0.13f : 0.1f;
				Boss.Spiral += 0.24f;
				EnemyFire(Boss.Pos + Fight::Dir2(Boss.Spiral) * 160.0f, Boss.Spiral, 380.0f, ESparkPolarity::Amber);
				EnemyFire(Boss.Pos + Fight::Dir2(Boss.Spiral + PI) * 160.0f, Boss.Spiral + PI, 380.0f, ESparkPolarity::Cyan);
				if (Ph == 3)
				{
					EnemyFire(Boss.Pos + Fight::Dir2(-Boss.Spiral) * 160.0f, -Boss.Spiral + PI * 0.5f, 340.0f, ESparkPolarity::Cyan);
				}
			}
		}
		// D: it calls for help.
		Boss.TimerD -= DeltaTime;
		if (Ph >= 2 && Boss.TimerD <= 0.0f)
		{
			Boss.TimerD = Ph == 2 ? 8.0f : 6.5f;
			int32 Alive = 0;
			for (const FEnemy& E : Enemies)
			{
				Alive += (E.bAlive && E.bDynamic) ? 1 : 0;
			}
			if (Alive < 10)
			{
				for (int32 i = 0; i < 5; ++i)
				{
					SpawnEnemy(EEnemy::Swarmer, Boss.Pos + Fight::Dir2(i * 1.26f) * 320.0f, true, -1, 0.3f + 0.1f * i);
				}
				for (int32 i = 0; i < (Ph == 3 ? 2 : 0); ++i)
				{
					SpawnEnemy(EEnemy::Bomber, Boss.Pos + FVector(i == 0 ? -500.0f : 500.0f, 0, 150.0f), true, -1, 0.5f);
				}
			}
		}
		// Touching it is a bad idea, unless you are a beam.
		if (Fight::Dist2(P, Boss.Pos) < Fight::BossRadius + 30.0f)
		{
			if (Player->IsStriking())
			{
				if (Boss.Flash < 0.3f)
				{
					DamageBoss(Fight::StrikeDamage, Player);
				}
			}
			else
			{
				Player->Hurt(1, Boss.Pos);
			}
		}
	}

	// Looks.
	const float Shudder = Boss.Flash * 6.0f;
	if (Boss.Core)
	{
		Boss.Core->SetWorldLocationAndRotation(Boss.Pos + FVector(FMath::Sin(Time * 90.0f) * Shudder, 0, FMath::Cos(Time * 70.0f) * Shudder),
			FRotator(FMath::Clamp((P.Z - Boss.Pos.Z) * 0.012f, -14.0f, 14.0f), FMath::Clamp((P.X - Boss.Pos.X) * -0.012f, -20.0f, 20.0f), 0.0f));
	}
	if (Boss.RingMesh)
	{
		Boss.RingMesh->SetWorldLocationAndRotation(Boss.Pos, FRotator(FMath::RadiansToDegrees(Boss.Ring), 0.0f, 0.0f));
	}
	for (int32 i = 0; i < 3; ++i)
	{
		if (Boss.Shields[i])
		{
			Boss.Shields[i]->SetWorldLocationAndRotation(Boss.Pos, FRotator(FMath::RadiansToDegrees(Boss.Orbit + i * (2.0f * PI / 3.0f)), 0.0f, 0.0f));
		}
		if (Boss.ShieldMids[i])
		{
			Boss.ShieldMids[i]->SetVectorParameterValue(TEXT("Color"), Spark::Color(Boss.ShieldColors[i]));
		}
	}
	if (Boss.Eye)
	{
		Boss.Eye->SetScalarParameterValue(TEXT("Intensity"), 6.0f + 2.0f * Ph + 3.0f * FMath::Sin(Time * (3.0f + 2.0f * Ph)) + 40.0f * Boss.Flash);
		Boss.Eye->SetVectorParameterValue(TEXT("Color"), FMath::Lerp(Fight::Red, FLinearColor::White, Boss.Flash));
	}
	Boss.Light->SetWorldLocation(Boss.Pos + FVector(0, 320.0f, 0));
	Boss.Light->SetIntensity(700.0f + 300.0f * Ph + 3000.0f * Boss.Flash);
}

// ---------------------------------------------------------------------------------------------
// Build

void ASparkLevel::BuildCombat()
{
	UStaticMesh* Cube = Spark::Shape(TEXT("Cube"));
	UStaticMesh* Sphere = Spark::Shape(TEXT("Sphere"));
	UMaterialInterface* Dark = Spark::Material(TEXT("MI_Hull_Dark"));
	UMaterialInterface* Rust = Spark::Material(TEXT("MI_Hull_Rust"));

	// Every bolt in the air is one instance of a glowing sphere.
	ShotInstances = NewObject<UInstancedStaticMeshComponent>(this);
	ShotInstances->SetStaticMesh(Sphere);
	if (UMaterialInterface* Mat = Spark::Material(TEXT("M_GlowInst")))
	{
		ShotInstances->SetMaterial(0, Mat);
	}
	ShotInstances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ShotInstances->SetCastShadow(false);
	ShotInstances->NumCustomDataFloats = 3;
	ShotInstances->SetMobility(EComponentMobility::Movable);
	ShotInstances->SetupAttachment(GetRootComponent());
	ShotInstances->RegisterComponent();
	Shots.SetNum(Fight::ShotPool);
	ShotXf.Init(FTransform(FQuat::Identity, FVector(0, 0, -100000.0f), FVector::ZeroVector), Fight::ShotPool);
	ShotInstances->AddInstances(ShotXf, false, true);

	// Debris: torn plate and pipe, thrown around by everything that breaks.
	const TCHAR* DebrisNames[DebrisKinds] = { TEXT("debris_a"), TEXT("debris_b"), TEXT("debris_c") };
	for (int32 Kind = 0; Kind < DebrisKinds; ++Kind)
	{
		UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this);
		UStaticMesh* Mesh = Spark::KitMesh(DebrisNames[Kind]);
		C->SetStaticMesh(Mesh ? Mesh : Cube);
		if (!Mesh)
		{
			C->SetMaterial(0, Kind == 1 ? Rust : Dark);
		}
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->SetMobility(EComponentMobility::Movable);
		C->SetupAttachment(GetRootComponent());
		C->RegisterComponent();
		Debris[Kind].SetNum(Fight::DebrisPool);
		DebrisXf[Kind].Init(FTransform(FQuat::Identity, FVector(0, 0, -100000.0f), FVector::ZeroVector), Fight::DebrisPool);
		C->AddInstances(DebrisXf[Kind], false, true);
		DebrisInstances[Kind] = C;
	}
	for (int32 i = 0; i < 8; ++i)
	{
		FFlash F;
		F.Light = AddLight(FVector(0, 0, -100000.0f), FLinearColor::White, 0.0f, 2000.0f);
		F.Time = 10.0f;
		Flashes.Add(F);
	}

	TArray<FVector> Hatches;
	for (int32 Y = 0; Y < Height; ++Y)
	{
		for (int32 X = 0; X < Width; ++X)
		{
			const TCHAR Ch = Cell(X, Y);
			const FVector C = CellCenter(X, Y);
			const float Floor = Y * Spark::Cell;
			switch (Ch)
			{
			case 'm': SpawnEnemy(EEnemy::Mite, C, false); break;
			case 'v': SpawnEnemy(EEnemy::Sentry, C, false); break;
			case 'w': SpawnEnemy(EEnemy::Hunter, C, false); break;
			case 't': SpawnEnemy(EEnemy::Turret, C, false); break;
			case 'T': SpawnEnemy(EEnemy::Storm, C, false); break;
			case 'M': SpawnEnemy(EEnemy::Bomber, C, false); break;
			case 'X': SpawnEnemy(EEnemy::Brute, C, false); break;
			case 'z':
				for (int32 i = 0; i < 5; ++i)
				{
					SpawnEnemy(EEnemy::Swarmer, C + Fight::Dir2(i * 1.26f) * 70.0f, false);
				}
				break;

			case '&':
			{
				FBarrel B;
				B.Pos = FVector(C.X, 0.0f, Floor);
				B.Mesh = HasKit(TEXT("barrel_explosive")) ? AddKit(TEXT("barrel_explosive"), FTransform(B.Pos + FVector(0, -30.0f, 0)))
					: AddMesh(Spark::Shape(TEXT("Cylinder")), FTransform(FQuat::Identity, B.Pos + FVector(0, -30.0f, 55.0f), FVector(0.8f, 0.8f, 1.1f)), Spark::Material(TEXT("MI_Kit_Hazard_Paint")), false);
				Barrels.Add(B);
				break;
			}

			case '+':
			{
				FBreakable B;
				B.X = X;
				B.Y = Y;
				B.Box = AddMesh(Cube, FTransform(FQuat::Identity, FVector(C.X, (Spark::FrontY + Spark::BackY) * 0.5f, C.Z), FVector(1.0f, (Spark::FrontY - Spark::BackY) / 100.0f, 1.0f)), Rust, true);
				if (HasKit(TEXT("block_breakable")))
				{
					B.Visual = AddKit(TEXT("block_breakable"), FTransform(FVector(X * Spark::Cell, 0.0f, Floor)));
					B.Box->SetVisibility(false);
					B.Box->SetHiddenInGame(true);
					B.Box->bCastHiddenShadow = true;
				}
				BreakableAt.Add(Y * Width + X, Breakables.Num());
				Breakables.Add(B);
				break;
			}

			case 'N':
				Hatches.Add(C);
				if (HasKit(TEXT("spawner_hatch")))
				{
					AddKit(TEXT("spawner_hatch"), FTransform(FQuat::Identity, C + FVector(0, -210.0f, 0), FVector(1.3f)));
				}
				AddLight(C + FVector(0, 40.0f, 0), Fight::Red, 26.0f, 520.0f);
				break;

			case '{':
			{
				// An arena gate: open until the fight starts.
				if (Cell(X, Y - 1) == '{')
				{
					break;
				}
				FDoor D;
				D.Group = 99;
				D.H = 1;
				while (Cell(X, Y + D.H) == '{') { ++D.H; }
				D.Base = FVector(C.X, 0.0f, Floor);
				D.bOpen = true;
				D.Open = 1.0f;
				D.Box = AddMesh(Cube, FTransform(FQuat::Identity, FVector(C.X, -100.0f, Floor + D.H * Spark::Cell * 0.5f), FVector(0.6f, 4.0f, D.H)), Dark, true);
				D.Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				if (HasKit(TEXT("door_segment_1")))
				{
					D.Box->SetVisibility(false);
					D.Box->SetHiddenInGame(true);
					for (int32 i = 0; i < D.H; ++i)
					{
						USceneComponent* Segment = AddKit(TEXT("door_segment_1"), FTransform(D.Base + FVector(0, 0, i * Spark::Cell)));
						if (!D.Visual)
						{
							D.Visual = Segment;
						}
						else if (Segment)
						{
							Segment->AttachToComponent(D.Visual, FAttachmentTransformRules::KeepWorldTransform);
						}
					}
					if (D.Visual)
					{
						D.Visual->SetWorldLocation(D.Base + FVector(0, 0, D.H * Spark::Cell - 12.0f));
					}
					AddKit(TEXT("door_frame_cap"), FTransform(D.Base + FVector(0, 0, D.H * Spark::Cell)));
				}
				else
				{
					D.Box->SetWorldLocation(FVector(C.X, -100.0f, Floor + D.H * Spark::Cell * 1.5f));
				}
				D.Light = AddLight(D.Base + FVector(0.0f, 150.0f, D.H * Spark::Cell * 0.5f), FLinearColor(0.3f, 1.0f, 0.5f), 20.0f, 520.0f);
				Doors.Add(D);
				break;
			}

			case 'J':
			case 'I':
			case 'h':
			{
				FPickup K;
				K.Type = Ch == 'h' ? 0 : (Ch == 'J' ? 1 : 2);
				K.Pos = C;
				K.Phase = Random.FRandRange(0.0f, 6.28f);
				const TCHAR* Names[] = { TEXT("pickup_health"), TEXT("pickup_scatter"), TEXT("pickup_lance") };
				K.Mesh = HasKit(Names[K.Type]) ? AddKit(Names[K.Type], FTransform(FQuat::Identity, C, FVector(K.Type == 0 ? 1.5f : 2.0f)), false)
					: AddKit(K.Type == 0 ? TEXT("mote_lantern") : TEXT("crystal_dash"), FTransform(FQuat::Identity, C, FVector(K.Type == 0 ? 1.4f : 1.6f)), false);
				K.Light = AddLight(C + FVector(0, 80.0f, 0), K.Type == 0 ? FLinearColor(0.4f, 1.0f, 0.6f) : FLinearColor(1.0f, 0.9f, 0.7f), K.Type == 0 ? 40.0f : 110.0f, 620.0f);
				Pickups.Add(K);
				break;
			}

			case 'Q':
			{
				Boss.bPresent = true;
				Boss.Home = Boss.Pos = C;
				Boss.Health = Boss.MaxHealth = Fight::BossHealth;
				Boss.Eye = NewGlow(Fight::Red, 2.0f);
				if (HasKit(TEXT("warden_core")))
				{
					Boss.Core = AddKit(TEXT("warden_core"), FTransform(C));
					Boss.RingMesh = AddKit(TEXT("warden_ring"), FTransform(C));
				}
				else
				{
					Boss.Core = AddMesh(Sphere, FTransform(FQuat::Identity, C, FVector(2.6f)), Spark::Material(TEXT("MI_Kit_Enemy_Shell")), false);
					Boss.RingMesh = AddKit(TEXT("gear_large"), FTransform(FQuat::Identity, C + FVector(0, -60.0f, 0), FVector(0.95f)));
					USceneComponent* Pupil = AddMesh(Sphere, FTransform(FQuat::Identity, C + FVector(0, 110.0f, 0), FVector(1.1f, 0.6f, 1.1f)), Boss.Eye, false, false);
					Pupil->AttachToComponent(Boss.Core, FAttachmentTransformRules::KeepWorldTransform);
				}
				Fight::SetSlot(Boss.Core, TEXT("Emissive_Enemy"), Boss.Eye);
				Fight::SetSlot(Boss.RingMesh, TEXT("Emissive_Enemy"), Boss.Eye);
				for (int32 i = 0; i < 3; ++i)
				{
					Boss.ShieldMids[i] = NewGlow(Spark::Color(Boss.ShieldColors[i]), 5.0f);
					Boss.Shields[i] = HasKit(TEXT("warden_shield")) ? AddKit(TEXT("warden_shield"), FTransform(C))
						: AddMesh(Cube, FTransform(FQuat::Identity, C, FVector(0.3f, 0.6f, 2.4f)), Boss.ShieldMids[i], false, false);
					Fight::SetSlot(Boss.Shields[i], TEXT("Emissive_Core"), Boss.ShieldMids[i]);
				}
				Boss.Light = AddLight(C + FVector(0, 320.0f, 0), Fight::Red, 300.0f, 3600.0f);
				break;
			}

			default:
				break;
			}
		}
	}

	// Arenas, from the directive lines.
	for (const FString& Line : Directives)
	{
		TArray<FString> Words;
		Line.ParseIntoArray(Words, TEXT(" "), true);
		if (Words.Num() >= 6 && Words[0] == TEXT(";arena"))
		{
			FArena A;
			A.Bounds = FBox(FVector(FCString::Atof(*Words[1]) * Spark::Cell, -500.0f, FCString::Atof(*Words[3]) * Spark::Cell),
				FVector((FCString::Atof(*Words[2]) + 1.0f) * Spark::Cell, 500.0f, (FCString::Atof(*Words[4]) + 1.0f) * Spark::Cell));
			Words[5].ParseIntoArray(A.Waves, TEXT("|"), true);
			const FBox Wide = A.Bounds.ExpandBy(FVector(160.0f, 0.0f, 0.0f));
			for (const FVector& Hatch : Hatches)
			{
				if (Wide.IsInsideOrOn(Hatch))
				{
					A.Hatches.Add(Hatch);
				}
			}
			for (FDoor& D : Doors)
			{
				if (D.Group == 99 && D.Base.X > Wide.Min.X && D.Base.X < Wide.Max.X && D.Base.Z < A.Bounds.Max.Z && D.Base.Z + D.H * Spark::Cell > A.Bounds.Min.Z)
				{
					D.Group = 100 + Arenas.Num();
				}
			}
			A.Alarm = AddLight(FVector(A.Bounds.GetCenter().X, 380.0f, A.Bounds.Max.Z - 250.0f), Fight::Red, 0.0f, FMath::Max(3200.0f, A.Bounds.GetSize().X * 0.8f));
			Arenas.Add(A);
		}
		else if (Words.Num() >= 4 && Words[0] == TEXT(";give"))
		{
			// ;give x y augment_id : a part to salvage, unless the robot already carries it.
			const FName Id(*Words[3]);
			const TConstArrayView<FSparkAugment> All = SparkData::Augments();
			const int32 Index = All.IndexOfByPredicate([Id](const FSparkAugment& A) { return A.Id == Id; });
			if (Index != INDEX_NONE && !FSparkProfile::Get().Owns(Id))
			{
				FGift G;
				G.Id = Id;
				G.Index = Index;
				G.Pos = CellCenter(FCString::Atoi(*Words[1]), FCString::Atoi(*Words[2])) + FVector(0, 0, 20.0f);
				G.Phase = Random.FRandRange(0.0f, 6.28f);
				const TCHAR* MeshName = All[Index].Mesh;
				G.Mesh = (MeshName && HasKit(MeshName)) ? AddKit(MeshName, FTransform(FQuat::Identity, G.Pos, FVector(1.5f)), false)
					: AddKit(TEXT("crystal_dash"), FTransform(FQuat::Identity, G.Pos, FVector(2.0f)), false);
				G.Light = AddLight(G.Pos + FVector(0, 110.0f, 0), FLinearColor(1.0f, 0.82f, 0.5f), 160.0f, 900.0f);
				Gifts.Add(G);
			}
		}
		else if (Words.Num() >= 4 && Words[0] == TEXT(";say"))
		{
			// ;say x y n : the lamp speaks line n when the robot comes by.
			FSay S;
			S.Pos = CellCenter(FCString::Atoi(*Words[1]), FCString::Atoi(*Words[2]));
			S.Line = FCString::Atoi(*Words[3]);
			Says.Add(S);
		}
	}
	// Build the wave enemies now, asleep, so that a wave arriving costs nothing at the worst moment.
	int32 Need[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
	for (const FArena& A : Arenas)
	{
		for (const FString& Wave : A.Waves)
		{
			int32 Count[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
			for (int32 i = 0; i < Wave.Len(); ++i)
			{
				const TCHAR Ch = Wave[i];
				const EEnemy Kind = Ch == 'm' ? EEnemy::Mite : (Ch == 'v' ? EEnemy::Sentry : (Ch == 'w' ? EEnemy::Hunter : (Ch == 't' ? EEnemy::Turret : (Ch == 'T' ? EEnemy::Storm : (Ch == 'M' ? EEnemy::Bomber : (Ch == 'X' ? EEnemy::Brute : EEnemy::Swarmer))))));
				++Count[static_cast<int32>(Kind)];
			}
			for (int32 k = 0; k < 8; ++k)
			{
				Need[k] = FMath::Max(Need[k], Count[k]);
			}
		}
	}
	if (Boss.bPresent)
	{
		Need[static_cast<int32>(EEnemy::Swarmer)] = FMath::Max(Need[static_cast<int32>(EEnemy::Swarmer)], 12);
		Need[static_cast<int32>(EEnemy::Bomber)] = FMath::Max(Need[static_cast<int32>(EEnemy::Bomber)], 4);
	}
	TArray<int32> Asleep;
	for (int32 k = 0; k < 8; ++k)
	{
		for (int32 i = 0; i < Need[k]; ++i)
		{
			Asleep.Add(SpawnEnemy(static_cast<EEnemy>(k), FVector(-5000.0f - 200.0f * i, 0.0f, -50000.0f), true));
		}
	}
	for (int32 Index : Asleep)
	{
		Enemies[Index].bAlive = false;
		Enemies[Index].Spawn = 0.0f;
		ShowEnemy(Enemies[Index], false);
	}
	UE_LOG(LogTemp, Display, TEXT("LogSpark: combat: %d enemies, %d barrels, %d breakable, %d pickups, %d arenas, boss %d"),
		Enemies.Num(), Barrels.Num(), Breakables.Num(), Pickups.Num(), Arenas.Num(), Boss.bPresent ? 1 : 0);
}

// ---------------------------------------------------------------------------------------------
// Update

void ASparkLevel::ResetCombat()
{
	Burns.Reset();
	for (FEnemy& E : Enemies)
	{
		if (E.bDynamic)
		{
			E.bAlive = false;
			ShowEnemy(E, false);
		}
		else
		{
			E.bAlive = true;
			E.Pos = E.Home;
			E.Vel = FVector::ZeroVector;
			E.Health = E.MaxHealth;
			E.Fuse = -1.0f;
			E.Spawn = 0.0f;
			E.Timer = 1.0f;
			ShowEnemy(E, true);
			if (E.Body && E.Kind == EEnemy::Bomber)
			{
				E.Body->SetWorldScale3D(FVector(Fight::EnemyScale));
			}
		}
	}
	for (int32 i = 0; i < Shots.Num(); ++i)
	{
		Shots[i].bActive = false;
		ShotXf[i].SetScale3D(FVector::ZeroVector);
	}
	for (FBarrel& B : Barrels)
	{
		B.bAlive = true;
		B.Fuse = -1.0f;
		if (B.Mesh) { B.Mesh->SetVisibility(true, true); }
	}
	for (FBreakable& B : Breakables)
	{
		B.bAlive = true;
		B.Health = 2.0f;
		B.Box->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		if (B.Visual) { B.Visual->SetVisibility(true, true); } else { B.Box->SetVisibility(true); }
		Rows[B.Y][B.X] = TEXT('+');
	}
	for (int32 Index = 0; Index < Arenas.Num(); ++Index)
	{
		if (Arenas[Index].State == 1)
		{
			Arenas[Index].State = 0;
			Arenas[Index].Wave = 0;
			Arenas[Index].Timer = 0.0f;
			for (FDoor& D : Doors)
			{
				if (D.Group == 100 + Index)
				{
					D.bOpen = true;
				}
			}
		}
	}
	ActiveArena = -1;
	if (Boss.bPresent && Boss.bActive && !Boss.bDead)
	{
		// It goes back to sleep and the fight starts over.
		Boss.bActive = false;
		Boss.Death = 0.0f;
		Boss.Health = Boss.MaxHealth;
		Boss.Phase = 1;
		Boss.Pos = Boss.Home;
		for (FDoor& D : Doors)
		{
			if (D.Group == 99)
			{
				D.bOpen = true;
			}
		}
	}
}

void ASparkLevel::UpdateCombat(ASparkCharacter* Player, const FBox& PlayerBox, float DeltaTime)
{
	ASparkFx* Fx = ASparkFx::Get(this);
	const FVector P = Player->GetActorLocation();
	const bool bPlayerLive = !Player->IsDead() && !Player->IsFinished();

	UpdateArenas(Player, DeltaTime);
	UpdateEnemies(Player, PlayerBox, DeltaTime);
	UpdateBoss(Player, PlayerBox, DeltaTime);
	UpdateShots(Player, PlayerBox, DeltaTime);

	// Barrels: lit by a bolt, a blade or a neighbor, they go a moment later.
	for (FBarrel& B : Barrels)
	{
		if (B.bAlive && B.Fuse >= 0.0f)
		{
			B.Fuse -= DeltaTime;
			if (Fx)
			{
				Fx->Emit(B.Pos + FVector(0, 0, 110.0f), FVector(FMath::FRandRange(-200.0f, 200.0f), 0, FMath::FRandRange(200.0f, 700.0f)), 0.3f, 5.0f, Fight::Ember * 30.0f, -600.0f);
			}
			if (B.Fuse <= 0.0f)
			{
				B.bAlive = false;
				if (B.Mesh) { B.Mesh->SetVisibility(false, true); }
				Explode(B.Pos + FVector(0, 0, 55.0f), 1.0f, Player);
			}
		}
	}

	// Afterburn: the dash's trail burns whatever wanders into it.
	for (int32 Index = Burns.Num() - 1; Index >= 0; --Index)
	{
		FBurn& B = Burns[Index];
		B.Life -= DeltaTime;
		B.Tick -= DeltaTime;
		const FVector Span = B.B - B.A;
		if (Fx)
		{
			for (int32 i = 0; i < 4; ++i)
			{
				Fx->Emit(B.A + Span * FMath::FRand() + FVector(0, FMath::FRandRange(-20.0f, 20.0f), FMath::FRandRange(-20.0f, 20.0f)), FVector(0, 0, FMath::FRandRange(60.0f, 300.0f)), 0.35f, 6.0f, Fight::Ember * 26.0f * FMath::Min(B.Life, 1.0f), 200.0f);
			}
		}
		if (B.Tick <= 0.0f)
		{
			B.Tick = 0.3f;
			const float Length = FMath::Max(Span.Size(), 1.0f);
			for (FEnemy& E : Enemies)
			{
				const FVector At = E.Pos + FVector(0, 0, Fight::Of(static_cast<int32>(E.Kind)).CenterZ);
				const float Along = FMath::Clamp(FVector::DotProduct(At - B.A, Span) / (Length * Length), 0.0f, 1.0f);
				if (E.bAlive && E.Spawn <= 0.0f && Fight::Dist2(B.A + Span * Along, At) < 75.0f)
				{
					DamageEnemy(E, 1.5f, FVector::ZeroVector, Polarity, false, Player);
				}
			}
		}
		if (B.Life <= 0.0f)
		{
			Burns.RemoveAtSwap(Index);
		}
	}

	// A dash, a slide or a slam goes straight through a breakable block.
	if (bPlayerLive && Player->IsStriking())
	{
		const FBox Reach = PlayerBox.ExpandBy(FVector(46.0f, 0.0f, 46.0f));
		for (FBreakable& B : Breakables)
		{
			if (B.bAlive && Reach.Intersect(FBox::BuildAABB(CellCenter(B.X, B.Y), FVector(50.0f, 200.0f, 50.0f))))
			{
				BreakBlock(B, Player->GetVelocity().GetSafeNormal() * 600.0f);
			}
		}
	}

	for (FPickup& K : Pickups)
	{
		if (K.bTaken)
		{
			continue;
		}
		const FVector At = K.Pos + FVector(0, 0, FMath::Sin(Time * 2.2f + K.Phase) * 12.0f);
		if (K.Mesh)
		{
			K.Mesh->SetWorldLocationAndRotation(At, FRotator(0.0f, Time * 110.0f, 0.0f));
		}
		K.Light->SetWorldLocation(At + FVector(0, 80.0f, 0));
		K.Light->SetIntensity((K.Type == 0 ? 40.0f : 110.0f) * (1.0f + 0.3f * FMath::Sin(Time * 5.0f + K.Phase)));
		if (bPlayerLive && FBox::BuildAABB(K.Pos, FVector(60.0f, 200.0f, 65.0f)).Intersect(PlayerBox) && (K.Type != 0 || Player->GetHealth() < Player->GetMaxHealth()))
		{
			K.bTaken = true;
			if (K.Mesh) { K.Mesh->SetVisibility(false, true); }
			K.Light->SetIntensity(0.0f);
			if (K.Type == 0)
			{
				Player->Heal(1);
			}
			else
			{
				Player->GiveWeapon(K.Type);
			}
			if (Fx)
			{
				Fx->Burst(K.Pos, 60, 150.0f, 1200.0f, 0.7f, 6.0f, (K.Type == 0 ? FLinearColor(0.4f, 1.0f, 0.6f) : FLinearColor(1.0f, 0.9f, 0.7f)) * 30.0f, -200.0f);
			}
		}
	}

	// Augments: a part of the robot-to-be, turning in a column of warm light.
	for (FGift& G : Gifts)
	{
		if (G.bTaken)
		{
			continue;
		}
		const FVector At = G.Pos + FVector(0, 0, FMath::Sin(Time * 1.7f + G.Phase) * 14.0f);
		if (G.Mesh)
		{
			G.Mesh->SetWorldLocationAndRotation(At, FRotator(0.0f, Time * 80.0f, 0.0f));
		}
		G.Light->SetIntensity(160.0f * (1.0f + 0.25f * FMath::Sin(Time * 4.0f + G.Phase)));
		if (Fx && FMath::Abs(P.X - G.Pos.X) < 2600.0f)
		{
			Fx->Emit(G.Pos + FVector(FMath::FRandRange(-45.0f, 45.0f), FMath::FRandRange(-45.0f, 45.0f), -70.0f), FVector(0, 0, FMath::FRandRange(160.0f, 420.0f)), 0.9f, 3.5f, FLinearColor(1.0f, 0.8f, 0.45f) * 22.0f, 0.0f);
		}
		if (bPlayerLive && FBox::BuildAABB(G.Pos, FVector(85.0f, 200.0f, 110.0f)).Intersect(PlayerBox))
		{
			G.bTaken = true;
			if (G.Mesh) { G.Mesh->SetVisibility(false, true); }
			G.Light->SetIntensity(0.0f);
			FSparkProfile::Get().Grant(G.Id);
			Player->RefreshStats();
			Player->Heal(Player->GetMaxHealth());
			Player->AddScore(1000);
			FSparkEvents::Send(ESparkEvent::AugmentFound, static_cast<float>(G.Index), G.Pos);
			if (Fx)
			{
				Fx->Burst(G.Pos, 140, 200.0f, 1900.0f, 0.9f, 7.0f, FLinearColor(1.0f, 0.82f, 0.5f) * 34.0f, -150.0f);
			}
			FlashLight(G.Pos, FLinearColor(1.0f, 0.85f, 0.6f), 2600.0f, 1600.0f, 0.5f);
		}
	}
	for (FSay& S : Says)
	{
		if (!S.bSaid && bPlayerLive && FMath::Abs(P.X - S.Pos.X) < 150.0f && FMath::Abs(P.Z - S.Pos.Z) < 380.0f)
		{
			S.bSaid = true;
			FSparkEvents::Send(ESparkEvent::LampLine, static_cast<float>(S.Line), S.Pos);
		}
	}

	// Debris falls, bounces and lies still for a moment before it goes.
	for (int32 Kind = 0; Kind < DebrisKinds; ++Kind)
	{
		for (int32 i = 0; i < Debris[Kind].Num(); ++i)
		{
			FDebris& D = Debris[Kind][i];
			if (D.Life <= 0.0f)
			{
				continue;
			}
			D.Life -= DeltaTime;
			if (D.Life <= 0.0f)
			{
				DebrisXf[Kind][i].SetScale3D(FVector::ZeroVector);
				continue;
			}
			D.Vel.Z -= 2300.0f * DeltaTime;
			FVector Next = D.Pos + D.Vel * DeltaTime;
			if (IsSolidCell(FMath::FloorToInt(Next.X / Spark::Cell), FMath::FloorToInt(Next.Z / Spark::Cell)))
			{
				// Hit something: bounce off the floor, or off the wall.
				if (!IsSolidCell(FMath::FloorToInt(Next.X / Spark::Cell), FMath::FloorToInt(D.Pos.Z / Spark::Cell)))
				{
					D.Vel.Z *= -0.38f;
					D.Vel.X *= 0.6f;
					D.Vel.Y *= 0.6f;
				}
				else
				{
					D.Vel.X *= -0.4f;
				}
				D.Spin *= 0.5f;
				Next = D.Pos;
			}
			D.Pos = Next;
			D.Rot += FRotator(D.Spin.X, D.Spin.Y, D.Spin.Z) * DeltaTime;
			DebrisXf[Kind][i] = FTransform(D.Rot, D.Pos, FVector(D.Size * FMath::Min(D.Life * 3.0f, 1.0f) * (DebrisInstances[Kind]->GetStaticMesh() == Spark::Shape(TEXT("Cube")) ? 0.16f : 1.0f)));
		}
		DebrisInstances[Kind]->BatchUpdateInstancesTransforms(0, DebrisXf[Kind], true, true, true);
	}

	for (FFlash& F : Flashes)
	{
		if (F.Time < F.Length)
		{
			F.Time += DeltaTime;
			F.Light->SetIntensity(F.Candelas * FMath::Square(FMath::Max(0.0f, 1.0f - F.Time / F.Length)));
		}
	}

	// How hot is the fight? The music listens.
	float Heat = FMath::Min(1.0f, CountEnemies(P, 1500.0f) / 5.0f) * 0.55f;
	Heat = FMath::Max(Heat, ActiveArena >= 0 ? 0.75f : 0.0f);
	Heat = FMath::Max(Heat, IsBossActive() ? 1.0f : 0.0f);
	Heat = FMath::Max(Heat, (bChaseActive || bSurgeActive) && bPlayerLive ? 0.6f : 0.0f);
	CombatHeat = FMath::FInterpTo(CombatHeat, bPlayerLive || Player->IsDead() ? Heat : 0.0f, DeltaTime, 0.9f);
}
