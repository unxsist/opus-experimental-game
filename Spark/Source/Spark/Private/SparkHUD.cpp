#include "SparkHUD.h"

#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Framework/Application/SlateApplication.h"
#include "SSparkHud.h"
#include "SSparkIntro.h"
#include "SSparkMenu.h"
#include "SSparkWorkbench.h"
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
	Menu = SNew(SSparkMenu);
	Workbench = SNew(SSparkWorkbench);
	Intro = SNew(SSparkIntro);
	Viewport->AddViewportWidgetContent(Menu.ToSharedRef(), 20);
	Viewport->AddViewportWidgetContent(Workbench.ToSharedRef(), 21);
	Viewport->AddViewportWidgetContent(Intro.ToSharedRef(), 22);
	Menu->SetVisibility(EVisibility::Collapsed);
	Workbench->SetVisibility(EVisibility::Collapsed);
	Intro->SetVisibility(EVisibility::Collapsed);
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
	if (UGameViewportClient* Viewport = GetWorld()->GetGameViewport())
	{
		if (Menu.IsValid()) { Viewport->RemoveViewportWidgetContent(Menu.ToSharedRef()); }
		if (Workbench.IsValid()) { Viewport->RemoveViewportWidgetContent(Workbench.ToSharedRef()); }
		if (Intro.IsValid()) { Viewport->RemoveViewportWidgetContent(Intro.ToSharedRef()); }
	}
	Menu.Reset();
	Workbench.Reset();
	Intro.Reset();
	Focused.Reset();
	Super::EndPlay(EndPlayReason);
}

void ASparkHUD::OnSparkEvent(ESparkEvent Type, float Value, const FVector& Where)
{
	if (Widget.IsValid())
	{
		Widget->HandleEvent(Type, Value);
	}
}

void ASparkHUD::ShowScreen(ESparkScreen Screen)
{
	// One screen at a time; whichever is up owns the keyboard, the pad and the pointer.
	TSharedPtr<SWidget> Up;
	if (SSparkMenu::Handles(Screen)) { Up = Menu; }
	if (SSparkWorkbench::Handles(Screen)) { Up = Workbench; }
	if (SSparkIntro::Handles(Screen)) { Up = Intro; }
	for (const TSharedPtr<SWidget>& Each : { TSharedPtr<SWidget>(Menu), TSharedPtr<SWidget>(Workbench), TSharedPtr<SWidget>(Intro) })
	{
		if (Each.IsValid())
		{
			Each->SetVisibility(Each == Up ? EVisibility::Visible : EVisibility::Collapsed);
		}
	}
	APlayerController* PC = GetOwningPlayerController();
	if (Up.IsValid())
	{
		if (PC)
		{
			PC->bShowMouseCursor = true;
			if (FSparkFlow::IsHub())
			{
				PC->CurrentMouseCursor = EMouseCursor::Default;
			}
		}
		FSlateApplication::Get().SetAllUserFocus(Up, EFocusCause::SetDirectly);
		FSlateApplication::Get().SetKeyboardFocus(Up, EFocusCause::SetDirectly);
	}
	else
	{
		FSlateApplication::Get().SetAllUserFocusToGameViewport();
	}
	Focused = Up;
}

void ASparkHUD::TickTour(float DeltaSeconds)
{
	// -tour in the hub: walk through every screen on a clock, for a recording nobody has to click through.
	static float Clock = 0.0f;
	static int32 Step = 0;
	struct FStop { float At; ESparkScreen Screen; };
	static const FStop Stops[] = { { 6.0f, ESparkScreen::MainMenu }, { 17.0f, ESparkScreen::LevelSelect }, { 27.0f, ESparkScreen::Settings },
		{ 41.0f, ESparkScreen::Workbench }, { 86.0f, ESparkScreen::MainMenu } };
	Clock += DeltaSeconds;
	if (Step < UE_ARRAY_COUNT(Stops) && Clock >= Stops[Step].At)
	{
		FSparkFlow::Show(Stops[Step].Screen);
		++Step;
	}
}

void ASparkHUD::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Widget.IsValid())
	{
		return;
	}
	static const bool bTour = FParse::Param(FCommandLine::Get(), TEXT("tour")) && !FParse::Param(FCommandLine::Get(), TEXT("still"));
	if (bTour && FSparkFlow::IsHub())
	{
		TickTour(DeltaSeconds);
	}
	const ESparkScreen UpNow = FSparkFlow::Screen();
	// Re-assert the focus if something took it (a click on the bare viewport, alt-tab).
	const bool bLostFocus = Focused.IsValid() && !Focused->HasAnyUserFocus().IsSet();
	if (ShownScreen != static_cast<int32>(UpNow) || bLostFocus)
	{
		ShownScreen = static_cast<int32>(UpNow);
		ShowScreen(UpNow);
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
		static const float ShadeOf[] = { 0.3f, 1.0f, 0.45f, 1.0f, 0.0f };
		Frame.Shade = ShadeOf[FMath::Clamp(Spark::Biome(), 0, 4)];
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
	const EVisibility Wanted = bShowHUD && !FSparkFlow::IsHub() ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
	if (Widget->GetVisibility() != Wanted)
	{
		Widget->SetVisibility(Wanted);
	}
}
