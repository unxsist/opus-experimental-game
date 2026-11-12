// Turns a captured run's sound script into its soundtrack, with the game's own DSP.
// The game writes Saved/Autopilot/audio.txt when run with -capture (see ASparkAudio):
//   <time> C <cue> <a> <b> [<c>]                                              a one-shot
//   <time> P <speed> <slide> <barrier> <dead> <amber> <richness> <lamps> <finished> <grinder> [<glide> <surge>
//            [<combat> <overdrive> <lowhealth> <charge> <skid> [<hub> <biome>]]]
// (older scripts end at <grinder>, at <surge> or at <skid>; cues are stored by their number in ECue)
//
//   replay <audio.txt> <out.wav> [seconds] [seed]
//
// Build and mux with Tools/Audio/replay.sh.

#include "../../Source/Spark/Private/SparkAudioDsp.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using namespace SparkDsp;

static const int Rate = 48000;

struct FLine
{
	float Time = 0.0f;
	bool bCue = false;
	FEvent Event;
	FParams Params;
};

int main(int Argc, char** Argv)
{
	if (Argc < 3)
	{
		std::fprintf(stderr, "usage: replay <audio.txt> <out.wav> [seconds] [seed]\n");
		return 2;
	}
	FILE* In = std::fopen(Argv[1], "r");
	if (!In)
	{
		std::fprintf(stderr, "cannot read %s\n", Argv[1]);
		return 1;
	}
	std::vector<FLine> Lines;
	char Text[512];
	while (std::fgets(Text, sizeof(Text), In))
	{
		FLine Line;
		char Kind = 0;
		int Used = 0;
		if (std::sscanf(Text, "%f %c%n", &Line.Time, &Kind, &Used) < 2)
		{
			continue;
		}
		if (Kind == 'C')
		{
			int Cue = 0;
			if (std::sscanf(Text + Used, "%d %f %f %f", &Cue, &Line.Event.A, &Line.Event.B, &Line.Event.C) >= 3)
			{
				Line.bCue = true;
				Line.Event.Cue = static_cast<ECue>(Cue);
				Lines.push_back(Line);
			}
		}
		else if (Kind == 'P')
		{
			FParams& P = Line.Params;
			// Scripts from before the enemies end at the grinder, those from before the combat at the
			// surge, those from before the hub and the biomes at the skid: whatever a line does not
			// have stays 0 (the sump, in a level).
			if (std::sscanf(Text + Used, "%f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f", &P.Speed, &P.Slide, &P.Barrier, &P.Dead, &P.Amber, &P.Richness, &P.Lamps, &P.Finished, &P.Grinder, &P.Glide, &P.Surge,
				&P.Combat, &P.Overdrive, &P.LowHealth, &P.Charge, &P.Skid, &P.Hub, &P.Biome) >= 9)
			{
				Lines.push_back(Line);
			}
		}
	}
	std::fclose(In);
	if (Lines.empty())
	{
		std::fprintf(stderr, "no lines in %s\n", Argv[1]);
		return 1;
	}
	const float Seconds = Argc > 3 ? static_cast<float>(std::atof(Argv[3])) : Lines.back().Time + 0.5f;
	const uint64_t Seed = Argc > 4 ? static_cast<uint64_t>(std::atoll(Argv[4])) : 20261110ull;

	FProcessor Proc;
	Proc.Init(static_cast<float>(Rate), Seed);
	if (std::getenv("SPARK_SFX_ONLY"))   // for measuring a sound on its own
	{
		Proc.Mix.Ambience = 0.0f;
		Proc.Mix.Music = 0.0f;
	}
	if (const char* Mix = std::getenv("SPARK_GRIND_MIX"))
	{
		std::sscanf(Mix, "%f %f %f %f", &Proc.GrindMix[0], &Proc.GrindMix[1], &Proc.GrindMix[2], &Proc.GrindMix[3]);
	}
	FParams Params;
	std::vector<float> Out(static_cast<size_t>(Seconds * static_cast<float>(Rate)) * 2);
	const size_t Block = 256;
	size_t Next = 0;
	for (size_t Frame = 0; Frame * 2 < Out.size(); Frame += Block)
	{
		const float Time = static_cast<float>(Frame) / static_cast<float>(Rate);
		while (Next < Lines.size() && Lines[Next].Time <= Time)
		{
			if (Lines[Next].bCue)
			{
				Proc.Trigger(Lines[Next].Event);
			}
			else
			{
				Params = Lines[Next].Params;
			}
			++Next;
		}
		Proc.SetParams(Params);
		const size_t Frames = std::min<size_t>(Block, Out.size() / 2 - Frame);
		Proc.Process(&Out[Frame * 2], static_cast<int32_t>(Frames));
	}

	FILE* File = std::fopen(Argv[2], "wb");
	if (!File)
	{
		std::fprintf(stderr, "cannot write %s\n", Argv[2]);
		return 1;
	}
	const uint32_t DataBytes = static_cast<uint32_t>(Out.size() * 2);
	const uint32_t Header[11] = { 0x46464952u, 36 + DataBytes, 0x45564157u, 0x20746d66u, 16, 0x00020001u, static_cast<uint32_t>(Rate), static_cast<uint32_t>(Rate * 4), 0x00100004u, 0x61746164u, DataBytes };
	std::fwrite(Header, 4, 11, File);
	std::vector<int16_t> Pcm(Out.size());
	float Peak = 0.0f;
	for (size_t i = 0; i < Out.size(); ++i)
	{
		const float X = Out[i] < -1.0f ? -1.0f : (Out[i] > 1.0f ? 1.0f : Out[i]);
		Peak = std::max(Peak, X < 0.0f ? -X : X);
		Pcm[i] = static_cast<int16_t>(X * 32767.0f);
	}
	std::fwrite(Pcm.data(), 2, Pcm.size(), File);
	std::fclose(File);
	std::printf("%s: %.1f s, %zu script lines, peak %.3f\n", Argv[2], static_cast<double>(Seconds), Lines.size(), static_cast<double>(Peak));
	return 0;
}
