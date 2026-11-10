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
	constexpr int32 LevelCount = 2;

	UStaticMesh* Shape(const TCHAR* Name);
	UMaterialInterface* Material(const TCHAR* Name);
	UStaticMesh* KitMesh(const TCHAR* Name);
}
