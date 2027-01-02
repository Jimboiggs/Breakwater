// The rest of ABWCharacter: the way down into a battle royale, and what there is to find there.

#include "BWCharacter.h"
#include "BWAssets.h"
#include "BWGameMode.h"
#include "BWPlayerController.h"
#include "BWRoyale.h"
#include "BWYard.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"

static constexpr float SpreadOut = 3400.f;		// cm a second, arms and legs out
static constexpr float HeadDown = 5600.f;
static constexpr float UnderCanopy = 640.f;
static constexpr int32 MostGuns = 2;			// and the pistol

static uint32 GunBit(EBWWeapon Gun)
{
	return 1u << (uint32)Gun;
}

/** As many spare rounds as anybody can carry for it. */
static int32 MostSpare(EBWWeapon Gun)
{
	const FBWWeaponSpec& Kind = FBWData::Weapon(Gun);
	return Kind.RocketSpeed > 0.f ? 3 : Kind.MagazineSize * 5;
}

static FCollisionObjectQueryParams AnythingSolid()
{
	return FCollisionObjectQueryParams(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_WorldDynamic));
}

// ---------------------------------------------------------------- the way down

void ABWCharacter::SetDrop(EBWDrop New)
{
	if (New == Drop) { return; }
	const EBWDrop Before = Drop;
	Drop = New;
	Hanging = 0.f;
	const bool bIn = New == EBWDrop::Aboard;
	SetActorHiddenInGame(bIn);
	GetCapsuleComponent()->SetCollisionEnabled(bIn ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (bIn)
	{
		Move->StopMovementImmediately();
		Move->DisableMovement();
	}
	else if (Before == EBWDrop::Aboard) { Move->SetMovementMode(IsPuppet() ? MOVE_Walking : MOVE_Falling); }
	if (!IsPuppet())
	{
		// Nothing pulls them down but UpdateDrop, until they land.
		const bool bOurs = New == EBWDrop::Dive || New == EBWDrop::Chute;
		const UCharacterMovementComponent* Usual = GetDefault<ABWCharacter>(GetClass())->GetCharacterMovement();
		Move->GravityScale = bOurs ? 0.f : Usual->GravityScale;
		Move->AirControl = bOurs ? 0.f : Usual->AirControl;
	}
	for (UStaticMeshComponent* Part : { GunMesh.Get(), MagMesh.Get(), ActionMesh.Get() }) { Part->SetHiddenInGame(New != EBWDrop::None); }

	if (New == EBWDrop::Chute)
	{
		Canopy = NewObject<UStaticMeshComponent>(this);
		Canopy->SetupAttachment(GetCapsuleComponent());
		Canopy->SetMobility(EComponentMobility::Movable);
		Canopy->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Canopy->SetCanEverAffectNavigation(false);
		Canopy->bReceivesDecals = false;
		Canopy->bAffectDynamicIndirectLighting = false;
		Canopy->bAffectDistanceFieldLighting = false;
		Canopy->SetRelativeLocation(FVector(-6.f, 0.f, 58.f));		// from the shoulders
		Canopy->SetRelativeScale3D(FVector(0.12f, 0.12f, 1.f));		// and it fills from there, see DressDrop
		if (Assets)
		{
			Canopy->SetStaticMesh(Assets->Canopy);
			Assets->PlayAt(this, Assets->ChuteOpen, GetActorLocation(), IsMine() ? 0.9f : 1.f, 1.f, true);
		}
		Canopy->RegisterComponent();
	}
	else if (Canopy)
	{
		Canopy->DestroyComponent();
		Canopy = nullptr;
	}
	if (New == EBWDrop::None)
	{
		Fall = 0.f;
		Lean(0.f);
	}
	OnDrop(Before);
}

void ABWCharacter::Lean(float Degrees)
{
	Leaning = Degrees;
	const USkeletalMeshComponent* Usual = GetDefault<ABWCharacter>(GetClass())->GetMesh();
	const FQuat Over = FRotator(-Degrees, 0.f, 0.f).Quaternion();
	GetMesh()->SetRelativeLocationAndRotation(Over.RotateVector(Usual->GetRelativeLocation()), Over * Usual->GetRelativeRotation().Quaternion());
}

void ABWCharacter::DressDrop(float DeltaSeconds)
{
	// Head down when they look down, and sat back in the harness once it is open.
	const float Steep = FMath::Clamp(-GetAimPitch() / 70.f, 0.f, 1.f);
	Lean(FMath::FInterpTo(Leaning, Drop == EBWDrop::Dive ? FMath::Lerp(62.f, 88.f, Steep) : 4.f, DeltaSeconds, 3.5f));
	if (Canopy)
	{
		const float Full = FMath::FInterpTo((float)Canopy->GetRelativeScale3D().X, 1.f, DeltaSeconds, 4.5f);
		Canopy->SetRelativeScale3D(FVector(Full, Full, 1.f));
	}
}

void ABWCharacter::PullCord()
{
	if (!bAlive || IsPuppet()) { return; }
	const ABWGameState* Match = ABWGameState::Get(this);
	const ABWPlane* Ride = Match ? Match->GetPlane() : nullptr;
	if (Drop == EBWDrop::Aboard)
	{
		if (Ride && !Ride->IsOpen() && !Ride->IsPast()) { return; }		// not over the map yet
		const FVector Way = Ride ? Ride->GetWay() : GetActorForwardVector();
		SetDrop(EBWDrop::Dive);
		GetCharacterMovement()->Velocity = Way * 2600.f - FVector(0.f, 0.f, 900.f);
	}
	else if (Drop == EBWDrop::Dive && Fall > 1200.f) { SetDrop(EBWDrop::Chute); }
}

void ABWCharacter::UpdateDrop(float DeltaSeconds)
{
	const ABWGameState* Match = ABWGameState::Get(this);
	if (Drop == EBWDrop::Aboard)
	{
		const ABWPlane* Ride = Match ? Match->GetPlane() : nullptr;
		if (!Ride && Clock() - SpawnTime < 3.f) { return; }		// this PC hasn't heard about it yet
		if (Ride && !Ride->IsPast())
		{
			SetActorLocation(Ride->GetPlace() - FVector(0.f, 0.f, 500.f));
			return;
		}
		PullCord();		// last one out
		return;
	}

	const ABWYard* Yard = ABWYard::Get(this);
	const FVector Feet = GetActorLocation() - FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	FHitResult Hit;
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(BWFall), false, this);
	const bool bGround = GetWorld()->LineTraceSingleByObjectType(Hit, Feet, Feet - FVector(0.f, 0.f, 60000.f), AnythingSolid(), Params);
	const float Was = Fall;
	Fall = bGround ? (float)Hit.Distance : FMath::Max(0.f, (float)Feet.Z - (Yard ? Yard->Abyss : 0.f));
	if (Drop == EBWDrop::Dive && Fall < OpensAt) { SetDrop(EBWDrop::Chute); }

	UCharacterMovementComponent* Move = GetCharacterMovement();
	const bool bOpen = Drop == EBWDrop::Chute;
	const FVector Push = Move->GetCurrentAcceleration() / FMath::Max(1.f, Move->GetMaxAcceleration());
	const FVector Ahead = GetActorForwardVector().GetSafeNormal2D();
	const float Steep = FMath::Clamp(-GetAimPitch() / 70.f, 0.f, 1.f);		// looking down is diving harder
	const FVector Want = bOpen ? Ahead * 320.f + Push * 850.f : Ahead * 250.f + Push * FMath::Lerp(2300.f, 1100.f, Steep);
	FVector Flat = FMath::VInterpTo(FVector(Move->Velocity.X, Move->Velocity.Y, 0.0), FVector(Want.X, Want.Y, 0.0), DeltaSeconds, bOpen ? 1.7f : 1.2f);
	const float Down = FMath::FInterpTo((float)Move->Velocity.Z, bOpen ? -UnderCanopy : -FMath::Lerp(SpreadOut, HeadDown, Steep), DeltaSeconds, bOpen ? 2.8f : 1.3f);
	if (Yard)
	{
		// Blown back in at the edge of the map.
		const FVector2D Edge = Yard->HalfExtent - FVector2D(450.0);
		if (FMath::Abs(Feet.X) > Edge.X && Feet.X * Flat.X > 0.0) { Flat.X = FMath::Sign(Feet.X) * -250.0; }
		if (FMath::Abs(Feet.Y) > Edge.Y && Feet.Y * Flat.Y > 0.0) { Flat.Y = FMath::Sign(Feet.Y) * -250.0; }
	}
	Move->Velocity = Flat + FVector(0.0, 0.0, Down);

	// Caught on something that isn't a floor: let go of it all and drop.
	Hanging = Fall < 400.f && FMath::Abs(Was - Fall) < 60.f * DeltaSeconds ? Hanging + DeltaSeconds : 0.f;
	if (Hanging > 0.7f) { SetDrop(EBWDrop::None); }
}

void ABWCharacter::PutAt(const FVector& Floor)
{
	if (IsPuppet()) { ClientPutAt(Floor); }
	else { ClientPutAt_Implementation(Floor); }
}

void ABWCharacter::ClientPutAt_Implementation(FVector_NetQuantize Floor)
{
	if (!bAlive) { return; }
	SetDrop(EBWDrop::None);
	StopSlide();
	ClimbStart = -1.f;
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->StopMovementImmediately();
	SetActorLocation(Floor + FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 6.f), false, nullptr, ETeleportType::TeleportPhysics);
	Move->SetMovementMode(MOVE_Falling);
}

// ---------------------------------------------------------------- what you have found

void ABWCharacter::Strip()
{
	Arsenal = GunBit(EBWWeapon::Pistol);
	Armour = 0.f;
	if (IsPuppet()) { ClientStrip(); }
	else { ClientStrip_Implementation(); }
}

void ABWCharacter::ClientStrip_Implementation()
{
	bKitted = true;
	EmptyPockets();
	for (int32 i = 0; i < (int32)EBWWeapon::Count; ++i) { Ammo[i] = Reserve[i] = 0; }
	const int32 Rounds = FBWData::Weapon(EBWWeapon::Pistol).MagazineSize;
	Ammo[(int32)EBWWeapon::Pistol] = Rounds;
	Reserve[(int32)EBWWeapon::Pistol] = Rounds * 2;
	EquipWeapon(EBWWeapon::Pistol, true);
}

TArray<EBWWeapon> ABWCharacter::GetGuns() const
{
	TArray<EBWWeapon> Out;
	for (int32 i = 0; i < (int32)EBWWeapon::Count; ++i)
	{
		if ((EBWWeapon)i != EBWWeapon::Pistol && Has((EBWWeapon)i)) { Out.Add((EBWWeapon)i); }
	}
	if (Has(EBWWeapon::Pistol)) { Out.Add(EBWWeapon::Pistol); }
	return Out;
}

bool ABWCharacter::Wants(const ABWLoot& What) const
{
	if (!bAlive || What.IsTaken() || IsBusy() || IsSeated()) { return false; }
	switch (What.GetKind())
	{
	case EBWLoot::Gun: return true;
	case EBWLoot::Plate: return Armour < MostArmour - 8.f;
	case EBWLoot::Gear:
	{
		const FBWGearSpec& Kind = FBWData::Gear(What.GetGear());
		return !IsThrowing() && (GearLeft[Kind.Slot] <= 0 || (Gear[Kind.Slot] == What.GetGear() && GearLeft[Kind.Slot] < Kind.Carried));
	}
	case EBWLoot::Ammo:
	default:
		if (HasInfiniteReserve()) { return false; }
		for (const EBWWeapon Gun : GetGuns())
		{
			if (Reserve[(int32)Gun] < MostSpare(Gun)) { return true; }
		}
		return false;
	}
}

void ABWCharacter::AskFor(ABWLoot* What)
{
	if (HasAuthority()) { ServerAskFor_Implementation(What); }
	else { ServerAskFor(What); }
}

void ABWCharacter::ServerAskFor_Implementation(ABWLoot* What)
{
	if (!What || What->IsTaken() || !bAlive || IsDropping() || FVector::Dist(What->GetActorLocation(), GetActorLocation()) > 450.0) { return; }
	const EBWLoot Kind = What->GetKind();
	int32 Which = 0;
	bool bNew = false;
	if (Kind == EBWLoot::Gun)
	{
		const EBWWeapon Gun = What->GetGun();
		Which = (int32)Gun;
		bNew = !Has(Gun);
		if (bNew)
		{
			// Two, and the pistol. A third goes in place of the one in your hands.
			TArray<EBWWeapon> Guns = GetGuns();
			Guns.Remove(EBWWeapon::Pistol);
			if (Guns.Num() >= MostGuns)
			{
				const EBWWeapon Old = Guns.Contains(Weapon) ? Weapon : Guns[0];
				Arsenal &= ~GunBit(Old);
				ABWLoot::Put(GetWorld(), What->GetActorLocation(), EBWLoot::Gun, (int32)Old);
			}
			Arsenal |= GunBit(Gun);
		}
	}
	else if (Kind == EBWLoot::Gear) { Which = (int32)What->GetGear(); }
	else if (Kind == EBWLoot::Plate) { Armour = FMath::Min(MostArmour, Armour + PlateStops); }
	What->Take();
	if (IsPuppet()) { ClientReceive(Kind, (uint8)Which, Arsenal, bNew); }
	else { Receive(Kind, Which, Arsenal, bNew); }
}

void ABWCharacter::ClientReceive_Implementation(EBWLoot Kind, uint8 Which, uint32 NowHas, bool bNew)
{
	if (bAlive) { Receive(Kind, Which, NowHas, bNew); }
}

void ABWCharacter::Receive(EBWLoot Kind, int32 Which, uint32 NowHas, bool bNew)
{
	Arsenal = NowHas;
	FString Name = TEXT("AMMUNITION");
	auto Top = [this](EBWWeapon Gun, int32 Magazines)
	{
		int32& Spare = Reserve[(int32)Gun];
		Spare = FMath::Min(MostSpare(Gun), Spare + FMath::Max(1, FBWData::Weapon(Gun).MagazineSize * Magazines));
	};
	switch (Kind)
	{
	case EBWLoot::Gun:
	{
		const EBWWeapon Gun = (EBWWeapon)FMath::Clamp(Which, 0, (int32)EBWWeapon::Count - 1);
		Name = FBWData::Weapon(Gun).DisplayName;
		if (bNew)
		{
			Ammo[(int32)Gun] = FBWData::Weapon(Gun).MagazineSize;
			Reserve[(int32)Gun] = 0;
			Top(Gun, 1);
			EquipWeapon(Gun);
		}
		else { Top(Gun, 2); }
		break;
	}
	case EBWLoot::Gear:
	{
		const EBWGear Item = (EBWGear)FMath::Clamp(Which, 0, (int32)EBWGear::Count - 1);
		const int32 Slot = FBWData::Gear(Item).Slot;
		Name = FBWData::Gear(Item).DisplayName;
		GearLeft[Slot] = Gear[Slot] == Item ? FMath::Min(FBWData::Gear(Item).Carried, GearLeft[Slot] + 1) : 1;
		Gear[Slot] = Item;
		break;
	}
	case EBWLoot::Plate: Name = TEXT("ARMOUR PLATE"); break;
	case EBWLoot::Ammo:
	default:
		for (const EBWWeapon Gun : GetGuns()) { Top(Gun, 2); }
		break;
	}
	if (Assets)
	{
		USoundWave* Sound = Kind == EBWLoot::Plate ? Assets->PlateOn : Assets->PickUp;
		if (IsMine()) { Assets->Play2D(this, Sound, 0.7f); }
		else { Assets->PlayAt(this, Sound, GetActorLocation(), 0.5f); }
	}
	if (ABWPlayerController* Player = IsMine() ? Cast<ABWPlayerController>(GetController()) : nullptr) { Player->OnFound(Name); }
}

void ABWCharacter::Spill()
{
	TArray<TPair<EBWLoot, int32>> Things;
	for (const EBWWeapon Gun : GetGuns())
	{
		if (Gun != EBWWeapon::Pistol) { Things.Add({ EBWLoot::Gun, (int32)Gun }); }
	}
	Things.Add({ EBWLoot::Ammo, 0 });
	if (Armour > 0.f || FMath::FRand() < 0.4f) { Things.Add({ EBWLoot::Plate, 0 }); }
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(BWSpill), false, this);
	const FVector Middle = GetActorLocation();
	const float First = FMath::FRandRange(0.f, 360.f);
	for (int32 i = 0; i < Things.Num(); ++i)
	{
		// In a ring round the body, short of any wall, and down on to whatever floor there is.
		FHitResult Hit;
		FVector At = Middle + FRotator(0.f, First + 360.f * i / Things.Num(), 0.f).Vector() * 85.f;
		if (GetWorld()->LineTraceSingleByObjectType(Hit, Middle, At, AnythingSolid(), Params)) { At = Hit.ImpactPoint + Hit.ImpactNormal * 25.f; }
		if (!GetWorld()->LineTraceSingleByObjectType(Hit, At, At - FVector(0.f, 0.f, 50000.f), AnythingSolid(), Params)) { continue; }
		ABWLoot::Put(GetWorld(), Hit.ImpactPoint, Things[i].Key, Things[i].Value);
	}
	Arsenal = 0;
	Armour = 0.f;
}

void ABWCharacter::Sear(float Amount, EBWCause Cause, const FVector& From)
{
	const ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>();
	if (!bAlive || !Mode || !Mode->IsPlaying() || Amount <= 0.f) { return; }
	Health -= Amount;
	LastHurtTime = Clock();
	if (IsPuppet()) { ClientHurt(Amount, From); }
	else { OnHealthChanged(-Amount, From); }
	if (Health <= 0.f) { Die(nullptr, FHitResult(), FVector::DownVector, false, Cause); }
}
