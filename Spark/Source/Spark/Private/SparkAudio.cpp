#include "SparkAudio.h"

#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "SparkCharacter.h"
#include "SparkLevel.h"
#include "SparkProfile.h"
#include "SparkStory.h"

namespace SparkAudio
{
	// Tunables on the game side. The sound itself is tuned in SparkAudioDsp.h.
	constexpr float RunSpeed = 640.0f;            // cm/s: the hum's "full speed"
	constexpr float MoteStreakWindow = 2.2f;      // seconds: motes this close together climb the scale
	constexpr float LampSpacingCells = 10.0f;     // the level hangs a lamp about every this many cells
	constexpr float LampPanRange = 900.0f;        // cm to the side for a lamp to be fully left or right
	constexpr float LampHearRange = 1400.0f;      // cm: beyond this a waking lamp is at its quietest
	constexpr float RichnessFromLamps = 0.55f;    // the rest comes from motes
	constexpr float WorldPanRange = 1100.0f;      // cm to the side for a turret, door or platform to be fully left or right
	constexpr float WorldHearRange = 2600.0f;     // cm: beyond this they are at their quietest
	constexpr float EnemyShotGap = 0.06f;         // seconds between two enemy-shot cues: a bullet storm becomes a texture
	constexpr float EnemyHitGap = 0.035f;         // seconds between two hit ticks
	constexpr float LumenGap = 0.09f;             // seconds between two lumen trickles
	constexpr double HoverGap = 0.06;             // seconds between two hover ticks: a sweep across a menu patters
	constexpr double TypeGap = 0.03;              // seconds between two typing ticks
	constexpr double PanelRowSeconds = 20.0;      // a story panel this long after the last one starts a new row
	constexpr int32 LampLineFallback = 40;        // characters, when a lamp's line cannot be found
	constexpr int32 LampLineMax = 200;            // characters: twelve seconds of blips at most
	constexpr double StartHeardSeconds = 1.3;     // the start swell has landed its blow by then

	// The start swell has to cross a world: the flow sends its cue and reloads at once, which ends
	// this actor and its synth. The level's own audio actor picks the swell up again (BeginPlay)
	// unless enough of it was already heard.
	static double StartCueTime = -100.0;
	static bool bStartOwed = false;

	/** The place a level is in, as SparkDsp::FParams::Biome: 0 sump, 1 glasshouse, 2 data core, 3 cleanroom. */
	static float BiomeOf(int32 LevelIndex)
	{
		static const TCHAR* const Names[] = { TEXT("sump"), TEXT("glasshouse"), TEXT("datacore"), TEXT("cleanroom") };
		const TConstArrayView<FSparkLevelInfo> Levels = SparkData::Levels();
		if (Levels.IsValidIndex(LevelIndex) && Levels[LevelIndex].Biome)
		{
			for (int32 i = 0; i < static_cast<int32>(UE_ARRAY_COUNT(Names)); ++i)
			{
				if (FCString::Stricmp(Levels[LevelIndex].Biome, Names[i]) == 0)
				{
					return static_cast<float>(i);
				}
			}
		}
		return 0.0f;
	}

	static TAutoConsoleVariable<float> CVarVolume(TEXT("spark.Volume"), 1.0f, TEXT("Overall level of SPARK's synthesized sound, 0..2."));
}

// ---------------------------------------------------------------------------------------------
// The synth component

USparkSynth::USparkSynth(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	NumChannels = 2;
	bAllowSpatialization = false;
}

void USparkSynth::SetParams(const SparkDsp::FParams& InParams)
{
	Speed.store(InParams.Speed, std::memory_order_relaxed);
	Slide.store(InParams.Slide, std::memory_order_relaxed);
	Barrier.store(InParams.Barrier, std::memory_order_relaxed);
	Dead.store(InParams.Dead, std::memory_order_relaxed);
	Amber.store(InParams.Amber, std::memory_order_relaxed);
	Richness.store(InParams.Richness, std::memory_order_relaxed);
	Lamps.store(InParams.Lamps, std::memory_order_relaxed);
	Finished.store(InParams.Finished, std::memory_order_relaxed);
	Grinder.store(InParams.Grinder, std::memory_order_relaxed);
	Glide.store(InParams.Glide, std::memory_order_relaxed);
	Surge.store(InParams.Surge, std::memory_order_relaxed);
	Combat.store(InParams.Combat, std::memory_order_relaxed);
	Overdrive.store(InParams.Overdrive, std::memory_order_relaxed);
	LowHealth.store(InParams.LowHealth, std::memory_order_relaxed);
	Charge.store(InParams.Charge, std::memory_order_relaxed);
	Skid.store(InParams.Skid, std::memory_order_relaxed);
	Hub.store(InParams.Hub, std::memory_order_relaxed);
	Biome.store(InParams.Biome, std::memory_order_relaxed);
	MusicVolume.store(InParams.MusicVolume, std::memory_order_relaxed);
	SfxVolume.store(InParams.SfxVolume, std::memory_order_relaxed);
	Volume.store(InParams.Volume, std::memory_order_relaxed);
}

void USparkSynth::Cue(SparkDsp::ECue Type, float A, float B, float C)
{
	SparkDsp::FEvent Event;
	Event.Cue = Type;
	Event.A = A;
	Event.B = B;
	Event.C = C;
	Queue.Push(Event);
	if (Trace)
	{
		Trace(FString::Printf(TEXT("C %d %.4f %.4f %.4f"), static_cast<int32>(Type), A, B, C));
	}
}

bool USparkSynth::Init(int32& SampleRate)
{
	NumChannels = 2;
	if (!Processor)
	{
		Processor = MakeUnique<SparkDsp::FProcessor>();
		Processor->Init(static_cast<float>(SampleRate), FPlatformTime::Cycles());
	}
	return true;
}

int32 USparkSynth::OnGenerateAudio(float* OutAudio, int32 NumSamples)
{
	if (!Processor || NumChannels != 2)
	{
		FMemory::Memzero(OutAudio, NumSamples * sizeof(float));
		return NumSamples;
	}

	SparkDsp::FParams Params;
	Params.Speed = Speed.load(std::memory_order_relaxed);
	Params.Slide = Slide.load(std::memory_order_relaxed);
	Params.Barrier = Barrier.load(std::memory_order_relaxed);
	Params.Dead = Dead.load(std::memory_order_relaxed);
	Params.Amber = Amber.load(std::memory_order_relaxed);
	Params.Richness = Richness.load(std::memory_order_relaxed);
	Params.Lamps = Lamps.load(std::memory_order_relaxed);
	Params.Finished = Finished.load(std::memory_order_relaxed);
	Params.Grinder = Grinder.load(std::memory_order_relaxed);
	Params.Glide = Glide.load(std::memory_order_relaxed);
	Params.Surge = Surge.load(std::memory_order_relaxed);
	Params.Combat = Combat.load(std::memory_order_relaxed);
	Params.Overdrive = Overdrive.load(std::memory_order_relaxed);
	Params.LowHealth = LowHealth.load(std::memory_order_relaxed);
	Params.Charge = Charge.load(std::memory_order_relaxed);
	Params.Skid = Skid.load(std::memory_order_relaxed);
	Params.Hub = Hub.load(std::memory_order_relaxed);
	Params.Biome = Biome.load(std::memory_order_relaxed);
	Params.MusicVolume = MusicVolume.load(std::memory_order_relaxed);
	Params.SfxVolume = SfxVolume.load(std::memory_order_relaxed);
	Params.Volume = Volume.load(std::memory_order_relaxed);
	Processor->SetParams(Params);

	SparkDsp::FEvent Event;
	while (Queue.Pop(Event))
	{
		Processor->Trigger(Event);
	}

	Processor->Process(OutAudio, NumSamples / 2);
	return NumSamples;
}

// ---------------------------------------------------------------------------------------------
// The actor that listens to the game

ASparkAudio::ASparkAudio()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;   // the screens over a paused level still sound, and its volume sliders still work
	Synth = CreateDefaultSubobject<USparkSynth>(TEXT("Synth"));
	SetRootComponent(Synth);
}

void ASparkAudio::BeginPlay()
{
	Super::BeginPlay();
	if (FParse::Param(FCommandLine::Get(), TEXT("nosparkaudio")))
	{
		SetActorTickEnabled(false);
		return;
	}
	EventHandle = FSparkEvents::OnEvent().AddUObject(this, &ASparkAudio::OnSparkEvent);
	FlowCueHandle = FSparkFlow::OnCue().AddUObject(this, &ASparkAudio::OnFlowCue);
	if (FParse::Param(FCommandLine::Get(), TEXT("capture")))
	{
		bTrace = true;
		IFileManager::Get().Delete(*(FPaths::ProjectSavedDir() / TEXT("Autopilot") / TEXT("audio.txt")));
		Synth->Trace = [this](const FString& Line)
		{
			TraceBuffer += FString::Printf(TEXT("%.4f %s\n"), TraceTime, *Line);
			++TraceLines;
		};
	}
	// The place is known before the first sample (the flow is bound before this actor is spawned):
	// the synth starts in it, not in the sump.
	SparkDsp::FParams Params;
	Params.Volume = FMath::Clamp(SparkAudio::CVarVolume.GetValueOnGameThread(), 0.0f, 2.0f);
	FillPlaceAndVolumes(Params);
	Synth->SetParams(Params);
	// The start swell that the reload cut short in the hub: it carries on here, as the level comes up.
	if (SparkAudio::bStartOwed)
	{
		SparkAudio::bStartOwed = false;
		if (!FSparkFlow::IsHub() && FPlatformTime::Seconds() - SparkAudio::StartCueTime < 30.0)
		{
			Synth->Cue(SparkDsp::ECue::UiStart);
		}
	}
	Synth->Start();
}

void ASparkAudio::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	FSparkEvents::OnEvent().Remove(EventHandle);
	FSparkFlow::OnCue().Remove(FlowCueHandle);
	if (SparkAudio::bStartOwed && FPlatformTime::Seconds() - SparkAudio::StartCueTime > SparkAudio::StartHeardSeconds)
	{
		SparkAudio::bStartOwed = false;   // it was heard here
	}
	Synth->Trace = nullptr;
	FlushTrace();
	Synth->Stop();
	Super::EndPlay(EndPlayReason);
}

void ASparkAudio::OnSparkEvent(ESparkEvent Type, float Value, const FVector& Where)
{
	using SparkDsp::ECue;
	// Where something in the world is heard: left or right of the robot, and how near (1) or far (0).
	const float OffsetX = static_cast<float>(Where.X - ListenerLocation.X);
	const float OffsetZ = static_cast<float>(Where.Z - ListenerLocation.Z);
	const float WorldPan = FMath::Clamp(OffsetX / SparkAudio::WorldPanRange, -1.0f, 1.0f);
	const float WorldNear = 1.0f - FMath::Clamp(FMath::Sqrt(OffsetX * OffsetX + OffsetZ * OffsetZ) / SparkAudio::WorldHearRange, 0.0f, 1.0f);
	switch (Type)
	{
	case ESparkEvent::Jump:
		Synth->Cue(ECue::Jump);
		break;
	case ESparkEvent::WallJump:
		Synth->Cue(ECue::WallJump);
		break;
	case ESparkEvent::Land:
		Synth->Cue(ECue::Land, Value);
		break;
	case ESparkEvent::DashStart:
		Synth->Cue(ECue::DashStart, static_cast<float>(Where.X), static_cast<float>(Where.Z));
		break;
	case ESparkEvent::DashEnd:
		Synth->Cue(ECue::DashEnd);
		break;
	case ESparkEvent::Switch:
		Synth->Cue(ECue::Switch, Value);
		break;
	case ESparkEvent::Die:
		PlayDeath();
		break;
	case ESparkEvent::Respawn:
		Synth->Cue(ECue::Respawn);
		QuietRefill = 0.3f;
		break;
	case ESparkEvent::MoteCollected:
		// Motes picked up in quick succession climb the scale.
		MoteStreak = SinceMote < SparkAudio::MoteStreakWindow ? MoteStreak + 1 : 0;
		SinceMote = 0.0f;
		Synth->Cue(ECue::Mote, static_cast<float>(MoteStreak));
		break;
	case ESparkEvent::CrystalUsed:
		Synth->Cue(ECue::Crystal);
		QuietRefill = 0.3f;
		break;
	case ESparkEvent::CheckpointLit:
		Synth->Cue(ECue::Checkpoint);
		break;
	case ESparkEvent::BarrierPassed:
		BarrierHold = 0.12f;
		break;
	case ESparkEvent::LampWoke:
	{
		++LampsWoken;
		const float Offset = static_cast<float>(Where.X - ListenerLocation.X);
		Synth->Cue(ECue::LampWoke, FMath::Clamp(Offset / SparkAudio::LampPanRange, -1.0f, 1.0f), 1.0f - FMath::Clamp(FMath::Abs(Offset) / SparkAudio::LampHearRange, 0.0f, 1.0f));
		break;
	}
	case ESparkEvent::WallSlide:
		SlideHold = 0.1f;
		break;
	case ESparkEvent::Finish:
		Synth->Cue(ECue::Finish);
		break;
	case ESparkEvent::ChaseStart:
		// The wheel drops into gear: one heavy slam.
		Synth->Cue(ECue::Land, 1.0f);
		bSurge = false;
		break;
	case ESparkEvent::EnemyKilled:
		Synth->Cue(ECue::EnemyKilled, Value);
		break;
	case ESparkEvent::Stomp:
		Synth->Cue(ECue::Stomp);
		break;
	case ESparkEvent::PadBounce:
		Synth->Cue(ECue::PadBounce);
		break;
	case ESparkEvent::Glide:
		GlideHold = 0.1f;
		break;
	case ESparkEvent::TurretShot:
		Synth->Cue(Value > 0.5f ? ECue::TurretAmber : ECue::TurretCyan, WorldPan, WorldNear);
		break;
	case ESparkEvent::BoltAbsorbed:
		Synth->Cue(ECue::BoltAbsorbed);
		break;
	case ESparkEvent::SocketLit:
		Synth->Cue(ECue::SocketLit, Value);
		break;
	case ESparkEvent::SocketLost:
		Synth->Cue(ECue::SocketLost);
		break;
	case ESparkEvent::DoorOpened:
		Synth->Cue(ECue::DoorOpened, WorldPan, WorldNear);
		break;
	case ESparkEvent::Crumble:
		Synth->Cue(ECue::Crumble, WorldPan, WorldNear);
		break;
	case ESparkEvent::CellCollected:
		Synth->Cue(ECue::Cell, Value);
		break;
	case ESparkEvent::SurgeStart:
		// From here on the chaser's level (FParams::Grinder) is heard as the surge below.
		Synth->Cue(ECue::SurgeStart);
		bSurge = true;
		break;

	// --- Combat ---
	case ESparkEvent::Shot:
		Synth->Cue(Value > 1.5f ? ECue::ShotLance : (Value > 0.5f ? ECue::ShotScatter : ECue::ShotPulse), static_cast<float>(Where.X));
		ChargeHold = 0.0f;
		break;
	case ESparkEvent::LanceCharge:
		ChargeHold = 0.1f;
		ChargeLevel = FMath::Clamp(Value, 0.0f, 1.0f);
		break;
	case ESparkEvent::BladeSwing:
		Synth->Cue(ECue::BladeSwing, Value, static_cast<float>(Where.X));
		break;
	case ESparkEvent::BladeHit:
		Synth->Cue(ECue::BladeHit, WorldPan, WorldNear);
		break;
	case ESparkEvent::Deflect:
		Synth->Cue(ECue::Deflect, WorldPan);
		break;
	case ESparkEvent::EnemyHit:
		// Ten and more a second under sustained fire: a tick is enough, and not every one.
		if (EnemyHitQuiet <= 0.0f)
		{
			Synth->Cue(ECue::EnemyHit, WorldPan, WorldNear);
			EnemyHitQuiet = SparkAudio::EnemyHitGap;
		}
		break;
	case ESparkEvent::EnemyShot:
		// Dozens a second in a bullet storm. They are gathered here and Tick lets one cue through
		// per EnemyShotGap, placed at their average and as loud as the nearest (the synth thins
		// them further when they keep coming).
		++WaitingShots;
		WaitingAmber += Value > 0.5f ? 1 : 0;
		WaitingPan += WorldPan;
		WaitingNear = FMath::Max(WaitingNear, WorldNear);
		break;
	case ESparkEvent::PlayerHurt:
		// The last point of health is the death itself.
		if (Value > 0.5f)
		{
			Synth->Cue(ECue::PlayerHurt, Value);
		}
		else
		{
			PlayDeath();
		}
		break;
	case ESparkEvent::Explosion:
		Synth->Cue(ECue::Explosion, FMath::Clamp(Value, 0.0f, 1.0f), WorldPan, WorldNear);
		break;
	case ESparkEvent::Break:
		Synth->Cue(ECue::Break, WorldPan, WorldNear);
		break;
	case ESparkEvent::DoubleJump:
		Synth->Cue(ECue::DoubleJump);
		break;
	case ESparkEvent::Slide:
		SkidHold = 0.1f;
		break;
	case ESparkEvent::Slam:
		Synth->Cue(ECue::Slam, FMath::Clamp(Value, 0.0f, 1.0f));
		break;
	case ESparkEvent::GrappleFire:
		Synth->Cue(ECue::GrappleFire, Where.IsNearlyZero() ? 0.0f : WorldPan);   // towards the target, if the game says where
		break;
	case ESparkEvent::GrappleLatch:
		Synth->Cue(ECue::GrappleLatch, WorldPan);
		break;
	case ESparkEvent::Nova:
		Synth->Cue(ECue::Nova);
		break;
	case ESparkEvent::Overdrive:
		// The slowing itself follows the robot's state (FParams::Overdrive, set in Tick).
		Synth->Cue(Value > 0.5f ? ECue::OverdriveOn : ECue::OverdriveOff);
		break;
	case ESparkEvent::Swarm:
		Synth->Cue(ECue::Swarm);
		break;
	case ESparkEvent::EnergyFull:
		Synth->Cue(ECue::EnergyFull, Value);
		break;
	case ESparkEvent::WeaponPickup:
		Synth->Cue(ECue::WeaponPickup, Value);
		break;
	case ESparkEvent::WeaponSwitch:
		Synth->Cue(ECue::WeaponSwitch, Value);
		break;
	case ESparkEvent::HealthPickup:
		Synth->Cue(ECue::HealthPickup, Value);
		break;
	case ESparkEvent::ArenaStart:
		Synth->Cue(ECue::ArenaStart, Value);
		break;
	case ESparkEvent::WaveStart:
		Synth->Cue(ECue::WaveStart, Value);
		break;
	case ESparkEvent::ArenaClear:
		Synth->Cue(ECue::ArenaClear);
		break;
	case ESparkEvent::BossStart:
		Synth->Cue(ECue::BossStart);
		break;
	case ESparkEvent::BossPhase:
		Synth->Cue(ECue::BossPhase, Value);
		break;
	case ESparkEvent::BossDown:
		Synth->Cue(ECue::BossDown);
		break;

	// --- Progression and story ---
	case ESparkEvent::AugmentFound:
		Synth->Cue(ECue::AugmentFound);
		break;
	case ESparkEvent::LumenGained:
		// With every mote and every kill: gathered here, and Tick lets one trickle through per LumenGap.
		WaitingLumen += FMath::Max(Value, 0.0f);
		break;
	case ESparkEvent::LampLine:
	{
		// The chirp, then a blip per character for as long as the line takes to appear.
		const TCHAR* Text = SparkStory::Line(FSparkFlow::Level(), FMath::RoundToInt(Value));
		const int32 Characters = Text ? FCString::Strlen(Text) : SparkAudio::LampLineFallback;
		Synth->Cue(ECue::LampLine, static_cast<float>(FMath::Clamp(Characters, 0, SparkAudio::LampLineMax)));
		break;
	}
	case ESparkEvent::MirrorFlash:
		Synth->Cue(ECue::MirrorFlash, Where.IsNearlyZero() ? 0.0f : WorldPan, Where.IsNearlyZero() ? 1.0f : WorldNear);
		break;
	default:
		break;
	}
}

void ASparkAudio::OnFlowCue(FSparkFlow::ECue Which)
{
	// Real time, not game time: the screens also work over a paused level.
	const double Now = FPlatformTime::Seconds();
	switch (Which)
	{
	case FSparkFlow::ECue::Hover:
		// Can come many times a second as the pointer crosses a menu.
		if (Now - LastHover >= SparkAudio::HoverGap)
		{
			LastHover = Now;
			Synth->Cue(SparkDsp::ECue::UiHover);
		}
		break;
	case FSparkFlow::ECue::Press:
		Synth->Cue(SparkDsp::ECue::UiPress);
		break;
	case FSparkFlow::ECue::Back:
		Synth->Cue(SparkDsp::ECue::UiBack);
		break;
	case FSparkFlow::ECue::Open:
		Synth->Cue(SparkDsp::ECue::UiOpen);
		break;
	case FSparkFlow::ECue::Deny:
		Synth->Cue(SparkDsp::ECue::UiDeny);
		break;
	case FSparkFlow::ECue::Install:
		Synth->Cue(SparkDsp::ECue::UiInstall);
		break;
	case FSparkFlow::ECue::Remove:
		Synth->Cue(SparkDsp::ECue::UiRemove);
		break;
	case FSparkFlow::ECue::Buy:
		Synth->Cue(SparkDsp::ECue::UiBuy);
		break;
	case FSparkFlow::ECue::PanelIn:
		// Within a row of panels each one hits differently; a new row starts over.
		if (Now - LastPanel > SparkAudio::PanelRowSeconds)
		{
			PanelCount = 0;
		}
		LastPanel = Now;
		Synth->Cue(SparkDsp::ECue::PanelIn, static_cast<float>(PanelCount++));
		break;
	case FSparkFlow::ECue::PanelText:
		if (Now - LastType >= SparkAudio::TypeGap)
		{
			LastType = Now;
			Synth->Cue(SparkDsp::ECue::PanelText);
		}
		break;
	case FSparkFlow::ECue::Start:
		Synth->Cue(SparkDsp::ECue::UiStart);
		SparkAudio::StartCueTime = Now;
		SparkAudio::bStartOwed = true;
		break;
	default:
		break;
	}
}

void ASparkAudio::FillPlaceAndVolumes(SparkDsp::FParams& Params) const
{
	const bool bHub = FSparkFlow::IsHub();
	Params.Hub = bHub ? 1.0f : 0.0f;
	Params.Biome = bHub ? 0.0f : SparkAudio::BiomeOf(FSparkFlow::Level());
	const FSparkSettings& Settings = FSparkProfile::Get().Settings;
	Params.MusicVolume = FMath::Clamp(Settings.MusicVolume, 0.0f, 1.0f);
	Params.SfxVolume = FMath::Clamp(Settings.SfxVolume, 0.0f, 1.0f);
}

void ASparkAudio::PlayDeath()
{
	if (DeathQuiet <= 0.0f)
	{
		Synth->Cue(SparkDsp::ECue::Die);
		DeathQuiet = 0.3f;
	}
}

void ASparkAudio::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	SlideHold -= DeltaSeconds;
	BarrierHold -= DeltaSeconds;
	GlideHold -= DeltaSeconds;
	QuietRefill -= DeltaSeconds;
	SinceMote += DeltaSeconds;
	SkidHold -= DeltaSeconds;
	ChargeHold -= DeltaSeconds;
	DeathQuiet -= DeltaSeconds;
	EnemyHitQuiet -= DeltaSeconds;
	EnemyShotQuiet -= DeltaSeconds;
	LumenQuiet -= DeltaSeconds;

	// The lumen gained since the last trickle: one cue for all of it.
	if (WaitingLumen > 0.0f && LumenQuiet <= 0.0f)
	{
		Synth->Cue(SparkDsp::ECue::LumenGained, WaitingLumen);
		LumenQuiet = SparkAudio::LumenGap;
		WaitingLumen = 0.0f;
	}

	// The enemy shots gathered since the last one let through: one cue for all of them.
	if (WaitingShots > 0 && EnemyShotQuiet <= 0.0f)
	{
		Synth->Cue(WaitingAmber * 2 > WaitingShots ? SparkDsp::ECue::EnemyShotAmber : SparkDsp::ECue::EnemyShotCyan, WaitingPan / static_cast<float>(WaitingShots), WaitingNear);
		EnemyShotQuiet = SparkAudio::EnemyShotGap;
		WaitingShots = 0;
		WaitingAmber = 0;
		WaitingPan = 0.0f;
		WaitingNear = 0.0f;
	}

	SparkDsp::FParams Params;
	Params.Volume = FMath::Clamp(SparkAudio::CVarVolume.GetValueOnGameThread(), 0.0f, 2.0f);
	Params.Slide = SlideHold > 0.0f ? 1.0f : 0.0f;
	Params.Barrier = BarrierHold > 0.0f ? 1.0f : 0.0f;
	Params.Glide = GlideHold > 0.0f ? 1.0f : 0.0f;
	Params.Surge = bSurge ? 1.0f : 0.0f;
	Params.Skid = SkidHold > 0.0f ? 1.0f : 0.0f;
	Params.Charge = ChargeHold > 0.0f ? ChargeLevel : 0.0f;
	FillPlaceAndVolumes(Params);

	const ASparkLevel* Level = ASparkLevel::Get(this);
	// How hot the fight is: the combat music grows with it.
	Params.Combat = Level ? FMath::Clamp(Level->GetCombatHeat(), 0.0f, 1.0f) : 0.0f;
	if (const ASparkCharacter* Robot = Cast<ASparkCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
	{
		ListenerLocation = Robot->GetActorLocation();
		// (A paused robot keeps its velocity: its hum must not hang on a running note under the pause screen.)
		Params.Speed = Robot->IsDead() || UGameplayStatics::IsGamePaused(this) ? 0.0f : static_cast<float>(Robot->GetVelocity().Size()) / SparkAudio::RunSpeed;
		Params.Dead = Robot->IsDead() ? 1.0f : 0.0f;
		Params.Amber = Robot->GetPolarity() == ESparkPolarity::Amber ? 1.0f : 0.0f;
		Params.Finished = Robot->IsFinished() ? 1.0f : 0.0f;
		Params.Overdrive = Robot->IsOverdrive() ? 1.0f : 0.0f;
		// The last point of health: a heartbeat.
		Params.LowHealth = !Robot->IsDead() && Robot->GetHealth() == 1 && Robot->GetMaxHealth() > 1 ? 1.0f : 0.0f;

		// The dash coming back on the ground: a tiny ping. Crystals and respawns have their own sound.
		const bool bHasDash = Robot->HasDash();
		if (bHasDash && !bHadDash && QuietRefill <= 0.0f && !Robot->IsDead())
		{
			Synth->Cue(SparkDsp::ECue::DashRefill);
		}
		bHadDash = bHasDash;

		// How awake the world is: lamps woken (their number is estimated from the level's width) and motes found.
		const float LampTotal = Level ? FMath::Max(Level->GetWidth() / SparkAudio::LampSpacingCells, 1.0f) : 12.0f;
		const float LampShare = FMath::Clamp(LampsWoken / LampTotal, 0.0f, 1.0f);
		const float MoteShare = Level && Level->GetMoteCount() > 0 ? FMath::Clamp(static_cast<float>(Robot->GetMotes()) / Level->GetMoteCount(), 0.0f, 1.0f) : 0.0f;
		Params.Lamps = LampShare;
		Params.Richness = SparkAudio::RichnessFromLamps * LampShare + (1.0f - SparkAudio::RichnessFromLamps) * MoteShare;

		// The grinder: louder the closer its teeth are.
		if (Level && Level->IsChaseActive() && !Robot->IsFinished())
		{
			const float Gap = static_cast<float>(ListenerLocation.X) - Level->GetGrinderX();
			Params.Grinder = 0.35f + 0.65f * FMath::Clamp(1.0f - (Gap - 300.0f) / 1500.0f, 0.0f, 1.0f);
		}
		// The surge below: the same voice, louder the closer it has risen.
		if (Level && Level->IsSurgeActive() && !Robot->IsFinished())
		{
			const float Gap = static_cast<float>(ListenerLocation.Z) - Level->GetSurgeZ();
			Params.Grinder = 0.3f + 0.7f * FMath::Clamp(1.0f - (Gap - 250.0f) / 1300.0f, 0.0f, 1.0f);
		}
	}
	Synth->SetParams(Params);

	if (bTrace)
	{
		// Real time, not game time: Overdrive dilates the game's clock, the video's keeps running.
		TraceTime += static_cast<float>(FApp::GetDeltaTime());
		// (New levels go at the END: Tools/Audio/replay.cpp reads older, shorter lines too. The volume settings
		// are not written: the replay is the reference mix.)
		TraceBuffer += FString::Printf(TEXT("%.4f P %.3f %.0f %.0f %.0f %.0f %.4f %.4f %.0f %.3f %.0f %.0f %.3f %.0f %.0f %.3f %.0f %.0f %.0f\n"), TraceTime, Params.Speed, Params.Slide, Params.Barrier, Params.Dead, Params.Amber,
			Params.Richness, Params.Lamps, Params.Finished, Params.Grinder, Params.Glide, Params.Surge, Params.Combat, Params.Overdrive, Params.LowHealth, Params.Charge, Params.Skid, Params.Hub, Params.Biome);
		if (++TraceLines >= 120)
		{
			FlushTrace();
		}
	}
}

void ASparkAudio::FlushTrace()
{
	if (bTrace && !TraceBuffer.IsEmpty())
	{
		FFileHelper::SaveStringToFile(TraceBuffer, *(FPaths::ProjectSavedDir() / TEXT("Autopilot") / TEXT("audio.txt")), FFileHelper::EEncodingOptions::ForceAnsi, &IFileManager::Get(), FILEWRITE_Append);
		TraceBuffer.Reset();
		TraceLines = 0;
	}
}
