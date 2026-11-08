#pragma once

#include "CoreMinimal.h"
#include "Components/SynthComponent.h"
#include <atomic>
#include "StormWindSynth.generated.h"

namespace StormWind
{
	class FProcessor;
}

/**
 * The storm's roar, synthesized live: sub rumble, a freight-train roar, a gusting howl and short
 * whooshes for captures and throws. Not spatialized: the listener rides with the storm.
 * Parameters are set from the game thread and picked up by the audio thread through atomics.
 */
UCLASS(ClassGroup = (Storm), meta = (BlueprintSpawnableComponent))
class CODEROOD_API UStormWindSynth : public USynthComponent
{
	GENERATED_BODY()

public:
	UStormWindSynth(const FObjectInitializer& ObjectInitializer);

	/** 0..1: how violent the storm is (loudness, and roar over breeze). */
	void SetIntensity(float Value) { Intensity.store(FMath::Clamp(Value, 0.0f, 1.0f), std::memory_order_relaxed); }

	/** 0..1: how fast the storm travels (gusts, howl, brightness). */
	void SetSpeed(float Value) { Speed.store(FMath::Clamp(Value, 0.0f, 1.0f), std::memory_order_relaxed); }

	/** 0..1: how big the storm is (the bigger, the deeper the roar and the heavier the sub). */
	void SetSize(float Value) { Size.store(FMath::Clamp(Value, 0.0f, 1.0f), std::memory_order_relaxed); }

	/** Rising whoosh: something heavy was pulled into the funnel. Strength 0..1. */
	void TriggerCapture(float Strength);

	/** Falling whoosh: a volley of debris leaves the storm. Strength 0..1. */
	void TriggerThrow(float Strength);

protected:
	virtual void BeginPlay() override;
	virtual bool Init(int32& SampleRate) override;
	virtual int32 OnGenerateAudio(float* OutAudio, int32 NumSamples) override;

private:
	static void RaiseTo(std::atomic<float>& Slot, float Value);

	std::atomic<float> Intensity{ 0.2f };
	std::atomic<float> Speed{ 0.0f };
	std::atomic<float> Size{ 0.0f };

	// Cue requests: the strongest pending request of each kind wins; 0 means none.
	std::atomic<float> PendingCapture{ 0.0f };
	std::atomic<float> PendingThrow{ 0.0f };

	/** Game-thread time of the last capture cue, so a burst of captures makes one whoosh, not twenty. */
	double LastCaptureTime = -100.0;

	/** Audio-thread state. Created in Init (before the first render), only touched by the render callback. */
	TSharedPtr<StormWind::FProcessor> Processor;
};
