#pragma once

#include "CoreMinimal.h"

/**
 * The story as the game tells it: painted panels before each level, and short lines spoken by the
 * old lamps inside the levels. The text and the list of panels are generated from
 * Spark/Art/Story/story.json by Tools/story_gen.py into Private/SparkStoryData.inl.
 */
struct FSparkPanel
{
	const TCHAR* Image;      // texture name without path: /Game/Generated/Story/<Image> (e.g. "T_Story_L1_01")
	const TCHAR* Text;       // the caption: one or two short sentences; "\n" breaks a line
	float Seconds;           // how long the panel holds before it moves on by itself
	float PanX, PanY;        // slow drift of the picture over its time, as a fraction of its size (-0.05..0.05)
	float Zoom;              // end zoom relative to start (1.0 = none, 1.08 = slow push in)
};

namespace SparkStory
{
	/** The panels shown before a level (0-based). Empty if it has none. */
	SPARK_API TConstArrayView<FSparkPanel> Intro(int32 LevelIndex);
	/** The panels shown after the last level. */
	SPARK_API TConstArrayView<FSparkPanel> Ending();
	/** A line spoken in a level, by number (the level map places them: ";say x y 3"). Null if there is none. */
	SPARK_API const TCHAR* Line(int32 LevelIndex, int32 Number);
	/** Who speaks the lines of a level ("THE LAMPS"). */
	SPARK_API const TCHAR* Speaker(int32 LevelIndex);
}
