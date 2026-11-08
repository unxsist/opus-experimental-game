#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "StormHUD.generated.h"

class SStormHud;

/** Puts the storm's broadcast-style Slate HUD on the game viewport and keeps it pointed at the player's storm. */
UCLASS()
class CODEROOD_API AStormHUD : public AHUD
{
	GENERATED_BODY()

public:
	AStormHUD();

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	TSharedPtr<SStormHud> Widget;
};
