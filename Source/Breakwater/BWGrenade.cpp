#include "BWGrenade.h"
#include "BWAssets.h"
#include "BWCharacter.h"
#include "BWExplosive.h"
#include "BWGameMode.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"

ABWGrenade::ABWGrenade()
{
	PrimaryActorTick.bCanEverTick = true;
	Shell = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Shell"));
	RootComponent = Shell;
	Shell->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Shell->bReceivesDecals = false;
}

void ABWGrenade::BeginPlay()
{
	Super::BeginPlay();
	if (const UBWAssets* Assets = UBWAssets::Get(this)) { Shell->SetStaticMesh(Assets->Grenade); }
	if (ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>()) { Mode->GrenadeOut(this, true); }
}

void ABWGrenade::EndPlay(const EEndPlayReason::Type Reason)
{
	if (ABWGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ABWGameMode>() : nullptr) { Mode->GrenadeOut(this, false); }
	Super::EndPlay(Reason);
}

void ABWGrenade::Launch(ABWCharacter* InThrower, const FVector& InVelocity, float FuseLeft)
{
	Thrower = InThrower;
	Velocity = InVelocity;
	Spin = FMath::VRand() * FMath::FRandRange(7.f, 13.f);
	GoesOffAt = GetWorld()->GetTimeSeconds() + FMath::Max(FuseLeft, 0.02f);
}

bool ABWGrenade::Aim(const FVector& From, const FVector& Target, float Speed, FVector& OutVelocity)
{
	const FVector Flat(Target.X - From.X, Target.Y - From.Y, 0.0);
	const float D = Flat.Size();
	const float H = Target.Z - From.Z;
	if (D < 1.f) { return false; }
	const float V2 = Speed * Speed;
	const float Root = V2 * V2 - Gravity * (Gravity * D * D + 2.f * H * V2);
	if (Root < 0.f) { return false; }
	const float Angle = FMath::Atan2(V2 - FMath::Sqrt(Root), Gravity * D);
	OutVelocity = Flat / D * Speed * FMath::Cos(Angle) + FVector(0.f, 0.f, Speed * FMath::Sin(Angle));
	return true;
}

void ABWGrenade::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UWorld* World = GetWorld();
	const float Now = World->GetTimeSeconds();
	if (Now >= GoesOffAt)
	{
		BWBlast::Detonate(World, GetActorLocation(), Thrower.Get(), EBWCause::Grenade, 1.f, this);
		Destroy();
		return;
	}
	if (bResting) { return; }

	FCollisionQueryParams Params(SCENE_QUERY_STAT(BWGrenade), false, this);
	const FCollisionObjectQueryParams Solid(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_WorldDynamic) | ECC_TO_BITFIELD(ECC_Vehicle));
	const FCollisionShape Ball = FCollisionShape::MakeSphere(Radius);
	FVector At = GetActorLocation();
	float Left = FMath::Min(DeltaSeconds, 0.1f);
	for (int32 Step = 0; Step < 12 && Left > 0.0001f; ++Step)
	{
		const float Dt = FMath::Min(Left, 1.f / 90.f);
		Left -= Dt;
		Velocity.Z -= Gravity * Dt;
		const FVector Move = Velocity * Dt;
		FHitResult Hit;
		if (!World->SweepSingleByObjectType(Hit, At, At + Move, FQuat::Identity, Solid, Ball, Params))
		{
			At += Move;
			continue;
		}
		const FVector N = Hit.bStartPenetrating ? Hit.Normal : Hit.ImpactNormal;
		At = Hit.bStartPenetrating ? At + N * (Hit.PenetrationDepth + 0.3f) : Hit.Location + N * 0.15f;
		const float Into = -FVector::DotProduct(Velocity, N);
		if (Into > 0.f)
		{
			const FVector Along = Velocity + N * Into;
			// Hard knocks bounce, soft ones just roll on and lose speed.
			Velocity = Along * (Into > 90.f ? 0.70f : 1.f) + N * (Into > 60.f ? Into * 0.36f : 0.f);
			if (N.Z > 0.6f) { Velocity *= FMath::Exp(-3.2f * Dt); }
			Spin = FVector::CrossProduct(N, Along) / 5.5f + FMath::VRand() * FMath::Min(Into * 0.012f, 6.f);
			if (Into > 130.f && Now > NextClink)
			{
				NextClink = Now + 0.07f;
				if (const UBWAssets* Assets = UBWAssets::Get(this)) { Assets->PlayAt(this, Assets->RandomOf(Assets->GrenadeBounce), At, FMath::Clamp(Into / 700.f, 0.25f, 0.9f)); }
			}
			if (N.Z > 0.8f && Velocity.SizeSquared() < FMath::Square(14.f))
			{
				bResting = true;
				break;
			}
		}
	}
	const float Turn = Spin.Size();
	const FQuat Rotation = Turn > 0.01f ? FQuat(Spin / Turn, Turn * DeltaSeconds) * GetActorQuat() : GetActorQuat();
	SetActorLocationAndRotation(At, Rotation);
}
