#include "StormProp.h"

#include "Components/StaticMeshComponent.h"

AStormProp::AStormProp()
{
	PrimaryActorTick.bCanEverTick = false;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	SetRootComponent(Mesh);
	Mesh->SetCollisionProfileName(UCollisionProfile::PhysicsActor_ProfileName);
	Mesh->SetSimulatePhysics(false);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->BodyInstance.bUseCCD = false;
}

void AStormProp::BeginPlay()
{
	Super::BeginPlay();
	Mesh->SetMassOverrideInKg(NAME_None, MassKg, true);
}

void AStormProp::Configure(UStaticMesh* InMesh, UMaterialInterface* InMaterial, const FVector& InScale, float InMassKg, float InAnchorKg)
{
	Mesh->SetStaticMesh(InMesh);
	if (InMaterial)
	{
		Mesh->SetMaterial(0, InMaterial);
	}
	SetActorScale3D(InScale);
	MassKg = InMassKg;
	AnchorKg = InAnchorKg;
	Mesh->SetMassOverrideInKg(NAME_None, MassKg, true);
}

void AStormProp::Wake()
{
	if (bAwake)
	{
		return;
	}
	bAwake = true;
	Mesh->SetSimulatePhysics(true);
	Mesh->SetMassOverrideInKg(NAME_None, MassKg, true);
	Mesh->WakeAllRigidBodies();
}

UStaticMesh* AStormProp::GetStaticMesh() const
{
	return Mesh ? Mesh->GetStaticMesh() : nullptr;
}

UMaterialInterface* AStormProp::GetMaterial() const
{
	return Mesh ? Mesh->GetMaterial(0) : nullptr;
}
