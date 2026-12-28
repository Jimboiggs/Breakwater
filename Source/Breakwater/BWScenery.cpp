#include "BWScenery.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"

ABWScenery::ABWScenery()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Movable);
}

void ABWScenery::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const double Now = GetWorld()->GetTimeSeconds();

	// The coach sways on its springs. Moving the view outside gives the feeling without spoiling anybody's aim.
	const double Up = Bounce * (0.6 * FMath::Sin(Now * 5.1) + 0.4 * FMath::Sin(Now * 8.7 + 1.0));
	const double Across = Bounce * 1.4 * (0.7 * FMath::Sin(Now * 2.3 + 0.4) + 0.3 * FMath::Sin(Now * 6.1));

	for (const FBWSceneryPart& P : Parts)
	{
		if (!P.Part || P.Span <= 0.f) { continue; }
		const double Half = P.Span * 0.5;
		double X = FMath::Fmod(P.Start + Half - P.Speed * Now, (double)P.Span);
		if (X < 0.0) { X += P.Span; }
		P.Part->SetRelativeLocation(FVector(X - Half, Across, Up));
	}
}
