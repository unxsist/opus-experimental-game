// Enemies, traps and puzzles: everything in the level that moves, bites or wants solving.
// Built from the same text map as the rest (see the legend in SparkLevel.h).

#include "SparkLevel.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "SparkCharacter.h"
#include "SparkEvents.h"
#include "SparkFx.h"

namespace Play
{
	// Feel. Units: cm, seconds.
	constexpr float MiteSpeed = 170.0f;
	constexpr float MiteWheel = 40.0f;         // wheel radius (the model's 30 cm, scaled up): the body rides this high
	constexpr float EnemyScale = 1.34f;        // enemies are drawn a third larger than modeled, like the robot, to read at a distance
	constexpr float HunterSpeed = 185.0f;
	constexpr float HunterSight = 950.0f;
	constexpr float HunterLeash = 650.0f;
	constexpr float DroneRespawn = 4.0f;
	constexpr float TurretSight = 1700.0f;
	constexpr float TurretPeriod = 1.9f;
	constexpr float TurretWarn = 0.55f;
	constexpr float BoltSpeed = 620.0f;
	constexpr float SawRadius = 82.0f;         // forgiving: the blade is 80 and the robot about 30
	constexpr float SawSpeed = 300.0f;
	constexpr float LaserOn = 1.2f;
	constexpr float LaserCycle = 2.4f;
	constexpr float PadLaunch = 1900.0f;       // about seven cells high
	constexpr float CrumbleDelay = 0.5f;
	constexpr float CrumbleReturn = 3.0f;
	constexpr float SocketTime = 7.0f;         // how long a socket stays lit while its group is incomplete
	constexpr float LiftSpeed = 220.0f;
	constexpr float SurgeSpeed = 135.0f;
	constexpr float SurgeNear = 540.0f;

	const FLinearColor Red(1.0f, 0.1f, 0.05f);
	const FLinearColor Ember(1.0f, 0.42f, 0.1f);
}

bool ASparkLevel::IsSolidCell(int32 X, int32 Y) const
{
	const TCHAR C = Cell(X, Y);
	return C == '#' || C == '-' || C == '~';
}

UMaterialInstanceDynamic* ASparkLevel::NewGlow(const FLinearColor& Color, float Intensity)
{
	UMaterialInterface* Glow = Spark::Material(TEXT("M_Glow"));
	if (!Glow)
	{
		return nullptr;
	}
	UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Glow, this);
	Mid->SetVectorParameterValue(TEXT("Color"), Color);
	Mid->SetScalarParameterValue(TEXT("Intensity"), Intensity);
	Mids.Add(Mid);
	return Mid;
}

USceneComponent* ASparkLevel::KitOr(const TCHAR* Name, const TCHAR* Fallback, const FTransform& Xf, bool bShadow)
{
	return AddKit(HasKit(Name) ? Name : Fallback, Xf, bShadow);
}

namespace
{
	/** Routes a kit mesh's glowing slot to a material we can drive. */
	void SetSlot(USceneComponent* Component, const TCHAR* Slot, UMaterialInterface* Material)
	{
		UStaticMeshComponent* Mesh = Cast<UStaticMeshComponent>(Component);
		if (Mesh && Material && Mesh->GetMaterialSlotNames().Contains(FName(Slot)))
		{
			Mesh->SetMaterialByName(FName(Slot), Material);
		}
	}

	void Hide(UStaticMeshComponent* Box)
	{
		Box->SetVisibility(false);
		Box->SetHiddenInGame(true);
		Box->bCastHiddenShadow = true;
	}
}

// ---------------------------------------------------------------------------------------------
// Build

void ASparkLevel::BuildPlay()
{
	UStaticMesh* Cube = Spark::Shape(TEXT("Cube"));
	UStaticMesh* Sphere = Spark::Shape(TEXT("Sphere"));
	UMaterialInterface* Dark = Spark::Material(TEXT("MI_Hull_Dark"));
	UMaterialInterface* Beam = Spark::Material(TEXT("M_Beam"));
	UMaterialInterface* Shell = Spark::Material(TEXT("MI_Kit_Enemy_Shell"));
	if (!Shell)
	{
		Shell = Dark;
	}

	TArray<bool> Used;
	Used.Init(false, Width * Height);
	auto Mark = [&](int32 X, int32 Y) { if (X >= 0 && X < Width && Y >= 0 && Y < Height) { Used[Y * Width + X] = true; } };

	for (int32 Y = 0; Y < Height; ++Y)
	{
		for (int32 X = 0; X < Width; ++X)
		{
			if (Used[Y * Width + X])
			{
				continue;
			}
			const TCHAR Ch = Cell(X, Y);
			const FVector C = CellCenter(X, Y);
			const float Floor = Y * Spark::Cell;
			switch (Ch)
			{
			case 'm':
			case 'v':
			case 'w':
			case 't':
			{
				FEnemy E;
				E.Kind = Ch == 'm' ? EEnemy::Mite : (Ch == 'v' ? EEnemy::Sentry : (Ch == 'w' ? EEnemy::Hunter : EEnemy::Turret));
				E.Phase = Random.FRandRange(0.0f, 6.28f);
				E.Eye = NewGlow(Play::Red, 9.0f);
				if (E.Kind == EEnemy::Mite)
				{
					// It patrols its ledge: as far as there is floor and no wall.
					int32 L = X, R = X;
					auto Open = [this, Y](int32 AtX)
					{
						const TCHAR At = Cell(AtX, Y);
						return At != '#' && At != '^' && At != '!' && At != '@' && At != '$' && At != 'C' && At != 'S' && At != '%' && IsSolidCell(AtX, Y - 1);
					};
					while (Open(L - 1) && X - L < 10) { --L; }
					while (Open(R + 1) && R - X < 10) { ++R; }
					E.MinX = L * Spark::Cell + 45.0f;
					E.MaxX = (R + 1) * Spark::Cell - 45.0f;
					E.Home = FVector(C.X, 0.0f, Floor + Play::MiteWheel);
					E.Dir = (X % 2 == 0) ? 1.0f : -1.0f;
					if (HasKit(TEXT("mite_body")))
					{
						E.Body = AddKit(TEXT("mite_body"), FTransform(FQuat::Identity, E.Home, FVector(Play::EnemyScale)));
						E.Part = AddKit(TEXT("mite_wheel"), FTransform(FQuat::Identity, E.Home, FVector(Play::EnemyScale)));
					}
					else
					{
						E.Body = AddMesh(Sphere, FTransform(FQuat::Identity, E.Home + FVector(0, 0, 14.0f), FVector(0.85f, 0.7f, 0.6f)), Shell, false);
						E.Part = AddMesh(Sphere, FTransform(FQuat::Identity, E.Home + FVector(30.0f, 0, 22.0f), FVector(0.22f)), E.Eye, false, false);
						E.Part->AttachToComponent(E.Body, FAttachmentTransformRules::KeepWorldTransform);
						E.Part = nullptr;
					}
				}
				else if (E.Kind == EEnemy::Turret)
				{
					E.Home = FVector(C.X, 0.0f, Floor);
					E.Timer = Play::TurretPeriod * (0.6f + 0.4f * FMath::Frac(X * 0.37f));
					if (HasKit(TEXT("turret_base")))
					{
						E.Body = AddKit(TEXT("turret_base"), FTransform(FQuat::Identity, E.Home, FVector(Play::EnemyScale)));
						E.Part = AddKit(TEXT("turret_head"), FTransform(FQuat::Identity, E.Home + FVector(0, 0, 40.0f * Play::EnemyScale), FVector(Play::EnemyScale)));
					}
					else
					{
						E.Body = AddMesh(Cube, FTransform(FQuat::Identity, E.Home + FVector(0, 0, 22.0f), FVector(0.9f, 0.9f, 0.44f)), Shell, false);
						E.Part = AddMesh(Sphere, FTransform(FQuat::Identity, E.Home + FVector(0, 0, 62.0f), FVector(0.55f)), E.Eye, false, false);
					}
				}
				else
				{
					E.Home = C;
					if (HasKit(TEXT("drone_body")))
					{
						E.Body = AddKit(TEXT("drone_body"), FTransform(FQuat::Identity, E.Home, FVector(Play::EnemyScale * 1.1f)));
						E.Part = AddKit(TEXT("drone_rotor"), FTransform(FQuat::Identity, E.Home + FVector(-3.0f, 0, 21.5f) * Play::EnemyScale * 1.1f, FVector(Play::EnemyScale * 1.1f)));
						if (E.Part)
						{
							E.Part->AttachToComponent(E.Body, FAttachmentTransformRules::KeepWorldTransform);
						}
					}
					else
					{
						E.Body = AddMesh(Sphere, FTransform(FQuat::Identity, E.Home, FVector(0.7f, 0.6f, 0.5f)), Shell, false);
						USceneComponent* EyeBall = AddMesh(Sphere, FTransform(FQuat::Identity, E.Home + FVector(24.0f, 0, 0), FVector(0.26f)), E.Eye, false, false);
						EyeBall->AttachToComponent(E.Body, FAttachmentTransformRules::KeepWorldTransform);
					}
				}
				SetSlot(E.Body, TEXT("Emissive_Enemy"), E.Eye);
				SetSlot(E.Part, TEXT("Emissive_Enemy"), E.Eye);
				E.Pos = E.Home;
				E.Light = AddLight(E.Home + FVector(0, 90.0f, 30.0f), Play::Red, 18.0f, 420.0f);
				Enemies.Add(E);
				break;
			}

			case 'O':
			{
				FSaw S;
				// The saw rides the track it sits on.
				int32 L = X, R = X, D = Y, U = Y;
				while (Cell(L - 1, Y) == '=') { --L; Mark(L, Y); }
				while (Cell(R + 1, Y) == '=') { ++R; Mark(R, Y); }
				if (L == R)
				{
					while (Cell(X, D - 1) == ':') { --D; Mark(X, D); }
					while (Cell(X, U + 1) == ':') { ++U; Mark(X, U); }
				}
				S.A = CellCenter(L, D);
				S.B = CellCenter(R, U);
				const float Dist = FVector::Dist(S.A, S.B);
				S.Period = 2.0f * Dist / Play::SawSpeed + 0.9f;
				// Start where the map drew it.
				const float U0 = Dist > 1.0f ? FVector::Dist(S.A, C) / Dist : 0.0f;
				S.Phase = FMath::Acos(FMath::Clamp(1.0f - 2.0f * U0, -1.0f, 1.0f)) / (2.0f * PI);
				S.Pos = C;
				S.Mesh = HasKit(TEXT("saw_blade")) ? AddKit(TEXT("saw_blade"), FTransform(C))
					: AddKit(TEXT("gear_small"), FTransform(FQuat::Identity, C, FVector(1.3f)));
				S.Light = AddLight(C + FVector(0, 120.0f, 0), Play::Ember, 30.0f, 500.0f);
				// The track.
				for (int32 TX = L; TX <= R; ++TX)
				{
					for (int32 TY = D; TY <= U; ++TY)
					{
						const FVector At = CellCenter(TX, TY);
						if (HasKit(TEXT("saw_track_1")))
						{
							AddKit(TEXT("saw_track_1"), L != R ? FTransform(FVector(At.X - 50.0f, 0.0f, At.Z)) : FTransform(FRotator(90.0f, 0.0f, 0.0f), FVector(At.X, 0.0f, At.Z - 50.0f)), false);
						}
						else
						{
							AddMesh(Cube, FTransform(FQuat::Identity, At + FVector(0, -40.0f, 0), L != R ? FVector(1.0f, 0.12f, 0.08f) : FVector(0.08f, 0.12f, 1.0f)), Dark, false, false);
						}
					}
				}
				Saws.Add(S);
				break;
			}

			case 'l':
			{
				int32 H = 1;
				while (Cell(X, Y + H) == 'l') { Mark(X, Y + H); ++H; }
				FLaser L;
				const FVector Center(C.X, -100.0f, (Y + H * 0.5f) * Spark::Cell);
				L.Bounds = FBox::BuildAABB(Center, FVector(12.0f, 200.0f, H * Spark::Cell * 0.5f));
				// Lasers that stand close together blink together, so a row of them is one dash of nerve.
				L.Phase = FMath::Frac((X / 8) * 0.37f) * Play::LaserCycle;
				L.Mid = Beam ? UMaterialInstanceDynamic::Create(Beam, this) : nullptr;
				if (L.Mid)
				{
					L.Mid->SetVectorParameterValue(TEXT("Color"), Play::Red);
					Mids.Add(L.Mid);
				}
				L.Mesh = AddMesh(Cube, FTransform(FQuat::Identity, Center, FVector(0.05f, 3.6f, H)), L.Mid, false, false);
				L.Light = AddLight(Center + FVector(0, 150, 0), Play::Red, 0.0f, 700.0f);
				for (float EY : { 40.0f, -100.0f, -240.0f })
				{
					AddKit(TEXT("emitter_laser"), FTransform(FQuat::Identity, FVector(C.X, EY, Floor), FVector(1.0f, 1.3f, 1.0f)));
					AddKit(TEXT("emitter_laser"), FTransform(FRotator(180.0f, 0.0f, 0.0f), FVector(C.X, EY, (Y + H) * Spark::Cell), FVector(1.0f, 1.3f, 1.0f)));
				}
				Lasers.Add(L);
				break;
			}

			case '%':
			{
				FPad P;
				P.Base = FVector(C.X, 0.0f, Floor);
				if (HasKit(TEXT("spring_base")))
				{
					AddKit(TEXT("spring_base"), FTransform(P.Base + FVector(0, -40.0f, 0)));
					P.Top = AddKit(TEXT("spring_top"), FTransform(P.Base + FVector(0, -40.0f, 18.0f)));
				}
				else
				{
					AddMesh(Cube, FTransform(FQuat::Identity, P.Base + FVector(0, -60.0f, 8.0f), FVector(0.9f, 1.6f, 0.16f)), Dark, false);
					P.Top = AddMesh(Cube, FTransform(FQuat::Identity, P.Base + FVector(0, -60.0f, 18.0f), FVector(0.8f, 1.5f, 0.08f)), NewGlow(FLinearColor(0.3f, 1.0f, 0.5f), 4.0f), false, false);
				}
				P.Light = AddLight(P.Base + FVector(0, 120.0f, 40.0f), FLinearColor(0.35f, 1.0f, 0.55f), 14.0f, 380.0f);
				Pads.Add(P);
				break;
			}

			case '~':
			{
				FCrumble K;
				K.W = 1;
				while (Cell(X + K.W, Y) == '~' && K.W < 3) { Mark(X + K.W, Y); ++K.W; }
				const float Top = (Y + 1) * Spark::Cell;
				K.Base = FVector(X * Spark::Cell, 0.0f, Top);
				K.Box = AddMesh(Cube, FTransform(FQuat::Identity, FVector((X + K.W * 0.5f) * Spark::Cell, 0.0f, Top - 15.0f), FVector(K.W, 2.0f, 0.3f)), Dark, true);
				Hide(K.Box);
				for (int32 i = 0; i < K.W; ++i)
				{
					const FVector At((X + i) * Spark::Cell, 0.0f, Top);
					USceneComponent* V = HasKit(TEXT("crumble_plate_1")) ? AddKit(TEXT("crumble_plate_1"), FTransform(At))
						: AddKit(TEXT("platform_grate_2"), FTransform(FQuat::Identity, At, FVector(0.5f, 1.0f, 1.0f)));
					if (V)
					{
						K.Visuals.Add(V);
					}
				}
				Crumbles.Add(K);
				break;
			}

			case '1':
			case '2':
			case '3':
			{
				FSocket S;
				S.Group = Ch - '0';
				S.Pos = C;
				S.Mid = NewGlow(Play::Ember, 1.2f);
				USceneComponent* Lamp = HasKit(TEXT("socket_lamp")) ? AddKit(TEXT("socket_lamp"), FTransform(C + FVector(0, -70.0f, 0)))
					: AddMesh(Sphere, FTransform(FQuat::Identity, C + FVector(0, -70.0f, 0), FVector(0.6f, 0.3f, 0.6f)), S.Mid, false, false);
				SetSlot(Lamp, TEXT("Emissive_Lamp"), S.Mid);
				S.Light = AddLight(C + FVector(0, 80.0f, 0), Play::Ember, 5.0f, 650.0f);
				Sockets.Add(S);
				break;
			}

			case '!':
			case '@':
			case '$':
			{
				FDoor D;
				D.Group = Ch == '!' ? 1 : (Ch == '@' ? 2 : 3);
				D.H = 1;
				while (Cell(X, Y + D.H) == Ch) { Mark(X, Y + D.H); ++D.H; }
				D.Base = FVector(C.X, 0.0f, Floor);
				D.Box = AddMesh(Cube, FTransform(FQuat::Identity, FVector(C.X, -100.0f, Floor + D.H * Spark::Cell * 0.5f), FVector(0.6f, 4.0f, D.H)), Dark, true);
				if (HasKit(TEXT("door_segment_1")))
				{
					Hide(D.Box);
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
					AddKit(TEXT("door_frame_cap"), FTransform(D.Base + FVector(0, 0, D.H * Spark::Cell)));
				}
				D.Light = AddLight(D.Base + FVector(-70.0f, 150.0f, D.H * Spark::Cell * 0.5f), Play::Red, 28.0f, 520.0f);
				Doors.Add(D);
				break;
			}

			case 'H':
			case 'V':
			{
				FLift L;
				const float Top = (Y + 1) * Spark::Cell;
				L.A = FVector(X * Spark::Cell, 0.0f, Top);
				L.B = L.A;
				if (Ch == 'H')
				{
					int32 R = X;
					while (Cell(R + 1, Y) == '=') { ++R; Mark(R, Y); }
					L.B.X = FMath::Max(X, R - 2) * Spark::Cell;
				}
				else
				{
					int32 U = Y;
					while (Cell(X, U + 1) == ':') { ++U; Mark(X, U); }
					L.B.Z = (U + 1) * Spark::Cell;
				}
				L.Period = 2.0f * FVector::Dist(L.A, L.B) / Play::LiftSpeed + 2.4f;
				L.Phase = FMath::Frac(X * 0.21f);
				L.Pos = L.A;
				L.Box = AddMesh(Cube, FTransform(FQuat::Identity, L.A + FVector(150.0f, 0.0f, -15.0f), FVector(3.0f, 2.0f, 0.3f)), Dark, true);
				L.Visual = KitOr(TEXT("lift_platform_3"), TEXT("platform_grate_3"), FTransform(L.A));
				if (L.Visual)
				{
					Hide(L.Box);
				}
				Lifts.Add(L);
				break;
			}

			case 'K':
			{
				FPowerCell K;
				K.Pos = C;
				K.Phase = Random.FRandRange(0.0f, 6.28f);
				K.Mesh = HasKit(TEXT("power_cell")) ? AddKit(TEXT("power_cell"), FTransform(FQuat::Identity, C, FVector(2.3f)), false)
					: AddKit(TEXT("crystal_dash"), FTransform(FQuat::Identity, C, FVector(1.5f)), false);
				K.Light = AddLight(C + FVector(0, 80.0f, 0), FLinearColor(0.75f, 0.5f, 1.0f), 60.0f, 700.0f);
				Cells.Add(K);
				break;
			}

			case 'R':
				SurgeTriggerZ = Floor;
				break;

			case '5':
			case '6':
			case '7':
			case '8':
			case '9':
			{
				FHintSpot Spot;
				Spot.Pos = C;
				Spot.Id = Ch - '4';
				HintSpots.Add(Spot);
				break;
			}

			default:
				break;
			}
		}
	}

	// Bolts: a small pool of glowing shots.
	for (int32 i = 0; i < 14; ++i)
	{
		FBolt B;
		B.Mid = NewGlow(FLinearColor::White, 40.0f);
		B.Mesh = AddMesh(Sphere, FTransform(FQuat::Identity, FVector(0, 0, -100000.0f), FVector(0.26f)), B.Mid, false, false);
		B.Mesh->SetVisibility(false);
		Bolts.Add(B);
	}

	if (SurgeTriggerZ >= 0.0f)
	{
		// A sea of molten light, as wide as the level and deep enough to hide everything it has swallowed.
		const float W = (Width + 80) * Spark::Cell;
		SurgeMesh = AddMesh(Cube, FTransform(FQuat::Identity, FVector(Width * Spark::Cell * 0.5f, -500.0f, -200000.0f), FVector(W / 100.0f, 22.0f, 30.0f)), NewGlow(FLinearColor(1.0f, 0.26f, 0.05f), 1.5f), false, false);
		SurgeLight = AddLight(FVector(0, 300.0f, -200000.0f), Play::Ember, 0.0f, 4200.0f);
	}
	UE_LOG(LogTemp, Display, TEXT("LogSpark: play: %d enemies, %d saws, %d lasers, %d pads, %d brittle, %d sockets, %d doors, %d lifts, %d cells"),
		Enemies.Num(), Saws.Num(), Lasers.Num(), Pads.Num(), Crumbles.Num(), Sockets.Num(), Doors.Num(), Lifts.Num(), Cells.Num());
}

// ---------------------------------------------------------------------------------------------
// Motion that the autopilot can predict

FVector ASparkLevel::SawAt(const FSaw& S, float AtTime) const
{
	const float U = 0.5f - 0.5f * FMath::Cos(2.0f * PI * (AtTime / S.Period + S.Phase));
	return FMath::Lerp(S.A, S.B, U);
}

bool ASparkLevel::LaserOn(const FLaser& L, float AtTime) const
{
	return FMath::Fmod(AtTime + L.Phase, Play::LaserCycle) < Play::LaserOn;
}

bool ASparkLevel::HazardFree(const FBox& Corridor, float Horizon) const
{
	const FBox Wide = Corridor.ExpandBy(FVector(Play::SawRadius + 20.0f, 400.0f, Play::SawRadius + 20.0f));
	for (float Ahead = 0.0f; Ahead <= Horizon; Ahead += 0.08f)
	{
		for (const FSaw& S : Saws)
		{
			if (Wide.IsInsideOrOn(SawAt(S, Time + Ahead)))
			{
				return false;
			}
		}
		for (const FLaser& L : Lasers)
		{
			if (LaserOn(L, Time + Ahead) && L.Bounds.ExpandBy(FVector(30.0f, 0.0f, 0.0f)).Intersect(Corridor.ExpandBy(FVector(0.0f, 400.0f, 0.0f))))
			{
				return false;
			}
		}
	}
	return true;
}

bool ASparkLevel::LiftAt(const FVector& Spot) const
{
	for (const FLift& L : Lifts)
	{
		if (Spot.X > L.Pos.X + 40.0f && Spot.X < L.Pos.X + 260.0f && FMath::Abs(L.Pos.Z - Spot.Z) < 45.0f)
		{
			return true;
		}
	}
	return false;
}

bool ASparkLevel::LiftUnder(const FVector& Spot, float& OutLeft, float& OutRight) const
{
	for (const FLift& L : Lifts)
	{
		if (Spot.X > L.Pos.X - 5.0f && Spot.X < L.Pos.X + 305.0f && FMath::Abs(L.Pos.Z - Spot.Z) < 45.0f)
		{
			OutLeft = L.Pos.X;
			OutRight = L.Pos.X + 300.0f;
			return true;
		}
	}
	return false;
}

bool ASparkLevel::BoltNear(const FVector& From, float Range, ESparkPolarity& OutColor) const
{
	float Best = Range * Range;
	bool bFound = false;
	for (const FBolt& B : Bolts)
	{
		const float D = B.bActive ? FVector::DistSquared(FVector(B.Pos.X, 0, B.Pos.Z), FVector(From.X, 0, From.Z)) : BIG_NUMBER;
		// Only bolts that are closing in.
		if (D < Best && FVector::DotProduct(B.Vel, From - B.Pos) > 0.0f)
		{
			Best = D;
			OutColor = B.Color;
			bFound = true;
		}
	}
	return bFound;
}

bool ASparkLevel::SawAhead(const FVector& From, float Dir, float Range) const
{
	for (const FSaw& S : Saws)
	{
		const float Along = (S.Pos.X - From.X) * Dir;
		if (Along > 60.0f && Along < Range && FMath::Abs(S.Pos.Z - From.Z) < 110.0f)
		{
			return true;
		}
	}
	return false;
}

bool ASparkLevel::EnemyAhead(const FVector& From, float Dir, float Range, FVector& OutAt) const
{
	for (const FEnemy& E : Enemies)
	{
		const float Along = (E.Pos.X - From.X) * Dir;
		if (E.bAlive && Along > 30.0f && Along < Range && FMath::Abs(E.Pos.Z - From.Z) < 60.0f)
		{
			OutAt = E.Pos;
			return true;
		}
	}
	return false;
}

// ---------------------------------------------------------------------------------------------
// Update

void ASparkLevel::ResetPlay()
{
	for (FEnemy& E : Enemies)
	{
		E.bAlive = true;
		E.Pos = E.Home;
		E.Respawn = 0.0f;
		if (E.Body) { E.Body->SetVisibility(true, true); }
		if (E.Part) { E.Part->SetVisibility(true, true); }
	}
	for (FBolt& B : Bolts)
	{
		B.bActive = false;
		B.Mesh->SetVisibility(false);
	}
	for (FCrumble& K : Crumbles)
	{
		K.State = 0;
		K.Fall = 0.0f;
		K.Box->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	}
	for (FSocket& S : Sockets)
	{
		if (!S.bLocked)
		{
			S.bLit = false;
		}
	}
}

void ASparkLevel::KillEnemy(FEnemy& E, ASparkCharacter* Player, bool bStomp)
{
	E.bAlive = false;
	E.Respawn = (E.Kind == EEnemy::Sentry || E.Kind == EEnemy::Hunter) ? Play::DroneRespawn : -1.0f;
	if (E.Body) { E.Body->SetVisibility(false, true); }
	if (E.Part) { E.Part->SetVisibility(false, true); }
	E.Light->SetIntensity(0.0f);
	if (ASparkFx* Fx = ASparkFx::Get(this))
	{
		// It bursts: hot shards and a puff of the robot's own light.
		Fx->Burst(E.Pos, 70, 250.0f, 1500.0f, 0.7f, 6.0f, Play::Ember * 32.0f, -1100.0f, FVector(0, 0, 250.0f));
		Fx->Burst(E.Pos, 40, 100.0f, 900.0f, 0.5f, 7.0f, Spark::Color(Polarity) * 34.0f, 0.0f);
		Fx->Burst(E.Pos, 14, 60.0f, 260.0f, 1.1f, 9.0f, FLinearColor(0.02f, 0.02f, 0.025f), -700.0f);
	}
	Player->OnEnemyKilled(E.Pos, bStomp);
}

void ASparkLevel::FireBolt(const FVector& From, const FVector& Dir, ESparkPolarity Color)
{
	for (FBolt& B : Bolts)
	{
		if (!B.bActive)
		{
			B.bActive = true;
			B.Pos = From;
			B.Vel = Dir * Play::BoltSpeed;
			B.Color = Color;
			B.Life = 4.5f;
			B.Mid->SetVectorParameterValue(TEXT("Color"), Spark::Color(Color));
			B.Mesh->SetVisibility(true);
			B.Mesh->SetWorldLocation(From);
			FSparkEvents::Send(ESparkEvent::TurretShot, Color == ESparkPolarity::Amber ? 1.0f : 0.0f, From);
			if (ASparkFx* Fx = ASparkFx::Get(this))
			{
				Fx->Burst(From, 14, 80.0f, 500.0f, 0.3f, 4.0f, Spark::Color(Color) * 30.0f, 0.0f, Dir * 300.0f);
			}
			return;
		}
	}
}

void ASparkLevel::UpdateEnemies(ASparkCharacter* Player, const FBox& PlayerBox, float DeltaTime)
{
	ASparkFx* Fx = ASparkFx::Get(this);
	const FVector P = Player->GetActorLocation();
	const FVector V = Player->GetVelocity();
	const bool bPlayerLive = !Player->IsDead() && !Player->IsFinished();
	const FBox DashBox = PlayerBox.ExpandBy(FVector(30.0f, 0.0f, 30.0f));

	for (FEnemy& E : Enemies)
	{
		if (!E.bAlive)
		{
			if (E.Respawn > 0.0f)
			{
				E.Respawn -= DeltaTime;
				if (E.Respawn <= 0.0f)
				{
					if (FVector::Dist(P, E.Home) < 260.0f)
					{
						E.Respawn = 0.4f;   // not on top of the robot
						continue;
					}
					E.bAlive = true;
					E.Pos = E.Home;
					if (E.Body) { E.Body->SetVisibility(true, true); }
					if (Fx)
					{
						Fx->Burst(E.Home, 26, 60.0f, 500.0f, 0.5f, 5.0f, Play::Red * 26.0f, 0.0f);
					}
				}
			}
			continue;
		}

		FVector HalfSize(40.0f, 200.0f, 36.0f);
		FVector Center = E.Pos;
		float Pulse = 0.75f + 0.25f * FMath::Sin(Time * 5.0f + E.Phase);
		switch (E.Kind)
		{
		case EEnemy::Mite:
		{
			E.Pos.X += E.Dir * Play::MiteSpeed * DeltaTime;
			if (E.Pos.X > E.MaxX) { E.Pos.X = E.MaxX; E.Dir = -1.0f; }
			if (E.Pos.X < E.MinX) { E.Pos.X = E.MinX; E.Dir = 1.0f; }
			const float Rattle = FMath::Sin(Time * 31.0f + E.Phase) * 1.5f;
			if (E.Body)
			{
				E.Body->SetWorldLocationAndRotation(E.Pos + FVector(0, 0, Rattle), FRotator(FMath::Sin(Time * 7.0f + E.Phase) * 4.0f, E.Dir > 0.0f ? 24.0f : 156.0f, 0.0f));
			}
			if (E.Part)
			{
				E.Part->SetWorldLocation(E.Pos);
				E.Part->AddLocalRotation(FRotator(-E.Dir * Play::MiteSpeed / Play::MiteWheel * 57.3f * DeltaTime, 0.0f, 0.0f));
			}
			// Sparks from the wheel.
			if (Fx && FMath::FRand() < 0.25f)
			{
				Fx->Emit(E.Pos + FVector(-E.Dir * 20.0f, FMath::FRandRange(-20.0f, 20.0f), -Play::MiteWheel), FVector(-E.Dir * FMath::FRandRange(80.0f, 300.0f), 0, FMath::FRandRange(60.0f, 260.0f)), 0.3f, 3.0f, Play::Ember * 20.0f, -900.0f);
			}
			Center = E.Pos + FVector(0, 0, 8.0f);
			HalfSize = FVector(42.0f, 200.0f, 40.0f);
			break;
		}
		case EEnemy::Sentry:
		case EEnemy::Hunter:
		{
			FVector Goal = E.Home;
			float Speed = 110.0f;
			if (E.Kind == EEnemy::Hunter && bPlayerLive && FVector::Dist(P, E.Pos) < Play::HunterSight && FVector::Dist(P, E.Home) < Play::HunterSight + Play::HunterLeash)
			{
				Goal = E.Home + (P - E.Home).GetClampedToMaxSize(Play::HunterLeash);
				Speed = Play::HunterSpeed;
				Pulse = 0.8f + 0.5f * FMath::Abs(FMath::Sin(Time * 11.0f));
			}
			const FVector Step = (Goal - E.Pos).GetClampedToMaxSize(Speed * DeltaTime);
			if (!IsHull(FMath::FloorToInt((E.Pos.X + Step.X) / Spark::Cell), FMath::FloorToInt((E.Pos.Z + Step.Z) / Spark::Cell)))
			{
				E.Pos += Step;
			}
			const FVector Hover(FMath::Sin(Time * 0.9f + E.Phase) * 22.0f, 0.0f, FMath::Sin(Time * 2.1f + E.Phase) * 16.0f);
			Center = E.Pos + Hover;
			if (E.Body)
			{
				const float Face = (P.X >= Center.X) ? 22.0f : 158.0f;
				E.Body->SetWorldLocationAndRotation(Center, FRotator(FMath::Sin(Time * 1.7f + E.Phase) * 7.0f, Face, 0.0f));
			}
			if (E.Part)
			{
				E.Part->AddLocalRotation(FRotator(0.0f, 1500.0f * DeltaTime, 0.0f));
			}
			break;
		}
		case EEnemy::Turret:
		{
			const FVector Muzzle = E.Home + FVector(0, 0, 40.0f * Play::EnemyScale);
			const FVector To = P - Muzzle;
			const float Dist = To.Size();
			bool bSees = bPlayerLive && Dist < Play::TurretSight && Dist > 60.0f;
			// Line of sight: no hull in between.
			for (float Along = 60.0f; bSees && Along < Dist - 40.0f; Along += 45.0f)
			{
				const FVector At = Muzzle + To / Dist * Along;
				bSees = !IsHull(FMath::FloorToInt(At.X / Spark::Cell), FMath::FloorToInt(At.Z / Spark::Cell));
			}
			const ESparkPolarity Next = (E.Shots % 2 == 0) ? ESparkPolarity::Amber : ESparkPolarity::Cyan;
			if (bSees)
			{
				E.Aim = FMath::FInterpTo(E.Aim, FMath::Atan2(To.Z, To.X), DeltaTime, 7.0f);
				E.Timer -= DeltaTime;
				if (E.Timer <= 0.0f)
				{
					const FVector Dir(FMath::Cos(E.Aim), 0.0f, FMath::Sin(E.Aim));
					FireBolt(Muzzle + Dir * 55.0f, Dir, Next);
					++E.Shots;
					E.Timer = Play::TurretPeriod;
				}
			}
			else
			{
				E.Timer = FMath::Max(E.Timer, Play::TurretWarn + 0.25f);
			}
			// The eye shows the color of the next bolt as it charges: time to match it.
			const float Charge = bSees ? FMath::Clamp(1.0f - E.Timer / Play::TurretWarn, 0.0f, 1.0f) : 0.0f;
			if (E.Eye)
			{
				E.Eye->SetVectorParameterValue(TEXT("Color"), FMath::Lerp(Play::Red, Spark::Color(Next), FMath::Clamp(Charge * 3.0f, 0.0f, 1.0f)));
				E.Eye->SetScalarParameterValue(TEXT("Intensity"), 8.0f + 50.0f * Charge);
			}
			E.Light->SetLightColor(FMath::Lerp(Play::Red, Spark::Color(Next), FMath::Clamp(Charge * 3.0f, 0.0f, 1.0f)));
			E.Light->SetIntensity(18.0f + 90.0f * Charge);
			if (E.Part)
			{
				E.Part->SetWorldRotation(FRotator(FMath::RadiansToDegrees(E.Aim), 0.0f, 0.0f));
			}
			Center = E.Home + FVector(0, 0, 45.0f);
			HalfSize = FVector(46.0f, 200.0f, 45.0f);
			break;
		}
		}
		if (E.Kind != EEnemy::Turret)
		{
			if (E.Eye)
			{
				E.Eye->SetScalarParameterValue(TEXT("Intensity"), 9.0f * Pulse);
			}
			E.Light->SetWorldLocation(Center + FVector(0, 90.0f, 20.0f));
			E.Light->SetIntensity(18.0f * Pulse);
		}

		if (!bPlayerLive)
		{
			continue;
		}
		const FBox Box = FBox::BuildAABB(Center, HalfSize);
		if (Player->IsStriking())
		{
			if (Box.Intersect(DashBox))
			{
				E.Pos = Center;
				KillEnemy(E, Player, false);
			}
		}
		else if (Box.Intersect(PlayerBox))
		{
			// From above while falling: a stomp. Anything else hurts.
			if (V.Z < -120.0f && P.Z - 22.0f > Center.Z)
			{
				E.Pos = Center;
				KillEnemy(E, Player, true);
			}
			else
			{
				Player->Die();
			}
		}
	}

	// Bolts
	for (FBolt& B : Bolts)
	{
		if (!B.bActive)
		{
			continue;
		}
		B.Pos += B.Vel * DeltaTime;
		B.Life -= DeltaTime;
		B.Mesh->SetWorldLocation(B.Pos);
		const FLinearColor Color = Spark::Color(B.Color);
		if (Fx)
		{
			Fx->Emit(B.Pos + FVector(FMath::FRandRange(-6.0f, 6.0f), 0, FMath::FRandRange(-6.0f, 6.0f)), -B.Vel * 0.1f, 0.3f, 5.0f, Color * 24.0f, 0.0f, 2.0f);
		}
		bool bGone = B.Life <= 0.0f || IsHull(FMath::FloorToInt(B.Pos.X / Spark::Cell), FMath::FloorToInt(B.Pos.Z / Spark::Cell));
		if (!bGone && bPlayerLive && PlayerBox.ExpandBy(FVector(8.0f, 0.0f, 8.0f)).IsInsideOrOn(FVector(B.Pos.X, P.Y, B.Pos.Z)))
		{
			bGone = true;
			if (B.Color == Polarity)
			{
				Player->AbsorbBolt();
			}
			else if (!Player->IsStriking())
			{
				Player->Die();
			}
		}
		if (bGone)
		{
			B.bActive = false;
			B.Mesh->SetVisibility(false);
			if (Fx)
			{
				Fx->Burst(B.Pos, 18, 80.0f, 600.0f, 0.35f, 4.0f, Color * 28.0f, -300.0f);
			}
		}
	}
}

void ASparkLevel::UpdateSurge(ASparkCharacter* Player, float DeltaTime)
{
	if (SurgeTriggerZ < 0.0f || !SurgeMesh)
	{
		return;
	}
	const FVector P = Player->GetActorLocation();
	if (!bSurgeActive)
	{
		if (P.Z > SurgeTriggerZ && !Player->IsDead())
		{
			bSurgeActive = true;
			SurgeLag = 1700.0f;
			SurgeZ = P.Z - SurgeLag;
			Player->Shake(0.8f);
			FSparkEvents::Send(ESparkEvent::SurgeStart, 0.0f, P);
		}
		return;
	}
	if (Player->IsFinished())
	{
		SurgeLight->SetIntensity(FMath::FInterpTo(SurgeLight->Intensity, 300.0f, DeltaTime, 1.0f));
	}
	else if (Player->IsDead())
	{
		// It sinks back below the last checkpoint and comes again.
		SurgeLag = 1500.0f;
		SurgeZ = FMath::Min(SurgeZ, Player->GetCheckpoint().Z - SurgeLag);
	}
	else
	{
		SurgeLag = FMath::FInterpConstantTo(SurgeLag, Play::SurgeNear, DeltaTime, 220.0f);
		SurgeZ = FMath::Max(SurgeZ + Play::SurgeSpeed * DeltaTime, P.Z - SurgeLag);
		if (P.Z - 34.0f < SurgeZ)
		{
			Player->Die();
		}
		const float Near = FMath::Clamp(1.0f - (P.Z - SurgeZ) / 1500.0f, 0.0f, 1.0f);
		Player->Shake(0.08f + 0.22f * Near);
	}
	const float Swell = FMath::Sin(Time * 1.7f) * 8.0f;
	SurgeMesh->SetWorldLocation(FVector(Width * Spark::Cell * 0.5f, -500.0f, SurgeZ + Swell - 1500.0f));
	SurgeLight->SetWorldLocation(FVector(P.X, 350.0f, SurgeZ + 160.0f));
	SurgeLight->SetIntensity(1000.0f + 200.0f * FMath::Sin(Time * 13.0f));
	if (ASparkFx* Fx = ASparkFx::Get(this))
	{
		// Embers boil off the surface.
		for (int32 i = 0; i < 9; ++i)
		{
			const FVector At(P.X + FMath::FRandRange(-1900.0f, 1900.0f), FMath::FRandRange(-260.0f, 150.0f), SurgeZ + Swell);
			Fx->Emit(At, FVector(FMath::FRandRange(-80.0f, 80.0f), 0, FMath::FRandRange(250.0f, 1100.0f)), FMath::FRandRange(0.5f, 1.4f), FMath::FRandRange(4.0f, 9.0f), Play::Ember * 30.0f, -260.0f, 0.4f);
		}
	}
}

void ASparkLevel::UpdatePlay(ASparkCharacter* Player, const FBox& PlayerBox, float DeltaTime)
{
	ASparkFx* Fx = ASparkFx::Get(this);
	const FVector P = Player->GetActorLocation();
	const bool bPlayerLive = !Player->IsDead() && !Player->IsFinished();

	// Everything comes back when the robot does.
	if (Player->IsDead())
	{
		bPlayWasDead = true;
	}
	else if (bPlayWasDead)
	{
		bPlayWasDead = false;
		ResetPlay();
	}

	UpdateEnemies(Player, PlayerBox, DeltaTime);

	for (FSaw& S : Saws)
	{
		S.Pos = SawAt(S, Time);
		if (S.Mesh)
		{
			S.Mesh->SetWorldLocation(S.Pos);
			S.Mesh->AddLocalRotation(FRotator(-900.0f * DeltaTime, 0.0f, 0.0f));
		}
		S.Light->SetWorldLocation(S.Pos + FVector(0, 120.0f, 0));
		if (Fx && FMath::Abs(S.Pos.X - P.X) < 2600.0f)
		{
			// It grinds whatever it touches.
			const int32 CX = FMath::FloorToInt(S.Pos.X / Spark::Cell);
			const int32 CY = FMath::FloorToInt(S.Pos.Z / Spark::Cell);
			if (IsSolidCell(CX, CY - 1))
			{
				Fx->Emit(S.Pos + FVector(FMath::FRandRange(-20.0f, 20.0f), FMath::FRandRange(-30.0f, 30.0f), -55.0f), FVector(FMath::FRandRange(-500.0f, 500.0f), 0, FMath::FRandRange(150.0f, 700.0f)), 0.35f, 4.0f, Play::Ember * 28.0f, -1300.0f);
			}
			else if (IsSolidCell(CX, CY + 1))
			{
				Fx->Emit(S.Pos + FVector(FMath::FRandRange(-20.0f, 20.0f), FMath::FRandRange(-30.0f, 30.0f), 55.0f), FVector(FMath::FRandRange(-500.0f, 500.0f), 0, FMath::FRandRange(-300.0f, 100.0f)), 0.35f, 4.0f, Play::Ember * 28.0f, -1300.0f);
			}
		}
		if (bPlayerLive && FVector::DistSquared(FVector(P.X, 0, P.Z), FVector(S.Pos.X, 0, S.Pos.Z)) < FMath::Square(Play::SawRadius))
		{
			Player->Die();
		}
	}

	for (FLaser& L : Lasers)
	{
		const float At = FMath::Fmod(Time + L.Phase, Play::LaserCycle);
		const bool bOn = At < Play::LaserOn;
		// A stutter of light warns just before it fires.
		const float Warn = (!bOn && At > Play::LaserCycle - 0.4f) ? (FMath::Sin(Time * 60.0f) > 0.0f ? 0.25f : 0.05f) : 0.0f;
		const float Level = bOn ? 1.0f : Warn;
		L.Mesh->SetVisibility(Level > 0.0f);
		if (L.Mid)
		{
			L.Mid->SetScalarParameterValue(TEXT("Intensity"), 34.0f * Level);
		}
		L.Light->SetIntensity(70.0f * Level);
		if (bOn && bPlayerLive && L.Bounds.Intersect(PlayerBox))
		{
			Player->Die();
		}
	}

	for (FPad& Pad : Pads)
	{
		Pad.Kick = FMath::Max(0.0f, Pad.Kick - DeltaTime * 3.5f);
		if (Pad.Top)
		{
			Pad.Top->SetWorldLocation(Pad.Base + FVector(0, HasKit(TEXT("spring_top")) ? -40.0f : -60.0f, 18.0f + (HasKit(TEXT("spring_top")) ? 15.0f : 46.0f) * FMath::Sin(Pad.Kick * PI)));
		}
		Pad.Light->SetIntensity(14.0f + 160.0f * Pad.Kick);
		const FBox Box = FBox::BuildAABB(Pad.Base + FVector(0, 0, 26.0f), FVector(46.0f, 200.0f, 24.0f));
		if (bPlayerLive && Pad.Kick < 0.6f && Player->GetVelocity().Z < 120.0f && Box.Intersect(PlayerBox))
		{
			Pad.Kick = 1.0f;
			Player->Launch(Play::PadLaunch);
			if (Fx)
			{
				Fx->Burst(Pad.Base + FVector(0, 0, 30.0f), 36, 150.0f, 900.0f, 0.5f, 5.0f, FLinearColor(0.35f, 1.0f, 0.55f) * 28.0f, -400.0f, FVector(0, 0, 500.0f));
			}
		}
	}

	for (FCrumble& K : Crumbles)
	{
		const FBox Stand(K.Base + FVector(6.0f, -200.0f, 0.0f), K.Base + FVector(K.W * Spark::Cell - 6.0f, 200.0f, 55.0f));
		switch (K.State)
		{
		case 0:
			if (bPlayerLive && Player->GetCharacterMovement()->IsMovingOnGround() && Stand.Intersect(PlayerBox))
			{
				K.State = 1;
				K.Timer = Play::CrumbleDelay;
				FSparkEvents::Send(ESparkEvent::Crumble, 0.0f, K.Base);
			}
			break;
		case 1:
			K.Timer -= DeltaTime;
			if (Fx && FMath::FRand() < 0.5f)
			{
				Fx->Emit(K.Base + FVector(FMath::FRandRange(0.0f, K.W * Spark::Cell), FMath::FRandRange(-80.0f, 80.0f), -20.0f), FVector(0, 0, -FMath::FRandRange(50.0f, 300.0f)), 0.5f, 4.0f, FLinearColor(0.5f, 0.3f, 0.15f) * 6.0f, -900.0f);
			}
			if (K.Timer <= 0.0f)
			{
				K.State = 2;
				K.Timer = Play::CrumbleReturn;
				K.Fall = 0.0f;
				K.Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			}
			break;
		default:
			K.Timer -= DeltaTime;
			K.Fall += (300.0f + K.Fall * 3.0f) * DeltaTime;
			if (K.Timer <= 0.0f && !Stand.ExpandBy(FVector(20.0f, 0.0f, 60.0f)).Intersect(PlayerBox))
			{
				K.State = 0;
				K.Fall = 0.0f;
				K.Box->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
				if (Fx)
				{
					Fx->Burst(K.Base + FVector(K.W * 50.0f, 0, -10.0f), 12, 40.0f, 240.0f, 0.4f, 4.0f, FLinearColor(0.6f, 0.75f, 0.9f) * 10.0f, 0.0f);
				}
			}
			break;
		}
		for (int32 i = 0; i < K.Visuals.Num(); ++i)
		{
			const FVector Shake = K.State == 1 ? FVector(FMath::Sin(Time * 70.0f + i) * 3.0f, 0.0f, FMath::Sin(Time * 93.0f + i * 2.0f) * 2.0f) : FVector::ZeroVector;
			K.Visuals[i]->SetWorldLocationAndRotation(K.Base + FVector(i * Spark::Cell, 0.0f, -K.Fall * (1.0f + 0.15f * i)) + Shake,
				FRotator(K.State == 2 ? K.Fall * 0.05f * (i % 2 == 0 ? 1.0f : -1.0f) : 0.0f, 0.0f, 0.0f));
			K.Visuals[i]->SetVisibility(K.Fall < 2600.0f);
		}
	}

	// Sockets and the doors they open.
	for (FSocket& S : Sockets)
	{
		if (bPlayerLive && !S.bLit && FBox::BuildAABB(S.Pos, FVector(58.0f, 200.0f, 58.0f)).Intersect(PlayerBox))
		{
			S.bLit = true;
			S.Timer = Play::SocketTime;
			bool bAll = true;
			for (const FSocket& Other : Sockets)
			{
				bAll &= Other.Group != S.Group || Other.bLit;
			}
			if (bAll)
			{
				for (FSocket& Other : Sockets)
				{
					Other.bLocked |= Other.Group == S.Group;
				}
				for (FDoor& D : Doors)
				{
					if (D.Group == S.Group && !D.bOpen)
					{
						D.bOpen = true;
						FSparkEvents::Send(ESparkEvent::DoorOpened, 0.0f, D.Base);
					}
				}
			}
			FSparkEvents::Send(ESparkEvent::SocketLit, bAll ? 1.0f : 0.0f, S.Pos);
			if (S.Mid)
			{
				S.Mid->SetVectorParameterValue(TEXT("Color"), Spark::Color(Polarity));
			}
			S.Light->SetLightColor(Spark::Color(Polarity));
			if (Fx)
			{
				Fx->Burst(S.Pos, 40, 100.0f, 900.0f, 0.6f, 5.0f, Spark::Color(Polarity) * 30.0f, -200.0f);
			}
		}
		if (S.bLit && !S.bLocked)
		{
			S.Timer -= DeltaTime;
			if (S.Timer <= 0.0f)
			{
				S.bLit = false;
				FSparkEvents::Send(ESparkEvent::SocketLost, 0.0f, S.Pos);
			}
		}
		// Unlit: a dull ember. Lit: bright, ticking faster as its time runs out.
		float Target = 0.0f;
		if (S.bLit)
		{
			Target = S.bLocked ? 1.0f : (FMath::Sin(Time * (S.Timer < 2.5f ? 26.0f : 9.0f)) > -0.3f ? 1.0f : 0.35f);
		}
		S.Glow = FMath::FInterpTo(S.Glow, Target, DeltaTime, 14.0f);
		if (!S.bLit && S.Glow < 0.05f && S.Mid)
		{
			S.Mid->SetVectorParameterValue(TEXT("Color"), Play::Ember);
			S.Light->SetLightColor(Play::Ember);
		}
		if (S.Mid)
		{
			S.Mid->SetScalarParameterValue(TEXT("Intensity"), 1.2f + 44.0f * S.Glow);
		}
		S.Light->SetIntensity(5.0f + 170.0f * S.Glow);
	}
	for (FDoor& D : Doors)
	{
		if (D.bOpen && D.Open < 1.0f)
		{
			D.Open = FMath::Min(1.0f, D.Open + DeltaTime / 0.9f);
			const float Lift = FMath::InterpEaseInOut(0.0f, 1.0f, D.Open, 2.0f) * (D.H * Spark::Cell - 12.0f);
			if (D.Visual)
			{
				D.Visual->SetWorldLocation(D.Base + FVector(0, 0, Lift));
			}
			else
			{
				D.Box->SetWorldLocation(FVector(D.Base.X, -100.0f, D.Base.Z + D.H * Spark::Cell * 0.5f + Lift));
			}
			if (D.Open > 0.35f)
			{
				D.Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			}
			D.Light->SetLightColor(FLinearColor(0.3f, 1.0f, 0.5f));
			if (Fx)
			{
				Fx->Emit(D.Base + FVector(FMath::FRandRange(-30.0f, 30.0f), FMath::FRandRange(-200.0f, 80.0f), Lift), FVector(FMath::FRandRange(-200.0f, 200.0f), 0, FMath::FRandRange(0.0f, 200.0f)), 0.4f, 4.0f, Play::Ember * 20.0f, -900.0f);
			}
			Player->Shake(0.18f * FMath::Clamp(1.0f - FVector::Dist(P, D.Base) / 2000.0f, 0.0f, 1.0f));
		}
	}

	for (FLift& L : Lifts)
	{
		// Glide between the ends and rest a moment at each.
		const float Wave = 0.5f - 0.5f * FMath::Cos(2.0f * PI * (Time / L.Period + L.Phase));
		const float U = FMath::SmoothStep(0.12f, 0.88f, Wave);
		L.Pos = FMath::Lerp(L.A, L.B, U);
		L.Box->SetWorldLocation(L.Pos + FVector(150.0f, 0.0f, -15.0f));
		if (L.Visual)
		{
			L.Visual->SetWorldLocation(L.Pos);
		}
	}

	for (FPowerCell& K : Cells)
	{
		if (K.bTaken)
		{
			continue;
		}
		const FVector At = K.Pos + FVector(0, 0, FMath::Sin(Time * 1.8f + K.Phase) * 12.0f);
		if (K.Mesh)
		{
			K.Mesh->SetWorldLocationAndRotation(At, FRotator(0.0f, Time * 90.0f, 0.0f));
		}
		K.Light->SetIntensity(60.0f + 25.0f * FMath::Sin(Time * 4.0f + K.Phase));
		if (bPlayerLive && FBox::BuildAABB(K.Pos, FVector(55.0f, 200.0f, 60.0f)).Intersect(PlayerBox))
		{
			K.bTaken = true;
			++CellsTaken;
			if (K.Mesh) { K.Mesh->SetVisibility(false, true); }
			K.Light->SetIntensity(0.0f);
			Player->Shake(0.3f);
			FSparkEvents::Send(ESparkEvent::CellCollected, static_cast<float>(CellsTaken), K.Pos);
			if (Fx)
			{
				Fx->Burst(K.Pos, 90, 200.0f, 1500.0f, 0.9f, 6.0f, FLinearColor(0.75f, 0.5f, 1.0f) * 32.0f, -200.0f);
			}
		}
	}

	for (FHintSpot& Spot : HintSpots)
	{
		if (!Spot.bShown && bPlayerLive && FVector::DistSquared(P, Spot.Pos) < FMath::Square(320.0f))
		{
			Spot.bShown = true;
			FSparkEvents::Send(ESparkEvent::Hint, static_cast<float>(Spot.Id));
		}
	}

	UpdateSurge(Player, DeltaTime);
}
