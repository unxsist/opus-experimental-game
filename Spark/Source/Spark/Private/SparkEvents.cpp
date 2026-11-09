#include "SparkEvents.h"

FSparkEvents::FOnEvent& FSparkEvents::OnEvent()
{
	static FOnEvent Delegate;
	return Delegate;
}
