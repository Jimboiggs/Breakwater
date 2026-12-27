#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BWQuadMotion.h"
#include "BWQuad.generated.h"

class ABWCharacter;
class UAudioComponent;
class UBoxComponent;
class UStaticMeshComponent;

/**
 * A quad bike. Walk up, get on, drive. Anyone in front of it when it is moving gets run over.
 * It is moved by FBWQuadMotion rather than the physics engine, so it always behaves the same.
 */
UCLASS()
class BREAKWATER_API ABWQuad : public AActor
{
	GENERATED_BODY()

public:
	ABWQuad();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual FVector GetVelocity() const override { return FVector(Motion.VX, Motion.VY, Motion.VZ); }

	void SetHome(const FTransform& Where, int32 PaintIndex);
	void GoHome();

	/** Throttle and steering run -1 to 1. Call every frame while driving. */
	void SetControls(float InThrottle, float InSteer, bool bInHandbrake);

	bool CanMount(const ABWCharacter* Who) const;
	void Mount(ABWCharacter* Who);
	void Dismount();
	ABWCharacter* GetDriver() const { return Driver.Get(); }

	/** Along the way it faces, cm/s. Negative in reverse. */
	float GetForwardSpeed() const { return Motion.Forward(); }
	float GetSpeed() const { return Motion.Speed(); }
	float GetSteer() const { return Motion.Steer; }
	bool IsAirborne() const { return Motion.bAirborne; }

	static constexpr float ReachDistance = 230.f;
	/** From the bike's origin on the ground to where a rider's capsule centre goes. */
	static constexpr float RiderHeight = 91.f;

private:
	void Step(float Dt);
	void MoveLevel(float Dt);
	float ProbeGround(float Dt);
	void RunPeopleOver();
	void ShoveQuads();
	void UpdateWheels(float DeltaSeconds);
	void UpdateSound(float DeltaSeconds);
	bool FindExit(FVector& OutPlace) const;

	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Hull;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Body;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Bars;
	UPROPERTY(VisibleAnywhere) TArray<TObjectPtr<UStaticMeshComponent>> Wheels;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UAudioComponent> Engine;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UAudioComponent> Skid;

	FBWQuadMotion Motion;
	FTransform Home;
	TWeakObjectPtr<ABWCharacter> Driver;
	TWeakObjectPtr<ABWCharacter> LastDriver;		// still answers for the bike for a moment after jumping off
	float LeftAt = -100.f;
	TMap<TWeakObjectPtr<ABWCharacter>, float> Struck;

	float Throttle = 0.f;
	float SteerInput = 0.f;
	bool bHandbrake = false;
	bool bResting = false;

	float Pitch = 0.f;
	float Roll = 0.f;
	float WheelDrop[4] = {};
	float WheelSpin = 0.f;
	float Revs = 0.f;
	float NextDust = 0.f;
	float NextThud = 0.f;
};
