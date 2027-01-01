#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "BWMovement.generated.h"

/**
 * Walking about, for a game between friends: each PC moves its own player and tells the host where that is, and nobody
 * argues. Bodies that another PC moves don't run this at all, see ABWCharacter::FollowTrail.
 */
UCLASS()
class BREAKWATER_API UBWMovement : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void ReplicateMoveToServer(float DeltaTime, const FVector& NewAcceleration) override;
};
