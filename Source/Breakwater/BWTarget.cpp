#include "BWTarget.h"
#include "BWAssets.h"
#include "BWCharacter.h"
#include "BWGameState.h"
#include "Breakwater.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"

ABWTarget::ABWTarget()
{
	PrimaryActorTick.bCanEverTick = true;
	Tags.Add(TEXT("Metal"));
	Stand = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Stand"));
	RootComponent = Stand;
	Plate = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Plate"));
	Plate->SetupAttachment(Stand);
	Plate->SetRelativeLocation(FVector(0.f, 0.f, 12.f));
	for (UStaticMeshComponent* Part : { Stand.Get(), Plate.Get() })
	{
		Part->SetMobility(EComponentMobility::Movable);
		Part->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Part->SetCollisionResponseToAllChannels(ECR_Ignore);
		Part->SetCollisionResponseToChannel(ECC_BWBullet, ECR_Block);
		Part->SetCanEverAffectNavigation(false);
	}
	// Every PC slides its own copy along by the host's clock, and is told who hit it.
	bReplicates = true;
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(10.f);
}

void ABWTarget::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABWTarget, Home);
	DOREPLIFETIME(ABWTarget, Slide);
	DOREPLIFETIME(ABWTarget, Speed);
	DOREPLIFETIME(ABWTarget, Phase);
}

void ABWTarget::BeginPlay()
{
	Super::BeginPlay();
	const UBWAssets* Assets = UBWAssets::Get(this);
	if (Assets && Assets->Targets.Num() == 2)
	{
		Plate->SetStaticMesh(Assets->Targets[0]);
		Stand->SetStaticMesh(Assets->Targets[1]);
	}
	if (HasAuthority()) { Home = GetActorLocation(); }
}

void ABWTarget::SetUp(float InSlide, float InSpeed)
{
	Slide = InSlide;
	Speed = InSpeed;
	Phase = FMath::FRandRange(0.f, UE_TWO_PI);
}

float ABWTarget::Hit(float Damage, float HeadMultiplier, const FVector& Where, bool& bOutHead, bool& bOutDown)
{
	bOutHead = Plate->GetComponentTransform().InverseTransformPosition(Where).Z > 141.f;
	if (bOutHead) { Damage *= HeadMultiplier; }
	if (const UBWAssets* Assets = UBWAssets::Get(this)) { Assets->PlayAt(this, Assets->TargetRing, Where, 0.9f, bOutHead ? 1.25f : 1.f, true); }
	bOutDown = Knock(Damage);
	return Damage;
}

bool ABWTarget::Knock(float Damage)
{
	if (!IsUp()) { return false; }
	const float Now = GetWorld()->GetTimeSeconds();
	Health -= Damage;
	LastHit = Now;
	LeanSpeed += 0.9f;
	if (Health > 0.f) { return false; }
	DownAt = Now;
	return true;
}

void ABWTarget::Take(float Damage, ABWCharacter* By)
{
	if (!By || !By->IsMine()) { Echo(Damage); }
	if (HasAuthority() && GetNetMode() != NM_Standalone) { MulticastTake(Damage, By); }
}

void ABWTarget::MulticastTake_Implementation(float Damage, ABWCharacter* By)
{
	if (!HasAuthority() && (!By || !By->IsMine())) { Echo(Damage); }		// the other two have seen it
}

void ABWTarget::Echo(float Damage)
{
	Knock(Damage);
	if (const UBWAssets* Assets = UBWAssets::Get(this)) { Assets->PlayAt(this, Assets->TargetRing, Plate->GetComponentLocation() + FVector(0.f, 0.f, 110.f), 0.9f, 1.f, true); }
}

void ABWTarget::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Now = GetWorld()->GetTimeSeconds();
	if (!IsUp() && Now - DownAt > 1.8f)
	{
		DownAt = -1.f;
		Health = 100.f;
	}
	if (IsUp() && Now - LastHit > 3.f) { Health = 100.f; }

	// A stiff spring holds it up. Gravity takes it down.
	const float Dt = FMath::Min(DeltaSeconds, 0.05f);
	if (IsUp()) { LeanSpeed += (-Lean * 160.f - LeanSpeed * 14.f) * Dt; }
	else { LeanSpeed += (5.f + 22.f * Lean) * Dt; }
	Lean = FMath::Clamp(Lean + LeanSpeed * Dt, -0.05f, 1.f);
	if (Lean >= 1.f && LeanSpeed > 0.f) { LeanSpeed *= -0.22f; }
	Plate->SetRelativeRotation(FRotator(FMath::Max(0.f, Lean) * 86.f, 0.f, 0.f));

	if (Slide > 0.f)
	{
		const ABWGameState* Match = ABWGameState::Get(this);
		const double Clock = Match ? Match->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
		SetActorLocation(Home + GetActorRightVector() * FMath::Sin(Phase + (float)FMath::Fmod(Clock * Speed / Slide, UE_DOUBLE_TWO_PI)) * Slide);
	}
}
