#pragma once

#include "CoreMinimal.h"

/** The robot's light has two colors. Matching things are solid or safe; the other color isn't. */
enum class ESparkPolarity : uint8 { Cyan, Amber };

namespace Spark
{
	/** Settings: HIGH CONTRAST. The two colors move apart to deep blue and yellow, the pair that survives color blindness. */
	extern bool bHighContrast;
	inline FLinearColor Color(ESparkPolarity P)
	{
		if (bHighContrast)
		{
			return P == ESparkPolarity::Cyan ? FLinearColor(0.05f, 0.35f, 1.0f) : FLinearColor(1.0f, 0.80f, 0.02f);
		}
		return P == ESparkPolarity::Cyan ? FLinearColor(0.10f, 0.75f, 1.0f) : FLinearColor(1.0f, 0.48f, 0.08f);
	}
	inline ESparkPolarity Other(ESparkPolarity P) { return P == ESparkPolarity::Cyan ? ESparkPolarity::Amber : ESparkPolarity::Cyan; }

	/** Level grid cell size in cm. */
	constexpr float Cell = 100.0f;
	/** Solid geometry spans this range in depth; the player moves on Y = 0. */
	constexpr float BackY = -300.0f;
	constexpr float FrontY = 100.0f;

	/** Which level to build (0-based); survives level restarts. */
	extern int32 LevelIndex;
	constexpr int32 LevelCount = 4;

	/** The look of the place this level is in: 0 sump, 1 glasshouse, 2 data core, 3 cleanroom (-biome=N overrides); 4 is the hub's workshop. */
	int32 Biome();
	/** The kit prefix of that place ("", "gh_", "dc_", "cr_"): a themed mesh replaces the dark-hall one of the same name. */
	const TCHAR* BiomePrefix();

	/** Every place has its own light: the high key light, the haze, the shafts through the wall, the glow beyond. */
	struct FPalette
	{
		FLinearColor Moon;               // the key light, high behind the scenery
		FLinearColor Fog;
		FLinearColor Shaft;              // the light falling through the openings in the wall
		FColor FogAlbedo;
		float MoonLux = 11.0f;
		float FogDensity = 0.05f;
		FLinearColor Fill = FLinearColor::Black;   // a soft shadowless light from the camera side (bright places only)
		float FillLux = 0.0f;
		FLinearColor Sky = FLinearColor::Black;    // the glow of whatever lies beyond everything (black: the dark)
		float SkyGlow = 0.0f;
		FLinearColor Lamp = FLinearColor(1.0f, 0.68f, 0.38f);   // the lamps along the walkways
		float Bloom = 1.1f;
		float BloomThreshold = -1.0f;    // the dark blooms everything; a bright place only lets real light bloom
		float RobotHaze = 2.0f;          // how much the robot's own light hangs in the air
		float RobotLight = 1.0f;         // the robot's own light, turned down where the walls are white or glossy
		float Vignette = 0.5f;
		float ShaftCandelas = 9000.0f;
		float FightDim = 1.0f;           // how much of the key and fill light is left while the gates are shut
		float Alarm = 1.0f;              // the red lockdown light, turned down where the walls are glass
		float RobotShade = 0.0f;         // a soft patch of dark behind the robot, so a pale robot holds against a pale wall
	};
	inline FPalette Palette()
	{
		FPalette P;
		switch (Biome())
		{
		case 1:  // The Glasshouse: noon made by grow lamps (the world outside has been dark for a thousand years).
		         // Soft green shade where the robot plays, a warm lit haze beyond the wall, gold through the gaps. Never a blue sky.
			P.Moon = FLinearColor(1.0f, 0.93f, 0.78f); P.MoonLux = 9.0f;
			P.Fog = FLinearColor(0.060f, 0.100f, 0.105f); P.FogDensity = 0.03f; P.FogAlbedo = FColor(232, 242, 236);
			P.Shaft = FLinearColor(1.0f, 0.86f, 0.55f); P.ShaftCandelas = 16000.0f;
			P.Fill = FLinearColor(0.62f, 0.82f, 0.90f); P.FillLux = 1.1f;
			P.Sky = FLinearColor(1.0f, 0.86f, 0.58f); P.SkyGlow = 0.8f;
			P.Lamp = FLinearColor(1.0f, 0.90f, 0.72f);
			P.Bloom = 0.8f; P.BloomThreshold = 0.9f; P.RobotHaze = 0.6f; P.RobotLight = 0.42f; P.Vignette = 0.4f; P.FightDim = 0.45f; P.Alarm = 0.6f; P.RobotShade = 0.42f;
			break;
		case 2:  // The Data Core: black glass, violet dusk, magenta through the gaps.
			P.Moon = FLinearColor(0.50f, 0.34f, 1.0f); P.MoonLux = 7.0f;
			P.Fog = FLinearColor(0.030f, 0.012f, 0.070f); P.FogDensity = 0.045f; P.FogAlbedo = FColor(215, 200, 245);
			P.Shaft = FLinearColor(1.0f, 0.22f, 0.78f); P.ShaftCandelas = 9000.0f;
			P.Fill = FLinearColor(0.30f, 0.26f, 0.75f); P.FillLux = 0.5f;
			P.Lamp = FLinearColor(0.35f, 0.95f, 1.0f);
			P.Bloom = 1.2f; P.RobotHaze = 0.8f; P.RobotLight = 0.7f; P.Vignette = 0.5f; P.FightDim = 0.7f; P.Alarm = 0.3f;
			break;
		case 3:  // The Cleanroom: white, even, cold. It goes dark when the Warden wakes.
			P.Moon = FLinearColor(0.96f, 0.98f, 1.0f); P.MoonLux = 8.0f;
			P.Fog = FLinearColor(0.085f, 0.095f, 0.11f); P.FogDensity = 0.02f; P.FogAlbedo = FColor(245, 246, 248);
			P.Shaft = FLinearColor(0.90f, 0.97f, 1.0f); P.ShaftCandelas = 10000.0f;
			P.Fill = FLinearColor(0.90f, 0.95f, 1.0f); P.FillLux = 1.6f;
			P.Sky = FLinearColor(0.80f, 0.88f, 1.0f); P.SkyGlow = 0.85f;
			P.Lamp = FLinearColor(0.85f, 0.95f, 1.0f);
			P.Bloom = 0.7f; P.BloomThreshold = 0.9f; P.RobotHaze = 0.4f; P.RobotLight = 0.38f; P.Vignette = 0.3f; P.FightDim = 0.12f; P.RobotShade = 0.5f;
			break;
		case 4:  // The workshop: a dark room, warm work lights, a cool edge from the door.
			P.Moon = FLinearColor(0.50f, 0.66f, 1.0f); P.MoonLux = 0.9f;
			P.Fog = FLinearColor(0.012f, 0.011f, 0.014f); P.FogDensity = 0.012f; P.FogAlbedo = FColor(235, 225, 215);
			P.Shaft = FLinearColor(1.0f, 0.72f, 0.42f);
			P.Lamp = FLinearColor(1.0f, 0.74f, 0.46f);
			P.Bloom = 0.9f; P.RobotHaze = 0.25f; P.Vignette = 0.55f;
			break;
		default: // The Sump: cold blue, the dark the game began in.
			P.Moon = FLinearColor(0.45f, 0.62f, 1.0f);
			P.Fog = FLinearColor(0.02f, 0.035f, 0.065f); P.FogAlbedo = FColor(200, 215, 235);
			P.Shaft = FLinearColor(0.55f, 0.75f, 1.0f);
			break;
		}
		return P;
	}

	UStaticMesh* Shape(const TCHAR* Name);
	UMaterialInterface* Material(const TCHAR* Name);
	/** A kit mesh by name; the place's own version of it ("gh_" + name) when there is one and bThemed is set. */
	UStaticMesh* KitMesh(const TCHAR* Name, bool bThemed = true);
}
