#include "BWExplosive.h"
#include "Breakwater.h"
#include "BWAssets.h"
#include "BWCharacter.h"
#include "BWEffects.h"
#include "BWGameMode.h"
#include "BWGrenade.h"
#include "BWPlayerController.h"
#include "CollisionQueryParams.h"
#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "Sound/SoundWave.h"

static constexpr float DeadlyRadius = 360.f;		// a grenade kills inside this
static constexpr float BlastReach = 820.f;			// and hurts out to here
static constexpr float BurnTime = 5.5f;

void BWBlast::Show(UWorld* World, EBWBang What, const FVector& At, float Scale)
{
	if (!World) { return; }
	ABWEffects* Effects = ABWEffects::Get(World);
	const UBWAssets* Assets = UBWAssets::Get(World);
	ABWPlayerController* Player = Cast<ABWPlayerController>(World->GetFirstPlayerController());
	switch (What)
	{
	case EBWBang::Blast:
	{
		if (Effects) { Effects->Explosion(At, Scale); }
		const float Heard = Player && Player->PlayerCameraManager ? FVector::Dist(Player->PlayerCameraManager->GetCameraLocation(), At) : 0.f;
		if (Assets) { Assets->PlayAt(World, Heard > 3200.f && Assets->ExplosionFar ? Assets->ExplosionFar.Get() : Assets->RandomOf(Assets->Explosions), At, 1.f, Scale > 1.2f ? 0.86f : 1.f, true); }
		if (Player) { Player->OnBlast(At, Scale); }
		break;
	}
	case EBWBang::Flash:
		if (Effects) { Effects->WhiteFlash(At); }
		if (Assets) { Assets->PlayAt(World, Assets->FlashBang, At, 1.f, 1.f, true); }
		break;
	case EBWBang::Stun:
		if (Effects) { Effects->Thump(At); }
		if (Assets) { Assets->PlayAt(World, Assets->StunBang, At, 1.f, 1.f, true); }
		if (Player) { Player->OnBlast(At, 0.5f); }
		break;
	case EBWBang::Pop:
		if (Effects) { Effects->Thump(At); }
		if (Assets) { Assets->PlayAt(World, Assets->RandomOf(Assets->ImpactMetal), At, 1.f, 0.7f, true); }
		break;
	case EBWBang::Splash:
		if (Assets) { Assets->PlayAt(World, Assets->RandomOf(Assets->Splashes), At, 1.f, 1.f, true); }
		break;
	}
}

void BWBlast::Tell(UWorld* World, EBWBang What, const FVector& At, float Scale, ABWCharacter* Who)
{
	if (ABWGameState* Match = ABWGameState::Get(World)) { Match->Bang(What, At, Scale, Who); }
	else { Show(World, What, At, Scale); }
}

void BWBlast::Detonate(UWorld* World, const FVector& At, ABWCharacter* Who, EBWCause Cause, float Scale, const AActor* Source)
{
	BW_TIME(Detonate);
	ABWGameMode* Mode = World ? World->GetAuthGameMode<ABWGameMode>() : nullptr;
	if (!Mode) { return; }
	const float Deadly = DeadlyRadius * Scale;
	const float Reach = BlastReach * Scale;
	const FVector Centre = At + FVector(0.f, 0.f, 25.f);

	// Every PC works out for itself when a vehicle goes up, see ABWExplosive::BlowUp.
	if (Cause == EBWCause::Vehicle) { Show(World, EBWBang::Blast, At, Scale); }
	else { Tell(World, EBWBang::Blast, At, Scale, Who); }
	Mode->ReportNoise(Who, At, 7000.f);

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

	// Mines and sticky charges nearby go with it.
	const TArray<TObjectPtr<ABWGrenade>> Loose = Mode->GetGrenades();
	for (ABWGrenade* Other : Loose)
	{
		if (Other && Other != Source && FVector::Dist(Other->GetActorLocation(), At) < Deadly * 1.2f) { Other->SetOff(nullptr, FMath::FRandRange(0.05f, 0.2f)); }
	}
}

/** Everyone a flash or stun grenade can touch: enemies, and whoever threw it. */
static void ForEachTouched(UWorld* World, const FVector& At, ABWCharacter* Who, const AActor* Source, float Reach, TFunctionRef<void(ABWCharacter*, float)> Do)
{
	ABWGameMode* Mode = World ? World->GetAuthGameMode<ABWGameMode>() : nullptr;
	if (!Mode) { return; }
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BWTouch), false, Source);
	const FCollisionObjectQueryParams Solid(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_WorldDynamic));
	FHitResult Wall;
	const FVector Centre = At + FVector(0.f, 0.f, 12.f);
	for (ABWCharacter* Victim : Mode->GetFighters())
	{
		if (!Victim || !Victim->IsAlive() || Victim->IsProtected()) { continue; }
		if (Who && Victim != Who && !Victim->IsEnemyOf(Who)) { continue; }
		const float Distance = FVector::Dist(Victim->GetEyeLocation(), At);
		if (Distance > Reach) { continue; }
		if (World->LineTraceSingleByObjectType(Wall, Centre, Victim->GetEyeLocation(), Solid, Params) && World->LineTraceSingleByObjectType(Wall, Centre, Victim->GetChestLocation(), Solid, Params)) { continue; }
		Do(Victim, Distance);
	}
}

/** Lets the player know a flash or stun grenade caught somebody. */
static void TellThrower(ABWCharacter* Who, const ABWCharacter* Victim)
{
	if (Victim == Who) { return; }
	if (ABWPlayerController* Player = Who ? Cast<ABWPlayerController>(Who->GetController()) : nullptr) { Player->OnLandedHit(false, false); }
}

void BWBlast::Blind(UWorld* World, const FVector& At, ABWCharacter* Who, const AActor* Source)
{
	Tell(World, EBWBang::Flash, At, 1.f, Who);
	if (ABWGameMode* Mode = World ? World->GetAuthGameMode<ABWGameMode>() : nullptr) { Mode->ReportNoise(Who, At, 4000.f); }
	ForEachTouched(World, At, Who, Source, 1900.f, [&](ABWCharacter* Victim, float Distance)
	{
		const FVector View = Victim->GetController() ? Victim->GetController()->GetControlRotation().Vector() : Victim->GetActorForwardVector();
		const float Facing = View.Dot((At - Victim->GetEyeLocation()).GetSafeNormal());
		const float Eyes = Facing > 0.35f ? 1.f : FMath::GetMappedRangeValueClamped(FVector2D(-0.4f, 0.35f), FVector2D(0.22f, 1.f), Facing);
		const float Strength = Eyes * FMath::GetMappedRangeValueClamped(FVector2D(350.f, 1900.f), FVector2D(1.f, 0.3f), Distance);
		if (Strength < 0.12f) { return; }
		Victim->Blind(0.7f + 3.4f * Strength, Who);
		TellThrower(Who, Victim);
	});
}

void BWBlast::Stun(UWorld* World, const FVector& At, ABWCharacter* Who, const AActor* Source)
{
	Tell(World, EBWBang::Stun, At, 1.f, Who);
	if (ABWGameMode* Mode = World ? World->GetAuthGameMode<ABWGameMode>() : nullptr) { Mode->ReportNoise(Who, At, 4000.f); }
	ForEachTouched(World, At, Who, Source, 850.f, [&](ABWCharacter* Victim, float Distance)
	{
		Victim->Stun(FMath::GetMappedRangeValueClamped(FVector2D(250.f, 850.f), FVector2D(4.4f, 2.f), Distance), Who);
		TellThrower(Who, Victim);
	});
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
		ExplodeAt = Now + BurnTime;
		CatchFire();
		SetFate(OnFire);
	}
}

void ABWExplosive::CatchFire()
{
	bBurning = true;
	const UBWAssets* Assets = UBWAssets::Get(this);
	if (Assets && Assets->FireLoop && !Crackle) { Crackle = UGameplayStatics::SpawnSoundAttached(Assets->FireLoop, GetRootComponent(), NAME_None, Heart, EAttachLocation::KeepRelativeOffset, true, 0.9f, 1.f, 0.f, Assets->GetVehicleFalloff()); }
}

// ---------------------------------------------------------------- between friends' PCs

void ABWExplosive::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABWExplosive, Fate);
	DOREPLIFETIME(ABWExplosive, BlownAt);
}

void ABWExplosive::SetFate(uint8 InFate)
{
	if (!HasAuthority() || Fate == InFate) { return; }
	Fate = InFate;
	if (Fate == Wreck) { BlownAt = GetWorld()->GetTimeSeconds(); }
	if (GetNetMode() != NM_Standalone)
	{
		FlushNetDormancy();		// parked things say nothing until something happens to them
		ForceNetUpdate();
	}
}

void ABWExplosive::OnRep_Fate()
{
	if (Fate == Whole) { Restore(); }
	else if (Fate == OnFire) { CatchFire(); }
	else if (!bWrecked) { BlowUp(); }
}

void ABWExplosive::TickFire(float DeltaSeconds)
{
	if (!bBurning && !bWrecked) { return; }
	const float Now = GetWorld()->GetTimeSeconds();
	if (bBurning && !bWrecked && Now >= ExplodeAt && HasAuthority())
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
	if (HasAuthority() && bWrecked && Since > ReplaceAfter && !AnyoneNear(2600.f)) { Restore(); }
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
	const FVector At = GetActorTransform().TransformPosition(Heart * FVector(1.f, 1.f, 0.5f));
	if (HasAuthority())
	{
		SetFate(Wreck);
		BWBlast::Detonate(GetWorld(), At, Culprit.Get(), EBWCause::Vehicle, BlastScale, this);
	}
	else
	{
		// Somebody who has just joined sees the wrecks, not all the explosions over again.
		const ABWGameState* Match = ABWGameState::Get(this);
		const float Ago = Match ? (float)Match->GetServerWorldTimeSeconds() - BlownAt : 100.f;
		if (Ago < 3.f) { BWBlast::Show(GetWorld(), EBWBang::Blast, At, BlastScale); }
		else { WreckedAt -= 30.f; }		// long enough for the flames to have died down
	}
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
		for (UStaticMeshComponent* Sheet : Panels)
		{
			for (int32 i = 0; i < Sheet->GetNumMaterials(); ++i)
			{
				Clean.Add(Sheet->GetMaterial(i));
				Sheet->SetMaterial(i, Assets->BurntMaterial);
			}
		}
		return;
	}
	int32 Next = 0;
	for (UStaticMeshComponent* Sheet : Panels)
	{
		for (int32 i = 0; i < Sheet->GetNumMaterials() && Clean.IsValidIndex(Next); ++i) { Sheet->SetMaterial(i, Clean[Next++]); }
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
	SetFate(Whole);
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
	bReplicates = true;
	bAlwaysRelevant = true;
	NetDormancy = DORM_Initial;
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
