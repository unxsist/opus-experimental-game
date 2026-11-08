#include "StormEnvironment.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Kismet/GameplayStatics.h"
#include "StormPawn.h"
#include "StormLightning.h"
#include "Materials/MaterialInterface.h"

AStormEnvironment::AStormEnvironment()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void AStormEnvironment::BeginPlay()
{
	Super::BeginPlay();
	UWorld* World = GetWorld();
	FActorSpawnParameters Params;
	Params.Owner = this;

	// Sun
	ADirectionalLight* Sun = World->SpawnActor<ADirectionalLight>(ADirectionalLight::StaticClass(),
		FTransform(FRotator(-SunElevation, SunAzimuth, 0.0f), FVector::ZeroVector), Params);
	if (UDirectionalLightComponent* SunLight = Cast<UDirectionalLightComponent>(Sun->GetLightComponent()))
	{
		SunLight->SetMobility(EComponentMobility::Movable);
		SunLight->SetIntensity(10.0f);
		SunLight->SetAtmosphereSunLight(true);
		SunLight->SetDynamicShadowCascades(4);
		SunLight->SetCastShadows(true);
		SunLight->bUseTemperature = true;
		SunLight->Temperature = 5100.0f;
		// Ruisdael light: cloud shadows racing over the polder.
		SunLight->bCastCloudShadows = true;
		SunLight->CloudShadowStrength = 0.85f;
		SunLight->CloudShadowOnAtmosphereStrength = 0.6f;
		SunLight->CloudShadowOnSurfaceStrength = 1.0f;
	}
	Spawned.Add(Sun);
	SunComponent = Cast<UDirectionalLightComponent>(Sun->GetLightComponent());

	// Atmosphere, sky light, clouds, fog
	ASkyAtmosphere* Atmosphere = World->SpawnActor<ASkyAtmosphere>(ASkyAtmosphere::StaticClass(), FTransform::Identity, Params);
	if (USkyAtmosphereComponent* Atmo = Atmosphere->FindComponentByClass<USkyAtmosphereComponent>())
	{
		// The planet beyond the land reads as distant polder, not a dark band.
		Atmo->SetGroundAlbedo(FColor(46, 58, 34));
		Atmo->SetMieScatteringScale(0.012f);
	}
	Spawned.Add(Atmosphere);

	ASkyLight* Sky = World->SpawnActor<ASkyLight>(ASkyLight::StaticClass(), FTransform::Identity, Params);
	if (USkyLightComponent* SkyLight = Sky->GetLightComponent())
	{
		SkyLight->SetMobility(EComponentMobility::Movable);
		SkyLight->bRealTimeCapture = true;
		SkyLight->SetIntensity(1.0f);
		SkyLight->RecaptureSky();
	}
	Spawned.Add(Sky);

	AVolumetricCloud* Clouds = World->SpawnActor<AVolumetricCloud>(AVolumetricCloud::StaticClass(), FTransform::Identity, Params);
	if (UVolumetricCloudComponent* CloudComp = Clouds->FindComponentByClass<UVolumetricCloudComponent>())
	{
		if (UMaterialInterface* CloudMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Generated/Materials/MI_Clouds.MI_Clouds")))
		{
			CloudMaterial = UMaterialInstanceDynamic::Create(CloudMat, this);
			CloudComp->SetMaterial(CloudMaterial);
		}
		// Low, heavy Dutch cloud deck.
		CloudComp->SetLayerBottomAltitude(1.2f);
		CloudComp->SetLayerHeight(6.0f);
	}
	Spawned.Add(Clouds);

	AStormLightning* Lightning = World->SpawnActorDeferred<AStormLightning>(AStormLightning::StaticClass(), FTransform::Identity, this);
	Lightning->CloudMaterial = CloudMaterial;
	Lightning->FinishSpawning(FTransform::Identity);
	Spawned.Add(Lightning);

	AExponentialHeightFog* Fog = World->SpawnActor<AExponentialHeightFog>(AExponentialHeightFog::StaticClass(), FTransform::Identity, Params);
	if (UExponentialHeightFogComponent* FogComp = Fog->GetComponent())
	{
		FogComp->SetFogDensity(0.01f);
		FogComp->SetFogHeightFalloff(0.09f);
		FogComp->SetStartDistance(8000.0f);
		FogComp->SetVolumetricFog(true);
		FogComp->SetVolumetricFogScatteringDistribution(0.6f);
	}
	Spawned.Add(Fog);

	// Crisp image: no grain, no motion blur, light vignette.
	APostProcessVolume* Post = World->SpawnActor<APostProcessVolume>(APostProcessVolume::StaticClass(), FTransform::Identity, Params);
	Post->bUnbound = true;
	Post->Settings.bOverride_FilmGrainIntensity = true;
	Post->Settings.FilmGrainIntensity = 0.0f;
	Post->Settings.bOverride_MotionBlurAmount = true;
	Post->Settings.MotionBlurAmount = 0.0f;
	Post->Settings.bOverride_VignetteIntensity = true;
	Post->Settings.VignetteIntensity = 0.15f;
	// Golden Age light: warm highlights, cool shadows, a little extra contrast.
	Post->Settings.bOverride_ColorSaturation = true;
	Post->Settings.ColorSaturation = FVector4(1.05f, 1.05f, 1.05f, 1.0f);
	Post->Settings.bOverride_ColorContrast = true;
	Post->Settings.ColorContrast = FVector4(1.08f, 1.08f, 1.08f, 1.0f);
	Post->Settings.bOverride_ColorGainHighlights = true;
	Post->Settings.ColorGainHighlights = FVector4(1.04f, 1.0f, 0.94f, 1.0f);
	Post->Settings.bOverride_ColorGainShadows = true;
	Post->Settings.ColorGainShadows = FVector4(0.94f, 0.98f, 1.06f, 1.0f);
	Post->Settings.bOverride_AutoExposureBias = true;
	Post->Settings.AutoExposureBias = -0.3f;
	Spawned.Add(Post);

	if (!FParse::Param(FCommandLine::Get(), TEXT("greybox")))
	{
		return;
	}

	// Ground: a big flat polder.
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UMaterialInterface* BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	const float Size = GroundSizeMeters;
	AStaticMeshActor* Ground = World->SpawnActorDeferred<AStaticMeshActor>(AStaticMeshActor::StaticClass(),
		FTransform(FRotator::ZeroRotator, FVector(0.0f, 0.0f, -100.0f), FVector(Size, Size, 2.0f)));
	if (Ground)
	{
		UStaticMeshComponent* GroundMesh = Ground->GetStaticMeshComponent();
		GroundMesh->SetMobility(EComponentMobility::Movable);
		GroundMesh->SetStaticMesh(Cube);
		if (BaseMat)
		{
			UMaterialInstanceDynamic* GroundMat = UMaterialInstanceDynamic::Create(BaseMat, this);
			GroundMat->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.11f, 0.17f, 0.07f));
			GroundMesh->SetMaterial(0, GroundMat);
		}
		GroundMesh->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
		Ground->FinishSpawning(FTransform(FRotator::ZeroRotator, FVector(0.0f, 0.0f, -100.0f), FVector(Size, Size, 2.0f)));
		Ground->GetStaticMeshComponent()->SetCollisionObjectType(ECC_WorldStatic);
		Spawned.Add(Ground);
	}
}

void AStormEnvironment::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	// The sky follows the storm: fair cumulus for a dust devil, a heavy storm deck at Code Rood.
	const AStormPawn* Storm = Cast<AStormPawn>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!Storm || !CloudMaterial)
	{
		return;
	}
	const float Target = FMath::Clamp(Storm->GetCondensation() * 0.8f + Storm->GetTier() * 0.05f, 0.0f, 1.0f);
	StormCloud = FMath::FInterpTo(StormCloud, Target, DeltaTime, 0.3f);
	CloudMaterial->SetScalarParameterValue(TEXT("StormClouds"), StormCloud);
	if (SunComponent)
	{
		// The land darkens under the storm deck, but never goes flat: shafts still break through.
		SunComponent->SetIntensity(FMath::Lerp(10.0f, 5.5f, StormCloud));
	}
}
