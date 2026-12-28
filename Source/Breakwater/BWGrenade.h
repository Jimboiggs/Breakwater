#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BWTypes.h"
#include "BWGrenade.generated.h"

class ABWCharacter;
class UAudioComponent;
class UPointLightComponent;
class UStaticMeshComponent;

/** Anything that has left somebody's hand: grenades, sticky charges, bottles and mines. */
UCLASS()
class BREAKWATER_API ABWGrenade : public AActor
{
	GENERATED_BODY()

public:
	ABWGrenade();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;

	void Launch(ABWCharacter* InThrower, EBWGear InKind, const FVector& InVelocity, float FuseLeft);
	ABWCharacter* GetThrower() const { return Thrower.Get(); }
	EBWGear GetKind() const { return Kind; }
	bool IsPlanted() const { return bPlanted; }
	/** Shot, or caught in somebody else's blast. Only charges and mines mind. */
	void SetOff(ABWCharacter* Who, float Delay);

	static constexpr float Gravity = 1050.f;
	static constexpr float Radius = 3.6f;
	static constexpr int32 MaxMines = 2;

	/** The gentlest throw of a given speed that lands on Target. Returns false when it is out of range. */
	static bool Aim(const FVector& From, const FVector& Target, float Speed, FVector& OutVelocity);

private:
	void Fly(float DeltaSeconds);
	void Stick(const FHitResult& Hit);
	void Plant(const FHitResult& Hit);
	void WatchForFeet();
	void GoOff();

	UPROPERTY(VisibleAnywhere, Category = "Breakwater") TObjectPtr<UStaticMeshComponent> Shell;
	TWeakObjectPtr<ABWCharacter> Thrower;
	TWeakObjectPtr<ABWCharacter> StuckTo;
	EBWGear Kind = EBWGear::Frag;
	FVector Velocity = FVector::ZeroVector;
	FVector Spin = FVector::ZeroVector;		// axis times radians per second
	float GoesOffAt = 0.f;
	float NextClink = 0.f;
	float NextBeep = 0.f;
	float NextFlame = 0.f;
	float ArmedAt = 0.f;
	bool bLaunched = false;
	bool bResting = false;
	bool bPlanted = false;
	bool bTripped = false;
};

/** A smoke grenade's cloud. Nobody can see through it: not you, not the bots, not aim assist. */
UCLASS()
class BREAKWATER_API ABWSmoke : public AActor
{
	GENERATED_BODY()

public:
	ABWSmoke();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;

	/** True if there is enough of it between two places to hide one from the other. */
	bool Blocks(const FVector& From, const FVector& To) const;
	/** 0 outside, 1 well inside. */
	float Depth(const FVector& Eye) const;

	static constexpr float Full = 400.f;		// radius once it has spread
	static constexpr float Lasts = 15.f;

private:
	float RadiusNow() const;
	FVector Heart() const { return GetActorLocation() + FVector(0.f, 0.f, 95.f); }
	float Age = 0.f;
	float NextPuff = 0.f;
};

/** Burning petrol. It spreads over the floor from where the bottle broke, but not through walls. */
UCLASS()
class BREAKWATER_API ABWFire : public AActor
{
	GENERATED_BODY()

public:
	ABWFire();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;

	void Light(ABWCharacter* InThrower, const FVector& InNormal);
	ABWCharacter* GetThrower() const { return Thrower.Get(); }
	/** Would feet at this spot be in the flames? Margin widens it. */
	bool Covers(const FVector& Feet, float Margin) const;

	static constexpr float Spread = 240.f;
	static constexpr float BurnTime = 7.f;

private:
	UPROPERTY(VisibleAnywhere, Category = "Breakwater") TObjectPtr<UPointLightComponent> Glow;
	UPROPERTY() TObjectPtr<UAudioComponent> Roar;
	TWeakObjectPtr<ABWCharacter> Thrower;
	TArray<FVector> Pools;
	float LitAt = 0.f;
	float NextFlame = 0.f;
	float NextBite = 0.f;
};
