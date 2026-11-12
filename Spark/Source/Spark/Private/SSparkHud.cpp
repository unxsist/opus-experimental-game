#include "SSparkHud.h"

#include "Fonts/FontCache.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Rendering/DrawElements.h"
#include "Rendering/RenderingCommon.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "Textures/SlateShaderResource.h"
#include "SparkFlow.h"
#include "SparkPaint.h"
#include "SparkStory.h"
#include "SSparkWorkbench.h"

namespace SparkHud
{
	// ---------------------------------------------------------------------------------------------
	// Tunables. Layout is in Slate units on a 1920x1080 reference.

	constexpr float Margin = 56.0f;               // from the screen edge to the corner readouts
	constexpr float TopY = 52.0f;
	constexpr float GaugeWidth = 168.0f;          // the hairline under the motes and the time
	constexpr float DashFromBottom = 62.0f;       // center of the dash ring
	constexpr float DashRadius = 13.0f;
	constexpr float PipOffset = 52.0f;            // light pips, left and right of the ring

	// The instrument at the bottom: health left of the ring, energy right, weapons and skills beyond.
	constexpr float HealthStart = 88.0f;          // from the ring to the first health cell
	constexpr float HealthPitch = 27.0f;
	constexpr float EnergyStart = 99.0f;
	constexpr float EnergyPitch = 43.0f;
	constexpr float GroupGap = 236.0f;            // the hairline between health/energy and weapons/skills
	constexpr float SlotStart = 284.0f;           // first weapon or skill slot
	constexpr float SlotPitch = 88.0f;
	constexpr float LabelDrop = 31.0f;            // baseline of the small labels under the instrument
	constexpr float GrappleArc = 0.085f;          // half the grapple arc over the ring, in turns
	constexpr float CellShatter = 0.5f;           // seconds a lost health cell takes to flicker out
	constexpr float HurtEchoLength = 1.3f;        // seconds the health shows at the robot after a hit
	constexpr float LowHealthPulse = 5.2f;        // radians per second: slow, urgent

	constexpr float HintRowPitch = 31.0f;         // the controls list, lower left
	constexpr int32 HintRowsShown = 6;
	constexpr float HintKeysX = 118.0f;           // from the captions to the key caps
	constexpr float HintNarrowScreen = 1600.0f;   // narrower than this (4:3, 5:4), the list sits above the instrument...
	constexpr float HintNarrowLift = 96.0f;       // ...by this much

	constexpr float BossHalfWidth = 330.0f;
	constexpr float BossBar = 7.0f;
	constexpr float BossBarDelay = 1.3f;          // seconds into the boss's entrance before the bar grows in
	constexpr float BossFinale = 1.5f;            // seconds the bar takes to burst when the boss dies
	constexpr float BossGhostWait = 0.45f;        // the damage ghost holds this long, then drains
	constexpr float BossGhostDrain = 0.35f;       // per second
	constexpr float MomentY = 0.335f;             // baseline of the big words, fraction of the screen height
	constexpr float FinishStatPitch = 172.0f;

	constexpr uint32 HurtRed = 0xFF3B30;
	constexpr uint32 HotOrange = 0xFF8F3C;
	constexpr uint32 OverdriveIce = 0x9FE8FF;
	constexpr uint32 EnergyViolet = 0xC08CFF;
	constexpr uint32 LumenGold = 0xFFC46B;
	constexpr uint32 LampWarm = 0xFFD9A0;

	constexpr float AugmentLength = 3.5f;         // seconds a found part holds the screen
	constexpr float AugmentY = 0.30f;             // baseline of its name, fraction of the screen height
	constexpr float LampPerChar = 0.06f;          // a lamp's line stays this long per character...
	constexpr float LampHold = 1.5f;              // ...plus this
	constexpr float LampTypeStep = 0.028f;        // seconds per character as it is typed on
	constexpr float LampFromBottom = 176.0f;      // baseline of its last line: above the instrument
	constexpr float LampWidth = 860.0f;
	constexpr float LampPitch = 28.0f;
	constexpr float MirrorLength = 0.38f;         // seconds the mirror plate's glint lasts
	constexpr float LumenGainShow = 1.2f;         // seconds the "+N" stays (and keeps adding up)

	constexpr float TitleY = 0.36f;               // baseline, fraction of the screen height
	constexpr float TitleFadeIn = 1.5f;           // seconds
	constexpr float TitleHoldFirst = 2.6f;        // the title stays at least this long on the first run...
	constexpr float TitleHoldAgain = 1.2f;        // ...and on a rerun
	constexpr float TitleMaxHold = 10.0f;         // and leaves by itself after this
	constexpr float TitleFadeOut = 1.1f;

	constexpr float HintMinShow = 4.0f;           // a hint stays at least this long, then leaves once its move was used
	constexpr float HintAfterUse = 1.0f;
	constexpr float HintMaxShow = 24.0f;
	constexpr float HintRestartShow = 7.0f;       // the restart row has no move to wait for

	constexpr float NoticeY = 0.235f;
	constexpr float NoticeLength = 2.4f;
	constexpr float FlyTime = 0.55f;              // a collected mote's flight to the counter
	constexpr float DeathPeak = 0.42f;            // strongest edge tint when dying

	constexpr float FinishDelay = 0.5f;           // the end card starts this long after the exit
	constexpr int32 GoalMaxDeaths = 3;
	constexpr float ParSecondsPerCell = 0.5f;     // par time = level width in cells x this, rounded to 5 s
	constexpr float ParMinimum = 30.0f;

	const TCHAR* const Subtitle = TEXT("A SMALL LIGHT IN A VAST DARK MACHINE");
	const TCHAR* const FinishKicker = TEXT("THE LIGHT IS HOME");
	const TCHAR* const Ratings[4] = { TEXT("A FLICKER"), TEXT("GLOWING"), TEXT("BRILLIANT"), TEXT("RADIANT") };
	const TCHAR* const BossName = TEXT("THE WARDEN");
	const TCHAR* const WeaponNames[3] = { TEXT("PULSE"), TEXT("SCATTER"), TEXT("LANCE") };
	const TCHAR* const SkillNames[3] = { TEXT("NOVA"), TEXT("OVERDRIVE"), TEXT("SWARM") };
	const TCHAR* const SkillKeys[3] = { TEXT("F"), TEXT("R"), TEXT("C") };
	const TCHAR* const SkillPads[3] = { TEXT("X"), TEXT("B"), TEXT("R3") };
	const TCHAR* const WeaponKeys[3] = { TEXT("1"), TEXT("2"), TEXT("3") };

	/** The rows of the controls list, in the order they are taught. */
	enum EHint : int32
	{
		Hint_Move, Hint_Aim, Hint_Jump, Hint_Fire, Hint_Blade, Hint_Dash, Hint_AirJump, Hint_Glide, Hint_Grapple, Hint_Slide,
		Hint_Color, Hint_Nova, Hint_Overdrive, Hint_Swarm, Hint_Weapon, Hint_Restart,
		Hint_Num
	};

	/** The big words: gates slam shut, gates open, a weapon found, the boss wakes, the boss falls. */
	enum EMoment : int32 { Moment_Lockdown, Moment_Clear, Moment_Weapon, Moment_Boss, Moment_BossDown, Moment_Num };
	constexpr float MomentLength[Moment_Num] = { 1.5f, 1.9f, 2.6f, 2.4f, 3.4f };   // seconds

	/** The first run of a session gets the full title and the controls; reruns get on with it. */
	static int32 RunsStarted = 0;

	/** Rows of the controls list that have had their turn this session: a restart only brings up the rest. */
	static bool HintsSeen[Hint_Num] = {};

	/** What the robot needs to have before a row of the controls list is taught (-1: nothing). */
	const int32 HintNeeds[Hint_Num] = {
		-1, -1, -1, -1, static_cast<int32>(ESparkAbility::Blade), static_cast<int32>(ESparkAbility::Dash), static_cast<int32>(ESparkAbility::DoubleJump),
		static_cast<int32>(ESparkAbility::Glide), static_cast<int32>(ESparkAbility::Grapple), static_cast<int32>(ESparkAbility::Slide),
		-1, static_cast<int32>(ESparkAbility::Nova), static_cast<int32>(ESparkAbility::Overdrive), static_cast<int32>(ESparkAbility::Swarm), -1, -1,
	};

	/** Breaks a sentence into lines no wider than MaxWidth. */
	inline void WrapLine(FPainter& P, const FString& Sentence, EFont Font, float MaxWidth, TArray<FString>& OutLines)
	{
		TArray<FString> Words;
		Sentence.ParseIntoArray(Words, TEXT(" "), true);
		FString Row;
		for (const FString& Word : Words)
		{
			const FString Longer = Row.IsEmpty() ? Word : Row + TEXT(" ") + Word;
			if (!Row.IsEmpty() && P.Measure(Longer, Font) > MaxWidth)
			{
				OutLines.Add(Row);
				Row = Word;
			}
			else
			{
				Row = Longer;
			}
		}
		if (!Row.IsEmpty())
		{
			OutLines.Add(Row);
		}
	}

}

using namespace SparkHud;

SSparkHud::SSparkHud()
	: BoxBrush(FLinearColor::White, 0.0f)
{
}

void SSparkHud::Construct(const FArguments& InArgs)
{
	SetVisibility(EVisibility::HitTestInvisible);

	SetupFonts(Fonts, Tracking);

	Light = LightColor(ESparkPolarity::Cyan);
	DeathColor = Light;
	bFirstRun = RunsStarted == 0;
	bHints = false;
	for (int32 i = 0; i < NumHints; ++i)
	{
		bHintDone[i] = HintsSeen[i];
		bHints |= !bHintDone[i];
	}
	++RunsStarted;
}

void SSparkHud::SetupFonts(FSlateFontInfo* OutFonts, float* OutTracking)
{
	const auto Set = [OutFonts, OutTracking](EFont Font, const ANSICHAR* Typeface, float Size, float Track)
	{
		OutFonts[Font] = FCoreStyle::GetDefaultFontStyle(Typeface, Size);
		OutTracking[Font] = Track;
	};
	//  font              face       pt     tracking (em/1000)
	Set(Font_Title,      "Light",   80.0f, 520.0f);
	Set(Font_Sub,        "Regular", 11.0f, 620.0f);
	Set(Font_Count,      "Light",   30.0f, 20.0f);
	Set(Font_CountTotal, "Regular", 13.0f, 40.0f);
	Set(Font_Label,      "Bold",    8.0f,  460.0f);
	Set(Font_Timer,      "Light",   22.0f, 30.0f);
	Set(Font_Notice,     "Medium",  12.0f, 640.0f);
	Set(Font_Key,        "Medium",  10.0f, 80.0f);
	Set(Font_Kicker,     "Bold",    10.0f, 700.0f);
	Set(Font_Hero,       "Light",   92.0f, 10.0f);
	Set(Font_Stat,       "Light",   32.0f, 20.0f);
	Set(Font_StatSmall,  "Regular", 15.0f, 40.0f);
	Set(Font_Rating,     "Light",   24.0f, 560.0f);
	Set(Font_Goal,       "Bold",    8.0f,  380.0f);
	Set(Font_Prompt,     "Bold",    9.0f,  420.0f);
	Set(Font_Tiny,       "Bold",    7.5f,  240.0f);
	Set(Font_Combo,      "Light",   44.0f, 0.0f);
	Set(Font_Moment,     "Light",   50.0f, 380.0f);
	Set(Font_Tab,        "Light",   22.0f, 420.0f);
	Set(Font_Name,       "Light",   27.0f, 260.0f);
	Set(Font_Body,       "Regular", 15.0f, 10.0f);
	Set(Font_Small,      "Regular", 11.5f, 20.0f);
	Set(Font_Caption,    "Bold",    25.0f, 40.0f);
}

FVector2D SSparkHud::ComputeDesiredSize(float LayoutScaleMultiplier) const
{
	return FVector2D(1920.0, 1080.0);
}

// ---------------------------------------------------------------------------------------------
// State

void SSparkHud::HandleEvent(ESparkEvent Type, float Value)
{
	const auto Used = [this](int32 Index)
	{
		if (!bUsed[Index])
		{
			bUsed[Index] = true;
			UsedTime[Index] = HintShown[Index];
		}
	};
	switch (Type)
	{
	case ESparkEvent::Jump:
	case ESparkEvent::WallJump:
		Used(Hint_Jump);
		break;
	case ESparkEvent::DoubleJump:
		Used(Hint_AirJump);
		break;
	case ESparkEvent::Glide:
		Used(Hint_Glide);
		break;
	case ESparkEvent::Slide:
		Used(Hint_Slide);
		break;
	case ESparkEvent::DashStart:
		Used(Hint_Dash);
		break;
	case ESparkEvent::Switch:
		Used(Hint_Color);
		SwitchBloom = 1.0f;
		break;
	case ESparkEvent::Shot:
	case ESparkEvent::LanceCharge:
		Used(Hint_Aim);
		Used(Hint_Fire);
		break;
	case ESparkEvent::BladeSwing:
		Used(Hint_Blade);
		break;
	case ESparkEvent::GrappleFire:
		Used(Hint_Grapple);
		break;
	case ESparkEvent::Nova:
		Used(Hint_Nova);
		SkillFlash[0] = 1.0f;
		break;
	case ESparkEvent::Overdrive:
		if (Value > 0.5f)
		{
			Used(Hint_Overdrive);
			SkillFlash[1] = 1.0f;
		}
		break;
	case ESparkEvent::Swarm:
		Used(Hint_Swarm);
		SkillFlash[2] = 1.0f;
		break;
	case ESparkEvent::EnergyFull:
	{
		const int32 Index = FMath::RoundToInt(Value) - 1;
		if (Index >= 0 && Index < MaxCharges)
		{
			EnergyFlash[Index] = 1.0f;
		}
		break;
	}
	case ESparkEvent::WeaponPickup:
	{
		const int32 Weapon = FMath::RoundToInt(Value);
		if (Weapon >= 0 && Weapon < 3 && FoundTime >= AugmentLength)   // a found part says it better
		{
			ShowMoment(Moment_Weapon, WeaponNames[Weapon], TEXT("ACQUIRED"), Weapon);
		}
		break;
	}
	case ESparkEvent::WeaponSwitch:
		Used(Hint_Weapon);
		WeaponFlash = 1.0f;
		WeaponNameTime = 0.0f;
		break;
	case ESparkEvent::PlayerHurt:
		SinceHurt = 0.0f;
		break;
	case ESparkEvent::ArenaStart:
	{
		const int32 Waves = FMath::RoundToInt(Value);
		ShowMoment(Moment_Lockdown, TEXT("LOCKDOWN"), Waves > 1 ? FString::Printf(TEXT("%d WAVES"), Waves) : FString());
		WaveFlash = 1.0f;
		break;
	}
	case ESparkEvent::WaveStart:
		WaveFlash = 1.0f;
		break;
	case ESparkEvent::ArenaClear:
		ShowMoment(Moment_Clear, TEXT("CLEAR"), TEXT("THE GATES OPEN"));
		break;
	case ESparkEvent::BossStart:
		ShowMoment(Moment_Boss, BossName, TEXT("IT HAS SEEN YOUR LIGHT"));
		bBossDown = false;
		BossIn = 0.0f;
		BossGhost = 1.0f;
		BossHealthShown = 1.0f;
		break;
	case ESparkEvent::BossPhase:
		BossHit = 1.0f;
		ShowNotice(Value > 2.5f ? TEXT("FINAL PHASE") : TEXT("PHASE TWO"));
		break;
	case ESparkEvent::BossDown:
		ShowMoment(Moment_BossDown, TEXT("WARDEN DOWN"), TEXT("THE DARK LETS GO"));
		bBossDown = true;
		SinceBossDown = 0.0f;
		break;
	case ESparkEvent::MoteCollected:
	{
		for (FFly& Fly : Flies)
		{
			if (!Fly.bActive)
			{
				Fly.bActive = true;
				Fly.From = Frame.PlayerScreen;
				Fly.T = 0.0f;
				break;
			}
		}
		break;
	}
	case ESparkEvent::CheckpointLit:
		ShowNotice(TEXT("CHECKPOINT"));
		break;
	case ESparkEvent::Die:
		SinceDeath = 0.0f;
		DeathColor = Light;
		break;
	case ESparkEvent::Respawn:
		RespawnFlash = 1.0f;
		break;
	case ESparkEvent::ChaseStart:
		ShowNotice(TEXT("RUN"));
		break;
	case ESparkEvent::SurgeStart:
		ShowNotice(TEXT("CLIMB"));
		break;
	case ESparkEvent::Hint:
	{
		static const TCHAR* Hints[] = { TEXT(""), TEXT("DASH THROUGH ENEMIES"), TEXT("HOLD JUMP TO GLIDE"), TEXT("LIGHT EVERY SOCKET"), TEXT("YOUR OWN COLOR CANNOT HURT YOU"), TEXT("THE GATE NEEDS ITS POWER CELLS") };
		const int32 Id = FMath::RoundToInt(Value);
		if (Id > 0 && Id < UE_ARRAY_COUNT(Hints))
		{
			ShowNotice(Hints[Id]);
		}
		break;
	}
	case ESparkEvent::CellCollected:
		ShowNotice(TEXT("POWER CELL"));
		break;
	case ESparkEvent::EnemyKilled:
		ChainPulse = 1.0f;
		++KillsSeen;
		break;
	case ESparkEvent::LumenGained:
		LumenPulse = 1.0f;
		LumenGain = (LumenGainTime < LumenGainShow ? LumenGain : 0) + FMath::RoundToInt(Value);
		LumenGainTime = 0.0f;
		break;
	case ESparkEvent::AugmentFound:
	{
		const int32 Found = FMath::RoundToInt(Value);
		if (SparkData::Augments().IsValidIndex(Found))
		{
			FoundAugment = Found;
			FoundTime = 0.0f;
			bTitleCut = true;
			if (MomentKind == Moment_Weapon)
			{
				MomentTime = 100.0f;   // "SCATTER ACQUIRED" makes way for the part itself
			}
		}
		break;
	}
	case ESparkEvent::LampLine:
		ShowLamp(FMath::RoundToInt(Value));
		break;
	case ESparkEvent::MirrorFlash:
		MirrorTime = 0.0f;
		break;
	default:
		break;
	}
}

void SSparkHud::ShowNotice(const TCHAR* Text)
{
	if (NoticeTime < NoticeLength)
	{
		if (NoticeQueue.Num() < 3 && Notice != Text && !NoticeQueue.Contains(Text))
		{
			NoticeQueue.Add(Text);
		}
		return;
	}
	Notice = Text;
	NoticeTime = 0.0f;
}

void SSparkHud::ShowLamp(int32 Number)
{
	// One line at a time: the next waits until this one has been read.
	if (LampTime < LampLength)
	{
		if (LampQueue.Num() < 4)
		{
			LampQueue.AddUnique(Number);
		}
		return;
	}
	const TCHAR* Said = SparkStory::Line(FSparkFlow::Level(), Number);
	if (!Said || Said[0] == 0)
	{
		return;
	}
	LampText = Said;
	LampSpeaker = SparkStory::Speaker(FSparkFlow::Level());
	LampLength = LampText.Len() * LampPerChar + LampHold;
	LampTime = 0.0f;
}

void SSparkHud::ShowMoment(int32 Kind, const FString& Text, const FString& Sub, int32 Weapon)
{
	MomentKind = FMath::Clamp(Kind, 0, Moment_Num - 1);
	MomentText = Text;
	MomentSub = Sub;
	MomentWeapon = Weapon;
	MomentTime = 0.0f;
}

void SSparkHud::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SLeafWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	// Slate can tick a widget more than once in an engine frame (a capture draws the UI twice): time moves once.
	static uint64 TickedFrame = 0;
	if (TickedFrame == GFrameCounter)
	{
		return;
	}
	TickedFrame = GFrameCounter;
	// Engine frame time rather than Slate's wall clock, so fixed-step captures animate at the right speed.
	Advance(FMath::Clamp(static_cast<float>(FApp::GetDeltaTime()), 0.0f, 0.1f));
	Invalidate(EInvalidateWidgetReason::Paint);
}

void SSparkHud::Advance(float DeltaTime)
{
	HudTime += DeltaTime;
	MomentTime += DeltaTime;
	SinceDeath += DeltaTime;
	SinceHurt += DeltaTime;
	WeaponNameTime += DeltaTime;
	FoundTime += DeltaTime;
	LampTime += DeltaTime;
	MirrorTime += DeltaTime;
	LumenGainTime += DeltaTime;
	if (FoundTime >= AugmentLength)
	{
		NoticeTime += DeltaTime;   // a notice waits while a found part holds the screen
	}
	if (LampTime >= LampLength && LampQueue.Num() > 0)
	{
		const int32 Waiting = LampQueue[0];
		LampQueue.RemoveAt(0);
		ShowLamp(Waiting);
	}
	if (!Frame.bValid || Frame.bHub)
	{
		return;
	}

	// Lumen ticks up to the real number.
	{
		const float Lumen = static_cast<float>(Frame.Lumen);
		if (ShownLumen < 0.0f)
		{
			ShownLumen = Lumen;
		}
		ShownLumen = FMath::Lerp(ShownLumen, Lumen, 1.0f - FMath::Exp(-9.0f * DeltaTime));
		if (FMath::Abs(ShownLumen - Lumen) < 1.0f)
		{
			ShownLumen = Lumen;
		}
		LumenPulse = FMath::Max(0.0f, LumenPulse - DeltaTime * 2.6f);
	}

	Light = Mix(Light, LightColor(Frame.Polarity), 1.0f - FMath::Exp(-14.0f * DeltaTime));
	SwitchBloom = FMath::Max(0.0f, SwitchBloom - DeltaTime * 2.4f);
	RespawnFlash = FMath::Max(0.0f, RespawnFlash - DeltaTime * 4.0f);
	MotePulse = FMath::Max(0.0f, MotePulse - DeltaTime * 2.8f);
	ChainPulse = FMath::Max(0.0f, ChainPulse - DeltaTime * 3.5f);
	// The chain counter lingers a moment after the chain ends.
	if (Frame.Chain >= 2)
	{
		ChainShown = Frame.Chain;
		ChainShow = 1.6f;
	}
	else
	{
		ChainShow = FMath::Max(0.0f, ChainShow - DeltaTime);
	}

	// Title: fades in, holds until the player moves, then makes room for the live HUD.
	TitleIn = Phase(HudTime, 0.25f, TitleFadeIn);
	if (Frame.Speed > 80.0f)
	{
		if (!bMoved)
		{
			bUsed[Hint_Move] = true;
			UsedTime[Hint_Move] = HintShown[Hint_Move];
		}
		bMoved = true;
	}
	const float Hold = bFirstRun ? TitleHoldFirst : TitleHoldAgain;
	if ((bMoved && HudTime > Hold) || HudTime > TitleMaxHold || bTitleCut)
	{
		// A part found while the place's name is still up: the name leaves at once, the part has the screen.
		TitleOut = FMath::Min(1.0f, TitleOut + DeltaTime / (bTitleCut ? 0.25f * TitleFadeOut : TitleFadeOut));
	}
	HudIn = Smooth(Phase(TitleOut, 0.25f, 0.75f));

	// Controls: a few rows at a time. Each leaves once its move has been used, and the next one comes up.
	static_assert(Hint_Num == NumHints, "one slot per row of the controls list");
	if (bHints && HudIn > 0.0f)
	{
		const bool bCanSkill = Frame.Energy >= 1.0f;
		const bool bSecondWeapon = HasAbility(ESparkAbility::Scatter) || HasAbility(ESparkAbility::Lance);
		int32 Slot = 0;
		bool bAnyLeft = false;
		for (int32 i = 0; i < NumHints; ++i)
		{
			if (bHintDone[i])
			{
				continue;
			}
			bAnyLeft = true;
			// A move the robot has no part for is not taught (it comes up once the part is found). The skills
			// wait for a charge to spend, the weapon row for a second weapon, the rest for a free place.
			const bool bSkill = i >= Hint_Nova && i <= Hint_Swarm;
			const bool bHasPart = HintNeeds[i] < 0 || (Frame.Abilities & (1u << HintNeeds[i])) != 0;
			const bool bRelevant = bHasPart && (!bSkill || bCanSkill) && (i != Hint_Weapon || bSecondWeapon);
			if (HintShown[i] <= 0.0f && (!bRelevant || Slot >= HintRowsShown))
			{
				continue;
			}
			const bool bNew = HintShown[i] <= 0.0f;
			HintShown[i] += DeltaTime;
			const bool bLeave = HintShown[i] > (i == Hint_Restart ? HintRestartShow : HintMaxShow)
				|| (bUsed[i] && HintShown[i] > HintMinShow && HintShown[i] > UsedTime[i] + HintAfterUse);
			HintAlpha[i] = FMath::Clamp(HintAlpha[i] + (bLeave ? -DeltaTime / 0.5f : DeltaTime / 0.5f), 0.0f, 1.0f);
			if (bLeave && HintAlpha[i] <= 0.0f)
			{
				bHintDone[i] = true;
				HintsSeen[i] = true;
				continue;
			}
			HintSlot[i] = bNew ? static_cast<float>(Slot) : FMath::Lerp(HintSlot[i], static_cast<float>(Slot), 1.0f - FMath::Exp(-10.0f * DeltaTime));
			++Slot;
		}
		bHints = bAnyLeft;
	}

	// Health: a lost cell shatters, a regained one flashes.
	{
		const int32 Health = FMath::Clamp(Frame.Health, 0, MaxCells);
		if (ShownHealth < 0)
		{
			ShownHealth = Health;
		}
		for (int32 k = 0; k < MaxCells; ++k)
		{
			CellLost[k] += DeltaTime;
			CellGain[k] = FMath::Max(0.0f, CellGain[k] - DeltaTime * 2.5f);
		}
		for (int32 k = Health; k < ShownHealth; ++k)
		{
			CellLost[k] = 0.0f;
		}
		for (int32 k = ShownHealth; k < Health; ++k)
		{
			CellGain[k] = 1.0f;
		}
		ShownHealth = Health;
	}

	// Energy: a flash when a charge completes; the edges cool while overdrive runs.
	{
		const int32 Charges = FMath::Clamp(FMath::FloorToInt(Frame.Energy + 0.001f), 0, MaxCharges);
		if (ShownCharges < 0)
		{
			ShownCharges = Charges;
		}
		for (int32 k = ShownCharges; k < Charges; ++k)
		{
			EnergyFlash[k] = 1.0f;
		}
		ShownCharges = Charges;
		for (float& Flash : EnergyFlash)
		{
			Flash = FMath::Max(0.0f, Flash - DeltaTime * 2.2f);
		}
		for (float& Flash : SkillFlash)
		{
			Flash = FMath::Max(0.0f, Flash - DeltaTime * 3.0f);
		}
		OverdriveIn = FMath::Clamp(OverdriveIn + (Frame.OverdriveLeft > 0.0f ? DeltaTime / 0.25f : -DeltaTime / 0.5f), 0.0f, 1.0f);
	}

	// Weapon, lance, grapple and aim.
	{
		if (ShownWeapon != Frame.Weapon)
		{
			if (ShownWeapon >= 0)
			{
				WeaponFlash = 1.0f;
				WeaponNameTime = 0.0f;
			}
			ShownWeapon = Frame.Weapon;
		}
		WeaponFlash = FMath::Max(0.0f, WeaponFlash - DeltaTime * 2.5f);

		const bool bFull = Frame.LanceCharge >= 0.999f;
		if (bFull && !bLanceFull)
		{
			LanceSnap = 1.0f;
		}
		bLanceFull = bFull;
		LanceSnap = FMath::Max(0.0f, LanceSnap - DeltaTime * 3.0f);

		const bool bReady = Frame.GrappleCooldown <= 0.001f;
		if (bReady && !bGrappleReady)
		{
			GrappleFlash = 1.0f;
		}
		bGrappleReady = bReady;
		GrappleFlash = FMath::Max(0.0f, GrappleFlash - DeltaTime * 3.0f);

		const bool bAim = Frame.bHasAim && !Frame.bDead && !Frame.bFinished;
		AimReticle = FMath::Clamp(AimReticle + (bAim && Frame.bGamepadAim ? DeltaTime / 0.12f : -DeltaTime / 0.2f), 0.0f, 1.0f);
		AimLine = FMath::Clamp(AimLine + (bAim && !Frame.bGamepadAim ? DeltaTime / 0.12f : -DeltaTime / 0.2f), 0.0f, 1.0f);
	}

	// Combo and score: the counter lingers a moment after the combo ends; the score counts up.
	{
		if (Frame.Combo >= 2)
		{
			if (Frame.Combo > ComboShown)
			{
				ComboPulse = 1.0f;
			}
			ComboShown = Frame.Combo;
			ComboShow = 0.8f;
		}
		else
		{
			ComboShow = FMath::Max(0.0f, ComboShow - DeltaTime);
			if (ComboShow <= 0.0f)
			{
				ComboShown = 0;
			}
		}
		ComboPulse = FMath::Max(0.0f, ComboPulse - DeltaTime * 4.0f);
		BestComboSeen = FMath::Max(BestComboSeen, Frame.Combo);

		if (Frame.Score > LastScore)
		{
			ScorePulse = 1.0f;
		}
		LastScore = Frame.Score;
		ScorePulse = FMath::Max(0.0f, ScorePulse - DeltaTime * 3.0f);
		ShownScore = FMath::Lerp(ShownScore, static_cast<float>(Frame.Score), 1.0f - FMath::Exp(-10.0f * DeltaTime));
		if (FMath::Abs(ShownScore - Frame.Score) < 1.0f)
		{
			ShownScore = static_cast<float>(Frame.Score);
		}
	}

	// Arena: the wave readout comes in once "LOCKDOWN" has had its moment.
	{
		if (Frame.bArena)
		{
			ShownWave = Frame.Wave;
			ShownWaves = Frame.Waves;
			ShownEnemies = Frame.EnemiesLeft;
		}
		const bool bShow = Frame.bArena && !(MomentKind == Moment_Lockdown && MomentTime < 0.9f);
		ArenaIn = FMath::Clamp(ArenaIn + (bShow ? DeltaTime / 0.4f : -DeltaTime / 0.5f), 0.0f, 1.0f);
		WaveFlash = FMath::Max(0.0f, WaveFlash - DeltaTime * 1.8f);
	}

	// Boss: the bar grows in; the ghost waits after a hit, then drains to the real health.
	{
		if (bBossDown)
		{
			SinceBossDown += DeltaTime;
			BossHealthShown = 0.0f;
			if (!Frame.bBoss && SinceBossDown > BossFinale)
			{
				bBossDown = false;
				BossIn = 0.0f;
			}
		}
		else if (Frame.bBoss)
		{
			const float Health = FMath::Clamp(Frame.BossHealth, 0.0f, 1.0f);
			if (BossIn <= 0.0f)
			{
				BossGhost = Health;
				BossHealthShown = Health;
			}
			// The name has its moment across the screen first; then the bar grows in under it.
			if (!(MomentKind == Moment_Boss && MomentTime < BossBarDelay))
			{
				BossIn = FMath::Min(1.0f, BossIn + DeltaTime / 1.1f);
			}
			if (Health < BossHealthShown - 0.0005f)
			{
				BossGhostHold = BossGhostWait;
			}
			BossHealthShown = Health;
			BossPhaseShown = FMath::Clamp(Frame.BossPhase, 1, 3);
		}
		else
		{
			BossIn = FMath::Max(0.0f, BossIn - DeltaTime / 0.5f);
		}
		BossGhostHold = FMath::Max(0.0f, BossGhostHold - DeltaTime);
		if (BossGhost < BossHealthShown)
		{
			BossGhost = BossHealthShown;
		}
		else if (BossGhostHold <= 0.0f)
		{
			BossGhost = FMath::Max(BossHealthShown, BossGhost - DeltaTime * BossGhostDrain);
		}
		BossHit = FMath::Max(0.0f, BossHit - DeltaTime * 2.2f);
	}

	// Dash: empties at once, refills with a flash and a ripple.
	if (Frame.bHasDash)
	{
		if (!bHadDash)
		{
			DashFlash = 1.0f;
			DashRipple = 0.0f;
		}
		DashFill = FMath::Min(1.0f, DashFill + DeltaTime / 0.16f);
	}
	else
	{
		DashFill = FMath::Max(0.0f, DashFill - DeltaTime / 0.07f);
	}
	bHadDash = Frame.bHasDash;
	DashFlash = FMath::Max(0.0f, DashFlash - DeltaTime * 3.2f);
	DashRipple = FMath::Min(1.0f, DashRipple + DeltaTime / 0.45f);

	// Motes: the counter ticks when the spark arrives.
	bool bFlying = false;
	for (FFly& Fly : Flies)
	{
		if (Fly.bActive)
		{
			Fly.T += DeltaTime / FlyTime;
			if (Fly.T >= 1.0f)
			{
				Fly.bActive = false;
				ShownMotes = FMath::Min(ShownMotes + 1, Frame.Motes);
				MotePulse = 1.0f;
			}
			else
			{
				bFlying = true;
			}
		}
	}
	if (!bFlying && ShownMotes != Frame.Motes)
	{
		ShownMotes = Frame.Motes;
		MotePulse = 1.0f;
	}
	if (!bAllMotesAnnounced && Frame.MoteTotal > 0 && ShownMotes >= Frame.MoteTotal)
	{
		bAllMotesAnnounced = true;
		ShowNotice(TEXT("EVERY MOTE FOUND"));
	}

	if (NoticeTime >= NoticeLength && NoticeQueue.Num() > 0)
	{
		Notice = NoticeQueue[0];
		NoticeQueue.RemoveAt(0);
		NoticeTime = 0.0f;
	}

	if (Frame.bFinished && !bFinished)
	{
		bFinished = true;
		SinceFinish = 0.0f;
		FinalTime = Frame.RunTime;
		FinalMotes = Frame.Motes;
		FinalTotal = Frame.MoteTotal;
		FinalDeaths = Frame.Deaths;
		// The frame's own counts when the game fills them; what the HUD saw go by otherwise.
		FinalKills = FMath::Max(Frame.Kills, KillsSeen);
		FinalBestCombo = FMath::Max(Frame.BestCombo, BestComboSeen);
		FinalScore = Frame.Score;
		FinalLumen = FMath::Max(Frame.LumenRun, 0);
		ParSeconds = FMath::Max(ParMinimum, FMath::RoundToFloat(Frame.LevelWidth * ParSecondsPerCell / 5.0f) * 5.0f);
	}
	if (bFinished)
	{
		SinceFinish += DeltaTime;
	}
}

float SSparkHud::DeathAmount() const
{
	// A quick double flicker, like a tube failing, then gone.
	if (SinceDeath > 0.9f)
	{
		return 0.0f;
	}
	float Amount = FMath::Exp(-5.0f * SinceDeath);
	if (SinceDeath > 0.05f && SinceDeath < 0.085f)
	{
		Amount *= 0.3f;
	}
	if (SinceDeath > 0.14f && SinceDeath < 0.165f)
	{
		Amount *= 0.55f;
	}
	return Amount;
}

float SSparkHud::HurtAmount() const
{
	// Hard on, a single stutter, then gone.
	const float T = FMath::Min(SinceHurt, Frame.SinceHurt);
	if (T > 0.7f)
	{
		return 0.0f;
	}
	return FMath::Exp(-6.5f * T) * (T > 0.06f && T < 0.1f ? 0.45f : 1.0f);
}

// ---------------------------------------------------------------------------------------------
// Painting

int32 SSparkHud::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	if (!FSlateApplication::IsInitialized() || !FSlateApplication::Get().GetRenderer())
	{
		return LayerId;
	}

	if (Frame.bHub)
	{
		return LayerId;   // the hub has its own screens
	}

	const FVector2f Screen = AllottedGeometry.GetLocalSize();
	int32 Layer = LayerId;
	// Glows and the vignette reach past the edges: keep them inside the viewport (matters in the editor).
	OutDrawElements.PushClip(FSlateClippingZone(AllottedGeometry));
	{
		FPainter P(AllottedGeometry, OutDrawElements, LayerId, BoxBrush, Fonts, Tracking, Glyphs, GlyphScale);
		if (Frame.Shade > 0.01f)
		{
			// A soft dark band along the top and the bottom, so thin white type holds against a bright place.
			const FLinearColor Dark(0.008f, 0.012f, 0.02f, 0.62f * Frame.Shade);
			const FLinearColor Clear(0.008f, 0.012f, 0.02f, 0.0f);
			const float Top = 170.0f, Bottom = 300.0f;
			const FVector2f A[4] = { FVector2f(0.0f, 0.0f), FVector2f(Screen.X, 0.0f), FVector2f(Screen.X, Top), FVector2f(0.0f, Top) };
			const FLinearColor Ac[4] = { Dark, Dark, Clear, Clear };
			P.Poly(A, Ac, 4);
			const FVector2f B[4] = { FVector2f(0.0f, Screen.Y - Bottom), FVector2f(Screen.X, Screen.Y - Bottom), FVector2f(Screen.X, Screen.Y), FVector2f(0.0f, Screen.Y) };
			const FLinearColor Bc[4] = { Clear, Clear, Dark, Dark };
			P.Poly(B, Bc, 4);
		}
		PaintEdges(P, Screen);
		PaintLive(P, Screen);
		PaintLamp(P, Screen);
		PaintNotice(P, Screen);
		PaintMoment(P, Screen);
		PaintAugment(P, Screen);
		PaintTitle(P, Screen);
		PaintFinish(P, Screen);
		// The painter flushes its last batch when it goes out of scope, before the clip is popped.
		Layer = P.Layer + 1;
	}
	OutDrawElements.PopClip();
	return Layer;
}

void SSparkHud::PaintEdges(FPainter& P, const FVector2f& Screen) const
{
	// The edges of the screen: death (the light's own color), overdrive (cool), the last cell of
	// health (a slow red pulse) and a hit (a short hard red one).
	const float Death = DeathAmount();
	if (Death > 0.002f)
	{
		P.Vignette(Screen, DeathColor, DeathPeak * Death, 0.35f);
		P.Box(FVector2f::ZeroVector, Screen, WithAlpha(DeathColor, 0.06f * Death), 0.0f);
	}
	const float Live = HudIn * (bFinished ? 1.0f - Phase(SinceFinish, 0.0f, 0.5f) : 1.0f);
	const FLinearColor Red = Srgb(HurtRed);
	P.Vignette(Screen, Srgb(OverdriveIce), 0.2f * OverdriveIn * Live, 0.5f);
	if (Frame.bValid && Frame.Health == 1 && !Frame.bDead)
	{
		P.Vignette(Screen, Red, (0.1f + 0.16f * (0.5f + 0.5f * FMath::Sin(HudTime * LowHealthPulse))) * Live, 0.5f);
	}
	if (bBossDown && SinceBossDown < 1.0f)
	{
		// The boss dies: the whole screen takes the light for a breath.
		const float Flash = FMath::Exp(-5.0f * SinceBossDown);
		P.Box(FVector2f::ZeroVector, Screen, White(0.2f * Flash), 0.0f);
		P.Vignette(Screen, Light, 0.45f * Flash, 0.35f);
	}
	const float Hurt = HurtAmount();
	if (Hurt > 0.002f)
	{
		P.Vignette(Screen, Red, 0.75f * Hurt, 0.45f);
		P.Box(FVector2f::ZeroVector, Screen, WithAlpha(Red, 0.05f * Hurt), 0.0f);
	}
	if (MirrorTime < MirrorLength)
	{
		// The mirror plate threw a hit back: a hard glint at the robot, gone in a blink.
		const FVector2f At = Frame.PlayerScreen * Screen;
		const float U = MirrorTime / MirrorLength;
		const float Glint = 1.0f - U;
		const float Out = EaseOut(U);
		P.Glow(At, 70.0f + 130.0f * Out, FLinearColor::White, 0.5f * Glint * Live);
		P.Ring(At, 28.0f + 80.0f * Out, 2.0f, White(0.9f * Glint * Live));
		P.FadeLine(At, 50.0f + 220.0f * Out, 2.0f, White(Glint * Live));
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			// Two slanted streaks, as on polished metal.
			const FVector2f Slant(0.62f * Side, -0.78f);
			const FVector2f Mid = At + FVector2f(Side * (16.0f + 30.0f * Out), 0.0f);
			P.Line(Mid - Slant * (26.0f + 40.0f * Out), Mid, 1.5f, White(0.0f), White(0.85f * Glint * Live));
			P.Line(Mid, Mid + Slant * (26.0f + 40.0f * Out), 1.5f, White(0.85f * Glint * Live), White(0.0f));
		}
	}
	if (RespawnFlash > 0.002f)
	{
		// The light re-forms where the robot comes back.
		const FVector2f At = Frame.PlayerScreen * Screen;
		const float Grow = 1.0f - RespawnFlash;
		P.Glow(At, 120.0f + 260.0f * Grow, Light, 0.3f * RespawnFlash);
		P.Ring(At, 30.0f + 150.0f * EaseOut(Grow), 1.5f, WithAlpha(Mix(Light, FLinearColor::White, 0.5f), 0.55f * RespawnFlash));
	}
}

void SSparkHud::PaintLive(FPainter& P, const FVector2f& Screen) const
{
	const float A = HudIn * (bFinished ? 1.0f - Phase(SinceFinish, 0.0f, 0.5f) : 1.0f);
	if (A <= 0.002f)
	{
		return;
	}

	// --- motes, top left ---
	{
		const float X = Margin;
		const float Y = TopY;
		const float Breath = 0.5f + 0.5f * FMath::Sin(HudTime * 2.1f);
		const FVector2f Icon(X + 12.0f, Y + 16.0f);
		P.Glow(FVector2f(X + 70.0f, Y + 30.0f), 190.0f, 90.0f, FLinearColor::Black, 0.45f * A);
		P.Glow(Icon, 22.0f + 16.0f * MotePulse, Light, A * (0.30f + 0.10f * Breath + 0.5f * MotePulse));
		P.Spark(Icon, 11.0f + 4.0f * MotePulse, White(A));
		const float Width = P.Text(FString::Printf(TEXT("%02d"), ShownMotes), Font_Count, X + 36.0f, Y + 30.0f - 3.0f * MotePulse, White(0.96f * A));
		P.Text(FString::Printf(TEXT("/ %02d"), Frame.MoteTotal), Font_CountTotal, X + 36.0f + Width + 10.0f, Y + 30.0f, White(0.5f * A));
		// The gauge: a hairline that fills with light.
		const float LineY = Y + 48.0f;
		const float Fraction = Frame.MoteTotal > 0 ? FMath::Clamp(static_cast<float>(ShownMotes) / Frame.MoteTotal, 0.0f, 1.0f) : 0.0f;
		const FVector2f Tip(X + GaugeWidth * Fraction, LineY);
		P.Line(FVector2f(X, LineY), FVector2f(X + GaugeWidth, LineY), 1.0f, White(0.2f * A), White(0.05f * A));
		P.Line(FVector2f(X, LineY), Tip, 1.5f, WithAlpha(Light, 0.55f * A), WithAlpha(Light, A));
		P.Glow(Tip, 9.0f + 8.0f * MotePulse, Light, A * (0.7f + 0.3f * MotePulse));
		P.Disc(Tip, 1.6f, White(A));
		P.Text(TEXT("MOTES"), Font_Label, X, LineY + 19.0f, White(0.46f * A));
		// Power cells, when the level has them: small lozenges that light as they are found.
		for (int32 i = 0; i < Frame.CellTotal; ++i)
		{
			const FVector2f At(X + 6.0f + 20.0f * i, LineY + 46.0f);
			const bool bHave = i < Frame.Cells;
			const FLinearColor Violet(0.75f, 0.5f, 1.0f);
			if (bHave)
			{
				P.Glow(At, 14.0f, Violet, 0.8f * A);
			}
			P.Ring(At, 5.0f, 1.2f, bHave ? WithAlpha(Mix(Violet, FLinearColor::White, 0.5f), A) : White(0.3f * A));
			if (bHave)
			{
				P.Disc(At, 2.6f, White(A));
			}
		}
		if (Frame.CellTotal > 0)
		{
			P.Text(TEXT("CELLS"), Font_Label, X + 20.0f * Frame.CellTotal + 6.0f, LineY + 49.0f, White(0.46f * A));
		}
	}

	PaintLumen(P, A);

	// --- chain, beside the robot: kills without touching the ground ---
	if (ChainShow > 0.0f && ChainShown >= 2)
	{
		const float Ac = A * FMath::Clamp(ChainShow / 0.4f, 0.0f, 1.0f);
		const FVector2f At(Frame.PlayerScreen.X * Screen.X, Frame.PlayerScreen.Y * Screen.Y - 86.0f - 10.0f * ChainPulse);
		const FLinearColor Hot = Mix(FLinearColor(1.0f, 0.45f, 0.12f), FLinearColor::White, 0.35f + 0.4f * ChainPulse);
		P.Glow(At - FVector2f(0.0f, 10.0f), 60.0f + 40.0f * ChainPulse, FLinearColor(1.0f, 0.4f, 0.1f), Ac * (0.25f + 0.45f * ChainPulse));
		P.Text(FString::Printf(TEXT("x%d"), ChainShown), Font_Count, At.X, At.Y, WithAlpha(Hot, Ac), 0.5f);
		P.Text(TEXT("CHAIN"), Font_Label, At.X, At.Y + 17.0f, White(0.7f * Ac), 0.5f);
	}

	// --- time, top right ---
	{
		const float X = Screen.X - Margin;
		const float Y = TopY;
		P.Glow(FVector2f(X - 70.0f, Y + 30.0f), 190.0f, 90.0f, FLinearColor::Black, 0.6f * A);
		P.Text(FormatTime(Frame.RunTime), Font_Timer, X, Y + 30.0f, White(0.9f * A), 1.0f);
		P.Line(FVector2f(X - GaugeWidth, Y + 48.0f), FVector2f(X, Y + 48.0f), 1.0f, White(0.05f * A), White(0.2f * A));
		P.Text(TEXT("TIME"), Font_Label, X, Y + 67.0f, White(0.46f * A), 1.0f);
	}

	PaintScore(P, Screen, A);
	PaintArena(P, Screen, A);
	PaintBoss(P, Screen, A);
	PaintCluster(P, Screen, A);
	PaintAim(P, Screen, A);
	PaintHints(P, Screen, A);

	// --- collected motes fly to the counter ---
	const FVector2f Target(Margin + 12.0f, TopY + 16.0f);
	for (const FFly& Fly : Flies)
	{
		if (!Fly.bActive)
		{
			continue;
		}
		const FVector2f From = Fly.From * Screen;
		const FVector2f Control = (From + Target) * 0.5f + FVector2f(-120.0f, -160.0f);
		const auto At = [&](float T)
		{
			T = FMath::Clamp(T, 0.0f, 1.0f);
			return From * ((1.0f - T) * (1.0f - T)) + Control * (2.0f * (1.0f - T) * T) + Target * (T * T);
		};
		const float E = Smooth(FMath::Clamp(Fly.T, 0.0f, 1.0f));
		for (int32 k = 8; k >= 1; --k)
		{
			const float Tail0 = 1.0f - k / 9.0f;
			const float Tail1 = 1.0f - (k - 1) / 9.0f;
			P.Line(At(E - k * 0.025f), At(E - (k - 1) * 0.025f), 2.2f * Tail1, WithAlpha(Light, 0.7f * Tail0 * A), WithAlpha(Light, 0.7f * Tail1 * A));
		}
		const FVector2f Head = At(E);
		P.Glow(Head, 20.0f, Light, 0.8f * A);
		P.Spark(Head, 8.0f, White(A), E * 3.0f);
	}
}

void SSparkHud::PaintScore(FPainter& P, const FVector2f& Screen, float A) const
{
	const FLinearColor Hot = Srgb(HotOrange);
	const FLinearColor Red = Srgb(HurtRed);

	// --- score, beside the time ---
	{
		const float X = Screen.X - Margin - GaugeWidth - 40.0f;
		const float Y = TopY;
		P.Glow(FVector2f(X - 60.0f, Y + 30.0f), 170.0f, 90.0f, FLinearColor::Black, 0.6f * A);
		P.Text(FString::Printf(TEXT("%06d"), FMath::Max(FMath::RoundToInt(ShownScore), 0)), Font_Timer, X, Y + 30.0f - 2.0f * ScorePulse,
			WithAlpha(Mix(FLinearColor::White, Hot, 0.5f * ScorePulse), A * (0.9f + 0.1f * ScorePulse)), 1.0f);
		P.Line(FVector2f(X - 132.0f, Y + 48.0f), FVector2f(X, Y + 48.0f), 1.0f, White(0.05f * A), White(0.2f * A));
		P.Text(TEXT("SCORE"), Font_Label, X, Y + 67.0f, White(0.46f * A), 1.0f);
	}

	// --- combo, under the time: hotter and less steady as it climbs ---
	if (ComboShow > 0.0f && ComboShown >= 2)
	{
		const float Heat = FMath::Clamp((ComboShown - 2) / 18.0f, 0.0f, 1.0f);
		const float Ac = A * FMath::Clamp(ComboShow / 0.4f, 0.0f, 1.0f);
		FLinearColor Color = Heat < 0.5f ? Mix(FLinearColor::White, Hot, Heat * 2.0f) : Mix(Hot, Red, (Heat - 0.5f) * 1.6f);
		Color = Mix(Color, FLinearColor::White, 0.7f * ComboPulse);
		const float Shake = (0.3f + 2.4f * Heat) * (0.35f + ComboPulse);
		const float X = Screen.X - Margin;
		const float Y = TopY + 150.0f;
		const FVector2f At(X + FMath::Sin(HudTime * 61.0f) * Shake, Y + FMath::Sin(HudTime * 47.0f + 1.3f) * Shake - 5.0f * ComboPulse);
		P.Glow(FVector2f(X - 70.0f, Y - 12.0f), 210.0f, 96.0f, FLinearColor::Black, 0.5f * Ac);
		P.Glow(FVector2f(X - 46.0f, Y - 20.0f), 64.0f + 50.0f * Heat + 40.0f * ComboPulse, Heat < 0.5f ? Hot : Red, Ac * (0.12f + 0.3f * Heat + 0.4f * ComboPulse));
		const float Width = P.Text(FString::FromInt(ComboShown), Font_Combo, At.X, At.Y, WithAlpha(Color, Ac), 1.0f);
		P.Text(TEXT("x"), Font_Count, At.X - Width - 5.0f, At.Y, WithAlpha(Color, 0.8f * Ac), 1.0f);
		// What is left of its time.
		const float Left = FMath::Clamp(Frame.Combo >= 2 ? Frame.ComboLeft : 0.0f, 0.0f, 1.0f);
		const FVector2f Tip(X - GaugeWidth * Left, Y + 18.0f);
		P.Line(FVector2f(X - GaugeWidth, Y + 18.0f), FVector2f(X, Y + 18.0f), 1.0f, White(0.05f * Ac), White(0.2f * Ac));
		P.Line(Tip, FVector2f(X, Y + 18.0f), 2.0f, WithAlpha(Color, 0.5f * Ac), WithAlpha(Color, Ac));
		P.Disc(Tip, 1.6f, White(Ac));
		P.Text(TEXT("COMBO"), Font_Label, X, Y + 37.0f, White(0.5f * Ac), 1.0f);
	}
}

void SSparkHud::PaintArena(FPainter& P, const FVector2f& Screen, float Alpha) const
{
	const float A = Alpha * Smooth(ArenaIn);
	if (A <= 0.002f)
	{
		return;
	}
	// "WAVE 2 / 3", a hairline, one pip per enemy left. Under the boss bar when there is one.
	const FLinearColor Red = Srgb(HurtRed);
	const float CenterX = 0.5f * Screen.X;
	const float Y = TopY + (BossIn > 0.0f ? 70.0f : 0.0f);
	P.Glow(FVector2f(CenterX, Y + 30.0f), 250.0f, 84.0f, FLinearColor::Black, 0.5f * A);
	P.Glow(FVector2f(CenterX, Y + 24.0f), 220.0f, 40.0f, Red, 0.5f * WaveFlash * A);
	P.Text(FString::Printf(TEXT("WAVE %d / %d"), ShownWave, ShownWaves), Font_Notice, CenterX, Y + 16.0f, White(A), 0.5f, 10.0f * WaveFlash);
	P.FadeLine(FVector2f(CenterX, Y + 30.0f), 110.0f + 90.0f * WaveFlash, 1.0f, WithAlpha(Mix(Red, FLinearColor::White, 0.25f + 0.75f * WaveFlash), 0.95f * A));
	const int32 Pips = FMath::Clamp(ShownEnemies, 0, 20);
	const FLinearColor PipColor = WithAlpha(Mix(Red, FLinearColor::White, 0.5f), A);
	for (int32 i = 0; i < Pips; ++i)
	{
		const FVector2f At(CenterX + (i - 0.5f * (Pips - 1)) * 14.0f, Y + 47.0f);
		P.Glow(At, 8.0f, Red, 0.5f * A);
		P.Diamond(At, 3.5f, PipColor, true);
	}
	P.Text(ShownEnemies > 0 ? FString::Printf(TEXT("%d LEFT"), ShownEnemies) : FString(TEXT("INCOMING")), Font_Label, CenterX, Y + 71.0f, White(0.55f * A), 0.5f);
}

void SSparkHud::PaintBoss(FPainter& P, const FVector2f& Screen, float Alpha) const
{
	if (BossIn <= 0.002f)
	{
		return;
	}
	const float Gone = bBossDown ? Phase(SinceBossDown, 0.9f, 0.6f) : 0.0f;
	const float A = Alpha * FMath::Clamp(BossIn * 3.0f, 0.0f, 1.0f) * (1.0f - Gone);
	if (A <= 0.002f)
	{
		return;
	}
	const FLinearColor Red = Srgb(HurtRed);
	const float Grow = EaseOut(BossIn);
	const float CenterX = 0.5f * Screen.X + FMath::Sin(HudTime * 71.0f) * 5.0f * BossHit;   // a phase change shakes it
	const float Y = TopY + 28.0f;
	const float Half = BossHalfWidth * Grow;
	const float X0 = CenterX - Half;
	const float X1 = CenterX + Half;
	const FVector2f Left(X0, Y);
	const FVector2f Right(X1, Y);
	const FVector2f Fill(X0 + 2.0f * Half * BossHealthShown, Y);
	const FVector2f Ghost(X0 + 2.0f * Half * FMath::Max(BossGhost, BossHealthShown), Y);

	P.Glow(FVector2f(CenterX, Y - 8.0f), 500.0f, 74.0f, FLinearColor::Black, 0.55f * A);
	P.Text(BossName, Font_Notice, CenterX, Y - 16.0f, White(A), 0.5f, 14.0f * (1.0f - Grow));
	P.Text(FString::Printf(TEXT("PHASE %d"), BossPhaseShown), Font_Label, X0, Y - 16.0f,
		WithAlpha(Mix(Red, FLinearColor::White, 0.5f + 0.5f * BossHit), (0.6f + 0.4f * BossHit) * A * Phase(BossIn, 0.5f, 0.5f)));
	// Three pips: the phases reached, the current one lit.
	for (int32 i = 0; i < 3; ++i)
	{
		const FVector2f At(X1 - 5.0f - (2 - i) * 15.0f, Y - 20.0f);
		const bool bReached = i < BossPhaseShown;
		const bool bNow = i == BossPhaseShown - 1;
		if (bNow)
		{
			P.Glow(At, 12.0f + 14.0f * BossHit, Red, A);
		}
		P.Diamond(At, bNow ? 4.5f : 3.5f, bReached ? WithAlpha(Mix(Red, FLinearColor::White, bNow ? 0.6f : 0.2f), A) : White(0.35f * A), bReached);
	}
	// The bar: a track, the damage ghost trailing the real value, the fill, a bright tip.
	P.Line(Left, Right, BossBar, White(0.14f * A), White(0.14f * A));
	P.Line(Fill, Ghost, BossBar, White(0.8f * A), White(0.8f * A));
	P.Line(Left, Fill, BossBar, WithAlpha(Red, 0.9f * A), WithAlpha(Mix(Red, FLinearColor::White, 0.3f), A));
	if (BossHit > 0.0f)
	{
		P.Line(Left, Fill, BossBar, White(0.9f * BossHit * A), White(0.9f * BossHit * A));
		P.Glow(FVector2f(CenterX, Y), Half + 60.0f, 40.0f, Red, 0.6f * BossHit * A);
	}
	if (BossHealthShown > 0.0f)
	{
		P.Glow(Fill, 16.0f, Red, 0.9f * A);
		P.Line(Fill - FVector2f(0.0f, 7.0f), Fill + FVector2f(0.0f, 7.0f), 1.5f, White(A), White(A));
	}
	P.Line(Left + FVector2f(-5.0f, -7.0f), Left + FVector2f(-5.0f, 7.0f), 1.0f, White(0.55f * A), White(0.55f * A));
	P.Line(Right + FVector2f(5.0f, -7.0f), Right + FVector2f(5.0f, 7.0f), 1.0f, White(0.55f * A), White(0.55f * A));
	// Phase marks: a notch in the bar at each third.
	for (int32 i = 1; i < 3; ++i)
	{
		const FVector2f At(X0 + 2.0f * Half * i / 3.0f, Y);
		P.Line(At - FVector2f(0.0f, 4.0f), At + FVector2f(0.0f, 4.0f), 2.0f, WithAlpha(Srgb(0x030509), A), WithAlpha(Srgb(0x030509), A));
		P.Diamond(At + FVector2f(0.0f, 10.0f), 2.5f, White(0.7f * A), true);
	}
	// The finale: the bar bursts into light and its pieces drift apart.
	if (bBossDown && SinceBossDown < BossFinale)
	{
		const float U = SinceBossDown / BossFinale;
		const float Burst = EaseOut(U);
		const float Flash = FMath::Exp(-4.0f * SinceBossDown);
		P.Glow(FVector2f(CenterX, Y), Half + 200.0f * Burst, 60.0f + 80.0f * Burst, FLinearColor::White, 0.7f * Flash * Alpha);
		P.FadeLine(FVector2f(CenterX, Y), Half + 500.0f * Burst, 2.0f, White(Flash * Alpha));
		const FLinearColor Piece = WithAlpha(Mix(Red, FLinearColor::White, 0.6f), (1.0f - U) * Alpha);
		for (int32 j = 0; j < 12; ++j)
		{
			const float X = X0 + (j + 0.5f) / 12.0f * 2.0f * Half;
			const float Drift = ((j % 2) != 0 ? 1.0f : -1.0f) * (10.0f + 5.0f * (j % 3)) * Burst * 4.0f;
			P.Line(FVector2f(X - 14.0f, Y + Drift), FVector2f(X + 14.0f, Y + Drift * 1.2f), 2.0f, Piece, Piece);
		}
	}
}

void SSparkHud::PaintCluster(FPainter& P, const FVector2f& Screen, float A) const
{
	const FLinearColor Lt = Mix(Light, FLinearColor::White, 0.45f);
	const FLinearColor Cyan = LightColor(ESparkPolarity::Cyan);
	const FLinearColor Amber = LightColor(ESparkPolarity::Amber);
	const FLinearColor Red = Srgb(HurtRed);
	const FLinearColor Ice = Srgb(OverdriveIce);
	const FLinearColor Violet = Srgb(EnergyViolet);
	const FVector2f C(0.5f * Screen.X, Screen.Y - DashFromBottom);
	const float LabelY = C.Y + LabelDrop;
	const float Overdrive = FMath::Clamp(Frame.OverdriveLeft, 0.0f, 1.0f);
	P.Glow(C + FVector2f(0.0f, 6.0f), 660.0f, 92.0f, FLinearColor::Black, 0.62f * A);

	// What the robot carries decides what is here at all.
	const bool bDash = HasAbility(ESparkAbility::Dash);
	const bool bGrapple = HasAbility(ESparkAbility::Grapple);
	const bool bSkills = HasAbility(ESparkAbility::Nova) || HasAbility(ESparkAbility::Overdrive) || HasAbility(ESparkAbility::Swarm);

	// --- dash ring (with the fins) between the two light pips ---
	{
		if (bDash)
		{
			P.Glow(C, 30.0f + 14.0f * DashFlash, Light, A * FMath::Min(0.42f * DashFill + 0.6f * DashFlash, 1.0f));
			P.Ring(C, DashRadius, 1.5f, White(0.22f * A));
			P.Ring(C, DashRadius, 1.5f, WithAlpha(Lt, 0.95f * A), 0.0f, DashFill);
			P.Disc(C, 4.5f * DashFill + 3.0f * DashFlash, White(A * DashFill));
			if (DashRipple < 1.0f)
			{
				P.Ring(C, DashRadius + 24.0f * EaseOut(DashRipple), 1.2f, WithAlpha(Lt, 0.7f * A * (1.0f - DashRipple)));
			}
		}
		else
		{
			// A bare bulb: only its light, as a small spark between the pips.
			P.Glow(C, 20.0f, Light, 0.5f * A);
			P.Spark(C, 6.0f, White(0.9f * A));
		}
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			const FLinearColor& Pip = Side < 0 ? Cyan : Amber;
			const bool bOn = (Side < 0) == (Frame.Polarity == ESparkPolarity::Cyan);
			const FVector2f At = C + FVector2f(Side * PipOffset, 0.0f);
			P.Line(C + FVector2f(Side * (bDash ? 21.0f : 12.0f), 0.0f), At - FVector2f(Side * 10.0f, 0.0f), 1.0f, White(0.26f * A), White(0.06f * A));
			if (bOn)
			{
				P.Glow(At, 20.0f + 26.0f * SwitchBloom, Pip, A * (0.6f + 0.4f * SwitchBloom));
				P.Diamond(At, 5.5f + 1.5f * SwitchBloom, WithAlpha(Mix(Pip, FLinearColor::White, 0.55f), A), true);
				if (SwitchBloom > 0.0f)
				{
					P.Ring(At, 6.0f + 22.0f * EaseOut(1.0f - SwitchBloom), 1.0f, WithAlpha(Pip, 0.6f * A * SwitchBloom));
				}
			}
			else
			{
				P.Diamond(At, 4.5f, WithAlpha(Pip, 0.5f * A), false);
			}
		}
	}

	// --- the grapple (with the tether): an arc over the ring that closes as it recharges ---
	if (bGrapple)
	{
		const float Ready = 1.0f - FMath::Clamp(Frame.GrappleCooldown, 0.0f, 1.0f);
		const bool bFull = Ready >= 0.999f;
		const FVector2f Top = C - FVector2f(0.0f, 21.0f);
		P.Ring(C, 21.0f, 1.5f, White(0.2f * A), -GrappleArc, GrappleArc);
		P.Ring(C, 21.0f, 1.5f, bFull ? WithAlpha(Lt, 0.95f * A) : White(0.5f * A), -GrappleArc, -GrappleArc + 2.0f * GrappleArc * Ready);
		if (bFull)
		{
			P.Disc(Top, 1.8f, White(A));
		}
		P.Glow(Top, 18.0f, Light, 0.9f * A * GrappleFlash);
	}

	// --- overdrive: an arc under the ring that drains ---
	if (Overdrive > 0.0f)
	{
		P.Glow(C + FVector2f(0.0f, 21.0f), 20.0f, Ice, 0.6f * A);
		P.Ring(C, 21.0f, 2.0f, WithAlpha(Ice, A), 0.5f - 0.16f * Overdrive, 0.5f + 0.16f * Overdrive);
	}

	// --- health: cells of light, left of the ring; the last one left is the one nearest the ring ---
	{
		const int32 Cells = FMath::Clamp(Frame.MaxHealth, 0, MaxCells);
		const int32 Health = FMath::Clamp(Frame.Health, 0, Cells);
		const bool bLow = Health == 1 && !Frame.bDead;
		const float Pulse = 0.5f + 0.5f * FMath::Sin(HudTime * LowHealthPulse);
		for (int32 k = 0; k < Cells; ++k)
		{
			const FVector2f At = C - FVector2f(HealthStart + k * HealthPitch, 0.0f);
			if (k < Health)
			{
				const float Gain = CellGain[k];
				const FLinearColor Fill = bLow ? Mix(Red, FLinearColor::White, 0.2f + 0.4f * Pulse) : Mix(Light, FLinearColor::White, 0.82f);
				P.Glow(At, 17.0f + (bLow ? 10.0f * Pulse : 0.0f) + 14.0f * Gain, bLow ? Red : Light, A * FMath::Min((bLow ? 0.6f + 0.4f * Pulse : 0.5f) + 0.5f * Gain, 1.0f));
				P.Cell(At, 9.5f, 7.5f, -3.5f, WithAlpha(Fill, 0.97f * A));
				if (Gain > 0.0f)
				{
					P.Ring(At, 9.0f + 16.0f * EaseOut(1.0f - Gain), 1.2f, White(0.8f * A * Gain));
				}
				continue;
			}
			P.CellOutline(At, 9.5f, 7.5f, -3.5f, White(0.26f * A));
			const float T = CellLost[k];
			if (T < CellShatter)
			{
				// The cell flickers out like a failing tube and throws its shards.
				const float Flicker = T < 0.05f ? 1.0f : T < 0.09f ? 0.2f : T < 0.15f ? 0.85f : 0.7f * FMath::Exp(-12.0f * (T - 0.15f));
				const float U = T / CellShatter;
				P.Glow(At, 26.0f, Red, 0.9f * A * Flicker);
				P.Cell(At, 9.5f, 7.5f, -3.5f, WithAlpha(Mix(FLinearColor::White, Red, FMath::Min(U * 3.0f, 1.0f)), A * Flicker));
				const FLinearColor Shard = WithAlpha(Mix(Red, FLinearColor::White, 0.5f), A * (1.0f - U));
				for (int32 j = 0; j < 5; ++j)
				{
					const float Angle = -2.6f + j * 0.62f + k;
					const FVector2f Dir(FMath::Cos(Angle), FMath::Sin(Angle));
					const float Out = 9.0f + 38.0f * EaseOut(U);
					P.Line(At + Dir * Out, At + Dir * (Out + 7.0f * (1.0f - U)), 1.5f, Shard, Shard);
				}
			}
		}
		P.Text(TEXT("HEALTH"), Font_Label, C.X - HealthStart - 0.5f * (Cells - 1) * HealthPitch, LabelY,
			bLow ? WithAlpha(Mix(Red, FLinearColor::White, 0.45f), (0.6f + 0.4f * Pulse) * A) : White(0.46f * A), 0.5f);
	}

	// --- energy: the skill charges, right of the ring (once there is a halo to spend them on); each fills
	// smoothly and flashes when it is ready ---
	if (bSkills)
	{
		const int32 Charges = FMath::Clamp(Frame.MaxEnergy, 0, MaxCharges);
		for (int32 k = 0; k < Charges; ++k)
		{
			const FVector2f At = C + FVector2f(EnergyStart + k * EnergyPitch, 0.0f);
			const float F = FMath::Clamp(Frame.Energy - k, 0.0f, 1.0f);
			const bool bFull = F >= 0.999f;
			const float Flash = EnergyFlash[k];
			if (bFull)
			{
				P.Glow(At, 24.0f + 22.0f * Flash, Violet, A * (0.55f + 0.45f * Flash));
			}
			P.Cell(At, 18.0f, 5.5f, 2.5f, bFull ? WithAlpha(Mix(Violet, FLinearColor::White, 0.5f + 0.5f * Flash), 0.97f * A) : WithAlpha(Violet, 0.55f * A), 0.0f, F);
			P.CellOutline(At, 18.0f, 5.5f, 2.5f, bFull ? WithAlpha(Mix(Violet, FLinearColor::White, 0.6f), 0.9f * A) : White(0.28f * A));
			if (!bFull && F > 0.0f)
			{
				const float X = At.X - 18.0f + 36.0f * F;
				P.Line(FVector2f(X, At.Y - 5.5f), FVector2f(X, At.Y + 5.5f), 1.5f, White(0.9f * A), White(0.9f * A));
			}
			if (Flash > 0.0f)
			{
				P.FadeLine(At, 26.0f + 44.0f * EaseOut(1.0f - Flash), 1.5f, White(A * Flash));
				P.Ring(At, 12.0f + 26.0f * EaseOut(1.0f - Flash), 1.2f, WithAlpha(Mix(Violet, FLinearColor::White, 0.5f), 0.8f * A * Flash));
			}
		}
		P.Text(TEXT("ENERGY"), Font_Label, C.X + EnergyStart + 0.5f * (Charges - 1) * EnergyPitch, LabelY, White(0.46f * A), 0.5f);
	}

	// --- hairlines between the groups ---
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		if (Side > 0 && !bSkills)
		{
			continue;
		}
		const FVector2f At = C + FVector2f(Side * GroupGap, 0.0f);
		P.Line(At - FVector2f(0.0f, 16.0f), At, 1.0f, White(0.0f), White(0.2f * A));
		P.Line(At, At + FVector2f(0.0f, 16.0f), 1.0f, White(0.2f * A), White(0.0f));
	}

	// --- skills, far right: the halos the robot wears, lit when there is a charge to spend (each costs one) ---
	{
		static const ESparkAbility SkillAbility[3] = { ESparkAbility::Nova, ESparkAbility::Overdrive, ESparkAbility::Swarm };
		const bool bCan = Frame.Energy >= 1.0f;
		int32 Place = 0;
		for (int32 i = 0; i < 3; ++i)
		{
			if (!HasAbility(SkillAbility[i]))
			{
				continue;
			}
			const FVector2f At = C + FVector2f(SlotStart + Place * SlotPitch, -3.0f);
			++Place;
			const float Flash = SkillFlash[i];
			if (bCan || Flash > 0.0f)
			{
				P.Glow(At, 24.0f + 20.0f * Flash, Violet, A * FMath::Min((bCan ? 0.42f : 0.0f) + 0.6f * Flash, 1.0f));
			}
			SkillGlyph(P, i, At, bCan ? WithAlpha(Mix(Violet, FLinearColor::White, 0.65f + 0.35f * Flash), A) : White(0.3f * A));
			if (Flash > 0.0f)
			{
				P.Ring(At, 14.0f + 24.0f * EaseOut(1.0f - Flash), 1.2f, White(0.8f * A * Flash));
			}
			if (i == 1 && Overdrive > 0.0f)
			{
				// While it runs, a ring around the clock drains.
				P.Glow(At, 34.0f, Ice, 0.5f * A);
				P.Ring(At, 16.0f, 2.0f, WithAlpha(Ice, A), 0.0f, Overdrive);
			}
			Badge(P, Frame.bGamepadAim ? SkillPads[i] : SkillKeys[i], At.X + 19.0f, At.Y - 12.0f, Frame.bGamepadAim, (bCan ? 1.0f : 0.55f) * A);
			P.Text(SkillNames[i], Font_Tiny, At.X, LabelY, White((bCan ? 0.82f : 0.36f) * A), 0.5f);
		}
	}

	// --- weapons, far left: the emitters the robot carries (the pulse always), the one in hand lit ---
	const bool bCarried[3] = { true, HasAbility(ESparkAbility::Scatter), HasAbility(ESparkAbility::Lance) };
	const int32 Carried = 1 + (bCarried[1] ? 1 : 0) + (bCarried[2] ? 1 : 0);
	int32 WeaponPlace = 0;
	for (int32 i = 0; i < 3; ++i)
	{
		if (!bCarried[i])
		{
			continue;
		}
		const FVector2f At = C + FVector2f(-SlotStart - (Carried - 1 - WeaponPlace) * SlotPitch, -3.0f);
		++WeaponPlace;
		const bool bInHand = i == Frame.Weapon;
		const float Flash = bInHand ? WeaponFlash : 0.0f;
		if (bInHand)
		{
			P.Glow(At, 26.0f + 20.0f * Flash, Light, A * (0.5f + 0.5f * Flash));
			P.FadeLine(FVector2f(At.X, C.Y + 13.0f), 20.0f + 14.0f * Flash, 1.5f, WithAlpha(Lt, 0.95f * A));
		}
		WeaponGlyph(P, i, At, 1.0f, bInHand ? WithAlpha(Mix(Light, FLinearColor::White, 0.8f), A) : White(0.42f * A));
		if (Flash > 0.0f)
		{
			P.Ring(At, 14.0f + 24.0f * EaseOut(1.0f - Flash), 1.2f, White(0.8f * A * Flash));
		}
		if (!Frame.bGamepadAim)
		{
			Badge(P, WeaponKeys[i], At.X + 19.0f, At.Y - 12.0f, false, (bInHand ? 1.0f : 0.55f) * A);
		}
		P.Text(WeaponNames[i], Font_Tiny, At.X, LabelY, White((bInHand ? 0.9f : 0.36f) * A), 0.5f);
	}
}

void SSparkHud::PaintAim(FPainter& P, const FVector2f& Screen, float A) const
{
	const FLinearColor Lt = Mix(Light, FLinearColor::White, 0.45f);
	const FVector2f Aim = Frame.AimScreen * Screen;
	const FVector2f Robot = Frame.PlayerScreen * Screen;

	// --- the weapon's name at the robot, for a moment after a switch ---
	if (WeaponNameTime < 0.9f && Frame.Weapon >= 0 && Frame.Weapon < 3)
	{
		const float An = A * EaseOut(Phase(WeaponNameTime, 0.0f, 0.12f)) * (1.0f - Phase(WeaponNameTime, 0.55f, 0.35f));
		const FVector2f At = Robot + FVector2f(0.0f, -58.0f - 6.0f * EaseOut(Phase(WeaponNameTime, 0.0f, 0.3f)));
		P.Glow(At - FVector2f(0.0f, 4.0f), 70.0f, 26.0f, FLinearColor::Black, 0.5f * An);
		P.Text(WeaponNames[Frame.Weapon], Font_Label, At.X, At.Y, WithAlpha(Mix(Light, FLinearColor::White, 0.7f), An), 0.5f, 4.0f * (1.0f - Phase(WeaponNameTime, 0.0f, 0.2f)));
	}

	// --- a hit: the health shows at the robot for a moment, so nobody has to look down in a fight ---
	const float SinceHit = FMath::Min(SinceHurt, Frame.SinceHurt);
	if (SinceHit < HurtEchoLength && Frame.Health > 0 && !Frame.bDead)
	{
		const FLinearColor Red = Srgb(HurtRed);
		const int32 Cells = FMath::Clamp(Frame.MaxHealth, 0, MaxCells);
		const int32 Health = FMath::Clamp(Frame.Health, 0, Cells);
		const float Ae = A * EaseOut(Phase(SinceHit, 0.0f, 0.08f)) * (1.0f - Phase(SinceHit, HurtEchoLength - 0.4f, 0.4f));
		const FVector2f Mid = Robot + FVector2f(0.0f, 58.0f);
		P.Glow(Mid, 70.0f, 24.0f, FLinearColor::Black, 0.55f * Ae);
		for (int32 k = 0; k < Cells; ++k)
		{
			const FVector2f At = Mid + FVector2f((k - 0.5f * (Cells - 1)) * 15.0f, 0.0f);
			if (k < Health)
			{
				P.Cell(At, 5.5f, 4.0f, -2.0f, WithAlpha(Health == 1 ? Mix(Red, FLinearColor::White, 0.35f) : FLinearColor::White, 0.95f * Ae));
			}
			else
			{
				P.CellOutline(At, 5.5f, 4.0f, -2.0f, White(0.4f * Ae));
				if (k == Health)
				{
					// The one just lost.
					const float Lost = 1.0f - Phase(SinceHit, 0.0f, 0.45f);
					P.Glow(At, 16.0f, Red, 0.9f * Ae * Lost);
					P.Cell(At, 5.5f, 4.0f, -2.0f, WithAlpha(Red, Ae * Lost));
				}
			}
		}
	}

	// --- mouse: the OS crosshair is the aim point; a faint line a short way toward it shows the direction ---
	if (AimLine > 0.002f && FSparkProfile::Get().Settings.bAimLine)
	{
		const FVector2f To = Aim - Robot;
		const float Length = To.Size();
		if (Length > 70.0f)
		{
			const FVector2f Dir = To / Length;
			const FVector2f From = Robot + Dir * 48.0f;
			P.Line(From, Robot + Dir * FMath::Min(48.0f + 86.0f, Length - 18.0f), 1.5f, WithAlpha(Lt, 0.6f * AimLine * A), WithAlpha(Lt, 0.0f));
			P.Disc(From, 1.6f, White(0.8f * AimLine * A));
		}
	}

	// --- stick: the reticle ---
	if (AimReticle > 0.002f)
	{
		const float Ar = AimReticle * A;
		P.Ring(Aim, 11.0f, 4.0f, Black(0.4f * Ar));
		P.Glow(Aim, 22.0f, Light, 0.35f * Ar);
		P.Ring(Aim, 11.0f, 1.5f, WithAlpha(Mix(Light, FLinearColor::White, 0.7f), Ar));
		for (int32 j = 0; j < 4; ++j)
		{
			const FVector2f Dir(FMath::Cos(j * 0.5f * PI), FMath::Sin(j * 0.5f * PI));
			P.Line(Aim + Dir * 15.0f, Aim + Dir * 21.0f, 1.5f, White(Ar), White(Ar));
		}
		P.Disc(Aim, 1.6f, White(Ar));
	}

	// --- the lance charging: an arc closing around the aim point, with a snap when it is full ---
	const float Charge = FMath::Clamp(Frame.LanceCharge, 0.0f, 1.0f);
	if (Frame.bHasAim && (Charge > 0.002f || LanceSnap > 0.002f))
	{
		const float Radius = 27.0f;
		const bool bFull = Charge >= 0.999f;
		if (Charge > 0.002f)
		{
			P.Ring(Aim, Radius, 3.5f, Black(0.35f * A));
			P.Ring(Aim, Radius, 1.0f, White(0.25f * A));
			P.Ring(Aim, Radius, 2.5f, WithAlpha(Mix(Light, FLinearColor::White, 0.4f + 0.6f * Charge), A), 0.0f, Charge);
		}
		if (bFull)
		{
			P.Glow(Aim, 50.0f, Light, 0.45f * A);
		}
		if (LanceSnap > 0.0f)
		{
			P.Glow(Aim, 80.0f, Light, 0.7f * A * LanceSnap);
			P.Ring(Aim, Radius + 30.0f * EaseOut(1.0f - LanceSnap), 1.5f, White(A * LanceSnap));
		}
		if (bFull || LanceSnap > 0.0f)
		{
			// Four ticks lock on around the arc.
			const float Inner = Radius + 4.0f + 18.0f * LanceSnap;
			for (int32 j = 0; j < 4; ++j)
			{
				const float Angle = (0.25f + 0.5f * j) * PI;
				const FVector2f Dir(FMath::Cos(Angle), FMath::Sin(Angle));
				P.Line(Aim + Dir * Inner, Aim + Dir * (Inner + 8.0f), 2.0f, White(A), White(A));
			}
		}
	}
}

void SSparkHud::PaintHints(FPainter& P, const FVector2f& Screen, float Alpha) const
{
	if (!bHints || !FSparkProfile::Get().Settings.bShowHints)
	{
		return;
	}
	struct FHint
	{
		const TCHAR* Caption;
		const TCHAR* Keys[3];
		const TCHAR* Pad;
	};
	static const FHint Hints[NumHints] = {
		{ TEXT("MOVE"), { TEXT("A"), TEXT("D"), nullptr }, TEXT("L") },
		{ TEXT("AIM"), { TEXT("MOUSE"), nullptr, nullptr }, TEXT("R") },
		{ TEXT("JUMP"), { TEXT("SPACE"), nullptr, nullptr }, TEXT("A") },
		{ TEXT("FIRE"), { TEXT("LMB"), nullptr, nullptr }, TEXT("RT") },
		{ TEXT("BLADE"), { TEXT("RMB"), nullptr, nullptr }, TEXT("RB") },
		{ TEXT("DASH"), { TEXT("SHIFT"), nullptr, nullptr }, TEXT("LT") },
		{ TEXT("AIR JUMP"), { TEXT("SPACE"), TEXT("SPACE"), nullptr }, TEXT("A A") },
		{ TEXT("GLIDE"), { TEXT("HOLD SPACE"), nullptr, nullptr }, TEXT("HOLD A") },
		{ TEXT("GRAPPLE"), { TEXT("Q"), nullptr, nullptr }, TEXT("LB") },
		{ TEXT("SLIDE"), { TEXT("RUN + S"), nullptr, nullptr }, nullptr },
		{ TEXT("COLOR"), { TEXT("E"), nullptr, nullptr }, TEXT("Y") },
		{ TEXT("NOVA"), { TEXT("F"), nullptr, nullptr }, TEXT("X") },
		{ TEXT("OVERDRIVE"), { TEXT("R"), nullptr, nullptr }, TEXT("B") },
		{ TEXT("SWARM"), { TEXT("C"), nullptr, nullptr }, TEXT("R3") },
		{ TEXT("WEAPON"), { TEXT("1"), TEXT("2"), TEXT("3") }, TEXT("D-PAD") },
		{ TEXT("RESTART"), { TEXT("F5"), nullptr, nullptr }, nullptr },
	};
	float Any = 0.0f;
	for (int32 i = 0; i < NumHints; ++i)
	{
		Any = FMath::Max(Any, bHintDone[i] ? 0.0f : HintAlpha[i]);
	}
	const float Ah = Alpha * Smooth(Any);
	if (Ah <= 0.002f)
	{
		return;
	}
	// A short list at the lower left, out of the way of the action: caption, key caps, a dot, the pad button.
	const FLinearColor Lt = Mix(Light, FLinearColor::White, 0.45f);
	const float X0 = Margin;
	// On a narrow screen the instrument reaches this far left: the list moves up out of its way.
	const float Lift = Screen.X < HintNarrowScreen ? HintNarrowLift : 0.0f;
	const float Top = Screen.Y - DashFromBottom - Lift - (HintRowsShown - 1) * HintRowPitch;
	P.Glow(FVector2f(X0 + 120.0f, Top + 70.0f), 300.0f, 170.0f, FLinearColor::Black, 0.5f * Ah);
	P.Text(TEXT("CONTROLS"), Font_Label, X0, Top - 30.0f, WithAlpha(Lt, 0.8f * Ah));
	P.Line(FVector2f(X0, Top - 22.0f), FVector2f(X0 + 250.0f, Top - 22.0f), 1.0f, White(0.3f * Ah), White(0.0f));
	for (int32 i = 0; i < NumHints; ++i)
	{
		const float A = bHintDone[i] ? 0.0f : Alpha * Smooth(HintAlpha[i]);
		if (A <= 0.002f)
		{
			continue;
		}
		const FHint& Hint = Hints[i];
		const float CenterY = Top + HintSlot[i] * HintRowPitch;
		P.Text(Hint.Caption, Font_Label, X0, CenterY + 0.5f * CapHeight(8.0f), White(0.82f * A));
		float X = X0 + HintKeysX;
		for (const TCHAR* KeyLabel : Hint.Keys)
		{
			if (KeyLabel)
			{
				Key(P, KeyLabel, X, CenterY, false, A);
				X += KeyWidth(P, KeyLabel, false) + 5.0f;
			}
		}
		if (Hint.Pad)
		{
			P.Disc(FVector2f(X + 3.5f, CenterY), 1.2f, White(0.4f * A));
			Key(P, Hint.Pad, X + 12.0f, CenterY, FCString::Strlen(Hint.Pad) <= 2, A);
		}
	}
}

void SSparkHud::PaintNotice(FPainter& P, const FVector2f& Screen) const
{
	if (NoticeTime >= NoticeLength || Notice.IsEmpty() || FoundTime < AugmentLength)
	{
		return;
	}
	const float In = Phase(NoticeTime, 0.0f, 0.35f);
	const float Out = Phase(NoticeTime, NoticeLength - 0.5f, 0.5f);
	const float A = EaseOut(In) * (1.0f - Out) * (bFinished ? 1.0f - Phase(SinceFinish, 0.0f, 0.4f) : 1.0f);
	const float CenterX = 0.5f * Screen.X;
	const float Y = Screen.Y * NoticeY;
	const float Spread = 6.0f * (1.0f - In) + 8.0f * Out;
	const float Half = 0.5f * P.Measure(Notice, Font_Notice, Spread) + 22.0f;
	const float LineY = Y - 0.5f * CapHeight(12.0f);
	const float Length = 96.0f * EaseOut(In);
	P.Glow(FVector2f(CenterX, LineY), Half + 120.0f, 46.0f, FLinearColor::Black, 0.5f * A);
	P.Text(Notice, Font_Notice, CenterX, Y, White(A), 0.5f, Spread);
	P.Line(FVector2f(CenterX - Half - Length, LineY), FVector2f(CenterX - Half, LineY), 1.0f, WithAlpha(Light, 0.0f), WithAlpha(Light, 0.9f * A));
	P.Line(FVector2f(CenterX + Half, LineY), FVector2f(CenterX + Half + Length, LineY), 1.0f, WithAlpha(Light, 0.9f * A), WithAlpha(Light, 0.0f));
	P.Diamond(FVector2f(CenterX - Half, LineY), 2.5f, White(A), true);
	P.Diamond(FVector2f(CenterX + Half, LineY), 2.5f, White(A), true);
}

void SSparkHud::PaintMoment(FPainter& P, const FVector2f& Screen) const
{
	if (MomentText.IsEmpty() || MomentKind < 0 || MomentKind >= Moment_Num || MomentTime >= MomentLength[MomentKind])
	{
		return;
	}
	if (MomentKind == Moment_Weapon && FoundTime < AugmentLength)
	{
		return;   // the found part says it
	}
	const float T = MomentTime;
	const float Length = MomentLength[MomentKind];
	const float In = Phase(T, 0.0f, 0.16f);
	const float Out = Phase(T, Length - 0.4f, 0.4f);
	const float A = FMath::Min(In * 2.0f, 1.0f) * (1.0f - Out) * (bFinished ? 1.0f - Phase(SinceFinish, 0.0f, 0.4f) : 1.0f);
	if (A <= 0.002f)
	{
		return;
	}
	// The dangerous ones (gates shut, the boss wakes) are red and slam in; the good ones take the light's color.
	const bool bClosing = MomentKind == Moment_Lockdown || MomentKind == Moment_Boss;
	const FLinearColor Color = bClosing ? Srgb(HurtRed) : Light;
	const FLinearColor Lt = Mix(Color, FLinearColor::White, 0.45f);
	const float CenterX = 0.5f * Screen.X;
	const float Y = Screen.Y * MomentY;
	const float LineY = Y - 0.5f * CapHeight(50.0f);
	const float Spread = 26.0f * FMath::Square(1.0f - EaseOut(In)) + 16.0f * Out + 2.0f * FMath::Min(T, 3.0f);
	const float Half = 0.5f * P.Measure(MomentText, Font_Moment, Spread) + 30.0f;
	const float Flash = FMath::Exp(-7.0f * T);
	const FVector2f Left(CenterX - Half, LineY);
	const FVector2f Right(CenterX + Half, LineY);

	if (bClosing)
	{
		P.Vignette(Screen, Color, 0.4f * Flash, 0.4f);
	}
	P.Glow(FVector2f(CenterX, LineY), Half + 280.0f, 130.0f, FLinearColor::Black, 0.62f * A);
	P.Glow(FVector2f(CenterX, LineY), Half + 80.0f, 70.0f, Color, (0.16f + 0.3f * Flash) * A);
	P.Text(MomentText, Font_Moment, CenterX, Y, WithAlpha(Mix(FLinearColor::White, Color, bClosing ? 0.12f : 0.0f), A), 0.5f, Spread);
	if (bClosing)
	{
		// Gates: two lines slam in from the screen edges and stop at the word.
		const float E = EaseOut(In);
		const FVector2f TipL(FMath::Lerp(0.0f, Left.X, E), LineY);
		const FVector2f TipR(FMath::Lerp(Screen.X, Right.X, E), LineY);
		P.Line(FVector2f(0.0f, LineY), TipL, 2.0f, WithAlpha(Color, 0.0f), WithAlpha(Lt, A));
		P.Line(TipR, FVector2f(Screen.X, LineY), 2.0f, WithAlpha(Lt, A), WithAlpha(Color, 0.0f));
		P.Diamond(TipL, 4.0f, White(A), true);
		P.Diamond(TipR, 4.0f, White(A), true);
	}
	else
	{
		// Lines open outward from the word.
		const float Reach = 60.0f + 300.0f * EaseOut(Phase(T, 0.0f, 0.5f)) + 30.0f * T;
		P.Line(Left - FVector2f(Reach, 0.0f), Left, 1.5f, WithAlpha(Color, 0.0f), WithAlpha(Lt, A));
		P.Line(Right, Right + FVector2f(Reach, 0.0f), 1.5f, WithAlpha(Lt, A), WithAlpha(Color, 0.0f));
		P.Diamond(Left, 3.5f, White(A), true);
		P.Diamond(Right, 3.5f, White(A), true);
	}
	P.Text(MomentSub, Font_Notice, CenterX, Y + 38.0f, WithAlpha(Lt, A * Phase(T, 0.12f, 0.25f)), 0.5f);
	if (MomentKind == Moment_Weapon)
	{
		// The weapon itself, large, above its name.
		const FVector2f At(CenterX, LineY - 78.0f);
		const float Ag = A * Phase(T, 0.0f, 0.3f);
		const float Ripple = Phase(T, 0.0f, 0.6f);
		P.Glow(At, 70.0f, Color, 0.5f * Ag);
		P.Ring(At, 34.0f, 1.0f, White(0.35f * Ag));
		P.Ring(At, 34.0f + 40.0f * EaseOut(Ripple), 1.2f, WithAlpha(Lt, Ag * (1.0f - Ripple)));
		WeaponGlyph(P, MomentWeapon, At, 2.2f, White(Ag));
	}
}

void SSparkHud::PaintLumen(FPainter& P, float A) const
{
	// Beside the motes: what the run has earned so far, on top of what was in the purse.
	const FLinearColor Gold = Srgb(LumenGold);
	const float X = Margin + GaugeWidth + 40.0f;
	const float Y = TopY;
	const FVector2f Icon(X + 9.0f, Y + 20.0f);
	P.Glow(FVector2f(X + 50.0f, Y + 30.0f), 150.0f, 90.0f, FLinearColor::Black, 0.45f * A);
	P.Glow(Icon, 16.0f + 12.0f * LumenPulse, Gold, (0.5f + 0.5f * LumenPulse) * A);
	P.Spark(Icon, 8.0f + 3.0f * LumenPulse, WithAlpha(Mix(Gold, FLinearColor::White, 0.7f), A), LumenPulse * 1.5f);
	const float Width = P.Text(FString::FromInt(FMath::Max(FMath::RoundToInt(ShownLumen), 0)), Font_Timer, X + 26.0f, Y + 30.0f - 2.0f * LumenPulse,
		WithAlpha(Mix(Gold, FLinearColor::White, 0.55f + 0.45f * LumenPulse), 0.95f * A));
	if (LumenGain > 0 && LumenGainTime < LumenGainShow)
	{
		// "+25": rises a little and goes.
		const float Rise = EaseOut(Phase(LumenGainTime, 0.0f, 0.35f));
		const float Stay = 1.0f - Phase(LumenGainTime, LumenGainShow - 0.4f, 0.4f);
		P.Text(FString::Printf(TEXT("+%d"), LumenGain), Font_Label, X + 36.0f + Width, Y + 30.0f - 6.0f * Rise, WithAlpha(Mix(Gold, FLinearColor::White, 0.3f), Stay * A));
	}
	P.Line(FVector2f(X, Y + 48.0f), FVector2f(X + 110.0f, Y + 48.0f), 1.0f, White(0.2f * A), White(0.05f * A));
	P.Text(TEXT("LUMEN"), Font_Label, X, Y + 67.0f, White(0.46f * A));
}

void SSparkHud::PaintAugment(FPainter& P, const FVector2f& Screen) const
{
	// A part was found: the biggest moment the HUD has. The part itself in a ring that throws rays,
	// its name slammed together, its line, how to use it, and whether it went straight on.
	const TConstArrayView<FSparkAugment> Parts = SparkData::Augments();
	if (FoundTime >= AugmentLength || !Parts.IsValidIndex(FoundAugment))
	{
		return;
	}
	const FSparkAugment& Part = Parts[FoundAugment];
	const float T = FoundTime;
	const float In = Phase(T, 0.0f, 0.16f);
	const float Out = Phase(T, AugmentLength - 0.4f, 0.4f);
	const float A = FMath::Min(In * 2.0f, 1.0f) * (1.0f - Out) * (bFinished ? 1.0f - Phase(SinceFinish, 0.0f, 0.4f) : 1.0f);
	if (A <= 0.002f)
	{
		return;
	}
	const FLinearColor Ink = Srgb(0x030509);
	const FLinearColor Lt = Mix(Light, FLinearColor::White, 0.45f);
	const float CX = 0.5f * Screen.X;
	const float Y0 = Screen.Y * AugmentY;
	const float Flash = FMath::Exp(-6.0f * T);
	const float Burst = EaseOut(Phase(T, 0.0f, 0.7f));
	const FVector2f Icon(CX, Y0 - 164.0f);

	P.Vignette(Screen, Light, 0.35f * Flash, 0.4f);
	P.Glow(FVector2f(CX, Y0 - 30.0f), 760.0f, 300.0f, FLinearColor::Black, 0.72f * A);
	P.Glow(FVector2f(CX, Y0 - 60.0f), 520.0f, 200.0f, Light, (0.10f + 0.3f * Flash) * A);

	// The part, held up in a ring: rays leave it, a ring runs out, four arcs keep turning.
	{
		const float RayFade = 1.0f - Phase(T, 0.15f, 0.75f);
		for (int32 j = 0; j < 20; ++j)
		{
			const float Angle = j / 20.0f * 2.0f * PI + 0.16f;
			const FVector2f Dir(FMath::Cos(Angle), 0.8f * FMath::Sin(Angle));
			const float From = 62.0f + 150.0f * Burst;
			const float Reach = ((j % 2) != 0 ? 46.0f : 90.0f) * RayFade;
			P.Line(Icon + Dir * From, Icon + Dir * (From + Reach), 1.5f, WithAlpha(Lt, 0.9f * A), WithAlpha(Lt, 0.0f));
		}
		P.Glow(Icon, 110.0f + 60.0f * Flash, Light, FMath::Min(0.45f + 0.5f * Flash, 1.0f) * A);
		P.Ring(Icon, 52.0f + 130.0f * Burst, 1.5f, White((1.0f - Burst) * A));
		P.Disc(Icon, 52.0f, WithAlpha(Mix(Ink, Light, 0.2f), 0.9f * A));
		P.Ring(Icon, 52.0f, 1.5f, WithAlpha(Lt, A));
		const float Turn = T * 0.12f;
		for (int32 j = 0; j < 4; ++j)
		{
			P.Ring(Icon, 62.0f, 1.5f, WithAlpha(Lt, 0.9f * A), Turn + j * 0.25f + 0.03f, Turn + j * 0.25f + 0.15f);
		}
		SSparkWorkbench::DrawPart(P, Part.Id, Icon, 30.0f + 8.0f * Flash, 2.2f, WithAlpha(Mix(Light, FLinearColor::White, 0.85f), A));
	}

	// "AUGMENT FOUND", between two lines.
	{
		const float Half = 0.5f * P.Measure(TEXT("AUGMENT FOUND"), Font_Kicker) + 18.0f;
		const float LineY = Y0 - 76.0f;
		const float Reach = 120.0f * EaseOut(In);
		P.Text(TEXT("AUGMENT FOUND"), Font_Kicker, CX, LineY + 0.5f * CapHeight(10.0f), WithAlpha(Lt, A * Phase(T, 0.05f, 0.2f)), 0.5f);
		P.Line(FVector2f(CX - Half - Reach, LineY), FVector2f(CX - Half, LineY), 1.0f, WithAlpha(Light, 0.0f), WithAlpha(Light, 0.9f * A));
		P.Line(FVector2f(CX + Half, LineY), FVector2f(CX + Half + Reach, LineY), 1.0f, WithAlpha(Light, 0.9f * A), WithAlpha(Light, 0.0f));
	}

	// Its name: the letters slam together, and a line of light runs out under it.
	{
		const float Spread = 34.0f * FMath::Square(1.0f - EaseOut(In)) + 14.0f * Out + 1.5f * FMath::Min(T, AugmentLength);
		const float Half = 0.5f * P.Measure(Part.Name, Font_Moment, Spread) + 30.0f;
		const FVector2f Mid(CX, Y0 + 26.0f);
		P.Text(Part.Name, Font_Moment, CX, Y0, White(A), 0.5f, Spread);
		P.FadeLine(Mid, (Half + 260.0f) * EaseOut(Phase(T, 0.0f, 0.5f)) + 900.0f * Flash, 1.5f, WithAlpha(Lt, A));
		P.Glow(Mid, 16.0f, Light, 0.9f * A);
		P.Spark(Mid, 6.0f, White(A), T * 0.6f);
	}

	// Its line, in the game's voice; then how to use it; then whether it is on the robot already.
	P.Text(Part.Line, Font_Body, CX, Y0 + 66.0f, White(0.96f * A * Phase(T, 0.2f, 0.3f)), 0.5f);
	{
		const float Ad = A * Phase(T, 0.4f, 0.3f);
		const float Width = P.Measure(Part.Detail, Font_Small) + 44.0f;
		P.Box(FVector2f(CX - 0.5f * Width, Y0 + 88.0f), FVector2f(Width, 34.0f), WithAlpha(Mix(Ink, Light, 0.12f), 0.85f * Ad), 4.0f, WithAlpha(Lt, 0.55f * Ad), 1.0f);
		P.Diamond(FVector2f(CX - 0.5f * Width + 14.0f, Y0 + 105.0f), 3.0f, WithAlpha(Lt, Ad), true);
		P.Text(Part.Detail, Font_Small, CX + 6.0f, Y0 + 105.0f + 0.5f * CapHeight(11.5f), White(0.92f * Ad), 0.5f);
	}
	{
		const bool bOn = FSparkProfile::Get().IsInstalled(Part.Id);
		const float As = 0.9f * A * Phase(T, 0.6f, 0.3f);
		P.Text(bOn ? TEXT("BOLTED ON") : TEXT("NO WATTS TO SPARE: IT WAITS ON THE WORKBENCH"), Font_Label, CX, Y0 + 152.0f,
			WithAlpha(bOn ? Lt : Mix(Srgb(LumenGold), FLinearColor::White, 0.3f), As), 0.5f);
	}
}

void SSparkHud::PaintLamp(FPainter& P, const FVector2f& Screen) const
{
	// A lamp speaks: who, and the line typed on, low on the screen but clear of the instrument.
	if (LampTime >= LampLength || LampText.IsEmpty())
	{
		return;
	}
	const float A = Phase(LampTime, 0.0f, 0.2f) * (1.0f - Phase(LampTime, LampLength - 0.4f, 0.4f)) * (bFinished ? 1.0f - Phase(SinceFinish, 0.0f, 0.4f) : 1.0f);
	if (A <= 0.002f)
	{
		return;
	}
	const FLinearColor Warm = Srgb(LampWarm);
	TArray<FString> Lines;
	WrapLine(P, LampText, Font_Body, FMath::Min(LampWidth, Screen.X - 2.0f * Margin - 80.0f), Lines);
	float Widest = 0.0f;
	for (const FString& Row : Lines)
	{
		Widest = FMath::Max(Widest, P.Measure(Row, Font_Body));
	}
	const float CX = 0.5f * Screen.X;
	const float BaseY = Screen.Y - LampFromBottom - (Lines.Num() - 1) * LampPitch;
	P.Glow(FVector2f(CX, BaseY + 0.5f * (Lines.Num() - 1) * LampPitch - 14.0f), 0.5f * Widest + 160.0f, 60.0f + Lines.Num() * 22.0f, FLinearColor::Black, 0.66f * A);

	// The speaker, with a small lamp that flickers as it talks.
	{
		const float Half = 0.5f * P.Measure(LampSpeaker, Font_Label);
		const float Flicker = 0.75f + 0.25f * FMath::Sin(HudTime * 23.0f) * FMath::Sin(HudTime * 7.3f);
		const FVector2f Bulb(CX - Half - 16.0f, BaseY - 36.0f);
		P.Glow(Bulb, 16.0f, Warm, 0.9f * A * Flicker);
		P.Disc(Bulb, 3.0f, WithAlpha(Mix(Warm, FLinearColor::White, 0.5f), A * Flicker));
		P.Text(LampSpeaker, Font_Label, CX + 4.0f, BaseY - 36.0f + 0.5f * CapHeight(8.0f), WithAlpha(Mix(Warm, FLinearColor::White, 0.2f), 0.9f * A), 0.5f);
	}

	// The line, a character at a time; a warm point where it is being written.
	int32 Budget = FMath::FloorToInt(LampTime / LampTypeStep);
	for (int32 i = 0; i < Lines.Num() && Budget > 0; ++i)
	{
		const FString& Row = Lines[i];
		const int32 Shown = FMath::Min(Budget, Row.Len());
		const float X = CX - 0.5f * P.Measure(Row, Font_Body);
		const float Y = BaseY + i * LampPitch;
		const float Width = P.Text(Row.Left(Shown), Font_Body, X, Y, White(0.96f * A));
		if (Shown < Row.Len())
		{
			P.Glow(FVector2f(X + Width + 4.0f, Y - 6.0f), 10.0f, Warm, 0.9f * A);
		}
		Budget -= Row.Len() + 1;
	}
}

void SSparkHud::PaintTitle(FPainter& P, const FVector2f& Screen) const
{
	const float A = Smooth(TitleIn) * (1.0f - Smooth(TitleOut));
	if (A <= 0.002f)
	{
		return;
	}
	const float CenterX = 0.5f * Screen.X;
	const float Base = Screen.Y * TitleY;
	P.Glow(FVector2f(CenterX, Base - 30.0f), 520.0f, 190.0f, FLinearColor::Black, 0.55f * A);
	P.Glow(FVector2f(CenterX, Base - 36.0f), 400.0f, 110.0f, Light, 0.13f * A);
	// The letters settle inward as they appear and drift apart as they leave.
	const float Spread = 40.0f * FMath::Square(1.0f - EaseOut(TitleIn)) + 60.0f * FMath::Square(TitleOut);
	// Every level opens on the name of the place.
	const TConstArrayView<FSparkLevelInfo> Places = SparkData::Levels();
	const bool bNamed = Places.IsValidIndex(Spark::LevelIndex);
	P.Text(bNamed ? Places[Spark::LevelIndex].Name : TEXT("SPARK"), Font_Title, CenterX, Base, White(A), 0.5f, Spread);
	const FVector2f Mid(CenterX, Base + 34.0f);
	P.FadeLine(Mid, 230.0f * EaseOut(TitleIn) * (1.0f - TitleOut), 1.0f, White(0.75f * A));
	P.Glow(Mid, 16.0f, Light, 0.9f * A);
	P.Spark(Mid, 6.0f, White(A), HudTime * 0.35f);
	P.Text(bNamed ? FString(Places[Spark::LevelIndex].Tagline).ToUpper() : Subtitle, Font_Sub, CenterX, Base + 68.0f, White(0.72f * A * Phase(TitleIn, 0.5f, 0.5f)), 0.5f);
}

void SSparkHud::PaintFinish(FPainter& P, const FVector2f& Screen) const
{
	if (!bFinished || SinceFinish <= FinishDelay)
	{
		return;
	}
	const float T = SinceFinish - FinishDelay;
	const auto In = [T](float Start, float Duration) { return EaseOut(Phase(T, Start, Duration)); };
	const FLinearColor Lt = Mix(Light, FLinearColor::White, 0.45f);
	const float CX = 0.5f * Screen.X;
	const float CY = 0.5f * Screen.Y - 16.0f;

	// The world dims; the card is light on dark, no panel.
	const float Dim = Phase(T, 0.0f, 0.6f);
	P.Box(FVector2f::ZeroVector, Screen, Srgb(0x030509, 0.66f * Dim), 0.0f);
	P.Vignette(Screen, FLinearColor::Black, 0.6f * Dim, 0.3f);
	P.Glow(FVector2f(CX, CY - 110.0f), 620.0f, 240.0f, Light, 0.10f * Phase(T, 0.2f, 0.8f));

	float A = In(0.3f, 0.5f);
	P.Text(FinishKicker, Font_Kicker, CX, CY - 232.0f + 10.0f * (1.0f - A), WithAlpha(Lt, A), 0.5f);

	// The time counts up to the result.
	A = In(0.5f, 0.6f);
	P.Text(FormatTime(FinalTime * In(0.5f, 1.0f)), Font_Hero, CX, CY - 96.0f, White(A), 0.5f);

	A = In(0.8f, 0.6f);
	const FVector2f Mid(CX, CY - 56.0f);
	P.FadeLine(Mid, 380.0f * A, 1.0f, White(0.7f * A));
	P.Glow(Mid, 16.0f, Light, 0.9f * A);
	P.Spark(Mid, 6.0f, White(A), HudTime * 0.35f);

	// Five stats in a row, each counting up: motes, kills, score, best combo, deaths.
	{
		struct FCardStat
		{
			FString Number;
			FString Total;
			const TCHAR* Label;
		};
		const FCardStat CardStats[5] = {
			{ FString::FromInt(FMath::RoundToInt(FinalMotes * In(1.1f, 0.7f))), FString::Printf(TEXT(" / %d"), FinalTotal), TEXT("MOTES") },
			{ FString::FromInt(FMath::RoundToInt(FinalKills * In(1.18f, 0.7f))), FString(), FinalKills == 1 ? TEXT("KILL") : TEXT("KILLS") },
			{ FString::FromInt(FMath::RoundToInt(FinalScore * In(1.26f, 0.9f))), FString(), TEXT("SCORE") },
			{ FinalBestCombo >= 2 ? FString::Printf(TEXT("x%d"), FMath::RoundToInt(FinalBestCombo * In(1.34f, 0.7f))) : FString(TEXT("-")), FString(), TEXT("BEST COMBO") },
			{ FString::FromInt(FMath::RoundToInt(FinalDeaths * In(1.42f, 0.7f))), FString(), FinalDeaths == 1 ? TEXT("DEATH") : TEXT("DEATHS") },
		};
		for (int32 i = 0; i < 5; ++i)
		{
			const FCardStat& Stat = CardStats[i];
			const float Ai = In(1.1f + i * 0.08f, 0.5f);
			const float StatX = CX + (i - 2) * FinishStatPitch;
			const float W1 = P.Measure(Stat.Number, Font_Stat);
			const float W2 = Stat.Total.IsEmpty() ? 0.0f : P.Measure(Stat.Total, Font_StatSmall);
			const float X = StatX - 0.5f * (W1 + W2);
			P.Text(Stat.Number, Font_Stat, X, CY + 6.0f, i == 2 ? WithAlpha(Lt, Ai) : White(Ai));
			P.Text(Stat.Total, Font_StatSmall, X + W1, CY + 6.0f, White(0.55f * Ai));
			P.Text(Stat.Label, Font_Label, StatX, CY + 32.0f, White(0.5f * Ai), 0.5f);
			if (i > 0)
			{
				const float SplitX = StatX - 0.5f * FinishStatPitch;
				P.Line(FVector2f(SplitX, CY - 26.0f), FVector2f(SplitX, CY + 34.0f), 1.0f, White(0.0f), White(0.22f * Ai));
			}
		}
	}

	// One dot per mote in the level, lighting up one by one.
	if (FinalTotal > 0)
	{
		const float Pitch = FMath::Min(15.0f, 560.0f / FinalTotal);
		const float X0 = CX - 0.5f * Pitch * (FinalTotal - 1);
		for (int32 i = 0; i < FinalTotal; ++i)
		{
			const float Ai = In(1.4f + i * (0.7f / FinalTotal), 0.3f);
			const FVector2f At(X0 + i * Pitch, CY + 80.0f);
			if (i < FinalMotes)
			{
				P.Glow(At, 8.0f, Light, 0.6f * Ai);
				P.Disc(At, 2.0f, White(Ai));
			}
			else
			{
				P.Ring(At, 2.0f, 1.0f, White(0.3f * Ai));
			}
		}
	}

	// Three goals; the rating is how many were met.
	const int32 ParWhole = FMath::RoundToInt(ParSeconds);
	const FString GoalText[3] = {
		TEXT("EVERY MOTE"),
		FString::Printf(TEXT("UNDER %d:%02d"), ParWhole / 60, ParWhole % 60),
		GoalMaxDeaths == 0 ? FString(TEXT("NO DEATHS")) : FString::Printf(TEXT("%d DEATHS OR FEWER"), GoalMaxDeaths),
	};
	const bool bGoal[3] = { FinalTotal > 0 && FinalMotes >= FinalTotal, FinalTime < ParSeconds, FinalDeaths <= GoalMaxDeaths };
	const int32 Met = (bGoal[0] ? 1 : 0) + (bGoal[1] ? 1 : 0) + (bGoal[2] ? 1 : 0);

	A = In(2.0f, 0.6f);
	P.Glow(FVector2f(CX, CY + 150.0f), 260.0f, 60.0f, Light, 0.16f * A);
	P.Text(Ratings[Met], Font_Rating, CX, CY + 160.0f, WithAlpha(Lt, A), 0.5f, 14.0f * (1.0f - A));
	{
		const float Gap = 44.0f;
		float Widths[3];
		float Total = 2.0f * Gap;
		for (int32 i = 0; i < 3; ++i)
		{
			Widths[i] = 20.0f + P.Measure(GoalText[i], Font_Goal);
			Total += Widths[i];
		}
		float X = CX - 0.5f * Total;
		const float Y = CY + 204.0f;
		for (int32 i = 0; i < 3; ++i)
		{
			const float Ai = In(2.3f + i * 0.15f, 0.4f);
			const FVector2f Pip(X + 5.0f, Y - 0.5f * CapHeight(8.0f));
			if (bGoal[i])
			{
				P.Glow(Pip, 14.0f, Light, 0.8f * Ai);
				P.Diamond(Pip, 4.5f, White(Ai), true);
			}
			else
			{
				P.Diamond(Pip, 4.0f, White(0.4f * Ai), false);
			}
			P.Text(GoalText[i], Font_Goal, X + 20.0f, Y, White((bGoal[i] ? 0.92f : 0.4f) * Ai));
			X += Widths[i] + Gap;
		}
	}

	// What the run brought in: lumen, counting up, and what there is to spend now.
	{
		const FLinearColor Gold = Srgb(LumenGold);
		const float Al = In(2.6f, 0.5f);
		const FString Earned = FString::Printf(TEXT("+%d"), FMath::RoundToInt(FinalLumen * In(2.6f, 0.9f)));
		const FString Purse = FString::Printf(TEXT("%d TO SPEND"), FMath::Max(Frame.Lumen, 0));
		const float W1 = P.Measure(Earned, Font_Stat);
		const float W2 = P.Measure(TEXT("LUMEN"), Font_Label);
		const float W3 = P.Measure(Purse, Font_Label);
		const float Y = CY + 262.0f;
		const float LabelY = Y - 0.5f * (CapHeight(32.0f) - CapHeight(8.0f));
		float X = CX - 0.5f * (32.0f + W1 + 14.0f + W2 + 44.0f + W3);
		const FVector2f Icon(X + 10.0f, Y - 0.5f * CapHeight(32.0f));
		const float Count = Phase(T, 2.6f, 0.9f);
		const float Sparkle = Count < 1.0f ? 1.0f : FMath::Exp(-4.0f * (T - 3.5f));
		P.Glow(FVector2f(CX, Icon.Y), 320.0f, 46.0f, Gold, (0.10f + 0.12f * Sparkle) * Al);
		P.Glow(Icon, 20.0f + 12.0f * Sparkle, Gold, (0.6f + 0.4f * Sparkle) * Al);
		P.Spark(Icon, 10.0f + 3.0f * Sparkle, WithAlpha(Mix(Gold, FLinearColor::White, 0.7f), Al), HudTime * 0.6f);
		X += 32.0f;
		P.Text(Earned, Font_Stat, X, Y, WithAlpha(Mix(Gold, FLinearColor::White, 0.5f + 0.5f * Sparkle), Al));
		X += W1 + 14.0f;
		P.Text(TEXT("LUMEN"), Font_Label, X, LabelY, WithAlpha(Mix(Gold, FLinearColor::White, 0.3f), 0.9f * Al));
		X += W2 + 22.0f;
		P.Diamond(FVector2f(X, LabelY - 0.5f * CapHeight(8.0f)), 2.5f, White(0.5f * Al), true);
		P.Text(Purse, Font_Label, X + 22.0f, LabelY, White(0.5f * Al));
	}

	// What now.
	A = In(3.2f, 0.5f) * (0.78f + 0.22f * FMath::Sin(HudTime * 2.4f));
	{
		static const TCHAR* const Items[2][2] = { { TEXT("SPACE"), TEXT("CONTINUE") }, { TEXT("F5"), TEXT("RUN AGAIN") } };
		const float Gap = 56.0f;
		float Widths[2];
		for (int32 i = 0; i < 2; ++i)
		{
			Widths[i] = KeyWidth(P, Items[i][0], false) + 12.0f + P.Measure(Items[i][1], Font_Prompt);
		}
		float X = CX - 0.5f * (Widths[0] + Widths[1] + Gap);
		const float Y = CY + 316.0f;
		for (int32 i = 0; i < 2; ++i)
		{
			Key(P, Items[i][0], X, Y, false, A);
			P.Text(Items[i][1], Font_Prompt, X + KeyWidth(P, Items[i][0], false) + 12.0f, Y + 0.5f * CapHeight(9.0f), White(0.7f * A));
			X += Widths[i] + Gap;
		}
	}
}
