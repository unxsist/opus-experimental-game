#include "StormHUD.h"

#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "SStormHud.h"
#include "StormPawn.h"

AStormHUD::AStormHUD()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
}

void AStormHUD::BeginPlay()
{
	Super::BeginPlay();

	const APlayerController* PC = GetOwningPlayerController();
	UGameViewportClient* Viewport = GetWorld()->GetGameViewport();
	if (!Viewport || !PC || !PC->IsLocalController())
	{
		return;
	}
	Widget = SNew(SStormHud);
	Viewport->AddViewportWidgetContent(Widget.ToSharedRef(), 10);
}

void AStormHUD::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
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

void AStormHUD::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (Widget.IsValid())
	{
		Widget->SetStorm(Cast<AStormPawn>(GetOwningPawn()));
		// Honors the "showhud" console command, handy for clean captures.
		const EVisibility Wanted = bShowHUD ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
		if (Widget->GetVisibility() != Wanted)
		{
			Widget->SetVisibility(Wanted);
		}
	}
}
