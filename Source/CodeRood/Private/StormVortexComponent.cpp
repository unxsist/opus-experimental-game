#include "StormVortexComponent.h"

#include "Components/StaticMeshComponent.h"
#include "DebrisOrbitComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "StormFodderField.h"
#include "StormPawn.h"
#include "StormProp.h"
#include "StormSettings.h"

DEFINE_LOG_CATEGORY_STATIC(LogStormVortex, Log, All);

UStormVortexComponent::UStormVortexComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

AStormPawn* UStormVortexComponent::GetStorm() const
{
	return Cast<AStormPawn>(GetOwner());
}

FVector UStormVortexComponent::WindVelocityAt(const FVector& Location, bool bLiftable) const
{
	const AStormPawn* Storm = GetStorm();
	const UStormSettings& S = UStormSettings::Get();
	const FVector Center = Storm->GetActorLocation();
	const float R = Storm->GetCoreRadius();
	const float FunnelHeight = Storm->GetFunnelHeight();

	FVector Offset = Location - Center;
	const float Height = Offset.Z;
	Offset.Z = 0.0f;
	const float Dist = FMath::Max(Offset.Size(), 1.0f);
	const FVector Radial = Offset / Dist;
	const FVector Tangent(-Radial.Y, Radial.X, 0.0f);

	// Rankine vortex: rigid rotation inside the core, 1/r falloff outside.
	const float Tangential = Dist < R ? S.MaxTangentialSpeed * (Dist / R) : S.MaxTangentialSpeed * (R / Dist);

	// Inflow is strongest just outside the core, where real tornadoes feed.
	const float InflowShape = Dist < R ? (Dist / R) * 0.5f : FMath::Clamp(1.6f * R / Dist, 0.0f, 1.0f);
	const float Inflow = S.InflowAccel * InflowShape * 0.5f;

	// Updraft inside the core, fading toward the top of the funnel.
	float Updraft = 0.0f;
	if (bLiftable && Dist < R * 1.4f)
	{
		const float HeightFade = 1.0f - FMath::Clamp(Height / FMath::Max(FunnelHeight, 1.0f), 0.0f, 1.0f);
		Updraft = S.LiftAccel * 0.45f * (1.0f - FMath::Clamp(Dist / (R * 1.4f), 0.0f, 1.0f)) * HeightFade + 120.0f;
	}

	return Tangent * Tangential - Radial * Inflow + FVector::UpVector * Updraft + Storm->GetStormVelocity() * 0.6f;
}

void UStormVortexComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	AStormPawn* Storm = GetStorm();
	UWorld* World = GetWorld();
	if (!Storm || !World || DeltaTime <= 0.0f || Storm->IsDissipating())
	{
		return;
	}

	const UStormSettings& S = UStormSettings::Get();
	const FVector Center = Storm->GetActorLocation();
	const float R = Storm->GetCoreRadius();
	// Huge storms don't need their pull to reach 200 m: cap how far beyond the core it extends.
	const float Influence = FMath::Min(R * S.InfluenceRadiusMultiplier, R + 6000.0f);
	const float FunnelHeight = Storm->GetFunnelHeight();
	const float Lift = Storm->GetLiftLimitKg();
	const float Now = World->GetTimeSeconds();

	// A tall box around the funnel catches ground props out to the full influence radius, and airborne ones.
	const float HalfHeight = (FunnelHeight + Influence) * 0.5f;
	TArray<FOverlapResult> Overlaps;
	FCollisionObjectQueryParams ObjectParams;
	ObjectParams.AddObjectTypesToQuery(ECC_PhysicsBody);
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(StormVortex), false, Storm);
	World->OverlapMultiByObjectType(Overlaps, Center + FVector(0, 0, HalfHeight - Influence * 0.25f), FQuat::Identity, ObjectParams,
		FCollisionShape::MakeBox(FVector(Influence, Influence, HalfHeight)), QueryParams);

	FrameFodderCaptured = 0;
	FramePropsCaptured = 0;
	FrameWoken = 0;
	CaptureFodder(Center, R * S.CaptureRadiusFraction, Lift);

	ActiveBodies = 0;
	const int32 OverlapCount = Overlaps.Num();
	// Budget: only the nearest bodies get wind forces each frame; the rest keep their momentum.
	constexpr int32 MaxForcedBodies = 350;
	if (Overlaps.Num() > MaxForcedBodies)
	{
		Overlaps.Sort([&Center](const FOverlapResult& A, const FOverlapResult& B)
		{
			const AActor* AA = A.GetActor();
			const AActor* BA = B.GetActor();
			return (AA ? FVector::DistSquared2D(AA->GetActorLocation(), Center) : FLT_MAX) < (BA ? FVector::DistSquared2D(BA->GetActorLocation(), Center) : FLT_MAX);
		});
		Overlaps.SetNum(MaxForcedBodies, EAllowShrinking::No);
	}
	TSet<AStormProp*> Seen;
	for (const FOverlapResult& Hit : Overlaps)
	{
		AStormProp* Prop = Cast<AStormProp>(Hit.GetActor());
		if (!Prop || !IsValid(Prop) || Seen.Contains(Prop) || Prop->StormIgnoreUntil > Now)
		{
			continue;
		}
		Seen.Add(Prop);

		const float Mass = Prop->MassKg;
		const float Resistance = Mass + Prop->AnchorKg;
		const bool bLiftable = Resistance <= Lift;
		FVector Offset = Prop->GetActorLocation() - Center;
		const float Height = Offset.Z;
		Offset.Z = 0.0f;
		const float Dist = Offset.Size();
		if (Dist > Influence)
		{
			continue;
		}

		// Too heavy to move at all, too close to the core to ignore: the storm stumbles.
		if (!bLiftable && Dist < R * 0.6f && Height < FunnelHeight * 0.5f && Mass > Lift * 3.0f)
		{
			if (Now - LastBumpTime > 0.5f)
			{
				LastBumpTime = Now;
				const FVector Away = Dist > 1.0f ? -Offset / Dist : -Storm->GetStormVelocity().GetSafeNormal2D();
				Storm->Bump(Away, Mass);
			}
			continue;
		}

		// Wake only what the storm can affect. Heavy unanchored things get shoved near the core.
		if (!Prop->IsAwake())
		{
			const bool bShovable = Prop->AnchorKg <= 0.0f && Mass <= Lift * 8.0f && Dist < R * 1.5f;
			if (!bLiftable && !bShovable)
			{
				continue;
			}
			Prop->Wake();
			++FrameWoken;
		}

		// Capture: anything liftable that reaches the core is taken at once; the orbit lifts it into the funnel.
		// Things circling just outside the core get taken after a moment too.
		if (bLiftable && Dist < R * 1.6f)
		{
			Prop->NearCoreTime += DeltaTime;
		}
		if (bLiftable && (Dist < R * S.CaptureRadiusFraction || Prop->NearCoreTime > 0.7f))
		{
			if (UDebrisOrbitComponent* Orbit = Storm->GetDebrisOrbit())
			{
				Orbit->AddDebris(Prop->GetStaticMesh(), Prop->GetMaterial(), Prop->GetActorTransform(), Mass, Lift);
			}
			Storm->RecordCapture(Prop->Kind.IsNone() ? FName("debris") : Prop->Kind, Mass);
			Prop->Destroy();
			++CapturedTotal;
			++FramePropsCaptured;
			continue;
		}

		UStaticMeshComponent* Body = Prop->Mesh;
		if (!Body || !Body->IsSimulatingPhysics())
		{
			continue;
		}
		++ActiveBodies;

		if (!bLiftable)
		{
			++ShovedTotal;
		}

		// Drag the body toward the wind velocity; heavy things only partly respond.
		const float Response = bLiftable ? 1.0f : FMath::Clamp(Lift / FMath::Max(Resistance, 0.01f), 0.0f, 1.0f) * 0.5f;
		const FVector Wind = WindVelocityAt(Prop->GetActorLocation(), bLiftable);
		const FVector Velocity = Body->GetPhysicsLinearVelocity();
		FVector Accel = (Wind - Velocity) * S.VelocityMatchRate * Response;
		if (bLiftable && Dist > 1.0f)
		{
			// Centripetal pull so loose things spiral in instead of being flung straight out.
			const float Tangential = FVector::DotProduct(Velocity, FVector(-Offset.Y, Offset.X, 0.0f) / Dist);
			Accel -= (Offset / Dist) * (Tangential * Tangential / FMath::Max(Dist, R * 0.5f)) * 0.9f;
		}
		if (!bLiftable)
		{
			Accel.Z = FMath::Min(Accel.Z, 0.0f);
		}
		Body->AddForce(Accel, NAME_None, /*bAccelChange=*/ true);

		// Tumble.
		const FVector Spin = FVector::UpVector * 2.0f * Response;
		Body->AddTorqueInRadians(Spin, NAME_None, /*bAccelChange=*/ true);
	}

	if (Now >= NextDiagnosticTime)
	{
		NextDiagnosticTime = Now + 5.0f;
		UE_LOG(LogStormVortex, Display, TEXT("t=%.0fs pos=(%.0f, %.0f) R=%.0f lift=%.1fkg overlaps=%d active=%d captured=%d fodder=%d shoved=%d absorbed=%.0fkg"),
			Now, Center.X, Center.Y, R, Lift, OverlapCount, ActiveBodies, CapturedTotal, FodderTotal, ShovedTotal, Storm->GetAbsorbedKg());
	}
}

void UStormVortexComponent::CaptureFodder(const FVector& Center, float Radius, float Lift)
{
	UWorld* World = GetWorld();
	AStormPawn* Storm = GetStorm();
	if (World->GetTimeSeconds() >= NextFodderRefreshTime)
	{
		NextFodderRefreshTime = World->GetTimeSeconds() + 2.0f;
		FodderFields.Reset();
		for (TActorIterator<AStormFodderField> It(World); It; ++It)
		{
			FodderFields.Add(*It);
		}
	}

	UDebrisOrbitComponent* Orbit = Storm->GetDebrisOrbit();
	for (const TWeakObjectPtr<AStormFodderField>& Weak : FodderFields)
	{
		AStormFodderField* Field = Weak.Get();
		if (!Field || Field->MassPerInstanceKg > Lift)
		{
			continue;
		}
		const float Mass = Field->CaptureInSphere(Center, Radius, 400,
			[Orbit, Lift, Field](UStaticMesh* Mesh, const FTransform& Xf, const FLinearColor& Color)
			{
				Orbit->AddDebris(Mesh, nullptr, Xf, Field->MassPerInstanceKg, Lift, Color);
			});
		if (Mass > 0.0f)
		{
			const int32 Count = FMath::RoundToInt(Mass / FMath::Max(Field->MassPerInstanceKg, 0.0001f));
			FodderTotal += Count;
			FrameFodderCaptured += Count;
			Storm->RecordCapture(TEXT("tulip"), Mass, Count);
		}
	}
}
