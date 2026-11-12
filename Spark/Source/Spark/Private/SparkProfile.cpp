#include "SparkProfile.h"

#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

DEFINE_LOG_CATEGORY_STATIC(LogSparkProfile, Log, All);

namespace
{
	constexpr uint32 Bit(ESparkAbility Ability) { return 1u << static_cast<uint32>(Ability); }

	// Every augment in the game. Order is the order the workbench lists them in.
	const FSparkAugment AugmentTable[] = {
		{ "core_pilot", ESparkAugmentKind::Core, TEXT("PILOT LIGHT"), TEXT("The spark you woke up with. Small. Stubborn. Yours."), TEXT("Powers 6 watts of augments."), 0, 0, nullptr, 0, 0, 6 },
		{ "core_arc", ESparkAugmentKind::Core, TEXT("ARC CORE"), TEXT("Ripped out of a dynamo that had not turned in a century. It turns now."), TEXT("Powers 9 watts of augments."), 0, 3, TEXT("aug_core_arc"), 0, 0, 9 },

		{ "plate_scrap", ESparkAugmentKind::Plating, TEXT("SCRAP PLATE"), TEXT("Somebody else's armor. They are not using it."), TEXT("+1 health cell."), 1, 1, TEXT("aug_plate_scrap"), 0, 1, 0 },
		{ "plate_bulwark", ESparkAugmentKind::Plating, TEXT("BULWARK PLATE"), TEXT("Furnace doors, cut to fit. Nothing gets in. Nothing hurries, either."), TEXT("+3 health cells. The dash recharges slower."), 3, 2, TEXT("aug_plate_bulwark"), 0, 3, 0 },
		{ "plate_mirror", ESparkAugmentKind::Plating, TEXT("MIRROR PLATE"), TEXT("Polished until the bolts can see themselves coming."), TEXT("+1 health cell. Every few seconds a hit bounces straight back instead."), 2, 3, TEXT("aug_plate_mirror"), 0, 1, 0 },

		{ "limb_fins", ESparkAugmentKind::Limb, TEXT("THRUSTER FINS"), TEXT("Two burners off a courier drone. Point. Vanish. Arrive through someone."), TEXT("Dash (Shift) through enemies and cracked walls. Slide (S while running)."), 0, 1, TEXT("aug_fins"), Bit(ESparkAbility::Dash) | Bit(ESparkAbility::Slide), 0, 0 },
		{ "limb_cutter", ESparkAugmentKind::Limb, TEXT("CUTTER ARM"), TEXT("A maintenance arm that has found a worse trade."), TEXT("Blade (right mouse). Three cuts, the third is the big one. Cuts shields, sends bolts back."), 0, 1, TEXT("aug_cutter"), Bit(ESparkAbility::Blade), 0, 0 },
		{ "limb_rotor", ESparkAugmentKind::Limb, TEXT("LIFT ROTOR"), TEXT("It used to keep a gardener drone above the flowers. Now it keeps you above everything."), TEXT("Jump again in the air (Space)."), 0, 2, TEXT("aug_rotor"), Bit(ESparkAbility::DoubleJump), 0, 0 },
		{ "limb_vanes", ESparkAugmentKind::Limb, TEXT("GLIDE VANES"), TEXT("Glass feathers. Falling is now optional."), TEXT("Hold jump while falling to glide."), 0, 2, TEXT("aug_vanes"), Bit(ESparkAbility::Glide), 0, 0 },
		{ "limb_tether", ESparkAugmentKind::Limb, TEXT("TETHER SPOOL"), TEXT("A line of hard light. Whatever it touches, you are about to be there."), TEXT("Grapple (Q) to walls, ceilings and enemies. Jump to let go early."), 0, 3, TEXT("aug_tether"), Bit(ESparkAbility::Grapple), 0, 0 },

		{ "emit_pulse", ESparkAugmentKind::Emitter, TEXT("PULSE EMITTER"), TEXT("It was a welding torch. You have improved its aim."), TEXT("Fast single bolts. Key 1."), 0, 0, TEXT("gun_orb"), 0, 0, 0 },
		{ "emit_scatter", ESparkAugmentKind::Emitter, TEXT("SCATTER EMITTER"), TEXT("Seven bolts and a kick like a furnace door. Aim down. Thank it later."), TEXT("A wide blast that throws you back. Key 2."), 2, 1, TEXT("aug_emit_scatter"), Bit(ESparkAbility::Scatter), 0, 0 },
		{ "emit_lance", ESparkAugmentKind::Emitter, TEXT("LANCE EMITTER"), TEXT("Hold. Wait. Let go. Everything on that line stops being a problem."), TEXT("Charge and release: pierces everything. Key 3."), 2, 3, TEXT("aug_emit_lance"), Bit(ESparkAbility::Lance), 0, 0 },

		{ "halo_nova", ESparkAugmentKind::Halo, TEXT("NOVA HALO"), TEXT("A ring of capacitors that has been waiting to say one very loud word."), TEXT("Nova (F): a shockwave that clears the bolts around you. One charge."), 2, 2, TEXT("aug_halo_nova"), Bit(ESparkAbility::Nova), 0, 0 },
		{ "halo_overdrive", ESparkAugmentKind::Halo, TEXT("OVERDRIVE COIL"), TEXT("The machine's clock, stolen. The world can wait."), TEXT("Overdrive (R): the world slows, you do not. One charge."), 2, 3, TEXT("aug_halo_overdrive"), Bit(ESparkAbility::Overdrive), 0, 0 },
		{ "halo_swarm", ESparkAugmentKind::Halo, TEXT("SWARM RACK"), TEXT("Twelve small lights with one opinion about your enemies."), TEXT("Swarm (C): twelve homing darts. One charge."), 2, 4, TEXT("aug_halo_swarm"), Bit(ESparkAbility::Swarm), 0, 0 },
	};

	// The filament: three branches of six. A node needs the one below it.
	const FSparkNode NodeTable[] = {
		{ "beam_1", 0, 0, TEXT("HOT FILAMENT"), TEXT("Guns fire 15% faster."), 100 },
		{ "beam_2", 0, 1, TEXT("DENSE LIGHT"), TEXT("Bolts hit 25% harder."), 200 },
		{ "beam_3", 0, 2, TEXT("PIERCING PULSE"), TEXT("Pulse bolts go through the first thing they hit."), 300 },
		{ "beam_4", 0, 3, TEXT("WIDE SCATTER"), TEXT("The scatter emitter throws nine bolts instead of seven."), 300 },
		{ "beam_5", 0, 4, TEXT("QUICK CHARGE"), TEXT("The lance charges 40% faster."), 350 },
		{ "beam_6", 0, 5, TEXT("REFRACTION"), TEXT("Everything you kill splits into two darts that go looking for a friend."), 600 },

		{ "edge_1", 1, 0, TEXT("LIGHT FEET"), TEXT("The dash recharges 25% faster."), 100 },
		{ "edge_2", 1, 1, TEXT("LONG EDGE"), TEXT("The blade reaches 20% further."), 200 },
		{ "edge_3", 1, 2, TEXT("SECOND WIND"), TEXT("One more jump in the air."), 300 },
		{ "edge_4", 1, 3, TEXT("WHETTED"), TEXT("The blade cuts 50% deeper."), 300 },
		{ "edge_5", 1, 4, TEXT("GHOST STEP"), TEXT("Nothing can hurt you for a moment after a dash."), 350 },
		{ "edge_6", 1, 5, TEXT("AFTERBURN"), TEXT("The dash leaves the air on fire behind you."), 600 },

		{ "glow_1", 2, 0, TEXT("THICK GLASS"), TEXT("+1 health cell."), 150 },
		{ "glow_2", 2, 1, TEXT("DEEP WELL"), TEXT("+1 skill charge."), 200 },
		{ "glow_3", 2, 2, TEXT("GREEDY LIGHT"), TEXT("Swallowed bolts and kills charge your skills twice as fast."), 250 },
		{ "glow_4", 2, 3, TEXT("THICKER GLASS"), TEXT("+1 health cell."), 350 },
		{ "glow_5", 2, 4, TEXT("OVERCLOCK"), TEXT("+2 watts for augments."), 400 },
		{ "glow_6", 2, 5, TEXT("RETURN TO SENDER"), TEXT("Every bolt you swallow goes straight back where it came from."), 600 },
	};

	const FSparkLevelInfo LevelTable[] = {
		{ TEXT("THE SUMP"), TEXT("Where dead machines are thrown. You woke up here."), TEXT("sump") },
		{ TEXT("THE GLASSHOUSE"), TEXT("The machine's garden. It kept growing after the lights went out."), TEXT("glasshouse") },
		{ TEXT("THE DATA CORE"), TEXT("Every thought the machine ever had. Still running. Still angry."), TEXT("datacore") },
		{ TEXT("THE CLEANROOM"), TEXT("White. Silent. Guarded."), TEXT("cleanroom") },
	};

	FString ProfilePath() { return FPaths::ProjectSavedDir() / TEXT("Profile.json"); }

	TArray<TSharedPtr<FJsonValue>> Names(const TArray<FName>& In)
	{
		TArray<TSharedPtr<FJsonValue>> Out;
		for (const FName& Name : In)
		{
			Out.Add(MakeShared<FJsonValueString>(Name.ToString()));
		}
		return Out;
	}

	void ReadNames(const TSharedPtr<FJsonObject>& Json, const TCHAR* Field, TArray<FName>& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		Out.Reset();
		if (Json->TryGetArrayField(Field, Values))
		{
			for (const TSharedPtr<FJsonValue>& Value : *Values)
			{
				Out.AddUnique(FName(*Value->AsString()));
			}
		}
	}
}

// ---------------------------------------------------------------------------------------------
// Tables

TConstArrayView<FSparkAugment> SparkData::Augments() { return MakeArrayView(AugmentTable); }
TConstArrayView<FSparkNode> SparkData::Nodes() { return MakeArrayView(NodeTable); }
TConstArrayView<FSparkLevelInfo> SparkData::Levels() { return MakeArrayView(LevelTable); }

const FSparkAugment* SparkData::FindAugment(FName Id)
{
	for (const FSparkAugment& A : AugmentTable)
	{
		if (A.Id == Id)
		{
			return &A;
		}
	}
	return nullptr;
}

const FSparkNode* SparkData::FindNode(FName Id)
{
	for (const FSparkNode& N : NodeTable)
	{
		if (N.Id == Id)
		{
			return &N;
		}
	}
	return nullptr;
}

const TCHAR* SparkData::KindName(ESparkAugmentKind Kind)
{
	static const TCHAR* Names[] = { TEXT("CORE"), TEXT("PLATING"), TEXT("LIMBS"), TEXT("EMITTERS"), TEXT("HALOS") };
	return Names[FMath::Clamp(static_cast<int32>(Kind), 0, 4)];
}

const TCHAR* SparkData::BranchName(int32 Branch)
{
	static const TCHAR* Names[] = { TEXT("BEAM"), TEXT("EDGE"), TEXT("GLOW") };
	return Names[FMath::Clamp(Branch, 0, 2)];
}

const TCHAR* SparkData::BranchLine(int32 Branch)
{
	static const TCHAR* Lines[] = { TEXT("Guns. More of everything that leaves the barrel."), TEXT("Blade and movement. Faster, closer, meaner."), TEXT("Your light itself. Tougher glass, deeper charge, stolen fire.") };
	return Lines[FMath::Clamp(Branch, 0, 2)];
}

// ---------------------------------------------------------------------------------------------
// The profile

FSparkProfile& FSparkProfile::Get()
{
	static FSparkProfile Profile;
	return Profile;
}

void FSparkProfile::Touch()
{
	++Revision;
	Save();
}

void FSparkProfile::ResetProgress()
{
	LevelsCleared = 0;
	Lumen = 0;
	LumenEarned = 0;
	Owned = { FName("core_pilot"), FName("emit_pulse") };
	Installed = Owned;
	Nodes.Reset();
	Unseen.Reset();
	BestTime.Init(0.0f, SparkData::Levels().Num());
	BestScore.Init(0, SparkData::Levels().Num());
	IntrosSeen.Reset();
	Touch();
}

void FSparkProfile::Load()
{
	Owned = { FName("core_pilot"), FName("emit_pulse") };
	Installed = Owned;
	BestTime.Init(0.0f, SparkData::Levels().Num());
	BestScore.Init(0, SparkData::Levels().Num());

	FString Text;
	TSharedPtr<FJsonObject> Json;
	if (!FFileHelper::LoadFileToString(Text, *ProfilePath()) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Json) || !Json.IsValid())
	{
		UE_LOG(LogSparkProfile, Display, TEXT("LogSpark: no profile yet, starting fresh"));
		return;
	}
	LevelsCleared = FMath::Clamp(Json->GetIntegerField(TEXT("levels_cleared")), 0, SparkData::Levels().Num());
	Lumen = FMath::Max(0, Json->GetIntegerField(TEXT("lumen")));
	LumenEarned = FMath::Max(Lumen, Json->GetIntegerField(TEXT("lumen_earned")));
	ReadNames(Json, TEXT("owned"), Owned);
	ReadNames(Json, TEXT("installed"), Installed);
	ReadNames(Json, TEXT("nodes"), Nodes);
	ReadNames(Json, TEXT("unseen"), Unseen);
	Owned.AddUnique(FName("core_pilot"));
	Owned.AddUnique(FName("emit_pulse"));
	// Drop anything the tables no longer know, and make sure a core and the pulse emitter are in.
	Owned.RemoveAll([](const FName& Id) { return SparkData::FindAugment(Id) == nullptr; });
	Installed.RemoveAll([this](const FName& Id) { return !Owned.Contains(Id); });
	Nodes.RemoveAll([](const FName& Id) { return SparkData::FindNode(Id) == nullptr; });
	Installed.AddUnique(FName("emit_pulse"));
	bool bCore = false;
	for (const FName& Id : Installed)
	{
		bCore |= SparkData::FindAugment(Id)->Kind == ESparkAugmentKind::Core;
	}
	if (!bCore)
	{
		Installed.Add(FName("core_pilot"));
	}
	const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
	if (Json->TryGetArrayField(TEXT("best_time"), Values))
	{
		for (int32 i = 0; i < Values->Num() && i < BestTime.Num(); ++i)
		{
			BestTime[i] = static_cast<float>((*Values)[i]->AsNumber());
		}
	}
	if (Json->TryGetArrayField(TEXT("best_score"), Values))
	{
		for (int32 i = 0; i < Values->Num() && i < BestScore.Num(); ++i)
		{
			BestScore[i] = static_cast<int32>((*Values)[i]->AsNumber());
		}
	}
	IntrosSeen.Reset();
	if (Json->TryGetArrayField(TEXT("intros_seen"), Values))
	{
		for (const TSharedPtr<FJsonValue>& Value : *Values)
		{
			IntrosSeen.AddUnique(static_cast<int32>(Value->AsNumber()));
		}
	}
	const TSharedPtr<FJsonObject>* S = nullptr;
	if (Json->TryGetObjectField(TEXT("settings"), S))
	{
		Settings.MasterVolume = static_cast<float>((*S)->GetNumberField(TEXT("master_volume")));
		Settings.MusicVolume = static_cast<float>((*S)->GetNumberField(TEXT("music_volume")));
		Settings.SfxVolume = static_cast<float>((*S)->GetNumberField(TEXT("sfx_volume")));
		Settings.ScreenShake = static_cast<float>((*S)->GetNumberField(TEXT("screen_shake")));
		Settings.WindowMode = (*S)->GetIntegerField(TEXT("window_mode"));
		Settings.bVSync = (*S)->GetBoolField(TEXT("vsync"));
		Settings.Quality = (*S)->GetIntegerField(TEXT("quality"));
		Settings.bAimLine = (*S)->GetBoolField(TEXT("aim_line"));
		Settings.bShowHints = (*S)->GetBoolField(TEXT("show_hints"));
		Settings.bHighContrast = (*S)->GetBoolField(TEXT("high_contrast"));
	}
	++Revision;
}

void FSparkProfile::Save() const
{
	if (bSynthetic)
	{
		return;
	}
	TSharedRef<FJsonObject> Json = MakeShared<FJsonObject>();
	Json->SetNumberField(TEXT("levels_cleared"), LevelsCleared);
	Json->SetNumberField(TEXT("lumen"), Lumen);
	Json->SetNumberField(TEXT("lumen_earned"), LumenEarned);
	Json->SetArrayField(TEXT("owned"), Names(Owned));
	Json->SetArrayField(TEXT("installed"), Names(Installed));
	Json->SetArrayField(TEXT("nodes"), Names(Nodes));
	Json->SetArrayField(TEXT("unseen"), Names(Unseen));
	TArray<TSharedPtr<FJsonValue>> Times, Scores, Intros;
	for (float T : BestTime) { Times.Add(MakeShared<FJsonValueNumber>(T)); }
	for (int32 S : BestScore) { Scores.Add(MakeShared<FJsonValueNumber>(S)); }
	for (int32 I : IntrosSeen) { Intros.Add(MakeShared<FJsonValueNumber>(I)); }
	Json->SetArrayField(TEXT("best_time"), Times);
	Json->SetArrayField(TEXT("best_score"), Scores);
	Json->SetArrayField(TEXT("intros_seen"), Intros);
	TSharedRef<FJsonObject> S = MakeShared<FJsonObject>();
	S->SetNumberField(TEXT("master_volume"), Settings.MasterVolume);
	S->SetNumberField(TEXT("music_volume"), Settings.MusicVolume);
	S->SetNumberField(TEXT("sfx_volume"), Settings.SfxVolume);
	S->SetNumberField(TEXT("screen_shake"), Settings.ScreenShake);
	S->SetNumberField(TEXT("window_mode"), Settings.WindowMode);
	S->SetBoolField(TEXT("vsync"), Settings.bVSync);
	S->SetNumberField(TEXT("quality"), Settings.Quality);
	S->SetBoolField(TEXT("aim_line"), Settings.bAimLine);
	S->SetBoolField(TEXT("show_hints"), Settings.bShowHints);
	S->SetBoolField(TEXT("high_contrast"), Settings.bHighContrast);
	Json->SetObjectField(TEXT("settings"), S);
	FString Text;
	FJsonSerializer::Serialize(Json, TJsonWriterFactory<>::Create(&Text));
	FFileHelper::SaveStringToFile(Text, *ProfilePath());
}

int32 FSparkProfile::WattBudget() const
{
	int32 Budget = 0;
	for (const FName& Id : Installed)
	{
		const FSparkAugment* A = SparkData::FindAugment(Id);
		Budget = FMath::Max(Budget, A ? A->Budget : 0);
	}
	return Budget + (HasNode("glow_5") ? 2 : 0);
}

int32 FSparkProfile::WattsUsed() const
{
	int32 Used = 0;
	for (const FName& Id : Installed)
	{
		const FSparkAugment* A = SparkData::FindAugment(Id);
		Used += A ? A->Watts : 0;
	}
	return Used;
}

bool FSparkProfile::CanInstall(FName Id, FString* OutWhy) const
{
	const FSparkAugment* A = SparkData::FindAugment(Id);
	if (!A || !Owns(Id))
	{
		if (OutWhy) { *OutWhy = TEXT("NOT FOUND YET"); }
		return false;
	}
	if (IsInstalled(Id))
	{
		if (OutWhy) { *OutWhy = TEXT("INSTALLED"); }
		return false;
	}
	// A core or a plate replaces the one that is in; its watts come back first.
	int32 Used = WattsUsed();
	int32 Budget = WattBudget();
	for (const FName& Other : Installed)
	{
		const FSparkAugment* B = SparkData::FindAugment(Other);
		if (B && B->Kind == A->Kind && (A->Kind == ESparkAugmentKind::Core || A->Kind == ESparkAugmentKind::Plating))
		{
			Used -= B->Watts;
			Budget -= B->Budget;
		}
	}
	Budget += A->Budget;
	if (Used + A->Watts > Budget)
	{
		if (OutWhy)
		{
			const int32 Short = Used + A->Watts - Budget;
			*OutWhy = FString::Printf(TEXT("NEEDS %d MORE WATT%s"), Short, Short == 1 ? TEXT("") : TEXT("S"));
		}
		return false;
	}
	return true;
}

bool FSparkProfile::Install(FName Id)
{
	if (!CanInstall(Id))
	{
		return false;
	}
	const FSparkAugment* A = SparkData::FindAugment(Id);
	if (A->Kind == ESparkAugmentKind::Core || A->Kind == ESparkAugmentKind::Plating)
	{
		Installed.RemoveAll([A](const FName& Other) { const FSparkAugment* B = SparkData::FindAugment(Other); return B && B->Kind == A->Kind; });
	}
	Installed.Add(Id);
	Unseen.Remove(Id);
	Touch();
	return true;
}

bool FSparkProfile::CanRemove(FName Id) const
{
	const FSparkAugment* A = SparkData::FindAugment(Id);
	if (!A || !IsInstalled(Id) || A->Kind == ESparkAugmentKind::Limb || A->Kind == ESparkAugmentKind::Core || Id == FName("emit_pulse"))
	{
		return false;
	}
	return true;
}

bool FSparkProfile::Remove(FName Id)
{
	if (!CanRemove(Id))
	{
		return false;
	}
	Installed.Remove(Id);
	Touch();
	return true;
}

void FSparkProfile::Grant(FName Id)
{
	if (!SparkData::FindAugment(Id) || Owns(Id))
	{
		return;
	}
	Owned.Add(Id);
	Unseen.AddUnique(Id);
	// Straight onto the robot when the budget allows; otherwise it waits on the workbench.
	if (CanInstall(Id))
	{
		const FSparkAugment* A = SparkData::FindAugment(Id);
		if (A->Kind == ESparkAugmentKind::Core || A->Kind == ESparkAugmentKind::Plating)
		{
			Installed.RemoveAll([A](const FName& Other) { const FSparkAugment* B = SparkData::FindAugment(Other); return B && B->Kind == A->Kind; });
		}
		Installed.Add(Id);
	}
	Touch();
}

bool FSparkProfile::CanBuy(FName Id, FString* OutWhy) const
{
	const FSparkNode* N = SparkData::FindNode(Id);
	if (!N)
	{
		return false;
	}
	if (HasNode(Id))
	{
		if (OutWhy) { *OutWhy = TEXT("LIT"); }
		return false;
	}
	for (const FSparkNode& Other : SparkData::Nodes())
	{
		if (Other.Branch == N->Branch && Other.Tier == N->Tier - 1 && !HasNode(Other.Id))
		{
			if (OutWhy) { *OutWhy = FString::Printf(TEXT("NEEDS %s"), Other.Name); }
			return false;
		}
	}
	if (Lumen < N->Cost)
	{
		if (OutWhy) { *OutWhy = FString::Printf(TEXT("%d LUMEN SHORT"), N->Cost - Lumen); }
		return false;
	}
	return true;
}

bool FSparkProfile::Buy(FName Id)
{
	if (!CanBuy(Id))
	{
		return false;
	}
	Lumen -= SparkData::FindNode(Id)->Cost;
	Nodes.Add(Id);
	Touch();
	return true;
}

void FSparkProfile::Respec()
{
	for (const FName& Id : Nodes)
	{
		Lumen += SparkData::FindNode(Id)->Cost;
	}
	Nodes.Reset();
	// The overclock may have been holding something up.
	while (WattsUsed() > WattBudget())
	{
		bool bRemoved = false;
		for (int32 i = Installed.Num() - 1; i >= 0 && !bRemoved; --i)
		{
			if (CanRemove(Installed[i]))
			{
				Installed.RemoveAt(i);
				bRemoved = true;
			}
		}
		if (!bRemoved)
		{
			break;
		}
	}
	Touch();
}

void FSparkProfile::AddLumen(int32 Amount)
{
	Lumen += Amount;
	LumenEarned += Amount;
}

bool FSparkProfile::CompleteLevel(int32 LevelIndex, float Time, int32 Score)
{
	bool bBest = false;
	if (BestTime.IsValidIndex(LevelIndex))
	{
		bBest = BestTime[LevelIndex] <= 0.0f || Time < BestTime[LevelIndex];
		if (bBest)
		{
			BestTime[LevelIndex] = Time;
		}
		BestScore[LevelIndex] = FMath::Max(BestScore[LevelIndex], Score);
	}
	LevelsCleared = FMath::Clamp(FMath::Max(LevelsCleared, LevelIndex + 1), 0, SparkData::Levels().Num());
	Touch();
	return bBest;
}

void FSparkProfile::MarkIntroSeen(int32 LevelIndex)
{
	IntrosSeen.AddUnique(LevelIndex);
	Save();
}

FSparkStats FSparkProfile::Stats() const
{
	FSparkStats S;
	S.WattBudget = WattBudget();
	S.WattsUsed = WattsUsed();
	for (const FName& Id : Installed)
	{
		if (const FSparkAugment* A = SparkData::FindAugment(Id))
		{
			S.Abilities |= A->Abilities;
			S.MaxHealth += A->Health;
		}
	}
	S.bHeavy = IsInstalled("plate_bulwark");
	S.bMirror = IsInstalled("plate_mirror");
	S.AirJumps = S.Has(ESparkAbility::DoubleJump) ? 1 : 0;
	if (HasNode("beam_1")) { S.FireRate *= 1.15f; }
	if (HasNode("beam_2")) { S.BoltDamage *= 1.25f; }
	S.bPierce = HasNode("beam_3");
	if (HasNode("beam_4")) { S.ScatterPellets = 9; }
	if (HasNode("beam_5")) { S.LanceCharge *= 0.6f; }
	S.bSplitOnKill = HasNode("beam_6");
	if (HasNode("edge_1")) { S.DashRecharge *= 0.75f; }
	if (HasNode("edge_2")) { S.BladeReach *= 1.2f; }
	if (HasNode("edge_3") && S.AirJumps > 0) { S.AirJumps += 1; }
	if (HasNode("edge_4")) { S.BladeDamage *= 1.5f; }
	S.bGhostStep = HasNode("edge_5");
	S.bAfterburn = HasNode("edge_6");
	if (HasNode("glow_1")) { S.MaxHealth += 1; }
	if (HasNode("glow_2")) { S.MaxEnergy += 1; }
	if (HasNode("glow_3")) { S.EnergyGain *= 2.0f; }
	if (HasNode("glow_4")) { S.MaxHealth += 1; }
	S.bReturnFire = HasNode("glow_6");
	if (S.bHeavy) { S.DashRecharge *= 1.6f; }
	return S;
}

void FSparkProfile::MakeSynthetic(int32 LevelIndex)
{
	bSynthetic = true;
	LevelsCleared = LevelIndex;
	Owned = { FName("core_pilot"), FName("emit_pulse") };
	Installed = Owned;
	Nodes.Reset();
	Unseen.Reset();
	// Everything found in the levels before this one, switched on in table order while the watts last.
	for (const FSparkAugment& A : SparkData::Augments())
	{
		if (A.Level >= 1 && A.Level <= LevelIndex)
		{
			Owned.AddUnique(A.Id);
		}
	}
	for (const FSparkAugment& A : SparkData::Augments())
	{
		if (Owns(A.Id) && !IsInstalled(A.Id) && A.Kind != ESparkAugmentKind::Plating && CanInstall(A.Id))
		{
			if (A.Kind == ESparkAugmentKind::Core)
			{
				Installed.RemoveAll([](const FName& Other) { return SparkData::FindAugment(Other)->Kind == ESparkAugmentKind::Core; });
			}
			Installed.Add(A.Id);
		}
	}
	if (Owns("plate_scrap") && CanInstall("plate_scrap"))
	{
		Installed.Add("plate_scrap");
	}
	// And the lumen a decent run would have brought: spent on the cheapest nodes, branch by branch.
	Lumen = 420 * LevelIndex;
	for (bool bBought = true; bBought;)
	{
		bBought = false;
		const FSparkNode* Best = nullptr;
		for (const FSparkNode& N : SparkData::Nodes())
		{
			if (CanBuy(N.Id) && (!Best || N.Cost < Best->Cost))
			{
				Best = &N;
			}
		}
		if (Best)
		{
			Lumen -= Best->Cost;
			Nodes.Add(Best->Id);
			bBought = true;
		}
	}
	++Revision;
}
