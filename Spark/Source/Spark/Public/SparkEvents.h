#pragma once

#include "CoreMinimal.h"

/** Things that happen in play. The HUD and the sound listen; the character and the level send. */
enum class ESparkEvent : uint8
{
	Jump,            // from the ground
	WallJump,        // Value: wall side (-1 left, +1 right)
	Land,            // Value: impact 0..1
	DashStart,       // Where: dash direction (unit vector in X/Z)
	DashEnd,
	Switch,          // Value: the new color (0 cyan, 1 amber)
	Die,             // Where: world location
	Respawn,
	MoteCollected,   // Value: motes collected so far; Where: world location
	CrystalUsed,     // a dash crystal refilled the dash
	CheckpointLit,   // Where: world location
	BarrierPassed,   // sent every frame while inside a matching light barrier; Where: world location
	LampWoke,        // Where: world location of the lamp
	WallSlide,       // sent every frame while sliding down a wall; Value: wall side
	Finish,
	ChaseStart,      // the grinder wakes behind the robot
};

/**
 * One static hub: FSparkEvents::Send(ESparkEvent::Jump) from gameplay code,
 * FSparkEvents::OnEvent().AddUObject(...) to listen (remove the handle in EndPlay).
 * Game thread only.
 */
struct SPARK_API FSparkEvents
{
	DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnEvent, ESparkEvent /*Type*/, float /*Value*/, const FVector& /*Where*/);

	static FOnEvent& OnEvent();

	static void Send(ESparkEvent Type, float Value = 0.0f, const FVector& Where = FVector::ZeroVector)
	{
		OnEvent().Broadcast(Type, Value, Where);
	}
};
