// Renders SPARK's sound offline, straight from the game's DSP header, so it can be measured and
// looked at without the engine. Build and run with Tools/Audio/render.sh.
//
//   render <out_dir>
//
// Writes 48 kHz stereo 16-bit WAVs:
//   ambience.wav   60 s of the hall alone (no music, no robot)
//   music.wav      90 s of the music alone: the world waking (richness 0 -> 1), cyan then amber, a death
//   cues.wav       every cue on its own, over silence (the times are in cues.txt)
//   play.wav       a scripted two-minute run with everything on
//   impulse.wav    the hall's answer to one hard landing
//   stress.wav     everything at once, to prove the limiter holds the ceiling

#include "../../Source/Spark/Private/SparkAudioDsp.h"

#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

using namespace SparkDsp;

static const int Rate = 48000;

static void WriteWav(const std::string& Path, const std::vector<float>& Samples)
{
	FILE* File = std::fopen(Path.c_str(), "wb");
	if (!File)
	{
		std::fprintf(stderr, "cannot write %s\n", Path.c_str());
		return;
	}
	const uint32_t DataBytes = static_cast<uint32_t>(Samples.size() * 2);
	const uint32_t Header[11] = { 0x46464952u, 36 + DataBytes, 0x45564157u, 0x20746d66u, 16, 0x00020001u, static_cast<uint32_t>(Rate), static_cast<uint32_t>(Rate * 4), 0x00100004u, 0x61746164u, DataBytes };
	std::fwrite(Header, 4, 11, File);
	std::vector<int16_t> Pcm(Samples.size());
	for (size_t i = 0; i < Samples.size(); ++i)
	{
		const float X = Samples[i] < -1.0f ? -1.0f : (Samples[i] > 1.0f ? 1.0f : Samples[i]);
		Pcm[i] = static_cast<int16_t>(X * 32767.0f);
	}
	std::fwrite(Pcm.data(), 2, Pcm.size(), File);
	std::fclose(File);
}

struct FTimed
{
	float Time;
	std::function<void(FProcessor&, FParams&)> Do;
};

/** Runs the processor in 256-frame blocks (as the engine does), applying the script as time passes. */
static std::vector<float> Render(FProcessor& Proc, FParams& Params, float Seconds, std::vector<FTimed> Script, const std::function<void(float, FParams&)>& Continuous = nullptr)
{
	std::vector<float> Out(static_cast<size_t>(Seconds * Rate) * 2);
	const int Block = 256;
	size_t Next = 0;
	for (size_t Frame = 0; Frame * 2 < Out.size(); Frame += Block)
	{
		const float Time = static_cast<float>(Frame) / Rate;
		while (Next < Script.size() && Script[Next].Time <= Time)
		{
			Script[Next].Do(Proc, Params);
			++Next;
		}
		if (Continuous)
		{
			Continuous(Time, Params);
		}
		Proc.SetParams(Params);
		const size_t Frames = std::min<size_t>(Block, Out.size() / 2 - Frame);
		Proc.Process(&Out[Frame * 2], static_cast<int32_t>(Frames));
	}
	return Out;
}

static FTimed Cue(float Time, ECue Type, float A = 0.0f, float B = 0.0f)
{
	return { Time, [=](FProcessor& Proc, FParams&) { Proc.Trigger({ Type, A, B }); } };
}

int main(int Argc, char** Argv)
{
	const std::string Dir = Argc > 1 ? Argv[1] : ".";

	{
		FProcessor Proc;
		Proc.Init(Rate);
		Proc.Mix.Music = 0.0f;
		Proc.Mix.Sfx = 0.0f;
		FParams Params;
		WriteWav(Dir + "/ambience.wav", Render(Proc, Params, 60.0f, {}));
	}
	{
		FProcessor Proc;
		Proc.Init(Rate);
		Proc.Mix.Ambience = 0.0f;
		Proc.Mix.Sfx = 0.0f;
		FParams Params;
		std::vector<FTimed> Script = {
			{ 45.0f, [](FProcessor&, FParams& P) { P.Amber = 1.0f; } },
			{ 70.0f, [](FProcessor&, FParams& P) { P.Dead = 1.0f; } },
			{ 70.55f, [](FProcessor&, FParams& P) { P.Dead = 0.0f; } },
			Cue(80.0f, ECue::Checkpoint),
		};
		WriteWav(Dir + "/music.wav", Render(Proc, Params, 90.0f, Script, [](float Time, FParams& P) { P.Richness = Time < 40.0f ? Time / 40.0f : 1.0f; }));
	}
	{
		// Every cue alone. Ambience and music off; the hall stays on.
		FProcessor Proc;
		Proc.Init(Rate);
		Proc.Mix.Ambience = 0.0f;
		Proc.Mix.Music = 0.0f;
		FParams Params;
		struct FNamed { const char* Name; float Length; std::vector<FTimed> Events; };
		std::vector<FNamed> Cues = {
			{ "hum_idle_to_run", 3.0f, { { 1.0f, [](FProcessor&, FParams& P) { P.Speed = 1.0f; } }, { 2.5f, [](FProcessor&, FParams& P) { P.Speed = 0.0f; } } } },
			{ "jump", 1.5f, { Cue(0.0f, ECue::Jump) } },
			{ "wall_jump", 1.5f, { Cue(0.0f, ECue::WallJump) } },
			{ "land_soft", 1.2f, { Cue(0.0f, ECue::Land, 0.15f) } },
			{ "land_hard", 1.5f, { Cue(0.0f, ECue::Land, 1.0f) } },
			{ "wall_slide", 2.0f, { { 0.0f, [](FProcessor&, FParams& P) { P.Slide = 1.0f; } }, { 1.0f, [](FProcessor&, FParams& P) { P.Slide = 0.0f; } } } },
			{ "dash_right", 2.5f, { Cue(0.0f, ECue::DashStart, 1.0f, 0.0f), { 0.0f, [](FProcessor&, FParams& P) { P.Speed = 3.6f; } }, Cue(0.15f, ECue::DashEnd), { 0.15f, [](FProcessor&, FParams& P) { P.Speed = 0.0f; } } } },
			{ "dash_up_left", 2.5f, { Cue(0.0f, ECue::DashStart, -0.707f, 0.707f), Cue(0.15f, ECue::DashEnd) } },
			{ "dash_down", 2.5f, { Cue(0.0f, ECue::DashStart, 0.0f, -1.0f), Cue(0.15f, ECue::DashEnd) } },
			{ "dash_refill", 1.2f, { Cue(0.0f, ECue::DashRefill) } },
			{ "switch_to_amber", 1.8f, { Cue(0.0f, ECue::Switch, 1.0f), { 0.0f, [](FProcessor&, FParams& P) { P.Amber = 1.0f; } } } },
			{ "switch_to_cyan", 1.8f, { Cue(0.0f, ECue::Switch, 0.0f), { 0.0f, [](FProcessor&, FParams& P) { P.Amber = 0.0f; } } } },
			{ "motes_x6", 4.0f, { Cue(0.0f, ECue::Mote, 0), Cue(0.3f, ECue::Mote, 1), Cue(0.6f, ECue::Mote, 2), Cue(0.9f, ECue::Mote, 3), Cue(1.2f, ECue::Mote, 4), Cue(1.5f, ECue::Mote, 5) } },
			{ "crystal", 2.5f, { Cue(0.0f, ECue::Crystal) } },
			{ "checkpoint", 7.0f, { Cue(0.0f, ECue::Checkpoint) } },
			{ "barrier", 2.0f, { { 0.0f, [](FProcessor&, FParams& P) { P.Barrier = 1.0f; } }, { 0.35f, [](FProcessor&, FParams& P) { P.Barrier = 0.0f; } } } },
			{ "die_respawn", 3.5f, { Cue(0.0f, ECue::Die), { 0.0f, [](FProcessor&, FParams& P) { P.Dead = 1.0f; } }, Cue(0.55f, ECue::Respawn), { 0.55f, [](FProcessor&, FParams& P) { P.Dead = 0.0f; } } } },
			{ "lamp", 5.0f, { Cue(0.0f, ECue::LampWoke, 0.4f, 0.8f) } },
			{ "finish", 12.0f, { Cue(0.0f, ECue::Finish), { 0.0f, [](FProcessor&, FParams& P) { P.Finished = 1.0f; } } } },
			// The world: enemies, traps and puzzles. (Finished is cleared so the robot's hum is back to normal.)
			{ "enemy_killed", 2.0f, { { 0.0f, [](FProcessor&, FParams& P) { P.Finished = 0.0f; } }, Cue(0.0f, ECue::EnemyKilled, 1) } },
			{ "kill_chain_x5", 4.5f, { Cue(0.0f, ECue::EnemyKilled, 1), Cue(0.45f, ECue::EnemyKilled, 2), Cue(0.9f, ECue::EnemyKilled, 3), Cue(1.35f, ECue::EnemyKilled, 4), Cue(1.8f, ECue::EnemyKilled, 5) } },
			{ "kill_chain_amber", 4.5f, { { 0.0f, [](FProcessor&, FParams& P) { P.Amber = 1.0f; } }, Cue(0.0f, ECue::EnemyKilled, 1), Cue(0.45f, ECue::EnemyKilled, 2), Cue(0.9f, ECue::EnemyKilled, 3), Cue(1.35f, ECue::EnemyKilled, 4), Cue(1.8f, ECue::EnemyKilled, 5),
				{ 4.0f, [](FProcessor&, FParams& P) { P.Amber = 0.0f; } } } },
			{ "dash_kill", 2.5f, { Cue(0.0f, ECue::DashStart, 1.0f, 0.0f), Cue(0.07f, ECue::EnemyKilled, 1), Cue(0.15f, ECue::DashEnd) } },
			{ "stomp", 1.5f, { Cue(0.0f, ECue::Stomp) } },
			{ "stomp_kill", 2.0f, { Cue(0.0f, ECue::Stomp), Cue(0.0f, ECue::EnemyKilled, 1) } },
			{ "pad_bounce", 2.0f, { Cue(0.0f, ECue::PadBounce) } },
			{ "glide", 2.5f, { { 0.0f, [](FProcessor&, FParams& P) { P.Glide = 1.0f; } }, { 1.5f, [](FProcessor&, FParams& P) { P.Glide = 0.0f; } } } },
			{ "turret_cyan", 1.5f, { Cue(0.0f, ECue::TurretCyan, 0.0f, 1.0f) } },
			{ "turret_amber", 1.5f, { Cue(0.0f, ECue::TurretAmber, 0.0f, 1.0f) } },
			{ "turret_far_left", 1.5f, { Cue(0.0f, ECue::TurretCyan, -1.0f, 0.0f) } },
			{ "bolt_absorbed", 2.0f, { Cue(0.0f, ECue::BoltAbsorbed) } },
			{ "socket_lit", 2.5f, { Cue(0.0f, ECue::SocketLit, 0.0f) } },
			{ "socket_complete", 4.5f, { Cue(0.0f, ECue::SocketLit, 1.0f) } },
			{ "socket_lost", 2.0f, { Cue(0.0f, ECue::SocketLost) } },
			{ "door_opened", 3.5f, { Cue(0.0f, ECue::DoorOpened, 0.3f, 1.0f) } },
			{ "crumble", 2.0f, { Cue(0.0f, ECue::Crumble, 0.0f, 1.0f) } },
			{ "cell", 3.5f, { Cue(0.0f, ECue::Cell, 1.0f) } },
			{ "surge_start", 6.0f, { Cue(0.0f, ECue::SurgeStart) } },
			{ "surge", 7.5f, { { 0.0f, [](FProcessor&, FParams& P) { P.Surge = 1.0f; P.Grinder = 0.35f; } }, { 2.0f, [](FProcessor&, FParams& P) { P.Grinder = 1.0f; } },
				{ 4.5f, [](FProcessor&, FParams& P) { P.Grinder = 0.0f; } }, { 7.0f, [](FProcessor&, FParams& P) { P.Surge = 0.0f; } } } },
			{ "grinder", 7.0f, { { 0.0f, [](FProcessor&, FParams& P) { P.Grinder = 0.35f; } }, { 2.0f, [](FProcessor&, FParams& P) { P.Grinder = 1.0f; } }, { 4.5f, [](FProcessor&, FParams& P) { P.Grinder = 0.0f; } } } },
		};
		std::vector<FTimed> Script;
		FILE* Index = std::fopen((Dir + "/cues.txt").c_str(), "w");
		float Time = 3.0f;   // let the start fade settle
		for (const FNamed& Named : Cues)
		{
			std::fprintf(Index, "%s %.3f %.3f\n", Named.Name, Time, Named.Length);
			for (const FTimed& Event : Named.Events)
			{
				Script.push_back({ Time + Event.Time, Event.Do });
			}
			Time += Named.Length;
		}
		std::fclose(Index);
		WriteWav(Dir + "/cues.wav", Render(Proc, Params, Time, Script));
	}
	{
		// A run: start, move, jumps, dashes, motes, switches, a death, a checkpoint, lamps waking, the finish.
		FProcessor Proc;
		Proc.Init(Rate);
		FParams Params;
		std::vector<FTimed> Script;
		FNoise Rnd;
		Rnd.Seed(7);
		float Time = 4.0f;
		int Lamps = 0;
		bool bAmber = false;
		while (Time < 100.0f)
		{
			const float Pick = Rnd.Unipolar();
			if (Pick < 0.3f)
			{
				Script.push_back(Cue(Time, ECue::Jump));
				Script.push_back(Cue(Time + 0.7f, ECue::Land, Rnd.Range(0.2f, 0.7f)));
			}
			else if (Pick < 0.5f)
			{
				Script.push_back(Cue(Time, ECue::Jump));
				Script.push_back(Cue(Time + 0.3f, ECue::DashStart, 1.0f, Rnd.Unipolar() < 0.4f ? 0.7f : 0.0f));
				Script.push_back({ Time + 0.3f, [](FProcessor&, FParams& P) { P.Speed = 3.6f; } });
				Script.push_back(Cue(Time + 0.45f, ECue::DashEnd));
				Script.push_back({ Time + 0.45f, [](FProcessor&, FParams& P) { P.Speed = 1.0f; } });
				Script.push_back(Cue(Time + 0.9f, ECue::Land, 0.4f));
				Script.push_back(Cue(Time + 0.92f, ECue::DashRefill));
			}
			else if (Pick < 0.65f)
			{
				const int Count = 2 + Rnd.Int(4);
				for (int i = 0; i < Count; ++i)
				{
					Script.push_back(Cue(Time + 0.28f * static_cast<float>(i), ECue::Mote, static_cast<float>(i)));
				}
			}
			else if (Pick < 0.8f)
			{
				bAmber = !bAmber;
				const float To = bAmber ? 1.0f : 0.0f;
				Script.push_back(Cue(Time, ECue::Switch, To));
				Script.push_back({ Time, [To](FProcessor&, FParams& P) { P.Amber = To; } });
			}
			else if (Pick < 0.88f)
			{
				++Lamps;
				const float Level = static_cast<float>(Lamps) / 12.0f;
				Script.push_back(Cue(Time, ECue::LampWoke, Rnd.Range(-0.5f, 0.5f), 0.7f));
				Script.push_back({ Time, [Level](FProcessor&, FParams& P) { P.Lamps = Level < 1.0f ? Level : 1.0f; } });
			}
			else if (Pick < 0.93f)
			{
				Script.push_back(Cue(Time, ECue::Die));
				Script.push_back({ Time, [](FProcessor&, FParams& P) { P.Dead = 1.0f; } });
				Script.push_back(Cue(Time + 0.55f, ECue::Respawn));
				Script.push_back({ Time + 0.55f, [](FProcessor&, FParams& P) { P.Dead = 0.0f; } });
			}
			else if (Pick < 0.97f)
			{
				Script.push_back(Cue(Time, ECue::Checkpoint));
			}
			else
			{
				Script.push_back(Cue(Time, ECue::Crystal));
			}
			Time += Rnd.Range(0.9f, 2.6f);
		}
		Script.push_back(Cue(104.0f, ECue::Finish));
		Script.push_back({ 104.0f, [](FProcessor&, FParams& P) { P.Finished = 1.0f; } });
		std::stable_sort(Script.begin(), Script.end(), [](const FTimed& A, const FTimed& B) { return A.Time < B.Time; });
		WriteWav(Dir + "/play.wav", Render(Proc, Params, 120.0f, Script, [](float T, FParams& P)
		{
			P.Richness = T < 100.0f ? T / 100.0f : 1.0f;
			if (P.Speed < 3.0f)
			{
				P.Speed = T > 3.0f && T < 104.0f ? 1.0f : 0.0f;
			}
		}));
	}
	{
		FProcessor Proc;
		Proc.Init(Rate);
		Proc.Mix.Ambience = 0.0f;
		Proc.Mix.Music = 0.0f;
		FParams Params;
		// One hard landing: the closest thing to an impulse, to see the hall's tail.
		WriteWav(Dir + "/impulse.wav", Render(Proc, Params, 10.0f, { Cue(3.0f, ECue::Land, 1.0f) }));
	}
	{
		// Everything at once, repeatedly: the limiter must hold the ceiling.
		FProcessor Proc;
		Proc.Init(Rate);
		FParams Params;
		Params.Richness = 1.0f;
		Params.Lamps = 1.0f;
		Params.Speed = 3.6f;
		Params.Slide = 1.0f;
		Params.Barrier = 1.0f;
		Params.Glide = 1.0f;
		Params.Grinder = 1.0f;
		std::vector<FTimed> Script;
		for (int i = 0; i < 40; ++i)
		{
			const float T = 3.0f + 0.12f * static_cast<float>(i);
			Script.push_back(Cue(T, ECue::DashStart, 1.0f, 0.0f));
			Script.push_back(Cue(T, ECue::Die));
			Script.push_back(Cue(T, ECue::Land, 1.0f));
			Script.push_back(Cue(T, ECue::Crystal));
			Script.push_back(Cue(T, ECue::Mote, static_cast<float>(i % 10)));
			Script.push_back(Cue(T, ECue::Checkpoint));
			Script.push_back(Cue(T, ECue::Finish));
			Script.push_back(Cue(T, ECue::EnemyKilled, static_cast<float>(1 + i % 8)));
			Script.push_back(Cue(T, ECue::Stomp));
			Script.push_back(Cue(T, ECue::PadBounce));
			Script.push_back(Cue(T, ECue::TurretAmber, 0.0f, 1.0f));
			Script.push_back(Cue(T, ECue::SocketLit, 1.0f));
			Script.push_back(Cue(T, ECue::DoorOpened, 0.0f, 1.0f));
			Script.push_back(Cue(T, ECue::Crumble, 0.0f, 1.0f));
			Script.push_back(Cue(T, ECue::Cell, 3.0f));
			Script.push_back(Cue(T, ECue::SurgeStart));
		}
		WriteWav(Dir + "/stress.wav", Render(Proc, Params, 12.0f, Script));
	}
	return 0;
}
