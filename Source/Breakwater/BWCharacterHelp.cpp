// The rest of ABWCharacter: going down and being picked up, things done with a button held, and rockets.

#include "BWCharacter.h"
#include "BWAssets.h"
#include "BWBomb.h"
#include "BWGameMode.h"
#include "BWPlayerController.h"
#include "BWQuad.h"
#include "BWRocket.h"
#include "BWSettings.h"
#include "BWSoldierAnim.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"

static constexpr float PickUpReach = 190.f;
static constexpr float DownHealth = 70.f;		// they can still be finished off
static constexpr float BackHealth = 55.f;

// ---------------------------------------------------------------- down but not out

float ABWCharacter::GetTimeToHelp() const
{
	const ABWGameState* Match = ABWGameState::Get(this);
	return Match && IsDown() ? FMath::Max(0.f, DownUntil - (float)Match->GetServerWorldTimeSeconds()) : 0.f;
}

void ABWCharacter::GoDown(ABWCharacter* By)
{
	if (Quad) { Quad->Alight(this); }
	Health = DownHealth;
	DownUntil = Clock() + BleedTime;
	Using = FBWUsing();
	ShowDown();
	ForceNetUpdate();
	if (ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>()) { Mode->ReportDown(this, By); }
}

void ABWCharacter::PickUp(ABWCharacter* By)
{
	if (!IsDown()) { return; }
	DownUntil = 0.f;
	Health = BackHealth;
	LastHurtTime = Clock();
	ShowDown();
	ForceNetUpdate();
	if (ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>()) { Mode->ReportHelped(this, By); }
}

void ABWCharacter::ShowDown()
{
	const bool bNow = IsDown();
	if (bNow == bShownDown) { return; }
	bShownDown = bNow;
	if (bNow && Assets) { Assets->PlayAt(this, Assets->RandomOf(Assets->Thud), GetActorLocation(), 0.8f, 0.8f); }
	if (!IsPuppet())
	{
		StopSlide();
		EndThrow();
		SetTrigger(false);
		if (bNow)
		{
			// Whatever you had is out of reach. The pistol isn't.
			StoodWith = Weapon;
			ClimbStart = -1.f;
			if (GetCharacterMovement()->MovementMode == MOVE_None && !IsSeated()) { GetCharacterMovement()->SetMovementMode(MOVE_Falling); }
			Crouch();
			Ammo[(int32)EBWWeapon::Pistol] = FMath::Max(Ammo[(int32)EBWWeapon::Pistol], FBWData::Weapon(EBWWeapon::Pistol).MagazineSize);
			Reserve[(int32)EBWWeapon::Pistol] = FMath::Max(Reserve[(int32)EBWWeapon::Pistol], FBWData::Weapon(EBWWeapon::Pistol).MagazineSize * 2);
			EquipWeapon(EBWWeapon::Pistol);
		}
		else
		{
			UnCrouch();
			EquipWeapon(StoodWith);
		}
	}
	OnDowned(bNow);
}

// ---------------------------------------------------------------- holding a button

float ABWCharacter::UseTime(EBWUse What)
{
	return What == EBWUse::Revive ? 3.5f : What == EBWUse::Plant ? 4.f : What == EBWUse::Defuse ? 6.f : 0.f;
}

float ABWCharacter::GetUseAlpha() const
{
	const ABWGameState* Match = ABWGameState::Get(this);
	return Match && IsUsing() ? FMath::Clamp(((float)Match->GetServerWorldTimeSeconds() - Using.Since) / UseTime(Using.What), 0.f, 1.f) : 0.f;
}

bool ABWCharacter::CanUse(EBWUse What, const ABWCharacter* Whom) const
{
	const ABWGameState* Match = ABWGameState::Get(this);
	if (!bAlive || !Match || !Match->IsPlaying() || IsDown() || IsSeated() || IsClimbing() || IsMeleeing()) { return false; }
	switch (What)
	{
	case EBWUse::Revive: return Whom && Whom != this && Whom->IsDown() && !Whom->IsEnemyOf(this) && FVector::Dist(Whom->GetActorLocation(), GetActorLocation()) < PickUpReach;
	case EBWUse::Plant: return Match->GetBomb() && Match->GetBomb()->CanPlant(this);
	case EBWUse::Defuse: return Match->GetBomb() && Match->GetBomb()->CanDefuse(this);
	default: return false;
	}
}

void ABWCharacter::AskToUse(EBWUse What, ABWCharacter* Whom)
{
	if (HasAuthority()) { ServerUse_Implementation(What, Whom); }
	else { ServerUse(What, Whom); }
}

void ABWCharacter::ServerUse_Implementation(EBWUse What, ABWCharacter* Whom)
{
	const FBWUsing Before = Using;
	if (What == EBWUse::None || !CanUse(What, Whom)) { Using = FBWUsing(); }
	else if (Using.What != What || Using.Whom != Whom)
	{
		Using.What = What;
		Using.Whom = Whom;
		Using.Since = Clock();
	}
	if (Using.What == Before.What && Using.Whom == Before.Whom) { return; }
	ShowUse();
	ForceNetUpdate();
}

void ABWCharacter::ShowUse()
{
	const bool bNow = IsUsing();
	if (bNow == bKnelt || IsPuppet() || !bAlive || IsDown())
	{
		bKnelt = bNow;
		return;
	}
	bKnelt = bNow;
	if (bNow)
	{
		StopSlide();
		EndThrow();
		bReloading = false;
		bWantsAim = false;
		bSprinting = false;
		if (UBWSoldierAnim* Anim = GetSoldierAnim()) { Anim->StopReload(); }
		Crouch();
	}
	else { UnCrouch(); }
}

/** On the host: whoever is bleeding, and whoever has a button held. */
void ABWCharacter::TickHelp(float DeltaSeconds)
{
	if (IsDown())
	{
		// The clock stops while somebody is seeing to them.
		const ABWGameState* Match = ABWGameState::Get(this);
		bool bHelped = false;
		for (const ABWCharacter* Mate : Match->GetFighters()) { bHelped |= Mate && Mate->IsAlive() && Mate->GetHelping() == this; }
		if (bHelped) { DownUntil += DeltaSeconds; }
		if (Clock() >= DownUntil)
		{
			Die(LastAttacker.Get(), FHitResult(), FVector::DownVector, false, EBWCause::Bullet);
			return;
		}
	}
	if (!IsUsing()) { return; }
	const EBWUse What = Using.What;
	ABWCharacter* Whom = Using.Whom;
	if (!CanUse(What, Whom))
	{
		ServerUse_Implementation(EBWUse::None, nullptr);
		return;
	}
	if (GetUseAlpha() < 1.f) { return; }
	ServerUse_Implementation(EBWUse::None, nullptr);
	ABWBomb* Bomb = ABWGameState::Get(this)->GetBomb();
	if (What == EBWUse::Revive) { Whom->PickUp(this); }
	else if (What == EBWUse::Plant && Bomb) { Bomb->Plant(this); }
	else if (What == EBWUse::Defuse && Bomb) { Bomb->Defuse(this); }
}

// ---------------------------------------------------------------- what is in your pockets

void ABWCharacter::Refill()
{
	if (IsPuppet()) { ClientStock(true, EBWGear::Frag, 0); }
	else { ClientStock_Implementation(true, EBWGear::Frag, 0); }
}

void ABWCharacter::Pocket(EBWGear Lethal, int32 Number)
{
	if (IsPuppet()) { ClientStock(false, Lethal, Number); }
	else { ClientStock_Implementation(false, Lethal, Number); }
}

void ABWCharacter::TakeBack()
{
	if (IsPuppet()) { ClientStock(false, EBWGear::Knife, -1); }
	else { ClientStock_Implementation(false, EBWGear::Knife, -1); }
}

void ABWCharacter::ClientStock_Implementation(bool bRefill, EBWGear Lethal, int32 Number)
{
	if (bRefill)
	{
		for (int32 i = 0; i < (int32)EBWWeapon::Count; ++i)
		{
			Ammo[i] = FBWData::Weapon((EBWWeapon)i).MagazineSize;
			Reserve[i] = FBWData::Weapon((EBWWeapon)i).ReserveAmmo;
		}
		bReloading = false;
		SetGear(Gear[BWSlot::Lethal], Gear[BWSlot::Tactical], true);
		return;
	}
	if (Number < 0)
	{
		// One of ours, back again.
		int32& Left = GearLeft[BWSlot::Lethal];
		if (Gear[BWSlot::Lethal] == Lethal) { Left = FMath::Min(Left + 1, FBWData::Gear(Lethal).Carried); }
		if (Assets) { Assets->PlayAt(this, Assets->MagIn, GetEyeLocation(), 0.5f, 1.3f); }
		return;
	}
	bKitted = true;
	Gear[BWSlot::Lethal] = Lethal;
	GearLeft[BWSlot::Lethal] = Number;
	GearLeft[BWSlot::Tactical] = 0;
}

// ---------------------------------------------------------------- rockets

void ABWCharacter::FireRocket(const FVector& From, const FVector& Way)
{
	if (HasAuthority())
	{
		ServerRocket_Implementation(From, Way);
		return;
	}
	// Ours leaves the tube at once, but only the host's does any harm.
	ABWRocket::Launch(this, From, Way, GetMuzzleTransform().GetLocation(), false);
	ShowMuzzle();
	ServerRocket(From, Way);
}

void ABWCharacter::ServerRocket_Implementation(FVector_NetQuantize10 From, FVector_NetQuantizeNormal Way)
{
	if (!bAlive || Way.IsNearlyZero() || FVector::Dist(From, GetEyeLocation()) > 400.0) { return; }
	LastShotTime = Clock();
	ABWRocket::Launch(this, From, Way.GetSafeNormal(), GetMuzzleTransform().GetLocation(), true);
	ShowMuzzle();
	if (ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>()) { Mode->ReportNoise(this, GetActorLocation(), FBWData::Weapon(EBWWeapon::Launcher).NoiseRadius); }
	if (GetNetMode() != NM_Standalone) { MulticastRocket(From, Way); }
}

void ABWCharacter::MulticastRocket_Implementation(FVector_NetQuantize10 From, FVector_NetQuantizeNormal Way)
{
	if (HasAuthority() || !IsPuppet()) { return; }		// seen already
	LastShotTime = Clock();
	ABWRocket::Launch(this, From, Way.GetSafeNormal(), GetMuzzleTransform().GetLocation(), false);
	ShowMuzzle();
}
