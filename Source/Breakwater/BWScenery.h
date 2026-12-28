#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BWScenery.generated.h"

class UPrimitiveComponent;

/** One stretch of country, or a train coming the other way. */
USTRUCT()
struct FBWSceneryPart
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere) TObjectPtr<UPrimitiveComponent> Part;
	UPROPERTY(EditAnywhere) float Start = 0.f;			// where it is at the beginning, along X
	UPROPERTY(EditAnywhere) float Speed = 0.f;			// centimetres a second, towards -X
	UPROPERTY(EditAnywhere) float Span = 100000.f;		// after this far it comes round again. Wider than the sky dome, so nobody sees it jump
};

/**
 * The world outside a moving train. The train stands still, which keeps aiming, walking and the bots simple, and this slides past instead.
 * It has no collision: anyone who comes off the train is gone.
 */
UCLASS()
class BREAKWATER_API ABWScenery : public AActor
{
	GENERATED_BODY()

public:
	ABWScenery();
	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(EditAnywhere, Category = "Scenery") TArray<FBWSceneryPart> Parts;
	UPROPERTY(EditAnywhere, Category = "Scenery") float Bounce = 1.6f;		// how much the train rides up and down, in centimetres
};
