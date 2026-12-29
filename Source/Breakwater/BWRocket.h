#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BWRocket.generated.h"

class ABWCharacter;
class UAudioComponent;
class UPointLightComponent;
class UStaticMeshComponent;

/**
 * A rocket on its way. Every PC flies its own copy, because where it goes is settled the moment it is fired. Only the host's
 * does any harm: the rest vanish into whatever they hit, and the bang comes from the host.
 */
UCLASS()
class BREAKWATER_API ABWRocket : public AActor
{
	GENERATED_BODY()

public:
	ABWRocket();
	virtual void Tick(float DeltaSeconds) override;

	/** From is the eye it is aimed from, Muzzle is where it is seen to come out. */
	static ABWRocket* Launch(ABWCharacter* Who, const FVector& From, const FVector& Way, const FVector& Muzzle, bool bInReal);
	ABWCharacter* GetShooter() const { return Shooter.Get(); }

private:
	void Arrive(const FHitResult& Hit);

	UPROPERTY(VisibleAnywhere, Category = "Breakwater") TObjectPtr<UStaticMeshComponent> Shell;
	UPROPERTY(VisibleAnywhere, Category = "Breakwater") TObjectPtr<UPointLightComponent> Flame;
	UPROPERTY() TObjectPtr<UAudioComponent> Roar;
	TWeakObjectPtr<ABWCharacter> Shooter;
	FVector Spot = FVector::ZeroVector;
	FVector Velocity = FVector::ZeroVector;
	FVector Aside = FVector::ZeroVector;		// from where it is to where it is drawn: it starts at the tube and slides on to the line of sight
	float Age = 0.f;
	float NextPuff = 0.f;
	bool bReal = false;
};
