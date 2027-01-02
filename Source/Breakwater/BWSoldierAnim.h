#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "BWTypes.h"
#include "BWSoldierAnim.generated.h"

class UAnimSequence;

/** Snapshot of what the soldier is doing, copied from the game thread each frame. */
struct FBWSoldierState
{
	const UAnimSequence* Idle = nullptr;
	const UAnimSequence* Walk = nullptr;
	const UAnimSequence* Run = nullptr;
	const UAnimSequence* Sprint = nullptr;
	const UAnimSequence* Crouch = nullptr;
	const UAnimSequence* Reload = nullptr;
	const UAnimSequence* Throw = nullptr;
	const UAnimSequence* Ride = nullptr;		// steering full left at the start, full right at the end

	float WalkWeight = 0.f;
	float RunWeight = 0.f;
	float SprintWeight = 0.f;
	float CrouchWeight = 0.f;
	float ReloadWeight = 0.f;
	float ReloadPhase = 0.f;
	float ThrowWeight = 0.f;
	float ThrowPhase = 0.f;
	float RideWeight = 0.f;
	float DownWeight = 0.f;			// sat on the ground, hurt
	float DiveWeight = 0.f;			// falling, arms and legs out
	float HangWeight = 0.f;			// under a parachute
	float RidePhase = 0.5f;
	float StridePhase = 0.f;		// 0..1, shared by walk, run and sprint so the feet stay in step
	float IdleTime = 0.f;
	float HipYaw = 0.f;				// degrees the legs turn away from the chest when strafing
	float AimPitch = 0.f;			// degrees, up is positive
	float Kick = 0.f;
	FVector2D Flinch = FVector2D::ZeroVector;
};

/**
 * Blends the soldier's clips in code: motion-captured legs that turn towards the direction of travel,
 * a torso that follows the aim, and the reload layered over the arms.
 */
struct FBWSoldierAnimProxy : public FAnimInstanceProxy
{
	FBWSoldierAnimProxy() = default;
	explicit FBWSoldierAnimProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

	FBWSoldierState State;
};

UCLASS(Transient)
class BREAKWATER_API UBWSoldierAnim : public UAnimInstance
{
	GENERATED_BODY()

public:
	void SetWeapon(EBWWeapon InWeapon);
	void PlayReload(float Duration);
	void StopReload() { ReloadDuration = 0.f; }
	void AddKick(float Amount) { Kick = FMath::Min(Kick + Amount, 2.f); }
	void AddFlinch(const FVector2D& Amount) { Flinch += Amount; }

	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

	FBWSoldierState Current;

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override { return new FBWSoldierAnimProxy(this); }
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override { delete InProxy; }

private:
	EBWWeapon Weapon = EBWWeapon::Carbine;
	bool bWeaponDirty = true;
	bool bBackpedal = false;
	float SmoothedSpeed = 0.f;
	float Kick = 0.f;
	FVector2D Flinch = FVector2D::ZeroVector;
	float ReloadTime = 0.f;
	float ReloadDuration = 0.f;
};
