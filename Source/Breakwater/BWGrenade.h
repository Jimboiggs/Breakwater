#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BWGrenade.generated.h"

class ABWCharacter;
class UStaticMeshComponent;

/** A fragmentation grenade in flight. Bounces, rolls, and goes off when the fuse runs out. */
UCLASS()
class BREAKWATER_API ABWGrenade : public AActor
{
	GENERATED_BODY()

public:
	ABWGrenade();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;

	void Launch(ABWCharacter* InThrower, const FVector& InVelocity, float FuseLeft);
	ABWCharacter* GetThrower() const { return Thrower.Get(); }

	static constexpr float Fuse = 4.f;
	static constexpr float Gravity = 1050.f;
	static constexpr float Radius = 3.6f;

	/** The gentlest throw of a given speed that lands on Target. Returns false when it is out of range. */
	static bool Aim(const FVector& From, const FVector& Target, float Speed, FVector& OutVelocity);

private:
	UPROPERTY(VisibleAnywhere, Category = "Breakwater") TObjectPtr<UStaticMeshComponent> Shell;
	TWeakObjectPtr<ABWCharacter> Thrower;
	FVector Velocity = FVector::ZeroVector;
	FVector Spin = FVector::ZeroVector;		// axis times radians per second
	float GoesOffAt = 0.f;
	float NextClink = 0.f;
	bool bResting = false;
};
