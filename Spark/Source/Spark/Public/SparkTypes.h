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

	/** Each level has its own night: the color of the high light, the haze and the shafts. */
	struct FPalette
	{
		FLinearColor Moon;
		FLinearColor Fog;
		FLinearColor Shaft;
		FColor FogAlbedo;
	};
	inline FPalette Palette()
	{
		switch (LevelIndex)
		{
		case 1:  // The Spire: violet dusk, rose light through the gaps
			return { FLinearColor(0.66f, 0.42f, 1.0f), FLinearColor(0.045f, 0.02f, 0.07f), FLinearColor(1.0f, 0.5f, 0.72f), FColor(228, 205, 240) };
		case 2:  // The Ascent: a green deep-sea night, gold light through the gaps
			return { FLinearColor(0.35f, 1.0f, 0.72f), FLinearColor(0.012f, 0.05f, 0.04f), FLinearColor(1.0f, 0.78f, 0.38f), FColor(200, 238, 222) };
		case 3:  // The Core: black steel, a cold white light from above, red through the gaps
			return { FLinearColor(0.85f, 0.9f, 1.0f), FLinearColor(0.03f, 0.022f, 0.028f), FLinearColor(1.0f, 0.22f, 0.16f), FColor(225, 215, 220) };
		default: // The Waking: cold blue
			return { FLinearColor(0.45f, 0.62f, 1.0f), FLinearColor(0.02f, 0.035f, 0.065f), FLinearColor(0.55f, 0.75f, 1.0f), FColor(200, 215, 235) };
		}
	}

	UStaticMesh* Shape(const TCHAR* Name);
	UMaterialInterface* Material(const TCHAR* Name);
	UStaticMesh* KitMesh(const TCHAR* Name);
}
