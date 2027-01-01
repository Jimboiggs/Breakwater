#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BWTarget.generated.h"

class ABWCharacter;
class UStaticMeshComponent;

/** A steel plate in the shape of a person. Falls over when it has had enough, then stands back up. */
UCLASS()
class BREAKWATER_API ABWTarget : public AActor
{
	GENERATED_BODY()

public:
	ABWTarget();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	/** Slide is how far it runs to each side, 0 for one that stands still. */
	void SetUp(float InSlide, float InSpeed);
	/** Returns the damage it did, after counting a hit to the head. */
	float Hit(float Damage, float HeadMultiplier, const FVector& Where, bool& bOutHead, bool& bOutDown);
	bool IsUp() const { return DownAt < 0.f; }
	/** Somebody on another PC has hit it. Passes it on to everybody else as well, if this is the host. */
	void Take(float Damage, ABWCharacter* By);

private:
	/** Returns true if that knocked it over. */
	bool Knock(float Damage);
	void Echo(float Damage);
	UFUNCTION(NetMulticast, Unreliable) void MulticastTake(float Damage, ABWCharacter* By);
	virtual void MulticastTake_Implementation(float Damage, ABWCharacter* By);

	UPROPERTY(VisibleAnywhere, Category = "Breakwater") TObjectPtr<UStaticMeshComponent> Stand;
	UPROPERTY(VisibleAnywhere, Category = "Breakwater") TObjectPtr<UStaticMeshComponent> Plate;
	UPROPERTY(Replicated) FVector Home = FVector::ZeroVector;
	float Health = 100.f;
	float LastHit = -10.f;
	float DownAt = -1.f;
	UPROPERTY(Replicated) float Slide = 0.f;
	UPROPERTY(Replicated) float Speed = 0.f;
	float Lean = 0.f;			// 0 up, 1 flat
	float LeanSpeed = 0.f;
	UPROPERTY(Replicated) float Phase = 0.f;
};
