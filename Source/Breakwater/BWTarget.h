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
	/** Slide is how far it runs to each side, 0 for one that stands still. */
	void SetUp(float InSlide, float InSpeed);
	/** Returns the damage it did, after counting a hit to the head. */
	float Hit(float Damage, float HeadMultiplier, const FVector& Where, bool& bOutHead, bool& bOutDown);
	bool IsUp() const { return DownAt < 0.f; }

private:
	UPROPERTY(VisibleAnywhere, Category = "Breakwater") TObjectPtr<UStaticMeshComponent> Stand;
	UPROPERTY(VisibleAnywhere, Category = "Breakwater") TObjectPtr<UStaticMeshComponent> Plate;
	FVector Home = FVector::ZeroVector;
	float Health = 100.f;
	float LastHit = -10.f;
	float DownAt = -1.f;
	float Slide = 0.f;
	float Speed = 0.f;
	float Lean = 0.f;			// 0 up, 1 flat
	float LeanSpeed = 0.f;
	float Phase = 0.f;
};
