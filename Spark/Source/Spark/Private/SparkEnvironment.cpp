#include "SparkEnvironment.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "SparkLevel.h"
#include "SparkTypes.h"

ASparkEnvironment::ASparkEnvironment()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void ASparkEnvironment::BeginPlay()
{
	Super::BeginPlay();
	UWorld* World = GetWorld();
	const Spark::FPalette Palette = Spark::Palette();

	// The key light, falling from high behind the scenery: rims every edge and cuts shafts through the air.
	ADirectionalLight* Moon = World->SpawnActor<ADirectionalLight>(ADirectionalLight::StaticClass(), FTransform(FRotator(-52.0f, 62.0f, 0.0f)));
	if (UDirectionalLightComponent* L = Cast<UDirectionalLightComponent>(Moon->GetLightComponent()))
	{
		L->SetMobility(EComponentMobility::Movable);
		L->SetIntensity(Palette.MoonLux);
		L->SetLightColor(Palette.Moon);
		L->SetCastShadows(true);
		L->SetVolumetricScatteringIntensity(3.0f);
		L->SetAtmosphereSunLight(false);
		L->SetLightingChannels(true, true, false);
		Key = L;
	}
	KeyLux = Palette.MoonLux;
	FillLux = Palette.FillLux;
	FightDim = Palette.FightDim;
	if (Palette.FillLux > 0.0f)
	{
		// Bright places: a soft light with no shadows from the camera's side, so nothing in view goes black.
		ADirectionalLight* Soft = World->SpawnActor<ADirectionalLight>(ADirectionalLight::StaticClass(), FTransform(FRotator(-24.0f, -84.0f, 0.0f)));
		if (UDirectionalLightComponent* L = Cast<UDirectionalLightComponent>(Soft->GetLightComponent()))
		{
			L->SetMobility(EComponentMobility::Movable);
			L->SetIntensity(Palette.FillLux);
			L->SetLightColor(Palette.Fill);
			L->SetCastShadows(false);
			L->SetVolumetricScatteringIntensity(0.4f);
			L->SetAtmosphereSunLight(false);
			L->SetLightingChannels(true, true, false);
			Fill = L;
		}
	}

	AExponentialHeightFog* Fog = World->SpawnActor<AExponentialHeightFog>(AExponentialHeightFog::StaticClass(), FTransform(FVector(0, 0, 0)));
	if (UExponentialHeightFogComponent* F = Fog->GetComponent())
	{
		F->SetFogDensity(Palette.FogDensity);
		F->SetFogHeightFalloff(0.02f);
		F->SetFogInscatteringColor(Palette.Fog);
		F->SetVolumetricFog(true);
		F->SetVolumetricFogScatteringDistribution(0.5f);
		F->SetVolumetricFogExtinctionScale(1.4f);
		F->SetVolumetricFogDistance(9000.0f);
		F->SetVolumetricFogAlbedo(Palette.FogAlbedo);
	}

	float Ev = 1.2f;
	FParse::Value(FCommandLine::Get(), TEXT("ev="), Ev);
	APostProcessVolume* Post = World->SpawnActor<APostProcessVolume>(APostProcessVolume::StaticClass(), FTransform::Identity);
	Post->bUnbound = true;
	FPostProcessSettings& S = Post->Settings;
	// A fixed exposure: darkness stays dark, light stays bright.
	S.bOverride_AutoExposureMinBrightness = true; S.AutoExposureMinBrightness = Ev;
	S.bOverride_AutoExposureMaxBrightness = true; S.AutoExposureMaxBrightness = Ev;
	S.bOverride_AutoExposureBias = true; S.AutoExposureBias = 0.0f;
	S.bOverride_BloomIntensity = true; S.BloomIntensity = Palette.Bloom;
	S.bOverride_BloomThreshold = true; S.BloomThreshold = Palette.BloomThreshold;
	S.bOverride_VignetteIntensity = true; S.VignetteIntensity = Palette.Vignette;
	S.bOverride_SceneFringeIntensity = true; S.SceneFringeIntensity = 0.35f;
	S.bOverride_FilmGrainIntensity = true; S.FilmGrainIntensity = 0.0f;
	S.bOverride_MotionBlurAmount = true; S.MotionBlurAmount = 0.0f;
	S.bOverride_LensFlareIntensity = true; S.LensFlareIntensity = 0.0f;
	S.bOverride_ColorContrast = true; S.ColorContrast = FVector4(1.06f, 1.06f, 1.06f, 1.0f);
	S.bOverride_ColorSaturation = true; S.ColorSaturation = FVector4(1.12f, 1.12f, 1.12f, 1.0f);
	float Fstop = 0.0f;
	if (Spark::Biome() == 4)
	{
		// The workshop is shot close: the robot sharp, the room soft behind it.
		S.bOverride_DepthOfFieldFstop = true; S.DepthOfFieldFstop = 2.2f;
		S.bOverride_DepthOfFieldFocalDistance = true; S.DepthOfFieldFocalDistance = 650.0f;
		S.bOverride_DepthOfFieldSensorWidth = true; S.DepthOfFieldSensorWidth = 60.0f;
	}
	else if (FParse::Value(FCommandLine::Get(), TEXT("fstop="), Fstop) && Fstop > 0.0f)
	{
		// A shallow focus on the play plane: the near and the far soften.
		S.bOverride_DepthOfFieldFstop = true; S.DepthOfFieldFstop = Fstop;
		S.bOverride_DepthOfFieldFocalDistance = true; S.DepthOfFieldFocalDistance = 2300.0f;
		S.bOverride_DepthOfFieldSensorWidth = true; S.DepthOfFieldSensorWidth = 60.0f;
	}
	S.bOverride_LumenSceneLightingQuality = true; S.LumenSceneLightingQuality = 2.0f;
	S.bOverride_LumenFinalGatherQuality = true; S.LumenFinalGatherQuality = 2.0f;
}

void ASparkEnvironment::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (FightDim >= 1.0f)
	{
		return;
	}
	// The lights go down while the gates are shut or the boss is awake, and come back after.
	const ASparkLevel* Level = ASparkLevel::Get(this);
	FBox Bounds;
	const bool bFight = Level && (Level->GetActiveArena(Bounds) || Level->IsBossActive());
	Dim = FMath::FInterpTo(Dim, bFight ? FightDim : 1.0f, DeltaTime, bFight ? 2.5f : 0.9f);
	if (Key)
	{
		Key->SetIntensity(KeyLux * Dim);
	}
	if (Fill)
	{
		Fill->SetIntensity(FillLux * Dim);
	}
}
