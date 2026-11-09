#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "SparkEvents.h"
#include "SparkHUD.generated.h"

class SSparkHud;

/**
 * Puts the Slate HUD (SSparkHud) on the game viewport, feeds it the robot's state every frame and
 * forwards gameplay events to it. Hidden by the "showhud" console command or -nohud.
 */
UCLASS()
class SPARK_API ASparkHUD : public AHUD
{
	GENERATED_BODY()

public:
	ASparkHUD();

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void OnSparkEvent(ESparkEvent Type, float Value, const FVector& Where);

	TSharedPtr<SSparkHud> Widget;
	FDelegateHandle EventHandle;
};
