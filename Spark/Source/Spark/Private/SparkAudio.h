#pragma once

#include "CoreMinimal.h"
#include "Components/SynthComponent.h"
#include "GameFramework/Actor.h"
#include "SparkAudioDsp.h"
#include "SparkEvents.h"
#include "SparkFlow.h"
#include <atomic>
#include "SparkAudio.generated.h"

/**
 * Everything you hear, synthesized live (SparkAudioDsp.h): the places, the music, the robot and the screens.
 * Not spatialized: the listener rides with the robot. Levels are set from the game thread through
 * atomics; cues go through a lock-free queue. Nothing here allocates on the audio thread.
 */
UCLASS()
class SPARK_API USparkSynth : public USynthComponent
{
	GENERATED_BODY()

public:
	USparkSynth(const FObjectInitializer& ObjectInitializer);

	/** Game thread: the levels the sound follows. */
	void SetParams(const SparkDsp::FParams& InParams);

	/** Game thread: a one-shot. */
	void Cue(SparkDsp::ECue Type, float A = 0.0f, float B = 0.0f, float C = 0.0f);

	/** When set, every cue is also written here ("C <cue> <a> <b> <c>"), for the offline replay. */
	TFunction<void(const FString&)> Trace;

protected:
	virtual bool Init(int32& SampleRate) override;
	virtual int32 OnGenerateAudio(float* OutAudio, int32 NumSamples) override;

private:
	std::atomic<float> Speed{ 0.0f };
	std::atomic<float> Slide{ 0.0f };
	std::atomic<float> Barrier{ 0.0f };
	std::atomic<float> Dead{ 0.0f };
	std::atomic<float> Amber{ 0.0f };
	std::atomic<float> Richness{ 0.0f };
	std::atomic<float> Lamps{ 0.0f };
	std::atomic<float> Finished{ 0.0f };
	std::atomic<float> Grinder{ 0.0f };
	std::atomic<float> Glide{ 0.0f };
	std::atomic<float> Surge{ 0.0f };
	std::atomic<float> Combat{ 0.0f };
	std::atomic<float> Overdrive{ 0.0f };
	std::atomic<float> LowHealth{ 0.0f };
	std::atomic<float> Charge{ 0.0f };
	std::atomic<float> Skid{ 0.0f };
	std::atomic<float> Hub{ 0.0f };
	std::atomic<float> Biome{ 0.0f };
	std::atomic<float> MusicVolume{ 1.0f };
	std::atomic<float> SfxVolume{ 1.0f };
	std::atomic<float> Volume{ 1.0f };

	SparkDsp::FEventQueue Queue;

	/** Audio-thread state. Created in Init (before the first render), only touched by the render callback. */
	TUniquePtr<SparkDsp::FProcessor> Processor;
};

/**
 * Listens to the game and plays it: turns FSparkEvents and the screens' cues (FSparkFlow::OnCue) into
 * cues, and the robot's state, the place and the player's volume settings into levels.
 * Spawned by the game mode in the hub and in every level; "spark.Volume 0.5" sets the overall level,
 * -nosparkaudio turns it off. It ticks while the game is paused: the screens still sound, and the
 * volume sliders in the settings are heard as they move.
 */
UCLASS()
class SPARK_API ASparkAudio : public AActor
{
	GENERATED_BODY()

public:
	ASparkAudio();

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void OnSparkEvent(ESparkEvent Type, float Value, const FVector& Where);
	void OnFlowCue(FSparkFlow::ECue Which);

	/** Where we are (hub, or which biome) and the player's volume settings. */
	void FillPlaceAndVolumes(SparkDsp::FParams& Params) const;

	/** The death cue, once: Die and a PlayerHurt that takes the last health both end up here. */
	void PlayDeath();

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USparkSynth> Synth;

	FDelegateHandle EventHandle;
	FDelegateHandle FlowCueHandle;
	FVector ListenerLocation = FVector::ZeroVector;
	bool bHadDash = true;
	float QuietRefill = 0.0f;      // seconds during which a returning dash makes no ping (respawn, crystal)
	float SlideHold = 0.0f;        // seconds the wall slide stays on after its last event
	float BarrierHold = 0.0f;
	float GlideHold = 0.0f;        // seconds the fins keep fluttering after the last glide event
	bool bSurge = false;           // the chaser is the surge below (SurgeStart), not the grinder behind (ChaseStart)
	float SkidHold = 0.0f;         // seconds the ground slide keeps scraping after its last event
	float ChargeHold = 0.0f;       // seconds the lance's whine stays on after the last charge event
	float ChargeLevel = 0.0f;      // the last charge heard, 0..1
	float DeathQuiet = 0.0f;       // seconds during which a second death is not played
	float EnemyHitQuiet = 0.0f;    // seconds until the next enemy hit may tick

	// Enemy shots come in storms: at most one cue per EnemyShotGap, the rest merged into the next.
	float EnemyShotQuiet = 0.0f;
	int32 WaitingShots = 0;
	int32 WaitingAmber = 0;
	float WaitingPan = 0.0f;
	float WaitingNear = 0.0f;
	float SinceMote = 100.0f;
	int32 MoteStreak = 0;
	int32 LampsWoken = 0;

	// Lumen comes with every mote and kill: at most one trickle per LumenGap, carrying all that was gained.
	float LumenQuiet = 0.0f;
	float WaitingLumen = 0.0f;

	// The screens. Their clocks are real time (FPlatformTime), so they also run while the game is paused.
	double LastHover = -100.0;     // when the last hover tick and typing tick were let through
	double LastType = -100.0;
	double LastPanel = -100.0;     // when the last story panel arrived
	int32 PanelCount = 0;          // panels so far in this row: each one hits differently

	/** With -capture: the run's sound as a script (Saved/Autopilot/audio.txt). Tools/Audio/replay.sh turns it into the video's soundtrack. */
	bool bTrace = false;
	float TraceTime = 0.0f;
	FString TraceBuffer;
	int32 TraceLines = 0;
	void FlushTrace();
};
