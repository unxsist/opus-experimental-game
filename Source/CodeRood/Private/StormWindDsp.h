#pragma once

// The storm's voice, as plain DSP with no engine dependencies (so it can be rendered and measured
// offline). Everything here runs on the audio render thread and never allocates.
//
// Layers, all driven by three smoothed parameters (intensity, speed, size):
//   sub      brown noise through a steep low-pass: the ground-shaking rumble (mono)
//   roar     pink noise through two wandering resonant band-passes: the freight train
//   body     low-passed pink noise under the roar, so it reads as one mass of air
//   howl     white noise through two narrow gliding band-passes, circling the listener
//   air      a little band-passed rustle; mostly heard on the small dust devil
//   gusts    slow random swells that push level and pitch of everything up
//   whooshes short swept-noise cues for captures (rising) and throws (falling)

#include <cmath>

namespace StormWind
{
	constexpr float Pi = 3.14159265358979f;

	inline float Lerp(float A, float B, float T) { return A + (B - A) * T; }
	inline float Clamp(float X, float Lo, float Hi) { return X < Lo ? Lo : (X > Hi ? Hi : X); }
	inline float Clamp01(float X) { return Clamp(X, 0.0f, 1.0f); }
	inline float Octaves(float N) { return std::exp2(N); }
	inline float Smoothstep(float T) { T = Clamp01(T); return T * T * (3.0f - 2.0f * T); }

	/** Rational tanh: unity slope near zero, saturates smoothly towards +-1. */
	inline float SoftClip(float X)
	{
		X = Clamp(X, -3.0f, 3.0f);
		return X * (27.0f + X * X) / (27.0f + 9.0f * X * X);
	}

	/** xorshift32: fast, allocation free, good enough for audio noise. */
	struct FNoise
	{
		uint32 State = 0x9E3779B9u;

		void Seed(uint32 InSeed) { State = InSeed ? InSeed : 0x9E3779B9u; }
		float Bipolar()
		{
			State ^= State << 13;
			State ^= State >> 17;
			State ^= State << 5;
			return static_cast<float>(static_cast<int32>(State)) * (1.0f / 2147483648.0f);
		}
		float Unipolar() { return 0.5f + 0.5f * Bipolar(); }
		float Range(float Min, float Max) { return Min + (Max - Min) * Unipolar(); }
	};

	/** RBJ cookbook biquad, transposed direct form II. */
	struct FBiquad
	{
		float B0 = 1.0f, B1 = 0.0f, B2 = 0.0f, A1 = 0.0f, A2 = 0.0f;
		float Z1 = 0.0f, Z2 = 0.0f;

		void LowPass(float SampleRate, float Freq, float Q)
		{
			float CosW, Alpha, A0;
			Prepare(SampleRate, Freq, Q, CosW, Alpha, A0);
			B0 = 0.5f * (1.0f - CosW) / A0;
			B1 = (1.0f - CosW) / A0;
			B2 = B0;
		}

		void HighPass(float SampleRate, float Freq, float Q)
		{
			float CosW, Alpha, A0;
			Prepare(SampleRate, Freq, Q, CosW, Alpha, A0);
			B0 = 0.5f * (1.0f + CosW) / A0;
			B1 = -(1.0f + CosW) / A0;
			B2 = B0;
		}

		/** Constant 0 dB peak gain. */
		void BandPass(float SampleRate, float Freq, float Q)
		{
			float CosW, Alpha, A0;
			Prepare(SampleRate, Freq, Q, CosW, Alpha, A0);
			B0 = Alpha / A0;
			B1 = 0.0f;
			B2 = -Alpha / A0;
		}

		float Process(float X)
		{
			const float Y = B0 * X + Z1;
			Z1 = B1 * X - A1 * Y + Z2;
			Z2 = B2 * X - A2 * Y;
			return Y;
		}

		void Reset() { Z1 = Z2 = 0.0f; }

	private:
		void Prepare(float SampleRate, float Freq, float Q, float& CosW, float& Alpha, float& A0)
		{
			const float W0 = 2.0f * Pi * Clamp(Freq, 10.0f, 0.45f * SampleRate) / SampleRate;
			CosW = std::cos(W0);
			Alpha = std::sin(W0) / (2.0f * Q);
			A0 = 1.0f + Alpha;
			A1 = -2.0f * CosW / A0;
			A2 = (1.0f - Alpha) / A0;
		}
	};

	/** Paul Kellet's refined pink noise filter (-3 dB/octave), roughly unit peak. */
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

	/** Leaky integrator (-6 dB/octave above ~150 Hz at 48 kHz). */
	struct FBrown
	{
		float Y = 0.0f;
		float Process(float White)
		{
			Y = (Y + 0.02f * White) * (1.0f / 1.02f);
			return Y * 3.5f;
		}
	};

	/** A value in 0..1 that drifts to new random targets along a smooth (twice filtered) path. */
	struct FWander
	{
		float Value = 0.5f;
		float Mid = 0.5f;
		float Target = 0.5f;
		float Timer = 0.0f;
		float Tau = 1.0f;

		void Tick(FNoise& Rng, float Dt, float MinPeriod, float MaxPeriod)
		{
			Timer -= Dt;
			if (Timer <= 0.0f)
			{
				Target = Rng.Unipolar();
				Timer = Rng.Range(MinPeriod, MaxPeriod);
				Tau = 0.35f * Timer;
			}
			const float K = 1.0f - std::exp(-Dt / Tau);
			Mid += (Target - Mid) * K;
			Value += (Mid - Value) * K;
		}
	};

	/** Discrete gusts: a swell (attack), then a slower fall-off, then a random lull. */
	struct FGust
	{
		float Level = 0.0f;
		float Peak = 0.0f;
		float Attack = 1.0f;
		float Release = 2.0f;
		float Time = 0.0f;
		float Wait = 1.5f;
		bool bActive = false;

		/** Gustiness 0..1 shortens the lulls and strengthens the gusts. */
		void Tick(FNoise& Rng, float Dt, float Gustiness)
		{
			if (!bActive)
			{
				Level = 0.0f;
				Wait -= Dt;
				if (Wait <= 0.0f)
				{
					bActive = true;
					Time = 0.0f;
					Peak = Rng.Range(0.35f, 1.0f) * Lerp(0.7f, 1.0f, Gustiness);
					Attack = Rng.Range(0.5f, 1.6f);
					Release = Rng.Range(1.2f, 3.5f);
				}
				return;
			}
			Time += Dt;
			if (Time < Attack)
			{
				Level = Peak * Smoothstep(Time / Attack);
			}
			else if (Time < Attack + Release)
			{
				Level = Peak * (1.0f - Smoothstep((Time - Attack) / Release));
			}
			else
			{
				bActive = false;
				Level = 0.0f;
				Wait = Rng.Range(0.8f, 5.0f) * Lerp(1.6f, 0.45f, Gustiness);
			}
		}
	};

	/** One swept-noise cue. */
	struct FWhoosh
	{
		bool bActive = false;
		float Time = 0.0f;
		float Duration = 0.6f;
		float Attack = 0.08f;
		float Gain = 0.0f;
		float FreqFrom = 250.0f;
		float FreqTo = 1800.0f;
		float PanFrom = -0.8f;
		float PanTo = 0.8f;
		float Envelope = 0.0f;
		float GainL = 0.0f;
		float GainR = 0.0f;
		FBiquad Filter[2];
	};

	/** Equal-power pan, P in -1..1. */
	inline void PanGains(float P, float& OutL, float& OutR)
	{
		const float A = (Clamp(P, -1.0f, 1.0f) + 1.0f) * 0.25f * Pi;
		OutL = std::cos(A);
		OutR = std::sin(A);
	}

	/** Tuning. Levels are linear gains on each layer before the master gain. */
	struct FTuning
	{
		float MasterGain = 0.8f;

		float SubLevel = 1.6f;
		float SubFreqSmall = 95.0f;    // Hz, dust devil
		float SubFreqBig = 55.0f;      // Hz, Windkracht 12

		float RoarLevel = 1.7f;
		float Roar1Small = 300.0f;     // Hz, center of the lower resonance
		float Roar1Big = 145.0f;
		float Roar2Small = 540.0f;     // Hz, center of the upper resonance
		float Roar2Big = 290.0f;
		float RoarWanderOctaves = 0.6f;

		float BodyLevel = 0.85f;

		float HowlLevel = 1.5f;
		float HowlLowHz = 650.0f;
		float HowlHighHz = 1500.0f;
		float HowlMaxHz = 2500.0f;

		float AirLevel = 0.1f;

		float CaptureWhooshLevel = 1.4f;
		float ThrowWhooshLevel = 1.8f;
	};

	class FProcessor
	{
	public:
		FTuning Tuning;

		/** Bitmask of audible layers (debugging and offline measurement). */
		enum ELayer : uint32 { Sub = 1, Roar = 2, Body = 4, Howl = 8, Air = 16, Whoosh = 32, All = 63 };
		uint32 LayerMask = All;

		void Init(float InSampleRate)
		{
			SampleRate = InSampleRate > 0.0f ? InSampleRate : 48000.0f;
			Shared.Seed(0x5EEDF00Du);
			Control.Seed(0xC0FFEE11u);
			Channel[0].Seed(0x1234567u);
			Channel[1].Seed(0x89ABCDEu);
			OutputHighPass[0].HighPass(SampleRate, 24.0f, 0.707f);
			OutputHighPass[1].HighPass(SampleRate, 24.0f, 0.707f);
			bPrimed = false;
		}

		void SetTargets(float InIntensity, float InSpeed, float InSize)
		{
			TargetIntensity = Clamp01(InIntensity);
			TargetSpeed = Clamp01(InSpeed);
			TargetSize = Clamp01(InSize);
		}

		/** Rising sweep: something got pulled into the funnel. */
		void TriggerCapture(float Strength)
		{
			Strength = Clamp01(Strength);
			const bool bLeftToRight = Control.Unipolar() < 0.5f;
			StartWhoosh(Strength, 0.45f + 0.35f * Strength, 0.06f,
				Control.Range(180.0f, 300.0f), 1300.0f + 1100.0f * Strength,
				bLeftToRight ? -0.75f : 0.75f, bLeftToRight ? 0.75f : -0.75f,
				Tuning.CaptureWhooshLevel * (0.35f + 0.65f * Strength));
		}

		/** Falling sweep: a volley leaves the storm. */
		void TriggerThrow(float Strength)
		{
			Strength = Clamp01(Strength);
			StartWhoosh(Strength, 0.9f, 0.04f, 2400.0f, 240.0f, 0.0f, Control.Range(-0.5f, 0.5f),
				Tuning.ThrowWhooshLevel * (0.4f + 0.6f * Strength));
		}

		/** Writes NumFrames interleaved stereo frames. */
		void Process(float* Out, int32 NumFrames)
		{
			int32 Frame = 0;
			while (Frame < NumFrames)
			{
				const int32 Count = NumFrames - Frame < ControlBlock ? NumFrames - Frame : ControlBlock;
				UpdateControl(static_cast<float>(Count) / SampleRate);
				RenderBlock(Out + 2 * Frame, Count);
				Frame += Count;
			}
		}

	private:
		static constexpr int32 ControlBlock = 64;

		// Per-block gains, ramped per sample from the previous block's values to avoid zipper noise.
		struct FGains
		{
			float Sub = 0, Roar = 0, Body = 0, HowlL1 = 0, HowlR1 = 0, HowlL2 = 0, HowlR2 = 0, Air = 0, Master = 0;
		};

		void UpdateControl(float Dt)
		{
			const FTuning& T = Tuning;
			if (!bPrimed)
			{
				// Start at the requested state instead of fading up from silence parameters.
				Intensity = TargetIntensity;
				Speed = TargetSpeed;
				Size = TargetSize;
			}
			else
			{
				Intensity += (TargetIntensity - Intensity) * (1.0f - std::exp(-Dt / 0.5f));
				Speed += (TargetSpeed - Speed) * (1.0f - std::exp(-Dt / 0.3f));
				Size += (TargetSize - Size) * (1.0f - std::exp(-Dt / 1.5f));
			}

			const float Gustiness = Clamp01(0.3f + 0.7f * Speed);
			Gust.Tick(Control, Dt, Gustiness);
			Drift.Tick(Control, Dt, 3.0f, 8.0f);
			RoarWander1.Tick(Control, Dt, 1.5f, 4.0f);
			RoarWander2.Tick(Control, Dt, 1.0f, 3.0f);
			HowlWander1.Tick(Control, Dt, 1.2f, 3.5f);
			HowlWander2.Tick(Control, Dt, 2.0f, 5.0f);
			Turbulence.Tick(Control, Dt, 0.05f, 0.18f);

			// Combined wind state: a slow drift underneath discrete gusts.
			const float G = Clamp(0.3f * Drift.Value + Gust.Level, 0.0f, 1.3f);

			// Sub
			const float SubFreq = Lerp(T.SubFreqSmall, T.SubFreqBig, Size) * (1.0f + 0.12f * G);
			SubLowPass1.LowPass(SampleRate, SubFreq, 0.707f);
			SubLowPass2.LowPass(SampleRate, SubFreq, 0.9f);

			// Roar: two resonances that wander independently and rise with gusts and speed.
			const float Lift = 1.0f + 0.3f * G + 0.15f * Speed;
			const float Roar1 = Lerp(T.Roar1Small, T.Roar1Big, Size) * Octaves(T.RoarWanderOctaves * (RoarWander1.Value - 0.5f)) * Lift;
			const float Roar2 = Lerp(T.Roar2Small, T.Roar2Big, Size) * Octaves(T.RoarWanderOctaves * (RoarWander2.Value - 0.5f)) * Lift;
			const float RoarTop = Lerp(1500.0f, 900.0f, Size) * (1.0f + 0.3f * G);
			const float BodyTop = Lerp(800.0f, 420.0f, Size) * (1.0f + 0.2f * G);
			for (int32 Ch = 0; Ch < 2; ++Ch)
			{
				RoarBand1[Ch].BandPass(SampleRate, Roar1, 1.2f);
				RoarBand2[Ch].BandPass(SampleRate, Roar2, 1.8f);
				RoarLowPass[Ch].LowPass(SampleRate, RoarTop, 0.6f);
				BodyLowPass[Ch].LowPass(SampleRate, BodyTop, 0.6f);
			}

			// Howl: narrow bands gliding with gusts, circling the listener.
			const float Howl1 = Clamp(Lerp(T.HowlLowHz, T.HowlHighHz, HowlWander1.Value) * (1.0f + 0.45f * G) * (1.0f + 0.25f * Speed), 600.0f, T.HowlMaxHz);
			const float Howl2 = Clamp(Howl1 * Lerp(1.3f, 1.6f, HowlWander2.Value), 600.0f, T.HowlMaxHz);
			for (int32 Ch = 0; Ch < 2; ++Ch)
			{
				HowlBand1[Ch].BandPass(SampleRate, Howl1, 10.0f);
				HowlBand2[Ch].BandPass(SampleRate, Howl2, 14.0f);
				AirBand[Ch].BandPass(SampleRate, 3200.0f, 0.8f);
			}
			RotationPhase += Dt * 2.0f * Pi * Lerp(0.12f, 0.35f, Speed);
			if (RotationPhase > 2.0f * Pi)
			{
				RotationPhase -= 2.0f * Pi;
			}

			// Whooshes
			for (FWhoosh& W : Whooshes)
			{
				if (!W.bActive)
				{
					continue;
				}
				W.Time += Dt;
				if (W.Time >= W.Duration)
				{
					W.bActive = false;
					W.Envelope = 0.0f;
					W.Filter[0].Reset();
					W.Filter[1].Reset();
					continue;
				}
				const float Progress = W.Time / W.Duration;
				const float Sweep = 1.0f - (1.0f - Progress) * (1.0f - Progress);
				const float Freq = W.FreqFrom * std::pow(W.FreqTo / W.FreqFrom, Sweep);
				W.Filter[0].BandPass(SampleRate, Freq, 1.6f);
				W.Filter[1].BandPass(SampleRate, Freq, 1.6f);
				W.Envelope = W.Time < W.Attack
					? (W.Time / W.Attack) * (W.Time / W.Attack)
					: std::exp(-5.0f * (W.Time - W.Attack) / (W.Duration - W.Attack));
				PanGains(Lerp(W.PanFrom, W.PanTo, Smoothstep(Progress)), W.GainL, W.GainR);
				const float Level = W.Gain * W.Envelope * (0.45f + 0.55f * Intensity);
				W.GainL *= Level;
				W.GainR *= Level;
			}

			// Gains
			const float I = Intensity;
			const float Turb = 1.0f + 0.44f * (Turbulence.Value - 0.5f);
			FGains N;
			N.Sub = (LayerMask & Sub) ? T.SubLevel * std::pow(I, 1.5f) * (0.55f + 0.45f * Size) * (0.85f + 0.35f * G) : 0.0f;
			N.Roar = (LayerMask & Roar) ? T.RoarLevel * std::pow(I, 1.1f) * (0.7f + 0.55f * G) * Turb : 0.0f;
			N.Body = (LayerMask & Body) ? T.BodyLevel * std::pow(I, 1.2f) * (0.8f + 0.3f * G) * Turb : 0.0f;
			// The howl lives in the gusts and mostly drops out in the lulls, so it never becomes a steady tone.
			const float Howling = 0.12f + 0.88f * Clamp01(0.25f * Speed + 0.9f * G);
			const float HowlAmount = (LayerMask & Howl) ? T.HowlLevel * Howling * std::sqrt(Howling) * Lerp(0.35f, 1.0f, I) : 0.0f;
			const float Swirl = std::sin(RotationPhase);
			float L1, R1, L2, R2;
			PanGains(0.7f * Swirl, L1, R1);
			PanGains(-0.7f * Swirl, L2, R2);
			N.HowlL1 = HowlAmount * L1;
			N.HowlR1 = HowlAmount * R1;
			N.HowlL2 = 0.7f * HowlAmount * L2;
			N.HowlR2 = 0.7f * HowlAmount * R2;
			N.Air = (LayerMask & Air) ? T.AirLevel * Lerp(1.0f, 0.2f, Size) * std::pow(I, 0.7f) * (0.5f + Turbulence.Value) : 0.0f;
			N.Master = T.MasterGain;

			Prev = bPrimed ? Next : N;
			Next = N;
			bPrimed = true;
		}

		void RenderBlock(float* Out, int32 Count)
		{
			const float Step = 1.0f / static_cast<float>(Count);
			const bool bWhooshes = (LayerMask & Whoosh) != 0;
			for (int32 i = 0; i < Count; ++i)
			{
				const float A = (static_cast<float>(i) + 1.0f) * Step;
				const float SubGain = Lerp(Prev.Sub, Next.Sub, A);
				const float RoarGain = Lerp(Prev.Roar, Next.Roar, A);
				const float BodyGain = Lerp(Prev.Body, Next.Body, A);
				const float AirGain = Lerp(Prev.Air, Next.Air, A);
				const float Master = Lerp(Prev.Master, Next.Master, A);
				const float HowlGain[2][2] = {
					{ Lerp(Prev.HowlL1, Next.HowlL1, A), Lerp(Prev.HowlL2, Next.HowlL2, A) },
					{ Lerp(Prev.HowlR1, Next.HowlR1, A), Lerp(Prev.HowlR2, Next.HowlR2, A) } };

				// Bass stays mono: it carries weight, not direction.
				const float SubSample = SubLowPass2.Process(SubLowPass1.Process(Brown.Process(Shared.Bipolar()))) * SubGain;
				const float SharedWhite = Shared.Bipolar();

				for (int32 Ch = 0; Ch < 2; ++Ch)
				{
					// Partly shared noise: the roar sits between the speakers but still breathes in stereo.
					const float Pinked = Pink[Ch].Process(0.8f * Channel[Ch].Bipolar() + 0.6f * SharedWhite);
					const float RoarSample = RoarLowPass[Ch].Process(RoarBand1[Ch].Process(Pinked) + 0.7f * RoarBand2[Ch].Process(Pinked));
					const float BodySample = BodyLowPass[Ch].Process(Pinked);

					const float White = Channel[Ch].Bipolar();
					const float HowlSample = HowlBand1[Ch].Process(White) * HowlGain[Ch][0] + HowlBand2[Ch].Process(White) * HowlGain[Ch][1];
					const float AirSample = AirBand[Ch].Process(White) * AirGain;

					float Mix = SubSample + RoarSample * RoarGain + BodySample * BodyGain + HowlSample + AirSample;

					if (bWhooshes)
					{
						for (FWhoosh& W : Whooshes)
						{
							if (W.bActive)
							{
								Mix += W.Filter[Ch].Process(Channel[Ch].Bipolar()) * (Ch == 0 ? W.GainL : W.GainR);
							}
						}
					}

					Out[2 * i + Ch] = SoftClip(OutputHighPass[Ch].Process(Mix) * Master);
				}
			}
		}

		void StartWhoosh(float Strength, float Duration, float Attack, float FreqFrom, float FreqTo, float PanFrom, float PanTo, float Gain)
		{
			if (Strength <= 0.0f)
			{
				return;
			}
			// Take a free voice, or steal the oldest.
			FWhoosh* Voice = &Whooshes[0];
			for (FWhoosh& W : Whooshes)
			{
				if (!W.bActive)
				{
					Voice = &W;
					break;
				}
				if (W.Time > Voice->Time)
				{
					Voice = &W;
				}
			}
			Voice->bActive = true;
			Voice->Time = 0.0f;
			Voice->Duration = Duration;
			Voice->Attack = Attack;
			Voice->FreqFrom = FreqFrom;
			Voice->FreqTo = FreqTo;
			Voice->PanFrom = PanFrom;
			Voice->PanTo = PanTo;
			Voice->Gain = Gain;
			Voice->Envelope = 0.0f;
			Voice->GainL = Voice->GainR = 0.0f;
			Voice->Filter[0].Reset();
			Voice->Filter[1].Reset();
		}

		float SampleRate = 48000.0f;
		float TargetIntensity = 0.2f, TargetSpeed = 0.0f, TargetSize = 0.0f;
		float Intensity = 0.2f, Speed = 0.0f, Size = 0.0f;
		bool bPrimed = false;

		FNoise Shared, Control, Channel[2];
		FBrown Brown;
		FPink Pink[2];
		FBiquad SubLowPass1, SubLowPass2;
		FBiquad RoarBand1[2], RoarBand2[2], RoarLowPass[2], BodyLowPass[2];
		FBiquad HowlBand1[2], HowlBand2[2], AirBand[2];
		FBiquad OutputHighPass[2];
		FWander Drift, RoarWander1, RoarWander2, HowlWander1, HowlWander2, Turbulence;
		FGust Gust;
		float RotationPhase = 0.0f;
		FWhoosh Whooshes[3];
		FGains Prev, Next;
	};
}
