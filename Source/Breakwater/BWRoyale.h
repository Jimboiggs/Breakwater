#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "GameFramework/Actor.h"
#include "BWTypes.h"
#include "BWRoyale.generated.h"

class UAudioComponent;
class UStaticMeshComponent;

/** One step of the ring: from one circle to the next, between two moments on the host's clock. Heights mean nothing here. */
USTRUCT()
struct FBWRingStep
{
	GENERATED_BODY()

	UPROPERTY() FVector_NetQuantize From = FVector::ZeroVector;
	UPROPERTY() FVector_NetQuantize To = FVector::ZeroVector;
	UPROPERTY() float FromRadius = 0.f;
	UPROPERTY() float ToRadius = 0.f;
	UPROPERTY() float Starts = 0.f;
	UPROPERTY() float Ends = 0.f;
	UPROPERTY() float Damage = 0.f;			// a second, to anybody outside
	UPROPERTY() int32 Number = 0;			// 0 before the first one
};

/** The edge of the safe ground. It waits, closes in, and waits again, until there is nowhere left to hide. */
UCLASS()
class BREAKWATER_API ABWRing : public AActor
{
	GENERATED_BODY()

public:
	ABWRing();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Host only. Places are where a circle may end up: somewhere worth fighting over. Nothing moves for this many seconds more than usual. */
	void Begin(const TArray<FVector>& InPlaces, const FVector2D& HalfExtent, float Grace);
	const FBWRingStep& GetStep() const { return Step; }
	/** How it is at this moment. */
	FVector GetMiddle() const;
	float GetRadius() const;
	bool IsMoving() const;
	/** Seconds until it starts to move, or while it is moving, until it stops. */
	float GetCountdown() const;
	/** Centimetres from the edge: above zero outside. */
	float GetDistance(const FVector& Place) const;
	bool Covers(const FVector& Place) const { return GetDistance(Place) <= 0.f; }
	/** Still inside once it has finished moving. */
	bool WillCover(const FVector& Place, float Margin = 0.f) const { return FVector::Dist2D(Place, FVector(Step.To)) <= Step.ToRadius - Margin; }

private:
	void Next(float Grace);
	float GetAlpha() const;

	UPROPERTY(Replicated) FBWRingStep Step;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Wall;
	TArray<FVector> Places;			// host only
};

/** What everybody arrives in. It crosses the map once, in a straight line, with the doors open. */
UCLASS()
class BREAKWATER_API ABWPlane : public AActor
{
	GENERATED_BODY()

public:
	ABWPlane();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Picks a way across, over the map this many seconds from now. Call it before FinishSpawning. */
	void Chart(const FVector2D& HalfExtent, float OpensIn);
	/** The doors are only open over the map. */
	bool IsOpen() const;
	/** They have shut again. Anybody still aboard is out. */
	bool IsPast() const;
	FVector GetWay() const { return FRotator(0.f, Heading, 0.f).Vector(); }
	/** Where it is at this moment. */
	FVector GetPlace() const;
	/** Where the doors open, and where they shut. */
	FVector GetStart() const { return Door; }
	FVector GetFinish() const { return FVector(Door) + GetWay() * (Closes - Opens) * Speed; }
	static constexpr float Speed = 6000.f;
	static constexpr float Height = 36000.f;

private:
	UPROPERTY(Replicated) FVector_NetQuantize Door = FVector::ZeroVector;
	UPROPERTY(Replicated) float Heading = 0.f;
	UPROPERTY(Replicated) float Opens = 0.f;		// both by the host's clock
	UPROPERTY(Replicated) float Closes = 0.f;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Hull;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UAudioComponent> Engines;
};

/** Something on the ground, there for whoever gets to it first. */
UCLASS()
class BREAKWATER_API ABWLoot : public AActor
{
	GENERATED_BODY()

public:
	ABWLoot();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Call it before FinishSpawning. Which is a gun or a piece of equipment, if it is one. */
	void Hold(EBWLoot InKind, int32 InWhich = 0);
	/** Puts one on the floor here. Host only. */
	static ABWLoot* Put(UWorld* World, const FVector& Floor, EBWLoot InKind, int32 InWhich = 0);
	EBWLoot GetKind() const { return Kind; }
	EBWWeapon GetGun() const { return (EBWWeapon)Which; }
	EBWGear GetGear() const { return (EBWGear)Which; }
	FString GetLabel() const;
	/** Gone already, though it may take a moment to disappear. */
	bool IsTaken() const { return bTaken; }
	void Take();
	static constexpr float Reach = 230.f;			// for a gun, which you have to ask for
	static constexpr float Underfoot = 130.f;		// for everything else, which you pick up by walking over it
	/** A gun for somebody to find. The good ones are rarer. */
	static EBWWeapon RandomGun();

private:
	void Show();
	UFUNCTION() void OnRep_Kind() { Show(); }

	UPROPERTY(ReplicatedUsing = OnRep_Kind) EBWLoot Kind = EBWLoot::Ammo;
	UPROPERTY(ReplicatedUsing = OnRep_Kind) uint8 Which = 0;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Thing;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Mark;
	bool bTaken = false;
};
