#include "SSparkWorkbench.h"

#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Rendering/DrawElements.h"
#include "SparkPaint.h"
#include "SparkProfile.h"

// Everything of this file's own lives in SparkWb and is used with its name in front: several .cpp
// files end up in one translation unit, and they all say "using namespace SparkHud".
namespace SparkWb
{
	// ---------------------------------------------------------------------------------------------
	// Tunables. Layout is in Slate units on a 1920x1080 reference, anchored to the right edge.

	constexpr float Edge = 56.0f;                 // from the screen edge to the panel
	constexpr float PanelWidth = 1058.0f;         // 58% of a 16:9 screen, less the edge
	constexpr float DetailLeft = 580.0f;          // the detail column, from the panel's left edge
	constexpr float RulerOut = 34.0f;             // the ruled line left of the panel
	constexpr float KickerY = 62.0f;
	constexpr float TabBaseline = 122.0f;
	constexpr float TabLineY = 136.0f;
	constexpr float WattY = 172.0f;
	constexpr float WattPitch = 31.0f;
	constexpr float HeaderLineY = 198.0f;
	constexpr float BodyTop = 214.0f;
	constexpr float BodyBottom = 852.0f;
	constexpr float RowPitch = 127.0f;            // one row of sockets per kind of part
	constexpr float SocketPitch = 104.0f;
	constexpr float SocketRadius = 26.0f;
	constexpr float BranchLeft = 50.0f;           // the filament's first wire, from the panel's left edge
	constexpr float BranchPitch = 175.0f;
	constexpr float TierBase = 770.0f;            // the first node of every wire
	constexpr float TierPitch = 82.0f;
	constexpr float CoreY = 838.0f;
	constexpr float SummaryTop = 872.0f;
	constexpr float SummaryY = 912.0f;
	constexpr float SummaryLabelY = 946.0f;
	constexpr float FooterY = 1004.0f;
	constexpr float ActionHeight = 52.0f;

	// The robot on its stand in the hub, as fractions of the screen, and where a callout for each kind
	// of part ends, from the robot's middle (core, plating, limbs, emitters, halos).
	constexpr float RobotX = 0.28f;
	constexpr float RobotY = 0.55f;
	constexpr float KindAnchor[5][2] = { { 70.0f, -40.0f }, { 84.0f, 34.0f }, { 100.0f, 96.0f }, { 116.0f, -4.0f }, { 58.0f, -136.0f } };
	constexpr float BulbUp = 150.0f;              // the bulb, above the robot's middle: the rays start there

	constexpr float TourPace = 1.2f;              // seconds per item with -tour
	constexpr float StickPush = 0.55f;
	constexpr float StickFirst = 0.36f;           // a held stick waits this long, then repeats...
	constexpr float StickRepeat = 0.14f;          // ...this fast

	constexpr uint32 CyanHex = 0x2CC6FF;
	constexpr uint32 AmberHex = 0xFF8A2A;
	constexpr uint32 RedHex = 0xFF3B30;
	constexpr uint32 VioletHex = 0xC08CFF;
	constexpr uint32 GoldHex = 0xFFC46B;          // lumen
	constexpr uint32 InkHex = 0x030509;

	enum EItem : int32 { Item_Tab, Item_Part, Item_Node, Item_Action, Item_Back, Item_Respec, Item_Play, Item_Yes, Item_No };

	/** Which strip of the screen an item sits in: tabs, body, footer, the confirm. The action button is only for the mouse. */
	inline int32 BandOf(int32 Kind)
	{
		switch (Kind)
		{
		case Item_Tab: return 0;
		case Item_Part:
		case Item_Node: return 1;
		case Item_Back:
		case Item_Respec:
		case Item_Play: return 2;
		case Item_Yes:
		case Item_No: return 3;
		default: return -1;
		}
	}

	inline FLinearColor BranchColor(int32 Branch)
	{
		return SparkHud::Srgb(Branch == 0 ? CyanHex : Branch == 1 ? AmberHex : VioletHex);
	}

	inline float BranchX(float PanelLeft, int32 Branch) { return PanelLeft + BranchLeft + Branch * BranchPitch; }
	inline float TierY(int32 Tier) { return TierBase - Tier * TierPitch; }

	/** Breaks a text into lines no wider than MaxWidth. */
	inline void WrapText(SparkHud::FPainter& P, const FString& Text, SparkHud::EFont Font, float MaxWidth, TArray<FString>& OutLines)
	{
		TArray<FString> Words;
		Text.ParseIntoArray(Words, TEXT(" "), true);
		FString Line;
		for (const FString& Word : Words)
		{
			const FString Longer = Line.IsEmpty() ? Word : Line + TEXT(" ") + Word;
			if (!Line.IsEmpty() && P.Measure(Longer, Font) > MaxWidth)
			{
				OutLines.Add(Line);
				Line = Word;
			}
			else
			{
				Line = Longer;
			}
		}
		if (!Line.IsEmpty())
		{
			OutLines.Add(Line);
		}
	}

	// The parts, drawn from lines in a unit square: L x0 y0 x1 y1 (line), R cx cy r (ring), D cx cy r (disc),
	// A cx cy r from to (arc, in turns from the top). Written by Tools/Hud/glyphs_to_cpp.js from the
	// table in Tools/Hud/workbench_mock.html: change it there.
	struct FStroke
	{
		ANSICHAR Op;
		float A, B, C, D, E;
	};
	struct FDrawing
	{
		const ANSICHAR* Id;
		int32 First;
		int32 Num;
	};
	// --- generated: begin ---
	static const FStroke Strokes[] = {
		{ 'R', 0.0f, -0.18f, 0.46f, 0.0f, 0.0f },
		{ 'D', 0.0f, -0.18f, 0.15f, 0.0f, 0.0f },
		{ 'L', -0.24f, 0.4f, 0.24f, 0.4f, 0.0f },
		{ 'L', -0.17f, 0.6f, 0.17f, 0.6f, 0.0f },
		{ 'L', -0.24f, 0.4f, -0.17f, 0.6f, 0.0f },
		{ 'L', 0.24f, 0.4f, 0.17f, 0.6f, 0.0f },
		{ 'D', 0.0f, 0.0f, 0.2f, 0.0f, 0.0f },
		{ 'R', 0.0f, 0.0f, 0.46f, 0.0f, 0.0f },
		{ 'A', 0.0f, 0.0f, 0.84f, 0.06f, 0.4f },
		{ 'A', 0.0f, 0.0f, 0.84f, 0.56f, 0.9f },
		{ 'L', 0.0f, -0.46f, 0.0f, -0.84f, 0.0f },
		{ 'L', 0.0f, 0.46f, 0.0f, 0.84f, 0.0f },
		{ 'L', -0.6f, -0.55f, 0.6f, -0.55f, 0.0f },
		{ 'L', -0.6f, -0.55f, -0.6f, 0.1f, 0.0f },
		{ 'L', 0.6f, -0.55f, 0.6f, 0.1f, 0.0f },
		{ 'L', -0.6f, 0.1f, 0.0f, 0.72f, 0.0f },
		{ 'L', 0.6f, 0.1f, 0.0f, 0.72f, 0.0f },
		{ 'L', -0.15f, -0.55f, 0.1f, -0.1f, 0.0f },
		{ 'L', 0.1f, -0.1f, -0.12f, 0.2f, 0.0f },
		{ 'L', -0.66f, -0.6f, 0.66f, -0.6f, 0.0f },
		{ 'L', -0.66f, -0.6f, -0.66f, 0.12f, 0.0f },
		{ 'L', 0.66f, -0.6f, 0.66f, 0.12f, 0.0f },
		{ 'L', -0.66f, 0.12f, 0.0f, 0.8f, 0.0f },
		{ 'L', 0.66f, 0.12f, 0.0f, 0.8f, 0.0f },
		{ 'L', -0.4f, -0.36f, 0.4f, -0.36f, 0.0f },
		{ 'L', -0.4f, -0.36f, -0.4f, 0.04f, 0.0f },
		{ 'L', 0.4f, -0.36f, 0.4f, 0.04f, 0.0f },
		{ 'L', -0.4f, 0.04f, 0.0f, 0.44f, 0.0f },
		{ 'L', 0.4f, 0.04f, 0.0f, 0.44f, 0.0f },
		{ 'L', -0.6f, -0.55f, 0.6f, -0.55f, 0.0f },
		{ 'L', -0.6f, -0.55f, -0.6f, 0.1f, 0.0f },
		{ 'L', 0.6f, -0.55f, 0.6f, 0.1f, 0.0f },
		{ 'L', -0.6f, 0.1f, 0.0f, 0.72f, 0.0f },
		{ 'L', 0.6f, 0.1f, 0.0f, 0.72f, 0.0f },
		{ 'L', -0.32f, 0.02f, 0.2f, -0.4f, 0.0f },
		{ 'L', -0.1f, 0.3f, 0.38f, -0.1f, 0.0f },
		{ 'L', -0.72f, 0.55f, -0.2f, -0.65f, 0.0f },
		{ 'L', -0.2f, -0.65f, -0.1f, 0.55f, 0.0f },
		{ 'L', -0.72f, 0.55f, -0.1f, 0.55f, 0.0f },
		{ 'L', 0.72f, 0.55f, 0.2f, -0.65f, 0.0f },
		{ 'L', 0.2f, -0.65f, 0.1f, 0.55f, 0.0f },
		{ 'L', 0.72f, 0.55f, 0.1f, 0.55f, 0.0f },
		{ 'L', -0.5f, 0.62f, 0.55f, -0.66f, 0.0f },
		{ 'L', 0.55f, -0.66f, 0.74f, -0.36f, 0.0f },
		{ 'L', 0.74f, -0.36f, -0.3f, 0.74f, 0.0f },
		{ 'L', -0.72f, 0.3f, -0.24f, 0.78f, 0.0f },
		{ 'L', -0.5f, 0.62f, -0.3f, 0.74f, 0.0f },
		{ 'L', -0.84f, -0.34f, 0.0f, -0.22f, 0.0f },
		{ 'L', 0.0f, -0.22f, 0.84f, -0.34f, 0.0f },
		{ 'L', 0.0f, -0.22f, 0.0f, 0.5f, 0.0f },
		{ 'L', -0.28f, 0.5f, 0.28f, 0.5f, 0.0f },
		{ 'D', 0.0f, -0.22f, 0.11f, 0.0f, 0.0f },
		{ 'A', 0.0f, -0.22f, 0.5f, 0.82f, 1.18f },
		{ 'L', 0.0f, 0.66f, -0.74f, -0.36f, 0.0f },
		{ 'L', 0.0f, 0.66f, -0.28f, -0.7f, 0.0f },
		{ 'L', 0.0f, 0.66f, 0.28f, -0.7f, 0.0f },
		{ 'L', 0.0f, 0.66f, 0.74f, -0.36f, 0.0f },
		{ 'L', -0.74f, -0.36f, -0.28f, -0.7f, 0.0f },
		{ 'L', 0.74f, -0.36f, 0.28f, -0.7f, 0.0f },
		{ 'R', -0.32f, 0.32f, 0.36f, 0.0f, 0.0f },
		{ 'D', -0.32f, 0.32f, 0.11f, 0.0f, 0.0f },
		{ 'L', -0.06f, 0.06f, 0.62f, -0.62f, 0.0f },
		{ 'L', 0.62f, -0.62f, 0.32f, -0.62f, 0.0f },
		{ 'L', 0.62f, -0.62f, 0.62f, -0.32f, 0.0f },
		{ 'L', -0.76f, 0.0f, 0.12f, 0.0f, 0.0f },
		{ 'D', 0.48f, 0.0f, 0.2f, 0.0f, 0.0f },
		{ 'R', 0.48f, 0.0f, 0.36f, 0.0f, 0.0f },
		{ 'L', -0.74f, 0.0f, 0.56f, -0.54f, 0.0f },
		{ 'L', -0.74f, 0.0f, 0.68f, 0.0f, 0.0f },
		{ 'L', -0.74f, 0.0f, 0.56f, 0.54f, 0.0f },
		{ 'D', 0.56f, -0.54f, 0.11f, 0.0f, 0.0f },
		{ 'D', 0.68f, 0.0f, 0.11f, 0.0f, 0.0f },
		{ 'D', 0.56f, 0.54f, 0.11f, 0.0f, 0.0f },
		{ 'L', -0.84f, 0.0f, 0.46f, 0.0f, 0.0f },
		{ 'L', -0.34f, -0.32f, -0.34f, 0.32f, 0.0f },
		{ 'L', 0.46f, 0.0f, 0.66f, -0.2f, 0.0f },
		{ 'L', 0.66f, -0.2f, 0.88f, 0.0f, 0.0f },
		{ 'L', 0.88f, 0.0f, 0.66f, 0.2f, 0.0f },
		{ 'L', 0.66f, 0.2f, 0.46f, 0.0f, 0.0f },
		{ 'D', 0.0f, 0.0f, 0.16f, 0.0f, 0.0f },
		{ 'R', 0.0f, 0.0f, 0.46f, 0.0f, 0.0f },
		{ 'R', 0.0f, 0.0f, 0.82f, 0.0f, 0.0f },
		{ 'R', 0.0f, 0.0f, 0.72f, 0.0f, 0.0f },
		{ 'L', 0.0f, 0.0f, 0.0f, -0.46f, 0.0f },
		{ 'L', 0.0f, 0.0f, 0.32f, 0.18f, 0.0f },
		{ 'D', 0.0f, 0.0f, 0.1f, 0.0f, 0.0f },
		{ 'A', 0.0f, 0.0f, 0.92f, 0.02f, 0.2f },
		{ 'L', 0.0f, -0.72f, 0.0f, -0.2f, 0.0f },
		{ 'L', -0.2f, -0.46f, 0.2f, -0.46f, 0.0f },
		{ 'L', -0.5f, 0.1f, -0.5f, 0.62f, 0.0f },
		{ 'L', -0.7f, 0.36f, -0.3f, 0.36f, 0.0f },
		{ 'L', 0.5f, 0.1f, 0.5f, 0.62f, 0.0f },
		{ 'L', 0.3f, 0.36f, 0.7f, 0.36f, 0.0f },
	};
	static const FDrawing Drawings[] = {
		{ "core_pilot", 0, 6 },
		{ "core_arc", 6, 6 },
		{ "plate_scrap", 12, 7 },
		{ "plate_bulwark", 19, 10 },
		{ "plate_mirror", 29, 7 },
		{ "limb_fins", 36, 6 },
		{ "limb_cutter", 42, 5 },
		{ "limb_rotor", 47, 6 },
		{ "limb_vanes", 53, 6 },
		{ "limb_tether", 59, 5 },
		{ "emit_pulse", 64, 3 },
		{ "emit_scatter", 67, 6 },
		{ "emit_lance", 73, 6 },
		{ "halo_nova", 79, 3 },
		{ "halo_overdrive", 82, 5 },
		{ "halo_swarm", 87, 6 },
	};
	// --- generated: end ---

	inline const FDrawing* FindDrawing(FName Id)
	{
		static TArray<FName> Names;
		if (Names.Num() == 0)
		{
			for (const FDrawing& Drawing : Drawings)
			{
				Names.Add(FName(Drawing.Id));
			}
		}
		const int32 Index = Names.IndexOfByKey(Id);
		return Index != INDEX_NONE ? &Drawings[Index] : nullptr;
	}

	inline void PartDrawing(SparkHud::FPainter& P, FName Id, const FVector2f& C, float Size, float Thickness, const FLinearColor& Color)
	{
		const FDrawing* Drawing = FindDrawing(Id);
		if (!Drawing)
		{
			P.Diamond(C, 0.5f * Size, Color, false, Thickness);
			return;
		}
		for (int32 i = 0; i < Drawing->Num; ++i)
		{
			const FStroke& S = Strokes[Drawing->First + i];
			if (S.Op == 'L')
			{
				P.Line(C + FVector2f(S.A, S.B) * Size, C + FVector2f(S.C, S.D) * Size, Thickness, Color, Color);
			}
			else if (S.Op == 'R')
			{
				P.Ring(C + FVector2f(S.A, S.B) * Size, S.C * Size, Thickness, Color);
			}
			else if (S.Op == 'D')
			{
				P.Disc(C + FVector2f(S.A, S.B) * Size, S.C * Size, Color);
			}
			else
			{
				P.Ring(C + FVector2f(S.A, S.B) * Size, S.C * Size, Thickness, Color, S.D, S.E);
			}
		}
	}

	/** A coiled wire between two points, like a lamp's filament; Until draws only the first part of it. */
	inline void Coil(SparkHud::FPainter& P, const FVector2f& From, const FVector2f& To, float Turns, float Amplitude, float Thickness, const FLinearColor& Color, float Until = 1.0f)
	{
		const FVector2f Along = To - From;
		const float Length = Along.Size();
		if (Length < 1.0f || Until <= 0.0f || Color.A <= 0.002f)
		{
			return;
		}
		const FVector2f Side(-Along.Y / Length, Along.X / Length);
		const int32 Steps = FMath::Max(8, FMath::RoundToInt(Turns * 10.0f));
		FVector2f Previous = From;
		for (int32 i = 1; i <= Steps; ++i)
		{
			if (static_cast<float>(i - 1) / Steps >= Until)
			{
				break;
			}
			const float S = static_cast<float>(i) / Steps;
			const float Swing = FMath::Sin(S * Turns * 2.0f * PI) * Amplitude * FMath::Min3(1.0f, 5.0f * S, 5.0f * (1.0f - S));
			const FVector2f Next = From + Along * S + Side * Swing;
			P.Line(Previous, Next, Thickness, Color, Color);
			Previous = Next;
		}
	}

	/** A rectangle that fades from one side to the other (left to right, or top to bottom). */
	inline void Fade(SparkHud::FPainter& P, const FVector2f& Min, const FVector2f& Max, const FLinearColor& Color, float AlphaFrom, float AlphaTo, bool bDown)
	{
		const FVector2f Points[4] = { Min, FVector2f(Max.X, Min.Y), Max, FVector2f(Min.X, Max.Y) };
		const FLinearColor From = SparkHud::WithAlpha(Color, AlphaFrom);
		const FLinearColor To = SparkHud::WithAlpha(Color, AlphaTo);
		const FLinearColor Across[4] = { From, To, To, From };
		const FLinearColor Down[4] = { From, From, To, To };
		P.Poly(Points, bDown ? Down : Across, 4);
	}

	/** Three small chevrons pointing right: "this goes somewhere". */
	inline void Chevrons(SparkHud::FPainter& P, float Right, float Y, const FLinearColor& Color, float Alpha, float Nudge)
	{
		for (int32 j = 0; j < 3; ++j)
		{
			const float X = Right - j * 12.0f + Nudge;
			const FLinearColor Shade = SparkHud::WithAlpha(Color, (0.9f - j * 0.28f) * Alpha);
			P.Line(FVector2f(X - 5.0f, Y - 6.0f), FVector2f(X, Y), 1.5f, Shade, Shade);
			P.Line(FVector2f(X, Y), FVector2f(X - 5.0f, Y + 6.0f), 1.5f, Shade, Shade);
		}
	}
}

using namespace SparkHud;

SSparkWorkbench::SSparkWorkbench()
	: BoxBrush(FLinearColor::White, 0.0f)
{
}

void SSparkWorkbench::Construct(const FArguments& InArgs)
{
	SSparkHud::SetupFonts(Fonts, Tracking);
	bTour = FParse::Param(FCommandLine::Get(), TEXT("tour"));
	for (int32 i = 0; i < MaxNodes; ++i)
	{
		NodeBurn[i] = 100.0f;
	}
	for (int32 i = 0; i < MaxParts; ++i)
	{
		SinceSeen[i] = 100.0f;
	}
	// Nothing is selected here: the first tick after the screen comes up does that (Reopen), so a part
	// only stops being NEW once the player has really seen it.
}

void SSparkWorkbench::DrawPart(FPainter& P, FName Id, const FVector2f& C, float Size, float Thickness, const FLinearColor& Color)
{
	SparkWb::PartDrawing(P, Id, C, Size, Thickness, Color);
}

FVector2D SSparkWorkbench::ComputeDesiredSize(float LayoutScaleMultiplier) const
{
	return FVector2D(1920.0, 1080.0);
}

SSparkWorkbench::FLayout SSparkWorkbench::MakeLayout(const FVector2f& Screen)
{
	FLayout L;
	L.W = Screen.X;
	L.H = Screen.Y;
	L.X1 = Screen.X - SparkWb::Edge;
	L.X0 = FMath::Max(L.X1 - SparkWb::PanelWidth, 60.0f);
	L.XD = L.X0 + SparkWb::DetailLeft;
	L.DetailW = L.X1 - L.XD;
	return L;
}

FVector2f SSparkWorkbench::SocketAt(const FLayout& L, int32 AugmentIndex)
{
	const TConstArrayView<FSparkAugment> Parts = SparkData::Augments();
	if (!Parts.IsValidIndex(AugmentIndex))
	{
		return FVector2f(L.X0, SparkWb::BodyTop);
	}
	int32 Column = 0;
	for (int32 i = 0; i < AugmentIndex; ++i)
	{
		Column += Parts[i].Kind == Parts[AugmentIndex].Kind ? 1 : 0;
	}
	const int32 Row = FMath::Clamp(static_cast<int32>(Parts[AugmentIndex].Kind), 0, 4);
	return FVector2f(L.X0 + 46.0f + Column * SparkWb::SocketPitch, SparkWb::BodyTop + Row * SparkWb::RowPitch + 59.0f);
}

// ---------------------------------------------------------------------------------------------
// State

void SSparkWorkbench::Reopen()
{
	FSparkProfile& Profile = FSparkProfile::Get();
	const TConstArrayView<FSparkAugment> Parts = SparkData::Augments();
	OpenClock = 0.0f;
	TabClock = 10.0f;
	DenyClock = 10.0f;
	bConfirm = false;
	ShownLumen = static_cast<float>(Profile.Lumen);
	SeenRevision = Profile.Revision;
	StickX = 0.0f;
	StickY = 0.0f;
	bStickHeld = false;
	TourClock = 0.0f;
	TourStep = 0;
	// -tourfrom=16: start the tour at that item (the parts come first, then the nodes), for recordings.
	int32 TourFrom = 0;
	if (FParse::Value(FCommandLine::Get(), TEXT("tourfrom="), TourFrom))
	{
		TourStep = FMath::Max(TourFrom - 1, 0);
		TourClock = SparkWb::TourPace - 0.3f;
	}
	// A part that was just found is what the player came to see.
	PartSel = FMath::Clamp(PartSel, 0, FMath::Max(Parts.Num() - 1, 0));
	NodeSel = FMath::Clamp(NodeSel, 0, FMath::Max(SparkData::Nodes().Num() - 1, 0));
	bool bNewPart = false;
	for (int32 i = 0; i < Parts.Num() && !bNewPart; ++i)
	{
		if (Profile.Unseen.Contains(Parts[i].Id))
		{
			PartSel = i;
			bNewPart = true;
		}
	}
	if (bNewPart || bTour)
	{
		Tab = 0;
	}
	if (bTour)
	{
		PartSel = 0;
	}
	SelKind = -1;
	Select(Tab == 0 ? SparkWb::Item_Part : SparkWb::Item_Node, Tab == 0 ? PartSel : NodeSel, false);
}

void SSparkWorkbench::Select(int32 Kind, int32 Index, bool bSound)
{
	if (Kind == SelKind && Index == SelIndex)
	{
		return;
	}
	SelKind = Kind;
	SelIndex = Index;
	if (Kind == SparkWb::Item_Part)
	{
		PartSel = Index;
		SelClock = 0.0f;
		// Looked at: it is not new any more (the mark lingers a moment, then fades).
		const TConstArrayView<FSparkAugment> Parts = SparkData::Augments();
		FSparkProfile& Profile = FSparkProfile::Get();
		if (Parts.IsValidIndex(Index) && Profile.Unseen.Contains(Parts[Index].Id))
		{
			Profile.Unseen.Remove(Parts[Index].Id);
			Profile.Save();
			if (Index < MaxParts)
			{
				bWasNew[Index] = true;
				SinceSeen[Index] = 0.0f;
			}
		}
	}
	else if (Kind == SparkWb::Item_Node)
	{
		NodeSel = Index;
		SelClock = 0.0f;
	}
	if (bSound)
	{
		FSparkFlow::Cue(FSparkFlow::ECue::Hover);
	}
}

void SSparkWorkbench::SetTab(int32 NewTab, bool bSound)
{
	NewTab = FMath::Clamp(NewTab, 0, 1);
	if (NewTab == Tab)
	{
		return;
	}
	Tab = NewTab;
	TabClock = 0.0f;
	if (bSound)
	{
		FSparkFlow::Cue(FSparkFlow::ECue::Press);
	}
	// The selection follows: a part becomes a node, the respec button (filament only) becomes back.
	if (SelKind == SparkWb::Item_Part || SelKind == SparkWb::Item_Node)
	{
		Select(Tab == 0 ? SparkWb::Item_Part : SparkWb::Item_Node, Tab == 0 ? PartSel : NodeSel, false);
	}
	else if (SelKind == SparkWb::Item_Tab)
	{
		SelIndex = Tab;
	}
	else if (SelKind == SparkWb::Item_Respec && Tab == 0)
	{
		Select(SparkWb::Item_Back, 0, false);
	}
}

const SSparkWorkbench::FItem* SSparkWorkbench::FindItem(int32 Kind, int32 Index) const
{
	for (const FItem& Item : Items)
	{
		if (Item.Kind == Kind && Item.Index == Index)
		{
			return &Item;
		}
	}
	return nullptr;
}

const SSparkWorkbench::FItem* SSparkWorkbench::ItemAt(const FVector2f& Local) const
{
	// Later items are painted on top.
	for (int32 i = Items.Num() - 1; i >= 0; --i)
	{
		const FItem& Item = Items[i];
		if (Local.X >= Item.Min.X && Local.X <= Item.Max.X && Local.Y >= Item.Min.Y && Local.Y <= Item.Max.Y)
		{
			return &Item;
		}
	}
	return nullptr;
}

void SSparkWorkbench::AddItem(int32 Kind, int32 Index, const FVector2f& Min, const FVector2f& Max, const FVector2f& Anchor) const
{
	// While the respec question is up, nothing else can be pointed at.
	if (bConfirm != (SparkWb::BandOf(Kind) == 3))
	{
		return;
	}
	FItem Item;
	Item.Kind = Kind;
	Item.Index = Index;
	Item.Min = Min;
	Item.Max = Max;
	Item.Anchor = Anchor;
	Items.Add(Item);
}

void SSparkWorkbench::Move(int32 Dx, int32 Dy)
{
	if (bConfirm)
	{
		Select(SelKind == SparkWb::Item_Yes ? SparkWb::Item_No : SparkWb::Item_Yes, 0, true);
		return;
	}
	const int32 BodyKind = Tab == 0 ? SparkWb::Item_Part : SparkWb::Item_Node;
	const int32 BodyIndex = Tab == 0 ? PartSel : NodeSel;
	const FItem* From = FindItem(SelKind, SelIndex);
	const int32 FromBand = SparkWb::BandOf(SelKind);
	if (!From || FromBand < 0)
	{
		Select(BodyKind, BodyIndex, true);
		return;
	}
	// Between the strips: down from the tabs and up from the footer lead back to where the selection was.
	if (Dy != 0 && FromBand != 1)
	{
		if ((FromBand == 0 && Dy > 0) || (FromBand == 2 && Dy < 0))
		{
			Select(BodyKind, BodyIndex, true);
		}
		return;
	}
	// Within a strip: the nearest item that way, with a narrow cone sideways and a wide one up and down.
	const FItem* Best = nullptr;
	float BestScore = 1.e9f;
	for (const FItem& Item : Items)
	{
		if (&Item == From || SparkWb::BandOf(Item.Kind) != FromBand)
		{
			continue;
		}
		const FVector2f Delta = Item.Anchor - From->Anchor;
		const float Along = Delta.X * Dx + Delta.Y * Dy;
		const float Across = FMath::Abs(Delta.X * Dy - Delta.Y * Dx);
		if (Along < 4.0f || Across > (Dx != 0 ? 0.5f : 2.0f) * Along)
		{
			continue;
		}
		const float Score = Along + 2.0f * Across;
		if (Score < BestScore)
		{
			BestScore = Score;
			Best = &Item;
		}
	}
	if (Best)
	{
		if (Best->Kind == SparkWb::Item_Tab)
		{
			SetTab(Best->Index, false);
		}
		Select(Best->Kind, Best->Index, true);
		return;
	}
	// Off the top of the body: the tab. Off the bottom: the footer button nearest below.
	if (FromBand == 1 && Dy < 0)
	{
		Select(SparkWb::Item_Tab, Tab, true);
	}
	else if (FromBand == 1 && Dy > 0)
	{
		float Nearest = 1.e9f;
		for (const FItem& Item : Items)
		{
			const float Off = FMath::Abs(Item.Anchor.X - From->Anchor.X);
			if (SparkWb::BandOf(Item.Kind) == 2 && Off < Nearest)
			{
				Nearest = Off;
				Best = &Item;
			}
		}
		if (Best)
		{
			Select(Best->Kind, Best->Index, true);
		}
	}
}

void SSparkWorkbench::Step(int32 Delta)
{
	if (bConfirm)
	{
		Select(SelKind == SparkWb::Item_Yes ? SparkWb::Item_No : SparkWb::Item_Yes, 0, true);
		return;
	}
	const int32 Count = Tab == 0 ? SparkData::Augments().Num() : SparkData::Nodes().Num();
	if (Count <= 0)
	{
		return;
	}
	const int32 Now = Tab == 0 ? PartSel : NodeSel;
	const bool bInBody = SelKind == SparkWb::Item_Part || SelKind == SparkWb::Item_Node;
	Select(Tab == 0 ? SparkWb::Item_Part : SparkWb::Item_Node, bInBody ? ((Now + Delta) % Count + Count) % Count : Now, true);
}

void SSparkWorkbench::Deny(const FString& Why)
{
	DenyText = Why;
	DenyClock = 0.0f;
	FSparkFlow::Cue(FSparkFlow::ECue::Deny);
}

void SSparkWorkbench::PressAugment(int32 Index)
{
	const TConstArrayView<FSparkAugment> Parts = SparkData::Augments();
	if (!Parts.IsValidIndex(Index))
	{
		return;
	}
	FSparkProfile& Profile = FSparkProfile::Get();
	const FSparkAugment& Part = Parts[Index];
	if (!Profile.Owns(Part.Id))
	{
		Deny(TEXT("NOT FOUND YET"));
	}
	else if (Profile.IsInstalled(Part.Id))
	{
		if (Profile.Remove(Part.Id))
		{
			FSparkFlow::Cue(FSparkFlow::ECue::Remove);
			PartFlash[FMath::Min(Index, MaxParts - 1)] = 1.0f;
		}
		else
		{
			Deny(Part.Kind == ESparkAugmentKind::Limb ? TEXT("BOLTED ON FOR GOOD") : Part.Kind == ESparkAugmentKind::Core ? TEXT("THE CORE STAYS IN") : TEXT("ALWAYS ON"));
		}
	}
	else
	{
		FString Why;
		if (Profile.CanInstall(Part.Id, &Why) && Profile.Install(Part.Id))
		{
			FSparkFlow::Cue(FSparkFlow::ECue::Install);
			PartFlash[FMath::Min(Index, MaxParts - 1)] = 1.0f;
		}
		else
		{
			Deny(Why);
		}
	}
}

void SSparkWorkbench::PressNode(int32 Index)
{
	const TConstArrayView<FSparkNode> Nodes = SparkData::Nodes();
	if (!Nodes.IsValidIndex(Index))
	{
		return;
	}
	FSparkProfile& Profile = FSparkProfile::Get();
	FString Why;
	if (Profile.CanBuy(Nodes[Index].Id, &Why) && Profile.Buy(Nodes[Index].Id))
	{
		FSparkFlow::Cue(FSparkFlow::ECue::Buy);
		NodeFlash[FMath::Min(Index, MaxNodes - 1)] = 1.0f;
		NodeBurn[FMath::Min(Index, MaxNodes - 1)] = 0.0f;
		LumenPulse = 1.0f;
	}
	else
	{
		Deny(Why);
	}
}

void SSparkWorkbench::Press(int32 Kind, int32 Index)
{
	switch (Kind)
	{
	case SparkWb::Item_Tab:
		SetTab(Index, true);
		break;
	case SparkWb::Item_Part:
		PressAugment(Index);
		break;
	case SparkWb::Item_Node:
		PressNode(Index);
		break;
	case SparkWb::Item_Action:
		if (Tab == 0)
		{
			PressAugment(PartSel);
		}
		else
		{
			PressNode(NodeSel);
		}
		break;
	case SparkWb::Item_Back:
		GoBack();
		break;
	case SparkWb::Item_Respec:
		if (Tab != 1)
		{
			break;
		}
		if (FSparkProfile::Get().Nodes.Num() == 0)
		{
			Deny(TEXT("NOTHING IS LIT"));
			break;
		}
		FSparkFlow::Cue(FSparkFlow::ECue::Press);
		bConfirm = true;
		ConfirmClock = 0.0f;
		Select(SparkWb::Item_No, 0, false);
		break;
	case SparkWb::Item_Play:
		FSparkFlow::Cue(FSparkFlow::ECue::Press);
		FSparkFlow::Continue();
		break;
	case SparkWb::Item_Yes:
		FSparkProfile::Get().Respec();
		FSparkFlow::Cue(FSparkFlow::ECue::Remove);
		RespecFlash = 1.0f;
		LumenPulse = 1.0f;
		bConfirm = false;
		Select(SparkWb::Item_Node, NodeSel, false);
		break;
	case SparkWb::Item_No:
		FSparkFlow::Cue(FSparkFlow::ECue::Back);
		bConfirm = false;
		Select(SparkWb::Item_Respec, 0, false);
		break;
	default:
		break;
	}
}

void SSparkWorkbench::GoBack()
{
	if (bConfirm)
	{
		Press(SparkWb::Item_No, 0);
		return;
	}
	FSparkFlow::Back();   // plays its own sound
}

void SSparkWorkbench::WattPreview(int32& OutUsed, int32& OutThen, int32& OutBudget, int32& OutBudgetThen) const
{
	const FSparkProfile& Profile = FSparkProfile::Get();
	OutUsed = Profile.WattsUsed();
	OutBudget = Profile.WattBudget();
	OutThen = OutUsed;
	OutBudgetThen = OutBudget;
	const TConstArrayView<FSparkAugment> Parts = SparkData::Augments();
	if (Tab != 0 || SelKind != SparkWb::Item_Part || !Parts.IsValidIndex(PartSel))
	{
		return;
	}
	const FSparkAugment& Part = Parts[PartSel];
	if (!Profile.Owns(Part.Id))
	{
		return;
	}
	if (Profile.IsInstalled(Part.Id))
	{
		if (Profile.CanRemove(Part.Id))
		{
			OutThen -= Part.Watts;
		}
		return;
	}
	// A core or a plate takes the place of the one that is in (as in FSparkProfile::CanInstall).
	if (Part.Kind == ESparkAugmentKind::Core || Part.Kind == ESparkAugmentKind::Plating)
	{
		for (const FName& Other : Profile.Installed)
		{
			const FSparkAugment* Old = SparkData::FindAugment(Other);
			if (Old && Old->Kind == Part.Kind)
			{
				OutThen -= Old->Watts;
				OutBudgetThen -= Old->Budget;
			}
		}
	}
	OutThen += Part.Watts;
	OutBudgetThen += Part.Budget;
}

void SSparkWorkbench::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SLeafWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	// Slate can tick a widget more than once in an engine frame (a capture draws the UI twice): time moves once.
	static uint64 TickedFrame = 0;
	if (TickedFrame == GFrameCounter)
	{
		return;
	}
	const bool bCameBack = GFrameCounter > TickedFrame + 2;
	TickedFrame = GFrameCounter;
	// Hidden widgets are not ticked: a gap means the screen has just come up again.
	if (!bEverTicked || bCameBack)
	{
		Reopen();
	}
	bEverTicked = true;
	LastTick = InCurrentTime;
	// Engine frame time rather than Slate's wall clock, so fixed-step captures animate at the right speed.
	Advance(FMath::Clamp(static_cast<float>(FApp::GetDeltaTime()), 0.0f, 0.1f));
	Invalidate(EInvalidateWidgetReason::Paint);
}

void SSparkWorkbench::Advance(float DeltaTime)
{
	Clock += DeltaTime;
	OpenClock += DeltaTime;
	TabClock += DeltaTime;
	SelClock += DeltaTime;
	DenyClock += DeltaTime;
	ConfirmClock += DeltaTime;
	for (int32 i = 0; i < MaxParts; ++i)
	{
		PartFlash[i] = FMath::Max(0.0f, PartFlash[i] - DeltaTime * 2.2f);
		SinceSeen[i] += DeltaTime;
	}
	for (int32 i = 0; i < MaxNodes; ++i)
	{
		NodeFlash[i] = FMath::Max(0.0f, NodeFlash[i] - DeltaTime * 1.8f);
		NodeBurn[i] += DeltaTime;
	}
	LumenPulse = FMath::Max(0.0f, LumenPulse - DeltaTime * 2.0f);
	BuildFlash = FMath::Max(0.0f, BuildFlash - DeltaTime * 2.0f);
	RespecFlash = FMath::Max(0.0f, RespecFlash - DeltaTime * 1.4f);

	// Lumen counts to the real number: down when spent, up on a respec.
	const FSparkProfile& Profile = FSparkProfile::Get();
	const float Lumen = static_cast<float>(Profile.Lumen);
	ShownLumen = FMath::Lerp(ShownLumen, Lumen, 1.0f - FMath::Exp(-7.0f * DeltaTime));
	if (FMath::Abs(ShownLumen - Lumen) < 1.0f)
	{
		ShownLumen = Lumen;
	}
	if (Profile.Revision != SeenRevision)
	{
		SeenRevision = Profile.Revision;
		BuildFlash = 1.0f;
	}

	// The stick: one step when pushed, then repeating while held.
	const float Push = FMath::Max(FMath::Abs(StickX), FMath::Abs(StickY));
	if (Push > SparkWb::StickPush)
	{
		StickWait -= DeltaTime;
		if (!bStickHeld || StickWait <= 0.0f)
		{
			StickWait = bStickHeld ? SparkWb::StickRepeat : SparkWb::StickFirst;
			bStickHeld = true;
			bPad = true;
			if (FMath::Abs(StickX) > FMath::Abs(StickY))
			{
				Move(StickX > 0.0f ? 1 : -1, 0);
			}
			else
			{
				Move(0, StickY > 0.0f ? -1 : 1);   // stick up is positive, screen up is negative
			}
		}
	}
	else if (Push < 0.3f)
	{
		bStickHeld = false;
	}

	// -tour: through every part, then every node, and round again. Nothing is pressed.
	if (bTour && !bConfirm)
	{
		TourClock += DeltaTime;
		if (TourClock >= SparkWb::TourPace)
		{
			TourClock -= SparkWb::TourPace;
			const int32 NumParts = SparkData::Augments().Num();
			const int32 NumNodes = SparkData::Nodes().Num();
			if (NumParts + NumNodes > 0)
			{
				TourStep = (TourStep + 1) % (NumParts + NumNodes);
				if (TourStep < NumParts)
				{
					SetTab(0, false);
					Select(SparkWb::Item_Part, TourStep, true);
				}
				else
				{
					SetTab(1, false);
					Select(SparkWb::Item_Node, TourStep - NumParts, true);
				}
			}
		}
	}
}

// ---------------------------------------------------------------------------------------------
// Input

FVector2f SSparkWorkbench::LocalPoint(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	const auto Local = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition());
	return FVector2f(static_cast<float>(Local.X), static_cast<float>(Local.Y));
}

FReply SSparkWorkbench::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Pressed = InKeyEvent.GetKey();
	const bool bRepeat = InKeyEvent.IsRepeat();
	const auto Is = [&Pressed](const FKey& First, const FKey& Second, const FKey& Third) { return Pressed == First || Pressed == Second || Pressed == Third; };

	int32 Dx = 0;
	int32 Dy = 0;
	if (Is(EKeys::Up, EKeys::W, EKeys::Gamepad_DPad_Up)) { Dy = -1; }
	else if (Is(EKeys::Down, EKeys::S, EKeys::Gamepad_DPad_Down)) { Dy = 1; }
	else if (Is(EKeys::Left, EKeys::A, EKeys::Gamepad_DPad_Left)) { Dx = -1; }
	else if (Is(EKeys::Right, EKeys::D, EKeys::Gamepad_DPad_Right)) { Dx = 1; }

	const bool bAccept = Is(EKeys::Enter, EKeys::SpaceBar, EKeys::Gamepad_FaceButton_Bottom);
	const bool bBack = Is(EKeys::Escape, EKeys::Gamepad_FaceButton_Right, EKeys::Gamepad_FaceButton_Right);
	const bool bPrevTab = Is(EKeys::Q, EKeys::Gamepad_LeftShoulder, EKeys::Gamepad_LeftShoulder);
	const bool bNextTab = Is(EKeys::E, EKeys::Tab, EKeys::Gamepad_RightShoulder);
	const bool bPlay = Is(EKeys::P, EKeys::Gamepad_FaceButton_Top, EKeys::Gamepad_FaceButton_Top);
	const bool bRespec = Is(EKeys::R, EKeys::Gamepad_FaceButton_Left, EKeys::Gamepad_FaceButton_Left);
	if (Dx == 0 && Dy == 0 && !bAccept && !bBack && !bPrevTab && !bNextTab && !bPlay && !bRespec)
	{
		return FReply::Unhandled();
	}
	bPad = Pressed.IsGamepadKey();
	if (Dx != 0 || Dy != 0)
	{
		Move(Dx, Dy);
	}
	else if (bRepeat)
	{
		// Only moving repeats.
	}
	else if (bAccept)
	{
		Press(SelKind, SelIndex);
	}
	else if (bBack)
	{
		GoBack();
	}
	else if (bConfirm)
	{
		// The question wants an answer first.
	}
	else if (bPrevTab || bNextTab)
	{
		SetTab(1 - Tab, true);
	}
	else if (bPlay)
	{
		Select(SparkWb::Item_Play, 0, false);
		Press(SparkWb::Item_Play, 0);
	}
	else if (bRespec && Tab == 1)
	{
		Press(SparkWb::Item_Respec, 0);
	}
	return FReply::Handled();
}

FReply SSparkWorkbench::OnAnalogValueChanged(const FGeometry& MyGeometry, const FAnalogInputEvent& InAnalogInputEvent)
{
	const FKey Axis = InAnalogInputEvent.GetKey();
	if (Axis == EKeys::Gamepad_LeftX)
	{
		StickX = InAnalogInputEvent.GetAnalogValue();
		return FReply::Handled();
	}
	if (Axis == EKeys::Gamepad_LeftY)
	{
		StickY = InAnalogInputEvent.GetAnalogValue();
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

FReply SSparkWorkbench::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	// Slate also sends moves for a resting pointer: those must not take the selection back from the keys.
	const auto Travel = MouseEvent.GetCursorDelta();
	if (Travel.X == 0 && Travel.Y == 0)
	{
		return FReply::Unhandled();
	}
	bPad = false;
	const FItem* Hit = ItemAt(LocalPoint(MyGeometry, MouseEvent));
	if (Hit && SparkWb::BandOf(Hit->Kind) >= 0)
	{
		Select(Hit->Kind, Hit->Index, true);
	}
	return FReply::Handled();
}

FReply SSparkWorkbench::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	bPad = false;
	if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		if (const FItem* Hit = ItemAt(LocalPoint(MyGeometry, MouseEvent)))
		{
			// Copies: pressing can change what is selected, and the list is rebuilt by the next paint.
			const int32 Kind = Hit->Kind;
			const int32 Index = Hit->Index;
			if (SparkWb::BandOf(Kind) >= 0)
			{
				Select(Kind, Index, false);
			}
			Press(Kind, Index);
		}
	}
	return FReply::Handled();
}

FReply SSparkWorkbench::OnMouseButtonDoubleClick(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	// The second click of a quick pair arrives here: it is a press like any other.
	return OnMouseButtonDown(MyGeometry, MouseEvent);
}

FReply SSparkWorkbench::OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	bPad = false;
	Step(MouseEvent.GetWheelDelta() > 0.0f ? -1 : 1);
	return FReply::Handled();
}

FCursorReply SSparkWorkbench::OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const
{
	return FCursorReply::Cursor(EMouseCursor::Default);
}

// ---------------------------------------------------------------------------------------------
// Painting

int32 SSparkWorkbench::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	if (!FSlateApplication::IsInitialized() || !FSlateApplication::Get().GetRenderer())
	{
		return LayerId;
	}
	Items.Reset();
	const FVector2f Screen = AllottedGeometry.GetLocalSize();
	const FLayout L = MakeLayout(Screen);
	int32 Layer = LayerId;
	OutDrawElements.PushClip(FSlateClippingZone(AllottedGeometry));
	{
		FPainter P(AllottedGeometry, OutDrawElements, LayerId, BoxBrush, Fonts, Tracking, Glyphs, GlyphScale);
		const float A = Smooth(Phase(OpenClock, 0.0f, 0.35f));
		// A tab comes in with a quick fade; the question dims everything behind it.
		const float Body = A * (0.25f + 0.75f * EaseOut(Phase(TabClock, 0.0f, 0.22f)));
		PaintBackdrop(P, L, A);
		PaintHeader(P, L, A);
		PaintWatts(P, L, A);
		if (Tab == 0)
		{
			PaintAugments(P, L, Body);
			PaintAugmentDetail(P, L, Body);
		}
		else
		{
			PaintFilament(P, L, Body);
			PaintNodeDetail(P, L, Body);
		}
		PaintSummary(P, L, A);
		PaintFooter(P, L, A);
		if (bConfirm)
		{
			PaintConfirm(P, L, A * EaseOut(Phase(ConfirmClock, 0.0f, 0.18f)));
		}
		// The painter flushes its last batch when it goes out of scope, before the clip is popped.
		Layer = P.Layer + 1;
	}
	OutDrawElements.PopClip();
	return Layer;
}

void SSparkWorkbench::PaintBackdrop(FPainter& P, const FLayout& L, float A) const
{
	// The projection: the dark it is thrown on, a ruled edge, and the two rays from the bulb to that edge.
	const FLinearColor Ink = Srgb(SparkWb::InkHex);
	const FLinearColor Cy = Srgb(SparkWb::CyanHex);
	const float Left = L.X0 - 260.0f;
	const float Solid = L.X0 - 20.0f;
	SparkWb::Fade(P, FVector2f(Left, 0.0f), FVector2f(Solid, L.H), Ink, 0.0f, 0.86f * A, false);
	P.Box(FVector2f(Solid, 0.0f), FVector2f(L.W - Solid, L.H), WithAlpha(Ink, 0.86f * A), 0.0f);
	SparkWb::Fade(P, FVector2f(Left, 0.0f), FVector2f(L.W, 150.0f), FLinearColor::Black, 0.5f * A, 0.0f, true);
	SparkWb::Fade(P, FVector2f(Left, L.H - 150.0f), FVector2f(L.W, L.H), FLinearColor::Black, 0.0f, 0.5f * A, true);

	const float RulerX = L.X0 - SparkWb::RulerOut;
	const float Top = 44.0f;
	const float Bottom = L.H - 44.0f;
	const FVector2f Bulb(L.W * SparkWb::RobotX + 34.0f, L.H * SparkWb::RobotY - SparkWb::BulbUp);
	const float Grow = EaseOut(Phase(OpenClock, 0.0f, 0.5f));
	{
		// The beam itself: faint, brightest at the bulb.
		const FVector2f Beam[3] = { Bulb, FVector2f(RulerX, FMath::Lerp(Bulb.Y, Top, Grow)), FVector2f(RulerX, FMath::Lerp(Bulb.Y, Bottom, Grow)) };
		const FLinearColor BeamColors[3] = { WithAlpha(Cy, 0.09f * A), WithAlpha(Cy, 0.02f * A), WithAlpha(Cy, 0.02f * A) };
		P.Poly(Beam, BeamColors, 3);
	}
	P.Line(Bulb, FVector2f(RulerX, FMath::Lerp(Bulb.Y, Top, Grow)), 1.0f, WithAlpha(Cy, 0.0f), WithAlpha(Cy, 0.16f * A));
	P.Line(Bulb, FVector2f(RulerX, FMath::Lerp(Bulb.Y, Bottom, Grow)), 1.0f, WithAlpha(Cy, 0.0f), WithAlpha(Cy, 0.16f * A));
	P.Line(FVector2f(RulerX, FMath::Lerp(Bulb.Y, Top, Grow)), FVector2f(RulerX, FMath::Lerp(Bulb.Y, Bottom, Grow)), 1.0f, WithAlpha(Cy, 0.34f * A), WithAlpha(Cy, 0.34f * A));
	for (int32 i = 0; i <= 20; ++i)
	{
		const float Y = Top + (Bottom - Top) * i / 20.0f;
		const bool bBig = (i % 5) == 0;
		P.Line(FVector2f(RulerX, Y), FVector2f(RulerX + (bBig ? 10.0f : 5.0f), Y), 1.0f, WithAlpha(Cy, (bBig ? 0.6f : 0.3f) * A * Grow), WithAlpha(Cy, 0.0f));
	}
	P.Glow(FVector2f(L.X0 + 240.0f, 120.0f), 520.0f, 200.0f, Cy, 0.05f * A);
}

void SSparkWorkbench::PaintHeader(FPainter& P, const FLayout& L, float A) const
{
	const FLinearColor Cy = Srgb(SparkWb::CyanHex);
	const FLinearColor Lt = Mix(Cy, FLinearColor::White, 0.45f);
	const FLinearColor Gold = Srgb(SparkWb::GoldHex);

	const FVector2f Mark(L.X0 + 6.0f, SparkWb::KickerY);
	P.Glow(Mark, 14.0f, Cy, 0.8f * A);
	P.Spark(Mark, 7.0f, White(A), Clock * 0.35f);
	P.Text(TEXT("WORKBENCH"), Font_Kicker, L.X0 + 24.0f, SparkWb::KickerY + 0.5f * CapHeight(10.0f), WithAlpha(Lt, A));

	// How far along each tab is, and whether it has news: a part not looked at yet, a node that can be lit now.
	const FSparkProfile& Profile = FSparkProfile::Get();
	int32 Have[2] = { 0, Profile.Nodes.Num() };
	int32 Total[2] = { SparkData::Augments().Num(), SparkData::Nodes().Num() };
	bool bNews[2] = { false, false };
	for (const FSparkAugment& Part : SparkData::Augments())
	{
		Have[0] += Profile.Owns(Part.Id) ? 1 : 0;
		bNews[0] |= Profile.Unseen.Contains(Part.Id);
	}
	for (const FSparkNode& Node : SparkData::Nodes())
	{
		bNews[1] |= Profile.CanBuy(Node.Id);
	}

	// The two tabs, and the keys that flip them.
	float X = L.X0;
	for (int32 i = 0; i < 2; ++i)
	{
		const FString Title = i == 0 ? TEXT("AUGMENTS") : TEXT("FILAMENT");
		const bool bOn = Tab == i;
		const bool bHot = SelKind == SparkWb::Item_Tab && SelIndex == i;
		const float Width = P.Text(Title, Font_Tab, X, SparkWb::TabBaseline, White((bOn ? 1.0f : bHot ? 0.75f : 0.38f) * A));
		P.Text(FString::Printf(TEXT("%d / %d"), Have[i], Total[i]), Font_Tiny, X + Width, SparkWb::TabBaseline - 34.0f, White((bOn ? 0.6f : 0.34f) * A), 1.0f);
		if (bNews[i])
		{
			// Amber for a new part, gold for lumen that can be spent.
			const FLinearColor News = Srgb(i == 0 ? SparkWb::AmberHex : SparkWb::GoldHex);
			const float Beat = 0.5f + 0.5f * FMath::Sin(Clock * 5.0f);
			const FVector2f Dot(X - 12.0f, SparkWb::TabBaseline - 0.5f * CapHeight(22.0f));
			P.Glow(Dot, 12.0f + 6.0f * Beat, News, (0.6f + 0.4f * Beat) * A);
			P.Diamond(Dot, 3.5f, WithAlpha(Mix(News, FLinearColor::White, 0.5f), A), true);
		}
		if (bOn)
		{
			const float Draw = EaseOut(Phase(FMath::Min(TabClock, OpenClock), 0.0f, 0.25f));
			P.Glow(FVector2f(X + 0.5f * Width, SparkWb::TabLineY), Width * 0.7f, 26.0f, Cy, (bHot ? 0.8f : 0.5f) * A);
			P.Line(FVector2f(X, SparkWb::TabLineY), FVector2f(X + Width * Draw, SparkWb::TabLineY), 2.0f, WithAlpha(Lt, A), WithAlpha(Lt, A));
			P.Diamond(FVector2f(X + Width * Draw, SparkWb::TabLineY), 3.0f, White(A), true);
		}
		else
		{
			P.Line(FVector2f(X, SparkWb::TabLineY), FVector2f(X + Width, SparkWb::TabLineY), 1.0f, White((bHot ? 0.5f : 0.16f) * A), White((bHot ? 0.5f : 0.16f) * A));
		}
		AddItem(SparkWb::Item_Tab, i, FVector2f(X - 12.0f, 84.0f), FVector2f(X + Width + 12.0f, 148.0f), FVector2f(X + 0.5f * Width, 112.0f));
		X += Width + 54.0f;
	}
	{
		const FString Prev = bPad ? TEXT("LB") : TEXT("Q");
		const FString Next = bPad ? TEXT("RB") : TEXT("E");
		Key(P, Prev, X - 14.0f, 112.0f, false, 0.8f * A);
		Key(P, Next, X - 14.0f + KeyWidth(P, Prev, false) + 6.0f, 112.0f, false, 0.8f * A);
	}

	// Lumen, top right: counts down as it is spent.
	{
		const FString Number = FString::FromInt(FMath::Max(FMath::RoundToInt(ShownLumen), 0));
		const bool bMoving = FMath::Abs(ShownLumen - static_cast<float>(Profile.Lumen)) >= 1.0f;
		const float Width = P.Measure(Number, Font_Count);
		const FVector2f Icon(L.X1 - Width - 24.0f, 100.0f);
		P.Glow(FVector2f(L.X1 - 70.0f, 104.0f), 190.0f, 80.0f, Gold, 0.10f * LumenPulse * A);
		P.Text(Number, Font_Count, L.X1, 112.0f - 3.0f * LumenPulse, WithAlpha(Mix(Gold, FLinearColor::White, bMoving ? 0.9f : 0.55f), A), 1.0f);
		P.Glow(Icon, 24.0f + 16.0f * LumenPulse, Gold, (0.55f + 0.45f * LumenPulse) * A);
		P.Spark(Icon, 11.0f + 4.0f * LumenPulse, WithAlpha(Mix(Gold, FLinearColor::White, 0.7f), A), LumenPulse * 1.5f);
		P.Line(FVector2f(L.X1 - 168.0f, 130.0f), FVector2f(L.X1, 130.0f), 1.0f, White(0.05f * A), White(0.2f * A));
		P.Text(TEXT("LUMEN"), Font_Label, L.X1, 149.0f, White(0.46f * A), 1.0f);
	}
}

void SSparkWorkbench::PaintWatts(FPainter& P, const FLayout& L, float A) const
{
	// Cells: solid = drawn now and after; pulsing = what the selected part would take (red past the
	// budget); hollow and pulsing = what removing it would give back.
	const FLinearColor Cy = Srgb(SparkWb::CyanHex);
	const FLinearColor Lt = Mix(Cy, FLinearColor::White, 0.45f);
	const FLinearColor Red = Srgb(SparkWb::RedHex);
	int32 Used = 0;
	int32 Then = 0;
	int32 Budget = 0;
	int32 BudgetThen = 0;
	WattPreview(Used, Then, Budget, BudgetThen);
	const float Y = SparkWb::WattY;
	const float X0 = L.X0 + 96.0f;
	const float Pulse = 0.5f + 0.5f * FMath::Sin(Clock * 7.0f);
	P.Text(TEXT("WATTS"), Font_Label, L.X0, Y + 0.5f * CapHeight(8.0f), White(0.6f * A));
	const int32 Cells = FMath::Clamp(FMath::Max(FMath::Max(Budget, BudgetThen), FMath::Max(Then, Used)), 0, 18);
	for (int32 i = 0; i < Cells; ++i)
	{
		const FVector2f At(X0 + i * SparkWb::WattPitch, Y);
		const bool bNow = i < Used;
		const bool bThen = i < Then;
		const bool bOver = i >= BudgetThen;
		if (bNow && bThen)
		{
			P.Glow(At, 16.0f + 12.0f * BuildFlash, bOver ? Red : Cy, FMath::Min(0.5f + 0.5f * BuildFlash, 1.0f) * A);
			P.Cell(At, 10.5f, 7.5f, -3.5f, WithAlpha(bOver ? Mix(Red, FLinearColor::White, 0.2f) : Mix(Cy, FLinearColor::White, 0.75f + 0.25f * BuildFlash), 0.97f * A));
		}
		else if (bThen)
		{
			const FLinearColor& Tint = bOver ? Red : Cy;
			P.Glow(At, 14.0f + 8.0f * Pulse, Tint, (0.35f + 0.5f * Pulse) * A);
			P.Cell(At, 10.5f, 7.5f, -3.5f, WithAlpha(Mix(Tint, FLinearColor::White, bOver ? 0.15f : 0.5f), (0.35f + 0.6f * Pulse) * A));
			P.CellOutline(At, 10.5f, 7.5f, -3.5f, WithAlpha(Mix(Tint, FLinearColor::White, 0.5f), A));
		}
		else if (bNow)
		{
			P.Cell(At, 10.5f, 7.5f, -3.5f, White((0.12f + 0.3f * Pulse) * A));
			P.CellOutline(At, 10.5f, 7.5f, -3.5f, White((0.5f + 0.4f * Pulse) * A));
		}
		else if (i >= Budget)
		{
			P.CellOutline(At, 10.5f, 7.5f, -3.5f, WithAlpha(Lt, (0.4f + 0.5f * Pulse) * A));   // a bigger core would add these
		}
		else
		{
			P.CellOutline(At, 10.5f, 7.5f, -3.5f, bOver ? WithAlpha(Red, 0.5f * A) : White(0.26f * A));
		}
	}
	float X = X0 + Cells * SparkWb::WattPitch + 6.0f;
	const float Baseline = Y + 0.5f * CapHeight(22.0f);
	X += P.Text(FString::FromInt(Used), Font_Timer, X, Baseline, White(0.96f * A)) + 6.0f;
	X += P.Text(FString::Printf(TEXT("/ %d"), Budget), Font_CountTotal, X, Baseline, White(0.5f * A)) + 22.0f;
	if (Then != Used || BudgetThen != Budget)
	{
		const bool bOver = Then > BudgetThen;
		const FLinearColor Tint = bOver ? Mix(Red, FLinearColor::White, 0.3f) : Lt;
		FString Message;
		if (bOver)
		{
			Message = FString::Printf(TEXT("OVER BY %d"), Then - BudgetThen);
		}
		else if (BudgetThen != Budget || Then > Used)
		{
			Message = FString::Printf(TEXT("%d / %d AFTER"), Then, BudgetThen);
		}
		else
		{
			Message = FString::Printf(TEXT("FREES %d"), Used - Then);
		}
		P.Diamond(FVector2f(X, Y), 3.0f, WithAlpha(Tint, A), true);
		P.Text(Message, Font_Label, X + 14.0f, Y + 0.5f * CapHeight(8.0f), WithAlpha(Tint, A));
	}
	P.Line(FVector2f(L.X0, SparkWb::HeaderLineY), FVector2f(L.X1, SparkWb::HeaderLineY), 1.0f, White(0.22f * A), White(0.04f * A));
}

void SSparkWorkbench::PaintAugments(FPainter& P, const FLayout& L, float A) const
{
	const FSparkProfile& Profile = FSparkProfile::Get();
	const TConstArrayView<FSparkAugment> Parts = SparkData::Augments();
	const FLinearColor Ink = Srgb(SparkWb::InkHex);
	const FLinearColor Cy = Srgb(SparkWb::CyanHex);
	const FLinearColor Lt = Mix(Cy, FLinearColor::White, 0.45f);
	const FLinearColor Amber = Srgb(SparkWb::AmberHex);
	const float Since = FMath::Min(OpenClock, TabClock);
	const float Radius = SparkWb::SocketRadius;

	// One row per kind: its name, how many of it have been found, a hairline.
	for (int32 k = 0; k < static_cast<int32>(ESparkAugmentKind::Count); ++k)
	{
		const float Top = SparkWb::BodyTop + k * SparkWb::RowPitch;
		const float Ak = A * EaseOut(Phase(Since, 0.05f + k * 0.04f, 0.35f));
		int32 Total = 0;
		int32 Have = 0;
		for (const FSparkAugment& Part : Parts)
		{
			if (static_cast<int32>(Part.Kind) == k)
			{
				++Total;
				Have += Profile.Owns(Part.Id) ? 1 : 0;
			}
		}
		P.Text(SparkData::KindName(static_cast<ESparkAugmentKind>(k)), Font_Label, L.X0, Top + 14.0f, WithAlpha(Lt, 0.85f * Ak));
		P.Text(FString::Printf(TEXT("%d / %d"), Have, Total), Font_Tiny, L.X0 + 520.0f, Top + 14.0f, White(0.4f * Ak), 1.0f);
		P.Line(FVector2f(L.X0, Top + 22.0f), FVector2f(L.X0 + 520.0f, Top + 22.0f), 1.0f, White(0.2f * Ak), White(0.03f * Ak));
	}

	for (int32 Index = 0; Index < Parts.Num(); ++Index)
	{
		const FSparkAugment& Part = Parts[Index];
		const FVector2f At = SocketAt(L, Index);
		const float Ak = A * EaseOut(Phase(Since, 0.05f + static_cast<int32>(Part.Kind) * 0.04f + 0.015f * Index, 0.35f));
		const bool bOwn = Profile.Owns(Part.Id);
		const bool bOn = Profile.IsInstalled(Part.Id);
		const bool bShown = PartSel == Index;                               // the detail column shows it
		const bool bSel = bShown && SelKind == SparkWb::Item_Part;          // and the selection is on it
		const float Flash = Index < MaxParts ? PartFlash[Index] : 0.0f;
		const float Breath = 0.5f + 0.5f * FMath::Sin(Clock * 2.1f + Index);
		AddItem(SparkWb::Item_Part, Index, At - FVector2f(0.5f * SparkWb::SocketPitch, 38.0f), At + FVector2f(0.5f * SparkWb::SocketPitch, 62.0f), At);

		if (bShown)
		{
			// The bracket: four arcs turning slowly.
			P.Glow(At, 60.0f, Cy, (bOn ? 0.5f : 0.3f) * (bSel ? 1.0f : 0.5f) * Ak);
			const float Turn = Clock * 0.08f;
			const float Snap = 10.0f * (1.0f - EaseOut(Phase(SelClock, 0.0f, 0.18f)));
			for (int32 j = 0; j < 4; ++j)
			{
				P.Ring(At, Radius + 9.0f + Snap, 1.5f, WithAlpha(Lt, (bSel ? 1.0f : 0.4f) * Ak), Turn + j * 0.25f + 0.03f, Turn + j * 0.25f + 0.16f);
			}
		}
		if (bOn)
		{
			P.Glow(At, 40.0f + 4.0f * Breath + 30.0f * Flash, Cy, FMath::Min(0.42f + 0.08f * Breath + 0.5f * Flash, 1.0f) * Ak);
			P.Disc(At, Radius, WithAlpha(Mix(Ink, Cy, 0.16f + 0.5f * Flash), 0.9f * Ak));
			P.Ring(At, Radius, 1.5f, WithAlpha(Lt, Ak));
		}
		else if (bOwn)
		{
			P.Disc(At, Radius, WithAlpha(Ink, 0.6f * Ak));
			P.Ring(At, Radius, 1.0f, White(0.42f * Ak));
		}
		else
		{
			// Not found: a dashed outline around the shadow of the thing.
			for (int32 j = 0; j < 12; ++j)
			{
				P.Ring(At, Radius, 1.0f, White(0.2f * Ak), j / 12.0f, j / 12.0f + 0.045f);
			}
		}
		SparkWb::PartDrawing(P, Part.Id, At, 15.0f, bOn ? 1.6f : 1.3f,
			bOn ? WithAlpha(Mix(Cy, FLinearColor::White, 0.82f), Ak) : White((bOwn ? 0.62f : 0.13f) * Ak));
		if (Flash > 0.0f)
		{
			// Bolted on, or pulled off: a ring leaves the socket.
			P.Ring(At, Radius + 34.0f * EaseOut(1.0f - Flash), 1.5f, White(0.9f * Flash * Ak));
		}
		// Its watts, as pips at the socket's shoulder.
		if (bOwn)
		{
			for (int32 j = 0; j < Part.Watts; ++j)
			{
				P.Cell(At + FVector2f(Radius + 10.0f, -17.0f + j * 7.5f), 5.5f, 2.4f, -1.4f, bOn ? WithAlpha(Mix(Cy, FLinearColor::White, 0.6f), 0.95f * Ak) : White(0.45f * Ak));
			}
		}
		// Its name, a word per line; "???" until it is found.
		{
			const float NameAlpha = (bSel ? 1.0f : bOn ? 0.85f : bOwn ? 0.55f : 0.3f) * Ak;
			if (bOwn)
			{
				TArray<FString> Words;
				FString(Part.Name).ParseIntoArray(Words, TEXT(" "), true);
				for (int32 j = 0; j < Words.Num(); ++j)
				{
					P.Text(Words[j], Font_Tiny, At.X, At.Y + Radius + 19.0f + j * 13.0f, White(NameAlpha), 0.5f);
				}
			}
			else
			{
				P.Text(TEXT("???"), Font_Tiny, At.X, At.Y + Radius + 19.0f, White(NameAlpha), 0.5f);
			}
		}
		// NEW, until it has been looked at; then the mark lingers and fades.
		{
			const bool bNew = Profile.Unseen.Contains(Part.Id);
			const float Mark = bNew ? 1.0f : (Index < MaxParts && bWasNew[Index]) ? 1.0f - Phase(SinceSeen[Index], 1.2f, 0.6f) : 0.0f;
			if (Mark > 0.002f)
			{
				const float Beat = 0.5f + 0.5f * FMath::Sin(Clock * 6.0f);
				const FVector2f Corner = At + FVector2f(-Radius + 2.0f, -Radius + 2.0f);
				const float Width = P.Measure(TEXT("NEW"), Font_Tiny) + 10.0f;
				P.Glow(Corner, 16.0f + 6.0f * Beat, Amber, 0.8f * Mark * Ak);
				P.Box(FVector2f(Corner.X - 0.5f * Width, Corner.Y - 8.0f), FVector2f(Width, 15.0f), WithAlpha(Mix(Amber, FLinearColor::White, 0.15f), Mark * Ak), 3.0f);
				P.Text(TEXT("NEW"), Font_Tiny, Corner.X, Corner.Y - 0.5f + 0.5f * CapHeight(7.5f), WithAlpha(Ink, Mark * Ak), 0.5f);
			}
		}
	}

	// The callout: from the part the detail column shows to where it sits on the robot.
	if (Parts.IsValidIndex(PartSel) && Profile.Owns(Parts[PartSel].Id))
	{
		const FSparkAugment& Part = Parts[PartSel];
		const bool bOn = Profile.IsInstalled(Part.Id);
		const int32 Kind = FMath::Clamp(static_cast<int32>(Part.Kind), 0, 4);
		const float Flash = PartSel < MaxParts ? PartFlash[PartSel] : 0.0f;
		const FVector2f At = SocketAt(L, PartSel);
		// It runs along the row's own rail, clear of the sockets beside it.
		const float RailY = SparkWb::BodyTop + Kind * SparkWb::RowPitch + 22.0f;
		const FVector2f Start(At.X, RailY);
		const FVector2f Elbow(L.X0 - SparkWb::RulerOut, RailY);
		const FVector2f End(L.W * SparkWb::RobotX + SparkWb::KindAnchor[Kind][0], L.H * SparkWb::RobotY + SparkWb::KindAnchor[Kind][1]);
		const float Grow = EaseOut(Phase(SelClock, 0.0f, 0.32f));
		const float Al = FMath::Min((bOn ? 0.9f : 0.45f) + Flash, 1.0f) * A;
		const FLinearColor Wire = WithAlpha(Mix(Lt, FLinearColor::White, Flash), Al);
		const FVector2f Mid = Start + (Elbow - Start) * FMath::Min(Grow * 2.0f, 1.0f);
		P.Line(Start, Mid, 1.0f, Wire, Wire);
		P.Diamond(Start, 3.0f, White(Al), true);
		if (Grow > 0.5f)
		{
			const FVector2f Tip = Elbow + (End - Elbow) * (Grow * 2.0f - 1.0f);
			P.Line(Elbow, Tip, 1.0f, Wire, WithAlpha(Wire, 0.8f * Al));
			P.Diamond(Elbow, 3.0f, White(Al), true);
		}
		const float Landed = Phase(Grow, 0.9f, 0.1f);
		P.Glow(End, 22.0f + 40.0f * Flash, Cy, FMath::Min(0.7f + Flash, 1.0f) * Al * Landed);
		P.Ring(End, 7.0f + 3.0f * FMath::Sin(Clock * 4.0f), 1.2f, WithAlpha(Lt, Al * Landed));
		P.Disc(End, 2.0f, White(Al * Landed));
		if (Flash > 0.0f)
		{
			P.Ring(End, 10.0f + 60.0f * EaseOut(1.0f - Flash), 1.5f, White(Flash * A));
		}
	}
}

void SSparkWorkbench::PaintStage(FPainter& P, const FVector2f& C, const FLinearColor& Color, float A, bool bLit) const
{
	// Where the selected thing is held up to look at: rings, ticks, two arcs going round.
	const FLinearColor Tint = WithAlpha(Mix(Color, FLinearColor::White, 0.4f), 0.9f * A);
	const float Turn = Clock * 0.03f;
	P.Glow(C, 130.0f, Color, (bLit ? 0.3f : 0.1f) * A);
	P.Ring(C, 74.0f, 1.0f, White(0.22f * A));
	P.Ring(C, 88.0f, 1.0f, White(0.08f * A));
	P.Ring(C, 81.0f, 1.5f, Tint, Turn, Turn + 0.14f);
	P.Ring(C, 81.0f, 1.5f, Tint, Turn + 0.5f, Turn + 0.64f);
	for (int32 j = 0; j < 24; ++j)
	{
		const float Angle = j / 24.0f * 2.0f * PI;
		const FVector2f Dir(FMath::Cos(Angle), FMath::Sin(Angle));
		P.Line(C + Dir * ((j % 6) == 0 ? 92.0f : 95.0f), C + Dir * 100.0f, 1.0f, White(0.3f * A), White(0.3f * A));
	}
}

void SSparkWorkbench::PaintAction(FPainter& P, const FLayout& L, const FString& Label, int32 State, float A, int32 Cost, const TCHAR* Advice) const
{
	// The one thing Enter does to the selection. State: 0 nothing to do (a plain line of text),
	// 1 it can be pressed, 2 it cannot (red, with the reason; it shakes when pressed anyway).
	const FLinearColor Ink = Srgb(SparkWb::InkHex);
	const FLinearColor Cy = Srgb(SparkWb::CyanHex);
	const FLinearColor Lt = Mix(Cy, FLinearColor::White, 0.45f);
	const FLinearColor Red = Srgb(SparkWb::RedHex);
	const FLinearColor Gold = Srgb(SparkWb::GoldHex);
	const float X = L.XD;
	const float Y = SparkWb::BodyBottom - 58.0f;
	const float W = L.DetailW;
	const float H = SparkWb::ActionHeight;
	const float Refused = FMath::Exp(-5.0f * DenyClock);
	if (State == 0)
	{
		P.Line(FVector2f(X, Y), FVector2f(X + W, Y), 1.0f, White(0.2f * A), White(0.03f * A));
		P.Text(Label, Font_Prompt, X, Y + 30.0f, WithAlpha(Mix(FLinearColor::White, Red, 0.6f * Refused), (0.5f + 0.5f * Refused) * A));
		return;
	}
	const bool bNo = State == 2;
	const float Shake = bNo ? FMath::Sin(DenyClock * 70.0f) * 7.0f * FMath::Exp(-9.0f * DenyClock) : 0.0f;
	const float Flash = bNo ? Refused : 0.0f;
	const FLinearColor& Tint = bNo ? Red : Cy;
	const float Pulse = 0.5f + 0.5f * FMath::Sin(Clock * 3.2f);
	const float CenterY = Y + 0.5f * H;
	P.Glow(FVector2f(X + 0.5f * W + Shake, CenterY), W * 0.62f, 60.0f, Tint, (bNo ? 0.2f + 0.5f * Flash : 0.2f + 0.1f * Pulse) * A);
	P.Box(FVector2f(X + Shake, Y), FVector2f(W, H), WithAlpha(Mix(Ink, Tint, bNo ? 0.2f + 0.3f * Flash : 0.18f), 0.92f * A), 4.0f,
		WithAlpha(Mix(Tint, FLinearColor::White, 0.4f), (bNo ? 0.9f : 0.75f + 0.25f * Pulse) * A), 1.5f);
	if (!bNo)
	{
		const FString KeyLabel = bPad ? TEXT("A") : TEXT("ENTER");
		Key(P, KeyLabel, X + 16.0f, CenterY, bPad, A);
		P.Text(Label, Font_Notice, X + 32.0f + KeyWidth(P, KeyLabel, bPad), CenterY + 0.5f * CapHeight(12.0f), White(A));
		if (Cost > 0)
		{
			const float Width = P.Text(FString::FromInt(Cost), Font_Timer, X + W - 18.0f, CenterY + 0.5f * CapHeight(22.0f), WithAlpha(Mix(Gold, FLinearColor::White, 0.55f), A), 1.0f);
			const FVector2f Icon(X + W - 34.0f - Width, CenterY);
			P.Glow(Icon, 18.0f, Gold, 0.6f * A);
			P.Spark(Icon, 8.0f, WithAlpha(Mix(Gold, FLinearColor::White, 0.7f), A));
		}
		else
		{
			SparkWb::Chevrons(P, X + W - 28.0f, CenterY, Lt, A, 4.0f * Pulse);
		}
	}
	else
	{
		P.Diamond(FVector2f(X + 24.0f + Shake, CenterY), 5.0f, WithAlpha(Mix(Red, FLinearColor::White, 0.5f), A), false, 1.5f);
		P.Text(Label, Font_Notice, X + 44.0f + Shake, CenterY + 0.5f * CapHeight(12.0f), WithAlpha(Mix(Red, FLinearColor::White, 0.55f), A));
	}
	if (Advice)
	{
		P.Text(Advice, Font_Small, X, Y - 16.0f, White(0.55f * A));
	}
	AddItem(SparkWb::Item_Action, 0, FVector2f(X, Y), FVector2f(X + W, Y + H), FVector2f(X + 0.5f * W, CenterY));
}

void SSparkWorkbench::PaintAugmentDetail(FPainter& P, const FLayout& L, float Alpha) const
{
	const FSparkProfile& Profile = FSparkProfile::Get();
	const TConstArrayView<FSparkAugment> Parts = SparkData::Augments();
	const TConstArrayView<FSparkLevelInfo> Levels = SparkData::Levels();
	if (!Parts.IsValidIndex(PartSel))
	{
		return;
	}
	const FSparkAugment& Part = Parts[PartSel];
	const FLinearColor Cy = Srgb(SparkWb::CyanHex);
	const FLinearColor Lt = Mix(Cy, FLinearColor::White, 0.45f);
	const FLinearColor Gold = Srgb(SparkWb::GoldHex);
	const bool bOwn = Profile.Owns(Part.Id);
	const bool bOn = Profile.IsInstalled(Part.Id);
	const float Flash = PartSel < MaxParts ? PartFlash[PartSel] : 0.0f;
	// A new selection flickers in.
	const float Arrive = EaseOut(Phase(SelClock, 0.0f, 0.2f));
	const float A = Alpha * (0.3f + 0.7f * Arrive);
	const FString Where = Levels.IsValidIndex(Part.Level - 1) ? FString(Levels[Part.Level - 1].Name) : FString(TEXT("WITH YOU FROM THE START"));

	// The stage, and three readouts beside it.
	const FVector2f C(L.XD + 104.0f, SparkWb::BodyTop + 112.0f);
	PaintStage(P, C, Cy, A, bOn);
	if (!bOwn)
	{
		for (int32 j = -1; j <= 1; ++j)
		{
			P.Text(TEXT("?"), Font_Name, C.X + j * 30.0f, C.Y + 0.5f * CapHeight(27.0f), White(0.5f * A), 0.5f);
		}
	}
	SparkWb::PartDrawing(P, Part.Id, C, 44.0f + 6.0f * Flash, bOn ? 2.2f : 1.8f, bOn ? WithAlpha(Mix(Cy, FLinearColor::White, 0.85f), A) : White((bOwn ? 0.7f : 0.08f) * A));
	if (Flash > 0.0f)
	{
		P.Glow(C, 150.0f, Cy, 0.6f * Flash * A);
		P.Ring(C, 74.0f + 50.0f * EaseOut(1.0f - Flash), 1.5f, White(Flash * A));
	}
	const float RX = L.XD + 236.0f;
	const float RY = SparkWb::BodyTop;
	P.Text(TEXT("STATUS"), Font_Label, RX, RY + 50.0f, White(0.46f * A));
	P.Text(!bOwn ? TEXT("NOT FOUND") : bOn ? TEXT("INSTALLED") : TEXT("ON THE BENCH"), Font_Prompt, RX, RY + 69.0f,
		!bOwn ? White(0.5f * A) : WithAlpha(bOn ? Lt : Mix(Gold, FLinearColor::White, 0.3f), A));
	if (bOwn)
	{
		// (A part that is not found yet says where it is once, below, and nothing else.)
		P.Text(TEXT("FOUND IN"), Font_Label, RX, RY + 108.0f, White(0.46f * A));
		P.Text(Where, Font_Prompt, RX, RY + 127.0f, White(0.9f * A));
		P.Text(TEXT("DRAW"), Font_Label, RX, RY + 166.0f, White(0.46f * A));
		if (Part.Kind == ESparkAugmentKind::Core)
		{
			P.Text(FString::Printf(TEXT("POWERS %d WATTS"), Part.Budget), Font_Prompt, RX, RY + 185.0f, WithAlpha(Lt, A));
		}
		else if (Part.Watts <= 0)
		{
			P.Text(TEXT("NONE"), Font_Prompt, RX, RY + 185.0f, White(0.9f * A));
		}
		else
		{
			for (int32 j = 0; j < Part.Watts; ++j)
			{
				P.Cell(FVector2f(RX + 9.0f + j * 24.0f, RY + 181.0f), 8.5f, 6.0f, -2.8f, WithAlpha(Mix(Cy, FLinearColor::White, 0.7f), A));
			}
			P.Text(FString::Printf(TEXT("%d WATT%s"), Part.Watts, Part.Watts == 1 ? TEXT("") : TEXT("S")), Font_Prompt, RX + Part.Watts * 24.0f + 10.0f, RY + 185.0f, White(0.9f * A));
		}
	}

	// Its kind, its name, its two lines.
	float Y = SparkWb::BodyTop + 270.0f;
	P.Text(SparkData::KindName(Part.Kind), Font_Kicker, L.XD, Y, WithAlpha(Lt, A));
	Y += 46.0f;
	P.Text(bOwn ? Part.Name : TEXT("? ? ?"), Font_Name, L.XD, Y, White((bOwn ? 1.0f : 0.6f) * A), 0.0f, 5.0f * (1.0f - Arrive));
	Y += 22.0f;
	P.Line(FVector2f(L.XD, Y), FVector2f(L.XD + L.DetailW * Arrive, Y), 1.0f, WithAlpha(Lt, 0.9f * A), WithAlpha(Lt, 0.0f));
	P.Diamond(FVector2f(L.XD, Y), 3.0f, White(A), true);
	Y += 44.0f;
	if (bOwn)
	{
		TArray<FString> Lines;
		SparkWb::WrapText(P, Part.Line, Font_Body, L.DetailW, Lines);
		for (const FString& Line : Lines)
		{
			P.Text(Line, Font_Body, L.XD, Y, White(0.95f * A));
			Y += 29.0f;
		}
		Y += 10.0f;
		Lines.Reset();
		SparkWb::WrapText(P, Part.Detail, Font_Small, L.DetailW, Lines);
		for (const FString& Line : Lines)
		{
			P.Text(Line, Font_Small, L.XD, Y, White(0.62f * A));
			Y += 22.0f;
		}
	}
	else
	{
		P.Text(FString::Printf(TEXT("FOUND IN %s"), *Where), Font_Notice, L.XD, Y, White(0.7f * A));
	}

	// What Enter does.
	if (!bOwn)
	{
		PaintAction(P, L, FString(), 0, Alpha, 0, nullptr);
	}
	else if (bOn)
	{
		if (Profile.CanRemove(Part.Id))
		{
			PaintAction(P, L, TEXT("REMOVE"), 1, Alpha, 0, nullptr);
		}
		else
		{
			PaintAction(P, L, Part.Kind == ESparkAugmentKind::Limb ? TEXT("BOLTED ON FOR GOOD") : Part.Kind == ESparkAugmentKind::Core ? TEXT("THE CORE STAYS IN") : TEXT("ALWAYS ON"), 0, Alpha, 0, nullptr);
		}
	}
	else
	{
		FString Why;
		if (Profile.CanInstall(Part.Id, &Why))
		{
			// A core or a plate goes in where the old one was.
			const FSparkAugment* Old = nullptr;
			if (Part.Kind == ESparkAugmentKind::Core || Part.Kind == ESparkAugmentKind::Plating)
			{
				for (const FName& Other : Profile.Installed)
				{
					const FSparkAugment* Candidate = SparkData::FindAugment(Other);
					if (Candidate && Candidate->Kind == Part.Kind)
					{
						Old = Candidate;
					}
				}
			}
			PaintAction(P, L, Old ? FString::Printf(TEXT("SWAP FOR %s"), Old->Name) : FString(TEXT("INSTALL")), 1, Alpha, 0, nullptr);
		}
		else
		{
			PaintAction(P, L, Why, 2, Alpha, 0, TEXT("Pull something else off, or find a bigger core."));
		}
	}
}

void SSparkWorkbench::PaintFilament(FPainter& P, const FLayout& L, float A) const
{
	const FSparkProfile& Profile = FSparkProfile::Get();
	const TConstArrayView<FSparkNode> Nodes = SparkData::Nodes();
	const FLinearColor Ink = Srgb(SparkWb::InkHex);
	const FLinearColor Cy = Srgb(SparkWb::CyanHex);
	const FLinearColor Lt = Mix(Cy, FLinearColor::White, 0.45f);
	const FLinearColor Gold = Srgb(SparkWb::GoldHex);
	const float Since = FMath::Min(OpenClock, TabClock);
	const FVector2f Core(L.X0 + SparkWb::BranchLeft + SparkWb::BranchPitch, SparkWb::CoreY);

	// Which node sits where: three wires of six.
	int32 NodeAt[3][6];
	int32 Lit[3] = { 0, 0, 0 };
	for (int32 b = 0; b < 3; ++b)
	{
		for (int32 t = 0; t < 6; ++t)
		{
			NodeAt[b][t] = INDEX_NONE;
		}
	}
	for (int32 Index = 0; Index < Nodes.Num(); ++Index)
	{
		const FSparkNode& Node = Nodes[Index];
		if (Node.Branch >= 0 && Node.Branch < 3 && Node.Tier >= 0 && Node.Tier < 6)
		{
			NodeAt[Node.Branch][Node.Tier] = Index;
			Lit[Node.Branch] += Profile.HasNode(Node.Id) ? 1 : 0;
		}
	}
	const int32 Total = Profile.Nodes.Num();
	const float Heat = FMath::Clamp(Total / 18.0f, 0.0f, 1.0f);
	P.Glow(FVector2f(Core.X, 560.0f), 330.0f, 300.0f, Cy, 0.05f * A);
	if (RespecFlash > 0.0f)
	{
		// Everything went dark at once: the light falls back into the core.
		P.Glow(Core, 160.0f + 500.0f * EaseOut(1.0f - RespecFlash), Gold, 0.5f * RespecFlash * A);
	}

	for (int32 b = 0; b < 3; ++b)
	{
		const FLinearColor Color = SparkWb::BranchColor(b);
		const FLinearColor Soft = Mix(Color, FLinearColor::White, 0.35f);
		const float BX = SparkWb::BranchX(L.X0, b);
		const float Ab = A * EaseOut(Phase(Since, 0.05f + b * 0.07f, 0.45f));
		const FVector2f Foot(BX, SparkWb::TierY(0) + 44.0f);

		P.Text(SparkData::BranchName(b), Font_Notice, BX - 14.0f, 290.0f, WithAlpha(Soft, Ab));
		P.Text(FString::Printf(TEXT("%d / 6"), Lit[b]), Font_Tiny, BX - 14.0f, 308.0f, White(0.45f * Ab));

		// The support wire from the core, then the coil from node to node; lit as far as is bought.
		{
			const bool bHot = Lit[b] > 0;
			const FLinearColor Wire = bHot ? WithAlpha(Mix(Color, FLinearColor::White, 0.4f), 0.9f * Ab) : White(0.2f * Ab);
			P.Line(Core + FVector2f((b - 1) * 10.0f, -8.0f), Foot, bHot ? 1.5f : 1.0f, Wire, Wire);
		}
		for (int32 t = 0; t < 6; ++t)
		{
			const FVector2f From = t == 0 ? Foot : FVector2f(BX, SparkWb::TierY(t - 1) - 17.0f);
			const FVector2f To(BX, SparkWb::TierY(t) + 17.0f);
			SparkWb::Coil(P, From, To, 4.0f, 5.0f, 1.0f, White((t == Lit[b] ? 0.4f : 0.16f) * Ab));
			if (t < Lit[b])
			{
				// A wire that was just bought burns up to its node.
				const int32 Index = NodeAt[b][t];
				const float Burn = Index >= 0 && Index < MaxNodes ? Phase(NodeBurn[Index], 0.0f, 0.4f) : 1.0f;
				SparkWb::Coil(P, From, To, 4.0f, 5.0f, 5.0f, WithAlpha(Color, 0.22f * Ab), Burn);
				SparkWb::Coil(P, From, To, 4.0f, 5.0f, 2.0f, WithAlpha(Soft, Ab), Burn);
				SparkWb::Coil(P, From, To, 4.0f, 5.0f, 1.0f, White(0.75f * Ab), Burn);
				if (Burn < 1.0f)
				{
					const FVector2f Tip = From + (To - From) * Burn;
					P.Glow(Tip, 40.0f, Color, Ab);
					P.Spark(Tip, 9.0f, White(Ab), Clock * 9.0f);
				}
			}
		}
		// The current: a bright bead climbing the lit wire.
		if (Lit[b] > 0)
		{
			const float U = FMath::Frac(Clock * 0.45f + b * 0.37f);
			const FVector2f Bead(BX, FMath::Lerp(Foot.Y, SparkWb::TierY(Lit[b] - 1), U));
			const float Fade = FMath::Sin(U * PI);
			P.Glow(Bead, 18.0f, Color, 0.9f * Ab * Fade);
			P.Disc(Bead, 2.0f, White(Ab * Fade));
		}

		for (int32 t = 0; t < 6; ++t)
		{
			const int32 Index = NodeAt[b][t];
			if (Index == INDEX_NONE)
			{
				continue;
			}
			const FSparkNode& Node = Nodes[Index];
			const FVector2f At(BX, SparkWb::TierY(t));
			const bool bOn = Profile.HasNode(Node.Id);
			const bool bNext = t == Lit[b];
			const bool bCan = !bOn && Profile.CanBuy(Node.Id);
			const bool bShown = NodeSel == Index;
			const bool bSel = bShown && SelKind == SparkWb::Item_Node;
			const float Flash = Index < MaxNodes ? NodeFlash[Index] : 0.0f;
			const float Pulse = 0.5f + 0.5f * FMath::Sin(Clock * 3.4f + b);
			AddItem(SparkWb::Item_Node, Index, At - FVector2f(26.0f, 0.5f * SparkWb::TierPitch), At + FVector2f(SparkWb::BranchPitch - 28.0f, 0.5f * SparkWb::TierPitch), At);

			if (bShown)
			{
				P.Glow(At, 54.0f, Color, (bSel ? 0.45f : 0.2f) * Ab);
				const float Turn = Clock * 0.08f;
				const float Snap = 10.0f * (1.0f - EaseOut(Phase(SelClock, 0.0f, 0.18f)));
				for (int32 j = 0; j < 4; ++j)
				{
					P.Ring(At, 24.0f + Snap, 1.5f, WithAlpha(Mix(Color, FLinearColor::White, 0.5f), (bSel ? 1.0f : 0.4f) * Ab), Turn + j * 0.25f + 0.03f, Turn + j * 0.25f + 0.16f);
				}
			}
			if (bOn)
			{
				P.Glow(At, 34.0f + 50.0f * Flash, Color, FMath::Min(0.75f + Flash, 1.0f) * Ab);
				P.Disc(At, 13.0f, WithAlpha(Mix(Color, FLinearColor::White, 0.25f + 0.75f * Flash), Ab));
				P.Disc(At, 6.5f, White(Ab));
				P.Ring(At, 15.0f, 1.5f, WithAlpha(Mix(Color, FLinearColor::White, 0.6f), Ab));
				if (Flash > 0.0f)
				{
					// Lit: two rings leave it and the light spills sideways.
					P.Ring(At, 15.0f + 50.0f * EaseOut(1.0f - Flash), 1.5f, White(Flash * Ab));
					P.Ring(At, 15.0f + 26.0f * EaseOut(1.0f - Flash), 1.0f, WithAlpha(Color, Flash * Ab));
					P.FadeLine(At, 40.0f + 120.0f * EaseOut(1.0f - Flash), 1.5f, White(Flash * Ab));
				}
			}
			else if (bNext)
			{
				P.Glow(At, 24.0f + 8.0f * Pulse, Color, (bCan ? 0.3f + 0.35f * Pulse : 0.16f) * Ab);
				P.Disc(At, 14.0f, WithAlpha(Ink, 0.85f * Ab));
				P.Ring(At, 15.0f, 1.5f, WithAlpha(Mix(Color, FLinearColor::White, 0.3f), (bCan ? 0.7f + 0.3f * Pulse : 0.6f) * Ab));
				P.Diamond(At, 4.0f, WithAlpha(Mix(Color, FLinearColor::White, 0.5f), (bCan ? 1.0f : 0.5f) * Ab), bCan);
			}
			else
			{
				P.Disc(At, 10.0f, WithAlpha(Ink, 0.8f * Ab));
				P.Ring(At, 10.0f, 1.0f, White(0.3f * Ab));
			}
			if (t == 5)
			{
				// The last node of a wire is the big one: it wears a second ring.
				const FLinearColor Crown = WithAlpha(Mix(Color, FLinearColor::White, 0.3f), (bOn ? 0.9f : 0.4f) * Ab);
				P.Ring(At, 20.0f, 1.0f, Crown, 0.07f, 0.43f);
				P.Ring(At, 20.0f, 1.0f, Crown, 0.57f, 0.93f);
			}
			P.Text(Node.Name, Font_Tiny, At.X + 30.0f, At.Y - 1.0f, White((bSel ? 1.0f : bOn ? 0.9f : bNext ? 0.72f : 0.38f) * Ab));
			if (bOn)
			{
				P.Text(TEXT("LIT"), Font_Tiny, At.X + 30.0f, At.Y + 13.0f, WithAlpha(Mix(Color, FLinearColor::White, 0.4f), 0.8f * Ab));
			}
			else
			{
				const float Price = (bNext ? 0.9f : 0.4f) * Ab;
				P.Spark(At + FVector2f(34.0f, 9.5f), 4.5f, WithAlpha(Mix(Gold, FLinearColor::White, 0.5f), Price));
				P.Text(FString::FromInt(Node.Cost), Font_Tiny, At.X + 43.0f, At.Y + 13.0f, WithAlpha(Mix(Gold, FLinearColor::White, 0.4f), Price));
			}
		}
	}

	// The core: where the three wires start; hotter the more is lit.
	P.Glow(Core, 70.0f + 50.0f * Heat, Mix(Cy, FLinearColor::White, 0.3f), (0.5f + 0.4f * Heat) * A);
	P.Disc(Core, 9.0f, White(A));
	P.Ring(Core, 16.0f, 1.5f, WithAlpha(Lt, A));
	P.Ring(Core, 24.0f, 1.0f, White(0.25f * A));
	P.Text(FString::Printf(TEXT("%d / %d LIT"), Total, Nodes.Num()), Font_Tiny, Core.X + 40.0f, Core.Y + 4.0f, White(0.5f * A));
}

void SSparkWorkbench::PaintNodeDetail(FPainter& P, const FLayout& L, float Alpha) const
{
	const FSparkProfile& Profile = FSparkProfile::Get();
	const TConstArrayView<FSparkNode> Nodes = SparkData::Nodes();
	if (!Nodes.IsValidIndex(NodeSel))
	{
		return;
	}
	const FSparkNode& Node = Nodes[NodeSel];
	const FLinearColor Color = SparkWb::BranchColor(Node.Branch);
	const FLinearColor Soft = Mix(Color, FLinearColor::White, 0.45f);
	const FLinearColor Gold = Srgb(SparkWb::GoldHex);
	const bool bOn = Profile.HasNode(Node.Id);
	FString Why;
	const bool bCan = !bOn && Profile.CanBuy(Node.Id, &Why);
	const float Flash = NodeSel < MaxNodes ? NodeFlash[NodeSel] : 0.0f;
	const float Arrive = EaseOut(Phase(SelClock, 0.0f, 0.2f));
	const float A = Alpha * (0.3f + 0.7f * Arrive);

	// The stage: the node as a filament loop for every step up its wire.
	const FVector2f C(L.XD + 104.0f, SparkWb::BodyTop + 112.0f);
	PaintStage(P, C, Color, A, bOn);
	if (bOn)
	{
		P.Glow(C, 60.0f + 80.0f * Flash, Color, FMath::Min(0.8f + Flash, 1.0f) * A);
	}
	for (int32 j = 0; j <= FMath::Clamp(Node.Tier, 0, 5); ++j)
	{
		P.Ring(C, 10.0f + j * 9.0f, bOn ? 2.0f : 1.3f, bOn ? WithAlpha(Mix(Color, FLinearColor::White, 0.5f), (1.0f - j * 0.1f) * A) : White((0.5f - j * 0.05f) * A),
			0.06f + j * 0.035f, 0.94f - j * 0.035f);
	}
	P.Disc(C, 5.0f, bOn ? White(A) : WithAlpha(Mix(Color, FLinearColor::White, 0.4f), 0.7f * A));
	if (Flash > 0.0f)
	{
		P.Ring(C, 74.0f + 50.0f * EaseOut(1.0f - Flash), 1.5f, White(Flash * A));
	}

	const float RX = L.XD + 236.0f;
	const float RY = SparkWb::BodyTop;
	P.Text(TEXT("STATUS"), Font_Label, RX, RY + 50.0f, White(0.46f * A));
	P.Text(bOn ? TEXT("LIT") : bCan ? TEXT("READY TO LIGHT") : TEXT("DARK"), Font_Prompt, RX, RY + 69.0f,
		bOn ? WithAlpha(Soft, A) : bCan ? WithAlpha(Mix(Gold, FLinearColor::White, 0.3f), A) : White(0.6f * A));
	P.Text(TEXT("BRANCH"), Font_Label, RX, RY + 108.0f, White(0.46f * A));
	P.Text(FString::Printf(TEXT("%s  %d / 6"), SparkData::BranchName(Node.Branch), Node.Tier + 1), Font_Prompt, RX, RY + 127.0f, WithAlpha(Soft, A));
	P.Text(TEXT("COST"), Font_Label, RX, RY + 166.0f, White(0.46f * A));
	P.Spark(FVector2f(RX + 7.0f, RY + 180.0f), 6.5f, WithAlpha(Mix(Gold, FLinearColor::White, 0.6f), A));
	P.Text(FString::Printf(TEXT("%d LUMEN"), Node.Cost), Font_Prompt, RX + 20.0f, RY + 185.0f, WithAlpha(Mix(Gold, FLinearColor::White, 0.5f), A));

	float Y = SparkWb::BodyTop + 270.0f;
	P.Text(SparkData::BranchName(Node.Branch), Font_Kicker, L.XD, Y, WithAlpha(Soft, A));
	Y += 46.0f;
	P.Text(Node.Name, Font_Name, L.XD, Y, White(A), 0.0f, 5.0f * (1.0f - Arrive));
	Y += 22.0f;
	P.Line(FVector2f(L.XD, Y), FVector2f(L.XD + L.DetailW * Arrive, Y), 1.0f, WithAlpha(Soft, 0.9f * A), WithAlpha(Soft, 0.0f));
	P.Diamond(FVector2f(L.XD, Y), 3.0f, White(A), true);
	Y += 44.0f;
	TArray<FString> Lines;
	SparkWb::WrapText(P, Node.Line, Font_Body, L.DetailW, Lines);
	for (const FString& Line : Lines)
	{
		P.Text(Line, Font_Body, L.XD, Y, White(0.95f * A));
		Y += 29.0f;
	}
	Y += 10.0f;
	Lines.Reset();
	SparkWb::WrapText(P, SparkData::BranchLine(Node.Branch), Font_Small, L.DetailW, Lines);
	for (const FString& Line : Lines)
	{
		P.Text(Line, Font_Small, L.XD, Y, White(0.62f * A));
		Y += 22.0f;
	}

	if (bOn)
	{
		PaintAction(P, L, TEXT("ALREADY BURNING"), 0, Alpha, 0, nullptr);
	}
	else if (bCan)
	{
		PaintAction(P, L, TEXT("LIGHT IT"), 1, Alpha, Node.Cost, nullptr);
	}
	else
	{
		PaintAction(P, L, Why, 2, Alpha, 0, nullptr);
	}
}

void SSparkWorkbench::PaintSummary(FPainter& P, const FLayout& L, float A) const
{
	// What the build adds up to. It all brightens for a moment when the build changes.
	const FSparkStats Stats = FSparkProfile::Get().Stats();
	const FLinearColor Ink = Srgb(SparkWb::InkHex);
	const FLinearColor Cy = Srgb(SparkWb::CyanHex);
	const FLinearColor Lt = Mix(Cy, FLinearColor::White, 0.45f);
	const FLinearColor Violet = Srgb(SparkWb::VioletHex);
	const float CY = SparkWb::SummaryY;
	const float LabelY = SparkWb::SummaryLabelY;
	const float Lift = BuildFlash;
	P.Line(FVector2f(L.X0, SparkWb::SummaryTop), FVector2f(L.X1, SparkWb::SummaryTop), 1.0f, White(0.22f * A), White(0.04f * A));
	if (Lift > 0.0f)
	{
		P.FadeLine(FVector2f(0.5f * (L.X0 + L.X1), SparkWb::SummaryTop), 0.5f * (L.X1 - L.X0) * EaseOut(1.0f - Lift), 1.5f, WithAlpha(Lt, Lift * A));
	}
	float X = L.X0;
	const auto Split = [&P, &X, CY, A]()
	{
		X += 26.0f;
		P.Line(FVector2f(X, CY - 22.0f), FVector2f(X, CY), 1.0f, White(0.0f), White(0.2f * A));
		P.Line(FVector2f(X, CY), FVector2f(X, CY + 22.0f), 1.0f, White(0.2f * A), White(0.0f));
		X += 26.0f;
	};

	// Health cells.
	{
		const int32 Cells = FMath::Clamp(Stats.MaxHealth, 0, 10);
		for (int32 i = 0; i < Cells; ++i)
		{
			const FVector2f At(X + 11.0f + i * 25.0f, CY);
			P.Glow(At, 15.0f + 10.0f * Lift, Cy, FMath::Min(0.45f + 0.5f * Lift, 1.0f) * A);
			P.Cell(At, 9.0f, 7.0f, -3.2f, WithAlpha(Mix(Cy, FLinearColor::White, 0.82f), 0.97f * A));
		}
		P.Text(TEXT("HEALTH"), Font_Label, X, LabelY, White(0.46f * A));
		X += FMath::Max(Cells * 25.0f, 70.0f);
	}
	Split();
	// Skill charges.
	{
		const int32 Charges = FMath::Clamp(Stats.MaxEnergy, 0, 4);
		for (int32 i = 0; i < Charges; ++i)
		{
			const FVector2f At(X + 17.0f + i * 40.0f, CY);
			P.Glow(At, 20.0f + 10.0f * Lift, Violet, FMath::Min(0.45f + 0.5f * Lift, 1.0f) * A);
			P.Cell(At, 16.0f, 5.5f, 2.5f, WithAlpha(Mix(Violet, FLinearColor::White, 0.5f), 0.97f * A));
		}
		P.Text(TEXT("CHARGES"), Font_Label, X, LabelY, White(0.46f * A));
		X += FMath::Max(Charges * 40.0f, 80.0f);
	}
	Split();
	// Watts.
	{
		const float Baseline = CY + 0.5f * CapHeight(22.0f);
		const float Width = P.Text(FString::FromInt(Stats.WattsUsed), Font_Timer, X, Baseline, White(0.96f * A));
		P.Text(FString::Printf(TEXT("/ %d"), Stats.WattBudget), Font_CountTotal, X + Width + 6.0f, Baseline, White(0.5f * A));
		P.Text(TEXT("WATTS"), Font_Label, X, LabelY, White(0.46f * A));
		X += 76.0f;
	}
	Split();
	// Air jumps: a chevron each.
	{
		if (Stats.AirJumps <= 0)
		{
			P.Text(TEXT("-"), Font_Timer, X, CY + 0.5f * CapHeight(22.0f), White(0.4f * A));
		}
		for (int32 i = 0; i < FMath::Min(Stats.AirJumps, 3); ++i)
		{
			const float AX = X + 9.0f + i * 24.0f;
			const FLinearColor Full = WithAlpha(Lt, A);
			const FLinearColor Half = WithAlpha(Lt, 0.5f * A);
			P.Line(FVector2f(AX - 8.0f, CY + 5.0f), FVector2f(AX, CY - 5.0f), 1.6f, Full, Full);
			P.Line(FVector2f(AX, CY - 5.0f), FVector2f(AX + 8.0f, CY + 5.0f), 1.6f, Full, Full);
			P.Line(FVector2f(AX - 8.0f, CY + 12.0f), FVector2f(AX, CY + 2.0f), 1.2f, Half, Half);
			P.Line(FVector2f(AX, CY + 2.0f), FVector2f(AX + 8.0f, CY + 12.0f), 1.2f, Half, Half);
		}
		P.Text(TEXT("AIR JUMPS"), Font_Label, X, LabelY, White(0.46f * A));
		X += 88.0f;
	}
	Split();
	// Perks: what the filament and the plating have switched on, as tags over two rows.
	{
		TArray<FString> Perks;
		const auto Percent = [](float Factor) { return FMath::RoundToInt((Factor - 1.0f) * 100.0f); };
		if (Stats.FireRate > 1.001f) { Perks.Add(FString::Printf(TEXT("FIRE RATE +%d%%"), Percent(Stats.FireRate))); }
		if (Stats.BoltDamage > 1.001f) { Perks.Add(FString::Printf(TEXT("BOLTS +%d%%"), Percent(Stats.BoltDamage))); }
		if (Stats.bPierce) { Perks.Add(TEXT("PIERCE")); }
		if (Stats.ScatterPellets > 7) { Perks.Add(FString::Printf(TEXT("SCATTER x%d"), Stats.ScatterPellets)); }
		if (Stats.LanceCharge < 0.999f) { Perks.Add(TEXT("QUICK LANCE")); }
		if (Stats.bSplitOnKill) { Perks.Add(TEXT("REFRACTION")); }
		if (Stats.DashRecharge < 0.999f) { Perks.Add(TEXT("QUICK DASH")); }
		if (Stats.DashRecharge > 1.001f) { Perks.Add(TEXT("SLOW DASH")); }
		if (Stats.BladeReach > 1.001f) { Perks.Add(FString::Printf(TEXT("REACH +%d%%"), Percent(Stats.BladeReach))); }
		if (Stats.BladeDamage > 1.001f) { Perks.Add(FString::Printf(TEXT("BLADE +%d%%"), Percent(Stats.BladeDamage))); }
		if (Stats.bGhostStep) { Perks.Add(TEXT("GHOST STEP")); }
		if (Stats.bAfterburn) { Perks.Add(TEXT("AFTERBURN")); }
		if (Stats.EnergyGain > 1.001f) { Perks.Add(TEXT("GREEDY LIGHT")); }
		if (Stats.bReturnFire) { Perks.Add(TEXT("RETURN FIRE")); }
		if (Stats.bMirror) { Perks.Add(TEXT("MIRROR")); }
		const float StartX = X;
		float PX = StartX;
		int32 Row = 0;
		if (Perks.Num() == 0)
		{
			P.Text(TEXT("NO PERKS YET"), Font_Tiny, StartX, CY + 4.0f, White(0.35f * A));
		}
		for (int32 i = 0; i < Perks.Num(); ++i)
		{
			FString Perk = Perks[i];
			float Width = P.Measure(Perk, Font_Tiny) + 20.0f;
			if (PX + Width > L.X1 && PX > StartX)
			{
				++Row;
				PX = StartX;
			}
			if (Row > 1)
			{
				break;
			}
			// The last place on the second row says how many more there are.
			if (Row == 1 && i < Perks.Num() - 1 && PX + Width + 8.0f + P.Measure(Perks[i + 1], Font_Tiny) + 20.0f > L.X1 - 44.0f)
			{
				Perk = FString::Printf(TEXT("+%d"), Perks.Num() - i);
				Width = P.Measure(Perk, Font_Tiny) + 20.0f;
				i = Perks.Num();
			}
			const float TY = CY - 11.0f + Row * 22.0f;
			P.Box(FVector2f(PX, TY - 9.0f), FVector2f(Width, 18.0f), WithAlpha(Mix(Ink, Cy, 0.14f + 0.3f * Lift), 0.85f * A), 3.0f, WithAlpha(Lt, 0.5f * A), 1.0f);
			P.Text(Perk, Font_Tiny, PX + 10.0f, TY + 0.5f * CapHeight(7.5f), White(0.92f * A));
			PX += Width + 8.0f;
		}
		P.Text(TEXT("PERKS"), Font_Label, StartX, LabelY, White(0.46f * A));
	}
}

float SSparkWorkbench::PaintFootButton(FPainter& P, int32 Kind, float X, float Y, const FString& Label, const TCHAR* KeyLabel, bool bPrimary, bool bAlignRight, float A) const
{
	const FLinearColor Ink = Srgb(SparkWb::InkHex);
	const FLinearColor Cy = Srgb(SparkWb::CyanHex);
	const FLinearColor Lt = Mix(Cy, FLinearColor::White, 0.45f);
	const float H = 46.0f;
	const float KeyW = KeyWidth(P, KeyLabel, bPad);
	const float W = 14.0f + KeyW + 14.0f + P.Measure(Label, Font_Notice) + (bPrimary ? 70.0f : 22.0f);
	const float X0 = bAlignRight ? X - W : X;
	const bool bHot = SelKind == Kind;
	const float Pulse = 0.5f + 0.5f * FMath::Sin(Clock * 3.2f);
	const float Strong = bHot || bPrimary ? 1.0f : 0.7f;
	if (bPrimary || bHot)
	{
		P.Glow(FVector2f(X0 + 0.5f * W, Y), W * 0.6f, 54.0f, Cy, (bHot ? 0.34f : 0.14f + 0.06f * Pulse) * A);
	}
	P.Box(FVector2f(X0, Y - 0.5f * H), FVector2f(W, H), WithAlpha(Mix(Ink, Cy, bHot ? 0.3f : bPrimary ? 0.14f : 0.04f), 0.9f * A), 4.0f,
		WithAlpha(bPrimary || bHot ? Lt : FLinearColor::White, (bHot ? 1.0f : bPrimary ? 0.6f : 0.26f) * A), bHot ? 1.5f : 1.0f);
	Key(P, KeyLabel, X0 + 14.0f, Y, bPad, Strong * A);
	P.Text(Label, Font_Notice, X0 + 28.0f + KeyW, Y + 0.5f * CapHeight(12.0f), White(Strong * A));
	if (bPrimary)
	{
		SparkWb::Chevrons(P, X0 + W - 26.0f, Y, Lt, A, 4.0f * Pulse);
	}
	AddItem(Kind, 0, FVector2f(X0, Y - 0.5f * H), FVector2f(X0 + W, Y + 0.5f * H), FVector2f(X0 + 0.5f * W, Y));
	return W;
}

void SSparkWorkbench::PaintFooter(FPainter& P, const FLayout& L, float A) const
{
	const TConstArrayView<FSparkLevelInfo> Levels = SparkData::Levels();
	const int32 Next = FMath::Min(FSparkProfile::Get().LevelsCleared, Levels.Num() - 1);
	float X = L.X0;
	X += PaintFootButton(P, SparkWb::Item_Back, X, SparkWb::FooterY, TEXT("BACK"), bPad ? TEXT("B") : TEXT("ESC"), false, false, A) + 14.0f;
	if (Tab == 1)
	{
		PaintFootButton(P, SparkWb::Item_Respec, X, SparkWb::FooterY, TEXT("RESPEC"), bPad ? TEXT("X") : TEXT("R"), false, false, A);
	}
	if (Levels.IsValidIndex(Next))
	{
		PaintFootButton(P, SparkWb::Item_Play, L.X1, SparkWb::FooterY, FString::Printf(TEXT("PLAY NEXT: %s"), Levels[Next].Name), bPad ? TEXT("Y") : TEXT("P"), true, true, A);
	}
}

void SSparkWorkbench::PaintConfirm(FPainter& P, const FLayout& L, float A) const
{
	// The respec question, over the tree; everything else dims.
	const FLinearColor Ink = Srgb(SparkWb::InkHex);
	const FLinearColor Amber = Srgb(SparkWb::AmberHex);
	const FLinearColor Warm = Mix(Amber, FLinearColor::White, 0.4f);
	const FSparkProfile& Profile = FSparkProfile::Get();
	int32 Refund = 0;
	for (const FName& Id : Profile.Nodes)
	{
		const FSparkNode* Node = SparkData::FindNode(Id);
		Refund += Node ? Node->Cost : 0;
	}
	const float CX = 0.5f * (L.X0 + L.X1);
	const float CY = 520.0f;
	const float W = 620.0f;
	const float H = 300.0f;
	P.Box(FVector2f(L.X0 - 20.0f, 0.0f), FVector2f(L.W - L.X0 + 20.0f, L.H), WithAlpha(Ink, 0.72f * A), 0.0f);
	P.Glow(FVector2f(CX, CY), 520.0f, 260.0f, Amber, 0.16f * A);
	P.Box(FVector2f(CX - 0.5f * W, CY - 0.5f * H), FVector2f(W, H), WithAlpha(Mix(Ink, Amber, 0.06f), 0.96f * A), 6.0f, WithAlpha(Mix(Amber, FLinearColor::White, 0.3f), 0.7f * A), 1.5f);
	P.Text(TEXT("RESPEC"), Font_Kicker, CX, CY - 96.0f, WithAlpha(Mix(Amber, FLinearColor::White, 0.45f), A), 0.5f);
	P.Text(TEXT("LET IT ALL GO DARK?"), Font_Name, CX, CY - 44.0f, White(A), 0.5f);
	P.FadeLine(FVector2f(CX, CY - 22.0f), 240.0f, 1.0f, WithAlpha(Warm, 0.9f * A));
	P.Text(FString::Printf(TEXT("Every node goes out. %d lumen comes back to you."), Refund), Font_Body, CX, CY + 18.0f, White(0.9f * A), 0.5f);
	const float ButtonW = 250.0f;
	for (int32 i = 0; i < 2; ++i)
	{
		const int32 Kind = i == 0 ? SparkWb::Item_Yes : SparkWb::Item_No;
		const bool bHot = SelKind == Kind;
		const float X = CX + (i == 0 ? -ButtonW - 12.0f : 12.0f);
		const FLinearColor Tint = i == 0 ? Amber : FLinearColor::White;
		if (bHot)
		{
			P.Glow(FVector2f(X + 0.5f * ButtonW, CY + 92.0f), ButtonW * 0.6f, 50.0f, Tint, 0.3f * A);
		}
		P.Box(FVector2f(X, CY + 68.0f), FVector2f(ButtonW, 48.0f), WithAlpha(Mix(Ink, Tint, bHot ? 0.28f : 0.05f), 0.92f * A), 4.0f,
			WithAlpha(Mix(Tint, FLinearColor::White, 0.4f), (bHot ? 1.0f : 0.3f) * A), bHot ? 1.5f : 1.0f);
		P.Text(i == 0 ? TEXT("BURN IT DOWN") : TEXT("KEEP IT"), Font_Notice, X + 0.5f * ButtonW, CY + 92.0f + 0.5f * CapHeight(12.0f), White((bHot ? 1.0f : 0.6f) * A), 0.5f);
		AddItem(Kind, 0, FVector2f(X, CY + 68.0f), FVector2f(X + ButtonW, CY + 116.0f), FVector2f(X + 0.5f * ButtonW, CY + 92.0f));
	}
}
