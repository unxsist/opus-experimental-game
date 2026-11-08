#include "StormWindSynth.h"

#include "HAL/PlatformTime.h"
#include "StormWindDsp.h"

UStormWindSynth::UStormWindSynth(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	NumChannels = 2;
	bAllowSpatialization = false;
}

void UStormWindSynth::BeginPlay()
{
	Super::BeginPlay();
	Start();
}

bool UStormWindSynth::Init(int32& SampleRate)
{
	NumChannels = 2;
	if (!Processor)
	{
		Processor = MakeShared<StormWind::FProcessor>();
		Processor->Init(static_cast<float>(SampleRate));
	}
	return true;
}

int32 UStormWindSynth::OnGenerateAudio(float* OutAudio, int32 NumSamples)
{
	if (!Processor || NumChannels != 2)
	{
		FMemory::Memzero(OutAudio, NumSamples * sizeof(float));
		return NumSamples;
	}

	Processor->SetTargets(Intensity.load(std::memory_order_relaxed), Speed.load(std::memory_order_relaxed), Size.load(std::memory_order_relaxed));

	const float Capture = PendingCapture.exchange(0.0f, std::memory_order_relaxed);
	if (Capture > 0.0f)
	{
		Processor->TriggerCapture(Capture);
	}
	const float Throw = PendingThrow.exchange(0.0f, std::memory_order_relaxed);
	if (Throw > 0.0f)
	{
		Processor->TriggerThrow(Throw);
	}

	Processor->Process(OutAudio, NumSamples / 2);
	return NumSamples;
}

void UStormWindSynth::TriggerCapture(float Strength)
{
	const double Now = FPlatformTime::Seconds();
	if (Now - LastCaptureTime < 0.15)
	{
		return;
	}
	LastCaptureTime = Now;
	RaiseTo(PendingCapture, FMath::Clamp(Strength, 0.0f, 1.0f));
}

void UStormWindSynth::TriggerThrow(float Strength)
{
	RaiseTo(PendingThrow, FMath::Clamp(Strength, 0.0f, 1.0f));
}

void UStormWindSynth::RaiseTo(std::atomic<float>& Slot, float Value)
{
	float Current = Slot.load(std::memory_order_relaxed);
	while (Value > Current && !Slot.compare_exchange_weak(Current, Value, std::memory_order_relaxed))
	{
	}
}
