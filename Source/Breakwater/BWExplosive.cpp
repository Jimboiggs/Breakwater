#include "BWExplosive.h"
#include "BWAssets.h"
#include "BWCharacter.h"
#include "BWEffects.h"
#include "BWGameMode.h"
#include "BWPlayerController.h"
#include "CollisionQueryParams.h"
#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Sound/SoundWave.h"

static constexpr float DeadlyRadius = 360.f;		// a grenade kills inside this
static constexpr float BlastReach = 820.f;			// and hurts out to here
static constexpr float BurnTime = 5.5f;

void BWBlast::Detonate(UWorld* World, const FVector& At, ABWCharacter* Who, EBWCause Cause, float Scale, const AActor* Source)
{
	ABWGameMode* Mode = World ? World->GetAuthGameMode<ABWGameMode>() : nullptr;
	if (!Mode) { return; }
	const float Deadly = DeadlyRadius * Scale;
	const float Reach = BlastReach * Scale;
	const FVector Centre = At + FVector(0.f, 0.f, 25.f);

	if (ABWEffects* Effects = ABWEffects::Get(World)) { Effects->Explosion(At, Scale); }
	const APlayerController* Listener = World->GetFirstPlayerController();
	const float Heard = Listener && Listener->PlayerCameraManager ? FVector::Dist(Listener->PlayerCameraManager->GetCameraLocation(), At) : 0.f;
	if (const UBWAssets* Assets = UBWAssets::Get(World)) { Assets->PlayAt(World, Heard > 3200.f && Assets->ExplosionFar ? Assets->ExplosionFar.Get() : Assets->RandomOf(Assets->Explosions), At, 1.f, Scale > 1.2f ? 0.86f : 1.f, true); }
	Mode->ReportNoise(Who, At, 7000.f);
	if (ABWPlayerController* Player = Cast<ABWPlayerController>(World->GetFirstPlayerController())) { Player->OnBlast(At, Scale); }

	FCollisionQueryParams Params(SCENE_QUERY_STAT(BWBlast), false, Source);
	const FCollisionObjectQueryParams Solid(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_WorldDynamic));
	FHitResult Wall;

	// Copied, because killing somebody changes the list.
	const TArray<TObjectPtr<ABWCharacter>> Everyone = Mode->GetFighters();
	for (ABWCharacter* Victim : Everyone)
	{
		if (!Victim || !Victim->IsAlive()) { continue; }
		if (Who && Victim != Who && !Victim->IsEnemyOf(Who)) { continue; }
		const FVector Points[] = { Victim->GetChestLocation(), Victim->GetEyeLocation(), Victim->GetActorLocation() - FVector(0.f, 0.f, 55.f) };
		int32 Open = 0;
		float Distance = TNumericLimits<float>::Max();
		for (const FVector& Point : Points)
		{
			if (World->LineTraceSingleByObjectType(Wall, Centre, Point, Solid, Params)) { continue; }
			++Open;
			Distance = FMath::Min(Distance, (float)FVector::Dist(At, Point));
		}
		if (Open == 0 || Distance > Reach) { continue; }
		float Damage = Distance <= Deadly ? 200.f : FMath::GetMappedRangeValueClamped(FVector2D(Deadly, Reach), FVector2D(95.f, 10.f), Distance);
		Damage *= Open == 1 ? 0.6f : 1.f;		// only an arm or a boot was showing
		FHitResult Hit;
		Hit.ImpactPoint = Points[0];
		const FVector Way = ((Points[0] - At).GetSafeNormal() + FVector(0.f, 0.f, 0.45f)).GetSafeNormal();
		Victim->ReceiveHit(Damage, EBWHitZone::Torso, Who, Hit, Way, Cause);
	}

	for (TActorIterator<ABWExplosive> It(World); It; ++It)
	{
		if (*It == Source || It->IsWrecked()) { continue; }
		const float Distance = FMath::Sqrt((float)It->GetComponentsBoundingBox().ComputeSquaredDistanceToPoint(At));
		if (Distance < Reach * 0.75f) { It->Damage(FMath::GetMappedRangeValueClamped(FVector2D(160.f * Scale, Reach * 0.75f), FVector2D(700.f, 90.f), Distance), Who); }
	}
}

// ---------------------------------------------------------------- burning and blowing up

void ABWExplosive::Damage(float Amount, ABWCharacter* Who)
{
	if (bWrecked || Amount <= 0.f) { return; }
	const ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>();
	if (!Mode || !Mode->IsPlaying()) { return; }
	const float Now = GetWorld()->GetTimeSeconds();
	Hurt += Amount;
	if (Who) { Culprit = Who; }
	if (Hurt >= Toughness)
	{
		// A beat late, so a row of them goes up like a string of firecrackers.
		const float Soon = Now + FMath::FRandRange(0.06f, 0.32f);
		ExplodeAt = bBurning ? FMath::Min(ExplodeAt, Soon) : Soon;
		bBurning = true;
	}
	else if (!bBurning && Hurt >= Toughness * 0.62f)
	{
		bBurning = true;
		ExplodeAt = Now + BurnTime;
		const UBWAssets* Assets = UBWAssets::Get(this);
		if (Assets && Assets->FireLoop) { Crackle = UGameplayStatics::SpawnSoundAttached(Assets->FireLoop, GetRootComponent(), NAME_None, Heart, EAttachLocation::KeepRelativeOffset, true, 0.9f, 1.f, 0.f, Assets->GetVehicleFalloff()); }
	}
}

void ABWExplosive::TickFire(float DeltaSeconds)
{
	if (!bBurning && !bWrecked) { return; }
	const float Now = GetWorld()->GetTimeSeconds();
	if (bBurning && !bWrecked && Now >= ExplodeAt)
	{
		BlowUp();
		return;
	}
	const FVector At = GetActorTransform().TransformPosition(Heart);
	const float Since = Now - WreckedAt;
	const float Fire = !bWrecked ? 0.75f : FMath::GetMappedRangeValueClamped(FVector2D(8.f, 26.f), FVector2D(1.25f, 0.f), Since);
	if (ABWEffects* Effects = ABWEffects::Get(this))
	{
		if (Fire > 0.05f && Now >= NextFlame)
		{
			NextFlame = Now + 0.11f;
			Effects->Flame(At + FVector(FMath::FRandRange(-55.f, 55.f), FMath::FRandRange(-45.f, 45.f), FMath::FRandRange(-20.f, 15.f)), Fire);
		}
		if (Now >= NextSmoke && Since < 45.f)
		{
			NextSmoke = Now + (Fire > 0.05f ? 0.20f : 0.42f);
			Effects->BlackSmoke(At + FVector(0.f, 0.f, 50.f), bWrecked ? 1.25f : 0.8f);
		}
	}
	if (bWrecked && Fire <= 0.05f && Crackle)
	{
		Crackle->FadeOut(1.5f, 0.f);
		Crackle = nullptr;
	}
	if (bWrecked && Since > ReplaceAfter && !AnyoneNear(2600.f)) { Restore(); }
}

bool ABWExplosive::AnyoneNear(float Distance) const
{
	const ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>();
	if (!Mode) { return false; }
	for (const ABWCharacter* Who : Mode->GetFighters())
	{
		if (Who && Who->IsAlive() && FVector::Dist2D(Who->GetActorLocation(), GetActorLocation()) < (Who->IsPlayerControlled() ? Distance : 260.f)) { return true; }
	}
	return false;
}

void ABWExplosive::BlowUp()
{
	bWrecked = true;
	bBurning = false;
	WreckedAt = GetWorld()->GetTimeSeconds();
	SetBurnt(true);
	OnBlown();
	BWBlast::Detonate(GetWorld(), GetActorTransform().TransformPosition(Heart * FVector(1.f, 1.f, 0.5f)), Culprit.Get(), EBWCause::Vehicle, BlastScale, this);
	if (!Crackle)
	{
		const UBWAssets* Assets = UBWAssets::Get(this);
		if (Assets && Assets->FireLoop) { Crackle = UGameplayStatics::SpawnSoundAttached(Assets->FireLoop, GetRootComponent(), NAME_None, Heart, EAttachLocation::KeepRelativeOffset, true, 1.f, 0.9f, 0.f, Assets->GetVehicleFalloff()); }
	}
}

void ABWExplosive::SetBurnt(bool bBurnt)
{
	const UBWAssets* Assets = UBWAssets::Get(this);
	if (!Assets || !Assets->BurntMaterial) { return; }
	TArray<UStaticMeshComponent*> Panels;
	GetPanels(Panels);
	if (bBurnt)
	{
		Clean.Reset();
		for (UStaticMeshComponent* Panel : Panels)
		{
			for (int32 i = 0; i < Panel->GetNumMaterials(); ++i)
			{
				Clean.Add(Panel->GetMaterial(i));
				Panel->SetMaterial(i, Assets->BurntMaterial);
			}
		}
		return;
	}
	int32 Next = 0;
	for (UStaticMeshComponent* Panel : Panels)
	{
		for (int32 i = 0; i < Panel->GetNumMaterials() && Clean.IsValidIndex(Next); ++i) { Panel->SetMaterial(i, Clean[Next++]); }
	}
	Clean.Reset();
}

void ABWExplosive::Restore()
{
	if (bWrecked) { SetBurnt(false); }
	bWrecked = false;
	bBurning = false;
	Hurt = 0.f;
	Culprit = nullptr;
	if (Crackle)
	{
		Crackle->Stop();
		Crackle = nullptr;
	}
}

// ---------------------------------------------------------------- parked vehicles

ABWParkedVehicle::ABWParkedVehicle()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.05f;
	Tags.Add(TEXT("Metal"));
	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	RootComponent = Body;
	Body->SetMobility(EComponentMobility::Static);
	Body->SetCollisionProfileName(TEXT("BlockAll"));
}

void ABWParkedVehicle::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	TickFire(DeltaSeconds);
}
