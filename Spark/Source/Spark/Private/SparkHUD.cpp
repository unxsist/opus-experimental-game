#include "SparkHUD.h"

#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "SSparkHud.h"
#include "SparkCharacter.h"
#include "SparkFlow.h"
#include "SparkProfile.h"
#include "SparkLevel.h"

ASparkHUD::ASparkHUD()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
}

void ASparkHUD::BeginPlay()
{
	Super::BeginPlay();

	const APlayerController* PC = GetOwningPlayerController();
	UGameViewportClient* Viewport = GetWorld()->GetGameViewport();
	if (!Viewport || !PC || !PC->IsLocalController() || FParse::Param(FCommandLine::Get(), TEXT("nohud")))
	{
		return;
	}
	Widget = SNew(SSparkHud);
	Viewport->AddViewportWidgetContent(Widget.ToSharedRef(), 10);
	EventHandle = FSparkEvents::OnEvent().AddUObject(this, &ASparkHUD::OnSparkEvent);
}

void ASparkHUD::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	FSparkEvents::OnEvent().Remove(EventHandle);
	if (Widget.IsValid())
	{
		if (UGameViewportClient* Viewport = GetWorld()->GetGameViewport())
		{
			Viewport->RemoveViewportWidgetContent(Widget.ToSharedRef());
		}
		Widget.Reset();
	}
	Super::EndPlay(EndPlayReason);
}

void ASparkHUD::OnSparkEvent(ESparkEvent Type, float Value, const FVector& Where)
{
	if (Widget.IsValid())
	{
		Widget->HandleEvent(Type, Value);
	}
}

void ASparkHUD::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Widget.IsValid())
	{
		return;
	}

	FSparkHudFrame Frame;
	const APlayerController* PC = GetOwningPlayerController();
	if (const ASparkCharacter* Robot = Cast<ASparkCharacter>(GetOwningPawn()))
	{
		Frame.bValid = true;
		Frame.Polarity = Robot->GetPolarity();
		Frame.bHasDash = Robot->HasDash();
		Frame.bDead = Robot->IsDead();
		Frame.bFinished = Robot->IsFinished();
		Frame.Motes = Robot->GetMotes();
		Frame.Deaths = Robot->GetDeaths();
		Frame.RunTime = Robot->GetRunTime();
		Frame.Speed = static_cast<float>(Robot->GetVelocity().Size());
		Frame.Chain = Robot->GetChain();
		Frame.Health = Robot->GetHealth();
		Frame.MaxHealth = Robot->GetMaxHealth();
		Frame.SinceHurt = Robot->GetSinceHurt();
		Frame.Energy = Robot->GetEnergy();
		Frame.Weapon = Robot->GetWeapon();
		Frame.WeaponsOwned = Robot->GetWeaponsOwned();
		Frame.LanceCharge = Robot->GetLanceCharge();
		Frame.GrappleCooldown = Robot->GetGrappleCooldown();
		Frame.OverdriveLeft = Robot->GetOverdriveLeft();
		Frame.bGamepadAim = Robot->IsGamepadAim();
		Frame.bHasAim = !Robot->IsDead() && !Robot->IsFinished();
		Frame.Combo = Robot->GetCombo();
		Frame.ComboLeft = Robot->GetComboLeft();
		Frame.Score = Robot->GetScore();
		Frame.Kills = Robot->GetKills();
		Frame.BestCombo = Robot->GetBestCombo();
		Frame.bHub = FSparkFlow::IsHub();
		Frame.Abilities = Robot->GetStats().Abilities;
		Frame.Lumen = FSparkProfile::Get().Lumen;
		Frame.LumenRun = Robot->GetLumenRun();
		Frame.WattsUsed = Robot->GetStats().WattsUsed;
		Frame.WattBudget = Robot->GetStats().WattBudget;

		// Where the robot is on screen, as a fraction of the viewport: sparks fly from there.
		int32 SizeX = 0;
		int32 SizeY = 0;
		FVector2D Screen;
		if (PC)
		{
			PC->GetViewportSize(SizeX, SizeY);
			if (SizeX > 0 && SizeY > 0 && PC->ProjectWorldLocationToScreen(Robot->GetActorLocation(), Screen))
			{
				Frame.PlayerScreen = FVector2f(
					FMath::Clamp(static_cast<float>(Screen.X) / SizeX, 0.0f, 1.0f),
					FMath::Clamp(static_cast<float>(Screen.Y) / SizeY, 0.0f, 1.0f));
			}
			FVector2D AimAt;
			if (SizeX > 0 && SizeY > 0 && PC->ProjectWorldLocationToScreen(Robot->GetAimPoint(), AimAt))
			{
				Frame.AimScreen = FVector2f(
					FMath::Clamp(static_cast<float>(AimAt.X) / SizeX, 0.0f, 1.0f),
					FMath::Clamp(static_cast<float>(AimAt.Y) / SizeY, 0.0f, 1.0f));
			}
		}
	}
	if (const ASparkLevel* Level = ASparkLevel::Get(this))
	{
		Frame.MoteTotal = Level->GetMoteCount();
		Frame.LevelWidth = Level->GetWidth();
		Frame.bArena = Level->IsArenaActive();
		Frame.Wave = Level->GetWave();
		Frame.Waves = Level->GetWaves();
		Frame.EnemiesLeft = Level->GetEnemiesLeft();
		Frame.bBoss = Level->IsBossActive();
		Frame.BossHealth = Level->GetBossHealth();
		Frame.BossPhase = Level->GetBossPhase();
		Frame.Cells = Level->GetCellsTaken();
		Frame.CellTotal = Level->GetCellCount();
	}
	Widget->SetFrame(Frame);

	// Honors the "showhud" console command, handy for clean captures.
	const EVisibility Wanted = bShowHUD ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
	if (Widget->GetVisibility() != Wanted)
	{
		Widget->SetVisibility(Wanted);
	}
}
