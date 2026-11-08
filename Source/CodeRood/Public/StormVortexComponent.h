#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "StormVortexComponent.generated.h"

class AStormPawn;
class AStormFodderField;

/**
 * The wind field. Wakes props near the storm, drags them along a Rankine vortex
 * (solid-body rotation inside the core, falling off outside it), lifts what the storm
 * can carry, and hands captured props to the debris orbit.
 */
UCLASS(ClassGroup = (Storm), meta = (BlueprintSpawnableComponent))
class CODEROOD_API UStormVortexComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UStormVortexComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Bodies the vortex pushed this frame (for stats and budgets). */
	int32 GetActiveBodyCount() const { return ActiveBodies; }

	/** What happened this frame, for frame-time diagnostics. */
	int32 FrameFodderCaptured = 0;
	int32 FramePropsCaptured = 0;
	int32 FrameWoken = 0;

	/** Wind velocity the vortex wants at a world location. */
	FVector WindVelocityAt(const FVector& Location, bool bLiftable) const;

private:
	AStormPawn* GetStorm() const;

	int32 ActiveBodies = 0;
	float LastBumpTime = -100.0f;
	float NextDiagnosticTime = 0.0f;
	int32 CapturedTotal = 0;
	int32 ShovedTotal = 0;
	int32 FodderTotal = 0;

	void CaptureFodder(const FVector& Center, float Radius, float Lift);
	TArray<TWeakObjectPtr<AStormFodderField>> FodderFields;
	float NextFodderRefreshTime = 0.0f;
};
