#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "GameFramework/Actor.h"
#include "BWTrail.h"
#include "BWTypes.h"
#include "BWGrenade.generated.h"

class ABWCharacter;
class UAudioComponent;
class UPointLightComponent;
class USceneComponent;
class UStaticMeshComponent;

/** What a grenade is up to. */
UENUM()
enum class EBWToss : uint8
{
	Waiting,
	Flying,
	Lying,			// come to rest
	Holding,		// stuck to something
	Planted,
	Tripped			// somebody has walked over it
};

/** What other PCs need to know about a grenade to draw the same one. */
USTRUCT()
struct FBWToss
{
	GENERATED_BODY()

	UPROPERTY() EBWToss Stage = EBWToss::Waiting;
	UPROPERTY() EBWGear Kind = EBWGear::Frag;
	UPROPERTY() uint8 Token = 0;				// which of the thrower's throws it was
	UPROPERTY() float Boom = 0.f;				// when it goes off, by the host's clock
	UPROPERTY() FVector_NetQuantize10 At = FVector::ZeroVector;		// against Onto, if there is one
	UPROPERTY() FVector_NetQuantize Velocity = FVector::ZeroVector;
	UPROPERTY() FRotator Turn = FRotator::ZeroRotator;
	UPROPERTY() bool bOnto = false;				// stuck to something that moves
	UPROPERTY() TObjectPtr<USceneComponent> Onto = nullptr;
	UPROPERTY() FName Bone;
};

/**
 * Anything that has left somebody's hand: grenades, sticky charges, bottles and mines.
 *
 * Between friends' PCs the host decides where it lands and when it goes off. The others fly their own copy, put right by the
 * host's. Whoever threw it sees one leave their hand at once, a ghost that the real one takes over from when it arrives.
 */
UCLASS()
class BREAKWATER_API ABWGrenade : public AActor
{
	GENERATED_BODY()

public:
	ABWGrenade();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void PreReplication(IRepChangedPropertyTracker& ChangedPropertyTracker) override;

	void Launch(ABWCharacter* InThrower, EBWGear InKind, const FVector& InVelocity, float FuseLeft, uint8 Token);
	/** Only here to look at, until the real one arrives. */
	bool IsGhost() const { return bGhost; }
	ABWCharacter* GetThrower() const { return Thrower.Get(); }
	EBWGear GetKind() const { return Toss.Kind; }
	bool IsPlanted() const { return Toss.Stage == EBWToss::Planted || Toss.Stage == EBWToss::Tripped; }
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
	/** A knife going into something, or somebody. */
	void Bury(const FHitResult& Hit);
	float GetFall() const { return FBWData::Gear(Toss.Kind).Style == EBWGearStyle::Blade ? Gravity * 0.55f : Gravity; }
	void Plant(const FHitResult& Hit);
	void Trip();
	void Shatter(const FVector& At, const FVector& Normal);
	void WatchForFeet();
	void GoOff();
	/** The host is the one that decides. On other PCs, and for ghosts, it stops where it is and waits to be told. */
	bool Decides() const;
	void Dress();
	void MakeSolid();
	void HoldOn(const FHitResult& Hit, EBWToss Stage);
	/** Takes over from the ghost of the same throw, if this PC threw it. */
	void FindGhost();
	UFUNCTION() void OnRep_Toss(const FBWToss& Before);

	UPROPERTY(VisibleAnywhere, Category = "Breakwater") TObjectPtr<UStaticMeshComponent> Shell;
	UPROPERTY(Replicated) TWeakObjectPtr<ABWCharacter> Thrower;
	UPROPERTY(ReplicatedUsing = OnRep_Toss) FBWToss Toss;
	FVector Spot = FVector::ZeroVector;		// where it is. Slip is how far from there it is being shown
	FBWSlip Slip;
	FVector Velocity = FVector::ZeroVector;
	FVector Spin = FVector::ZeroVector;		// axis times radians per second
	float GoesOffAt = 0.f;
	float NextClink = 0.f;
	float NextBeep = 0.f;
	float NextFlame = 0.f;
	float ArmedAt = 0.f;
	bool bGhost = false;
	bool bStopped = false;					// waiting to be told what happened
	bool bSeen = false;						// other PCs only: the host has told us about it
	bool bOurs = false;						// thrown from this PC, so ours is ahead of the host's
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
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** True if there is enough of it between two places to hide one from the other. */
	bool Blocks(const FVector& From, const FVector& To) const;
	/** 0 outside, 1 well inside. */
	float Depth(const FVector& Eye) const;

	static constexpr float Full = 400.f;		// radius once it has spread
	static constexpr float Lasts = 15.f;

private:
	float RadiusNow() const;
	FVector Heart() const { return GetActorLocation() + FVector(0.f, 0.f, 95.f); }
	UPROPERTY(Replicated) float BornAt = 0.f;		// by the host's clock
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
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	void Light(ABWCharacter* InThrower, const FVector& InNormal);
	ABWCharacter* GetThrower() const { return Thrower.Get(); }
	/** Would feet at this spot be in the flames? Margin widens it. */
	bool Covers(const FVector& Feet, float Margin) const;

	static constexpr float Spread = 240.f;
	static constexpr float BurnTime = 7.f;

private:
	/** Finds the floor it covers, from where the bottle broke. The same on every PC. */
	void Pour();
	float GetAge() const;

	UPROPERTY(VisibleAnywhere, Category = "Breakwater") TObjectPtr<UPointLightComponent> Glow;
	UPROPERTY() TObjectPtr<UAudioComponent> Roar;
	UPROPERTY(Replicated) TWeakObjectPtr<ABWCharacter> Thrower;
	UPROPERTY(Replicated) FVector_NetQuantize10 Middle = FVector::ZeroVector;
	UPROPERTY(Replicated) float LitAt = 0.f;		// by the host's clock
	TArray<FVector> Pools;
	float NextFlame = 0.f;
	float NextBite = 0.f;
};
