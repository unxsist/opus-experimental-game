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
//   stress.wav     everything at once, to prove the limiter holds the ceiling (the game from 3 s, the fight
//                  from 8 s, the screens and the story over the boss's music from 18 s)
//   combat.wav     a scripted 60 s fight: Combat rising 0 -> 0.8, sustained fire, kills, explosions
//                  (a five-barrel chain at 30 s), a bullet storm, a hurt, a Nova, 3 s of Overdrive, the arena clearing
//   boss.wav       the boss: Combat 1.0, its entrance, two phases, low health, its fall
//   hub.wav        40 s of the hub: its music and the workshop's hum, with the screens' cues (hovers, presses,
//                  screens opening, an install at 12 s, a deny, a remove, two buys at 23 and 26 s, the start at 36 s)
//   biomes.wav     the ambience alone in each of the four places, 15 s each, back to back (each from a fresh start)
//   workshop.wav   15 s of the hub's ambience alone
//   story.wav      four story panels arriving (2, 7, 12, 17 s) with their captions typed, the start (22 s),
//                  then a level (the glasshouse) and a lamp speaking a 60-character line (28 s)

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

static FTimed Cue(float Time, ECue Type, float A = 0.0f, float B = 0.0f, float C = 0.0f)
{
	return { Time, [=](FProcessor& Proc, FParams&) { Proc.Trigger({ Type, A, B, C }); } };
}

static FTimed Set(float Time, float FParams::* Field, float Value)
{
	return { Time, [=](FProcessor&, FParams& P) { P.*Field = Value; } };
}

/** Sustained pulse fire from Start to End at nine shots a second, most of them landing. */
static void PulseFire(std::vector<FTimed>& Script, FNoise& Rnd, float Start, float End, float HitChance = 0.7f)
{
	for (float T = Start; T < End; T += 1.0f / 9.0f)
	{
		Script.push_back(Cue(T, ECue::ShotPulse, 1.0f));
		if (Rnd.Unipolar() < HitChance)
		{
			Script.push_back(Cue(T + 0.06f, ECue::EnemyHit, Rnd.Range(0.1f, 0.8f), Rnd.Range(0.5f, 1.0f)));
		}
	}
}

/** Enemies firing: PerSecond cues a second (what ASparkAudio lets through), from all sides. */
static void EnemyFire(std::vector<FTimed>& Script, FNoise& Rnd, float Start, float End, float PerSecond)
{
	for (float T = Start; T < End; T += Rnd.Range(0.6f, 1.4f) / PerSecond)
	{
		Script.push_back(Cue(T, Rnd.Unipolar() < 0.5f ? ECue::EnemyShotCyan : ECue::EnemyShotAmber, Rnd.Range(-1.0f, 1.0f), Rnd.Range(0.3f, 1.0f)));
	}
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
			// Combat.
			{ "shot_pulse", 1.0f, { Cue(0.0f, ECue::ShotPulse, 1.0f) } },
			{ "pulse_fire_2s", 3.0f, { } },     // filled in below: nine a second
			{ "shot_scatter", 1.5f, { Cue(0.0f, ECue::ShotScatter, 1.0f) } },
			{ "scatter_x4", 2.5f, { Cue(0.0f, ECue::ShotScatter, 1.0f), Cue(0.4f, ECue::ShotScatter, 1.0f), Cue(0.8f, ECue::ShotScatter, 1.0f), Cue(1.2f, ECue::ShotScatter, 1.0f) } },
			{ "lance_charge_shot", 4.0f, { } }, // filled in below: the charge rising for 1.2 s, then the shot
			{ "blade_combo", 2.5f, { Cue(0.0f, ECue::BladeSwing, 1.0f, 1.0f), Cue(0.28f, ECue::BladeSwing, 2.0f, 1.0f), Cue(0.56f, ECue::BladeSwing, 3.0f, 1.0f) } },
			{ "blade_swing_1", 1.0f, { Cue(0.0f, ECue::BladeSwing, 1.0f, 1.0f) } },
			{ "blade_swing_3", 1.5f, { Cue(0.0f, ECue::BladeSwing, 3.0f, 1.0f) } },
			{ "blade_hit", 1.5f, { Cue(0.0f, ECue::BladeHit, 0.3f, 1.0f) } },
			{ "deflect", 2.5f, { Cue(0.0f, ECue::Deflect, 0.3f) } },
			{ "enemy_hit", 0.8f, { Cue(0.0f, ECue::EnemyHit, 0.3f, 1.0f) } },
			{ "enemy_shot_cyan", 1.2f, { Cue(0.0f, ECue::EnemyShotCyan, 0.0f, 1.0f) } },
			{ "enemy_shot_amber", 1.2f, { Cue(0.0f, ECue::EnemyShotAmber, 0.0f, 1.0f) } },
			{ "enemy_storm_3s", 4.5f, { } },    // filled in below: sixteen a second
			{ "player_hurt", 2.0f, { Cue(0.0f, ECue::PlayerHurt, 2.0f) } },
			{ "player_hurt_last", 2.0f, { Cue(0.0f, ECue::PlayerHurt, 1.0f) } },
			{ "heartbeat", 4.0f, { Set(0.0f, &FParams::LowHealth, 1.0f), Set(3.0f, &FParams::LowHealth, 0.0f) } },
			{ "explosion_small", 2.0f, { Cue(0.0f, ECue::Explosion, 0.3f, 0.0f, 1.0f) } },
			{ "explosion_bomber", 2.5f, { Cue(0.0f, ECue::Explosion, 0.7f, 0.0f, 1.0f) } },
			{ "explosion_barrel", 3.5f, { Cue(0.0f, ECue::Explosion, 1.0f, 0.0f, 1.0f) } },
			{ "explosion_far", 3.0f, { Cue(0.0f, ECue::Explosion, 1.0f, -1.0f, 0.0f) } },
			{ "barrel_chain_x5", 4.5f, { Cue(0.0f, ECue::Explosion, 1.0f, -0.6f, 1.0f), Cue(0.11f, ECue::Explosion, 1.0f, -0.3f, 1.0f), Cue(0.23f, ECue::Explosion, 1.0f, 0.0f, 1.0f),
				Cue(0.34f, ECue::Explosion, 1.0f, 0.3f, 1.0f), Cue(0.46f, ECue::Explosion, 1.0f, 0.6f, 1.0f) } },
			{ "break", 2.0f, { Cue(0.0f, ECue::Break, 0.2f, 1.0f) } },
			{ "double_jump", 1.2f, { Cue(0.0f, ECue::DoubleJump) } },
			{ "skid", 2.0f, { Set(0.0f, &FParams::Skid, 1.0f), Set(1.0f, &FParams::Skid, 0.0f) } },
			{ "slam", 2.5f, { Cue(0.0f, ECue::Slam, 1.0f) } },
			{ "slam_light", 2.0f, { Cue(0.0f, ECue::Slam, 0.3f) } },
			{ "grapple", 2.0f, { Cue(0.0f, ECue::GrappleFire, 1.0f), Cue(0.14f, ECue::GrappleLatch, 0.8f) } },
			{ "nova", 3.5f, { Cue(0.0f, ECue::Nova) } },
			{ "overdrive_3s", 6.0f, { Cue(0.0f, ECue::OverdriveOn), Set(0.0f, &FParams::Overdrive, 1.0f), Cue(1.0f, ECue::ShotPulse), Cue(1.5f, ECue::EnemyKilled, 1.0f), Cue(2.2f, ECue::Deflect),
				Cue(3.0f, ECue::OverdriveOff), Set(3.0f, &FParams::Overdrive, 0.0f) } },
			{ "swarm", 2.0f, { Cue(0.0f, ECue::Swarm) } },
			{ "energy_full", 1.8f, { Cue(0.0f, ECue::EnergyFull, 1.0f) } },
			{ "energy_full_3", 1.8f, { Cue(0.0f, ECue::EnergyFull, 3.0f) } },
			{ "weapon_pickup_1", 2.0f, { Cue(0.0f, ECue::WeaponPickup, 1.0f) } },
			{ "weapon_pickup_2", 2.0f, { Cue(0.0f, ECue::WeaponPickup, 2.0f) } },
			{ "weapon_switch_x3", 2.0f, { Cue(0.0f, ECue::WeaponSwitch, 0.0f), Cue(0.5f, ECue::WeaponSwitch, 1.0f), Cue(1.0f, ECue::WeaponSwitch, 2.0f) } },
			{ "health_pickup", 2.5f, { Cue(0.0f, ECue::HealthPickup, 3.0f) } },
			{ "arena_start", 4.0f, { Cue(0.0f, ECue::ArenaStart, 3.0f) } },
			{ "wave_start", 2.0f, { Cue(0.0f, ECue::WaveStart, 1.0f) } },
			{ "wave_start_3", 2.0f, { Cue(0.0f, ECue::WaveStart, 3.0f) } },
			{ "arena_clear", 5.0f, { Cue(0.0f, ECue::ArenaClear) } },
			{ "boss_start", 8.0f, { Cue(0.0f, ECue::BossStart) } },
			{ "boss_phase_2", 3.5f, { Cue(0.0f, ECue::BossPhase, 2.0f) } },
			{ "boss_phase_3", 3.5f, { Cue(0.0f, ECue::BossPhase, 3.0f) } },
			{ "boss_down", 10.0f, { Cue(0.0f, ECue::BossDown) } },
			// Progression and story.
			{ "augment_found", 5.0f, { Cue(0.0f, ECue::AugmentFound) } },
			{ "augment_found_amber", 5.0f, { Set(0.0f, &FParams::Amber, 1.0f), Cue(0.0f, ECue::AugmentFound), Set(4.5f, &FParams::Amber, 0.0f) } },
			{ "lumen", 1.0f, { Cue(0.0f, ECue::LumenGained, 1.0f) } },
			{ "lumen_kill", 1.0f, { Cue(0.0f, ECue::LumenGained, 5.0f) } },
			{ "lumen_arena", 1.2f, { Cue(0.0f, ECue::LumenGained, 50.0f) } },
			{ "lumen_motes_x6", 3.0f, { } },    // filled in below: six motes, each with its lumen
			{ "lamp_line", 4.5f, { Cue(0.0f, ECue::LampLine, 48.0f) } },
			{ "mirror_flash", 2.0f, { Cue(0.0f, ECue::MirrorFlash, 0.3f, 1.0f) } },
			// The screens, in the hub's light.
			{ "ui_hover", 0.8f, { Set(0.0f, &FParams::Hub, 1.0f), Cue(0.0f, ECue::UiHover) } },
			{ "ui_hover_x8", 1.6f, { } },       // filled in below: a sweep down a list, twelve a second
			{ "ui_press", 1.2f, { Cue(0.0f, ECue::UiPress) } },
			{ "ui_back", 1.2f, { Cue(0.0f, ECue::UiBack) } },
			{ "ui_open", 1.8f, { Cue(0.0f, ECue::UiOpen) } },
			{ "ui_deny", 1.2f, { Cue(0.0f, ECue::UiDeny) } },
			{ "ui_install", 3.0f, { Cue(0.0f, ECue::UiInstall) } },
			{ "ui_remove", 1.8f, { Cue(0.0f, ECue::UiRemove) } },
			{ "ui_buy", 2.5f, { Cue(0.0f, ECue::UiBuy) } },
			{ "panel_in_0", 4.5f, { Cue(0.0f, ECue::PanelIn, 0.0f) } },
			{ "panel_in_1", 4.5f, { Cue(0.0f, ECue::PanelIn, 1.0f) } },
			{ "panel_in_2", 4.5f, { Cue(0.0f, ECue::PanelIn, 2.0f) } },
			{ "panel_in_3", 4.5f, { Cue(0.0f, ECue::PanelIn, 3.0f) } },
			{ "panel_text_2s", 3.0f, { } },     // filled in below: thirty characters a second
			{ "ui_start", 5.0f, { Cue(0.0f, ECue::UiStart), Set(4.9f, &FParams::Hub, 0.0f) } },
		};
		{
			FNoise Rnd;
			Rnd.Seed(11);
			for (FNamed& Named : Cues)
			{
				const std::string Name = Named.Name;
				if (Name == "pulse_fire_2s")
				{
					PulseFire(Named.Events, Rnd, 0.0f, 2.0f);
				}
				else if (Name == "enemy_storm_3s")
				{
					EnemyFire(Named.Events, Rnd, 0.0f, 3.0f, 16.0f);
				}
				else if (Name == "lance_charge_shot")
				{
					for (int i = 0; i <= 72; ++i)
					{
						Named.Events.push_back(Set(static_cast<float>(i) / 60.0f, &FParams::Charge, static_cast<float>(i) / 72.0f));
					}
					Named.Events.push_back(Set(1.22f, &FParams::Charge, 0.0f));
					Named.Events.push_back(Cue(1.22f, ECue::ShotLance, 1.0f));
				}
				else if (Name == "lumen_motes_x6")
				{
					for (int i = 0; i < 6; ++i)
					{
						Named.Events.push_back(Cue(0.3f * static_cast<float>(i), ECue::Mote, static_cast<float>(i)));
						Named.Events.push_back(Cue(0.3f * static_cast<float>(i), ECue::LumenGained, 1.0f));
					}
				}
				else if (Name == "ui_hover_x8")
				{
					for (int i = 0; i < 8; ++i)
					{
						Named.Events.push_back(Cue(static_cast<float>(i) / 12.0f, ECue::UiHover));
					}
				}
				else if (Name == "panel_text_2s")
				{
					for (int i = 0; i < 60; ++i)
					{
						Named.Events.push_back(Cue(static_cast<float>(i) / 30.0f, ECue::PanelText));
					}
				}
			}
		}
		std::vector<FTimed> Script;
		FILE* Index = std::fopen((Dir + "/cues.txt").c_str(), "w");
		float Time = 3.0f;   // let the start fade settle
		for (const FNamed& Named : Cues)
		{
			std::fprintf(Index, "%s %.3f %.3f\n", Named.Name, static_cast<double>(Time), static_cast<double>(Named.Length));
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
		// The second half: the fight at its worst. Boss music, every weapon, barrels, the boss falling.
		Script.push_back({ 7.5f, [](FProcessor&, FParams& P) { P = FParams(); P.Richness = 1.0f; P.Combat = 1.0f; P.LowHealth = 1.0f; P.Skid = 1.0f; P.Charge = 1.0f; P.Speed = 1.0f; } });
		for (int i = 0; i < 40; ++i)
		{
			const float T = 8.0f + 0.1f * static_cast<float>(i);
			Script.push_back(Cue(T, ECue::ShotPulse, 1.0f));
			Script.push_back(Cue(T, ECue::ShotScatter, 1.0f));
			Script.push_back(Cue(T, ECue::ShotLance, 1.0f));
			Script.push_back(Cue(T, ECue::BladeSwing, 3.0f, 1.0f));
			Script.push_back(Cue(T, ECue::BladeHit, 0.0f, 1.0f));
			Script.push_back(Cue(T, ECue::Deflect));
			Script.push_back(Cue(T, ECue::EnemyHit, 0.0f, 1.0f));
			Script.push_back(Cue(T, ECue::EnemyShotAmber, 0.0f, 1.0f));
			Script.push_back(Cue(T, ECue::Explosion, 1.0f, 0.0f, 1.0f));
			Script.push_back(Cue(T, ECue::Break, 0.0f, 1.0f));
			Script.push_back(Cue(T, ECue::Slam, 1.0f));
			Script.push_back(Cue(T, ECue::EnemyKilled, 3.0f));
			if (i % 5 == 0)
			{
				Script.push_back(Cue(T, ECue::PlayerHurt, 1.0f));
				Script.push_back(Cue(T, ECue::Nova));
				Script.push_back(Cue(T, ECue::BossPhase, 3.0f));
				Script.push_back(Cue(T, ECue::BossDown));
				Script.push_back(Cue(T, ECue::ArenaStart));
			}
		}
		// The third part (from 18 s; the first 18 s are what they always were): the screens and the
		// story at their worst, over the boss's music. Fanfares on fanfares, every panel, every part.
		Script.push_back({ 18.0f, [](FProcessor&, FParams& P) { P = FParams(); P.Richness = 1.0f; P.Combat = 1.0f; P.Biome = 2.0f; P.Speed = 1.0f; } });
		for (int i = 0; i < 40; ++i)
		{
			const float T = 18.5f + 0.1f * static_cast<float>(i);
			Script.push_back(Cue(T, ECue::UiHover));
			Script.push_back(Cue(T, ECue::UiPress));
			Script.push_back(Cue(T, ECue::UiBack));
			Script.push_back(Cue(T, ECue::UiOpen));
			Script.push_back(Cue(T, ECue::UiDeny));
			Script.push_back(Cue(T, ECue::UiBuy));
			Script.push_back(Cue(T, ECue::PanelText));
			Script.push_back(Cue(T, ECue::LumenGained, 50.0f));
			Script.push_back(Cue(T, ECue::MirrorFlash, 0.0f, 1.0f));
			Script.push_back(Cue(T, ECue::EnemyKilled, 2.0f));
			Script.push_back(Cue(T, ECue::Explosion, 1.0f, 0.0f, 1.0f));
			if (i % 4 == 0)
			{
				Script.push_back(Cue(T, ECue::AugmentFound));
				Script.push_back(Cue(T, ECue::PanelIn, static_cast<float>(i / 4)));
				Script.push_back(Cue(T, ECue::UiInstall));
				Script.push_back(Cue(T, ECue::UiRemove));
				Script.push_back(Cue(T, ECue::UiStart));
				Script.push_back(Cue(T, ECue::LampLine, 200.0f));
			}
		}
		std::stable_sort(Script.begin(), Script.end(), [](const FTimed& A, const FTimed& B) { return A.Time < B.Time; });
		WriteWav(Dir + "/stress.wav", Render(Proc, Params, 28.0f, Script));
	}
	{
		// A fight: an arena, three waves. Timeline (seconds):
		//    4  the arena locks, wave 1: pulse fire, ticks, the first kills
		//   16  wave 2: the scatter gun, bombers, a breakable wall, the blade
		//   30  the five-barrel chain
		//   34  wave 3: a bullet storm, a hurt (and the last health: the heartbeat), a deflect
		//   42  Nova; 44..47 Overdrive; 49 the lance
		//   53  the arena clears, Combat falls away
		FProcessor Proc;
		Proc.Init(Rate);
		FParams Params;
		Params.Richness = 0.5f;
		Params.Lamps = 0.4f;
		Params.Speed = 1.0f;
		std::vector<FTimed> Script;
		FNoise Rnd;
		Rnd.Seed(23);
		Script.push_back(Cue(4.0f, ECue::ArenaStart, 3.0f));
		Script.push_back(Cue(5.2f, ECue::WaveStart, 1.0f));
		PulseFire(Script, Rnd, 6.0f, 9.5f);
		PulseFire(Script, Rnd, 10.5f, 15.0f);
		EnemyFire(Script, Rnd, 6.5f, 15.0f, 2.5f);
		for (float T : { 7.4f, 8.6f, 9.3f, 11.2f, 11.5f, 12.8f, 13.9f, 14.2f, 14.6f })
		{
			Script.push_back(Cue(T, ECue::EnemyKilled, 1.0f + static_cast<float>(Rnd.Int(4))));
		}
		Script.push_back(Cue(9.8f, ECue::Jump));
		Script.push_back(Cue(10.1f, ECue::DoubleJump));
		Script.push_back(Cue(10.45f, ECue::Slam, 0.8f));
		Script.push_back(Cue(10.47f, ECue::EnemyKilled, 2.0f));
		Script.push_back(Cue(15.4f, ECue::WeaponSwitch, 1.0f));
		Script.push_back(Cue(16.0f, ECue::WaveStart, 2.0f));
		for (float T = 17.0f; T < 23.0f; T += 0.4f)
		{
			Script.push_back(Cue(T, ECue::ShotScatter, 1.0f));
			Script.push_back(Cue(T + 0.05f, ECue::EnemyHit, 0.4f, 0.9f));
			if (Rnd.Unipolar() < 0.5f)
			{
				Script.push_back(Cue(T + 0.06f, ECue::EnemyKilled, 1.0f + static_cast<float>(Rnd.Int(5))));
			}
		}
		EnemyFire(Script, Rnd, 16.5f, 29.5f, 5.0f);
		Script.push_back(Cue(18.3f, ECue::Explosion, 0.7f, 0.5f, 0.8f));
		Script.push_back(Cue(20.1f, ECue::Explosion, 0.7f, -0.6f, 0.6f));
		Script.push_back(Cue(21.6f, ECue::Break, 0.4f, 0.9f));
		Script.push_back(Cue(22.4f, ECue::Explosion, 0.3f, 0.2f, 1.0f));
		Script.push_back(Cue(23.3f, ECue::DashStart, 1.0f, 0.0f));
		Script.push_back(Cue(23.45f, ECue::DashEnd));
		for (float T = 23.8f; T < 28.5f; T += 0.95f)
		{
			Script.push_back(Cue(T, ECue::BladeSwing, 1.0f, 1.0f));
			Script.push_back(Cue(T + 0.06f, ECue::BladeHit, 0.3f, 1.0f));
			Script.push_back(Cue(T + 0.27f, ECue::BladeSwing, 2.0f, 1.0f));
			Script.push_back(Cue(T + 0.33f, ECue::BladeHit, 0.3f, 1.0f));
			Script.push_back(Cue(T + 0.54f, ECue::BladeSwing, 3.0f, 1.0f));
			Script.push_back(Cue(T + 0.62f, ECue::BladeHit, 0.3f, 1.0f));
			Script.push_back(Cue(T + 0.63f, ECue::EnemyKilled, 1.0f + static_cast<float>(Rnd.Int(4))));
		}
		Script.push_back(Cue(25.1f, ECue::Deflect, -0.4f));
		Script.push_back(Cue(27.0f, ECue::Deflect, 0.5f));
		Script.push_back(Cue(28.9f, ECue::EnergyFull, 1.0f));
		Script.push_back(Cue(29.4f, ECue::WeaponSwitch, 0.0f));
		PulseFire(Script, Rnd, 29.6f, 30.0f, 0.0f);
		for (int i = 0; i < 5; ++i)
		{
			Script.push_back(Cue(30.0f + 0.11f * static_cast<float>(i), ECue::Explosion, 1.0f, -0.6f + 0.3f * static_cast<float>(i), 1.0f));
			Script.push_back(Cue(30.03f + 0.11f * static_cast<float>(i), ECue::EnemyKilled, static_cast<float>(1 + i)));
		}
		Script.push_back(Cue(32.2f, ECue::GrappleFire, 1.0f));
		Script.push_back(Cue(32.35f, ECue::GrappleLatch, 0.8f));
		Script.push_back(Cue(34.0f, ECue::WaveStart, 3.0f));
		EnemyFire(Script, Rnd, 34.5f, 44.0f, 14.0f);
		PulseFire(Script, Rnd, 35.0f, 41.5f);
		for (float T : { 35.8f, 36.4f, 36.5f, 37.3f, 38.8f, 39.0f, 39.1f, 40.2f, 40.9f, 41.3f })
		{
			Script.push_back(Cue(T, ECue::EnemyKilled, 1.0f + static_cast<float>(Rnd.Int(6))));
		}
		Script.push_back(Cue(36.9f, ECue::PlayerHurt, 2.0f));
		Script.push_back(Cue(38.2f, ECue::Deflect, 0.2f));
		Script.push_back(Cue(39.6f, ECue::PlayerHurt, 1.0f));
		Script.push_back(Set(39.6f, &FParams::LowHealth, 1.0f));
		Script.push_back(Cue(42.0f, ECue::Nova));
		for (int i = 0; i < 6; ++i)
		{
			Script.push_back(Cue(42.12f + 0.03f * static_cast<float>(i), ECue::EnemyKilled, static_cast<float>(1 + i)));
		}
		Script.push_back(Cue(43.2f, ECue::Swarm));
		Script.push_back(Cue(44.0f, ECue::OverdriveOn));
		Script.push_back(Set(44.0f, &FParams::Overdrive, 1.0f));
		PulseFire(Script, Rnd, 44.4f, 46.8f);
		EnemyFire(Script, Rnd, 44.2f, 47.0f, 5.0f);
		Script.push_back(Cue(45.3f, ECue::EnemyKilled, 1.0f));
		Script.push_back(Cue(46.1f, ECue::EnemyKilled, 2.0f));
		Script.push_back(Cue(46.5f, ECue::Explosion, 0.7f, 0.4f, 0.9f));
		Script.push_back(Cue(47.0f, ECue::OverdriveOff));
		Script.push_back(Set(47.0f, &FParams::Overdrive, 0.0f));
		Script.push_back(Cue(47.6f, ECue::HealthPickup, 2.0f));
		Script.push_back(Set(47.6f, &FParams::LowHealth, 0.0f));
		Script.push_back(Cue(48.0f, ECue::WeaponSwitch, 2.0f));
		for (int i = 0; i <= 60; ++i)
		{
			Script.push_back(Set(48.3f + static_cast<float>(i) / 60.0f, &FParams::Charge, static_cast<float>(i) / 60.0f));
		}
		Script.push_back(Set(49.32f, &FParams::Charge, 0.0f));
		Script.push_back(Cue(49.32f, ECue::ShotLance, 1.0f));
		Script.push_back(Cue(49.4f, ECue::EnemyKilled, 1.0f));
		Script.push_back(Cue(49.45f, ECue::EnemyKilled, 2.0f));
		Script.push_back(Cue(49.5f, ECue::Explosion, 1.0f, 0.7f, 0.7f));
		EnemyFire(Script, Rnd, 47.5f, 52.0f, 4.0f);
		PulseFire(Script, Rnd, 50.5f, 52.3f);
		Script.push_back(Cue(52.4f, ECue::EnemyKilled, 3.0f));
		Script.push_back(Cue(53.0f, ECue::ArenaClear));
		std::stable_sort(Script.begin(), Script.end(), [](const FTimed& A, const FTimed& B) { return A.Time < B.Time; });
		WriteWav(Dir + "/combat.wav", Render(Proc, Params, 60.0f, Script, [](float T, FParams& P)
		{
			// The level's heat: up as the arena locks and with every wave, gone once it is cleared.
			P.Combat = T < 4.0f ? 0.0f : (T < 16.0f ? 0.2f + 0.3f * (T - 4.0f) / 12.0f : (T < 34.0f ? 0.5f + 0.2f * (T - 16.0f) / 18.0f : (T < 53.0f ? 0.8f : 0.0f)));
		}));
	}
	{
		// The boss: 3 its entrance (the music arrives with the second blow), phases at 16 and 28,
		// the last health at 32, down at 40, and the hall afterwards.
		FProcessor Proc;
		Proc.Init(Rate);
		FParams Params;
		Params.Richness = 0.8f;
		Params.Lamps = 0.7f;
		Params.Speed = 1.0f;
		std::vector<FTimed> Script;
		FNoise Rnd;
		Rnd.Seed(31);
		Script.push_back(Cue(3.0f, ECue::BossStart));
		Script.push_back(Set(5.4f, &FParams::Combat, 1.0f));
		PulseFire(Script, Rnd, 7.0f, 15.5f, 0.85f);
		EnemyFire(Script, Rnd, 7.0f, 39.5f, 10.0f);
		Script.push_back(Cue(10.2f, ECue::PlayerHurt, 3.0f));
		Script.push_back(Cue(12.6f, ECue::Deflect, 0.3f));
		Script.push_back(Cue(13.1f, ECue::Deflect, -0.2f));
		Script.push_back(Cue(16.0f, ECue::BossPhase, 2.0f));
		for (float T = 18.0f; T < 27.0f; T += 0.4f)
		{
			Script.push_back(Cue(T, ECue::ShotScatter, 1.0f));
			Script.push_back(Cue(T + 0.05f, ECue::EnemyHit, 0.3f, 1.0f));
		}
		Script.push_back(Cue(20.5f, ECue::Explosion, 0.7f, 0.4f, 0.9f));
		Script.push_back(Cue(22.0f, ECue::PlayerHurt, 2.0f));
		Script.push_back(Cue(24.2f, ECue::Explosion, 0.7f, -0.5f, 0.9f));
		Script.push_back(Cue(25.0f, ECue::Nova));
		Script.push_back(Cue(28.0f, ECue::BossPhase, 3.0f));
		PulseFire(Script, Rnd, 29.5f, 39.6f, 0.85f);
		Script.push_back(Cue(32.0f, ECue::PlayerHurt, 1.0f));
		Script.push_back(Set(32.0f, &FParams::LowHealth, 1.0f));
		Script.push_back(Cue(34.0f, ECue::Explosion, 1.0f, 0.2f, 1.0f));
		Script.push_back(Cue(36.5f, ECue::Slam, 1.0f));
		Script.push_back(Cue(38.0f, ECue::Deflect, 0.1f));
		Script.push_back(Cue(40.0f, ECue::BossDown));
		Script.push_back(Set(40.0f, &FParams::Combat, 0.0f));
		Script.push_back(Set(42.0f, &FParams::LowHealth, 0.0f));
		Script.push_back(Set(40.0f, &FParams::Amber, 0.0f));
		Script.push_back(Set(22.5f, &FParams::Amber, 1.0f));
		std::stable_sort(Script.begin(), Script.end(), [](const FTimed& A, const FTimed& B) { return A.Time < B.Time; });
		WriteWav(Dir + "/boss.wav", Render(Proc, Params, 50.0f, Script));
	}
	{
		// The combat music alone, Combat rising 0 -> 1 over 40 s, then cut to 0: to see the layers arrive and leave.
		FProcessor Proc;
		Proc.Init(Rate);
		Proc.Mix.Ambience = 0.0f;
		Proc.Mix.Sfx = 0.0f;
		FParams Params;
		Params.Richness = 0.6f;
		WriteWav(Dir + "/combat_music.wav", Render(Proc, Params, 56.0f, { Set(26.0f, &FParams::Amber, 1.0f) }, [](float T, FParams& P) { P.Combat = T < 4.0f ? 0.0f : (T < 44.0f ? (T - 4.0f) / 40.0f : (T < 50.0f ? 1.0f : 0.0f)); }));
	}
	{
		// The hub: the title, into the menu, the workbench (a part bolted on, one refused, one taken
		// off, another on, two filament nodes bought), back out, and off to a level.
		FProcessor Proc;
		Proc.Init(Rate);
		FParams Params;
		Params.Hub = 1.0f;
		std::vector<FTimed> Script;
		const auto Hovers = [&Script](float Start, int Count, float Gap)
		{
			for (int i = 0; i < Count; ++i)
			{
				Script.push_back(Cue(Start + Gap * static_cast<float>(i), ECue::UiHover));
			}
		};
		Script.push_back(Cue(2.0f, ECue::UiPress));
		Script.push_back(Cue(2.05f, ECue::UiOpen));         // the main menu
		Hovers(3.2f, 4, 0.22f);
		Script.push_back(Cue(4.6f, ECue::UiPress));
		Script.push_back(Cue(4.65f, ECue::UiOpen));         // settings
		Hovers(5.5f, 3, 0.3f);
		Script.push_back(Cue(7.0f, ECue::UiBack));
		Hovers(7.8f, 2, 0.25f);
		Script.push_back(Cue(9.0f, ECue::UiPress));
		Script.push_back(Cue(9.05f, ECue::UiOpen));         // the workbench
		Hovers(10.2f, 6, 0.09f);
		Script.push_back(Cue(12.0f, ECue::UiInstall));
		Hovers(14.2f, 3, 0.2f);
		Script.push_back(Cue(15.5f, ECue::UiDeny));
		Hovers(16.2f, 2, 0.3f);
		Script.push_back(Cue(17.0f, ECue::UiRemove));
		Hovers(18.3f, 2, 0.2f);
		Script.push_back(Cue(19.0f, ECue::UiInstall));
		Hovers(21.4f, 5, 0.12f);
		Script.push_back(Cue(23.0f, ECue::UiBuy));
		Hovers(24.8f, 3, 0.15f);
		Script.push_back(Cue(26.0f, ECue::UiBuy));
		Script.push_back(Cue(29.0f, ECue::UiBack));
		Script.push_back(Cue(29.05f, ECue::UiOpen));
		Hovers(30.5f, 3, 0.25f);
		Script.push_back(Cue(32.0f, ECue::UiPress));
		Script.push_back(Cue(32.05f, ECue::UiOpen));        // level select
		Hovers(33.0f, 4, 0.2f);
		Script.push_back(Cue(36.0f, ECue::UiStart));
		std::stable_sort(Script.begin(), Script.end(), [](const FTimed& A, const FTimed& B) { return A.Time < B.Time; });
		WriteWav(Dir + "/hub.wav", Render(Proc, Params, 40.0f, Script));
	}
	{
		// The four places: the ambience alone, each from a fresh start, as when its level loads.
		std::vector<float> All;
		for (int Biome = 0; Biome < 4; ++Biome)
		{
			FProcessor Proc;
			Proc.Init(Rate);
			Proc.Mix.Music = 0.0f;
			Proc.Mix.Sfx = 0.0f;
			FParams Params;
			Params.Biome = static_cast<float>(Biome);
			const std::vector<float> Part = Render(Proc, Params, 15.0f, {});
			All.insert(All.end(), Part.begin(), Part.end());
		}
		WriteWav(Dir + "/biomes.wav", All);
	}
	{
		FProcessor Proc;
		Proc.Init(Rate);
		Proc.Mix.Music = 0.0f;
		Proc.Mix.Sfx = 0.0f;
		FParams Params;
		Params.Hub = 1.0f;
		WriteWav(Dir + "/workshop.wav", Render(Proc, Params, 15.0f, {}));
	}
	{
		// The story: four panels with their captions typed out, the start, and then, in the level,
		// a lamp speaking.
		FProcessor Proc;
		Proc.Init(Rate);
		FParams Params;
		Params.Hub = 1.0f;
		std::vector<FTimed> Script;
		for (int Panel = 0; Panel < 4; ++Panel)
		{
			const float At = 2.0f + 5.0f * static_cast<float>(Panel);
			Script.push_back(Cue(At, ECue::PanelIn, static_cast<float>(Panel)));
			const int Characters = 50 + 12 * Panel;
			for (int i = 0; i < Characters; ++i)
			{
				Script.push_back(Cue(At + 0.5f + static_cast<float>(i) / 30.0f, ECue::PanelText));
			}
		}
		Script.push_back(Cue(22.0f, ECue::UiStart));
		Script.push_back({ 25.5f, [](FProcessor&, FParams& P) { P.Hub = 0.0f; P.Biome = 1.0f; P.Speed = 1.0f; } });
		Script.push_back(Cue(28.0f, ECue::LampLine, 60.0f));
		std::stable_sort(Script.begin(), Script.end(), [](const FTimed& A, const FTimed& B) { return A.Time < B.Time; });
		WriteWav(Dir + "/story.wav", Render(Proc, Params, 35.0f, Script));
	}
	return 0;
}
