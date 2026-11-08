#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "StormSettings.generated.h"

/**
 * All storm tuning. Values live in Config/DefaultGame.ini so they can be tuned as text.
 * Units: centimeters, seconds, kilograms (Unreal defaults).
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Storm"))
class CODEROOD_API UStormSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	static const UStormSettings& Get() { return *GetDefault<UStormSettings>(); }

	/** Heaviest object a fresh dust devil can lift. */
	UPROPERTY(Config, EditAnywhere, Category = "Growth")
	float BaseLiftKg = 2.0f;

	/** Lift limit = BaseLiftKg + LiftScale * AbsorbedKg ^ LiftExponent. An exponent below 1 makes early
	 *  growth quick and keeps the late game from running away. */
	UPROPERTY(Config, EditAnywhere, Category = "Growth")
	float LiftScale = 0.5f;

	UPROPERTY(Config, EditAnywhere, Category = "Growth")
	float LiftExponent = 0.85f;

	/** Core (eye wall) radius of a fresh dust devil. */
	UPROPERTY(Config, EditAnywhere, Category = "Growth")
	float BaseCoreRadius = 150.0f;

	/** Core radius = BaseCoreRadius * (1 + absorbed / scale) ^ CoreRadiusExponent. */
	UPROPERTY(Config, EditAnywhere, Category = "Growth")
	float CoreRadiusMassScaleKg = 20.0f;

	/** Below 1/3 the swept area grows slower than the mass, so big storms must roam for food. */
	UPROPERTY(Config, EditAnywhere, Category = "Growth")
	float CoreRadiusExponent = 0.28f;

	/** Absorbed mass at which each warning tier starts: Geel, Oranje, Rood, Windkracht 12. */
	UPROPERTY(Config, EditAnywhere, Category = "Growth")
	TArray<float> TierThresholdsKg = { 200.0f, 5000.0f, 60000.0f, 1000000.0f };

	/** Pull reaches this many core radii out. */
	UPROPERTY(Config, EditAnywhere, Category = "Vortex")
	float InfluenceRadiusMultiplier = 4.0f;

	/** Peak tangential wind speed at the core radius (Rankine vortex). */
	UPROPERTY(Config, EditAnywhere, Category = "Vortex")
	float MaxTangentialSpeed = 2200.0f;

	/** Inward acceleration toward the core. */
	UPROPERTY(Config, EditAnywhere, Category = "Vortex")
	float InflowAccel = 900.0f;

	/** Upward acceleration inside the core for liftable objects. */
	UPROPERTY(Config, EditAnywhere, Category = "Vortex")
	float LiftAccel = 2600.0f;

	/** How quickly bodies are dragged toward the wind velocity (1/s). */
	UPROPERTY(Config, EditAnywhere, Category = "Vortex")
	float VelocityMatchRate = 3.0f;

	/** Bodies inside this fraction of the core radius and above CaptureHeight join the orbit. */
	UPROPERTY(Config, EditAnywhere, Category = "Vortex")
	float CaptureRadiusFraction = 0.8f;

	UPROPERTY(Config, EditAnywhere, Category = "Vortex")
	float CaptureHeight = 150.0f;

	/** Visual cap; beyond it the lightest debris is folded into mass only. */
	UPROPERTY(Config, EditAnywhere, Category = "Orbit")
	int32 MaxOrbitParticles = 6000;

	UPROPERTY(Config, EditAnywhere, Category = "Movement")
	float MoveAccel = 2600.0f;

	UPROPERTY(Config, EditAnywhere, Category = "Movement")
	float MaxMoveSpeedBase = 1400.0f;

	/** Bigger storms move faster: extra max speed per cm of core radius. */
	UPROPERTY(Config, EditAnywhere, Category = "Movement")
	float MaxMoveSpeedPerRadius = 1.5f;

	UPROPERTY(Config, EditAnywhere, Category = "Movement")
	float MoveDrag = 1.6f;

	/** Share of orbiting debris released per throw. */
	UPROPERTY(Config, EditAnywhere, Category = "Throw")
	float ThrowFraction = 0.06f;

	UPROPERTY(Config, EditAnywhere, Category = "Throw")
	float ThrowSpeed = 6000.0f;
};
