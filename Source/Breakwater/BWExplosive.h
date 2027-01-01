#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BWTypes.h"
#include "BWExplosive.generated.h"

class ABWCharacter;
class UAudioComponent;
class UMaterialInterface;
class UStaticMeshComponent;

/** Anything with a fuel tank. Shoot it enough and it catches fire, then goes up. A grenade does it in one. */
UCLASS(Abstract)
class BREAKWATER_API ABWExplosive : public AActor
{
	GENERATED_BODY()

public:
	/** Who gets the blame, and the kills, if this makes it blow up. */
	void Damage(float Amount, ABWCharacter* Who);
	bool IsWrecked() const { return bWrecked; }
	bool IsBurning() const { return bBurning; }
	/** Good as new. */
	virtual void Restore();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(EditAnywhere, Category = "Breakwater") float Toughness = 420.f;
	UPROPERTY(EditAnywhere, Category = "Breakwater") float BlastScale = 1.35f;
	/** Seconds until a wreck is replaced, as long as nobody is near enough to notice. */
	UPROPERTY(EditAnywhere, Category = "Breakwater") float ReplaceAfter = 75.f;
	/** Where the flames come from, relative to the actor. */
	UPROPERTY(EditAnywhere, Category = "Breakwater") FVector Heart = FVector(0.f, 0.f, 95.f);

protected:
	void TickFire(float DeltaSeconds);
	virtual void OnBlown() {}
	/** Everything that turns black. */
	virtual void GetPanels(TArray<UStaticMeshComponent*>& Out) const {}
	/** For something that was already a wreck when this PC got here, once it has its parts on. */
	void Blacken() { if (bWrecked) { SetBurnt(true); } }

private:
	void BlowUp();
	void CatchFire();
	/** Between PCs the host decides what burns, and everybody else hears about it through this. */
	void SetFate(uint8 InFate);
	UFUNCTION() void OnRep_Fate();

	static constexpr uint8 Whole = 0;
	static constexpr uint8 OnFire = 1;
	static constexpr uint8 Wreck = 2;
	UPROPERTY(ReplicatedUsing = OnRep_Fate) uint8 Fate = Whole;
	UPROPERTY(Replicated) float BlownAt = -100.f;		// by the host's clock
	void SetBurnt(bool bBurnt);
	bool AnyoneNear(float Distance) const;

	UPROPERTY() TObjectPtr<UAudioComponent> Crackle;
	UPROPERTY() TArray<TObjectPtr<UMaterialInterface>> Clean;
	TWeakObjectPtr<ABWCharacter> Culprit;
	float Hurt = 0.f;
	float ExplodeAt = 0.f;
	float WreckedAt = 0.f;
	float NextFlame = 0.f;
	float NextSmoke = 0.f;
	bool bBurning = false;
	bool bWrecked = false;
};

/** A parked car, van, tanker or tractor. It never moves, but it does explode. */
UCLASS()
class BREAKWATER_API ABWParkedVehicle : public ABWExplosive
{
	GENERATED_BODY()

public:
	ABWParkedVehicle();
	virtual void Tick(float DeltaSeconds) override;
	UStaticMeshComponent* GetBody() const { return Body; }

protected:
	virtual void GetPanels(TArray<UStaticMeshComponent*>& Out) const override { Out.Add(Body); }

private:
	UPROPERTY(VisibleAnywhere, Category = "Breakwater") TObjectPtr<UStaticMeshComponent> Body;
};

namespace BWBlast
{
	/** Only what it looks and sounds like, on this PC. */
	BREAKWATER_API void Show(UWorld* World, EBWBang What, const FVector& At, float Scale);
	/** The same on everybody's. */
	BREAKWATER_API void Tell(UWorld* World, EBWBang What, const FVector& At, float Scale, ABWCharacter* Who);
	/** Hurts everyone and everything in reach that isn't behind cover. Scale 1 is a hand grenade. */
	BREAKWATER_API void Detonate(UWorld* World, const FVector& At, ABWCharacter* Who, EBWCause Cause, float Scale, const AActor* Source);
	/** White light. Worst for people who are close and looking at it. */
	BREAKWATER_API void Blind(UWorld* World, const FVector& At, ABWCharacter* Who, const AActor* Source);
	/** Slows everyone in reach. */
	BREAKWATER_API void Stun(UWorld* World, const FVector& At, ABWCharacter* Who, const AActor* Source);
}
