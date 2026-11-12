#pragma once

// Everything you hear in SPARK, as plain DSP with no engine dependencies, so it can be rendered
// and measured offline (Tools/Audio/render.cpp). It runs on the audio render thread and never
// allocates after Init.
//
//   ambience   the hall: a breathing low drone, air, a far slow pump, groaning metal, clanks, drips,
//              and a faint mains hum that grows as lamps are woken
//   music      a slow pad whose chord fills in as the world wakes, and sparse bell tones in a
//              five-note scale: D minor (cyan light) or D major (amber light)
//   robot      its hum, and a cue for every move
//   world      enemies bursting, turrets, spring pads, sockets and doors, brittle floors, the two chasers
//   combat     the gun, the blade, skills and the grapple; explosions, arenas and the boss; and a
//              driving layer of the music (kick, gated bass, hats, snare, arpeggio, stabs) that grows
//              with FParams::Combat, in the same key and on the same chords as the pad
//   places     the ambience is re-voiced per place (FParams::Biome): the dark sump, a glasshouse (wind,
//              water, small life), a data core (a precise hum, ticking, far sweeps), a cleanroom (a hush
//              and a faint high tone); the hub (FParams::Hub) is a workshop with its own calm music
//   screens    a cue for everything the menus, the workbench and the story panels do
//   space      one long hall reverb, a far-wall echo, and a limiter on the way out
//
// Signal flow: voices write into four buses (ambience, music, sfx, and "hit" for the few sounds that
// duck the rest), each with a dry pair, a reverb send pair and an echo send. Overdrive slows the
// whole render like a held-back tape. Game thread -> audio thread: FParams (levels) and FEvent (cues).

#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>

namespace SparkDsp
{
	// ---------------------------------------------------------------------------------------------
	// Tunables

	struct FMix
	{
		float Master = 1.0f;
		float Ambience = 1.0f;
		float Music = 1.0f;
		float Sfx = 1.0f;
		float Reverb = 1.0f;          // level of the hall
		float Pump = 1.0f;            // the far, slow double thump; 0 turns it off
	};

	constexpr float ReverbSeconds = 5.5f;       // decay time of the hall (mid frequencies)
	constexpr float ReverbDampHz = 3600.0f;     // highs die sooner than this
	constexpr float OutputCeiling = 0.87f;      // about -1.2 dBFS
	constexpr float RootMidi = 62.0f;           // D4: everything tonal is in D

	constexpr float ClankMin = 7.0f;            // seconds between far clanks
	constexpr float ClankMax = 19.0f;
	constexpr float GroanMin = 13.0f;
	constexpr float GroanMax = 30.0f;
	constexpr float DripMin = 4.0f;
	constexpr float DripMax = 12.0f;
	constexpr float BellGapSparse = 9.0f;       // seconds between music phrases in a dark world...
	constexpr float BellGapRich = 4.0f;         // ...and in a woken one
	constexpr float ChordMin = 16.0f;           // seconds per pad chord
	constexpr float ChordMax = 26.0f;
	constexpr float CombatBpmLow = 120.0f;      // tempo of the combat layer as it fades in...
	constexpr float CombatBpmHigh = 140.0f;     // ...and at Combat 1 (the boss)
	constexpr float OverdriveRate = 0.6674f;    // Overdrive plays everything at this speed: a fifth lower
	constexpr float OverdriveLowpassHz = 2400.0f;

	// ---------------------------------------------------------------------------------------------
	// Game thread -> audio thread

	/** Levels, all 0..1 unless noted. */
	struct FParams
	{
		float Speed = 0.0f;       // robot speed / run speed (a dash is about 3.6)
		float Slide = 0.0f;       // sliding down a wall
		float Barrier = 0.0f;     // inside a matching light barrier
		float Dead = 0.0f;
		float Amber = 0.0f;       // 0 cyan light, 1 amber light
		float Richness = 0.0f;    // how awake the world is: lamps woken and motes collected
		float Lamps = 0.0f;       // share of lamps woken: the mains hum
		float Finished = 0.0f;
		float Grinder = 0.0f;     // the giant gear chasing the robot: 0 none, up to 1 on its heels
		float Glide = 0.0f;       // gliding on the fins
		float Surge = 0.0f;       // 1 when the chaser is the molten surge below, not the gear behind: Grinder then drives a roar
		float Combat = 0.0f;      // how hot the fight is: 0 calm, 0.7 an arena, 1 the boss. Drives the combat music
		float Overdrive = 0.0f;   // 1 while time is slowed: everything drops a fifth and goes under water
		float LowHealth = 0.0f;   // 1 on the last point of health: a heartbeat
		float Charge = 0.0f;      // the lance charging, 0..1 (0 when it is not): a rising whine
		float Skid = 0.0f;        // sliding along the ground
		float Hub = 0.0f;         // 1 in the hub (title, menus, workbench): the workshop's hum and a calm, warm music; no combat
		float Biome = 0.0f;       // the place, which re-voices the ambience: 0 sump, 1 glasshouse, 2 data core, 3 cleanroom
		float MusicVolume = 1.0f; // the player's settings, 0..1: the music...
		float SfxVolume = 1.0f;   // ...and the effects (the ambience follows the effects)
		float Volume = 1.0f;
	};

	enum class ECue : uint8_t
	{
		Jump,
		WallJump,
		Land,           // A: impact 0..1
		DashStart,      // A: direction X, B: direction Z (up positive)
		DashEnd,
		DashRefill,     // back on the ground: a tiny ping
		Switch,         // A: 0 to cyan, 1 to amber
		Die,
		Respawn,
		Mote,           // A: how many in a row (0 for the first)
		Crystal,
		Checkpoint,
		LampWoke,       // A: pan -1..1, B: nearness 0..1
		Finish,
		// New values go at the end: a captured run's script (Tools/Audio/replay.cpp) stores them as numbers.
		EnemyKilled,    // A: kills in this chain (1, 2, 3...)
		Stomp,
		PadBounce,
		TurretCyan,     // A: pan -1..1, B: nearness 0..1
		TurretAmber,    // A: pan -1..1, B: nearness 0..1
		BoltAbsorbed,
		SocketLit,      // A: 1 when it completes its group and the door opens
		SocketLost,
		DoorOpened,     // A: pan -1..1, B: nearness 0..1
		Crumble,        // A: pan -1..1, B: nearness 0..1
		Cell,           // A: cells so far (1 for the first)
		SurgeStart,
		// Combat.
		ShotPulse,      // A: aim X -1..1. Up to nine a second
		ShotScatter,    // A: aim X
		ShotLance,      // A: aim X
		BladeSwing,     // A: combo step (1, 2, 3: the heavy one), B: aim X
		BladeHit,       // A: pan -1..1, B: nearness 0..1
		Deflect,        // A: pan -1..1
		EnemyHit,       // A: pan -1..1, B: nearness 0..1. Tiny: ten a second is fine
		EnemyShotCyan,  // A: pan -1..1, B: nearness 0..1. Thins itself out when they come in storms
		EnemyShotAmber, // A: pan -1..1, B: nearness 0..1
		PlayerHurt,     // A: health left. Ducks everything else for a moment
		Explosion,      // A: size 0..1, B: pan -1..1, C: nearness 0..1
		Break,          // A: pan -1..1, B: nearness 0..1
		DoubleJump,
		Slam,           // A: strength 0..1
		GrappleFire,    // A: aim X
		GrappleLatch,   // A: pan of the anchor -1..1
		Nova,
		OverdriveOn,    // (the slowing itself follows FParams::Overdrive)
		OverdriveOff,
		Swarm,
		EnergyFull,     // A: charges now (1, 2, ...)
		WeaponPickup,   // A: weapon (1 scatter, 2 lance)
		WeaponSwitch,   // A: weapon now selected (0 pulse, 1 scatter, 2 lance)
		HealthPickup,
		ArenaStart,
		WaveStart,      // A: wave number (1, 2, ...)
		ArenaClear,
		BossStart,
		BossPhase,      // A: the phase beginning (2, 3)
		BossDown,
		// Progression and story.
		AugmentFound,   // the biggest reward: a fanfare
		LumenGained,    // A: how much. Tiny, and thins itself out
		LampLine,       // A: characters in the line: an intercom chirp, then a blip per character
		MirrorFlash,    // A: pan -1..1, B: nearness 0..1
		// The screens.
		UiHover,        // tiny, and thins itself out
		UiPress,
		UiBack,
		UiOpen,         // a screen arriving
		UiDeny,
		UiInstall,      // a part bolted on
		UiRemove,
		UiBuy,          // a filament node lighting
		PanelIn,        // A: which panel in the row (0, 1, 2, ...): each hits differently
		PanelText,      // a typing tick; thins itself out
		UiStart,        // leaving for a level
	};

	struct FEvent
	{
		ECue Cue = ECue::Jump;
		float A = 0.0f;
		float B = 0.0f;
		float C = 0.0f;
	};

	// ---------------------------------------------------------------------------------------------
	// Basics

	constexpr float Pi = 3.14159265358979f;

	inline float Lerp(float A, float B, float T) { return A + (B - A) * T; }
	inline float Clamp(float X, float Lo, float Hi) { return X < Lo ? Lo : (X > Hi ? Hi : X); }
	inline float Clamp01(float X) { return Clamp(X, 0.0f, 1.0f); }
	inline float Smoothstep(float T) { T = Clamp01(T); return T * T * (3.0f - 2.0f * T); }
	inline float MidiToHz(float Note) { return 440.0f * std::exp2((Note - 69.0f) / 12.0f); }
	inline float Db(float Decibels) { return std::pow(10.0f, Decibels / 20.0f); }
	inline float Frac(float X) { return X - std::floor(X); }

	/** Per-sample multiplier that takes a level down 60 dB in Seconds. */
	inline float DecayPerSample(float Seconds, float SampleRate) { return std::exp(-6.9078f / (Seconds > 1.e-4f ? Seconds * SampleRate : 1.e-4f * SampleRate)); }

	/** One-pole coefficient for a time constant in seconds, per step of StepSeconds. */
	inline float SlewCoef(float Seconds, float StepSeconds) { return 1.0f - std::exp(-StepSeconds / (Seconds > 1.e-5f ? Seconds : 1.e-5f)); }

	/** sin(2 pi P) for P in 0..1, to about 0.1 %: plenty for partials, a fraction of the cost. */
	inline float SinTurn(float P)
	{
		float X = 2.0f * P - 1.0f;                 // -1..1, the sine negated
		const float AbsX = X < 0.0f ? -X : X;
		float Y = 4.0f * X * (1.0f - AbsX);
		const float AbsY = Y < 0.0f ? -Y : Y;
		Y = Y * (0.775f + 0.225f * AbsY);
		return -Y;
	}

	/** Rational tanh: unity slope near zero, saturates smoothly towards +-1. */
	inline float SoftClip(float X)
	{
		X = Clamp(X, -3.0f, 3.0f);
		return X * (27.0f + X * X) / (27.0f + 9.0f * X * X);
	}

	inline void PanGains(float Pan, float& OutL, float& OutR)
	{
		const float Angle = (Clamp(Pan, -1.0f, 1.0f) + 1.0f) * 0.25f * Pi;
		OutL = std::cos(Angle);
		OutR = std::sin(Angle);
	}

	/** xorshift32: fast, allocation free, good enough for audio noise. */
	struct FNoise
	{
		uint32_t State = 0x9E3779B9u;

		void Seed(uint32_t InSeed) { State = InSeed ? InSeed : 0x9E3779B9u; }
		float Bipolar()
		{
			State ^= State << 13;
			State ^= State >> 17;
			State ^= State << 5;
			return static_cast<float>(static_cast<int32_t>(State)) * (1.0f / 2147483648.0f);
		}
		float Unipolar() { return 0.5f + 0.5f * Bipolar(); }
		float Range(float Min, float Max) { return Min + (Max - Min) * Unipolar(); }
		int32_t Int(int32_t Count) { return static_cast<int32_t>(Unipolar() * 0.9999f * static_cast<float>(Count)); }
	};

	struct FOnePole
	{
		float Coef = 1.0f;
		float Y = 0.0f;

		void SetCutoff(float SampleRate, float Freq) { Coef = 1.0f - std::exp(-2.0f * Pi * Clamp(Freq, 1.0f, 0.45f * SampleRate) / SampleRate); }
		float Process(float X)
		{
			Y += Coef * (X - Y);
			return Y;
		}
	};

	/** State variable filter (Simper's trapezoidal form): stable while its frequency is swept. */
	struct FSvf
	{
		float A1 = 0.0f, A2 = 0.0f, A3 = 0.0f, K = 1.0f;
		float Ic1 = 0.0f, Ic2 = 0.0f;
		float Low = 0.0f, Band = 0.0f, High = 0.0f;   // Band has unity gain at the center

		void Set(float SampleRate, float Freq, float Q)
		{
			const float G = std::tan(Pi * Clamp(Freq, 10.0f, 0.45f * SampleRate) / SampleRate);
			K = 1.0f / (Q > 0.05f ? Q : 0.05f);
			A1 = 1.0f / (1.0f + G * (G + K));
			A2 = G * A1;
			A3 = G * A2;
		}

		void Process(float X)
		{
			const float V3 = X - Ic2;
			const float V1 = A1 * Ic1 + A2 * V3;
			const float V2 = Ic2 + A2 * Ic1 + A3 * V3;
			Ic1 = 2.0f * V1 - Ic1;
			Ic2 = 2.0f * V2 - Ic2;
			Low = V2;
			Band = K * V1;
			High = X - K * V1 - V2;
		}

		void Reset() { Ic1 = Ic2 = Low = Band = High = 0.0f; }
	};

	/** Paul Kellet's pink noise filter (-3 dB/octave), roughly unit peak. */
	struct FPink
	{
		float S0 = 0, S1 = 0, S2 = 0, S3 = 0, S4 = 0, S5 = 0, S6 = 0;

		float Process(float White)
		{
			S0 = 0.99886f * S0 + White * 0.0555179f;
			S1 = 0.99332f * S1 + White * 0.0750759f;
			S2 = 0.96900f * S2 + White * 0.1538520f;
			S3 = 0.86650f * S3 + White * 0.3104856f;
			S4 = 0.55000f * S4 + White * 0.5329522f;
			S5 = -0.7616f * S5 - White * 0.0168980f;
			const float Out = S0 + S1 + S2 + S3 + S4 + S5 + S6 + White * 0.5362f;
			S6 = White * 0.115926f;
			return Out * 0.11f;
		}
	};

	/** A value in 0..1 that drifts to new random targets along a smooth path. Stepped at control rate. */
	struct FWander
	{
		float Value = 0.5f;
		float Mid = 0.5f;
		float Target = 0.5f;
		float Timer = 0.0f;

		void Step(FNoise& Random, float StepSeconds, float Period)
		{
			Timer -= StepSeconds;
			if (Timer <= 0.0f)
			{
				Target = Random.Unipolar();
				Timer = Period * Random.Range(0.5f, 1.5f);
			}
			const float Coef = SlewCoef(Period * 0.35f, StepSeconds);
			Mid += Coef * (Target - Mid);
			Value += Coef * (Mid - Value);
		}
	};

	struct FDelayLine
	{
		std::unique_ptr<float[]> Data;
		int32_t Size = 0;
		int32_t Pos = 0;

		void Init(int32_t InSize)
		{
			Size = InSize > 1 ? InSize : 1;
			Data.reset(new float[static_cast<size_t>(Size)]());
			Pos = 0;
		}
		/** The sample written Size steps ago. */
		float Read() const { return Data[static_cast<size_t>(Pos)]; }
		void Write(float X)
		{
			Data[static_cast<size_t>(Pos)] = X;
			if (++Pos >= Size)
			{
				Pos = 0;
			}
		}
	};

	// ---------------------------------------------------------------------------------------------
	// Buses

	enum EBus : int32_t { Bus_Ambience, Bus_Music, Bus_Sfx, Bus_Hit, Bus_Num };   // Bus_Hit: sfx that are not ducked (the robot being hurt)

	/** What one sample of one bus collects from the voices. */
	struct FBusFrame
	{
		float DryL = 0.0f, DryR = 0.0f;
		float RevL = 0.0f, RevR = 0.0f;
		float Echo = 0.0f;

		void Add(float X, float GainL, float GainR, float Send, float EchoSend)
		{
			const float L = X * GainL;
			const float R = X * GainR;
			DryL += L;
			DryR += R;
			RevL += L * Send;
			RevR += R * Send;
			Echo += X * EchoSend;
		}
	};

	// ---------------------------------------------------------------------------------------------
	// Bell: a struck tone made of a few decaying partials. Music bells, motes, glass, clanks, drips.

	enum ETimbre : int32_t { Timbre_Glass, Timbre_Warm, Timbre_Pure, Timbre_Crystal, Timbre_Plate, Timbre_Beam, Timbre_Num };

	constexpr int32_t MaxPartials = 6;

	struct FTimbre
	{
		int32_t Count;
		float Ratio[MaxPartials];
		float Amp[MaxPartials];
		float Decay[MaxPartials];     // relative to the fundamental's
	};

	inline const FTimbre& GetTimbre(int32_t Index)
	{
		static const FTimbre Table[Timbre_Num] = {
			{ 4, { 1.0f, 2.0f, 2.76f, 5.40f, 0, 0 }, { 1.0f, 0.22f, 0.16f, 0.07f, 0, 0 }, { 1.0f, 0.5f, 0.32f, 0.14f, 0, 0 } },                         // glass
			{ 4, { 1.0f, 2.0f, 3.0f, 4.02f, 0, 0 }, { 1.0f, 0.32f, 0.10f, 0.04f, 0, 0 }, { 1.0f, 0.6f, 0.35f, 0.2f, 0, 0 } },                           // warm
			{ 2, { 1.0f, 2.0f, 0, 0, 0, 0 }, { 1.0f, 0.08f, 0, 0, 0, 0 }, { 1.0f, 0.5f, 0, 0, 0, 0 } },                                               // pure
			{ 5, { 1.0f, 2.32f, 4.25f, 6.63f, 9.38f, 0 }, { 1.0f, 0.6f, 0.4f, 0.25f, 0.12f, 0 }, { 1.0f, 0.7f, 0.5f, 0.35f, 0.25f, 0 } },             // crystal
			{ 6, { 1.0f, 1.59f, 2.14f, 2.65f, 3.16f, 3.87f }, { 1.0f, 0.8f, 0.7f, 0.5f, 0.45f, 0.3f }, { 1.0f, 0.8f, 0.65f, 0.5f, 0.4f, 0.3f } },     // steel plate
			{ 5, { 1.0f, 2.76f, 5.40f, 8.93f, 11.34f, 0 }, { 1.0f, 0.6f, 0.35f, 0.2f, 0.1f, 0 }, { 1.0f, 0.6f, 0.35f, 0.2f, 0.14f, 0 } },             // steel beam
		};
		return Table[Index < 0 ? 0 : (Index >= Timbre_Num ? Timbre_Num - 1 : Index)];
	}

	struct FBellSpec
	{
		float Freq = 440.0f;
		float Amp = 0.1f;
		float Decay = 1.0f;           // seconds to -60 dB (fundamental)
		float Attack = 0.003f;
		float Pan = 0.0f;
		float Send = 0.3f;
		float Echo = 0.0f;
		float GlideFrom = 1.0f;       // starts at this ratio of Freq...
		float GlideTime = 0.0f;       // ...and arrives in about this long
		int32_t Timbre = Timbre_Glass;
		int32_t Bus = Bus_Sfx;
	};

	struct FBell
	{
		bool bActive = false;
		int32_t Count = 0;
		float Phase[MaxPartials] = {};
		float Inc[MaxPartials] = {};
		float Env[MaxPartials] = {};
		float Dec[MaxPartials] = {};
		float AttackGain = 0.0f, AttackInc = 1.0f;
		float Glide = 1.0f, GlideCoef = 1.0f;
		float GainL = 0.7f, GainR = 0.7f, Send = 0.0f, Echo = 0.0f;
		int32_t Bus = Bus_Sfx;

		float Level() const
		{
			float Sum = 0.0f;
			for (int32_t i = 0; i < Count; ++i)
			{
				Sum += Env[i];
			}
			return Sum;
		}

		void Start(const FBellSpec& Spec, float SampleRate, FNoise& Random)
		{
			const FTimbre& Shape = GetTimbre(Spec.Timbre);
			Count = 0;
			for (int32_t i = 0; i < Shape.Count; ++i)
			{
				const float Freq = Spec.Freq * Shape.Ratio[i];
				if (Freq > 0.42f * SampleRate)
				{
					continue;
				}
				Phase[Count] = Random.Unipolar();
				Inc[Count] = Freq / SampleRate;
				Env[Count] = Spec.Amp * Shape.Amp[i];
				Dec[Count] = DecayPerSample(Spec.Decay * Shape.Decay[i], SampleRate);
				++Count;
			}
			AttackGain = 0.0f;
			AttackInc = 1.0f / (Clamp(Spec.Attack, 0.0005f, 2.0f) * SampleRate);
			Glide = Spec.GlideTime > 0.0f ? Spec.GlideFrom : 1.0f;
			GlideCoef = Spec.GlideTime > 0.0f ? SlewCoef(Spec.GlideTime * 0.35f, 1.0f / SampleRate) : 1.0f;
			PanGains(Spec.Pan, GainL, GainR);
			Send = Spec.Send;
			Echo = Spec.Echo;
			Bus = Spec.Bus;
			bActive = Count > 0;
		}

		float Tick()
		{
			float Sum = 0.0f;
			for (int32_t i = 0; i < Count; ++i)
			{
				Phase[i] += Inc[i] * Glide;
				if (Phase[i] >= 1.0f)
				{
					Phase[i] -= 1.0f;
				}
				Sum += Env[i] * SinTurn(Phase[i]);
				Env[i] *= Dec[i];
			}
			Glide += GlideCoef * (1.0f - Glide);
			if (AttackGain < 1.0f)
			{
				AttackGain += AttackInc;
				if (AttackGain > 1.0f)
				{
					AttackGain = 1.0f;
				}
			}
			return Sum * AttackGain;
		}
	};

	// ---------------------------------------------------------------------------------------------
	// Sweep: filtered noise and/or a tone gliding from one frequency to another under one envelope.
	// Whooshes, chirps, thuds, zaps.

	enum EFilter : int32_t { Filter_Band, Filter_Low, Filter_High };

	struct FSweepSpec
	{
		float Noise = 0.0f;           // level of the filtered noise
		float Tone = 0.0f;            // level of the tone
		float F0 = 1000.0f;           // start and end frequency (filter and tone)...
		float F1 = 1000.0f;
		float Time = 0.1f;            // ...over this long
		float Curve = 1.0f;           // < 1 moves fast first, > 1 moves late
		float Q = 1.5f;
		int32_t Filter = Filter_Band;
		float ToneRatio = 1.0f;       // tone frequency relative to the filter's
		float ToneEdge = 0.0f;        // 0 sine, 1 adds the next two harmonics
		float Fm = 0.0f;              // random wobble of the tone's pitch
		float Attack = 0.003f;
		float Hold = 0.0f;
		float Decay = 0.1f;           // seconds to -60 dB
		float Pan0 = 0.0f;
		float Pan1 = 0.0f;
		float Send = 0.2f;
		float Echo = 0.0f;
		int32_t Bus = Bus_Sfx;
	};

	struct FSweep
	{
		bool bActive = false;
		FSweepSpec Spec;
		FSvf Filter;
		FNoise Random;
		float Time = 0.0f;
		float Phase = 0.0f, Inc = 0.0f;
		float Wobble = 0.0f;
		float Env = 0.0f, AttackInc = 0.0f, Dec = 0.0f;
		int32_t Stage = 0, HoldSamples = 0;
		float GainL = 0.7f, GainR = 0.7f;

		void Start(const FSweepSpec& InSpec, float SampleRate, uint32_t Seed)
		{
			Spec = InSpec;
			Random.Seed(Seed);
			Filter.Reset();
			Time = 0.0f;
			Phase = 0.0f;
			Wobble = 0.0f;
			Env = 0.0f;
			Stage = 0;
			AttackInc = 1.0f / (Clamp(Spec.Attack, 0.0005f, 4.0f) * SampleRate);
			HoldSamples = static_cast<int32_t>(Spec.Hold * SampleRate);
			Dec = DecayPerSample(Spec.Decay, SampleRate);
			bActive = true;
			Control(SampleRate, 0.0f);
		}

		void Control(float SampleRate, float StepSeconds)
		{
			Time += StepSeconds;
			const float U = Clamp01(Time / (Spec.Time > 1.e-4f ? Spec.Time : 1.e-4f));
			const float Shaped = std::pow(U, Spec.Curve);
			const float Freq = Spec.F0 * std::pow(Spec.F1 / Spec.F0, Shaped);
			if (Spec.Noise > 0.0f)
			{
				Filter.Set(SampleRate, Freq, Spec.Q);
			}
			Wobble = Spec.Fm > 0.0f ? Random.Bipolar() * Spec.Fm : 0.0f;
			Inc = Clamp(Freq * Spec.ToneRatio * (1.0f + Wobble), 5.0f, 0.3f * SampleRate) / SampleRate;
			PanGains(Lerp(Spec.Pan0, Spec.Pan1, U), GainL, GainR);
		}

		float Tick()
		{
			if (Stage == 0)
			{
				Env += AttackInc;
				if (Env >= 1.0f)
				{
					Env = 1.0f;
					Stage = 1;
				}
			}
			else if (Stage == 1)
			{
				if (--HoldSamples <= 0)
				{
					Stage = 2;
				}
			}
			else
			{
				Env *= Dec;
				if (Env < 1.e-4f)
				{
					bActive = false;
				}
			}
			float Out = 0.0f;
			if (Spec.Noise > 0.0f)
			{
				Filter.Process(Random.Bipolar());
				Out += Spec.Noise * (Spec.Filter == Filter_Band ? Filter.Band : (Spec.Filter == Filter_Low ? Filter.Low : Filter.High));
			}
			if (Spec.Tone > 0.0f)
			{
				Phase += Inc;
				if (Phase >= 1.0f)
				{
					Phase -= 1.0f;
				}
				float Wave = SinTurn(Phase);
				if (Spec.ToneEdge > 0.0f)
				{
					Wave += Spec.ToneEdge * (0.5f * SinTurn(Frac(2.0f * Phase)) + 0.33f * SinTurn(Frac(3.0f * Phase)));
				}
				Out += Spec.Tone * Wave;
			}
			return Out * Env;
		}
	};

	// ---------------------------------------------------------------------------------------------
	// Swell: a chord that rises and falls slowly. Checkpoints and the finish.

	constexpr int32_t MaxSwellNotes = 8;

	struct FSwellSpec
	{
		int32_t Count = 0;
		float Freq[MaxSwellNotes] = {};
		float Amp = 0.1f;             // per note
		float Attack = 0.6f;
		float Hold = 0.8f;
		float Release = 3.0f;         // seconds to -60 dB
		float Strum = 0.0f;           // each next note starts this much later
		float Delay = 0.0f;           // the whole chord starts this much later
		float Bright = 0.5f;          // level of the upper harmonics
		float Send = 0.6f;
		int32_t Bus = Bus_Sfx;
	};

	struct FSwell
	{
		bool bActive = false;
		FSwellSpec Spec;
		float Phase[MaxSwellNotes][2] = {};
		float Inc[MaxSwellNotes][2] = {};
		float Env[MaxSwellNotes] = {};
		float Time = 0.0f;
		float ReleaseCoef = 0.0f;

		void Start(const FSwellSpec& InSpec, float SampleRate, FNoise& Random)
		{
			Spec = InSpec;
			if (Spec.Count > MaxSwellNotes)
			{
				Spec.Count = MaxSwellNotes;
			}
			for (int32_t i = 0; i < Spec.Count; ++i)
			{
				const float Detune = 0.0022f + 0.001f * Random.Unipolar();
				Inc[i][0] = Spec.Freq[i] * (1.0f - Detune) / SampleRate;
				Inc[i][1] = Spec.Freq[i] * (1.0f + Detune) / SampleRate;
				Phase[i][0] = Random.Unipolar();
				Phase[i][1] = Random.Unipolar();
				Env[i] = 0.0f;
			}
			Time = 0.0f;
			bActive = Spec.Count > 0;
		}

		/** Envelopes move at control rate; the result is smoothed per sample in Tick. */
		void Control(float StepSeconds)
		{
			Time += StepSeconds;
			ReleaseCoef = std::exp(-6.9078f * StepSeconds / Spec.Release);
			bool bAny = false;
			for (int32_t i = 0; i < Spec.Count; ++i)
			{
				const float T = Time - Spec.Delay - static_cast<float>(i) * Spec.Strum;
				if (T < 0.0f)
				{
					bAny = true;
				}
				else if (T < Spec.Attack)
				{
					Env[i] = 0.5f - 0.5f * std::cos(Pi * T / Spec.Attack);
					bAny = true;
				}
				else if (T < Spec.Attack + Spec.Hold)
				{
					Env[i] = 1.0f;
					bAny = true;
				}
				else
				{
					Env[i] *= ReleaseCoef;
					bAny = bAny || Env[i] > 1.e-4f;
				}
			}
			bActive = bAny;
		}

		void Tick(float& OutL, float& OutR)
		{
			float L = 0.0f;
			float R = 0.0f;
			for (int32_t i = 0; i < Spec.Count; ++i)
			{
				if (Env[i] <= 0.0f)
				{
					continue;
				}
				float Stack[2];
				for (int32_t s = 0; s < 2; ++s)
				{
					float& P = Phase[i][s];
					P += Inc[i][s];
					if (P >= 1.0f)
					{
						P -= 1.0f;
					}
					Stack[s] = SinTurn(P) + Spec.Bright * (0.5f * SinTurn(Frac(2.0f * P)) + 0.3f * SinTurn(Frac(3.0f * P)) + 0.14f * SinTurn(Frac(4.0f * P)));
				}
				L += Env[i] * (0.8f * Stack[0] + 0.2f * Stack[1]);
				R += Env[i] * (0.2f * Stack[0] + 0.8f * Stack[1]);
			}
			OutL = L * Spec.Amp;
			OutR = R * Spec.Amp;
		}
	};

	// ---------------------------------------------------------------------------------------------
	// Lamp: an old tube stuttering to life, then humming.

	struct FLamp
	{
		bool bActive = false;
		float Time = 0.0f;
		float Phase = 0.0f;
		float StutterPhase = 0.0f;
		float Gate = 0.0f, GateTarget = 0.0f;
		float Level = 0.0f;
		float Starter = 0.0f;
		float GainL = 0.7f, GainR = 0.7f, Amp = 1.0f;
		FSvf Band;
		FNoise Random;

		void Start(float Pan, float Nearness, float SampleRate, uint32_t Seed)
		{
			Random.Seed(Seed);
			Time = 0.0f;
			Phase = 0.0f;
			StutterPhase = Random.Unipolar();
			Gate = 0.0f;
			GateTarget = 0.0f;
			Level = 0.0f;
			Starter = 0.0f;
			Amp = Lerp(0.35f, 1.0f, Clamp01(Nearness));
			PanGains(Pan * 0.8f, GainL, GainR);
			Band.Reset();
			Band.Set(SampleRate, Random.Range(2100.0f, 2900.0f), 1.1f);
			bActive = true;
		}

		void Control(float StepSeconds)
		{
			Time += StepSeconds;
			// The game's lamp stutters at 6.8 Hz for about 0.75 s, then holds.
			const bool bStutter = Time < 0.75f;
			StutterPhase = Frac(StutterPhase + 6.84f * StepSeconds);
			const float Wanted = !bStutter || StutterPhase < 0.47f ? 1.0f : 0.0f;
			if (Wanted > GateTarget)
			{
				Starter = 1.0f;   // the starter clicks each time the tube catches
			}
			GateTarget = Wanted;
			Level = Time < 1.3f ? 1.0f : std::exp(-(Time - 1.3f) * 1.5f);
			if (Time > 6.0f)
			{
				bActive = false;
			}
		}

		float Tick(float SampleRate)
		{
			Gate += 0.02f * (GateTarget - Gate);
			Phase += 100.0f / SampleRate;
			if (Phase >= 1.0f)
			{
				Phase -= 1.0f;
			}
			// Twice the mains: a narrow pulse for the ballast buzz, sines for the body.
			const float Pulse = Phase < 0.1f ? 0.9f : -0.1f;
			Band.Process(Pulse + 0.05f * Random.Bipolar());
			const float Buzz = 0.5f * Band.Band + 0.22f * SinTurn(Phase) + 0.1f * SinTurn(Frac(2.0f * Phase));
			const float Snap = Starter * Random.Bipolar();
			Starter *= 0.994f;
			return Amp * (Buzz * Gate * Level * 0.5f + 0.35f * Snap * Snap * Snap);
		}
	};

	// ---------------------------------------------------------------------------------------------
	// Groan: stressed metal somewhere far off. Noise bowing a handful of resonances that slowly bend.

	struct FGroan
	{
		bool bActive = false;
		float Time = 0.0f, Length = 4.0f;
		float Base = 80.0f, Bend0 = 0.0f, Bend1 = 0.0f;
		float Env = 0.0f, Rough = 0.0f;
		float GainL = 0.7f, GainR = 0.7f;
		FSvf Res[4];
		FPink Pink;
		FNoise Random;
		FOnePole RoughLp;

		void Start(float SampleRate, uint32_t Seed)
		{
			Random.Seed(Seed);
			Time = 0.0f;
			Length = Random.Range(3.0f, 6.5f);
			Base = Random.Range(52.0f, 150.0f);
			Bend0 = Random.Range(-0.07f, 0.07f);
			Bend1 = Random.Range(-0.1f, 0.1f);
			Env = 0.0f;
			PanGains(Random.Range(-0.8f, 0.8f), GainL, GainR);
			for (FSvf& R : Res)
			{
				R.Reset();
			}
			RoughLp.SetCutoff(SampleRate, 7.0f);
			bActive = true;
			Control(SampleRate, 0.0f);
		}

		void Control(float SampleRate, float StepSeconds)
		{
			static const float Ratios[4] = { 1.0f, 1.48f, 2.11f, 2.87f };
			Time += StepSeconds;
			const float U = Time / Length;
			if (U >= 1.0f)
			{
				bActive = false;
				return;
			}
			const float Bend = 1.0f + Lerp(Bend0, Bend1, Smoothstep(U)) + 0.012f * std::sin(Time * 2.3f);
			for (int32_t i = 0; i < 4; ++i)
			{
				Res[i].Set(SampleRate, Base * Ratios[i] * Bend, 55.0f);
			}
			// Slow in, slower out.
			Env = Smoothstep(U / 0.3f) * Smoothstep((1.0f - U) / 0.5f);
		}

		float Tick()
		{
			// Stick and slip: the bow pressure is rough.
			const float Grit = RoughLp.Process(Random.Bipolar()) * 9.0f;
			Rough = Grit * Grit;
			const float Excite = Pink.Process(Random.Bipolar()) * (0.3f + Rough) * Env;
			float Sum = 0.0f;
			static const float Weights[4] = { 1.0f, 0.8f, 0.55f, 0.4f };
			for (int32_t i = 0; i < 4; ++i)
			{
				Res[i].Process(Excite);
				Sum += Weights[i] * Res[i].Band;
			}
			return Sum;
		}
	};

	// ---------------------------------------------------------------------------------------------
	// Space

	/** A sixteen-line feedback delay network: one long, dark hall. */
	struct FReverb
	{
		static constexpr int32_t Lines = 16;
		static constexpr int32_t Diffusers = 3;

		FDelayLine Line[Lines];
		float Gain[Lines] = {};
		float Damp[Lines] = {};
		float DampCoef = 1.0f;
		FDelayLine PreL, PreR;
		FDelayLine ApL[Diffusers], ApR[Diffusers];
		FOnePole LowL, LowR;

		void Init(float SampleRate, float Seconds, float DampHz)
		{
			// Mutually prime-ish lengths from 41 to 127 ms at 48 kHz.
			static const int32_t Lengths[Lines] = { 1973, 2221, 2477, 2707, 2953, 3181, 3433, 3691, 3947, 4211, 4463, 4733, 5003, 5281, 5647, 6101 };
			static const int32_t Allpass[Diffusers] = { 229, 349, 547 };
			const float Rate = SampleRate / 48000.0f;
			for (int32_t i = 0; i < Lines; ++i)
			{
				const int32_t Length = static_cast<int32_t>(static_cast<float>(Lengths[i]) * Rate) | 1;
				Line[i].Init(Length);
				Gain[i] = std::pow(10.0f, -3.0f * static_cast<float>(Length) / (Seconds * SampleRate));
				Damp[i] = 0.0f;
			}
			DampCoef = 1.0f - std::exp(-2.0f * Pi * DampHz / SampleRate);
			// Bass in a five second hall is mud: the hall only hears what is above this.
			LowL.SetCutoff(SampleRate, 130.0f);
			LowR.SetCutoff(SampleRate, 130.0f);
			PreL.Init(static_cast<int32_t>(0.031f * SampleRate));
			PreR.Init(static_cast<int32_t>(0.037f * SampleRate));
			for (int32_t i = 0; i < Diffusers; ++i)
			{
				ApL[i].Init(static_cast<int32_t>(static_cast<float>(Allpass[i]) * Rate) | 1);
				ApR[i].Init(static_cast<int32_t>(static_cast<float>(Allpass[i] + 38) * Rate) | 1);
			}
		}

		static float Diffuse(FDelayLine& Ap, float X)
		{
			const float Delayed = Ap.Read();
			const float In = X + 0.6f * Delayed;
			Ap.Write(In);
			return Delayed - 0.6f * In;
		}

		void Process(float InL, float InR, float& OutL, float& OutR)
		{
			float L = PreL.Read();
			float R = PreR.Read();
			PreL.Write(InL - LowL.Process(InL));
			PreR.Write(InR - LowR.Process(InR));
			for (int32_t i = 0; i < Diffusers; ++i)
			{
				L = Diffuse(ApL[i], L);
				R = Diffuse(ApR[i], R);
			}

			float Sum = 0.0f;
			for (int32_t i = 0; i < Lines; ++i)
			{
				Damp[i] += DampCoef * (Line[i].Read() - Damp[i]);
				Sum += Damp[i];
			}
			// Householder feedback: every line feeds every other, energy preserved.
			Sum *= 2.0f / static_cast<float>(Lines);
			float WetL = 0.0f;
			float WetR = 0.0f;
			for (int32_t i = 0; i < Lines; ++i)
			{
				// Both ears hear every line, with sign patterns that are orthogonal: wide, never hollow in mono.
				const float Out = Damp[i];
				WetL += (i & 1) ? -Out : Out;
				WetR += (i & 2) ? -Out : Out;
				Line[i].Write(((i & 1) ? R : L) + (Out - Sum) * Gain[i] + 1.e-18f);
			}
			OutL = WetL * 0.21f;
			OutR = WetR * 0.21f;
		}
	};

	/** The far wall answering: a dull ping-pong echo. */
	struct FEcho
	{
		FDelayLine L, R;
		FOnePole LpL, LpR, HpL, HpR;

		void Init(float SampleRate)
		{
			L.Init(static_cast<int32_t>(0.337f * SampleRate));
			R.Init(static_cast<int32_t>(0.463f * SampleRate));
			LpL.SetCutoff(SampleRate, 2100.0f);
			LpR.SetCutoff(SampleRate, 1700.0f);
			HpL.SetCutoff(SampleRate, 260.0f);
			HpR.SetCutoff(SampleRate, 260.0f);
		}

		void Process(float In, float& OutL, float& OutR)
		{
			float A = LpL.Process(L.Read());
			A -= HpL.Process(A);
			float B = LpR.Process(R.Read());
			B -= HpR.Process(B);
			L.Write(In + 0.34f * B + 1.e-18f);
			R.Write(0.62f * A + 1.e-18f);
			OutL = A;
			OutR = B;
		}
	};

	/** Look-ahead peak limiter with a soft ceiling behind it. */
	struct FLimiter
	{
		static constexpr int32_t Ahead = 96;
		float BufL[Ahead] = {};
		float BufR[Ahead] = {};
		int32_t Pos = 0;
		float Gain = 1.0f;
		float AttackCoef = 0.05f, ReleaseCoef = 0.0002f;
		float Threshold = 0.8f;

		void Init(float SampleRate)
		{
			AttackCoef = SlewCoef(0.0005f, 1.0f / SampleRate);
			ReleaseCoef = SlewCoef(0.16f, 1.0f / SampleRate);
			Threshold = OutputCeiling * 0.9f;
		}

		void Process(float& L, float& R)
		{
			const float AbsL = L < 0.0f ? -L : L;
			const float AbsR = R < 0.0f ? -R : R;
			const float Peak = AbsL > AbsR ? AbsL : AbsR;
			const float Wanted = Peak > Threshold ? Threshold / Peak : 1.0f;
			Gain += (Wanted < Gain ? AttackCoef : ReleaseCoef) * (Wanted - Gain);
			const float DelayedL = BufL[Pos];
			const float DelayedR = BufR[Pos];
			BufL[Pos] = L;
			BufR[Pos] = R;
			if (++Pos >= Ahead)
			{
				Pos = 0;
			}
			L = OutputCeiling * SoftClip(DelayedL * Gain / OutputCeiling);
			R = OutputCeiling * SoftClip(DelayedR * Gain / OutputCeiling);
		}
	};

	/**
	 * A slow compressor in front of the limiter, for the fights: when many loud things pile up (a chain
	 * of barrels, a Nova through a swarm) it leans on the whole mix instead of letting the limiter
	 * chew on it. Its threshold is above anything the quiet game reaches, so that is left untouched.
	 */
	struct FGlue
	{
		static constexpr float Threshold = 0.2f;      // RMS, about -14 dBFS
		static constexpr float Ratio = 2.5f;
		float MeanSquare = 0.0f, Gain = 1.0f, Target = 1.0f;
		float LevelCoef = 0.001f, DownCoef = 0.002f, UpCoef = 0.0001f;
		int32_t Countdown = 0;

		void Init(float SampleRate)
		{
			LevelCoef = SlewCoef(0.04f, 1.0f / SampleRate);
			DownCoef = SlewCoef(0.015f, 1.0f / SampleRate);
			UpCoef = SlewCoef(0.22f, 1.0f / SampleRate);
		}

		void Process(float& L, float& R)
		{
			MeanSquare += LevelCoef * (0.5f * (L * L + R * R) - MeanSquare);
			if (--Countdown <= 0)
			{
				Countdown = 16;
				Target = MeanSquare > Threshold * Threshold ? std::pow(Threshold * Threshold / MeanSquare, 0.5f * (1.0f - 1.0f / Ratio)) : 1.0f;
			}
			Gain += (Target < Gain ? DownCoef : UpCoef) * (Target - Gain);
			L *= Gain;
			R *= Gain;
		}
	};

	// ---------------------------------------------------------------------------------------------
	// Drums and saws for the combat music.

	/** A sine whose pitch drops as it decays: the kick, the snare's body, the heartbeat. */
	struct FThump
	{
		float Phase = 0.0f, Env = 0.0f, Pitch = 0.0f, Amp = 0.0f, Attack = 1.0f;
		float EnvDec = 0.999f, PitchDec = 0.99f, Base = 46.0f, Drop = 120.0f, Drive = 2.0f;

		/** Falls from BaseHz + DropHz to BaseHz in about PitchSeconds, and to silence in Seconds. Drive adds harmonics to the attack. */
		void Trigger(float InAmp, float SampleRate, float BaseHz, float DropHz, float Seconds, float PitchSeconds, float InDrive)
		{
			Amp = InAmp;
			Base = BaseHz;
			Drop = DropHz;
			Drive = InDrive;
			Env = 1.0f;
			Pitch = 1.0f;
			Phase = 0.0f;
			Attack = 0.0f;
			EnvDec = DecayPerSample(Seconds, SampleRate);
			PitchDec = DecayPerSample(PitchSeconds, SampleRate);
		}

		float Tick(float SampleRate)
		{
			if (Env < 1.e-4f)
			{
				return 0.0f;
			}
			Phase += (Base + Drop * Pitch) / SampleRate;
			if (Phase >= 1.0f)
			{
				Phase -= 1.0f;
			}
			Pitch *= PitchDec;
			if (Attack < 1.0f)
			{
				Attack += 1.0f / (0.0012f * SampleRate);
			}
			const float Out = SoftClip(Drive * SinTurn(Phase) * Env) * Amp * (Attack < 1.0f ? Attack : 1.0f) / Drive;
			Env *= EnvDec;
			return Out;
		}
	};

	/** A burst of filtered noise: hats and the snare's wires. */
	struct FNoiseHit
	{
		FSvf Filter;
		FNoise Random;
		float Env = 0.0f, Dec = 0.99f, Amp = 0.0f;
		float GainL = 0.7f, GainR = 0.7f;
		bool bHigh = true;

		void Trigger(float InAmp, float Seconds, float SampleRate, float Pan)
		{
			Amp = InAmp;
			Env = 1.0f;
			Dec = DecayPerSample(Seconds, SampleRate);
			PanGains(Pan, GainL, GainR);
		}

		float Tick()
		{
			if (Env < 1.e-4f)
			{
				return 0.0f;
			}
			Filter.Process(Random.Bipolar());
			const float Out = (bHigh ? Filter.High : Filter.Band) * Env * Amp;
			Env *= Dec;
			return Out;
		}
	};

	/** The correction that takes the aliasing out of a sawtooth's step (polyBLEP). */
	inline float PolyBlep(float Phase, float Inc)
	{
		if (Phase < Inc)
		{
			const float T = Phase / Inc;
			return T + T - T * T - 1.0f;
		}
		if (Phase > 1.0f - Inc)
		{
			const float T = (Phase - 1.0f) / Inc;
			return T * T + T + T + 1.0f;
		}
		return 0.0f;
	}

	// ---------------------------------------------------------------------------------------------
	// Brass: two sawtooths a hair apart through a low-pass that opens with the note's level, the way
	// a horn brightens when it is blown harder. The fanfare.

	struct FBrassSpec
	{
		float Freq = 293.66f;
		float Amp = 0.1f;
		float Attack = 0.03f;
		float Hold = 0.1f;
		float Release = 0.4f;         // seconds to -60 dB
		float Bright = 5.0f;          // how far the filter opens at full level, in multiples of Freq
		float Pan = 0.0f;
		float Send = 0.5f;
		float Echo = 0.2f;
	};

	struct FBrass
	{
		bool bActive = false;
		FBrassSpec Spec;
		FSvf Lp;
		float Phase[2] = {}, Inc[2] = {};
		float Delay = 0.0f, Time = 0.0f;
		float Env = 0.0f, AttackInc = 0.0f, Dec = 0.0f;
		int32_t Stage = 0, HoldSamples = 0;
		float GainL = 0.7f, GainR = 0.7f;

		void Start(const FBrassSpec& InSpec, float InDelay, float SampleRate)
		{
			Spec = InSpec;
			Delay = InDelay;
			Time = 0.0f;
			Phase[0] = 0.0f;
			Phase[1] = 0.37f;
			Env = 0.0f;
			Stage = 0;
			AttackInc = 1.0f / (Clamp(Spec.Attack, 0.002f, 2.0f) * SampleRate);
			HoldSamples = static_cast<int32_t>(Spec.Hold * SampleRate);
			Dec = DecayPerSample(Spec.Release, SampleRate);
			Lp.Reset();
			PanGains(Spec.Pan, GainL, GainR);
			bActive = true;
			Control(SampleRate, 0.0f);
		}

		void Control(float SampleRate, float StepSeconds)
		{
			if (Delay > 0.0f)
			{
				Delay -= StepSeconds;
				return;
			}
			Time += StepSeconds;
			// A held note starts to sing: the vibrato arrives late.
			const float Bend = 1.0f + 0.0035f * Smoothstep((Time - 0.3f) / 0.4f) * std::sin(2.0f * Pi * 5.6f * Time);
			Inc[0] = Spec.Freq * 0.9978f * Bend / SampleRate;
			Inc[1] = Spec.Freq * 1.0022f * Bend / SampleRate;
			Lp.Set(SampleRate, Spec.Freq * (1.3f + Spec.Bright * Env * Env), 0.85f);
		}

		float Tick()
		{
			if (Delay > 0.0f)
			{
				return 0.0f;
			}
			if (Stage == 0)
			{
				Env += AttackInc;
				if (Env >= 1.0f)
				{
					Env = 1.0f;
					Stage = 1;
				}
			}
			else if (Stage == 1)
			{
				if (--HoldSamples <= 0)
				{
					Stage = 2;
				}
			}
			else
			{
				Env *= Dec;
				if (Env < 1.e-4f)
				{
					bActive = false;
				}
			}
			float Saw = 0.0f;
			for (int32_t i = 0; i < 2; ++i)
			{
				Phase[i] += Inc[i];
				if (Phase[i] >= 1.0f)
				{
					Phase[i] -= 1.0f;
				}
				Saw += 2.0f * Phase[i] - 1.0f - PolyBlep(Phase[i], Inc[i]);
			}
			Lp.Process(0.5f * Saw);
			return Lp.Low * Env * Spec.Amp;
		}
	};

	/** A pip: a sine that dies in a few milliseconds. The data core's ticking. */
	struct FPip
	{
		float Phase = 0.0f, Inc = 0.0f, Env = 0.0f, Dec = 0.99f;
		float GainL = 0.7f, GainR = 0.7f;

		void Trigger(float Freq, float Amp, float Seconds, float Pan, float SampleRate)
		{
			Phase = 0.0f;
			Inc = Freq / SampleRate;
			Env = Amp;
			Dec = DecayPerSample(Seconds, SampleRate);
			PanGains(Pan, GainL, GainR);
		}

		float Tick()
		{
			Phase += Inc;
			if (Phase >= 1.0f)
			{
				Phase -= 1.0f;
			}
			const float Out = Env * SinTurn(Phase);
			Env *= Dec;
			return Out;
		}
	};

	/** The places the ambience can be: the four biomes, and the hub's workshop. */
	enum EPlace : int32_t { Place_Sump, Place_Glass, Place_Data, Place_Clean, Place_Hub, Place_Num };

	// ---------------------------------------------------------------------------------------------
	// Scale

	/** Semitones above D for a scale degree: D minor (cyan) or D major (amber), five notes each. */
	inline float ScaleSemis(bool bAmber, int32_t Degree)
	{
		static const float Cyan[5] = { 0.0f, 2.0f, 3.0f, 7.0f, 10.0f };
		static const float Amber[5] = { 0.0f, 2.0f, 4.0f, 7.0f, 9.0f };
		int32_t Octave = Degree / 5;
		int32_t Index = Degree % 5;
		if (Index < 0)
		{
			Index += 5;
			--Octave;
		}
		return static_cast<float>(Octave) * 12.0f + (bAmber ? Amber : Cyan)[Index];
	}

	// ---------------------------------------------------------------------------------------------
	// The whole thing

	class FProcessor
	{
	public:
		FMix Mix;

		void Init(float InSampleRate, uint32_t Seed = 20261109u)
		{
			SampleRate = InSampleRate > 8000.0f ? InSampleRate : 48000.0f;
			StepSeconds = static_cast<float>(ControlSamples) / SampleRate;
			Random.Seed(Seed);
			Reverb.Init(SampleRate, ReverbSeconds, ReverbDampHz);
			Echo.Init(SampleRate);
			Limiter.Init(SampleRate);
			Glue.Init(SampleRate);

			for (int32_t i = 0; i < 2; ++i)
			{
				AirNoise[i].Seed(Seed * 31u + 7u * static_cast<uint32_t>(i + 1));
				DroneNoise[i].Seed(Seed * 17u + 3u * static_cast<uint32_t>(i + 1));
				DroneLp[i].Reset();
				AirBand[i].Reset();
				MusicLp[i].SetCutoff(SampleRate, 6000.0f);
				PadLp[i].SetCutoff(SampleRate, 2000.0f);
				DcBlock[i].SetCutoff(SampleRate, 22.0f);
			}
			HumNoise.Seed(Seed * 5u + 1u);
			ScrapeNoise.Seed(Seed * 7u + 2u);
			HissNoise.Seed(Seed * 11u + 5u);
			ScrapeRough.SetCutoff(SampleRate, 70.0f);
			GrindRough.SetCutoff(SampleRate, 45.0f);
			GrindNoise[0].Seed(0x51ED270Bu);
			GrindNoise[1].Seed(0x2545F491u);
			SurgeRoil.SetCutoff(SampleRate, 3.5f);
			GlideNoise.Seed(Seed * 13u + 9u);
			HumLp.SetCutoff(SampleRate, 1400.0f);
			ChargeNoise.Seed(Seed * 19u + 11u);
			SkidNoise.Seed(Seed * 23u + 13u);
			SkidRough.SetCutoff(SampleRate, 40.0f);
			SkidBand.Set(SampleRate, 1900.0f, 1.0f);
			SkidHiss.Set(SampleRate, 4600.0f, 0.8f);
			SeqRandom.Seed(Seed * 29u + 17u);
			UiRandom.Seed(Seed * 43u + 29u);
			PlaceRandom.Seed(Seed * 47u + 31u);
			for (int32_t i = 0; i < 2; ++i)
			{
				WindNoise[i].Seed(Seed * 53u + 37u * static_cast<uint32_t>(i + 1));
				CleanNoise[i].Seed(Seed * 59u + 41u * static_cast<uint32_t>(i + 1));
				CleanLp[i].SetCutoff(SampleRate, 620.0f);
				CleanAir[i].SetCutoff(SampleRate, 5200.0f);
				WindBand[i].Reset();
				WindHigh[i].Reset();
			}
			WorkNoise.Seed(Seed * 61u + 43u);
			WorkBand.Set(SampleRate, 260.0f, 0.5f);
			Whistle.Reset();
			DataWord = 0x8A25u;
			DataPitch = 0x5C31u;
			Hat.Random.Seed(Seed * 37u + 19u);
			Hat.bHigh = true;
			Hat.Filter.Set(SampleRate, 7200.0f, 1.2f);
			Snare.Random.Seed(Seed * 41u + 23u);
			Snare.bHigh = false;
			Snare.Filter.Set(SampleRate, 2100.0f, 0.7f);
			BassAttack = SlewCoef(0.002f, 1.0f / SampleRate);
			BassRelease = SlewCoef(0.012f, 1.0f / SampleRate);

			NextClank = Random.Range(5.0f, 9.0f);
			NextGroan = Random.Range(7.0f, 12.0f);
			NextDrip = Random.Range(2.5f, 5.0f);
			NextBell = Random.Range(3.5f, 5.5f);
			NextPump = 2.0f;
			ChordTimer = Random.Range(ChordMin, ChordMax);
			SetChord(0);
			for (int32_t v = 0; v < PadVoices; ++v)
			{
				FPadVoice& Voice = Pad[v];
				Voice.SwellPhase = Random.Unipolar();
				Voice.SwellRate = 1.0f / Random.Range(9.0f, 17.0f);
				Voice.Beat = Random.Range(0.45f, 1.1f);
				for (int32_t h = 0; h < PadHarmonics; ++h)
				{
					Voice.HarmPhase[h] = Random.Unipolar();
					Voice.HarmRate[h] = 1.0f / Random.Range(6.0f, 19.0f);
				}
				for (int32_t k = 0; k < 2; ++k)
				{
					Voice.Phase[k][0] = Random.Unipolar();
					Voice.Phase[k][1] = Random.Unipolar();
				}
			}
			ControlCountdown = 0;
			MasterFade = 0.0f;
			PendingIntro = 0.7f;
		}

		void SetParams(const FParams& InParams) { Params = InParams; }

		// ---- cues ----

		void Trigger(const FEvent& Event)
		{
			// The hub is always in the warm light: its music is major, so its cues are too.
			const bool bAmber = Params.Amber > 0.5f || Params.Hub > 0.5f;
			switch (Event.Cue)
			{
			case ECue::Jump:
			case ECue::WallJump:
			{
				const bool bWall = Event.Cue == ECue::WallJump;
				// A small rising chirp: mostly a puff of air with a tone inside it, the fifth rising an
				// octave (A4 to A5); off a wall it starts on the root above (D5).
				FSweepSpec Chirp;
				Chirp.Tone = 0.115f;
				Chirp.ToneEdge = 0.12f;
				Chirp.ToneRatio = 0.4f;
				Chirp.F0 = MidiToHz(bWall ? 74.0f : 69.0f) * 2.5f;
				Chirp.F1 = Chirp.F0 * 2.0f;
				Chirp.Time = 0.085f;
				Chirp.Curve = 0.8f;
				Chirp.Noise = 0.2f;
				Chirp.Q = 1.3f;
				Chirp.Attack = 0.005f;
				Chirp.Hold = 0.025f;
				Chirp.Decay = 0.14f;
				Chirp.Send = 0.22f;
				Chirp.Echo = 0.1f;
				Play(Chirp);
				if (bWall)
				{
					FSweepSpec Kick;
					Kick.Noise = 0.3f;
					Kick.F0 = 2600.0f;
					Kick.F1 = 1500.0f;
					Kick.Time = 0.02f;
					Kick.Q = 2.5f;
					Kick.Attack = 0.001f;
					Kick.Decay = 0.035f;
					Kick.Send = 0.2f;
					Play(Kick);
				}
				break;
			}
			case ECue::Land:
			{
				const float Impact = Clamp01(Event.A);
				FSweepSpec Thud;
				Thud.Tone = 0.13f + 0.25f * Impact;
				Thud.F0 = 150.0f + 30.0f * Impact;
				Thud.F1 = 52.0f;
				Thud.Time = 0.07f;
				Thud.Curve = 0.7f;
				Thud.Noise = 0.08f + 0.2f * Impact;
				Thud.Filter = Filter_Low;
				Thud.Q = 0.7f;
				Thud.ToneRatio = 1.0f;
				Thud.Attack = 0.002f;
				Thud.Hold = 0.01f;
				Thud.Decay = 0.1f + 0.14f * Impact;
				Thud.Send = 0.12f + 0.15f * Impact;
				Play(Thud);
				FSweepSpec Dust;
				Dust.Noise = 0.05f + 0.12f * Impact;
				Dust.F0 = 1800.0f;
				Dust.F1 = 700.0f;
				Dust.Time = 0.08f;
				Dust.Q = 0.8f;
				Dust.Attack = 0.002f;
				Dust.Decay = 0.09f;
				Dust.Send = 0.2f;
				Play(Dust);
				break;
			}
			case ECue::DashStart:
			{
				const float DirX = Clamp(Event.A, -1.0f, 1.0f);
				const float DirZ = Clamp(Event.B, -1.0f, 1.0f);
				// The body: air torn open, sweeping up (down on a downward dash) and off to the side it goes.
				FSweepSpec Whoosh;
				Whoosh.Noise = 0.62f;
				Whoosh.F0 = DirZ < -0.3f ? 5200.0f : 520.0f;
				Whoosh.F1 = DirZ < -0.3f ? 600.0f : 7400.0f;
				Whoosh.Time = 0.17f;
				Whoosh.Curve = 0.75f;
				Whoosh.Q = 2.0f;
				Whoosh.Attack = 0.005f;
				Whoosh.Hold = 0.08f;
				Whoosh.Decay = 0.22f;
				Whoosh.Pan0 = -0.15f * DirX;
				Whoosh.Pan1 = 0.75f * DirX;
				Whoosh.Send = 0.32f;
				Whoosh.Echo = 0.4f;
				Play(Whoosh);
				// The snap of light at the start.
				FSweepSpec Snap;
				Snap.Noise = 0.45f;
				Snap.Filter = Filter_High;
				Snap.F0 = 5200.0f;
				Snap.F1 = 3000.0f;
				Snap.Time = 0.03f;
				Snap.Q = 0.9f;
				Snap.Tone = 0.17f;
				Snap.ToneRatio = 0.5f;
				Snap.ToneEdge = 0.6f;
				Snap.Fm = 0.35f;
				Snap.Attack = 0.0008f;
				Snap.Decay = 0.05f;
				Snap.Send = 0.25f;
				Snap.Echo = 0.3f;
				Play(Snap);
				// Weight.
				FSweepSpec Punch;
				Punch.Tone = 0.42f;
				Punch.F0 = 118.0f;
				Punch.F1 = 44.0f;
				Punch.Time = 0.09f;
				Punch.Curve = 0.6f;
				Punch.Attack = 0.002f;
				Punch.Hold = 0.015f;
				Punch.Decay = 0.12f;
				Punch.Send = 0.1f;
				Play(Punch);
				// The beam itself: three glints of the scale racing up an octave.
				static const float Glints[3] = { 24.0f, 31.0f, 0.0f };
				for (int32_t i = 0; i < 3; ++i)
				{
					FBellSpec Glint;
					Glint.Freq = MidiToHz(RootMidi + (i < 2 ? Glints[i] : 36.0f + ScaleSemis(bAmber, 2)));
					Glint.Amp = 0.075f - 0.012f * static_cast<float>(i);
					Glint.Decay = 0.55f;
					Glint.Attack = 0.004f;
					Glint.GlideFrom = DirZ < -0.3f ? 1.9f : 0.5f;
					Glint.GlideTime = 0.11f + 0.02f * static_cast<float>(i);
					Glint.Timbre = Timbre_Pure;
					Glint.Pan = 0.6f * DirX + Random.Range(-0.2f, 0.2f);
					Glint.Send = 0.55f;
					Glint.Echo = 0.45f;
					Play(Glint, 0.012f * static_cast<float>(i));
				}
				break;
			}
			case ECue::DashEnd:
			{
				FSweepSpec Puff;
				Puff.Noise = 0.1f;
				Puff.F0 = 2600.0f;
				Puff.F1 = 600.0f;
				Puff.Time = 0.14f;
				Puff.Q = 1.0f;
				Puff.Attack = 0.01f;
				Puff.Decay = 0.16f;
				Puff.Send = 0.3f;
				Play(Puff);
				break;
			}
			case ECue::DashRefill:
			{
				FBellSpec Ping;
				Ping.Freq = MidiToHz(RootMidi + 31.0f);   // A6
				Ping.Amp = 0.045f;
				Ping.Decay = 0.28f;
				Ping.Timbre = Timbre_Glass;
				Ping.Send = 0.35f;
				Play(Ping);
				break;
			}
			case ECue::Switch:
			{
				const bool bToAmber = Event.A > 0.5f;
				// A relay: contact, bounce, body.
				FSweepSpec Click;
				Click.Noise = 0.5f;
				Click.F0 = bToAmber ? 1700.0f : 2500.0f;
				Click.F1 = Click.F0 * 0.8f;
				Click.Time = 0.01f;
				Click.Q = 4.0f;
				Click.Attack = 0.0006f;
				Click.Decay = 0.022f;
				Click.Send = 0.2f;
				Click.Echo = 0.15f;
				Play(Click);
				Click.Noise = 0.25f;
				Click.F0 *= 1.35f;
				Click.F1 *= 1.35f;
				Play(Click, 0.027f);
				FSweepSpec Body;
				Body.Tone = 0.2f;
				Body.F0 = bToAmber ? 150.0f : 210.0f;
				Body.F1 = Body.F0 * 0.7f;
				Body.Time = 0.03f;
				Body.Attack = 0.001f;
				Body.Decay = 0.06f;
				Body.Send = 0.1f;
				Play(Body);
				// Tuned: cyan steps up a fifth and rings like glass, amber steps down a fifth and rings warm.
				FBellSpec Tone;
				Tone.Timbre = bToAmber ? Timbre_Warm : Timbre_Glass;
				Tone.Amp = 0.13f;
				Tone.Decay = bToAmber ? 0.75f : 0.6f;
				Tone.Attack = bToAmber ? 0.006f : 0.002f;
				Tone.Send = 0.4f;
				Tone.Echo = 0.2f;
				Tone.Freq = MidiToHz(RootMidi + (bToAmber ? 19.0f : 12.0f));     // A5 or D5
				Play(Tone, 0.004f);
				Tone.Freq = MidiToHz(RootMidi + (bToAmber ? 12.0f : 19.0f));     // D5 or A5
				Tone.Amp = 0.15f;
				Play(Tone, 0.055f);
				break;
			}
			case ECue::Mote:
			{
				// Up the scale with every mote in a row, an octave of sparkle on top.
				const int32_t Step = static_cast<int32_t>(Clamp(Event.A, 0.0f, 14.0f));
				const float Note = RootMidi + 12.0f + ScaleSemis(bAmber, Step);
				FBellSpec Bell;
				Bell.Freq = MidiToHz(Note);
				Bell.Amp = 0.15f;
				Bell.Decay = 1.0f;
				Bell.Timbre = Timbre_Glass;
				Bell.Pan = Random.Range(-0.25f, 0.25f);
				Bell.Send = 0.45f;
				Bell.Echo = 0.25f;
				Play(Bell);
				Bell.Timbre = Timbre_Pure;
				Bell.Decay = 0.45f;
				Bell.Freq = MidiToHz(Note + 12.0f);
				Bell.Amp = 0.05f;
				Bell.Pan = Random.Range(-0.6f, 0.6f);
				Play(Bell, 0.06f);
				Bell.Freq = MidiToHz(Note + 19.0f);
				Bell.Amp = 0.035f;
				Bell.Pan = Random.Range(-0.6f, 0.6f);
				Play(Bell, 0.125f);
				break;
			}
			case ECue::Crystal:
			{
				FBellSpec Glass;
				Glass.Freq = MidiToHz(RootMidi + 31.0f);
				Glass.Amp = 0.13f;
				Glass.Decay = 0.8f;
				Glass.Timbre = Timbre_Crystal;
				Glass.Send = 0.5f;
				Glass.Echo = 0.35f;
				Play(Glass);
				Glass.Freq *= 1.26f;
				Glass.Amp = 0.07f;
				Glass.Pan = 0.4f;
				Play(Glass, 0.012f);
				FSweepSpec Burst;
				Burst.Noise = 0.3f;
				Burst.Filter = Filter_High;
				Burst.F0 = 6500.0f;
				Burst.F1 = 9000.0f;
				Burst.Time = 0.05f;
				Burst.Q = 0.8f;
				Burst.Attack = 0.001f;
				Burst.Decay = 0.09f;
				Burst.Send = 0.4f;
				Burst.Echo = 0.3f;
				Play(Burst);
				// The dash coming back: three quick steps up.
				for (int32_t i = 0; i < 3; ++i)
				{
					FBellSpec Up;
					Up.Freq = MidiToHz(RootMidi + 12.0f + ScaleSemis(bAmber, 3 + i * 2));
					Up.Amp = 0.07f;
					Up.Decay = 0.5f;
					Up.Timbre = Timbre_Pure;
					Up.Pan = -0.4f + 0.4f * static_cast<float>(i);
					Up.Send = 0.5f;
					Up.Echo = 0.3f;
					Play(Up, 0.06f + 0.055f * static_cast<float>(i));
				}
				break;
			}
			case ECue::Checkpoint:
			{
				// A warm chord swelling up from the floor, and a shimmer climbing out of it.
				FSwellSpec Chord;
				static const float Notes[6] = { -24.0f, -17.0f, -12.0f, -5.0f, 0.0f, 14.0f };
				Chord.Count = 7;
				for (int32_t i = 0; i < 6; ++i)
				{
					Chord.Freq[i] = MidiToHz(RootMidi + Notes[i]);
				}
				Chord.Freq[6] = MidiToHz(RootMidi + ScaleSemis(bAmber, 2));
				Chord.Amp = 0.034f;
				Chord.Attack = 0.75f;
				Chord.Hold = 0.7f;
				Chord.Release = 3.4f;
				Chord.Bright = 0.5f;
				Chord.Send = 0.7f;
				Play(Chord);
				for (int32_t i = 0; i < 7; ++i)
				{
					FBellSpec Shimmer;
					Shimmer.Freq = MidiToHz(RootMidi + 24.0f + ScaleSemis(bAmber, i));
					Shimmer.Amp = 0.055f - 0.004f * static_cast<float>(i);
					Shimmer.Decay = 1.3f;
					Shimmer.Timbre = Timbre_Glass;
					Shimmer.Pan = Random.Range(-0.7f, 0.7f);
					Shimmer.Send = 0.7f;
					Shimmer.Echo = 0.3f;
					Shimmer.Bus = Bus_Music;
					Play(Shimmer, 0.3f + 0.085f * static_cast<float>(i));
				}
				PadLift = 1.0f;
				break;
			}
			case ECue::Die:
			{
				// The bulb breaks...
				FSweepSpec Shatter;
				Shatter.Noise = 0.4f;
				Shatter.F0 = 4200.0f;
				Shatter.F1 = 1300.0f;
				Shatter.Time = 0.1f;
				Shatter.Q = 0.7f;
				Shatter.Attack = 0.0008f;
				Shatter.Hold = 0.01f;
				Shatter.Decay = 0.2f;
				Shatter.Send = 0.4f;
				Shatter.Echo = 0.4f;
				Play(Shatter);
				for (int32_t i = 0; i < 7; ++i)
				{
					FBellSpec Shard;
					Shard.Freq = Random.Range(1900.0f, 5600.0f);
					Shard.Amp = Random.Range(0.035f, 0.08f);
					Shard.Decay = Random.Range(0.12f, 0.4f);
					Shard.Timbre = Timbre_Crystal;
					Shard.Pan = Random.Range(-0.9f, 0.9f);
					Shard.Send = 0.5f;
					Shard.Echo = 0.3f;
					Play(Shard, Random.Range(0.0f, 0.26f) * Random.Unipolar());
				}
				// ...and the light runs out.
				FSweepSpec Fall;
				Fall.Tone = 0.15f;
				Fall.ToneEdge = 0.2f;
				Fall.Fm = 0.03f;
				Fall.F0 = MidiToHz(RootMidi);
				Fall.F1 = 55.0f;
				Fall.Time = 0.5f;
				Fall.Curve = 0.8f;
				Fall.Attack = 0.004f;
				Fall.Hold = 0.2f;
				Fall.Decay = 0.5f;
				Fall.Send = 0.4f;
				Fall.Echo = 0.25f;
				Play(Fall);
				FSweepSpec Drop;
				Drop.Tone = 0.27f;
				Drop.F0 = 95.0f;
				Drop.F1 = 38.0f;
				Drop.Time = 0.16f;
				Drop.Attack = 0.002f;
				Drop.Hold = 0.03f;
				Drop.Decay = 0.25f;
				Drop.Send = 0.2f;
				Play(Drop);
				break;
			}
			case ECue::Respawn:
			{
				// Re-forming: a quick rise that lands on an open fifth.
				FSweepSpec Rise;
				Rise.Tone = 0.1f;
				Rise.ToneEdge = 0.3f;
				Rise.F0 = MidiToHz(RootMidi - 12.0f);
				Rise.F1 = MidiToHz(RootMidi + 12.0f);
				Rise.Time = 0.26f;
				Rise.Curve = 1.3f;
				Rise.Noise = 0.16f;
				Rise.ToneRatio = 1.0f;
				Rise.Q = 1.4f;
				Rise.Attack = 0.2f;
				Rise.Hold = 0.05f;
				Rise.Decay = 0.12f;
				Rise.Send = 0.3f;
				Play(Rise);
				FSweepSpec Air;
				Air.Noise = 0.14f;
				Air.F0 = 700.0f;
				Air.F1 = 6200.0f;
				Air.Time = 0.26f;
				Air.Curve = 1.2f;
				Air.Q = 1.6f;
				Air.Attack = 0.22f;
				Air.Decay = 0.1f;
				Air.Send = 0.35f;
				Play(Air);
				FBellSpec Bloom;
				Bloom.Timbre = bAmber ? Timbre_Warm : Timbre_Glass;
				Bloom.Decay = 0.9f;
				Bloom.Send = 0.5f;
				Bloom.Echo = 0.2f;
				Bloom.Freq = MidiToHz(RootMidi + 12.0f);
				Bloom.Amp = 0.11f;
				Play(Bloom, 0.25f);
				Bloom.Freq = MidiToHz(RootMidi + 19.0f);
				Bloom.Amp = 0.08f;
				Play(Bloom, 0.27f);
				break;
			}
			case ECue::LampWoke:
			{
				for (FLamp& Lamp : Lamps)
				{
					if (!Lamp.bActive)
					{
						Lamp.Start(Event.A, Event.B, SampleRate, Random.State ^ 0x51ED270Bu);
						Random.Bipolar();
						break;
					}
				}
				break;
			}
			case ECue::Finish:
			{
				// Suspended, then home: the fourth falls to the major third whatever the light's color.
				FSwellSpec Ask;
				static const float AskNotes[5] = { -24.0f, -17.0f, -12.0f, -5.0f, 5.0f };
				Ask.Count = 5;
				for (int32_t i = 0; i < 5; ++i)
				{
					Ask.Freq[i] = MidiToHz(RootMidi + AskNotes[i]);
				}
				Ask.Amp = 0.045f;
				Ask.Attack = 0.35f;
				Ask.Hold = 0.75f;
				Ask.Release = 1.6f;
				Ask.Bright = 0.6f;
				Ask.Send = 0.7f;
				Play(Ask);
				PendingHome = 1.05f;
				break;
			}
			case ECue::EnemyKilled:
			{
				// The reward: a crack of light, a punch, the shell ringing apart, and a bright three-note
				// zing that climbs the scale with every kill in the chain.
				const int32_t Step = static_cast<int32_t>(Clamp(Event.A - 1.0f, 0.0f, 9.0f));
				// In a swarm, kills come several a second: then each one is lighter (no shell, a softer punch).
				const bool bCrowded = SinceKill < 0.18f;
				SinceKill = 0.0f;
				FSweepSpec Crack;
				Crack.Noise = bCrowded ? 0.36f : 0.5f;
				Crack.F0 = 1500.0f;
				Crack.F1 = 6200.0f;
				Crack.Time = 0.06f;
				Crack.Curve = 0.7f;
				Crack.Q = 1.0f;
				Crack.Attack = 0.001f;
				Crack.Hold = 0.02f;
				Crack.Decay = 0.15f;
				Crack.Send = 0.3f;
				Crack.Echo = 0.35f;
				Play(Crack);
				FSweepSpec Punch;
				Punch.Tone = bCrowded ? 0.24f : 0.42f;
				Punch.ToneEdge = 0.25f;
				Punch.F0 = 210.0f;
				Punch.F1 = 62.0f;
				Punch.Time = 0.075f;
				Punch.Curve = 0.6f;
				Punch.Attack = 0.0015f;
				Punch.Hold = 0.018f;
				Punch.Decay = 0.14f;
				Punch.Send = 0.12f;
				Play(Punch);
				for (int32_t i = 0; i < (bCrowded ? 1 : 4); ++i)
				{
					FBellSpec Shard;
					Shard.Timbre = Timbre_Plate;
					Shard.Freq = Random.Range(520.0f, 1500.0f);
					Shard.Amp = Random.Range(0.035f, 0.06f);
					Shard.Decay = Random.Range(0.14f, 0.34f);
					Shard.Attack = 0.001f;
					Shard.Pan = Random.Range(-0.8f, 0.8f);
					Shard.Send = 0.45f;
					Shard.Echo = 0.3f;
					Play(Shard, i == 0 ? 0.0f : Random.Range(0.01f, 0.1f));
				}
				for (int32_t i = 0; i < (bCrowded ? 1 : 3); ++i)
				{
					FBellSpec Fleck;
					Fleck.Timbre = Timbre_Crystal;
					Fleck.Freq = Random.Range(2100.0f, 4300.0f);
					Fleck.Amp = Random.Range(0.03f, 0.05f);
					Fleck.Decay = Random.Range(0.1f, 0.26f);
					Fleck.Attack = 0.001f;
					Fleck.Pan = Random.Range(-0.9f, 0.9f);
					Fleck.Send = 0.5f;
					Fleck.Echo = 0.3f;
					Play(Fleck, Random.Range(0.0f, 0.07f));
				}
				for (int32_t i = 0; i < 3; ++i)
				{
					FBellSpec Zing;
					Zing.Timbre = i < 2 ? Timbre_Glass : Timbre_Pure;
					Zing.Freq = MidiToHz(RootMidi + 12.0f + ScaleSemis(bAmber, Step + 2 * i));
					Zing.Amp = (0.15f - 0.035f * static_cast<float>(i)) * (bCrowded ? 0.7f : 1.0f);
					Zing.Decay = 0.75f - 0.1f * static_cast<float>(i);
					Zing.Attack = 0.002f;
					Zing.GlideFrom = 0.75f;
					Zing.GlideTime = 0.035f;
					Zing.Pan = -0.3f + 0.3f * static_cast<float>(i);
					Zing.Send = 0.5f;
					Zing.Echo = 0.35f;
					Play(Zing, 0.042f * static_cast<float>(i));
				}
				break;
			}
			case ECue::Stomp:
			{
				// Off a metal head: the dent, the shell ringing as it springs back, and a chirp up.
				FSweepSpec Thunk;
				Thunk.Tone = 0.2f;
				Thunk.ToneEdge = 0.3f;
				Thunk.F0 = 185.0f;
				Thunk.F1 = 78.0f;
				Thunk.Time = 0.06f;
				Thunk.Curve = 0.7f;
				Thunk.Noise = 0.22f;
				Thunk.Q = 1.4f;
				Thunk.ToneRatio = 1.0f;
				Thunk.Attack = 0.0015f;
				Thunk.Hold = 0.012f;
				Thunk.Decay = 0.11f;
				Thunk.Send = 0.15f;
				Play(Thunk);
				FBellSpec Shell;
				Shell.Timbre = Timbre_Plate;
				Shell.Freq = MidiToHz(RootMidi);            // D4
				Shell.Amp = 0.085f;
				Shell.Decay = 0.3f;
				Shell.Attack = 0.001f;
				Shell.GlideFrom = 0.8f;
				Shell.GlideTime = 0.07f;
				Shell.Send = 0.3f;
				Shell.Echo = 0.15f;
				Play(Shell);
				FSweepSpec Chirp;
				Chirp.Tone = 0.11f;
				Chirp.ToneEdge = 0.15f;
				Chirp.F0 = MidiToHz(RootMidi + 12.0f);
				Chirp.F1 = MidiToHz(RootMidi + 24.0f);
				Chirp.Time = 0.07f;
				Chirp.Curve = 0.8f;
				Chirp.Attack = 0.004f;
				Chirp.Hold = 0.03f;
				Chirp.Decay = 0.12f;
				Chirp.Send = 0.3f;
				Chirp.Echo = 0.15f;
				Play(Chirp, 0.03f);
				break;
			}
			case ECue::PadBounce:
			{
				// A big spring letting go: a thump whose pitch climbs, the coil ringing after it, air.
				FSweepSpec Thump;
				Thump.Tone = 0.27f;
				Thump.ToneEdge = 0.5f;
				Thump.F0 = 73.4f;
				Thump.F1 = 293.7f;
				Thump.Time = 0.12f;
				Thump.Curve = 0.6f;
				Thump.Attack = 0.002f;
				Thump.Hold = 0.06f;
				Thump.Decay = 0.16f;
				Thump.Send = 0.15f;
				Play(Thump);
				FSweepSpec Knock;
				Knock.Noise = 0.3f;
				Knock.F0 = 1300.0f;
				Knock.F1 = 700.0f;
				Knock.Time = 0.02f;
				Knock.Q = 1.6f;
				Knock.Attack = 0.001f;
				Knock.Decay = 0.04f;
				Knock.Send = 0.2f;
				Play(Knock);
				FBellSpec Coil;
				Coil.Timbre = Timbre_Plate;
				Coil.Freq = MidiToHz(RootMidi - 5.0f);      // A3
				Coil.Amp = 0.13f;
				Coil.Decay = 0.6f;
				Coil.Attack = 0.002f;
				Coil.GlideFrom = 0.6f;
				Coil.GlideTime = 0.16f;
				Coil.Send = 0.4f;
				Coil.Echo = 0.2f;
				Play(Coil);
				FBellSpec Rise;
				Rise.Timbre = Timbre_Warm;
				Rise.Freq = MidiToHz(RootMidi + 12.0f);     // up an octave to D5
				Rise.Amp = 0.16f;
				Rise.Decay = 0.55f;
				Rise.Attack = 0.006f;
				Rise.GlideFrom = 0.5f;
				Rise.GlideTime = 0.15f;
				Rise.Send = 0.45f;
				Rise.Echo = 0.25f;
				Play(Rise);
				FSweepSpec Air;
				Air.Noise = 0.22f;
				Air.F0 = 500.0f;
				Air.F1 = 3200.0f;
				Air.Time = 0.2f;
				Air.Curve = 0.8f;
				Air.Q = 1.4f;
				Air.Attack = 0.02f;
				Air.Hold = 0.06f;
				Air.Decay = 0.22f;
				Air.Send = 0.35f;
				Air.Echo = 0.2f;
				Play(Air);
				break;
			}
			case ECue::TurretCyan:
			case ECue::TurretAmber:
			{
				// A charged bolt let go: a pitch falling two octaves onto a note of its color, cyan high
				// and glassy (A6 to A4), amber lower and rounder (D6 to D4).
				const bool bBolt = Event.Cue == ECue::TurretAmber;
				const float Near = Clamp01(Event.B);
				const float Level = Lerp(0.3f, 1.0f, Near);
				const float Pan = 0.8f * Clamp(Event.A, -1.0f, 1.0f);
				const float End = MidiToHz(RootMidi + (bBolt ? 0.0f : 7.0f));
				FSweepSpec Pew;
				Pew.Tone = 0.17f * Level;
				Pew.ToneEdge = bBolt ? 0.7f : 0.3f;
				Pew.Fm = 0.015f;
				Pew.F0 = End * 4.0f;
				Pew.F1 = End;
				Pew.Time = bBolt ? 0.13f : 0.1f;
				Pew.Curve = 0.55f;
				Pew.Attack = 0.003f;
				Pew.Hold = 0.03f;
				Pew.Decay = bBolt ? 0.16f : 0.13f;
				Pew.Pan0 = Pew.Pan1 = Pan;
				Pew.Send = Lerp(0.6f, 0.25f, Near);
				Pew.Echo = 0.3f;
				Play(Pew);
				FSweepSpec Zap;
				Zap.Noise = 0.2f * Level;
				Zap.F0 = bBolt ? 2600.0f : 4200.0f;
				Zap.F1 = bBolt ? 900.0f : 1500.0f;
				Zap.Time = 0.06f;
				Zap.Q = 1.8f;
				Zap.Attack = 0.001f;
				Zap.Decay = 0.07f;
				Zap.Pan0 = Zap.Pan1 = Pan;
				Zap.Send = Pew.Send;
				Zap.Echo = 0.3f;
				Play(Zap);
				FBellSpec Ring;
				Ring.Timbre = bBolt ? Timbre_Warm : Timbre_Glass;
				Ring.Freq = End * 2.0f;
				Ring.Amp = 0.05f * Level;
				Ring.Decay = 0.35f;
				Ring.Attack = 0.004f;
				Ring.Pan = Pan;
				Ring.Send = 0.6f;
				Ring.Echo = 0.3f;
				Play(Ring, 0.02f);
				break;
			}
			case ECue::BoltAbsorbed:
			{
				// Swallowed: a round gulp upwards, then the third and the octave ringing warm.
				FSweepSpec Gulp;
				Gulp.Tone = 0.2f;
				Gulp.ToneEdge = 0.35f;
				Gulp.F0 = MidiToHz(RootMidi - 12.0f);
				Gulp.F1 = MidiToHz(RootMidi + 7.0f);
				Gulp.Time = 0.1f;
				Gulp.Curve = 1.4f;
				Gulp.Noise = 0.12f;
				Gulp.Q = 2.5f;
				Gulp.ToneRatio = 1.0f;
				Gulp.Attack = 0.012f;
				Gulp.Hold = 0.07f;
				Gulp.Decay = 0.09f;
				Gulp.Send = 0.25f;
				Play(Gulp);
				FBellSpec Chime;
				Chime.Timbre = Timbre_Warm;
				Chime.Attack = 0.006f;
				Chime.Decay = 0.9f;
				Chime.Send = 0.5f;
				Chime.Echo = 0.25f;
				Chime.Freq = MidiToHz(RootMidi + 12.0f + ScaleSemis(bAmber, 2));    // F5 or F#5
				Chime.Amp = 0.11f;
				Chime.Pan = -0.2f;
				Play(Chime, 0.085f);
				Chime.Freq = MidiToHz(RootMidi + 24.0f);                            // D6
				Chime.Amp = 0.1f;
				Chime.Pan = 0.2f;
				Play(Chime, 0.17f);
				break;
			}
			case ECue::SocketLit:
			{
				// A lamp catching: the starter's tick and one clear bell on the fifth, which hangs.
				// The last one of a group brings it home: the full chord of D, strummed upwards.
				const bool bComplete = Event.A > 0.5f;
				FSweepSpec Starter;
				Starter.Noise = 0.3f;
				Starter.F0 = 3200.0f;
				Starter.F1 = 2200.0f;
				Starter.Time = 0.012f;
				Starter.Q = 3.0f;
				Starter.Attack = 0.0008f;
				Starter.Decay = 0.025f;
				Starter.Send = 0.25f;
				Starter.Echo = 0.15f;
				Play(Starter);
				FBellSpec Bell;
				Bell.Timbre = Timbre_Glass;
				Bell.Freq = MidiToHz(RootMidi + 19.0f);     // A5
				Bell.Amp = 0.18f;
				Bell.Decay = 1.3f;
				Bell.Attack = 0.002f;
				Bell.Send = 0.55f;
				Bell.Echo = 0.3f;
				Play(Bell, 0.006f);
				Bell.Timbre = Timbre_Pure;
				Bell.Freq = MidiToHz(RootMidi + 31.0f);     // A6
				Bell.Amp = 0.04f;
				Bell.Decay = 0.6f;
				Bell.Pan = 0.3f;
				Play(Bell, 0.05f);
				if (bComplete)
				{
					const float Third = ScaleSemis(bAmber, 2);
					const float Notes[6] = { -12.0f, 0.0f, 7.0f, 12.0f, 12.0f + Third, 24.0f };
					for (int32_t i = 0; i < 6; ++i)
					{
						FBellSpec Home;
						Home.Timbre = i < 2 ? Timbre_Warm : Timbre_Glass;
						Home.Freq = MidiToHz(RootMidi + Notes[i]);
						Home.Amp = i < 2 ? 0.07f : 0.06f;
						Home.Decay = 2.0f;
						Home.Attack = 0.004f;
						Home.Pan = -0.5f + 0.2f * static_cast<float>(i);
						Home.Send = 0.7f;
						Home.Echo = 0.3f;
						Play(Home, 0.16f + 0.05f * static_cast<float>(i));
					}
					FSwellSpec Chord;
					Chord.Count = 4;
					Chord.Freq[0] = MidiToHz(RootMidi - 24.0f);
					Chord.Freq[1] = MidiToHz(RootMidi - 12.0f);
					Chord.Freq[2] = MidiToHz(RootMidi - 5.0f);
					Chord.Freq[3] = MidiToHz(RootMidi + Third);
					Chord.Amp = 0.026f;
					Chord.Attack = 0.3f;
					Chord.Hold = 0.4f;
					Chord.Release = 2.2f;
					Chord.Bright = 0.5f;
					Chord.Send = 0.7f;
					Play(Chord);
				}
				break;
			}
			case ECue::SocketLost:
			{
				// The lamp gives up: the fifth sags to the second, and the power runs down.
				FBellSpec Sag;
				Sag.Timbre = Timbre_Warm;
				Sag.Attack = 0.005f;
				Sag.Send = 0.4f;
				Sag.Echo = 0.2f;
				Sag.Freq = MidiToHz(RootMidi + 19.0f);      // A5
				Sag.Amp = 0.085f;
				Sag.Decay = 0.3f;
				Play(Sag);
				Sag.Freq = MidiToHz(RootMidi + 14.0f);      // E5, drooping
				Sag.Amp = 0.095f;
				Sag.Decay = 0.6f;
				Sag.GlideFrom = 1.12f;
				Sag.GlideTime = 0.25f;
				Play(Sag, 0.13f);
				FSweepSpec Down;
				Down.Tone = 0.07f;
				Down.ToneEdge = 0.5f;
				Down.F0 = 420.0f;
				Down.F1 = 130.0f;
				Down.Time = 0.32f;
				Down.Curve = 0.8f;
				Down.Attack = 0.01f;
				Down.Hold = 0.12f;
				Down.Decay = 0.3f;
				Down.Send = 0.3f;
				Play(Down, 0.02f);
				break;
			}
			case ECue::DoorOpened:
			{
				// A blast door: the motor straining, slabs of steel dragging over each other, the
				// ratchet counting it up, and the stop it slams into after 1.2 seconds.
				const float Near = Clamp01(Event.B);
				const float Level = Lerp(0.4f, 1.0f, Near);
				const float Pan = 0.7f * Clamp(Event.A, -1.0f, 1.0f);
				FSweepSpec Motor;
				Motor.Tone = 0.1f * Level;
				Motor.ToneEdge = 1.0f;
				Motor.Fm = 0.1f;
				Motor.F0 = 130.0f;
				Motor.F1 = 185.0f;
				Motor.Time = 1.1f;
				Motor.Curve = 0.6f;
				Motor.Noise = 0.22f * Level;
				Motor.Filter = Filter_Low;
				Motor.Q = 0.9f;
				Motor.ToneRatio = 0.5f;
				Motor.Attack = 0.09f;
				Motor.Hold = 1.02f;
				Motor.Decay = 0.16f;
				Motor.Pan0 = Motor.Pan1 = Pan;
				Motor.Send = 0.2f;
				Play(Motor);
				FSweepSpec Drag;
				Drag.Noise = 0.42f * Level;
				Drag.F0 = 460.0f;
				Drag.F1 = 760.0f;
				Drag.Time = 1.1f;
				Drag.Q = 3.5f;
				Drag.Tone = 0.05f * Level;
				Drag.ToneRatio = 0.5f;
				Drag.ToneEdge = 1.0f;
				Drag.Fm = 0.3f;
				Drag.Attack = 0.12f;
				Drag.Hold = 0.96f;
				Drag.Decay = 0.2f;
				Drag.Pan0 = Drag.Pan1 = Pan;
				Drag.Send = 0.35f;
				Drag.Echo = 0.2f;
				Play(Drag);
				for (int32_t i = 0; i < 8; ++i)
				{
					FSweepSpec Ratchet;
					Ratchet.Noise = 0.5f * Level;
					Ratchet.F0 = 1050.0f + 40.0f * static_cast<float>(i);
					Ratchet.F1 = 700.0f;
					Ratchet.Time = 0.02f;
					Ratchet.Q = 3.0f;
					Ratchet.Attack = 0.001f;
					Ratchet.Decay = 0.045f;
					Ratchet.Pan0 = Ratchet.Pan1 = Pan;
					Ratchet.Send = 0.3f;
					Ratchet.Echo = 0.2f;
					Play(Ratchet, 0.1f + 0.135f * static_cast<float>(i));
				}
				FSweepSpec Clunk;
				Clunk.Tone = 0.3f * Level;
				Clunk.ToneEdge = 0.3f;
				Clunk.F0 = 150.0f;
				Clunk.F1 = 46.0f;
				Clunk.Time = 0.08f;
				Clunk.Curve = 0.7f;
				Clunk.Noise = 0.3f * Level;
				Clunk.Filter = Filter_Low;
				Clunk.Q = 0.8f;
				Clunk.ToneRatio = 1.0f;
				Clunk.Attack = 0.002f;
				Clunk.Hold = 0.02f;
				Clunk.Decay = 0.28f;
				Clunk.Pan0 = Clunk.Pan1 = Pan;
				Clunk.Send = 0.35f;
				Clunk.Echo = 0.3f;
				Play(Clunk, 1.2f);
				FBellSpec Slab;
				Slab.Timbre = Timbre_Plate;
				Slab.Freq = 172.0f;
				Slab.Amp = 0.11f * Level;
				Slab.Decay = 0.7f;
				Slab.Attack = 0.002f;
				Slab.Pan = Pan;
				Slab.Send = 0.7f;
				Slab.Echo = 0.4f;
				Play(Slab, 1.2f);
				break;
			}
			case ECue::Crumble:
			{
				// Brittle stone on old steel: it creaks, cracks through, and the pieces rattle away.
				const float Near = Clamp01(Event.B);
				const float Level = Lerp(0.4f, 1.0f, Near);
				const float Pan = 0.7f * Clamp(Event.A, -1.0f, 1.0f);
				FSweepSpec Creak;
				Creak.Tone = 0.11f * Level;
				Creak.ToneEdge = 0.9f;
				Creak.Fm = 0.22f;
				Creak.F0 = 240.0f;
				Creak.F1 = 430.0f;
				Creak.Time = 0.15f;
				Creak.Curve = 1.6f;
				Creak.Noise = 0.17f * Level;
				Creak.Q = 5.0f;
				Creak.ToneRatio = 1.0f;
				Creak.Attack = 0.03f;
				Creak.Hold = 0.09f;
				Creak.Decay = 0.05f;
				Creak.Pan0 = Creak.Pan1 = Pan;
				Creak.Send = 0.3f;
				Play(Creak);
				FSweepSpec Crack;
				Crack.Noise = 0.5f * Level;
				Crack.F0 = 2100.0f;
				Crack.F1 = 800.0f;
				Crack.Time = 0.04f;
				Crack.Q = 1.2f;
				Crack.Attack = 0.0008f;
				Crack.Hold = 0.006f;
				Crack.Decay = 0.08f;
				Crack.Pan0 = Crack.Pan1 = Pan;
				Crack.Send = 0.35f;
				Crack.Echo = 0.3f;
				Play(Crack, 0.15f);
				FSweepSpec Give;
				Give.Tone = 0.26f * Level;
				Give.F0 = 150.0f;
				Give.F1 = 60.0f;
				Give.Time = 0.07f;
				Give.Attack = 0.002f;
				Give.Hold = 0.01f;
				Give.Decay = 0.12f;
				Give.Pan0 = Give.Pan1 = Pan;
				Give.Send = 0.15f;
				Play(Give, 0.15f);
				FSweepSpec Dust;
				Dust.Noise = 0.15f * Level;
				Dust.F0 = 2600.0f;
				Dust.F1 = 500.0f;
				Dust.Time = 0.5f;
				Dust.Q = 0.8f;
				Dust.Attack = 0.03f;
				Dust.Hold = 0.1f;
				Dust.Decay = 0.5f;
				Dust.Pan0 = Dust.Pan1 = Pan;
				Dust.Send = 0.4f;
				Play(Dust, 0.16f);
				// Debris: knocks coming faster and fainter, falling in pitch as the pieces drop away.
				float When = 0.2f;
				float Gap = 0.085f;
				for (int32_t i = 0; i < 8; ++i)
				{
					const float Fade = 1.0f - 0.09f * static_cast<float>(i);
					FBellSpec Stone;
					Stone.Timbre = Timbre_Plate;
					Stone.Freq = Random.Range(380.0f, 900.0f) * Fade;
					Stone.Amp = Random.Range(0.08f, 0.13f) * Level * Fade;
					Stone.Decay = Random.Range(0.06f, 0.13f);
					Stone.Attack = 0.001f;
					Stone.Pan = Clamp(Pan + Random.Range(-0.35f, 0.35f), -1.0f, 1.0f);
					Stone.Send = 0.35f;
					Stone.Echo = 0.25f;
					Play(Stone, When);
					When += Gap * Random.Range(0.6f, 1.3f);
					Gap *= 0.93f;
				}
				break;
			}
			case ECue::Cell:
			{
				// Power: four notes running up to the octave over a warm chord, and a sparkle on top
				// that sits higher with every cell found.
				const int32_t Found = static_cast<int32_t>(Clamp(Event.A - 1.0f, 0.0f, 5.0f));
				static const int32_t Run[4] = { 0, 2, 3, 5 };     // root, third, fifth, octave
				for (int32_t i = 0; i < 4; ++i)
				{
					FBellSpec Note;
					Note.Timbre = Timbre_Glass;
					Note.Freq = MidiToHz(RootMidi + 12.0f + ScaleSemis(bAmber, Run[i]));
					Note.Amp = 0.105f + 0.012f * static_cast<float>(i);
					Note.Decay = i == 3 ? 1.5f : 0.7f;
					Note.Attack = 0.002f;
					Note.Pan = -0.45f + 0.3f * static_cast<float>(i);
					Note.Send = 0.5f;
					Note.Echo = 0.3f;
					Play(Note, 0.075f * static_cast<float>(i));
					// Each doubled an octave below, round: body for the run.
					Note.Timbre = Timbre_Warm;
					Note.Freq *= 0.5f;
					Note.Amp = 0.07f;
					Note.Decay = 0.6f;
					Play(Note, 0.075f * static_cast<float>(i));
				}
				FBellSpec Sparkle;
				Sparkle.Timbre = Timbre_Pure;
				Sparkle.Freq = MidiToHz(RootMidi + 24.0f + ScaleSemis(bAmber, 3 + Found));
				Sparkle.Amp = 0.055f;
				Sparkle.Decay = 0.8f;
				Sparkle.Pan = 0.5f;
				Sparkle.Send = 0.6f;
				Sparkle.Echo = 0.35f;
				Play(Sparkle, 0.31f);
				FSwellSpec Chord;
				Chord.Count = 4;
				Chord.Freq[0] = MidiToHz(RootMidi - 12.0f);
				Chord.Freq[1] = MidiToHz(RootMidi - 5.0f);
				Chord.Freq[2] = MidiToHz(RootMidi);
				Chord.Freq[3] = MidiToHz(RootMidi + ScaleSemis(bAmber, 2));
				Chord.Amp = 0.03f;
				Chord.Attack = 0.22f;
				Chord.Hold = 0.25f;
				Chord.Release = 1.6f;
				Chord.Bright = 0.6f;
				Chord.Send = 0.6f;
				Play(Chord);
				FSweepSpec Charge;
				Charge.Noise = 0.1f;
				Charge.F0 = 900.0f;
				Charge.F1 = 5200.0f;
				Charge.Time = 0.3f;
				Charge.Curve = 1.2f;
				Charge.Q = 2.0f;
				Charge.Attack = 0.2f;
				Charge.Hold = 0.06f;
				Charge.Decay = 0.15f;
				Charge.Send = 0.4f;
				Charge.Echo = 0.2f;
				Play(Charge);
				break;
			}
			case ECue::SurgeStart:
			{
				// Far below, something vast wakes: a boom from the deep, then a swell that keeps coming,
				// with the note a half step above home leaning on it. The roar itself follows (Grinder).
				FSweepSpec Boom;
				Boom.Tone = 0.28f;
				Boom.ToneEdge = 0.6f;
				Boom.F0 = 110.0f;
				Boom.F1 = 36.7f;
				Boom.Time = 0.22f;
				Boom.Curve = 0.6f;
				Boom.Noise = 0.18f;
				Boom.Filter = Filter_Low;
				Boom.Q = 0.8f;
				Boom.ToneRatio = 1.0f;
				Boom.Attack = 0.004f;
				Boom.Hold = 0.06f;
				Boom.Decay = 0.9f;
				Boom.Send = 0.5f;
				Boom.Echo = 0.3f;
				Play(Boom);
				FBellSpec Girder;
				Girder.Timbre = Timbre_Beam;
				Girder.Freq = MidiToHz(RootMidi - 24.0f);   // D2: its partials ring through the midrange
				Girder.Amp = 0.11f;
				Girder.Decay = 2.4f;
				Girder.Attack = 0.003f;
				Girder.Send = 0.8f;
				Girder.Echo = 0.4f;
				Play(Girder);
				FSweepSpec Swell;
				Swell.Tone = 0.1f;
				Swell.ToneEdge = 1.0f;
				Swell.Fm = 0.06f;
				Swell.F0 = MidiToHz(RootMidi - 36.0f);      // D1 climbing to D2
				Swell.F1 = MidiToHz(RootMidi - 24.0f);
				Swell.Time = 1.7f;
				Swell.Curve = 1.3f;
				Swell.Noise = 0.2f;
				Swell.Filter = Filter_Low;
				Swell.Q = 1.0f;
				Swell.ToneRatio = 1.0f;
				Swell.Attack = 1.4f;
				Swell.Hold = 0.3f;
				Swell.Decay = 1.5f;
				Swell.Send = 0.3f;
				Play(Swell, 0.12f);
				FSweepSpec Heat;
				Heat.Noise = 0.28f;
				Heat.F0 = 300.0f;
				Heat.F1 = 1500.0f;
				Heat.Time = 1.9f;
				Heat.Curve = 1.2f;
				Heat.Q = 1.1f;
				Heat.Attack = 1.4f;
				Heat.Hold = 0.3f;
				Heat.Decay = 1.4f;
				Heat.Send = 0.5f;
				Heat.Echo = 0.2f;
				Play(Heat, 0.12f);
				FSwellSpec Dread;
				Dread.Count = 4;
				Dread.Freq[0] = MidiToHz(RootMidi - 24.0f);     // D2
				Dread.Freq[1] = MidiToHz(RootMidi - 17.0f);     // A2
				Dread.Freq[2] = MidiToHz(RootMidi - 12.0f);     // D3
				Dread.Freq[3] = MidiToHz(RootMidi - 11.0f);     // Eb3
				Dread.Amp = 0.04f;
				Dread.Attack = 1.5f;
				Dread.Hold = 0.4f;
				Dread.Release = 2.2f;
				Dread.Bright = 0.8f;
				Dread.Send = 0.6f;
				Play(Dread);
				break;
			}
			// ---- combat ----
			case ECue::ShotPulse:
			{
				// Nine a second: short, tight and mostly midrange, so it never tires. No two are alike:
				// the pitch drifts a little and it lands on the root and the fifth in turn.
				const float Aim = Clamp(Event.A, -1.0f, 1.0f);
				const float Vary = Random.Range(0.95f, 1.05f);
				bShotFlip = !bShotFlip;
				const float End = MidiToHz(RootMidi + (bShotFlip ? 12.0f : 7.0f)) * Vary;
				FSweepSpec Pew = ToneSweep(0.2f, End * 3.4f, End, 0.04f, 0.012f, 0.055f, 0.35f);
				Pew.Curve = 0.5f;
				Pew.Attack = 0.001f;
				Pew.Pan0 = Pew.Pan1 = 0.2f * Aim;
				Pew.Send = 0.12f;
				Play(Pew);
				FSweepSpec Snap = NoiseSweep(0.3f, Filter_Band, 2700.0f * Vary, 1500.0f, 0.012f, 1.6f, 0.0f, 0.022f);
				Snap.Attack = 0.0006f;
				Snap.Pan0 = Snap.Pan1 = 0.2f * Aim;
				Snap.Send = 0.1f;
				Play(Snap);
				FSweepSpec Kick = ToneSweep(0.22f, 175.0f, 82.0f, 0.03f, 0.004f, 0.05f);
				Kick.Attack = 0.001f;
				Kick.Send = 0.05f;
				Play(Kick);
				break;
			}
			case ECue::ShotScatter:
			{
				// A fat blast: a wide roar of noise closing down, a punch under it, a bark in the middle.
				const float Aim = Clamp(Event.A, -1.0f, 1.0f);
				FSweepSpec Blast = NoiseSweep(0.5f, Filter_Low, 4400.0f, 520.0f, 0.1f, 0.8f, 0.015f, 0.17f);
				Blast.Curve = 0.6f;
				Blast.Attack = 0.0008f;
				Blast.Pan0 = Blast.Pan1 = 0.25f * Aim;
				Blast.Send = 0.25f;
				Blast.Echo = 0.2f;
				Play(Blast);
				FSweepSpec Punch = ToneSweep(0.4f, 165.0f, 48.0f, 0.08f, 0.02f, 0.16f, 0.3f);
				Punch.Attack = 0.0015f;
				Punch.Send = 0.1f;
				Play(Punch);
				FSweepSpec Bark = ToneSweep(0.17f, 520.0f, 150.0f, 0.07f, 0.01f, 0.09f, 1.0f);
				Bark.Fm = 0.2f;
				Bark.Attack = 0.001f;
				Play(Bark);
				FSweepSpec Crack = NoiseSweep(0.24f, Filter_High, 4500.0f, 3000.0f, 0.02f, 0.8f, 0.0f, 0.04f);
				Crack.Attack = 0.0005f;
				Crack.Send = 0.2f;
				Play(Crack);
				FBellSpec Shell;
				Shell.Timbre = Timbre_Plate;
				Shell.Freq = Random.Range(560.0f, 700.0f);
				Shell.Amp = 0.045f;
				Shell.Decay = 0.16f;
				Shell.Attack = 0.001f;
				Shell.Pan = 0.3f * Aim;
				Shell.Send = 0.3f;
				Play(Shell);
				break;
			}
			case ECue::ShotLance:
			{
				// The charge let go: a crack, a beam searing down four octaves, a deep kick, and the
				// root and fifth left ringing in the hall.
				const float Aim = Clamp(Event.A, -1.0f, 1.0f);
				FSweepSpec Crack = NoiseSweep(0.36f, Filter_High, 5200.0f, 2400.0f, 0.03f, 0.8f, 0.006f, 0.06f);
				Crack.Attack = 0.0005f;
				Crack.Send = 0.35f;
				Crack.Echo = 0.4f;
				Play(Crack);
				FSweepSpec Beam = ToneSweep(0.26f, MidiToHz(RootMidi + 48.0f), MidiToHz(RootMidi), 0.24f, 0.07f, 0.34f, 1.0f);
				Beam.Fm = 0.06f;
				Beam.Curve = 0.55f;
				Beam.Attack = 0.001f;
				Beam.Pan0 = 0.0f;
				Beam.Pan1 = 0.7f * Aim;
				Beam.Send = 0.4f;
				Beam.Echo = 0.45f;
				Play(Beam);
				FSweepSpec Sear = NoiseSweep(0.42f, Filter_Band, 5200.0f, 650.0f, 0.3f, 2.2f, 0.08f, 0.4f);
				Sear.Curve = 0.6f;
				Sear.Pan0 = 0.0f;
				Sear.Pan1 = 0.8f * Aim;
				Sear.Send = 0.45f;
				Sear.Echo = 0.45f;
				Play(Sear);
				FSweepSpec Punch = ToneSweep(0.54f, 140.0f, 36.0f, 0.12f, 0.03f, 0.34f, 0.4f);
				Punch.Send = 0.15f;
				Play(Punch);
				for (int32_t i = 0; i < 3; ++i)
				{
					FBellSpec Ring;
					Ring.Timbre = i == 0 ? Timbre_Crystal : Timbre_Glass;
					Ring.Freq = MidiToHz(RootMidi + (i == 0 ? 24.0f : (i == 1 ? 19.0f : 31.0f)));
					Ring.Amp = 0.085f - 0.02f * static_cast<float>(i);
					Ring.Decay = 1.1f;
					Ring.Attack = 0.002f;
					Ring.GlideFrom = 2.0f;
					Ring.GlideTime = 0.12f;
					Ring.Pan = Clamp(0.5f * Aim + 0.4f * static_cast<float>(i - 1), -1.0f, 1.0f);
					Ring.Send = 0.7f;
					Ring.Echo = 0.45f;
					Play(Ring, 0.02f + 0.015f * static_cast<float>(i));
				}
				Duck(0.0f, 0.3f);
				break;
			}
			case ECue::BladeSwing:
			{
				// Light through air: up, back down, then the heavy one, longer and lower with a kick in it.
				// Each swing hums a note of the scale: root, third, fifth.
				const int32_t Step = static_cast<int32_t>(Clamp(Event.A, 1.0f, 3.0f));
				const bool bHeavy = Step >= 3;
				const bool bBack = Step == 2;
				const float Aim = Clamp(Event.B, -1.0f, 1.0f) * (bBack ? -1.0f : 1.0f);
				FSweepSpec Whoosh = NoiseSweep(bHeavy ? 0.6f : 0.4f, Filter_Band, bBack ? 4400.0f : (bHeavy ? 480.0f : 850.0f), bBack ? 900.0f : (bHeavy ? 5600.0f : 4400.0f),
					bHeavy ? 0.16f : 0.09f, 2.2f, bHeavy ? 0.07f : 0.035f, bHeavy ? 0.16f : 0.08f);
				Whoosh.Curve = 0.8f;
				Whoosh.Attack = bHeavy ? 0.02f : 0.012f;
				Whoosh.Pan0 = -0.5f * Aim;
				Whoosh.Pan1 = 0.65f * Aim;
				Whoosh.Send = 0.25f;
				Whoosh.Echo = 0.15f;
				Play(Whoosh);
				const float Note = MidiToHz(RootMidi + 12.0f + ScaleSemis(bAmber, Step == 1 ? 0 : (Step == 2 ? 2 : 3)));
				FSweepSpec Hum = ToneSweep(bHeavy ? 0.13f : 0.085f, bBack ? Note * 1.5f : Note * 0.6f, Note, bHeavy ? 0.14f : 0.08f, bHeavy ? 0.08f : 0.04f, bHeavy ? 0.2f : 0.1f, 0.5f);
				Hum.Fm = 0.03f;
				Hum.Attack = 0.01f;
				Hum.Pan0 = Whoosh.Pan0;
				Hum.Pan1 = Whoosh.Pan1;
				Hum.Send = 0.35f;
				Hum.Echo = 0.2f;
				Play(Hum);
				if (bHeavy)
				{
					FSweepSpec Punch = ToneSweep(0.36f, 135.0f, 48.0f, 0.08f, 0.02f, 0.14f, 0.3f);
					Punch.Send = 0.1f;
					Play(Punch, 0.05f);
					FBellSpec Glint;
					Glint.Timbre = Timbre_Glass;
					Glint.Freq = MidiToHz(RootMidi + 31.0f);
					Glint.Amp = 0.06f;
					Glint.Decay = 0.5f;
					Glint.GlideFrom = 0.6f;
					Glint.GlideTime = 0.08f;
					Glint.Pan = 0.5f * Aim;
					Glint.Send = 0.5f;
					Glint.Echo = 0.3f;
					Play(Glint, 0.06f);
				}
				break;
			}
			case ECue::BladeHit:
			{
				// A cut through metal: the edge singing, a sheet of steel ringing short, a chop under it.
				const float Level = Lerp(0.5f, 1.0f, Clamp01(Event.B));
				const float Pan = 0.7f * Clamp(Event.A, -1.0f, 1.0f);
				FSweepSpec Shing = NoiseSweep(0.19f * Level, Filter_High, 5200.0f, 3200.0f, 0.05f, 0.8f, 0.004f, 0.09f);
				Shing.Attack = 0.0006f;
				Shing.Pan0 = Shing.Pan1 = Pan;
				Shing.Echo = 0.2f;
				Play(Shing);
				FBellSpec Cut;
				Cut.Timbre = Timbre_Plate;
				Cut.Freq = Random.Range(1050.0f, 1450.0f);
				Cut.Amp = 0.11f * Level;
				Cut.Decay = 0.24f;
				Cut.Attack = 0.001f;
				Cut.Pan = Pan;
				Cut.Send = 0.4f;
				Cut.Echo = 0.25f;
				Play(Cut);
				Cut.Freq *= 1.5f;
				Cut.Amp *= 0.5f;
				Cut.Decay = 0.16f;
				Play(Cut, 0.006f);
				FSweepSpec Chop = ToneSweep(0.26f * Level, 250.0f, 85.0f, 0.05f, 0.006f, 0.09f, 0.3f);
				Chop.Attack = 0.001f;
				Chop.Pan0 = Chop.Pan1 = 0.5f * Pan;
				Play(Chop);
				break;
			}
			case ECue::Deflect:
			{
				// The parry: one bright, clean ring (the fifth, high), the bolt zipping back, a spark.
				const float Pan = 0.6f * Clamp(Event.A, -1.0f, 1.0f);
				FBellSpec Ting;
				Ting.Timbre = Timbre_Crystal;
				Ting.Freq = MidiToHz(RootMidi + 31.0f);     // A6
				Ting.Amp = 0.17f;
				Ting.Decay = 1.2f;
				Ting.Attack = 0.001f;
				Ting.Pan = Pan;
				Ting.Send = 0.55f;
				Ting.Echo = 0.4f;
				Play(Ting);
				Ting.Timbre = Timbre_Glass;
				Ting.Freq = MidiToHz(RootMidi + 36.0f);     // D7
				Ting.Amp = 0.1f;
				Ting.Decay = 0.9f;
				Ting.Pan = -Pan;
				Play(Ting, 0.012f);
				Ting.Timbre = Timbre_Pure;
				Ting.Freq = MidiToHz(RootMidi + 24.0f);     // D6: body under the ring
				Ting.Amp = 0.09f;
				Ting.Decay = 0.7f;
				Ting.Pan = 0.0f;
				Play(Ting, 0.004f);
				FSweepSpec Spark = NoiseSweep(0.26f, Filter_High, 6000.0f, 3500.0f, 0.02f, 0.8f, 0.0f, 0.035f);
				Spark.Attack = 0.0005f;
				Spark.Pan0 = Spark.Pan1 = Pan;
				Spark.Echo = 0.3f;
				Play(Spark);
				FSweepSpec Zap = ToneSweep(0.17f, 700.0f, 2900.0f, 0.05f, 0.02f, 0.06f, 0.5f);
				Zap.Attack = 0.001f;
				Zap.Pan0 = 0.0f;
				Zap.Pan1 = Pan * 1.4f;
				Zap.Send = 0.3f;
				Zap.Echo = 0.3f;
				Play(Zap, 0.01f);
				FSweepSpec Clank = ToneSweep(0.22f, 310.0f, 120.0f, 0.03f, 0.005f, 0.07f, 0.4f);
				Clank.Attack = 0.001f;
				Play(Clank);
				break;
			}
			case ECue::EnemyHit:
			{
				// A tick and a blip: enough to know it landed, small enough for ten a second.
				const float Level = Lerp(0.5f, 1.0f, Clamp01(Event.B));
				const float Pan = 0.7f * Clamp(Event.A, -1.0f, 1.0f);
				FSweepSpec Tick = NoiseSweep(0.3f * Level, Filter_Band, 2700.0f, 1700.0f, 0.008f, 2.5f, 0.0f, 0.02f);
				Tick.Attack = 0.0005f;
				Tick.Pan0 = Tick.Pan1 = Pan;
				Tick.Send = 0.1f;
				Play(Tick);
				FBellSpec Blip;
				Blip.Timbre = Timbre_Pure;
				Blip.Freq = Random.Range(1300.0f, 1900.0f);
				Blip.Amp = 0.05f * Level;
				Blip.Decay = 0.07f;
				Blip.Attack = 0.001f;
				Blip.Pan = Pan;
				Blip.Send = 0.2f;
				Play(Blip);
				break;
			}
			case ECue::EnemyShotCyan:
			case ECue::EnemyShotAmber:
			{
				// A small falling note of the scale, cyan an octave above amber. In a storm they get
				// quieter and lose their click, so many of them make a bubbling texture, not a wall.
				const bool bBolt = Event.Cue == ECue::EnemyShotAmber;
				const float Near = Clamp01(Event.B);
				const float Heat = ShotHeat;
				ShotHeat += 1.0f;
				const float Level = Lerp(0.3f, 1.0f, Near) / (1.0f + 0.22f * Heat);
				const float Pan = 0.8f * Clamp(Event.A, -1.0f, 1.0f);
				const float End = MidiToHz(RootMidi + (bBolt ? 0.0f : 12.0f) + ScaleSemis(bAmber, Random.Int(5)));
				FSweepSpec Pew = ToneSweep(0.17f * Level, End * 2.5f, End, 0.05f, 0.01f, 0.07f, bBolt ? 0.6f : 0.25f);
				Pew.Curve = 0.55f;
				Pew.Pan0 = Pew.Pan1 = Pan;
				Pew.Send = Lerp(0.5f, 0.25f, Near);
				Pew.Echo = 0.15f;
				Play(Pew);
				if (Heat < 2.5f)
				{
					FSweepSpec Zap = NoiseSweep(0.14f * Level, Filter_Band, bBolt ? 2400.0f : 3600.0f, 1400.0f, 0.03f, 1.8f, 0.0f, 0.04f);
					Zap.Pan0 = Zap.Pan1 = Pan;
					Zap.Send = Pew.Send;
					Play(Zap);
				}
				break;
			}
			case ECue::PlayerHurt:
			{
				// Unmistakable: everything else ducks, and into the gap a hard crunch, a punch, glass
				// cracking and a sour buzz falling an octave. On the last point of health it hits lower.
				const bool bLast = Event.A < 1.5f;
				FSweepSpec Crunch = NoiseSweep(0.62f, Filter_Band, 1150.0f, 300.0f, 0.09f, 1.1f, 0.02f, 0.16f);
				Crunch.Bus = Bus_Hit;
				Crunch.Attack = 0.0006f;
				Crunch.Send = 0.2f;
				Play(Crunch);
				FSweepSpec Punch = ToneSweep(0.5f, 195.0f, 42.0f, 0.09f, 0.025f, bLast ? 0.34f : 0.2f, 0.4f);
				Punch.Bus = Bus_Hit;
				Punch.Attack = 0.001f;
				Punch.Send = 0.1f;
				Play(Punch);
				FSweepSpec Buzz = ToneSweep(0.2f, MidiToHz(RootMidi + 13.0f), MidiToHz(RootMidi + 1.0f), 0.16f, 0.08f, 0.12f, 1.0f);
				Buzz.Bus = Bus_Hit;
				Buzz.Fm = 0.12f;
				Buzz.Send = 0.3f;
				Buzz.Echo = 0.2f;
				Play(Buzz);
				FSweepSpec Crack = NoiseSweep(0.28f, Filter_High, 5000.0f, 2500.0f, 0.03f, 0.8f, 0.0f, 0.06f);
				Crack.Bus = Bus_Hit;
				Crack.Attack = 0.0005f;
				Play(Crack);
				for (int32_t i = 0; i < 3; ++i)
				{
					FBellSpec Shard;
					Shard.Bus = Bus_Hit;
					Shard.Timbre = Timbre_Crystal;
					Shard.Freq = Random.Range(2200.0f, 5000.0f);
					Shard.Amp = Random.Range(0.04f, 0.07f);
					Shard.Decay = Random.Range(0.12f, 0.3f);
					Shard.Pan = Random.Range(-0.8f, 0.8f);
					Shard.Send = 0.5f;
					Shard.Echo = 0.3f;
					Play(Shard, 0.01f + 0.05f * static_cast<float>(i) * Random.Unipolar());
				}
				Duck(0.7f, 0.0f);
				break;
			}
			case ECue::Explosion:
			{
				// A deep boom, a crack on top, a body of noise and a tail of debris. Booms in a chain are
				// tuned apart and the later ones carry less sub, so five barrels stay five explosions.
				const float Size = Clamp01(Event.A);
				const float Pan = 0.7f * Clamp(Event.B, -1.0f, 1.0f);
				const float Level = Lerp(0.45f, 1.0f, Clamp01(Event.C)) * Lerp(0.5f, 0.8f, Size);
				const float Heat = BlastHeat;
				BlastHeat += Size;
				const float Thin = 1.0f / (1.0f + 0.8f * Heat);
				const float Tune = Random.Range(0.85f, 1.18f);
				FSweepSpec Boom = ToneSweep((0.3f + 0.5f * Size) * Level * Thin, Lerp(520.0f, 400.0f, Size) * Tune, 115.0f * Tune, Lerp(0.1f, 0.28f, Size), 0.03f + 0.03f * Size, Lerp(0.25f, 0.85f, Size) / (1.0f + 0.3f * Heat), 0.35f);
				Boom.ToneRatio = 0.27f;
				Boom.Noise = (0.25f + 0.4f * Size) * Level * Thin;
				Boom.Filter = Filter_Low;
				Boom.Q = 0.8f;
				Boom.Attack = 0.0015f;
				Boom.Pan0 = Boom.Pan1 = 0.4f * Pan;
				Boom.Send = 0.3f;
				Boom.Echo = 0.25f;
				Play(Boom);
				FSweepSpec Crack = NoiseSweep((0.26f + 0.24f * Size) * Level, Filter_High, 3800.0f * Tune, 1800.0f, 0.04f, 0.8f, 0.004f, 0.05f + 0.05f * Size);
				Crack.Attack = 0.0005f;
				Crack.Pan0 = Crack.Pan1 = Pan;
				Crack.Send = 0.35f;
				Crack.Echo = 0.35f;
				Play(Crack);
				FSweepSpec Body = NoiseSweep((0.3f + 0.35f * Size) * Level * std::sqrt(Thin), Filter_Band, 1500.0f * Tune, 260.0f, 0.22f, 0.7f, 0.03f, Lerp(0.2f, 0.55f, Size));
				Body.Curve = 0.7f;
				Body.Attack = 0.002f;
				Body.Pan0 = Body.Pan1 = Pan;
				Body.Send = 0.45f;
				Body.Echo = 0.4f;
				Play(Body);
				if (Size > 0.45f)
				{
					FSweepSpec Sub = ToneSweep(0.3f * Size * Level * Thin, 62.0f * Tune, 30.0f, 0.35f, 0.1f, 0.9f);
					Sub.Attack = 0.03f;
					Play(Sub, 0.04f);
					FSweepSpec Dust = NoiseSweep(0.12f * Size * Level, Filter_Band, 2800.0f, 450.0f, 0.7f, 0.8f, 0.1f, 0.5f + 0.5f * Size);
					Dust.Attack = 0.05f;
					Dust.Pan0 = Dust.Pan1 = Pan;
					Dust.Send = 0.45f;
					Play(Dust, 0.05f);
				}
				const int32_t Pieces = Size > 0.45f ? (Heat > 1.2f ? 3 : 6) : 2;
				for (int32_t i = 0; i < Pieces; ++i)
				{
					FBellSpec Piece;
					Piece.Timbre = Timbre_Plate;
					Piece.Freq = Random.Range(260.0f, 1100.0f);
					Piece.Amp = Random.Range(0.035f, 0.075f) * Level * (0.4f + 0.6f * Size);
					Piece.Decay = Random.Range(0.08f, 0.25f);
					Piece.Attack = 0.001f;
					Piece.Pan = Clamp(Pan + Random.Range(-0.6f, 0.6f), -1.0f, 1.0f);
					Piece.Send = 0.45f;
					Piece.Echo = 0.3f;
					Play(Piece, Random.Range(0.12f, 0.3f + 0.7f * Size));
				}
				Duck(0.0f, 0.4f * Size * Level);
				break;
			}
			case ECue::Break:
			{
				// A wall block going: the crack, the thud, a girder ringing, rubble raining down.
				const float Level = Lerp(0.45f, 1.0f, Clamp01(Event.B));
				const float Pan = 0.7f * Clamp(Event.A, -1.0f, 1.0f);
				FSweepSpec Crack = NoiseSweep(0.55f * Level, Filter_Band, 2300.0f, 700.0f, 0.05f, 1.1f, 0.008f, 0.09f);
				Crack.Attack = 0.0008f;
				Crack.Pan0 = Crack.Pan1 = Pan;
				Crack.Send = 0.35f;
				Crack.Echo = 0.3f;
				Play(Crack);
				FSweepSpec Thud = ToneSweep(0.36f * Level, 560.0f, 180.0f, 0.07f, 0.012f, 0.14f, 0.3f);
				Thud.ToneRatio = 0.3f;
				Thud.Noise = 0.25f * Level;
				Thud.Filter = Filter_Low;
				Thud.Q = 0.8f;
				Thud.Pan0 = Thud.Pan1 = 0.5f * Pan;
				Play(Thud);
				FBellSpec Clang;
				Clang.Timbre = Timbre_Beam;
				Clang.Freq = Random.Range(210.0f, 300.0f);
				Clang.Amp = 0.1f * Level;
				Clang.Decay = 0.45f;
				Clang.Attack = 0.001f;
				Clang.Pan = Pan;
				Clang.Send = 0.5f;
				Clang.Echo = 0.3f;
				Play(Clang);
				float When = 0.03f;
				float Gap = 0.055f;
				for (int32_t i = 0; i < 6; ++i)
				{
					const float Fade = 1.0f - 0.1f * static_cast<float>(i);
					FBellSpec Stone;
					Stone.Timbre = Timbre_Plate;
					Stone.Freq = Random.Range(340.0f, 950.0f) * Fade;
					Stone.Amp = Random.Range(0.07f, 0.12f) * Level * Fade;
					Stone.Decay = Random.Range(0.06f, 0.14f);
					Stone.Attack = 0.001f;
					Stone.Pan = Clamp(Pan + Random.Range(-0.4f, 0.4f), -1.0f, 1.0f);
					Stone.Send = 0.35f;
					Stone.Echo = 0.25f;
					Play(Stone, When);
					When += Gap * Random.Range(0.6f, 1.4f);
					Gap *= 1.08f;
				}
				FSweepSpec Dust = NoiseSweep(0.13f * Level, Filter_Band, 2400.0f, 500.0f, 0.35f, 0.8f, 0.06f, 0.4f);
				Dust.Attack = 0.03f;
				Dust.Pan0 = Dust.Pan1 = Pan;
				Dust.Send = 0.4f;
				Play(Dust, 0.02f);
				break;
			}
			case ECue::DoubleJump:
			{
				// The jump's chirp an octave up, pushed off a puff of air, with a glint on top.
				FSweepSpec Chirp = ToneSweep(0.12f, MidiToHz(RootMidi + 12.0f) * 2.5f, MidiToHz(RootMidi + 24.0f) * 2.5f, 0.08f, 0.025f, 0.13f, 0.12f);
				Chirp.ToneRatio = 0.4f;
				Chirp.Curve = 0.8f;
				Chirp.Noise = 0.16f;
				Chirp.Q = 1.3f;
				Chirp.Attack = 0.004f;
				Chirp.Send = 0.22f;
				Chirp.Echo = 0.1f;
				Play(Chirp);
				FSweepSpec Puff = NoiseSweep(0.24f, Filter_Band, 1400.0f, 4200.0f, 0.06f, 1.2f, 0.01f, 0.07f);
				Puff.Attack = 0.002f;
				Puff.Send = 0.25f;
				Play(Puff);
				FBellSpec Glint;
				Glint.Timbre = Timbre_Pure;
				Glint.Freq = MidiToHz(RootMidi + 31.0f);
				Glint.Amp = 0.055f;
				Glint.Decay = 0.32f;
				Glint.GlideFrom = 0.7f;
				Glint.GlideTime = 0.04f;
				Glint.Send = 0.45f;
				Glint.Echo = 0.2f;
				Play(Glint, 0.02f);
				break;
			}
			case ECue::Slam:
			{
				// The ground pound: a sub drop, a crack, the shock running out along the floor both ways.
				const float Strength = Clamp01(Event.A);
				FSweepSpec Drop = ToneSweep(0.4f + 0.26f * Strength, 480.0f + 80.0f * Strength, 100.0f, 0.14f, 0.03f, 0.3f + 0.3f * Strength, 0.4f);
				Drop.ToneRatio = 0.3f;
				Drop.Noise = 0.3f + 0.3f * Strength;
				Drop.Filter = Filter_Low;
				Drop.Q = 0.8f;
				Drop.Attack = 0.0015f;
				Drop.Send = 0.3f;
				Drop.Echo = 0.3f;
				Play(Drop);
				FSweepSpec Crack = NoiseSweep(0.3f + 0.2f * Strength, Filter_Band, 2400.0f, 700.0f, 0.05f, 1.0f, 0.006f, 0.09f);
				Crack.Attack = 0.0008f;
				Crack.Echo = 0.3f;
				Play(Crack);
				for (int32_t i = 0; i < 2; ++i)
				{
					FSweepSpec Shock = NoiseSweep(0.3f * Strength, Filter_Band, 300.0f, 1900.0f, 0.25f, 1.4f, 0.05f, 0.25f);
					Shock.Curve = 0.8f;
					Shock.Attack = 0.02f;
					Shock.Pan0 = 0.0f;
					Shock.Pan1 = i == 0 ? -0.95f : 0.95f;
					Shock.Send = 0.4f;
					Play(Shock, 0.02f);
				}
				for (int32_t i = 0; i < 3; ++i)
				{
					FBellSpec Rattle;
					Rattle.Timbre = Timbre_Plate;
					Rattle.Freq = Random.Range(300.0f, 800.0f);
					Rattle.Amp = Random.Range(0.04f, 0.08f) * (0.4f + 0.6f * Strength);
					Rattle.Decay = Random.Range(0.1f, 0.25f);
					Rattle.Attack = 0.001f;
					Rattle.Pan = Random.Range(-0.8f, 0.8f);
					Rattle.Send = 0.4f;
					Rattle.Echo = 0.25f;
					Play(Rattle, Random.Range(0.06f, 0.3f));
				}
				Duck(0.0f, 0.3f * Strength);
				break;
			}
			case ECue::GrappleFire:
			{
				// The tether: a click and a zip running up three octaves, out to the side it flies.
				const float Aim = Clamp(Event.A, -1.0f, 1.0f);
				FSweepSpec Zip = ToneSweep(0.14f, 420.0f, 3400.0f, 0.1f, 0.07f, 0.04f, 0.6f);
				Zip.Curve = 0.7f;
				Zip.Noise = 0.32f;
				Zip.Q = 5.0f;
				Zip.Pan0 = 0.0f;
				Zip.Pan1 = 0.8f * Aim;
				Zip.Send = 0.2f;
				Zip.Echo = 0.2f;
				Play(Zip);
				FSweepSpec Click = NoiseSweep(0.36f, Filter_Band, 2200.0f, 1400.0f, 0.01f, 3.0f, 0.0f, 0.02f);
				Click.Attack = 0.0006f;
				Click.Send = 0.15f;
				Play(Click);
				break;
			}
			case ECue::GrappleLatch:
			{
				// It bites: a clink of steel, then the line reeling in, rising to the octave.
				const float Pan = 0.7f * Clamp(Event.A, -1.0f, 1.0f);
				FBellSpec Clink;
				Clink.Timbre = Timbre_Plate;
				Clink.Freq = 1500.0f;
				Clink.Amp = 0.11f;
				Clink.Decay = 0.22f;
				Clink.Attack = 0.001f;
				Clink.Pan = Pan;
				Clink.Send = 0.4f;
				Clink.Echo = 0.3f;
				Play(Clink);
				Clink.Timbre = Timbre_Crystal;
				Clink.Freq = 2900.0f;
				Clink.Amp = 0.06f;
				Play(Clink, 0.008f);
				FSweepSpec Click = NoiseSweep(0.3f, Filter_Band, 3000.0f, 1800.0f, 0.012f, 2.5f, 0.0f, 0.025f);
				Click.Attack = 0.0006f;
				Click.Pan0 = Click.Pan1 = Pan;
				Play(Click);
				FSweepSpec Reel = NoiseSweep(0.3f, Filter_Band, 450.0f, 3200.0f, 0.32f, 2.0f, 0.06f, 0.1f);
				Reel.Curve = 1.3f;
				Reel.Attack = 0.22f;
				Reel.Pan0 = Pan;
				Reel.Pan1 = 0.0f;
				Reel.Echo = 0.2f;
				Play(Reel, 0.02f);
				FSweepSpec Rise = ToneSweep(0.08f, MidiToHz(RootMidi), MidiToHz(RootMidi + 12.0f), 0.3f, 0.05f, 0.1f, 0.4f);
				Rise.Curve = 1.2f;
				Rise.Attack = 0.2f;
				Rise.Pan0 = Pan;
				Rise.Pan1 = 0.0f;
				Rise.Send = 0.3f;
				Play(Rise, 0.02f);
				break;
			}
			case ECue::Nova:
			{
				// The shockwave: a sub drop, a ring of bright noise opening outwards to both sides, and
				// the chord of the moment struck in glass, sliding up into tune.
				FSweepSpec Sub = ToneSweep(0.55f, 112.0f, 27.0f, 0.38f, 0.08f, 0.8f, 0.3f);
				Sub.Curve = 0.7f;
				Sub.Attack = 0.003f;
				Sub.Send = 0.2f;
				Play(Sub);
				FSweepSpec Crack = NoiseSweep(0.32f, Filter_High, 4000.0f, 2000.0f, 0.03f, 0.8f, 0.004f, 0.05f);
				Crack.Attack = 0.0005f;
				Crack.Echo = 0.3f;
				Play(Crack);
				for (int32_t i = 0; i < 2; ++i)
				{
					FSweepSpec Ring = NoiseSweep(0.34f, Filter_Band, 500.0f, 8200.0f, 0.5f, 2.5f, 0.3f, 0.25f);
					Ring.Curve = 0.8f;
					Ring.Attack = 0.01f;
					Ring.Pan0 = 0.0f;
					Ring.Pan1 = i == 0 ? -0.95f : 0.95f;
					Ring.Send = 0.45f;
					Ring.Echo = 0.4f;
					Play(Ring);
				}
				FSweepSpec Rise = ToneSweep(0.1f, MidiToHz(RootMidi), MidiToHz(RootMidi + 24.0f), 0.45f, 0.3f, 0.25f, 0.3f);
				Rise.Curve = 0.8f;
				Rise.Attack = 0.01f;
				Rise.Send = 0.5f;
				Rise.Echo = 0.3f;
				Play(Rise);
				static const int32_t Degrees[4] = { 0, 3, 5, 7 };
				for (int32_t i = 0; i < 4; ++i)
				{
					FBellSpec Note;
					Note.Timbre = Timbre_Glass;
					Note.Freq = MidiToHz(RootMidi + 12.0f + ScaleSemis(bAmber, Degrees[i]));
					Note.Amp = 0.1f;
					Note.Decay = 1.6f;
					Note.Attack = 0.003f;
					Note.GlideFrom = 0.5f;
					Note.GlideTime = 0.22f;
					Note.Pan = -0.6f + 0.4f * static_cast<float>(i);
					Note.Send = 0.7f;
					Note.Echo = 0.4f;
					Play(Note, 0.02f * static_cast<float>(i));
				}
				Duck(0.0f, 0.45f);
				break;
			}
			case ECue::OverdriveOn:
			{
				// Time is pulled back: a tone and the air falling three octaves, and one deep thud.
				// (The slowing of everything else follows FParams::Overdrive.)
				FSweepSpec Fall = ToneSweep(0.16f, MidiToHz(RootMidi + 24.0f), MidiToHz(RootMidi - 12.0f), 0.55f, 0.35f, 0.35f, 0.5f);
				Fall.Curve = 0.7f;
				Fall.Fm = 0.02f;
				Fall.Attack = 0.004f;
				Fall.Send = 0.4f;
				Fall.Echo = 0.3f;
				Play(Fall);
				FSweepSpec Suck = NoiseSweep(0.36f, Filter_Band, 7000.0f, 250.0f, 0.55f, 1.8f, 0.35f, 0.3f);
				Suck.Curve = 0.7f;
				Suck.Attack = 0.005f;
				Suck.Send = 0.4f;
				Play(Suck);
				FSweepSpec Thud = ToneSweep(0.5f, 92.0f, 36.0f, 0.15f, 0.04f, 0.5f);
				Thud.Attack = 0.003f;
				Play(Thud);
				break;
			}
			case ECue::OverdriveOff:
			{
				// And let go: the air rushing back up, landing on a bell at the octave.
				FSweepSpec Rise = ToneSweep(0.12f, MidiToHz(RootMidi - 12.0f), MidiToHz(RootMidi + 12.0f), 0.3f, 0.12f, 0.12f, 0.4f);
				Rise.Curve = 1.2f;
				Rise.Attack = 0.15f;
				Rise.Send = 0.3f;
				Play(Rise);
				FSweepSpec Air = NoiseSweep(0.3f, Filter_Band, 300.0f, 6500.0f, 0.3f, 1.8f, 0.08f, 0.12f);
				Air.Curve = 1.2f;
				Air.Attack = 0.2f;
				Air.Send = 0.35f;
				Play(Air);
				FBellSpec Ping;
				Ping.Timbre = Timbre_Glass;
				Ping.Freq = MidiToHz(RootMidi + 24.0f);
				Ping.Amp = 0.09f;
				Ping.Decay = 0.6f;
				Ping.Send = 0.5f;
				Ping.Echo = 0.3f;
				Play(Ping, 0.3f);
				break;
			}
			case ECue::Swarm:
			{
				// Six darts leaving one after another, left and right, each a step further up the scale.
				for (int32_t i = 0; i < 6; ++i)
				{
					const float Side = (i & 1) ? -1.0f : 1.0f;
					const float From = Random.Range(480.0f, 760.0f);
					FSweepSpec Fwip = ToneSweep(0.085f, From, From * 3.2f, 0.07f, 0.03f, 0.06f, 0.4f);
					Fwip.Curve = 0.8f;
					Fwip.Noise = 0.22f;
					Fwip.Q = 3.0f;
					Fwip.Attack = 0.004f;
					Fwip.Pan0 = 0.0f;
					Fwip.Pan1 = Side * Random.Range(0.4f, 0.9f);
					Fwip.Send = 0.25f;
					Fwip.Echo = 0.15f;
					Play(Fwip, 0.05f * static_cast<float>(i));
					FBellSpec Dart;
					Dart.Timbre = Timbre_Pure;
					Dart.Freq = MidiToHz(RootMidi + 24.0f + ScaleSemis(bAmber, i));
					Dart.Amp = 0.04f;
					Dart.Decay = 0.25f;
					Dart.Pan = Side * 0.5f;
					Dart.Send = 0.45f;
					Dart.Echo = 0.2f;
					Play(Dart, 0.02f + 0.05f * static_cast<float>(i));
				}
				FSweepSpec Kick = ToneSweep(0.26f, 180.0f, 70.0f, 0.05f, 0.01f, 0.1f);
				Play(Kick);
				break;
			}
			case ECue::EnergyFull:
			{
				// Ready: fifth, octave, fifth, quick and high, a step up the scale for every charge held.
				const int32_t Step = static_cast<int32_t>(Clamp(Event.A - 1.0f, 0.0f, 3.0f));
				static const int32_t Degrees[3] = { 3, 5, 8 };
				for (int32_t i = 0; i < 3; ++i)
				{
					FBellSpec Note;
					Note.Timbre = i < 2 ? Timbre_Glass : Timbre_Pure;
					Note.Freq = MidiToHz(RootMidi + 12.0f + ScaleSemis(bAmber, Degrees[i] + Step));
					Note.Amp = i < 2 ? 0.14f : 0.1f;
					Note.Decay = i < 2 ? 0.45f : 0.9f;
					Note.Attack = 0.002f;
					Note.Pan = -0.3f + 0.3f * static_cast<float>(i);
					Note.Send = 0.5f;
					Note.Echo = 0.3f;
					Play(Note, 0.065f * static_cast<float>(i));
				}
				FBellSpec Body;
				Body.Timbre = Timbre_Warm;
				Body.Freq = MidiToHz(RootMidi + ScaleSemis(bAmber, 3 + Step));
				Body.Amp = 0.06f;
				Body.Decay = 0.4f;
				Body.Send = 0.4f;
				Play(Body);
				break;
			}
			case ECue::WeaponPickup:
			{
				// Racked and powered: two clacks, then three warm notes up to the octave. The scatter
				// gun climbs from D, the lance from A.
				const bool bLance = Event.A > 1.5f;
				FSweepSpec Clack = NoiseSweep(0.42f, Filter_Band, 1700.0f, 1300.0f, 0.01f, 3.0f, 0.0f, 0.03f);
				Clack.Attack = 0.0006f;
				Clack.Send = 0.2f;
				Play(Clack);
				Clack.F0 = 2500.0f;
				Clack.F1 = 1900.0f;
				Play(Clack, 0.085f);
				FSweepSpec Body = ToneSweep(0.22f, 150.0f, 90.0f, 0.04f, 0.01f, 0.08f, 0.3f);
				Play(Body);
				Play(Body, 0.085f);
				const float Base = RootMidi + (bLance ? 7.0f : 0.0f);
				const float Steps[3] = { 0.0f, bLance ? 5.0f : 7.0f, 12.0f };
				for (int32_t i = 0; i < 3; ++i)
				{
					FBellSpec Note;
					Note.Timbre = Timbre_Warm;
					Note.Freq = MidiToHz(Base + Steps[i]);
					Note.Amp = 0.11f;
					Note.Decay = i == 2 ? 1.1f : 0.6f;
					Note.Attack = 0.004f;
					Note.Pan = -0.3f + 0.3f * static_cast<float>(i);
					Note.Send = 0.5f;
					Note.Echo = 0.25f;
					Play(Note, 0.13f + 0.075f * static_cast<float>(i));
				}
				FBellSpec Top;
				Top.Timbre = Timbre_Glass;
				Top.Freq = MidiToHz(Base + 24.0f);
				Top.Amp = 0.05f;
				Top.Decay = 0.8f;
				Top.Pan = 0.4f;
				Top.Send = 0.6f;
				Top.Echo = 0.3f;
				Play(Top, 0.36f);
				FSweepSpec Charge = NoiseSweep(0.12f, Filter_Band, 700.0f, 4500.0f, 0.3f, 2.0f, 0.05f, 0.12f);
				Charge.Curve = 1.2f;
				Charge.Attack = 0.22f;
				Charge.Send = 0.4f;
				Play(Charge, 0.08f);
				break;
			}
			case ECue::WeaponSwitch:
			{
				// A click-clack and the weapon's own note: pulse a glass D, scatter a warm low A, lance a crystal high A.
				const int32_t Weapon = static_cast<int32_t>(Clamp(Event.A + 0.5f, 0.0f, 2.0f));
				FSweepSpec Click = NoiseSweep(0.36f, Filter_Band, 1900.0f + 400.0f * static_cast<float>(Weapon), 1500.0f, 0.01f, 3.5f, 0.0f, 0.02f);
				Click.Attack = 0.0006f;
				Click.Send = 0.15f;
				Play(Click);
				Click.Noise = 0.22f;
				Click.F0 *= 1.3f;
				Play(Click, 0.04f);
				FSweepSpec Body = ToneSweep(0.13f, 185.0f, 120.0f, 0.03f, 0.005f, 0.05f);
				Play(Body);
				FBellSpec Note;
				Note.Timbre = Weapon == 0 ? Timbre_Glass : (Weapon == 1 ? Timbre_Warm : Timbre_Crystal);
				Note.Freq = MidiToHz(RootMidi + (Weapon == 0 ? 12.0f : (Weapon == 1 ? 7.0f : 19.0f)));
				Note.Amp = Weapon == 1 ? 0.1f : 0.075f;
				Note.Decay = 0.26f;
				Note.Attack = 0.002f;
				Note.Send = 0.35f;
				Play(Note, 0.04f);
				break;
			}
			case ECue::HealthPickup:
			{
				// A heartbeat coming back, and the third opening up to the fifth above it, warm.
				FSweepSpec Beat = ToneSweep(0.26f, 112.0f, 68.0f, 0.05f, 0.02f, 0.1f, 0.2f);
				Beat.Attack = 0.004f;
				Play(Beat);
				Beat.Tone = 0.19f;
				Play(Beat, 0.17f);
				const float Third = ScaleSemis(bAmber, 2);
				FBellSpec Bloom;
				Bloom.Timbre = Timbre_Warm;
				Bloom.Attack = 0.006f;
				Bloom.Send = 0.5f;
				Bloom.Echo = 0.25f;
				Bloom.Freq = MidiToHz(RootMidi + 12.0f + Third);
				Bloom.Amp = 0.11f;
				Bloom.Decay = 0.9f;
				Bloom.Pan = -0.2f;
				Play(Bloom, 0.03f);
				Bloom.Freq = MidiToHz(RootMidi + 19.0f);
				Bloom.Pan = 0.2f;
				Play(Bloom, 0.17f);
				Bloom.Timbre = Timbre_Pure;
				Bloom.Freq = MidiToHz(RootMidi + 24.0f + Third);
				Bloom.Amp = 0.06f;
				Bloom.Decay = 1.1f;
				Bloom.Pan = 0.0f;
				Play(Bloom, 0.3f);
				FSwellSpec Chord;
				Chord.Count = 3;
				Chord.Freq[0] = MidiToHz(RootMidi - 12.0f);
				Chord.Freq[1] = MidiToHz(RootMidi - 5.0f);
				Chord.Freq[2] = MidiToHz(RootMidi + Third);
				Chord.Amp = 0.03f;
				Chord.Attack = 0.14f;
				Chord.Hold = 0.2f;
				Chord.Release = 1.3f;
				Chord.Bright = 0.5f;
				Chord.Send = 0.6f;
				Play(Chord);
				break;
			}
			case ECue::ArenaStart:
			{
				// Locked in: a gate slams on the left, then the right, and a horn sounds the alarm, three
				// times two notes a step apart (a half step in cyan), over a low open fifth.
				for (int32_t i = 0; i < 2; ++i)
				{
					const float Side = i == 0 ? -0.65f : 0.65f;
					const float When = 0.17f * static_cast<float>(i);
					FSweepSpec Slam = ToneSweep(0.36f, 500.0f, 150.0f, 0.08f, 0.02f, 0.3f, 0.3f);
					Slam.ToneRatio = 0.3f;
					Slam.Curve = 0.7f;
					Slam.Noise = 0.34f;
					Slam.Filter = Filter_Low;
					Slam.Q = 0.8f;
					Slam.Pan0 = Slam.Pan1 = Side;
					Slam.Send = 0.4f;
					Slam.Echo = 0.3f;
					Play(Slam, When);
					FSweepSpec Bang = NoiseSweep(0.4f, Filter_Band, 1900.0f, 700.0f, 0.03f, 1.2f, 0.004f, 0.07f);
					Bang.Pan0 = Bang.Pan1 = Side;
					Bang.Send = 0.4f;
					Bang.Echo = 0.3f;
					Play(Bang, When);
					FBellSpec Slab;
					Slab.Timbre = Timbre_Beam;
					Slab.Freq = i == 0 ? 147.0f : 165.0f;
					Slab.Amp = 0.12f;
					Slab.Decay = 0.9f;
					Slab.Attack = 0.002f;
					Slab.Pan = Side;
					Slab.Send = 0.7f;
					Slab.Echo = 0.4f;
					Play(Slab, When);
				}
				for (int32_t i = 0; i < 6; ++i)
				{
					const float Note = MidiToHz(RootMidi + 12.0f + ScaleSemis(bAmber, (i & 1) ? 1 : 2));
					FSweepSpec Horn = ToneSweep(0.11f, Note, Note, 0.1f, 0.09f, 0.07f, 1.0f);
					Horn.Fm = 0.008f;
					Horn.Attack = 0.008f;
					Horn.Pan0 = Horn.Pan1 = (i & 1) ? 0.25f : -0.25f;
					Horn.Send = 0.45f;
					Horn.Echo = 0.3f;
					Play(Horn, 0.42f + 0.13f * static_cast<float>(i));
				}
				FSwellSpec Floor;
				Floor.Count = 4;
				Floor.Freq[0] = MidiToHz(RootMidi - 24.0f);
				Floor.Freq[1] = MidiToHz(RootMidi - 17.0f);
				Floor.Freq[2] = MidiToHz(RootMidi - 12.0f);
				Floor.Freq[3] = MidiToHz(RootMidi - 5.0f);
				Floor.Amp = 0.04f;
				Floor.Attack = 0.5f;
				Floor.Hold = 0.5f;
				Floor.Release = 1.5f;
				Floor.Bright = 0.8f;
				Floor.Send = 0.6f;
				Play(Floor);
				Duck(0.0f, 0.3f);
				break;
			}
			case ECue::WaveStart:
			{
				// Here they come: a quick riser into a hit and a short bright chord, whose top note
				// sits a step higher with every wave.
				const int32_t Wave = static_cast<int32_t>(Clamp(Event.A - 1.0f, 0.0f, 5.0f));
				FSweepSpec Riser = NoiseSweep(0.26f, Filter_Band, 400.0f, 5000.0f, 0.22f, 2.0f, 0.03f, 0.08f);
				Riser.Curve = 1.3f;
				Riser.Attack = 0.18f;
				Play(Riser);
				FSweepSpec Up = ToneSweep(0.1f, MidiToHz(RootMidi - 12.0f), MidiToHz(RootMidi), 0.22f, 0.05f, 0.06f, 0.6f);
				Up.Curve = 1.2f;
				Up.Attack = 0.15f;
				Play(Up);
				FSwellSpec Stab;
				Stab.Count = 4;
				Stab.Freq[0] = MidiToHz(RootMidi - 12.0f);
				Stab.Freq[1] = MidiToHz(RootMidi - 5.0f);
				Stab.Freq[2] = MidiToHz(RootMidi);
				Stab.Freq[3] = MidiToHz(RootMidi + ScaleSemis(bAmber, 2 + Wave));
				Stab.Amp = 0.055f;
				Stab.Attack = 0.02f;
				Stab.Hold = 0.12f;
				Stab.Release = 0.7f;
				Stab.Bright = 1.0f;
				Stab.Delay = 0.22f;
				Stab.Send = 0.5f;
				Play(Stab);
				FSweepSpec Hit = ToneSweep(0.38f, 155.0f, 50.0f, 0.06f, 0.015f, 0.14f, 0.3f);
				Play(Hit, 0.22f);
				FSweepSpec Rim = NoiseSweep(0.36f, Filter_Band, 1900.0f, 900.0f, 0.04f, 1.0f, 0.005f, 0.1f);
				Rim.Echo = 0.3f;
				Play(Rim, 0.22f);
				break;
			}
			case ECue::ArenaClear:
			{
				// Release: the gates let go, and the chord comes home, with a run of glass up through it.
				FSweepSpec Open = ToneSweep(0.3f, 500.0f, 150.0f, 0.08f, 0.02f, 0.28f, 0.3f);
				Open.ToneRatio = 0.3f;
				Open.Noise = 0.3f;
				Open.Filter = Filter_Low;
				Open.Q = 0.8f;
				Open.Send = 0.35f;
				Open.Echo = 0.3f;
				Play(Open);
				const float Third = ScaleSemis(bAmber, 2);
				const float Notes[7] = { -24.0f, -17.0f, -12.0f, -5.0f, 0.0f, Third, 7.0f };
				FSwellSpec Chord;
				Chord.Count = 7;
				for (int32_t i = 0; i < 7; ++i)
				{
					Chord.Freq[i] = MidiToHz(RootMidi + Notes[i]);
				}
				Chord.Amp = 0.038f;
				Chord.Attack = 0.3f;
				Chord.Hold = 0.7f;
				Chord.Release = 2.8f;
				Chord.Strum = 0.03f;
				Chord.Bright = 0.5f;
				Chord.Send = 0.7f;
				Play(Chord);
				static const int32_t Run[5] = { 0, 2, 3, 5, 7 };
				for (int32_t i = 0; i < 5; ++i)
				{
					FBellSpec Note;
					Note.Timbre = Timbre_Glass;
					Note.Freq = MidiToHz(RootMidi + 12.0f + ScaleSemis(bAmber, Run[i]));
					Note.Amp = 0.085f;
					Note.Decay = i == 4 ? 1.8f : 1.1f;
					Note.Pan = -0.5f + 0.25f * static_cast<float>(i);
					Note.Send = 0.7f;
					Note.Echo = 0.3f;
					Play(Note, 0.12f + 0.08f * static_cast<float>(i));
				}
				PadLift = 1.0f;
				break;
			}
			case ECue::BossStart:
			{
				// Something enormous arrives: a boom from the floor and a girder ringing, a growl and a
				// roar of air rising for two seconds, then the second blow and a chord with the half
				// step above home leaning on it.
				FSweepSpec Boom = ToneSweep(0.5f, 112.0f, 32.0f, 0.3f, 0.08f, 1.4f, 0.5f);
				Boom.Attack = 0.004f;
				Boom.Send = 0.5f;
				Boom.Echo = 0.3f;
				Play(Boom);
				FSweepSpec Crack = NoiseSweep(0.4f, Filter_Band, 1800.0f, 500.0f, 0.08f, 0.9f, 0.01f, 0.2f);
				Crack.Send = 0.5f;
				Crack.Echo = 0.4f;
				Play(Crack);
				FBellSpec Girder;
				Girder.Timbre = Timbre_Beam;
				Girder.Freq = MidiToHz(RootMidi - 24.0f);
				Girder.Amp = 0.13f;
				Girder.Decay = 3.0f;
				Girder.Attack = 0.003f;
				Girder.Send = 0.8f;
				Girder.Echo = 0.4f;
				Play(Girder);
				FSweepSpec Roar = NoiseSweep(0.34f, Filter_Band, 180.0f, 1700.0f, 2.2f, 1.1f, 0.2f, 0.5f);
				Roar.Curve = 1.3f;
				Roar.Attack = 2.0f;
				Roar.Send = 0.5f;
				Roar.Echo = 0.2f;
				Play(Roar, 0.1f);
				FSweepSpec Growl = ToneSweep(0.15f, MidiToHz(RootMidi - 36.0f), MidiToHz(RootMidi - 24.0f), 2.2f, 0.3f, 0.4f, 1.0f);
				Growl.Curve = 1.3f;
				Growl.Fm = 0.2f;
				Growl.Attack = 1.8f;
				Growl.Send = 0.4f;
				Play(Growl, 0.1f);
				FSwellSpec Dread;
				Dread.Count = 4;
				Dread.Freq[0] = MidiToHz(RootMidi - 24.0f);
				Dread.Freq[1] = MidiToHz(RootMidi - 17.0f);
				Dread.Freq[2] = MidiToHz(RootMidi - 12.0f);
				Dread.Freq[3] = MidiToHz(RootMidi - 11.0f);
				Dread.Amp = 0.045f;
				Dread.Attack = 1.9f;
				Dread.Hold = 0.4f;
				Dread.Release = 1.2f;
				Dread.Bright = 1.0f;
				Dread.Send = 0.6f;
				Play(Dread);
				// The second blow.
				const float Then = 2.4f;
				FSweepSpec Blow = ToneSweep(0.58f, 135.0f, 30.0f, 0.25f, 0.08f, 1.6f, 0.5f);
				Blow.Attack = 0.003f;
				Blow.Send = 0.5f;
				Blow.Echo = 0.3f;
				Play(Blow, Then);
				FSweepSpec Snap = NoiseSweep(0.36f, Filter_High, 3500.0f, 1500.0f, 0.05f, 0.8f, 0.006f, 0.1f);
				Snap.Attack = 0.0005f;
				Snap.Echo = 0.4f;
				Play(Snap, Then);
				FSweepSpec Wash = NoiseSweep(0.42f, Filter_Band, 1500.0f, 240.0f, 0.4f, 0.7f, 0.05f, 0.9f);
				Wash.Send = 0.6f;
				Wash.Echo = 0.4f;
				Play(Wash, Then);
				FSwellSpec Braam;
				Braam.Count = 5;
				Braam.Freq[0] = MidiToHz(RootMidi - 24.0f);
				Braam.Freq[1] = MidiToHz(RootMidi - 12.0f);
				Braam.Freq[2] = MidiToHz(RootMidi - 5.0f);
				Braam.Freq[3] = MidiToHz(RootMidi);
				Braam.Freq[4] = MidiToHz(RootMidi + 1.0f);
				Braam.Amp = 0.06f;
				Braam.Attack = 0.05f;
				Braam.Hold = 0.8f;
				Braam.Release = 2.0f;
				Braam.Bright = 1.0f;
				Braam.Delay = Then;
				Braam.Send = 0.6f;
				Play(Braam);
				Duck(0.0f, 0.5f);
				break;
			}
			case ECue::BossPhase:
			{
				// It gets worse: a blow, a short hard chord, and a horn climbing (to the fifth; to the
				// octave for the last phase).
				const bool bLast = Event.A > 2.5f;
				FSweepSpec Blow = ToneSweep(0.55f, 140.0f, 32.0f, 0.2f, 0.06f, 0.9f, 0.5f);
				Blow.Attack = 0.003f;
				Blow.Send = 0.4f;
				Blow.Echo = 0.3f;
				Play(Blow);
				FSweepSpec Snap = NoiseSweep(0.34f, Filter_High, 3500.0f, 1500.0f, 0.05f, 0.8f, 0.006f, 0.09f);
				Snap.Attack = 0.0005f;
				Snap.Echo = 0.4f;
				Play(Snap);
				FSweepSpec Wash = NoiseSweep(0.34f, Filter_Band, 1400.0f, 260.0f, 0.3f, 0.7f, 0.04f, 0.6f);
				Wash.Send = 0.5f;
				Wash.Echo = 0.4f;
				Play(Wash);
				FSwellSpec Braam;
				Braam.Count = bLast ? 5 : 4;
				Braam.Freq[0] = MidiToHz(RootMidi - 24.0f);
				Braam.Freq[1] = MidiToHz(RootMidi - 12.0f);
				Braam.Freq[2] = MidiToHz(RootMidi - 5.0f);
				Braam.Freq[3] = MidiToHz(RootMidi + 1.0f);
				Braam.Freq[4] = MidiToHz(RootMidi + 7.0f);
				Braam.Amp = 0.058f;
				Braam.Attack = 0.03f;
				Braam.Hold = 0.4f;
				Braam.Release = 1.3f;
				Braam.Bright = 1.0f;
				Braam.Send = 0.55f;
				Play(Braam);
				FSweepSpec Horn = ToneSweep(0.13f, MidiToHz(RootMidi), MidiToHz(RootMidi + (bLast ? 12.0f : 7.0f)), 0.45f, 0.42f, 0.25f, 1.0f);
				Horn.Curve = 1.2f;
				Horn.Fm = 0.01f;
				Horn.Attack = 0.05f;
				Horn.Send = 0.5f;
				Horn.Echo = 0.4f;
				Play(Horn, 0.12f);
				for (int32_t i = 0; i < 4; ++i)
				{
					FBellSpec Piece;
					Piece.Timbre = Timbre_Plate;
					Piece.Freq = Random.Range(300.0f, 1100.0f);
					Piece.Amp = Random.Range(0.04f, 0.08f);
					Piece.Decay = Random.Range(0.1f, 0.3f);
					Piece.Attack = 0.001f;
					Piece.Pan = Random.Range(-0.9f, 0.9f);
					Piece.Send = 0.5f;
					Piece.Echo = 0.3f;
					Play(Piece, Random.Range(0.1f, 0.6f));
				}
				Duck(0.0f, 0.45f);
				break;
			}
			case ECue::BossDown:
			{
				// The long fall: it is hit, groans down three octaves while it blows apart from the
				// inside, one last enormous blast, and then the chord of home, major, with bells climbing.
				FSweepSpec First = ToneSweep(0.5f, 480.0f, 110.0f, 0.2f, 0.05f, 0.7f, 0.4f);
				First.ToneRatio = 0.28f;
				First.Noise = 0.42f;
				First.Filter = Filter_Low;
				First.Q = 0.8f;
				First.Send = 0.4f;
				First.Echo = 0.3f;
				Play(First);
				FSweepSpec Snap = NoiseSweep(0.36f, Filter_High, 3800.0f, 1600.0f, 0.05f, 0.8f, 0.006f, 0.1f);
				Snap.Attack = 0.0005f;
				Snap.Echo = 0.4f;
				Play(Snap);
				FSweepSpec Groan = ToneSweep(0.2f, 300.0f, 38.0f, 2.3f, 1.9f, 0.5f, 1.0f);
				Groan.Curve = 0.9f;
				Groan.Fm = 0.12f;
				Groan.Noise = 0.3f;
				Groan.Q = 2.5f;
				Groan.Attack = 0.03f;
				Groan.Pan0 = -0.3f;
				Groan.Pan1 = 0.3f;
				Groan.Send = 0.5f;
				Groan.Echo = 0.3f;
				Play(Groan, 0.05f);
				static const float Blasts[6] = { 0.3f, 0.58f, 0.92f, 1.2f, 1.5f, 1.76f };
				for (int32_t i = 0; i < 6; ++i)
				{
					const float Pan = Random.Range(-0.8f, 0.8f);
					const float Tune = Random.Range(0.8f, 1.25f);
					FSweepSpec Pop = ToneSweep(0.34f, 460.0f * Tune, 130.0f, 0.12f, 0.03f, 0.4f, 0.35f);
					Pop.ToneRatio = 0.27f;
					Pop.Noise = 0.36f;
					Pop.Filter = Filter_Low;
					Pop.Q = 0.8f;
					Pop.Pan0 = Pop.Pan1 = 0.5f * Pan;
					Pop.Send = 0.35f;
					Pop.Echo = 0.3f;
					Play(Pop, Blasts[i]);
					FSweepSpec Spit = NoiseSweep(0.26f, Filter_High, 3600.0f * Tune, 1700.0f, 0.04f, 0.8f, 0.004f, 0.08f);
					Spit.Attack = 0.0005f;
					Spit.Pan0 = Spit.Pan1 = Pan;
					Spit.Send = 0.4f;
					Spit.Echo = 0.35f;
					Play(Spit, Blasts[i]);
				}
				for (int32_t i = 0; i < 10; ++i)
				{
					FBellSpec Piece;
					Piece.Timbre = (i & 1) ? Timbre_Plate : Timbre_Beam;
					Piece.Freq = Random.Range(200.0f, 1200.0f);
					Piece.Amp = Random.Range(0.04f, 0.09f);
					Piece.Decay = Random.Range(0.12f, 0.45f);
					Piece.Attack = 0.001f;
					Piece.Pan = Random.Range(-0.9f, 0.9f);
					Piece.Send = 0.5f;
					Piece.Echo = 0.3f;
					Play(Piece, Random.Range(0.3f, 3.2f));
				}
				const float Then = 2.15f;
				FSweepSpec Last = ToneSweep(0.6f, 520.0f, 96.0f, 0.34f, 0.08f, 1.8f, 0.5f);
				Last.ToneRatio = 0.29f;
				Last.Noise = 0.5f;
				Last.Filter = Filter_Low;
				Last.Q = 0.8f;
				Last.Attack = 0.003f;
				Last.Send = 0.5f;
				Last.Echo = 0.3f;
				Play(Last, Then);
				FSweepSpec Wash = NoiseSweep(0.5f, Filter_Band, 1600.0f, 200.0f, 0.5f, 0.7f, 0.06f, 0.9f);
				Wash.Send = 0.6f;
				Wash.Echo = 0.4f;
				Play(Wash, Then);
				FSweepSpec Rip = NoiseSweep(0.36f, Filter_High, 4200.0f, 1500.0f, 0.06f, 0.8f, 0.008f, 0.12f);
				Rip.Attack = 0.0005f;
				Rip.Echo = 0.4f;
				Play(Rip, Then);
				FSwellSpec Home;
				static const float Notes[8] = { -24.0f, -17.0f, -12.0f, -5.0f, 0.0f, 4.0f, 7.0f, 12.0f };
				Home.Count = 8;
				for (int32_t i = 0; i < 8; ++i)
				{
					Home.Freq[i] = MidiToHz(RootMidi + Notes[i]);
				}
				Home.Amp = 0.046f;
				Home.Attack = 0.45f;
				Home.Hold = 1.3f;
				Home.Release = 3.6f;
				Home.Strum = 0.04f;
				Home.Bright = 0.6f;
				Home.Delay = Then + 0.2f;
				Home.Send = 0.8f;
				Play(Home);
				static const float Climb[7] = { 12.0f, 16.0f, 19.0f, 24.0f, 28.0f, 31.0f, 36.0f };
				for (int32_t i = 0; i < 7; ++i)
				{
					FBellSpec Bell;
					Bell.Timbre = Timbre_Glass;
					Bell.Freq = MidiToHz(RootMidi + Climb[i]);
					Bell.Amp = 0.09f - 0.006f * static_cast<float>(i);
					Bell.Decay = 2.8f;
					Bell.Pan = -0.6f + 0.2f * static_cast<float>(i);
					Bell.Send = 0.9f;
					Bell.Echo = 0.35f;
					Play(Bell, Then + 0.45f + 0.12f * static_cast<float>(i));
				}
				PadLift = 1.0f;
				Duck(0.0f, 0.6f);
				break;
			}

			// --- Progression and story ---
			case ECue::AugmentFound:
			{
				// The biggest reward in the game: a part taken up (a ratchet turning under the notes),
				// four brass notes climbing the chord, and on the last one it locks home: a heavy latch,
				// the whole section holding the chord, and glass running up out of it.
				const float Third = ScaleSemis(bAmber, 2);
				const float Steps[4] = { 0.0f, 7.0f, 12.0f, 12.0f + Third };
				const float When[4] = { 0.0f, 0.17f, 0.34f, 0.53f };
				for (int32_t i = 0; i < 4; ++i)
				{
					const bool bLast = i == 3;
					FBrassSpec Note;
					Note.Freq = MidiToHz(RootMidi + Steps[i]);
					Note.Amp = bLast ? 0.2f : 0.42f;
					Note.Attack = 0.022f;
					Note.Hold = bLast ? 0.8f : 0.1f;
					Note.Release = bLast ? 1.1f : 0.22f;
					Note.Bright = bLast ? 7.0f : 6.0f;
					Note.Pan = -0.2f + 0.13f * static_cast<float>(i);
					Note.Send = 0.5f;
					Note.Echo = bLast ? 0.3f : 0.15f;
					Play(Note, When[i]);
					// The octave below, for weight.
					Note.Freq *= 0.5f;
					Note.Amp *= 0.6f;
					Note.Bright = 5.0f;
					Note.Pan = -Note.Pan;
					Play(Note, When[i]);
				}
				// The rest of the section comes in under the last note.
				const float Under[3] = { -12.0f, 0.0f, 7.0f };
				for (int32_t i = 0; i < 3; ++i)
				{
					FBrassSpec Note;
					Note.Freq = MidiToHz(RootMidi + Under[i]);
					Note.Amp = 0.105f;
					Note.Attack = 0.03f;
					Note.Hold = 0.8f;
					Note.Release = 1.1f;
					Note.Bright = 5.0f;
					Note.Pan = -0.45f + 0.45f * static_cast<float>(i);
					Note.Send = 0.55f;
					Note.Echo = 0.25f;
					Play(Note, When[3]);
				}
				// The mechanism: a ratchet between the notes...
				for (int32_t i = 0; i < 3; ++i)
				{
					FSweepSpec Click = NoiseSweep(0.32f, Filter_Band, 1900.0f + 350.0f * static_cast<float>(i), 1500.0f + 300.0f * static_cast<float>(i), 0.008f, 5.0f, 0.0f, 0.02f);
					Click.Attack = 0.0005f;
					Click.Pan0 = Click.Pan1 = (i & 1) ? 0.3f : -0.3f;
					Click.Send = 0.25f;
					Play(Click, 0.085f + 0.17f * static_cast<float>(i));
				}
				// ...and the lock: latch, bolt, and the floor answering.
				FSweepSpec Latch = NoiseSweep(0.34f, Filter_Band, 2400.0f, 1200.0f, 0.02f, 2.2f, 0.003f, 0.05f);
				Latch.Attack = 0.0005f;
				Latch.Echo = 0.3f;
				Play(Latch, When[3] - 0.035f);
				FSweepSpec Bolt = ToneSweep(0.42f, 210.0f, 58.0f, 0.06f, 0.015f, 0.22f, 0.35f);
				Bolt.Noise = 0.22f;
				Bolt.Filter = Filter_Low;
				Bolt.Q = 0.8f;
				Bolt.Send = 0.3f;
				Bolt.Echo = 0.25f;
				Play(Bolt, When[3]);
				FSweepSpec Floor = ToneSweep(0.3f, 110.0f, MidiToHz(RootMidi - 36.0f), 0.12f, 0.05f, 0.9f, 0.2f);
				Floor.Send = 0.3f;
				Play(Floor, When[3]);
				for (int32_t i = 0; i < 6; ++i)
				{
					FBellSpec Glint;
					Glint.Timbre = Timbre_Glass;
					Glint.Freq = MidiToHz(RootMidi + 24.0f + ScaleSemis(bAmber, i < 5 ? i : 5));
					Glint.Amp = 0.06f - 0.004f * static_cast<float>(i);
					Glint.Decay = i == 5 ? 2.2f : 1.2f;
					Glint.Pan = -0.6f + 0.24f * static_cast<float>(i);
					Glint.Send = 0.8f;
					Glint.Echo = 0.3f;
					Play(Glint, When[3] + 0.16f + 0.075f * static_cast<float>(i));
				}
				PadLift = 1.0f;
				Duck(0.0f, 0.45f);
				break;
			}
			case ECue::LumenGained:
			{
				// A trickle of light into the meter: one to four tiny notes, running on up the scale
				// from wherever the last trickle stopped. Every mote and every kill sends one.
				if (SinceLumen < 0.055f)
				{
					break;
				}
				SinceLumen = 0.0f;
				const int32_t Notes = Event.A >= 20.0f ? 4 : (Event.A >= 5.0f ? 3 : (Event.A >= 2.0f ? 2 : 1));
				for (int32_t i = 0; i < Notes; ++i)
				{
					FBellSpec Drop;
					Drop.Timbre = Timbre_Pure;
					Drop.Freq = MidiToHz(RootMidi + 24.0f + ScaleSemis(bAmber, 2 + LumenStep + i));
					Drop.Amp = 0.034f - 0.004f * static_cast<float>(i);
					Drop.Decay = 0.16f;
					Drop.Attack = 0.002f;
					Drop.Pan = UiRandom.Range(-0.45f, 0.45f);
					Drop.Send = 0.3f;
					Play(Drop, 0.038f * static_cast<float>(i));
				}
				LumenStep = (LumenStep + 1) % 5;
				break;
			}
			case ECue::LampLine:
			{
				// An old intercom opening: the carrier catching, two warm notes (a fourth up), and then
				// the line itself, a soft blip per character (Control plays those).
				FSweepSpec Catch = NoiseSweep(0.09f, Filter_Band, 2100.0f, 1500.0f, 0.03f, 2.5f, 0.012f, 0.05f);
				Catch.Send = 0.2f;
				Play(Catch);
				FSweepSpec Note = ToneSweep(0.085f, MidiToHz(RootMidi + 7.0f), MidiToHz(RootMidi + 7.0f), 0.1f, 0.075f, 0.1f, 0.55f);
				Note.Curve = 1.0f;
				Note.Fm = 0.006f;
				Note.Attack = 0.01f;
				Note.Send = 0.3f;
				Note.Echo = 0.15f;
				Play(Note, 0.03f);
				Note.F0 = Note.F1 = MidiToHz(RootMidi + 12.0f);
				Note.Hold = 0.1f;
				Note.Decay = 0.3f;
				Play(Note, 0.15f);
				FBellSpec Warmth;
				Warmth.Timbre = Timbre_Warm;
				Warmth.Freq = MidiToHz(RootMidi);
				Warmth.Amp = 0.05f;
				Warmth.Decay = 0.6f;
				Warmth.Attack = 0.012f;
				Warmth.Send = 0.35f;
				Play(Warmth, 0.15f);
				TalkLeft = static_cast<int32_t>(Clamp(Event.A, 0.0f, 240.0f));
				TalkTimer = 0.42f;
				break;
			}
			case ECue::MirrorFlash:
			{
				// The mirror plate throws a hit back: a flash of glass.
				const float Pan = Clamp(Event.A, -1.0f, 1.0f);
				const float Near = Lerp(0.5f, 1.0f, Clamp01(Event.B));
				FBellSpec Ping;
				Ping.Timbre = Timbre_Crystal;
				Ping.Freq = MidiToHz(RootMidi + 31.0f);
				Ping.Amp = 0.12f * Near;
				Ping.Decay = 0.55f;
				Ping.Attack = 0.001f;
				Ping.Pan = 0.7f * Pan;
				Ping.Send = 0.5f;
				Ping.Echo = 0.35f;
				Play(Ping);
				Ping.Timbre = Timbre_Glass;
				Ping.Freq = MidiToHz(RootMidi + 24.0f);
				Ping.Amp = 0.09f * Near;
				Ping.Decay = 0.8f;
				Play(Ping);
				FSweepSpec Flash = NoiseSweep(0.2f * Near, Filter_High, 6500.0f, 9500.0f, 0.03f, 0.8f, 0.002f, 0.05f);
				Flash.Attack = 0.0006f;
				Flash.Pan0 = Flash.Pan1 = 0.7f * Pan;
				Flash.Send = 0.4f;
				Flash.Echo = 0.3f;
				Play(Flash);
				break;
			}

			// --- The screens. All of it sits well under the game's own cues. ---
			case ECue::UiHover:
			{
				// The pointer crossing a button: a tick of glass, alternating between two notes so a
				// sweep down a list patters instead of buzzing.
				if (SinceHover < 0.05f)
				{
					break;
				}
				SinceHover = 0.0f;
				bHoverFlip = !bHoverFlip;
				FBellSpec Tick;
				Tick.Timbre = Timbre_Pure;
				Tick.Freq = MidiToHz(RootMidi + (bHoverFlip ? 24.0f : 26.0f));
				Tick.Amp = 0.02f;
				Tick.Decay = 0.07f;
				Tick.Attack = 0.002f;
				Tick.Send = 0.15f;
				Play(Tick);
				break;
			}
			case ECue::UiPress:
			case ECue::UiBack:
			{
				// A switch thrown, and two notes: root to fifth going in, fifth to root (an octave
				// lower, softer) coming back out.
				const bool bBack = Event.Cue == ECue::UiBack;
				FSweepSpec Click = NoiseSweep(bBack ? 0.13f : 0.2f, Filter_Band, bBack ? 1700.0f : 2700.0f, bBack ? 1100.0f : 1800.0f, 0.012f, 3.0f, 0.0f, 0.025f);
				Click.Attack = 0.0006f;
				Click.Send = 0.12f;
				Play(Click);
				FSweepSpec Body = ToneSweep(bBack ? 0.07f : 0.1f, bBack ? 170.0f : 230.0f, bBack ? 110.0f : 150.0f, 0.03f, 0.0f, 0.06f);
				Body.Send = 0.08f;
				Play(Body);
				FBellSpec Tone;
				Tone.Timbre = Timbre_Warm;
				Tone.Attack = 0.003f;
				Tone.Send = 0.22f;
				Tone.Freq = MidiToHz(RootMidi + (bBack ? 7.0f : 12.0f));
				Tone.Amp = bBack ? 0.045f : 0.06f;
				Tone.Decay = 0.2f;
				Play(Tone, 0.004f);
				Tone.Freq = MidiToHz(RootMidi + (bBack ? 0.0f : 19.0f));
				Tone.Amp = bBack ? 0.04f : 0.05f;
				Tone.Decay = bBack ? 0.3f : 0.26f;
				Play(Tone, 0.055f);
				break;
			}
			case ECue::UiOpen:
			{
				// A screen arriving: a breath of air and an open chord laid down softly.
				FSweepSpec Air = NoiseSweep(0.07f, Filter_Band, 600.0f, 3000.0f, 0.16f, 1.4f, 0.02f, 0.13f);
				Air.Curve = 1.2f;
				Air.Attack = 0.1f;
				Air.Pan0 = -0.25f;
				Air.Pan1 = 0.25f;
				Air.Send = 0.25f;
				Play(Air);
				static const float Notes[3] = { 12.0f, 19.0f, 26.0f };
				for (int32_t i = 0; i < 3; ++i)
				{
					FBellSpec Note;
					Note.Timbre = i == 0 ? Timbre_Warm : Timbre_Pure;
					Note.Freq = MidiToHz(RootMidi + Notes[i]);
					Note.Amp = 0.045f - 0.01f * static_cast<float>(i);
					Note.Decay = 0.6f;
					Note.Attack = 0.006f;
					Note.Pan = -0.3f + 0.3f * static_cast<float>(i);
					Note.Send = 0.35f;
					Play(Note, 0.07f + 0.035f * static_cast<float>(i));
				}
				break;
			}
			case ECue::UiDeny:
			{
				// No: two blunt, low notes, stepping down.
				FSweepSpec Buzz = ToneSweep(0.07f, MidiToHz(RootMidi - 12.0f), MidiToHz(RootMidi - 12.0f), 0.05f, 0.05f, 0.035f, 1.0f);
				Buzz.Attack = 0.004f;
				Buzz.Send = 0.12f;
				Play(Buzz);
				Buzz.F0 = Buzz.F1 = MidiToHz(RootMidi - 12.0f + ScaleSemis(bAmber, -1));
				Buzz.Hold = 0.07f;
				Play(Buzz, 0.11f);
				FSweepSpec Knock = NoiseSweep(0.1f, Filter_Band, 900.0f, 600.0f, 0.015f, 2.0f, 0.0f, 0.03f);
				Knock.Send = 0.1f;
				Play(Knock);
				break;
			}
			case ECue::UiInstall:
			case ECue::UiRemove:
			{
				const bool bRemove = Event.Cue == ECue::UiRemove;
				if (bRemove)
				{
					// Unbolted: the ratchet backing off, the part coming free, its power running down.
					for (int32_t i = 0; i < 2; ++i)
					{
						FSweepSpec Click = NoiseSweep(0.32f, Filter_Band, 2300.0f - 400.0f * static_cast<float>(i), 1800.0f - 300.0f * static_cast<float>(i), 0.008f, 5.0f, 0.0f, 0.018f);
						Click.Attack = 0.0005f;
						Click.Send = 0.15f;
						Play(Click, 0.065f * static_cast<float>(i));
					}
					FSweepSpec Free = ToneSweep(0.17f, 150.0f, 70.0f, 0.05f, 0.01f, 0.12f, 0.3f);
					Free.Noise = 0.1f;
					Free.Filter = Filter_Low;
					Free.Q = 0.8f;
					Play(Free, 0.13f);
					FSweepSpec Down = ToneSweep(0.055f, MidiToHz(RootMidi), MidiToHz(RootMidi - 12.0f), 0.32f, 0.08f, 0.2f, 0.7f);
					Down.Curve = 0.8f;
					Down.Fm = 0.004f;
					Down.Attack = 0.02f;
					Down.Send = 0.25f;
					Play(Down, 0.14f);
					break;
				}
				// Bolted on: a ratchet tightening (each click closer and higher), the part seating
				// with a clunk, its power coming up an octave, and a chime when it is live.
				static const float Clicks[5] = { 0.0f, 0.075f, 0.14f, 0.195f, 0.24f };
				for (int32_t i = 0; i < 5; ++i)
				{
					const float Freq = 1700.0f + 280.0f * static_cast<float>(i);
					FSweepSpec Click = NoiseSweep(0.4f + 0.04f * static_cast<float>(i), Filter_Band, Freq, Freq * 0.8f, 0.008f, 5.0f, 0.0f, 0.018f);
					Click.Attack = 0.0005f;
					Click.Pan0 = Click.Pan1 = (i & 1) ? 0.18f : -0.18f;
					Click.Send = 0.15f;
					Play(Click, Clicks[i]);
				}
				FSweepSpec Clunk = ToneSweep(0.27f, 190.0f, 62.0f, 0.05f, 0.012f, 0.16f, 0.3f);
				Clunk.Noise = 0.2f;
				Clunk.Filter = Filter_Low;
				Clunk.Q = 0.8f;
				Clunk.Send = 0.18f;
				Play(Clunk, 0.3f);
				FSweepSpec Seat = NoiseSweep(0.18f, Filter_Band, 1400.0f, 650.0f, 0.03f, 1.2f, 0.004f, 0.06f);
				Seat.Send = 0.2f;
				Play(Seat, 0.3f);
				FSweepSpec Power = ToneSweep(0.085f, MidiToHz(RootMidi - 12.0f), MidiToHz(RootMidi), 0.5f, 0.16f, 0.4f, 0.8f);
				Power.Curve = 1.4f;
				Power.Fm = 0.004f;
				Power.Attack = 0.32f;
				Power.Send = 0.3f;
				Play(Power, 0.31f);
				FBellSpec Live;
				Live.Timbre = Timbre_Warm;
				Live.Attack = 0.004f;
				Live.Send = 0.4f;
				Live.Echo = 0.15f;
				Live.Freq = MidiToHz(RootMidi + 12.0f);
				Live.Amp = 0.08f;
				Live.Decay = 0.8f;
				Play(Live, 0.82f);
				Live.Freq = MidiToHz(RootMidi + 19.0f);
				Live.Amp = 0.06f;
				Live.Pan = 0.25f;
				Play(Live, 0.86f);
				break;
			}
			case ECue::UiBuy:
			{
				// A filament node lights: an arc of light climbing two octaves, fizzing as it goes,
				// and the glass ringing where it lands.
				FSweepSpec Arc = ToneSweep(0.085f, MidiToHz(RootMidi), MidiToHz(RootMidi + 24.0f), 0.36f, 0.03f, 0.16f, 0.35f);
				Arc.Curve = 0.8f;
				Arc.Fm = 0.006f;
				Arc.Attack = 0.06f;
				Arc.Pan0 = -0.35f;
				Arc.Pan1 = 0.3f;
				Arc.Send = 0.35f;
				Arc.Echo = 0.2f;
				Play(Arc);
				FSweepSpec Fizz = NoiseSweep(0.07f, Filter_High, 3000.0f, 9000.0f, 0.36f, 0.9f, 0.03f, 0.14f);
				Fizz.Attack = 0.22f;
				Fizz.Pan0 = -0.35f;
				Fizz.Pan1 = 0.3f;
				Play(Fizz);
				const float Land[3] = { 24.0f, 24.0f + ScaleSemis(bAmber, 2), 31.0f };
				for (int32_t i = 0; i < 3; ++i)
				{
					FBellSpec Ring;
					Ring.Timbre = Timbre_Glass;
					Ring.Freq = MidiToHz(RootMidi + Land[i]);
					Ring.Amp = 0.085f - 0.018f * static_cast<float>(i);
					Ring.Decay = 0.9f;
					Ring.Pan = 0.3f - 0.25f * static_cast<float>(i);
					Ring.Send = 0.5f;
					Ring.Echo = 0.25f;
					Play(Ring, 0.35f + 0.045f * static_cast<float>(i));
				}
				FBellSpec Glow;
				Glow.Timbre = Timbre_Warm;
				Glow.Freq = MidiToHz(RootMidi);
				Glow.Amp = 0.06f;
				Glow.Decay = 0.7f;
				Glow.Attack = 0.01f;
				Glow.Send = 0.4f;
				Play(Glow, 0.35f);
				break;
			}
			case ECue::PanelIn:
			{
				// A story panel arrives: a blow from the floor, a dark wash, and a low chord left
				// hanging. Four panels in a row get four different hits: on home; on home with a girder
				// ringing and the ninth on top; a fourth down, on a struck plate; and a fourth up,
				// with two warm notes above it, opening towards what comes next.
				const int32_t Which = static_cast<int32_t>(Clamp(Event.A, 0.0f, 1000.0f)) & 3;
				static const float Roots[4] = { 0.0f, 0.0f, -5.0f, 5.0f };
				static const float Tops[4] = { 19.0f, 14.0f, 19.0f, 16.0f };
				const float Bass = RootMidi - 24.0f + Roots[Which];
				const float Land = MidiToHz(Bass - (Which == 2 ? 0.0f : 12.0f));    // D1, D1, A1, G1
				FSweepSpec Boom = ToneSweep(0.27f, Land * 3.0f, Land, 0.22f, 0.07f, Which == 1 ? 1.5f : 1.2f, 0.4f);
				Boom.Attack = 0.004f;
				Boom.Send = 0.4f;
				Boom.Echo = 0.2f;
				Play(Boom);
				FSweepSpec Crack = NoiseSweep(0.14f, Filter_Band, 1500.0f + 200.0f * static_cast<float>(Which), 480.0f, 0.07f, 0.9f, 0.008f, 0.16f);
				Crack.Send = 0.45f;
				Crack.Echo = 0.3f;
				Play(Crack);
				FSweepSpec Wash = NoiseSweep(0.14f, Filter_Band, 1000.0f, 190.0f, 0.5f, 0.7f, 0.04f, 0.9f);
				Wash.Pan0 = (Which & 1) ? 0.3f : -0.3f;
				Wash.Pan1 = -Wash.Pan0;
				Wash.Send = 0.55f;
				Wash.Echo = 0.3f;
				Play(Wash);
				FSwellSpec Chord;
				Chord.Count = 4;
				Chord.Freq[0] = MidiToHz(Bass);
				Chord.Freq[1] = MidiToHz(Bass + 7.0f);
				Chord.Freq[2] = MidiToHz(Bass + 12.0f);
				Chord.Freq[3] = MidiToHz(Bass + Tops[Which]);
				Chord.Amp = 0.03f;
				Chord.Attack = 0.03f;
				Chord.Hold = 0.3f;
				Chord.Release = 2.4f;
				Chord.Bright = 0.75f;
				Chord.Send = 0.65f;
				Play(Chord);
				FBellSpec Ring;
				Ring.Attack = 0.003f;
				Ring.Send = 0.7f;
				Ring.Echo = 0.35f;
				if (Which == 1)
				{
					Ring.Timbre = Timbre_Beam;
					Ring.Freq = MidiToHz(RootMidi - 24.0f);
					Ring.Amp = 0.06f;
					Ring.Decay = 2.6f;
					Play(Ring);
				}
				else if (Which == 2)
				{
					Ring.Timbre = Timbre_Plate;
					Ring.Freq = MidiToHz(RootMidi - 17.0f);
					Ring.Amp = 0.045f;
					Ring.Decay = 1.6f;
					Ring.Pan = -0.3f;
					Play(Ring);
				}
				else if (Which == 3)
				{
					Ring.Timbre = Timbre_Warm;
					Ring.Freq = MidiToHz(RootMidi + 7.0f);
					Ring.Amp = 0.045f;
					Ring.Decay = 1.8f;
					Ring.Pan = 0.25f;
					Play(Ring, 0.05f);
					Ring.Freq = MidiToHz(RootMidi + 14.0f);
					Ring.Amp = 0.034f;
					Ring.Pan = -0.25f;
					Play(Ring, 0.17f);
				}
				Duck(0.0f, 0.3f);
				break;
			}
			case ECue::PanelText:
			{
				// The caption being typed: the softest tick there is, never twice the same.
				if (SinceType < 0.028f)
				{
					break;
				}
				SinceType = 0.0f;
				const float Freq = UiRandom.Range(2500.0f, 3500.0f);
				FSweepSpec Key = NoiseSweep(0.045f, Filter_Band, Freq, Freq * 0.8f, 0.006f, 3.5f, 0.0f, 0.016f);
				Key.Attack = 0.0005f;
				Key.Pan0 = Key.Pan1 = UiRandom.Range(-0.25f, 0.25f);
				Key.Send = 0.08f;
				Play(Key);
				break;
			}
			case ECue::UiStart:
			{
				// Leaving for a level: the chord swells up from the floor, air rushes in, and it all
				// lands on one blow and a ring of glass.
				const float Notes[6] = { -24.0f, -17.0f, -12.0f, -5.0f, 0.0f, ScaleSemis(bAmber, 2) };
				FSwellSpec Chord;
				Chord.Count = 6;
				for (int32_t i = 0; i < 6; ++i)
				{
					Chord.Freq[i] = MidiToHz(RootMidi + Notes[i]);
				}
				Chord.Amp = 0.03f;
				Chord.Attack = 0.85f;
				Chord.Hold = 0.3f;
				Chord.Release = 1.7f;
				Chord.Bright = 0.75f;
				Chord.Send = 0.65f;
				Play(Chord);
				FSweepSpec Rush = NoiseSweep(0.14f, Filter_Band, 300.0f, 5200.0f, 0.95f, 1.6f, 0.04f, 0.12f);
				Rush.Curve = 1.3f;
				Rush.Attack = 0.9f;
				Rush.Send = 0.4f;
				Play(Rush);
				FSweepSpec Rise = ToneSweep(0.06f, MidiToHz(RootMidi - 12.0f), MidiToHz(RootMidi), 0.95f, 0.05f, 0.1f, 0.5f);
				Rise.Curve = 1.3f;
				Rise.Attack = 0.85f;
				Rise.Send = 0.4f;
				Play(Rise);
				const float Then = 0.98f;
				FSweepSpec Blow = ToneSweep(0.26f, 150.0f, 44.0f, 0.09f, 0.02f, 0.6f, 0.3f);
				Blow.Send = 0.35f;
				Blow.Echo = 0.2f;
				Play(Blow, Then);
				FSweepSpec Snap = NoiseSweep(0.14f, Filter_Band, 2200.0f, 900.0f, 0.04f, 1.0f, 0.005f, 0.1f);
				Snap.Echo = 0.3f;
				Play(Snap, Then);
				static const float Ring[3] = { 12.0f, 19.0f, 24.0f };
				for (int32_t i = 0; i < 3; ++i)
				{
					FBellSpec Glass;
					Glass.Timbre = Timbre_Glass;
					Glass.Freq = MidiToHz(RootMidi + Ring[i]);
					Glass.Amp = 0.055f - 0.009f * static_cast<float>(i);
					Glass.Decay = 1.6f;
					Glass.Pan = -0.4f + 0.4f * static_cast<float>(i);
					Glass.Send = 0.7f;
					Glass.Echo = 0.3f;
					Play(Glass, Then + 0.02f * static_cast<float>(i));
				}
				PadLift = 1.0f;
				Duck(0.0f, 0.3f);
				break;
			}
			}
		}

		// ---- render ----

		/** Interleaved stereo. */
		void Process(float* Out, int32_t NumFrames)
		{
			for (int32_t Frame = 0; Frame < NumFrames; ++Frame)
			{
				float L, R;
				if (Warp > 0.0005f)
				{
					// Overdrive: the world is rendered slower than it is played, like a tape held back.
					// Every pitch, every decay and the music's tempo drop together; then it goes under water.
					WarpPos += 1.0f - (1.0f - OverdriveRate) * Warp;
					if (WarpPos >= 1.0f)
					{
						WarpPos -= 1.0f;
						WarpFrom[0] = WarpTo[0];
						WarpFrom[1] = WarpTo[1];
						Generate(WarpTo[0], WarpTo[1]);
					}
					L = Lerp(WarpFrom[0], WarpTo[0], WarpPos);
					R = Lerp(WarpFrom[1], WarpTo[1], WarpPos);
					WaterLp[0].Process(L);
					WaterLp[1].Process(R);
					const float Wet = 0.88f * Clamp01(Warp * 3.0f);
					L = Lerp(L, WaterLp[0].Low, Wet);
					R = Lerp(R, WaterLp[1].Low, Wet);
				}
				else
				{
					Generate(L, R);
					WarpTo[0] = L;
					WarpTo[1] = R;
					WarpPos = 1.0f;
				}
				const float Gain = Mix.Master * Volume * MasterFade * MasterGain;
				L *= Gain;
				R *= Gain;
				Glue.Process(L, R);
				Limiter.Process(L, R);
				Out[2 * Frame] = L;
				Out[2 * Frame + 1] = R;
			}
		}

	private:
		/** One frame of everything, before the master gain and the limiter. */
		void Generate(float& OutL, float& OutR)
		{
			if (--ControlCountdown <= 0)
			{
				ControlCountdown = ControlSamples;
				Control();
			}

			FBusFrame Bus[Bus_Num];
			TickAmbience(Bus[Bus_Ambience]);
			TickPad(Bus[Bus_Music]);
			TickCombat(Bus[Bus_Music], Bus[Bus_Hit]);
			TickRobot(Bus[Bus_Sfx]);

			for (FBell& Bell : Bells)
			{
				if (Bell.bActive)
				{
					Bus[Bell.Bus].Add(Bell.Tick(), Bell.GainL, Bell.GainR, Bell.Send, Bell.Echo);
				}
			}
			for (FSweep& Sweep : Sweeps)
			{
				if (Sweep.bActive)
				{
					Bus[Sweep.Spec.Bus].Add(Sweep.Tick(), Sweep.GainL, Sweep.GainR, Sweep.Spec.Send, Sweep.Spec.Echo);
				}
			}
			for (FSwell& Swell : Swells)
			{
				if (Swell.bActive)
				{
					float L, R;
					Swell.Tick(L, R);
					FBusFrame& To = Bus[Swell.Spec.Bus];
					To.DryL += L;
					To.DryR += R;
					To.RevL += L * Swell.Spec.Send;
					To.RevR += R * Swell.Spec.Send;
				}
			}
			for (FLamp& Lamp : Lamps)
			{
				if (Lamp.bActive)
				{
					Bus[Bus_Sfx].Add(Lamp.Tick(SampleRate) * 0.5f, Lamp.GainL, Lamp.GainR, 0.45f, 0.1f);
				}
			}
			for (FBrass& Horn : Brass)
			{
				if (Horn.bActive)
				{
					Bus[Bus_Sfx].Add(Horn.Tick(), Horn.GainL, Horn.GainR, Horn.Spec.Send, Horn.Spec.Echo);
				}
			}
			for (FGroan& Groan : Groans)
			{
				if (Groan.bActive)
				{
					Bus[Bus_Ambience].Add(Groan.Tick() * GroanGain, Groan.GainL * 0.25f, Groan.GainR * 0.25f, 4.0f, 0.0f);
				}
			}

			// Music goes dark with the light.
			FBusFrame& Music = Bus[Bus_Music];
			Music.DryL = MusicLp[0].Process(Music.DryL);
			Music.DryR = MusicLp[1].Process(Music.DryR);

			// Ducking: a hit on the robot pushes everything else down for a moment; the big blasts push the music.
			const float Under = 1.0f - DuckAll;
			// The player's two sliders come last (at 1 they change nothing); the ambience follows the effects.
			const float GA = Mix.Ambience * Under * SfxVolume;
			const float GM = Mix.Music * MusicGain * Under * (1.0f - DuckMusic) * MusicVolume;
			const float GS = Mix.Sfx * SfxVolume;
			const FBusFrame& Hit = Bus[Bus_Hit];
			const FBusFrame& Sfx = Bus[Bus_Sfx];
			float DryL = GA * Bus[Bus_Ambience].DryL + GM * Music.DryL + GS * (Under * Sfx.DryL + Hit.DryL);
			float DryR = GA * Bus[Bus_Ambience].DryR + GM * Music.DryR + GS * (Under * Sfx.DryR + Hit.DryR);
			float RevL = GA * Bus[Bus_Ambience].RevL + GM * Music.RevL + GS * (Under * Sfx.RevL + Hit.RevL);
			float RevR = GA * Bus[Bus_Ambience].RevR + GM * Music.RevR + GS * (Under * Sfx.RevR + Hit.RevR);
			const float EchoIn = GA * Bus[Bus_Ambience].Echo + GM * Music.Echo + GS * (Under * Sfx.Echo + Hit.Echo);

			float EchoL, EchoR;
			Echo.Process(EchoIn, EchoL, EchoR);
			DryL += 0.35f * EchoL;
			DryR += 0.35f * EchoR;
			RevL += 0.5f * EchoL;
			RevR += 0.5f * EchoR;

			float WetL, WetR;
			Reverb.Process(RevL, RevR, WetL, WetR);

			float L = DryL + Mix.Reverb * WetL;
			float R = DryR + Mix.Reverb * WetR;
			OutL = L - DcBlock[0].Process(L);
			OutR = R - DcBlock[1].Process(R);
		}

		// Overall levels, set by measurement (Tools/Audio).
		static constexpr float MasterGain = 1.0f;
		static constexpr float GroanGain = 9.0f;
		static constexpr int32_t ControlSamples = 16;

		// ---- shorthands for the two commonest sweeps ----

		/** A tone gliding from F0 to F1 (Hz, times ToneRatio if that is set afterwards). */
		static FSweepSpec ToneSweep(float Level, float F0, float F1, float Time, float Hold, float Decay, float Edge = 0.0f)
		{
			FSweepSpec Spec;
			Spec.Tone = Level;
			Spec.ToneEdge = Edge;
			Spec.F0 = F0;
			Spec.F1 = F1;
			Spec.Time = Time;
			Spec.Curve = 0.6f;
			Spec.Attack = 0.002f;
			Spec.Hold = Hold;
			Spec.Decay = Decay;
			Spec.Send = 0.15f;
			return Spec;
		}

		/** Noise through a filter moving from F0 to F1. */
		static FSweepSpec NoiseSweep(float Level, int32_t Filter, float F0, float F1, float Time, float Q, float Hold, float Decay)
		{
			FSweepSpec Spec;
			Spec.Noise = Level;
			Spec.Filter = Filter;
			Spec.F0 = F0;
			Spec.F1 = F1;
			Spec.Time = Time;
			Spec.Q = Q;
			Spec.Attack = 0.001f;
			Spec.Hold = Hold;
			Spec.Decay = Decay;
			Spec.Send = 0.3f;
			return Spec;
		}

		/** Pushes everything but Bus_Hit down by All, and the music by Music (0..1), for a moment. */
		void Duck(float All, float Music)
		{
			if (All > DuckAllTarget)
			{
				DuckAllTarget = All;
				DuckAllHold = 0.1f;
			}
			if (Music > DuckMusicTarget)
			{
				DuckMusicTarget = Music;
				DuckMusicHold = 0.08f;
			}
		}

		// ---- voice pools ----

		void Play(const FBellSpec& Spec, float Delay = 0.0f)
		{
			if (Delay > 0.0f)
			{
				for (FPending& P : Pending)
				{
					if (P.Kind == 0)
					{
						P.Kind = 1;
						P.Seconds = Delay;
						P.Bell = Spec;
						return;
					}
				}
			}
			FBell* Best = &Bells[0];
			float BestLevel = 1.e9f;
			for (FBell& Bell : Bells)
			{
				const float Level = Bell.bActive ? Bell.Level() : -1.0f;
				if (Level < BestLevel)
				{
					BestLevel = Level;
					Best = &Bell;
				}
			}
			Best->Start(Spec, SampleRate, Random);
		}

		void Play(const FSweepSpec& Spec, float Delay = 0.0f)
		{
			if (Delay > 0.0f)
			{
				for (FPending& P : Pending)
				{
					if (P.Kind == 0)
					{
						P.Kind = 2;
						P.Seconds = Delay;
						P.Sweep = Spec;
						return;
					}
				}
			}
			FSweep* Best = &Sweeps[0];
			float BestLevel = 1.e9f;
			for (FSweep& Sweep : Sweeps)
			{
				const float Level = Sweep.bActive ? (Sweep.Stage < 2 ? 2.0f : Sweep.Env) : -1.0f;
				if (Level < BestLevel)
				{
					BestLevel = Level;
					Best = &Sweep;
				}
			}
			Best->Start(Spec, SampleRate, Random.State ^ 0x2545F491u);
			Random.Bipolar();
		}

		void Play(const FSwellSpec& Spec)
		{
			FSwell* Best = &Swells[0];
			for (FSwell& Swell : Swells)
			{
				if (!Swell.bActive)
				{
					Best = &Swell;
					break;
				}
				if (Swell.Time > Best->Time)
				{
					Best = &Swell;
				}
			}
			Best->Start(Spec, SampleRate, Random);
		}

		void Play(const FBrassSpec& Spec, float Delay = 0.0f)
		{
			FBrass* Best = &Brass[0];
			float BestLevel = 1.e9f;
			for (FBrass& Horn : Brass)
			{
				const float Level = Horn.bActive ? (Horn.Delay > 0.0f || Horn.Stage < 2 ? 2.0f : Horn.Env) : -1.0f;
				if (Level < BestLevel)
				{
					BestLevel = Level;
					Best = &Horn;
				}
			}
			Best->Start(Spec, Delay, SampleRate);
		}

		// ---- control rate: timers, slow motion, filter updates ----

		void Control()
		{
			const float Dt = StepSeconds;
			const bool bHub = Params.Hub > 0.5f;
			// The hub is always warm: the amber light's major scale and its soft timbre.
			const bool bAmber = Params.Amber > 0.5f || bHub;
			const bool bFinished = Params.Finished > 0.5f;

			Volume += SlewCoef(0.05f, Dt) * (Clamp(Params.Volume, 0.0f, 2.0f) - Volume);
			// The sliders are heard as loudness, so they work on the square: half way is -12 dB.
			const float MusicNow = Clamp01(Params.MusicVolume);
			const float SfxNow = Clamp01(Params.SfxVolume);
			MusicVolume += SlewCoef(0.05f, Dt) * (MusicNow * MusicNow - MusicVolume);
			SfxVolume += SlewCoef(0.05f, Dt) * (SfxNow * SfxNow - SfxVolume);
			if (!bStarted)
			{
				// The first step: whatever the place is, it is there from the start (no fade from the sump).
				bStarted = true;
				HubBlend = bHub ? 1.0f : 0.0f;
				if (bHub)
				{
					ModeBlend = 1.0f;
					Richness = HubRichness;
				}
			}
			HubBlend += SlewCoef(0.6f, Dt) * ((bHub ? 1.0f : 0.0f) - HubBlend);
			MasterFade += (1.0f - MasterFade) * SlewCoef(0.9f, Dt);
			// After the finish the light is home: major, and fully awake.
			ModeBlend += SlewCoef(0.35f, Dt) * ((bAmber || bFinished ? 1.0f : 0.0f) - ModeBlend);
			Richness += SlewCoef(2.5f, Dt) * ((bFinished ? 1.0f : (bHub ? HubRichness : Clamp01(Params.Richness))) - Richness);
			LampBed += SlewCoef(2.0f, Dt) * (Clamp01(Params.Lamps) - LampBed);
			const float DeadNow = Params.Dead > 0.5f ? 1.0f : 0.0f;
			Dark += SlewCoef(DeadNow > Dark ? 0.05f : 1.3f, Dt) * (DeadNow - Dark);
			SpeedSmooth += SlewCoef(0.07f, Dt) * (Clamp(Params.Speed, 0.0f, 4.0f) - SpeedSmooth);
			SlideGain += SlewCoef(Params.Slide > SlideGain ? 0.03f : 0.09f, Dt) * (Clamp01(Params.Slide) - SlideGain);
			HissGain += SlewCoef(Params.Barrier > HissGain ? 0.015f : 0.16f, Dt) * (Clamp01(Params.Barrier) - HissGain);
			GrindGain += SlewCoef(Params.Grinder > GrindGain ? 0.35f : 0.9f, Dt) * (Clamp01(Params.Grinder) - GrindGain);
			SurgeBlend += SlewCoef(0.3f, Dt) * (Clamp01(Params.Surge) - SurgeBlend);
			GlideGain += SlewCoef(Params.Glide > GlideGain ? 0.07f : 0.16f, Dt) * (Clamp01(Params.Glide) - GlideGain);
			PadLift *= std::exp(-Dt / 2.5f);

			// Combat.
			const float SkidNow = Clamp01(Params.Skid);
			SkidGain += SlewCoef(SkidNow > SkidGain ? 0.03f : 0.09f, Dt) * (SkidNow - SkidGain);
			const float ChargeNow = Clamp01(Params.Charge);
			if (ChargeNow > 0.005f)
			{
				ChargeLevel += SlewCoef(0.04f, Dt) * (ChargeNow - ChargeLevel);
			}
			else if (ChargeGain < 0.002f)
			{
				ChargeLevel = 0.0f;
			}
			const float ChargeWanted = ChargeNow > 0.005f ? 0.3f + 0.7f * ChargeNow : 0.0f;
			ChargeGain += SlewCoef(ChargeWanted > ChargeGain ? 0.05f : 0.035f, Dt) * (ChargeWanted - ChargeGain);
			ShotHeat -= ShotHeat * SlewCoef(0.3f, Dt);
			BlastHeat -= BlastHeat * SlewCoef(0.45f, Dt);
			SinceKill += Dt;
			SinceHover += Dt;
			SinceType += Dt;
			SinceLumen += Dt;
			// A lamp's line: a soft blip per character, in the three notes both scales share, with a
			// gap now and then where a word ends.
			if (TalkLeft > 0)
			{
				TalkTimer -= Dt;
				if (TalkTimer <= 0.0f)
				{
					TalkTimer += TalkSeconds;
					--TalkLeft;
					const float Pick = UiRandom.Unipolar();
					if (Pick > 0.17f)
					{
						FBellSpec Blip;
						Blip.Timbre = Timbre_Pure;
						Blip.Freq = MidiToHz(RootMidi + (Pick < 0.5f ? 12.0f : (Pick < 0.78f ? 14.0f : 7.0f)));
						Blip.Amp = 0.02f;
						Blip.Decay = 0.055f;
						Blip.Attack = 0.004f;
						Blip.Send = 0.15f;
						Play(Blip);
					}
				}
			}
			DuckAll += SlewCoef(DuckAllTarget > DuckAll ? 0.004f : 0.06f, Dt) * (DuckAllTarget - DuckAll);
			DuckMusic += SlewCoef(DuckMusicTarget > DuckMusic ? 0.006f : 0.08f, Dt) * (DuckMusicTarget - DuckMusic);
			if ((DuckAllHold -= Dt) <= 0.0f)
			{
				DuckAllTarget -= DuckAllTarget * SlewCoef(0.2f, Dt);
			}
			if ((DuckMusicHold -= Dt) <= 0.0f)
			{
				DuckMusicTarget -= DuckMusicTarget * SlewCoef(0.3f, Dt);
			}
			const float WarpNow = Clamp01(Params.Overdrive);
			Warp += SlewCoef(WarpNow > Warp ? 0.12f : 0.16f, Dt) * (WarpNow - Warp);
			if (Warp > 0.0005f)
			{
				if (!bWarping)
				{
					bWarping = true;
					WaterLp[0].Reset();
					WaterLp[1].Reset();
				}
				const float Cutoff = 16000.0f * std::pow(OverdriveLowpassHz / 16000.0f, Warp);
				WaterLp[0].Set(SampleRate, Cutoff, 0.8f);
				WaterLp[1].Set(SampleRate, Cutoff, 0.8f);
			}
			else
			{
				bWarping = false;
			}

			// Pending cues.
			for (FPending& P : Pending)
			{
				if (P.Kind != 0)
				{
					P.Seconds -= Dt;
					if (P.Seconds <= 0.0f)
					{
						const int32_t Kind = P.Kind;
						P.Kind = 0;
						if (Kind == 1)
						{
							Play(P.Bell);
						}
						else
						{
							Play(P.Sweep);
						}
					}
				}
			}
			if (PendingIntro > 0.0f)
			{
				PendingIntro -= Dt;
				if (PendingIntro <= 0.0f)
				{
					PlayIntro();
				}
			}
			if (PendingHome > 0.0f)
			{
				PendingHome -= Dt;
				if (PendingHome <= 0.0f)
				{
					PlayHome();
				}
			}

			for (FSweep& Sweep : Sweeps)
			{
				if (Sweep.bActive)
				{
					Sweep.Control(SampleRate, Dt);
				}
			}
			for (FSwell& Swell : Swells)
			{
				if (Swell.bActive)
				{
					Swell.Control(Dt);
				}
			}
			for (FLamp& Lamp : Lamps)
			{
				if (Lamp.bActive)
				{
					Lamp.Control(Dt);
				}
			}
			for (FBrass& Horn : Brass)
			{
				if (Horn.bActive)
				{
					Horn.Control(SampleRate, Dt);
				}
			}
			for (FGroan& Groan : Groans)
			{
				if (Groan.bActive)
				{
					Groan.Control(SampleRate, Dt);
				}
			}
			for (FBell& Bell : Bells)
			{
				if (Bell.bActive && Bell.Level() < 2.e-5f)
				{
					Bell.bActive = false;
				}
			}

			ControlAmbience(Dt);
			ControlMusic(Dt, bAmber || bFinished);
			ControlHub(Dt);
			ControlCombat(Dt, bAmber || bFinished);
			ControlRobot(Dt);
		}

		// ---- ambience ----

		void ControlAmbience(float Dt)
		{
			ControlPlaces(Dt);
			// Breathing: a slow, lopsided cycle. In over four seconds, out over seven.
			BreathPhase = Frac(BreathPhase + Dt / 11.0f);
			const float Breath = BreathPhase < 0.36f ? Smoothstep(BreathPhase / 0.36f) : 1.0f - Smoothstep((BreathPhase - 0.36f) / 0.64f);
			BreathLevel = Breath;
			DroneWander.Step(Random, Dt, 23.0f);
			AirWander[0].Step(Random, Dt, 7.0f);
			AirWander[1].Step(Random, Dt, 9.0f);
			GustWander.Step(Random, Dt, 13.0f);
			for (int32_t i = 0; i < 2; ++i)
			{
				DroneLp[i].Set(SampleRate, 70.0f + 150.0f * Breath + 60.0f * DroneWander.Value, 0.8f);
				AirBand[i].Set(SampleRate, 380.0f + 800.0f * AirWander[i].Value, 0.6f);
			}
			AirLevel = 0.25f + 0.75f * GustWander.Value * GustWander.Value;
			SubLevel = 0.6f + 0.4f * DroneWander.Value;

			NextClank -= Dt;
			if (NextClank <= 0.0f)
			{
				NextClank = Random.Range(ClankMin, ClankMax);
				if (Place == Place_Sump)
				{
					Clank();
				}
			}
			NextGroan -= Dt;
			if (NextGroan <= 0.0f)
			{
				NextGroan = Random.Range(GroanMin, GroanMax);
				for (FGroan& Groan : Groans)
				{
					if (!Groan.bActive && Place == Place_Sump)
					{
						Groan.Start(SampleRate, Random.State ^ 0x7F4A7C15u);
						Random.Bipolar();
						break;
					}
				}
			}
			NextDrip -= Dt;
			if (NextDrip <= 0.0f)
			{
				NextDrip = Random.Range(DripMin, DripMax);
				if (Place == Place_Sump)
				{
					Drip(Random.Range(0.6f, 1.0f), 0.0f);
					if (Random.Unipolar() < 0.4f)
					{
						Drip(Random.Range(0.25f, 0.5f), Random.Range(0.11f, 0.32f));
					}
				}
			}
			NextPump -= Dt;
			if (NextPump <= 0.0f && Mix.Pump > 0.0f && Place == Place_Sump)
			{
				NextPump = Random.Range(5.0f, 8.5f);
				// Somewhere far below, something still turns over.
				FSweepSpec Thump;
				Thump.Bus = Bus_Ambience;
				Thump.Tone = 0.045f * Mix.Pump;
				Thump.ToneEdge = 0.5f;
				Thump.F0 = 62.0f;
				Thump.F1 = 44.0f;
				Thump.Time = 0.2f;
				Thump.Attack = 0.05f;
				Thump.Hold = 0.05f;
				Thump.Decay = 0.6f;
				Thump.Pan0 = Thump.Pan1 = -0.3f;
				Thump.Send = 3.0f;
				Play(Thump);
				Thump.Tone *= 0.6f;
				Thump.F0 = 50.0f;
				Thump.F1 = 37.0f;
				Play(Thump, 0.31f);
			}
		}

		void Clank()
		{
			// A struck plate or beam, far away: mostly hall. Sometimes it bounces.
			const bool bBeam = Random.Unipolar() < 0.4f;
			FBellSpec Hit;
			Hit.Bus = Bus_Ambience;
			Hit.Timbre = bBeam ? Timbre_Beam : Timbre_Plate;
			Hit.Freq = bBeam ? Random.Range(95.0f, 210.0f) : Random.Range(150.0f, 460.0f);
			Hit.Decay = Random.Range(0.6f, 1.9f) * (bBeam ? 1.3f : 1.0f);
			Hit.Attack = 0.002f;
			Hit.Pan = Random.Range(-0.85f, 0.85f);
			Hit.Amp = Random.Range(0.008f, 0.019f);
			Hit.Send = 5.0f;
			Hit.Echo = 0.8f;
			const int32_t Hits = Random.Unipolar() < 0.45f ? 1 : (Random.Unipolar() < 0.6f ? 2 : 3);
			float When = 0.0f;
			float Gap = Random.Range(0.16f, 0.42f);
			for (int32_t i = 0; i < Hits; ++i)
			{
				Play(Hit, When);
				FSweepSpec Knock;
				Knock.Bus = Bus_Ambience;
				Knock.Noise = Hit.Amp * 2.2f;
				Knock.F0 = 1900.0f;
				Knock.F1 = 800.0f;
				Knock.Time = 0.02f;
				Knock.Q = 1.0f;
				Knock.Attack = 0.001f;
				Knock.Decay = 0.04f;
				Knock.Pan0 = Knock.Pan1 = Hit.Pan;
				Knock.Send = 5.0f;
				Knock.Echo = 0.8f;
				Play(Knock, When);
				When += Gap;
				Gap *= 0.62f;
				Hit.Amp *= 0.55f;
				Hit.Freq *= Random.Range(0.985f, 1.02f);
			}
		}

		void Drip(float Strength, float Delay)
		{
			// A drop into still water: a bubble's pitch jumps up as it closes.
			FBellSpec Drop;
			Drop.Bus = Bus_Ambience;
			Drop.Timbre = Timbre_Pure;
			Drop.Freq = Random.Range(900.0f, 2100.0f);
			Drop.GlideFrom = 0.55f;
			Drop.GlideTime = 0.035f;
			Drop.Amp = 0.022f * Strength;
			Drop.Decay = Random.Range(0.07f, 0.13f);
			Drop.Attack = 0.001f;
			Drop.Pan = Random.Range(-0.9f, 0.9f);
			Drop.Send = 2.2f;
			Drop.Echo = 0.5f;
			Play(Drop, Delay);
		}

		void TickAmbience(FBusFrame& Bus)
		{
			// The drone: brown-ish noise under a breathing low-pass, on two tones a fifth apart.
			for (int32_t i = 0; i < 2; ++i)
			{
				DroneBrown[i] = (DroneBrown[i] + 0.02f * DroneNoise[i].Bipolar()) * (1.0f / 1.02f);
				DroneLp[i].Process(DroneBrown[i] * 3.5f);
				AirBand[i].Process(AirPink[i].Process(AirNoise[i].Bipolar()));
			}
			// D1, a second D1 beating slowly against it, and A1.
			SubPhase[0] += 36.71f / SampleRate;
			SubPhase[1] += 36.96f / SampleRate;
			SubPhase[2] += 55.0f / SampleRate;
			for (float& P : SubPhase)
			{
				if (P >= 1.0f)
				{
					P -= 1.0f;
				}
			}
			const float Sub = (0.55f * SinTurn(SubPhase[0]) + 0.5f * SinTurn(SubPhase[1]) + 0.22f * SinTurn(SubPhase[2])) * SubLevel * (0.55f + 0.45f * BreathLevel);
			const float DroneGain = 0.05f * (0.4f + 0.6f * BreathLevel);
			// (HallBed and HallAir are 1 in the sump; the other places keep only some of the hall.)
			float L = (DroneLp[0].Low * DroneGain + 0.016f * Sub) * HallBed;
			float R = (DroneLp[1].Low * DroneGain + 0.016f * Sub) * HallBed;
			// Air moves with the breath: the hall exhales.
			const float Air = 0.075f * AirLevel * (0.5f + 0.5f * BreathLevel) * HallAir;
			const float AirL = AirBand[0].Band * Air;
			const float AirR = AirBand[1].Band * Air;
			L += AirL;
			R += AirR;

			// Mains hum: the more lamps are awake, the more the hall hums.
			if (LampBed > 0.001f)
			{
				MainsPhase += 100.0f / SampleRate;
				if (MainsPhase >= 1.0f)
				{
					MainsPhase -= 1.0f;
				}
				const float Hum = (SinTurn(MainsPhase) + 0.4f * SinTurn(Frac(2.0f * MainsPhase)) + 0.22f * SinTurn(Frac(3.0f * MainsPhase)) + 0.1f * SinTurn(Frac(5.0f * MainsPhase))) * 0.006f * LampBed;
				L += Hum;
				R += Hum * 0.9f;
			}
			Bus.DryL += L;
			Bus.DryR += R;
			Bus.RevL += 0.8f * AirL;
			Bus.RevR += 0.8f * AirR;
			TickPlaces(Bus);
		}

		// ---- the places ----
		//
		// The sump is the hall above, untouched. Each other place keeps a share of the hall's drone
		// and air (so they stay one world) and adds its own bed and its own small events:
		//   glasshouse   wind through panes (two wandering bands and a high one, a whistle in the
		//                gusts), water dripping close by, small life chirping, a pane ticking
		//   data core    a precise hum on D (no breath in it), pips in sixteen-step patterns that
		//                repeat and mutate, and slow far tones gliding between notes of the key
		//   cleanroom    almost nothing: the hush of filtered air, a motor's low note, and one faint
		//                high tone beating very slowly against itself
		//   workshop     (the hub) a warm hum on A and D, a fan, now and then metal ticking as it cools
		// Everything tonal uses D, E and A only: the notes the minor and the major scale share.

		static constexpr float WindGain = 0.115f;
		static constexpr float DataHumGain = 0.0105f;
		static constexpr float DataPipLevel = 0.02f;
		static constexpr float DataStepsPerSecond = 9.0f;
		static constexpr float CleanHushGain = 0.034f;
		static constexpr float CleanToneGain = 0.00045f;
		static constexpr float WorkHumGain = 0.009f;

		void ControlPlaces(float Dt)
		{
			static const float BedScale[Place_Num] = { 1.0f, 0.2f, 0.35f, 0.1f, 0.5f };
			static const float AirScale[Place_Num] = { 1.0f, 0.5f, 0.2f, 0.0f, 0.45f };
			const int32_t Now = Params.Hub > 0.5f ? static_cast<int32_t>(Place_Hub) : static_cast<int32_t>(Clamp(Params.Biome + 0.5f, 0.0f, 3.5f));
			if (!bPlaceSet)
			{
				// The first step: the place is simply there. (Later changes cross over in about a second.)
				bPlaceSet = true;
				for (int32_t i = 0; i < Place_Num; ++i)
				{
					PlaceGain[i] = i == Now ? 1.0f : 0.0f;
				}
			}
			Place = Now;
			HallBed = 0.0f;
			HallAir = 0.0f;
			for (int32_t i = 0; i < Place_Num; ++i)
			{
				PlaceGain[i] += SlewCoef(0.3f, Dt) * ((i == Place ? 1.0f : 0.0f) - PlaceGain[i]);
				HallBed += PlaceGain[i] * BedScale[i];
				HallAir += PlaceGain[i] * AirScale[i];
			}

			if (PlaceGain[Place_Glass] > 0.0005f)
			{
				WindWander[0].Step(PlaceRandom, Dt, 5.0f);
				WindWander[1].Step(PlaceRandom, Dt, 6.5f);
				WindGust.Step(PlaceRandom, Dt, 7.0f);
				WhistleWander.Step(PlaceRandom, Dt, 4.0f);
				const float Gust = WindGust.Value;
				for (int32_t i = 0; i < 2; ++i)
				{
					WindBand[i].Set(SampleRate, 450.0f + 1500.0f * WindWander[i].Value + 500.0f * Gust, 0.7f);
					WindHigh[i].Set(SampleRate, 3800.0f + 2500.0f * WindWander[1 - i].Value, 0.9f);
				}
				Whistle.Set(SampleRate, 1700.0f + 1300.0f * WhistleWander.Value, 16.0f);
				WindLevel = 0.2f + 0.8f * Smoothstep(1.5f * Gust - 0.25f);     // it comes and goes in gusts
				WhistleLevel = Smoothstep((Gust - 0.5f) / 0.3f);
			}
			if (Place == Place_Glass)
			{
				NextLeak -= Dt;
				if (NextLeak <= 0.0f)
				{
					// Water finding its way down: a drop, often two or three in a run.
					NextLeak = PlaceRandom.Range(0.8f, 3.4f);
					const int32_t Drops = PlaceRandom.Unipolar() < 0.5f ? 1 : 2 + PlaceRandom.Int(2);
					float When = 0.0f;
					for (int32_t i = 0; i < Drops; ++i)
					{
						Drip(PlaceRandom.Range(0.9f, 1.6f) * (i == 0 ? 1.0f : 0.6f), When);
						When += PlaceRandom.Range(0.12f, 0.3f);
					}
				}
				NextChirp -= Dt;
				if (NextChirp <= 0.0f)
				{
					NextChirp = PlaceRandom.Range(2.5f, 8.0f);
					Chirps();
				}
				NextTink -= Dt;
				if (NextTink <= 0.0f)
				{
					// A pane shifting in its frame.
					NextTink = PlaceRandom.Range(6.0f, 15.0f);
					FBellSpec Tink;
					Tink.Bus = Bus_Ambience;
					Tink.Timbre = Timbre_Glass;
					Tink.Freq = PlaceRandom.Range(1500.0f, 3200.0f);
					Tink.Amp = PlaceRandom.Range(0.008f, 0.016f);
					Tink.Decay = PlaceRandom.Range(0.5f, 1.2f);
					Tink.Attack = 0.001f;
					Tink.Pan = PlaceRandom.Range(-0.85f, 0.85f);
					Tink.Send = 3.0f;
					Tink.Echo = 0.5f;
					Play(Tink);
					if (PlaceRandom.Unipolar() < 0.4f)
					{
						Tink.Amp *= 0.5f;
						Tink.Freq *= 1.007f;
						Play(Tink, PlaceRandom.Range(0.09f, 0.2f));
					}
				}
			}

			if (Place == Place_Data)
			{
				// The ticking: a sixteen-step word read at a steady nine steps a second. It plays
				// twice, then changes (a few bits, or all of them). Some steps stutter.
				DataClock += Dt * DataStepsPerSecond;
				if (DataClock >= 1.0f)
				{
					DataClock -= 1.0f;
					const uint32_t Bit = static_cast<uint32_t>(DataStep & 15);
					if (Bit == 0 && (DataStep & 31) == 0 && DataStep > 0)
					{
						const uint32_t Fresh = PlaceRandom.State & (PlaceRandom.State >> 9) & 0xFFFFu;
						PlaceRandom.Bipolar();
						DataWord = PlaceRandom.Unipolar() < 0.5f ? (DataWord ^ (Fresh & 0x0F0Fu)) : Fresh;
						DataWord |= 1u;
						DataPitch = (PlaceRandom.State >> 7) & 0xFFFFu;
						PlaceRandom.Bipolar();
					}
					if (((DataWord >> Bit) & 1u) != 0)
					{
						const bool bHigh = ((DataPitch >> Bit) & 1u) != 0;
						DataPipFreq = MidiToHz(RootMidi + (bHigh ? 43.0f : 36.0f));       // A7 or D7
						DataPipPan = (Bit & 1u) != 0 ? 0.55f : -0.55f;
						DataPip[Bit & 1u].Trigger(DataPipFreq, DataPipLevel * (Bit == 0 ? 1.3f : 1.0f), 0.03f, DataPipPan, SampleRate);
						if (bHigh && (Bit & 3u) == 3u)
						{
							DataBurst = 2;
							DataBurstTimer = 1.0f / (3.0f * DataStepsPerSecond);
						}
					}
					++DataStep;
				}
				if (DataBurst > 0)
				{
					DataBurstTimer -= Dt;
					if (DataBurstTimer <= 0.0f)
					{
						DataBurstTimer += 1.0f / (3.0f * DataStepsPerSecond);
						--DataBurst;
						DataPip[DataBurst & 1].Trigger(DataPipFreq, 0.7f * DataPipLevel, 0.025f, DataPipPan, SampleRate);
					}
				}
				NextDataSweep -= Dt;
				if (NextDataSweep <= 0.0f)
				{
					// Something far off in the stacks changes its mind: a slow tone gliding from one
					// note to another, nearly all of it hall.
					NextDataSweep = PlaceRandom.Range(7.0f, 15.0f);
					static const float Tones[3] = { 0.0f, 2.0f, 7.0f };
					const int32_t From = PlaceRandom.Int(3);
					const int32_t To = (From + 1 + PlaceRandom.Int(2)) % 3;
					const float Octave = 12.0f + 12.0f * static_cast<float>(PlaceRandom.Int(2));
					FSweepSpec Far = ToneSweep(0.005f, MidiToHz(RootMidi + Octave + Tones[From]), MidiToHz(RootMidi + Octave + Tones[To]), 2.6f, 1.2f, 2.2f, 0.12f);
					Far.Bus = Bus_Ambience;
					Far.Curve = 1.6f;
					Far.Attack = 1.3f;
					Far.Pan0 = PlaceRandom.Range(-0.8f, 0.8f);
					Far.Pan1 = -0.5f * Far.Pan0;
					Far.Send = 2.5f;
					Far.Echo = 0.6f;
					Play(Far);
				}
			}

			if (PlaceGain[Place_Clean] > 0.0005f)
			{
				CleanWander.Step(PlaceRandom, Dt, 17.0f);
				CleanLevel = 0.85f + 0.3f * CleanWander.Value;
			}

			if (PlaceGain[Place_Hub] > 0.0005f)
			{
				WorkTremPhase = Frac(WorkTremPhase + 0.11f * Dt);
				WorkTrem = 0.8f + 0.2f * std::sin(2.0f * Pi * WorkTremPhase);
			}
			if (Place == Place_Hub)
			{
				NextWorkTink -= Dt;
				if (NextWorkTink <= 0.0f)
				{
					// Metal cooling somewhere on the bench.
					NextWorkTink = PlaceRandom.Range(9.0f, 22.0f);
					FBellSpec Tink;
					Tink.Bus = Bus_Ambience;
					Tink.Timbre = Timbre_Plate;
					Tink.Freq = PlaceRandom.Range(700.0f, 1500.0f);
					Tink.Amp = PlaceRandom.Range(0.004f, 0.008f);
					Tink.Decay = PlaceRandom.Range(0.12f, 0.3f);
					Tink.Attack = 0.001f;
					Tink.Pan = PlaceRandom.Range(-0.7f, 0.7f);
					Tink.Send = 2.0f;
					Tink.Echo = 0.3f;
					Play(Tink);
				}
			}
		}

		/** Small life in the glasshouse: a phrase of two to five quick, soft chirps from one spot. */
		void Chirps()
		{
			const int32_t Count = 2 + PlaceRandom.Int(4);
			const float Pan = PlaceRandom.Range(-0.85f, 0.85f);
			const float Base = PlaceRandom.Range(2900.0f, 4600.0f);
			const float Level = PlaceRandom.Range(0.016f, 0.03f);
			const bool bUp = PlaceRandom.Unipolar() < 0.6f;
			float When = 0.0f;
			for (int32_t i = 0; i < Count; ++i)
			{
				const float Tune = 1.0f + 0.05f * PlaceRandom.Bipolar();
				FSweepSpec Chirp = ToneSweep(Level * (i == 0 ? 1.0f : 0.8f), Base * Tune * (bUp ? 0.82f : 1.2f), Base * Tune * (bUp ? 1.2f : 0.85f), 0.05f, 0.015f, 0.05f);
				Chirp.Bus = Bus_Ambience;
				Chirp.Curve = 1.0f;
				Chirp.Attack = 0.008f;
				Chirp.Pan0 = Chirp.Pan1 = Pan;
				Chirp.Send = 2.5f;
				Chirp.Echo = 0.4f;
				Play(Chirp, When);
				When += PlaceRandom.Range(0.09f, 0.17f);
			}
		}

		void TickPlaces(FBusFrame& Bus)
		{
			if (PlaceGain[Place_Glass] > 0.0005f)
			{
				float Wind[2];
				float Mid = 0.0f;
				for (int32_t i = 0; i < 2; ++i)
				{
					const float Pink = WindPink[i].Process(WindNoise[i].Bipolar());
					WindBand[i].Process(Pink);
					WindHigh[i].Process(Pink);
					Wind[i] = (WindBand[i].Band + 0.5f * WindHigh[i].Band) * WindLevel;
					Mid += 0.5f * Pink;
				}
				// The whistle: air finding a gap, only when it gusts.
				Whistle.Process(Mid);
				const float Thin = 0.5f * Whistle.Band * WhistleLevel * WindLevel;
				const float Gain = WindGain * PlaceGain[Place_Glass];
				const float L = (Wind[0] + Thin) * Gain;
				const float R = (Wind[1] + 0.8f * Thin) * Gain;
				Bus.DryL += L;
				Bus.DryR += R;
				Bus.RevL += 0.7f * L;
				Bus.RevR += 0.7f * R;
			}
			if (PlaceGain[Place_Data] > 0.0005f)
			{
				DataPhase[0] += 73.416f / SampleRate;     // D2...
				DataPhase[1] += 73.62f / SampleRate;      // ...and the same a hair sharp: the hum turns over every five seconds
				for (float& P : DataPhase)
				{
					if (P >= 1.0f)
					{
						P -= 1.0f;
					}
				}
				const float P0 = DataPhase[0];
				const float P1 = DataPhase[1];
				const float HumA = SinTurn(P0) + 0.7f * SinTurn(Frac(2.0f * P0)) + 0.4f * SinTurn(Frac(4.0f * P0)) + 0.16f * SinTurn(Frac(8.0f * P0)) + 0.03f * SinTurn(Frac(16.0f * P0));
				const float HumB = 0.55f * SinTurn(Frac(3.0f * P1)) + 0.5f * SinTurn(Frac(2.0f * P1)) + 0.3f * SinTurn(Frac(6.0f * P1)) + 0.1f * SinTurn(Frac(12.0f * P1));
				const float Gain = DataHumGain * PlaceGain[Place_Data];
				Bus.DryL += (HumA + 0.5f * HumB) * Gain;
				Bus.DryR += (0.5f * HumA + HumB) * Gain;
				for (FPip& Pip : DataPip)
				{
					if (Pip.Env > 1.e-5f)
					{
						Bus.Add(Pip.Tick() * PlaceGain[Place_Data], Pip.GainL, Pip.GainR, 1.2f, 0.25f);
					}
				}
			}
			if (PlaceGain[Place_Clean] > 0.0005f)
			{
				CleanPhase[0] += 4698.64f / SampleRate;   // D8...
				CleanPhase[1] += 4699.2f / SampleRate;    // ...twice, half a hertz apart
				CleanPhase[2] += 55.0f / SampleRate;      // the air handler's motor, A1
				for (float& P : CleanPhase)
				{
					if (P >= 1.0f)
					{
						P -= 1.0f;
					}
				}
				const float Motor = 0.004f * SinTurn(CleanPhase[2]) + 0.0016f * SinTurn(Frac(2.0f * CleanPhase[2]));
				const float Gain = PlaceGain[Place_Clean];
				float Hush[2];
				for (int32_t i = 0; i < 2; ++i)
				{
					const float White = CleanNoise[i].Bipolar();
					Hush[i] = (CleanLp[i].Process(White) + 0.07f * (White - CleanAir[i].Process(White))) * CleanHushGain * CleanLevel;
				}
				Bus.DryL += (Hush[0] + Motor + CleanToneGain * (SinTurn(CleanPhase[0]) + 0.6f * SinTurn(CleanPhase[1]))) * Gain;
				Bus.DryR += (Hush[1] + Motor + CleanToneGain * (0.6f * SinTurn(CleanPhase[0]) + SinTurn(CleanPhase[1]))) * Gain;
			}
			if (PlaceGain[Place_Hub] > 0.0005f)
			{
				WorkPhase[0] += 55.0f / SampleRate;       // A1 and its harmonics...
				WorkPhase[1] += 73.416f / SampleRate;     // ...over D2: an open fifth, warm
				for (float& P : WorkPhase)
				{
					if (P >= 1.0f)
					{
						P -= 1.0f;
					}
				}
				const float P0 = WorkPhase[0];
				const float P1 = WorkPhase[1];
				const float Hum = 0.5f * SinTurn(P0) + 0.9f * SinTurn(Frac(2.0f * P0)) + 0.45f * SinTurn(Frac(3.0f * P0)) + 0.2f * SinTurn(Frac(4.0f * P0)) + 0.08f * SinTurn(Frac(6.0f * P0))
					+ 0.35f * SinTurn(P1) + 0.4f * SinTurn(Frac(2.0f * P1)) + 0.12f * SinTurn(Frac(4.0f * P1));
				WorkBand.Process(WorkPink.Process(WorkNoise.Bipolar()));
				const float Gain = PlaceGain[Place_Hub];
				const float Fan = 0.045f * WorkBand.Band * Gain;
				const float Bed = WorkHumGain * WorkTrem * Hum * Gain;
				Bus.DryL += Bed + Fan;
				Bus.DryR += 0.92f * Bed + 0.9f * Fan;
				Bus.RevL += 0.5f * Fan;
				Bus.RevR += 0.5f * Fan;
			}
		}

		// ---- music ----

		static constexpr int32_t PadVoices = 5;
		static constexpr int32_t PadHarmonics = 5;

		struct FPadVoice
		{
			float Freq[2] = { 100.0f, 100.0f };     // cyan and amber spelling of this voice's note
			float Phase[2][2] = {};
			float Gain = 0.0f, GainTarget = 0.0f;
			float SwellPhase = 0.0f, SwellRate = 0.1f, Swell = 1.0f;
			float Beat = 0.8f;                      // Hz between the two detuned stacks
			float HarmPhase[PadHarmonics] = {};
			float HarmRate[PadHarmonics] = {};
			float Harm[PadHarmonics] = {};
			bool bColor = false;
		};

		/** Root: semitones from D for the chord (0 D, 5 G, -5 A). */
		void SetChord(int32_t Root)
		{
			ChordRoot = Root;
			const float Bass = RootMidi - 24.0f + static_cast<float>(Root);          // D2, G2 or A1
			const bool bDominant = Root == -5;
			const float Notes[PadVoices][2] = {
				{ Bass, Bass },
				{ Bass + 19.0f, Bass + 19.0f },                                       // the fifth, an octave up
				{ Bass + 38.0f, Bass + 38.0f },                                       // the ninth, high and faint
				{ Bass + 27.0f, Bass + 28.0f },                                       // the third: minor or major
				{ Bass + 34.0f, Bass + (bDominant ? 34.0f : 35.0f) },                 // the seventh
			};
			for (int32_t v = 0; v < PadVoices; ++v)
			{
				Pad[v].Freq[0] = MidiToHz(Notes[v][0]);
				Pad[v].Freq[1] = MidiToHz(Notes[v][1]);
				Pad[v].bColor = Notes[v][0] != Notes[v][1];
			}
		}

		void ControlMusic(float Dt, bool bAmber)
		{
			// The chord moves rarely, and only under a fade.
			ChordTimer -= Dt * (1.0f + 1.5f * Combat);   // in a fight the harmony moves sooner
			if (ChordTimer <= 0.0f && ChordFade >= 1.0f)
			{
				bChordLeaving = true;
			}
			if (bChordLeaving)
			{
				ChordFade -= Dt / 3.0f;
				if (ChordFade <= 0.0f)
				{
					ChordFade = 0.0f;
					bChordLeaving = false;
					const float Pick = Random.Unipolar();
					int32_t Next = 0;
					if (ChordRoot == 0)
					{
						Next = Pick < 0.5f ? 5 : -5;
					}
					else if (ChordRoot == 5)
					{
						Next = Pick < 0.65f ? 0 : -5;
					}
					SetChord(Next);
					ChordTimer = Random.Range(ChordMin, ChordMax) * (Next == 0 ? 1.0f : 0.7f);
				}
			}
			else if (ChordFade < 1.0f)
			{
				ChordFade += Dt / 4.0f;
				if (ChordFade > 1.0f)
				{
					ChordFade = 1.0f;
				}
			}

			// The chord fills in as the world wakes: root and fifth first, then the third, the seventh, the ninth.
			const float R = Richness;
			const float Wanted[PadVoices] = {
				0.85f,
				0.5f + 0.2f * R,
				0.34f * Smoothstep((R - 0.35f) / 0.4f),
				0.2f + 0.4f * Smoothstep(R / 0.5f),
				0.42f * Smoothstep((R - 0.2f) / 0.5f),
			};
			const float Fade = Smoothstep(ChordFade);
			for (int32_t v = 0; v < PadVoices; ++v)
			{
				FPadVoice& Voice = Pad[v];
				Voice.SwellPhase = Frac(Voice.SwellPhase + Voice.SwellRate * Dt);
				Voice.Swell = 0.62f + 0.38f * std::sin(2.0f * Pi * Voice.SwellPhase);
				Voice.GainTarget = Wanted[v] * Fade;
				Voice.Gain += SlewCoef(1.2f, Dt) * (Voice.GainTarget - Voice.Gain);
				for (int32_t h = 0; h < PadHarmonics; ++h)
				{
					Voice.HarmPhase[h] = Frac(Voice.HarmPhase[h] + Voice.HarmRate[h] * Dt);
					const float Drift = 0.55f + 0.45f * std::sin(2.0f * Pi * Voice.HarmPhase[h]);
					// Cyan is glassy (odd harmonics, thin); amber is warm (a full, soft stack).
					const float Order = static_cast<float>(h + 1);
					const float CyanAmp = (h == 0 ? 1.0f : ((h & 1) ? 0.1f : 0.5f)) / Order;
					const float AmberAmp = 1.0f / std::pow(Order, 1.25f);
					Voice.Harm[h] = h == 0 ? 1.0f : Lerp(CyanAmp, AmberAmp, ModeBlend) * Drift;
				}
			}
			const float PadCutoff = Lerp(2600.0f, 1500.0f, ModeBlend) * (0.75f + 0.5f * R) * (1.0f - 0.8f * Dark);
			PadLp[0].SetCutoff(SampleRate, PadCutoff);
			PadLp[1].SetCutoff(SampleRate, PadCutoff);
			PadLevel = (0.022f + 0.016f * R) * (1.0f + 0.7f * PadLift) * (1.0f + HubPadLift * HubBlend);

			const float MusicCutoff = Lerp(9000.0f, 420.0f, Dark);
			MusicLp[0].SetCutoff(SampleRate, MusicCutoff);
			MusicLp[1].SetCutoff(SampleRate, MusicCutoff);
			MusicGain = 1.0f - 0.45f * Dark;

			// Bells: one to three soft notes, wandering by small steps. More often in a woken world.
			NextBell -= Dt;
			if (NextBell <= 0.0f)
			{
				NextBell = Lerp(BellGapSparse, BellGapRich, R) * Random.Range(0.6f, 1.4f);
				const float Pick = Random.Unipolar();
				const int32_t Notes = Pick < 0.5f ? 1 : (Pick < 0.85f ? 2 : 3);
				float When = 0.0f;
				for (int32_t i = 0; i < Notes; ++i)
				{
					const float Step = Random.Unipolar();
					int32_t Move = Step < 0.3f ? 1 : (Step < 0.6f ? -1 : (Step < 0.75f ? 2 : (Step < 0.9f ? -2 : 0)));
					if (BellDegree + Move > 9 || BellDegree + Move < -2)
					{
						Move = -Move;
					}
					BellDegree += Move;
					FBellSpec Bell;
					Bell.Bus = Bus_Music;
					Bell.Timbre = bAmber ? Timbre_Warm : Timbre_Glass;
					Bell.Freq = MidiToHz(RootMidi + 12.0f + ScaleSemis(bAmber, BellDegree));
					Bell.Amp = Random.Range(0.035f, 0.065f);
					Bell.Decay = Random.Range(2.2f, 3.6f) * (bAmber ? 1.15f : 1.0f);
					Bell.Attack = bAmber ? 0.012f : 0.004f;
					Bell.Pan = Random.Range(-0.6f, 0.6f);
					Bell.Send = 0.9f;
					Bell.Echo = 0.35f;
					Play(Bell, When);
					// Now and then the octave answers, very softly.
					if (Random.Unipolar() < 0.25f * R)
					{
						Bell.Freq *= 2.0f;
						Bell.Amp *= 0.4f;
						Bell.Timbre = Timbre_Pure;
						Bell.Pan = -Bell.Pan;
						Play(Bell, When + 0.21f);
					}
					When += Random.Range(0.38f, 0.9f);
				}
			}
		}

		void TickPad(FBusFrame& Bus)
		{
			float L = 0.0f;
			float R = 0.0f;
			for (int32_t v = 0; v < PadVoices; ++v)
			{
				FPadVoice& Voice = Pad[v];
				if (Voice.Gain < 1.e-4f)
				{
					continue;
				}
				for (int32_t k = 0; k < 2; ++k)
				{
					// Color voices cross-fade between their minor and major spelling; the others have one.
					const float Weight = Voice.bColor ? (k == 0 ? 1.0f - ModeBlend : ModeBlend) : (k == 0 ? 1.0f : 0.0f);
					if (Weight < 0.002f)
					{
						continue;
					}
					const float Inc = Voice.Freq[k] / SampleRate;
					const float Detune = Voice.Beat / (2.0f * Voice.Freq[k]);   // the two stacks beat about once a second
					const int32_t Harmonics = Voice.Freq[k] * static_cast<float>(PadHarmonics) < 5200.0f ? PadHarmonics : (Voice.Freq[k] * 3.0f < 5200.0f ? 3 : 2);
					float Stack[2];
					for (int32_t s = 0; s < 2; ++s)
					{
						float& P = Voice.Phase[k][s];
						P += Inc * (s == 0 ? 1.0f - Detune : 1.0f + Detune);
						if (P >= 1.0f)
						{
							P -= 1.0f;
						}
						float Sum = SinTurn(P);
						for (int32_t h = 1; h < Harmonics; ++h)
						{
							Sum += Voice.Harm[h] * SinTurn(Frac(P * static_cast<float>(h + 1)));
						}
						Stack[s] = Sum;
					}
					const float Gain = Voice.Gain * Voice.Swell * Weight;
					L += Gain * (0.85f * Stack[0] + 0.15f * Stack[1]);
					R += Gain * (0.15f * Stack[0] + 0.85f * Stack[1]);
				}
			}
			const float Level = PadLevel * (1.0f - 0.3f * KickDuck);     // the pad breathes with the kick
			L = PadLp[0].Process(L) * Level;
			R = PadLp[1].Process(R) * Level;
			Bus.DryL += L;
			Bus.DryR += R;
			Bus.RevL += 0.8f * L;
			Bus.RevR += 0.8f * R;

			// The hub's pulse.
			if (HubBlend > 0.001f)
			{
				const float Beat = HubPulse.Tick(SampleRate) + HubPulseHigh.Tick(SampleRate);
				Bus.DryL += 0.7071f * Beat;
				Bus.DryR += 0.7071f * Beat;
				Bus.RevL += 0.1f * Beat;
				Bus.RevR += 0.1f * Beat;
			}
		}

		// ---- the hub's music ----
		//
		// The same pad and the same bells, held warm and half awake (major, HubRichness), and under
		// them a slow pulse on the chord's root: strong, weak, strong, weak, like something patient
		// idling. Every eighth beat a low warm note answers a fifth up. No drums, no bass line.

		static constexpr float HubRichness = 0.6f;
		static constexpr float HubPadLift = 0.35f;      // the pad is the main thing here: a little more of it
		static constexpr float HubBeatSeconds = 1.25f;  // 48 beats a minute
		static constexpr float HubPulseLevel = 0.1f;

		void ControlHub(float Dt)
		{
			if (HubBlend < 0.001f)
			{
				HubBeatTimer = 0.6f;
				HubBeat = 0;
				return;
			}
			HubBeatTimer -= Dt;
			if (HubBeatTimer > 0.0f)
			{
				return;
			}
			HubBeatTimer += HubBeatSeconds;
			const bool bStrong = (HubBeat & 1) == 0;
			const float Level = HubPulseLevel * HubBlend * (bStrong ? 1.0f : 0.55f) * Smoothstep(ChordFade + 0.4f);
			const float Root = MidiToHz(RootMidi - 24.0f + static_cast<float>(ChordRoot));     // D2, G2 or A1
			HubPulse.Trigger(Level, SampleRate, Root, 0.12f * Root, 0.95f, 0.06f, 1.4f);
			// An octave up, so the pulse is still there on small speakers.
			HubPulseHigh.Trigger(0.8f * Level, SampleRate, 2.0f * Root, 0.0f, 0.45f, 0.05f, 1.2f);
			if ((HubBeat & 7) == 6)
			{
				FBellSpec Answer;
				Answer.Bus = Bus_Music;
				Answer.Timbre = Timbre_Warm;
				Answer.Freq = MidiToHz(RootMidi - 5.0f + static_cast<float>(ChordRoot));
				Answer.Amp = 0.035f * HubBlend;
				Answer.Decay = 2.4f;
				Answer.Attack = 0.02f;
				Answer.Pan = (HubBeat & 8) ? 0.3f : -0.3f;
				Answer.Send = 0.8f;
				Answer.Echo = 0.2f;
				Play(Answer, 0.5f * HubBeatSeconds);
			}
			++HubBeat;
		}

		// ---- combat music ----
		//
		// A sixteenth-note clock drives a kick, a hat, a snare, a gated bass, an arpeggio of bells and,
		// for the boss, chord stabs. Each comes in at its own point as Combat rises, so the music
		// grows instead of switching: ticks and a sparse bass first (0.1), the kick (0.25), the
		// arpeggio and the snare (0.5), everything doubled up and the stabs (0.9). All of it follows
		// the pad's chord (taken at each bar line) and the light's scale.

		static constexpr float KickLevel = 0.8f;
		static constexpr float BassAmp = 0.3f;
		static constexpr float HatLevel = 0.12f;
		static constexpr float SnareLevel = 0.32f;
		static constexpr float ArpLevel = 0.1f;
		static constexpr float StabAmp = 0.075f;
		static constexpr float HeartLevel = 1.7f;
		static constexpr int32_t StabNotes = 4;

		void ControlCombat(float Dt, bool bAmber)
		{
			const bool bHub = Params.Hub > 0.5f;     // no fight, and no heartbeat, in the hub
			const float Wanted = bHub ? 0.0f : Clamp01(Params.Combat);
			Combat += SlewCoef(Wanted > Combat ? 0.7f : 1.3f, Dt) * (Wanted - Combat);
			const float LowNow = Params.LowHealth > 0.5f && Params.Dead < 0.5f && !bHub ? 1.0f : 0.0f;
			HeartGain += SlewCoef(0.25f, Dt) * (LowNow - HeartGain);
			KickDuck += SlewCoef(0.003f, Dt) * (KickDuckTarget - KickDuck);
			KickDuckTarget -= KickDuckTarget * SlewCoef(0.09f, Dt);

			if (Combat < 0.004f && HeartGain < 0.01f)
			{
				// Idle: the next fight starts on a downbeat.
				SeqStep = -1;
				SeqTime = 100.0f;
				return;
			}

			const float C = Combat;
			CombatGain = 0.8f + 0.4f * C;      // and all of it louder as it grows
			const float StepLen = 15.0f / Lerp(CombatBpmLow, CombatBpmHigh, C);
			BassLp.Set(SampleRate, 200.0f + 500.0f * C + BassBite * (500.0f + 1500.0f * C), 1.5f);
			BassBite -= BassBite * SlewCoef(0.05f, Dt);
			const float StabCutoff = 700.0f + StabBite * 2600.0f;
			StabLp[0].Set(SampleRate, StabCutoff, 1.0f);
			StabLp[1].Set(SampleRate, StabCutoff, 1.0f);
			StabBite -= StabBite * SlewCoef(0.09f, Dt);

			SeqTime += Dt;
			if (SeqTime >= StepLen)
			{
				SeqTime = SeqTime > 2.0f * StepLen ? 0.0f : SeqTime - StepLen;
				++SeqStep;
				SeqTick(C, StepLen, bAmber);
			}
		}

		void SeqTick(float C, float StepLen, bool bAmber)
		{
			const int32_t S = SeqStep & 15;            // sixteenth in the bar
			const int32_t Bar = (SeqStep >> 4) & 3;    // bar in the four-bar phrase
			if (S == 0)
			{
				SeqRoot = static_cast<float>(ChordRoot);
			}
			const float Vel = SeqRandom.Range(0.85f, 1.0f);

			// Low health: a heartbeat on the half bar, lub and dub, with the music if there is any.
			if (HeartGain > 0.01f)
			{
				if ((S & 7) == 0)
				{
					Heart.Trigger(HeartLevel * HeartGain, SampleRate, 62.0f, 95.0f, 0.24f, 0.07f, 6.0f);
				}
				else if ((S & 7) == 2)
				{
					Heart.Trigger(0.7f * HeartLevel * HeartGain, SampleRate, 74.0f, 105.0f, 0.2f, 0.07f, 6.0f);
				}
			}
			if (C < 0.004f)
			{
				return;
			}

			// Kick: half time at first, four on the floor from about 0.4, pushes added near the top.
			const float KickGain = Smoothstep((C - 0.14f) / 0.22f);
			float KickHit = 0.0f;
			if ((S & 7) == 0)
			{
				KickHit = 1.0f;
			}
			else if ((S & 3) == 0)
			{
				KickHit = Smoothstep((C - 0.32f) / 0.15f);
			}
			else if (S == 14 && (Bar & 1) != 0)
			{
				KickHit = 0.8f * Smoothstep((C - 0.55f) / 0.15f);
			}
			else if ((S == 7 && Bar == 3) || (S == 11 && Bar == 1))
			{
				KickHit = 0.75f * Smoothstep((C - 0.85f) / 0.1f);
			}
			if (KickGain * KickHit > 0.01f)
			{
				KickDrum.Trigger(KickLevel * CombatGain * KickGain * KickHit, SampleRate, 47.0f, 125.0f, 0.3f, 0.07f, 2.6f);
				KickDuckTarget = KickGain * KickHit;
			}

			// Hat: eighth-note ticks first, then sixteenths with the off-beat open.
			const float HatGain = Smoothstep((C - 0.03f) / 0.2f);
			const float HatHit = (S & 1) != 0 ? 0.45f * Smoothstep((C - 0.25f) / 0.15f) : ((S & 3) == 2 ? 1.0f : 0.7f);
			if (HatGain * HatHit > 0.01f)
			{
				const bool bOpen = (S & 3) == 2 && C > 0.55f;
				Hat.Trigger(HatLevel * CombatGain * HatGain * HatHit * Vel, bOpen ? 0.16f : 0.04f, SampleRate, (S & 1) != 0 ? 0.3f : -0.2f);
			}

			// Snare on two and four; a roll into the phrase's end when it is a boss.
			const float SnareGain = Smoothstep((C - 0.45f) / 0.2f);
			float SnareHit = 0.0f;
			if ((S & 7) == 4)
			{
				SnareHit = 1.0f;
			}
			else if (Bar == 3 && S >= 13)
			{
				SnareHit = (0.35f + 0.15f * static_cast<float>(S - 13)) * Smoothstep((C - 0.8f) / 0.1f);
			}
			if (SnareGain * SnareHit > 0.01f)
			{
				Snare.Trigger(SnareLevel * CombatGain * SnareGain * SnareHit * Vel, 0.16f, SampleRate, 0.08f);
				SnareBody.Trigger(0.8f * SnareLevel * CombatGain * SnareGain * SnareHit, SampleRate, 165.0f, 70.0f, 0.11f, 0.03f, 1.5f);
			}

			// Bass: a gated ostinato on the chord's root, reaching for the octave, the fifth and the seventh.
			static constexpr int32_t Rest = -99;
			static const int32_t BassA[16] = { 0, Rest, 0, 0, Rest, 0, 5, 0, 0, Rest, 0, 3, Rest, 0, 4, 5 };
			static const int32_t BassB[16] = { 0, Rest, 0, 0, Rest, 0, 5, 0, 0, Rest, 0, 5, 4, Rest, 3, 2 };
			const float BassGain = Smoothstep((C - 0.06f) / 0.25f);
			const int32_t BassNote = ((Bar & 1) != 0 ? BassB : BassA)[S];
			if (BassGain > 0.01f && BassNote != Rest && ((S & 1) == 0 || C > 0.42f))
			{
				BassInc = MidiToHz(RootMidi - 24.0f + SeqRoot + ScaleSemis(bAmber, BassNote)) / SampleRate;
				BassLevel = BassAmp * CombatGain * BassGain * ((S & 3) == 0 ? 1.0f : 0.8f);
				BassHold = static_cast<int32_t>(0.5f * StepLen * SampleRate);
				BassBite = 1.0f;
			}

			// Arpeggio: bells running up and down the scale over the chord, eighths, then sixteenths.
			static const int32_t Shape[8] = { 0, 2, 3, 5, 7, 5, 3, 2 };
			static const int32_t Lift[4] = { 0, 0, 1, -1 };
			const float ArpGain = Smoothstep((C - 0.34f) / 0.3f);
			if (ArpGain > 0.01f && ((S & 1) == 0 || C > 0.6f))
			{
				FBellSpec Note;
				Note.Bus = Bus_Music;
				Note.Timbre = bAmber ? Timbre_Warm : Timbre_Glass;
				Note.Freq = MidiToHz(RootMidi + 12.0f + SeqRoot + ScaleSemis(bAmber, Shape[S & 7] + Lift[Bar]));
				Note.Amp = ArpLevel * CombatGain * ArpGain * ((S & 3) == 0 ? 1.0f : 0.7f) * Vel;
				Note.Decay = 0.26f;
				Note.Attack = 0.002f;
				Note.Pan = (S & 1) != 0 ? 0.45f : -0.45f;
				Note.Send = 0.5f;
				Note.Echo = 0.12f;
				Play(Note);
			}

			// Stabs: the boss's chord, hammered against the beat.
			const float StabGain = Smoothstep((C - 0.8f) / 0.17f);
			const bool bStab = S == 0 || S == 3 || S == 6 || ((Bar & 1) != 0 && (S == 10 || S == 12));
			if (StabGain > 0.01f && bStab)
			{
				const float Base = RootMidi - 12.0f + SeqRoot;
				const float Notes[StabNotes] = { Base, Base + 7.0f, Base + 12.0f, Base + 12.0f + ScaleSemis(bAmber, 2) };
				for (int32_t i = 0; i < StabNotes; ++i)
				{
					StabInc[i] = MidiToHz(Notes[i]) * (1.0f + 0.003f * static_cast<float>(i - 1)) / SampleRate;
				}
				StabLevel = StabAmp * CombatGain * StabGain * (S == 0 ? 1.0f : 0.8f);
				StabHold = static_cast<int32_t>(0.6f * StepLen * SampleRate);
				StabBite = 1.0f;
			}
		}

		void TickCombat(FBusFrame& Music, FBusFrame& Hit)
		{
			const float Beat = Heart.Tick(SampleRate);
			Hit.DryL += 0.7071f * Beat;
			Hit.DryR += 0.7071f * Beat;

			const float Drum = KickDrum.Tick(SampleRate) + SnareBody.Tick(SampleRate);
			Music.DryL += 0.7071f * Drum;
			Music.DryR += 0.7071f * Drum;
			if (Hat.Env >= 1.e-4f)
			{
				Music.Add(Hat.Tick(), Hat.GainL, Hat.GainR, 0.12f, 0.0f);
			}
			if (Snare.Env >= 1.e-4f)
			{
				Music.Add(Snare.Tick(), Snare.GainL, Snare.GainR, 0.3f, 0.0f);
			}

			// Bass: a sawtooth and its fundamental, through a filter that snaps shut after every note.
			const float BassTarget = BassHold > 0 ? BassLevel : 0.0f;
			if (BassHold > 0)
			{
				--BassHold;
			}
			BassEnv += (BassTarget > BassEnv ? BassAttack : BassRelease) * (BassTarget - BassEnv);
			if (BassEnv > 1.e-4f)
			{
				BassPhase += BassInc;
				if (BassPhase >= 1.0f)
				{
					BassPhase -= 1.0f;
				}
				BassLp.Process(2.0f * BassPhase - 1.0f - PolyBlep(BassPhase, BassInc));
				const float Bass = (BassLp.Low + 0.7f * SinTurn(BassPhase)) * BassEnv * (1.0f - 0.5f * KickDuck);
				Music.DryL += 0.7071f * Bass;
				Music.DryR += 0.7071f * Bass;
			}

			const float StabTarget = StabHold > 0 ? StabLevel : 0.0f;
			if (StabHold > 0)
			{
				--StabHold;
			}
			StabEnv += (StabTarget > StabEnv ? BassAttack : 0.25f * BassRelease) * (StabTarget - StabEnv);
			if (StabEnv > 1.e-4f)
			{
				float L = 0.0f;
				float R = 0.0f;
				for (int32_t i = 0; i < StabNotes; ++i)
				{
					StabPhase[i] += StabInc[i];
					if (StabPhase[i] >= 1.0f)
					{
						StabPhase[i] -= 1.0f;
					}
					const float Saw = 2.0f * StabPhase[i] - 1.0f - PolyBlep(StabPhase[i], StabInc[i]);
					L += (i & 1) != 0 ? 0.35f * Saw : Saw;
					R += (i & 1) != 0 ? Saw : 0.35f * Saw;
				}
				StabLp[0].Process(L);
				StabLp[1].Process(R);
				L = StabLp[0].Low * StabEnv;
				R = StabLp[1].Low * StabEnv;
				Music.DryL += L;
				Music.DryR += R;
				Music.RevL += 0.35f * L;
				Music.RevR += 0.35f * R;
			}
		}

		/** The title: an open fifth rising out of the dark, and one bell. */
		void PlayIntro()
		{
			FSwellSpec Open;
			static const float Notes[5] = { -24.0f, -17.0f, -12.0f, -5.0f, 2.0f };
			Open.Count = 5;
			for (int32_t i = 0; i < 5; ++i)
			{
				Open.Freq[i] = MidiToHz(RootMidi + Notes[i]);
			}
			Open.Bus = Bus_Music;
			Open.Amp = 0.03f;
			Open.Attack = 1.8f;
			Open.Hold = 1.2f;
			Open.Release = 6.0f;
			Open.Strum = 0.12f;
			Open.Bright = 0.4f;
			Open.Send = 0.8f;
			Play(Open);
			FBellSpec Bell;
			Bell.Bus = Bus_Music;
			Bell.Timbre = Timbre_Glass;
			Bell.Freq = MidiToHz(RootMidi + 19.0f);
			Bell.Amp = 0.07f;
			Bell.Decay = 4.0f;
			Bell.Pan = 0.15f;
			Bell.Send = 0.9f;
			Bell.Echo = 0.35f;
			Play(Bell, 1.1f);
			Bell.Freq = MidiToHz(RootMidi + 26.0f);
			Bell.Amp = 0.04f;
			Bell.Pan = -0.3f;
			Play(Bell, 1.75f);
		}

		void PlayHome()
		{
			FSwellSpec Home;
			static const float Notes[8] = { -24.0f, -17.0f, -12.0f, -5.0f, 0.0f, 4.0f, 7.0f, 14.0f };
			Home.Count = 8;
			for (int32_t i = 0; i < 8; ++i)
			{
				Home.Freq[i] = MidiToHz(RootMidi + Notes[i]);
			}
			Home.Amp = 0.042f;
			Home.Attack = 0.9f;
			Home.Hold = 2.6f;
			Home.Release = 7.0f;
			Home.Strum = 0.05f;
			Home.Bright = 0.55f;
			Home.Send = 0.8f;
			Play(Home);
			static const float Climb[7] = { 12.0f, 16.0f, 19.0f, 24.0f, 28.0f, 31.0f, 36.0f };
			for (int32_t i = 0; i < 7; ++i)
			{
				FBellSpec Bell;
				Bell.Bus = Bus_Music;
				Bell.Timbre = Timbre_Glass;
				Bell.Freq = MidiToHz(RootMidi + Climb[i]);
				Bell.Amp = 0.085f - 0.006f * static_cast<float>(i);
				Bell.Decay = 3.2f;
				Bell.Pan = -0.6f + 0.2f * static_cast<float>(i);
				Bell.Send = 0.9f;
				Bell.Echo = 0.35f;
				Play(Bell, 0.15f + 0.14f * static_cast<float>(i));
			}
			PadLift = 1.0f;
		}

		// ---- robot ----

		void ControlRobot(float Dt)
		{
			// The hum climbs with speed and stays in key: A2 at rest, D3 at a run, higher in a dash.
			// Amber sits a minor third lower (F#2 to B2), which is in its scale.
			const float S = SpeedSmooth;
			const float Octaves = 0.4167f * (S < 1.2f ? S : 1.2f) + 0.3f * (S > 1.2f ? S - 1.2f : 0.0f);
			HumFreq = MidiToHz(RootMidi - 17.0f) * std::exp2(Octaves) * Lerp(1.0f, 0.8409f, ModeBlend);
			HumWander.Step(Random, Dt, 1.7f);
			const float Alive = (1.0f - Dark) * (1.0f - 0.5f * Clamp01(Params.Finished));
			HumLevel = (0.004f + 0.009f * Clamp01(S) + 0.01f * Clamp01(S - 1.0f)) * (0.7f + 0.6f * HumWander.Value) * Alive;
			WhineLevel = 0.0022f * Clamp01(S * S) * Alive;
			HumLp.SetCutoff(SampleRate, Lerp(1900.0f, 1250.0f, ModeBlend) * (1.0f + 0.6f * Clamp01(S)));
			ScrapeBand.Set(SampleRate, 3300.0f + 500.0f * HumWander.Value, 1.3f);
			HissBand.Set(SampleRate, 5200.0f, 0.9f);
			GrindLow.Set(SampleRate, 95.0f, 0.9f);
			GrindClank.Set(SampleRate, 410.0f + 60.0f * HumWander.Value, Lerp(5.0f, 1.8f, SurgeBlend));
			GrindBandA.Set(SampleRate, 880.0f + 140.0f * HumWander.Value, 2.2f);
			GrindBandB.Set(SampleRate, 2350.0f - 200.0f * HumWander.Value, 3.0f);
			GlideWander.Step(GlideNoise, Dt, 0.9f);
			GlideAir.Set(SampleRate, 1250.0f + 700.0f * GlideWander.Value, 0.7f);
			GlideBody.Set(SampleRate, 540.0f + 120.0f * GlideWander.Value, 1.4f);
			FlutterRate = 15.0f + 7.0f * GlideWander.Value;
			// The lance charging: a whine climbing two octaves, D4 to D6, trembling faster as it fills.
			ChargeFreq = MidiToHz(RootMidi) * std::exp2(2.0f * ChargeLevel);
			ChargeBand.Set(SampleRate, 2.0f * ChargeFreq, 4.0f);
			ChargeTremRate = 9.0f + 22.0f * ChargeLevel;
		}

		void TickRobot(FBusFrame& Bus)
		{
			// Hum: a soft harmonic stack with a little motor whine on top.
			HumPhase += HumFreq / SampleRate;
			if (HumPhase >= 1.0f)
			{
				HumPhase -= 1.0f;
			}
			float Hum = 0.45f * SinTurn(HumPhase) + SinTurn(Frac(2.0f * HumPhase)) + 0.8f * SinTurn(Frac(3.0f * HumPhase))
				+ 0.42f * SinTurn(Frac(4.0f * HumPhase)) + 0.3f * SinTurn(Frac(5.0f * HumPhase)) + 0.2f * SinTurn(Frac(7.0f * HumPhase));
			Hum = HumLp.Process(Hum) * HumLevel;
			Hum += WhineLevel * SinTurn(Frac(12.0f * HumPhase + 0.004f * HumNoise.Bipolar()));
			float Mono = Hum;

			// Wall slide: a fine, grainy scrape.
			if (SlideGain > 0.001f)
			{
				const float Grain = ScrapeRough.Process(ScrapeNoise.Bipolar()) * 6.0f;
				ScrapeBand.Process(ScrapeNoise.Bipolar());
				Mono += ScrapeBand.Band * (0.35f + Grain * Grain) * 0.2f * SlideGain;
			}
			// Light barrier: the hiss of passing through a field of your own color.
			if (HissGain > 0.001f)
			{
				HissPhase += 100.0f / SampleRate;
				if (HissPhase >= 1.0f)
				{
					HissPhase -= 1.0f;
				}
				HissBand.Process(HissNoise.Bipolar());
				const float Buzz = HissPhase < 0.5f ? 1.0f : 0.45f;
				Mono += (HissBand.Band + 0.6f * HissBand.High) * Buzz * 0.13f * HissGain;
			}
			// Gliding: the fins beat the air, one after the other. Soft, and it never quite repeats.
			if (GlideGain > 0.001f)
			{
				FlutterPhase += FlutterRate / SampleRate;
				if (FlutterPhase >= 1.0f)
				{
					FlutterPhase -= 1.0f;
				}
				const float Flap = 0.5f + 0.5f * SinTurn(FlutterPhase);
				const float Air = GlidePink.Process(GlideNoise.Bipolar());
				GlideAir.Process(Air);
				GlideBody.Process(Air);
				Mono += (GlideAir.Band * (0.3f + 0.7f * Flap) + 0.8f * GlideBody.Band * (1.0f - 0.7f * Flap)) * GlideLevel * GlideGain;
			}
			// Sliding along the floor: a hissing scrape, lower and rougher than the wall's.
			if (SkidGain > 0.001f)
			{
				const float White = SkidNoise.Bipolar();
				const float Grain = SkidRough.Process(White) * 6.0f;
				SkidBand.Process(White);
				SkidHiss.Process(White);
				Mono += (SkidBand.Band * (0.35f + Grain * Grain) * 0.24f + SkidHiss.Band * 0.025f) * SkidGain;
			}
			// The lance charging.
			if (ChargeGain > 0.001f)
			{
				ChargePhase += ChargeFreq / SampleRate;
				if (ChargePhase >= 1.0f)
				{
					ChargePhase -= 1.0f;
				}
				ChargeTrem += ChargeTremRate / SampleRate;
				if (ChargeTrem >= 1.0f)
				{
					ChargeTrem -= 1.0f;
				}
				const float Whine = SinTurn(ChargePhase) + 0.4f * SinTurn(Frac(2.0f * ChargePhase)) + 0.22f * SinTurn(Frac(3.0f * ChargePhase)) + 0.1f * SinTurn(Frac(5.0f * ChargePhase));
				ChargeBand.Process(ChargeNoise.Bipolar());
				Mono += (Whine * (0.75f + 0.25f * SinTurn(ChargeTrem)) * 0.04f + ChargeBand.Band * 0.05f) * ChargeGain;
			}
			Bus.DryL += 0.7071f * Mono;
			Bus.DryR += 0.7071f * Mono;
			Bus.RevL += 0.12f * Mono;
			Bus.RevR += 0.12f * Mono;
			Bus.Echo += 0.1f * (Mono - Hum);

			// The grinder: a wheel the size of a house, behind you (to the left). A floor-shaking
			// rumble, each tooth landing like a hammer, and steel screaming where it bites.
			// As the surge (Params.Surge) the same voice comes from below, in the middle, and has no
			// teeth: it roils, a broad roar swelling and sinking, with less steel in it.
			if (GrindGain > 0.001f)
			{
				ToothPhase += 15.8f / SampleRate;   // 38 teeth at 150 degrees a second
				if (ToothPhase >= 1.0f)
				{
					ToothPhase -= 1.0f;
				}
				GrindSubPhase += 47.0f / SampleRate;
				if (GrindSubPhase >= 1.0f)
				{
					GrindSubPhase -= 1.0f;
				}
				const float Roil = Clamp01(0.5f + 30.0f * SurgeRoil.Process(GrindNoise[0].Bipolar()));
				const float Tooth = Lerp(std::exp(-6.0f * ToothPhase), Roil, SurgeBlend);
				GrindBrown = 0.996f * GrindBrown + 0.06f * GrindNoise[0].Bipolar();
				GrindLow.Process(GrindBrown);
				const float Rumble = GrindLow.Low * (0.55f + 0.45f * Tooth);
				const float Thud = SinTurn(GrindSubPhase) * Tooth;
				const float Steel = GrindNoise[1].Bipolar();
				const float Grain = GrindRough.Process(Steel) * 7.0f;
				GrindClank.Process(Steel);
				GrindBandA.Process(Steel);
				GrindBandB.Process(Steel);
				// The clank rings in the midrange, so the wheel is heard on small speakers too.
				const float Clank = GrindClank.Band * Tooth * Tooth;
				const float Screech = (GrindBandA.Band + 0.55f * GrindBandB.Band) * (0.2f + Grain * Grain) * (0.35f + 0.65f * Tooth);
				const float Near = GrindGain * GrindGain;
				const float Grind = GrindGain * (GrindMix[0] * Rumble * Lerp(1.0f, SurgeMix[0], SurgeBlend) + GrindMix[1] * Thud * Lerp(1.0f, SurgeMix[1], SurgeBlend) + GrindMix[2] * Clank * Lerp(1.0f, SurgeMix[2], SurgeBlend))
					+ Near * GrindMix[3] * Screech * Lerp(1.0f, SurgeMix[3], SurgeBlend);
				const float Left = Lerp(0.92f, 0.7f, SurgeBlend);
				const float Right = Lerp(0.42f, 0.7f, SurgeBlend);
				Bus.DryL += Left * Grind;
				Bus.DryR += Right * Grind;
				Bus.RevL += Lerp(0.22f, 0.2f, SurgeBlend) * Grind;
				Bus.RevR += Lerp(0.16f, 0.2f, SurgeBlend) * Grind;
			}
		}

		// ---- state ----

		struct FPending
		{
			int32_t Kind = 0;      // 0 free, 1 bell, 2 sweep
			float Seconds = 0.0f;
			FBellSpec Bell;
			FSweepSpec Sweep;
		};

		float SampleRate = 48000.0f;
		float StepSeconds = 16.0f / 48000.0f;
		int32_t ControlCountdown = 0;
		FParams Params;
		FNoise Random;

		FBell Bells[72];
		FSweep Sweeps[44];
		FSwell Swells[6];
		FLamp Lamps[3];
		FBrass Brass[12];
		FGroan Groans[2];
		FPending Pending[160];

		FReverb Reverb;
		FEcho Echo;
		FLimiter Limiter;
		FGlue Glue;
		FOnePole DcBlock[2];

		// Smoothed parameters
		float Volume = 1.0f;
		float MasterFade = 0.0f;
		float ModeBlend = 0.0f;
		float Richness = 0.0f;
		float LampBed = 0.0f;
		float Dark = 0.0f;
		float SpeedSmooth = 0.0f;
		float SlideGain = 0.0f;
		float HissGain = 0.0f;
		float GrindGain = 0.0f;
		float SurgeBlend = 0.0f;
		float GlideGain = 0.0f;

		float MusicVolume = 1.0f, SfxVolume = 1.0f;     // the sliders, squared
		float HubBlend = 0.0f;
		bool bStarted = false;

		// The hub's pulse
		FThump HubPulse, HubPulseHigh;
		float HubBeatTimer = 0.6f;
		int32_t HubBeat = 0;

		// Progression, story and the screens
		FNoise UiRandom;
		float SinceHover = 10.0f, SinceType = 10.0f, SinceLumen = 10.0f;
		bool bHoverFlip = false;
		int32_t LumenStep = 0;
		int32_t TalkLeft = 0;         // characters of a lamp's line still to blip
		float TalkTimer = 0.0f;
		static constexpr float TalkSeconds = 0.06f;     // per character: the pace the subtitle is typed at

		// The places (see ControlPlaces)
		FNoise PlaceRandom;
		int32_t Place = Place_Sump;
		bool bPlaceSet = false;
		float PlaceGain[Place_Num] = { 1.0f, 0.0f, 0.0f, 0.0f, 0.0f };
		float HallBed = 1.0f, HallAir = 1.0f;
		// glasshouse
		FNoise WindNoise[2];
		FPink WindPink[2];
		FSvf WindBand[2], WindHigh[2], Whistle;
		FWander WindWander[2], WindGust, WhistleWander;
		float WindLevel = 0.3f, WhistleLevel = 0.0f;
		float NextLeak = 1.5f, NextChirp = 3.0f, NextTink = 7.0f;
		// data core
		float DataPhase[2] = { 0.0f, 0.0f };
		float DataClock = 0.0f;
		int32_t DataStep = 0;
		uint32_t DataWord = 0x8A25u, DataPitch = 0x5C31u;
		FPip DataPip[2];
		float DataPipFreq = 2349.3f, DataPipPan = 0.0f;
		int32_t DataBurst = 0;
		float DataBurstTimer = 0.0f;
		float NextDataSweep = 5.0f;
		// cleanroom
		FNoise CleanNoise[2];
		FOnePole CleanLp[2], CleanAir[2];
		FWander CleanWander;
		float CleanPhase[3] = { 0.0f, 0.0f, 0.0f };
		float CleanLevel = 1.0f;
		// workshop
		FNoise WorkNoise;
		FPink WorkPink;
		FSvf WorkBand;
		float WorkPhase[2] = { 0.0f, 0.0f };
		float WorkTremPhase = 0.0f, WorkTrem = 1.0f;
		float NextWorkTink = 9.0f;

		// Ambience
		FNoise DroneNoise[2], AirNoise[2];
		float DroneBrown[2] = { 0.0f, 0.0f };
		FSvf DroneLp[2], AirBand[2];
		FPink AirPink[2];
		FWander DroneWander, AirWander[2], GustWander;
		float BreathPhase = 0.0f, BreathLevel = 0.0f, AirLevel = 0.3f, SubLevel = 0.8f;
		float SubPhase[3] = { 0.0f, 0.0f, 0.0f };
		float MainsPhase = 0.0f;
		float NextClank = 6.0f, NextGroan = 9.0f, NextDrip = 3.0f, NextPump = 2.0f;

		// Music
		FPadVoice Pad[PadVoices];
		FOnePole PadLp[2], MusicLp[2];
		int32_t ChordRoot = 0;
		float ChordTimer = 20.0f, ChordFade = 1.0f;
		bool bChordLeaving = false;
		float PadLevel = 0.02f, PadLift = 0.0f, MusicGain = 1.0f;
		float NextBell = 4.0f;
		int32_t BellDegree = 3;
		float PendingHome = 0.0f;
		float PendingIntro = 0.0f;

		// Combat music
		FNoise SeqRandom;
		float Combat = 0.0f;
		float SeqTime = 100.0f, SeqRoot = 0.0f;
		int32_t SeqStep = -1;
		FThump KickDrum, SnareBody, Heart;
		FNoiseHit Hat, Snare;
		float KickDuck = 0.0f, KickDuckTarget = 0.0f;
		FSvf BassLp, StabLp[2];
		float BassPhase = 0.0f, BassInc = 0.001f, BassEnv = 0.0f, BassLevel = 0.0f, BassBite = 0.0f;
		float BassAttack = 0.01f, BassRelease = 0.002f;
		int32_t BassHold = 0;
		float StabPhase[StabNotes] = {}, StabInc[StabNotes] = {};
		float StabEnv = 0.0f, StabLevel = 0.0f, StabBite = 0.0f;
		int32_t StabHold = 0;
		float HeartGain = 0.0f, CombatGain = 1.0f;

		// Combat cues
		bool bShotFlip = false;
		float ShotHeat = 0.0f;        // enemy shots lately: the more, the thinner each one
		float BlastHeat = 0.0f;       // explosions lately
		float SinceKill = 10.0f;
		float DuckAll = 0.0f, DuckAllTarget = 0.0f, DuckAllHold = 0.0f;
		float DuckMusic = 0.0f, DuckMusicTarget = 0.0f, DuckMusicHold = 0.0f;

		// Overdrive
		float Warp = 0.0f, WarpPos = 1.0f;
		float WarpFrom[2] = { 0.0f, 0.0f }, WarpTo[2] = { 0.0f, 0.0f };
		FSvf WaterLp[2];
		bool bWarping = false;

		// Robot
		FNoise HumNoise, ScrapeNoise, HissNoise;
		FOnePole HumLp, ScrapeRough;
		FSvf ScrapeBand, HissBand;
		FWander HumWander;
		float HumPhase = 0.0f, HumFreq = 80.0f, HumLevel = 0.0f, WhineLevel = 0.0f;
		float HissPhase = 0.0f;
		FNoise SkidNoise, ChargeNoise;
		FOnePole SkidRough;
		FSvf SkidBand, SkidHiss, ChargeBand;
		float SkidGain = 0.0f;
		float ChargeGain = 0.0f, ChargeLevel = 0.0f, ChargeFreq = 300.0f, ChargePhase = 0.0f, ChargeTrem = 0.0f, ChargeTremRate = 10.0f;

		// Gliding
		static constexpr float GlideLevel = 0.27f;
		FNoise GlideNoise;
		FPink GlidePink;
		FSvf GlideAir, GlideBody;
		FWander GlideWander;
		float FlutterPhase = 0.0f, FlutterRate = 18.0f;

		// The grinder
		FNoise GrindNoise[2];
		FOnePole GrindRough, SurgeRoil;
		FSvf GrindLow, GrindClank, GrindBandA, GrindBandB;
	public:
		/** Rumble, thud, clank, screech. */
		float GrindMix[4] = { 0.55f, 0.4f, 3.0f, 2.4f };
		/** The same four as the surge, relative to the grinder's. */
		float SurgeMix[4] = { 0.6f, 0.22f, 0.5f, 0.3f };
	private:
		float GrindBrown = 0.0f, ToothPhase = 0.0f, GrindSubPhase = 0.0f;
	};

	// ---------------------------------------------------------------------------------------------
	// Cue queue: one writer (game thread), one reader (audio thread), no locks, no allocation.

	class FEventQueue
	{
	public:
		/** Game thread. Drops the cue if the audio thread has fallen far behind. */
		bool Push(const FEvent& Event)
		{
			const uint32_t At = Head.load(std::memory_order_relaxed);
			if (At - Tail.load(std::memory_order_acquire) >= Size)
			{
				return false;
			}
			Items[At & (Size - 1)] = Event;
			Head.store(At + 1, std::memory_order_release);
			return true;
		}

		/** Audio thread. */
		bool Pop(FEvent& OutEvent)
		{
			const uint32_t At = Tail.load(std::memory_order_relaxed);
			if (At == Head.load(std::memory_order_acquire))
			{
				return false;
			}
			OutEvent = Items[At & (Size - 1)];
			Tail.store(At + 1, std::memory_order_release);
			return true;
		}

	private:
		static constexpr uint32_t Size = 128;   // power of two
		FEvent Items[Size];
		std::atomic<uint32_t> Head{ 0 };
		std::atomic<uint32_t> Tail{ 0 };
	};
}
