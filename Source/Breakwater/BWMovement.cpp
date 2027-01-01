#include "BWMovement.h"
#include "BWCharacter.h"

void UBWMovement::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	const ABWCharacter* Body = Cast<ABWCharacter>(CharacterOwner);
	if (Body && Body->IsPuppet())
	{
		ConsumeInputVector();
		return;
	}
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
}

void UBWMovement::ReplicateMoveToServer(float DeltaTime, const FVector& NewAcceleration)
{
	// The engine would send every move to be checked and corrected. We move here, and send where we got to.
	PerformMovement(DeltaTime);
}
