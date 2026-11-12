#pragma once

#include "CoreMinimal.h"

/** The robot's light has two colors. Matching things are solid or safe; the other color isn't. */
enum class ESparkPolarity : uint8 { Cyan, Amber };

namespace Spark
{
	inline FLinearColor Color(ESparkPolarity P)
	{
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
		float Vignette = 0.5f;
		float ShaftCandelas = 9000.0f;
		float FightDim = 1.0f;           // how much of the key and fill light is left while the gates are shut
	};
	inline FPalette Palette()
	{
		FPalette P;
		switch (Biome())
		{
		case 1:  // The Glasshouse: noon under glass. Warm sun, sky-blue fill, pale haze.
			P.Moon = FLinearColor(1.0f, 0.93f, 0.78f); P.MoonLux = 24.0f;
			P.Fog = FLinearColor(0.20f, 0.30f, 0.40f); P.FogDensity = 0.022f; P.FogAlbedo = FColor(240, 244, 248);
			P.Shaft = FLinearColor(1.0f, 0.86f, 0.55f); P.ShaftCandelas = 14000.0f;
			P.Fill = FLinearColor(0.72f, 0.86f, 1.0f); P.FillLux = 4.0f;
			P.Sky = FLinearColor(0.50f, 0.74f, 1.0f); P.SkyGlow = 5.0f;
			P.Lamp = FLinearColor(1.0f, 0.90f, 0.72f);
			P.Bloom = 0.75f; P.Vignette = 0.32f; P.FightDim = 0.32f;
			break;
		case 2:  // The Data Core: black glass, violet dusk, magenta through the gaps.
			P.Moon = FLinearColor(0.50f, 0.34f, 1.0f); P.MoonLux = 7.0f;
			P.Fog = FLinearColor(0.030f, 0.012f, 0.070f); P.FogDensity = 0.05f; P.FogAlbedo = FColor(215, 200, 245);
			P.Shaft = FLinearColor(1.0f, 0.22f, 0.78f); P.ShaftCandelas = 9000.0f;
			P.Fill = FLinearColor(0.30f, 0.26f, 0.75f); P.FillLux = 0.7f;
			P.Lamp = FLinearColor(0.35f, 0.95f, 1.0f);
			P.Bloom = 1.35f; P.Vignette = 0.5f; P.FightDim = 0.7f;
			break;
		case 3:  // The Cleanroom: white, even, shadowless. It goes dark when the Warden wakes.
			P.Moon = FLinearColor(0.96f, 0.98f, 1.0f); P.MoonLux = 20.0f;
			P.Fog = FLinearColor(0.30f, 0.32f, 0.35f); P.FogDensity = 0.018f; P.FogAlbedo = FColor(245, 246, 248);
			P.Shaft = FLinearColor(0.90f, 0.97f, 1.0f); P.ShaftCandelas = 10000.0f;
			P.Fill = FLinearColor(0.95f, 0.97f, 1.0f); P.FillLux = 5.0f;
			P.Sky = FLinearColor(0.92f, 0.96f, 1.0f); P.SkyGlow = 3.5f;
			P.Lamp = FLinearColor(0.85f, 0.95f, 1.0f);
			P.Bloom = 0.65f; P.Vignette = 0.28f; P.FightDim = 0.12f;
			break;
		case 4:  // The workshop: a dark room, warm work lights, a cool edge from the door.
			P.Moon = FLinearColor(0.50f, 0.66f, 1.0f); P.MoonLux = 3.0f;
			P.Fog = FLinearColor(0.012f, 0.011f, 0.014f); P.FogDensity = 0.012f; P.FogAlbedo = FColor(235, 225, 215);
			P.Shaft = FLinearColor(1.0f, 0.72f, 0.42f);
			P.Lamp = FLinearColor(1.0f, 0.74f, 0.46f);
			P.Bloom = 0.9f; P.Vignette = 0.55f;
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
	UStaticMesh* KitMesh(const TCHAR* Name);
}
