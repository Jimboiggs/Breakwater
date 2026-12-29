#include "BWRocket.h"
#include "BWAssets.h"
#include "BWCharacter.h"
#include "BWEffects.h"
#include "BWExplosive.h"
#include "BWQuad.h"
#include "Breakwater.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Components/AudioComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundWave.h"

static constexpr float RocketDrop = 160.f;		// cm a second, each second: hardly any
static constexpr float RocketLife = 4.f;

ABWRocket::ABWRocket()
{
	PrimaryActorTick.bCanEverTick = true;
	Shell = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Shell"));
	RootComponent = Shell;
	Shell->SetMobility(EComponentMobility::Movable);
	Shell->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Shell->bReceivesDecals = false;
	Flame = CreateDefaultSubobject<UPointLightComponent>(TEXT("Flame"));
	Flame->SetupAttachment(Shell);
	Flame->SetRelativeLocation(FVector(-40.f, 0.f, 0.f));
	Flame->SetIntensityUnits(ELightUnits::Candelas);
	Flame->SetIntensity(60.f);
	Flame->SetLightColor(FLinearColor(1.f, 0.55f, 0.22f));
	Flame->SetAttenuationRadius(900.f);
	Flame->SetCastShadows(false);
}

ABWRocket* ABWRocket::Launch(ABWCharacter* Who, const FVector& From, const FVector& Way, const FVector& Muzzle, bool bInReal)
{
	UWorld* World = Who ? Who->GetWorld() : nullptr;
	ABWRocket* New = World ? World->SpawnActor<ABWRocket>(Muzzle, Way.Rotation()) : nullptr;
	if (!New) { return nullptr; }
	New->Shooter = Who;
	New->bReal = bInReal;
	New->Spot = From;
	New->Velocity = Way * FBWData::Weapon(EBWWeapon::Launcher).RocketSpeed * 0.55f;		// the motor does the rest
	New->Aside = Muzzle - From;
	if (const UBWAssets* Assets = UBWAssets::Get(Who))
	{
		New->Shell->SetStaticMesh(Assets->Rocket);
		if (Assets->RocketLoop) { New->Roar = UGameplayStatics::SpawnSoundAttached(Assets->RocketLoop, New->Shell, NAME_None, FVector::ZeroVector, EAttachLocation::KeepRelativeOffset, true, 0.9f, 1.f, 0.f, Assets->GetVehicleFalloff()); }
	}
	if (ABWEffects* Effects = ABWEffects::Get(Who)) { Effects->Dust(Muzzle - Way * 110.f, 1.4f); }		// out of the back of the tube
	return New;
}

void ABWRocket::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Dt = FMath::Min(DeltaSeconds, 0.1f);
	Age += Dt;
	const float Top = FBWData::Weapon(EBWWeapon::Launcher).RocketSpeed;
	const FVector Way = Velocity.GetSafeNormal();
	Velocity = Way * FMath::Min((float)Velocity.Size() + Top * 2.f * Dt, Top) - FVector(0.f, 0.f, RocketDrop * Dt);
	const FVector To = Spot + Velocity * Dt;

	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BWRocket), true, this);
	if (Shooter.IsValid())
	{
		Params.AddIgnoredActor(Shooter.Get());
		if (Shooter->IsRiding()) { Params.AddIgnoredActor(Shooter->GetQuad()); }
	}
	if (GetWorld()->SweepSingleByChannel(Hit, Spot, To, FQuat::Identity, ECC_BWBullet, FCollisionShape::MakeSphere(4.f), Params))
	{
		Arrive(Hit);
		return;
	}
	Spot = To;
	Aside *= FMath::Exp(-9.f * Dt);
	SetActorLocationAndRotation(Spot + Aside, Velocity.Rotation());
	if (Age >= NextPuff)
	{
		NextPuff = Age + 0.028f;
		if (ABWEffects* Effects = ABWEffects::Get(this)) { Effects->Trail(GetActorLocation() - Velocity.GetSafeNormal() * 45.f); }
	}
	if (Age > RocketLife) { Destroy(); }
}

void ABWRocket::Arrive(const FHitResult& Hit)
{
	if (bReal)
	{
		const FVector At = FVector(Hit.ImpactPoint) - Velocity.GetSafeNormal() * 14.f;
		// Straight into somebody, or into something with a fuel tank, is worse than landing beside it.
		if (ABWCharacter* Victim = Cast<ABWCharacter>(Hit.GetActor())) { Victim->ReceiveHit(FBWData::Weapon(EBWWeapon::Launcher).DamageNear, EBWHitZone::Torso, Shooter.Get(), Hit, Velocity.GetSafeNormal(), EBWCause::Rocket); }
		else if (ABWExplosive* Tank = Cast<ABWExplosive>(Hit.GetActor())) { Tank->Damage(620.f, Shooter.Get()); }
		BWBlast::Detonate(GetWorld(), At, Shooter.Get(), EBWCause::Rocket, 1.05f, this);
	}
	if (Roar) { Roar->Stop(); }
	Destroy();
}
