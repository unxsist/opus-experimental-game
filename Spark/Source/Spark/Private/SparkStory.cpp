#include "SparkStory.h"

namespace
{
#include "SparkStoryData.inl"
}

TConstArrayView<FSparkPanel> SparkStory::Intro(int32 LevelIndex)
{
	return LevelIndex >= 0 && LevelIndex < UE_ARRAY_COUNT(IntroTable) ? IntroTable[LevelIndex] : TConstArrayView<FSparkPanel>();
}

TConstArrayView<FSparkPanel> SparkStory::Ending()
{
	return MakeArrayView(EndingPanels);
}

const TCHAR* SparkStory::Line(int32 LevelIndex, int32 Number)
{
	if (LevelIndex >= 0 && LevelIndex < UE_ARRAY_COUNT(LineTable) && Number >= 1 && Number <= LineTable[LevelIndex].Num())
	{
		return LineTable[LevelIndex][Number - 1];
	}
	return nullptr;
}

const TCHAR* SparkStory::Speaker(int32 LevelIndex)
{
	return LevelIndex >= 0 && LevelIndex < UE_ARRAY_COUNT(SpeakerTable) ? SpeakerTable[LevelIndex] : TEXT("THE LAMPS");
}
