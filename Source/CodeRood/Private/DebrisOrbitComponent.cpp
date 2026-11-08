#include "DebrisOrbitComponent.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "StormSettings.h"

UDebrisOrbitComponent::UDebrisOrbitComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	Random.Initialize(0xC0DE);
}

int32 UDebrisOrbitComponent::FindOrAddGroup(UStaticMesh* Mesh, UMaterialInterface* Material)
{
	const TPair<UStaticMesh*, UMaterialInterface*> Key(Mesh, Material);
	if (const int32* Found = GroupLookup.Find(Key))
	{
		return *Found;
	}

	AActor* Owner = GetOwner();
	UInstancedStaticMeshComponent* Instances = NewObject<UInstancedStaticMeshComponent>(Owner);
	Instances->SetStaticMesh(Mesh);
	if (Material)
	{
		Instances->SetMaterial(0, Material);
	}
	Instances->SetMobility(EComponentMobility::Movable);
	Instances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Instances->SetCastShadow(true);
	Instances->NumCustomDataFloats = 3;
	Instances->SetUsingAbsoluteLocation(true);
	Instances->SetUsingAbsoluteRotation(true);
	Instances->SetUsingAbsoluteScale(true);
	Instances->RegisterComponent();
	Instances->SetWorldTransform(FTransform::Identity);
	InstanceComponents.Add(Instances);

	FGroup& Group = Groups.AddDefaulted_GetRef();
	Group.Instances = Instances;
	const int32 Index = Groups.Num() - 1;
	GroupLookup.Add(Key, Index);
	return Index;
}

void UDebrisOrbitComponent::AddDebris(UStaticMesh* Mesh, UMaterialInterface* Material, const FTransform& WorldTransform, float MassKg, float LiftLimitKg,
	const FLinearColor& Color)
{
	if (!Mesh)
	{
		return;
	}

	const int32 GroupIndex = FindOrAddGroup(Mesh, Material);
	FGroup& Group = Groups[GroupIndex];

	FOrbitParticle P;
	P.MassKg = MassKg;
	P.Scale = WorldTransform.GetScale3D();
	// Heavier debris (relative to what the storm can lift) rides lower and closer to the wall.
	const float Heaviness = FMath::Clamp(MassKg / FMath::Max(LiftLimitKg, 0.01f), 0.0f, 1.0f);
	const float U = Random.FRand();
	P.HeightFrac = FMath::Clamp(U * U * (1.0f - 0.6f * Heaviness) + 0.02f, 0.02f, 1.0f);
	P.RadiusFrac = Random.FRandRange(0.8f, 1.6f);
	const FVector Offset = WorldTransform.GetLocation() - Center;
	P.Angle = FMath::Atan2(Offset.Y, Offset.X);
	P.SpeedScale = Random.FRandRange(0.75f, 1.2f) * (1.0f - 0.35f * Heaviness);
	P.BobPhase = Random.FRandRange(0.0f, 2.0f * PI);
	P.BobRate = Random.FRandRange(0.3f, 1.2f);
	P.SpinAxis = Random.GetUnitVector();
	P.SpinRate = Random.FRandRange(1.0f, 6.0f) * (1.0f - 0.6f * Heaviness);
	P.CaptureLocation = WorldTransform.GetLocation();
	P.CaptureRotation = WorldTransform.GetRotation();
	P.Blend = 0.0f;
	P.Color = Color;

	Group.Particles.Add(P);
	Group.Transforms.Add(WorldTransform);
	const int32 Index = Group.Instances->AddInstance(WorldTransform, /*bWorldSpace=*/ true);
	const float Custom[3] = { Color.R, Color.G, Color.B };
	Group.Instances->SetCustomData(Index, MakeArrayView(Custom, 3), /*bMarkRenderStateDirty=*/ true);
	++TotalParticles;

	EnforceCap();
}

void UDebrisOrbitComponent::RemoveParticle(int32 GroupIndex, int32 ParticleIndex)
{
	FGroup& Group = Groups[GroupIndex];
	const int32 Last = Group.Particles.Num() - 1;
	if (ParticleIndex != Last)
	{
		Group.Particles[ParticleIndex] = Group.Particles[Last];
		Group.Transforms[ParticleIndex] = Group.Transforms[Last];
		Group.Instances->UpdateInstanceTransform(ParticleIndex, Group.Transforms[ParticleIndex], /*bWorldSpace=*/ true, /*bMarkRenderStateDirty=*/ false, /*bTeleport=*/ true);
		const FLinearColor& C = Group.Particles[ParticleIndex].Color;
		const float Custom[3] = { C.R, C.G, C.B };
		Group.Instances->SetCustomData(ParticleIndex, MakeArrayView(Custom, 3), /*bMarkRenderStateDirty=*/ false);
	}
	Group.Particles.RemoveAt(Last, EAllowShrinking::No);
	Group.Transforms.RemoveAt(Last, EAllowShrinking::No);
	Group.Instances->RemoveInstance(Last);
	--TotalParticles;
}

void UDebrisOrbitComponent::EnforceCap()
{
	const int32 Cap = UStormSettings::Get().MaxOrbitParticles;
	// Over the cap, drop the lightest visible piece. Its mass stays with the storm.
	while (TotalParticles > Cap)
	{
		int32 BestGroup = INDEX_NONE;
		int32 BestIndex = INDEX_NONE;
		float BestMass = TNumericLimits<float>::Max();
		// Sample instead of scanning everything; good enough to find light debris.
		for (int32 Sample = 0; Sample < 24; ++Sample)
		{
			const int32 G = Random.RandRange(0, Groups.Num() - 1);
			if (Groups[G].Particles.Num() == 0)
			{
				continue;
			}
			const int32 I = Random.RandRange(0, Groups[G].Particles.Num() - 1);
			if (Groups[G].Particles[I].MassKg < BestMass)
			{
				BestMass = Groups[G].Particles[I].MassKg;
				BestGroup = G;
				BestIndex = I;
			}
		}
		if (BestGroup == INDEX_NONE)
		{
			break;
		}
		RemoveParticle(BestGroup, BestIndex);
	}
}

FVector UDebrisOrbitComponent::OrbitLocation(const FOrbitParticle& P) const
{
	// The funnel widens with height, like a real condensation funnel and debris cloud.
	const float Bob = FMath::Sin(P.BobPhase) * 0.04f;
	const float H = FMath::Clamp(P.HeightFrac + Bob, 0.0f, 1.05f);
	const float FunnelRadius = CoreRadius * (1.05f + 1.5f * H * H + 0.5f * (1.0f - H) * (1.0f - H));
	const float R = FunnelRadius * P.RadiusFrac;
	return Center + FVector(FMath::Cos(P.Angle) * R, FMath::Sin(P.Angle) * R, H * FunnelHeight);
}

FVector UDebrisOrbitComponent::OrbitVelocity(const FOrbitParticle& P) const
{
	const float FunnelRadius = CoreRadius * (1.05f + 1.5f * P.HeightFrac * P.HeightFrac);
	const float R = FMath::Max(FunnelRadius * P.RadiusFrac, 50.0f);
	const float Speed = MaxTangentialSpeed * P.SpeedScale;
	// Counter-clockwise seen from above, like a northern-hemisphere tornado.
	return FVector(-FMath::Sin(P.Angle), FMath::Cos(P.Angle), 0.0f) * Speed * FMath::Min(1.0f, R / FMath::Max(CoreRadius, 1.0f));
}

void UDebrisOrbitComponent::Collapse()
{
	if (bCollapsing)
	{
		return;
	}
	bCollapsing = true;
	CollapseTime = 0.0f;
	for (FGroup& Group : Groups)
	{
		for (FOrbitParticle& P : Group.Particles)
		{
			P.FallVelocity = OrbitVelocity(P) * 0.5f;
			P.FallDelay = Random.FRandRange(0.0f, 2.5f);
		}
	}
}

void UDebrisOrbitComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (bCollapsing)
	{
		// Rain down: keep momentum, fall under gravity, vanish on reaching the ground.
		CollapseTime += DeltaTime;
		for (FGroup& Group : Groups)
		{
			for (int32 i = 0; i < Group.Particles.Num(); ++i)
			{
				FOrbitParticle& P = Group.Particles[i];
				FTransform& Xf = Group.Transforms[i];
				if (CollapseTime < P.FallDelay)
				{
					continue;
				}
				P.FallVelocity += FVector(0.0f, 0.0f, -980.0f) * DeltaTime;
				P.FallVelocity *= 1.0f - FMath::Min(0.6f * DeltaTime, 0.5f);
				FVector Loc = Xf.GetLocation() + P.FallVelocity * DeltaTime;
				P.SpinAngle += P.SpinRate * DeltaTime;
				if (Loc.Z < Center.Z)
				{
					Loc.Z = Center.Z;
					Xf.SetScale3D(FVector::ZeroVector);
				}
				Xf.SetLocation(Loc);
				Xf.SetRotation(FQuat(P.SpinAxis, P.SpinAngle) * P.CaptureRotation);
			}
			if (Group.Particles.Num() > 0)
			{
				Group.Instances->BatchUpdateInstancesTransforms(0, Group.Transforms, true, true, true);
			}
		}
		return;
	}

	for (FGroup& Group : Groups)
	{
		const int32 Num = Group.Particles.Num();
		if (Num == 0)
		{
			continue;
		}

		for (int32 i = 0; i < Num; ++i)
		{
			FOrbitParticle& P = Group.Particles[i];
			const float FunnelRadius = CoreRadius * (1.05f + 1.5f * P.HeightFrac * P.HeightFrac);
			const float R = FMath::Max(FunnelRadius * P.RadiusFrac, 50.0f);
			// Angular speed from tangential speed, capped so huge storms don't look sped up.
			const float AngularSpeed = FMath::Min(MaxTangentialSpeed * P.SpeedScale / R, 7.0f);
			P.Angle = FMath::Fmod(P.Angle + AngularSpeed * DeltaTime, 2.0f * PI);
			P.BobPhase += P.BobRate * DeltaTime;
			P.SpinAngle += P.SpinRate * DeltaTime;
			P.Blend = FMath::Min(1.0f, P.Blend + DeltaTime * 1.6f);

			const FVector Target = OrbitLocation(P);
			const float Alpha = FMath::SmoothStep(0.0f, 1.0f, P.Blend);
			const FVector Location = FMath::Lerp(P.CaptureLocation, Target, Alpha);
			const FQuat Spin(P.SpinAxis, P.SpinAngle);
			Group.Transforms[i] = FTransform(Spin * P.CaptureRotation, Location, P.Scale);
		}

		Group.Instances->BatchUpdateInstancesTransforms(0, Group.Transforms, /*bWorldSpace=*/ true, /*bMarkRenderStateDirty=*/ true, /*bTeleport=*/ true);
	}
}

void UDebrisOrbitComponent::ReleaseDebris(float Fraction, TArray<FReleasedDebris>& OutReleased)
{
	const int32 Count = FMath::Clamp(FMath::CeilToInt(TotalParticles * Fraction), TotalParticles > 0 ? 1 : 0, TotalParticles);
	for (int32 n = 0; n < Count && TotalParticles > 0; ++n)
	{
		// Mildly heavy-biased: best of two random picks.
		int32 BestGroup = INDEX_NONE;
		int32 BestIndex = INDEX_NONE;
		float BestMass = -1.0f;
		for (int32 Sample = 0; Sample < 2; ++Sample)
		{
			const int32 G = Random.RandRange(0, Groups.Num() - 1);
			if (Groups[G].Particles.Num() == 0)
			{
				continue;
			}
			const int32 I = Random.RandRange(0, Groups[G].Particles.Num() - 1);
			if (Groups[G].Particles[I].MassKg > BestMass)
			{
				BestMass = Groups[G].Particles[I].MassKg;
				BestGroup = G;
				BestIndex = I;
			}
		}
		if (BestGroup == INDEX_NONE)
		{
			continue;
		}

		const FGroup& Group = Groups[BestGroup];
		const FOrbitParticle& P = Group.Particles[BestIndex];
		FReleasedDebris& Out = OutReleased.AddDefaulted_GetRef();
		Out.Mesh = Group.Instances->GetStaticMesh();
		Out.Material = Group.Instances->GetMaterial(0);
		Out.Transform = Group.Transforms[BestIndex];
		Out.MassKg = P.MassKg;
		Out.OrbitVelocity = OrbitVelocity(P);
		Out.Color = P.Color;
		RemoveParticle(BestGroup, BestIndex);
	}
}
