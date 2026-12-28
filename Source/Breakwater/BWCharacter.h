#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "BWEffects.h"
#include "BWTypes.h"
#include "BWCharacter.generated.h"

class ABWQuad;
class UBWAssets;
class UBWSoldierAnim;
class UStaticMeshComponent;

UENUM()
enum class EBWHitZone : uint8
{
	Head,
	Torso,
	Limb
};

/** Shared by the player and the bots: health, movement, the gun and dying. */
UCLASS(Abstract)
class BREAKWATER_API ABWCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	ABWCharacter(const FObjectInitializer& ObjectInitializer);

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual FVector GetVelocity() const override;

	// ---- State
	bool IsAlive() const { return bAlive; }
	float GetHealth() const { return Health; }
	float GetHealthFraction() const { return Health / MaxHealth; }
	bool IsSprinting() const { return bSprinting; }
	bool IsSliding() const { return bSliding; }
	bool IsCrouchedOrSliding() const { return IsCrouched() || bSliding; }
	bool IsReloading() const { return bReloading; }
	bool IsThrowing() const { return ThrowStart >= 0.f; }
	/** 0 to 1 while the bolt is being worked, otherwise -1. */
	float GetCycleAlpha() const;
	bool IsProtected() const;
	float GetAimPitch() const;
	FVector GetEyeLocation() const;
	FVector GetChestLocation() const;
	float SecondsSinceShot() const;

	// ---- Sides
	int32 Team = BWTeam::None;
	bool IsEnemyOf(const ABWCharacter* Other) const { return Other && Other != this && (Team == BWTeam::None || Team != Other->Team); }

	// ---- Quad bikes. Call these on the bike (Mount, Dismount); it calls back here.
	bool IsRiding() const { return Quad != nullptr; }
	ABWQuad* GetQuad() const { return Quad; }
	virtual void EnterQuad(ABWQuad* InQuad);
	virtual void LeaveQuad(const FVector& Carry);

	// ---- Movement
	void SetWantsSprint(bool bWants) { bWantsSprint = bWants; }
	bool WantsSprint() const { return bWantsSprint; }
	void PressCrouch();
	void PressJump();

	// ---- Gun
	void EquipWeapon(EBWWeapon InWeapon, bool bInstant = false);
	EBWWeapon GetWeapon() const { return Weapon; }
	const FBWWeaponSpec& GetSpec() const { return FBWData::Weapon(Weapon); }
	void SetTrigger(bool bHeld);
	void SetAiming(bool bAim) { bWantsAim = bAim; }
	bool IsAiming() const { return bWantsAim && !bSprinting && !bReloading && !IsEquipping() && !IsThrowing() && GetCycleAlpha() < 0.f; }
	bool IsEquipping() const;
	void StartReload();
	int32 GetAmmo() const { return Ammo[(int32)Weapon]; }
	int32 GetReserve() const { return Reserve[(int32)Weapon]; }
	float GetReloadAlpha() const;
	virtual float GetSpread() const;

	// ---- Equipment. A frag's fuse starts when the pin comes out, so holding on to one is a gamble.
	/** Fills both pockets. Kinds only changes what is in them and never adds more. */
	void SetGear(EBWGear Lethal, EBWGear Tactical, bool bRefill);
	void PressGear(int32 Slot);
	void ReleaseGear(int32 Slot);
	/** For bots: throws with this exact velocity after winding up. */
	void ThrowGear(int32 Slot, const FVector& Velocity);
	EBWGear GetGear(int32 Slot) const { return Gear[Slot]; }
	int32 GetGearLeft(int32 Slot) const { return GearLeft[Slot]; }
	/** What is in the left hand right now. Only means something while IsThrowing. */
	EBWGear GetGearInHand() const { return Gear[HandSlot]; }
	/** 0 to 1 through the throwing motion. It waits at HoldPhase while the button is down. */
	float GetThrowPhase() const { return ThrowPhase; }
	/** Seconds the fuse has been burning in your hand. */
	float GetCookTime() const { return IsThrowing() && !bThrown && FBWData::Gear(GetGearInHand()).bCook ? FMath::Max(0.f, Clock() - ThrowStart - PinTime) : 0.f; }
	static constexpr float HoldPhase = 0.35f;
	static constexpr float TossPhase = 0.50f;		// where in the motion it leaves the hand
	static constexpr float PinTime = 0.30f;
	static constexpr float TossTime = 0.60f;
	static constexpr float JabTime = 0.62f;			// using a stim

	// ---- What equipment does to people
	void Blind(float Seconds, ABWCharacter* By);
	void Stun(float Seconds, ABWCharacter* By);
	/** 0 to 1: how little you can see. */
	float GetBlindness() const;
	/** 0 to 1: how slow and clumsy you are. */
	float GetStun() const;
	bool IsStimmed() const { return Clock() < StimUntil; }
	/** A sticky charge has landed on you. */
	virtual void OnStuck(ABWCharacter* By) {}
	/** Dead at once, no questions asked: over the side, into the sea. */
	void Perish(EBWCause Cause);

	// ---- Damage
	void ReceiveHit(float Damage, EBWHitZone Zone, ABWCharacter* Shooter, const FHitResult& Hit, const FVector& Direction, EBWCause Cause = EBWCause::Bullet);
	static EBWHitZone ZoneForBone(FName Bone);

	/** Changes how much damage this character deals (bot difficulty). */
	float DamageScale = 1.f;
	/** Damage taken is divided by this. */
	float Toughness = 1.f;
	int32 OutfitIndex = 0;

protected:
	virtual void GetShotView(FVector& OutOrigin, FRotator& OutRotation) const;
	virtual FTransform GetMuzzleTransform() const;
	virtual FTransform GetEjectTransform() const;
	virtual void OnShotFired() {}
	virtual void OnWeaponChanged() {}
	virtual void OnReloadStarted(bool bEmpty) {}
	virtual void OnThrowStarted() {}
	virtual void OnThrowEnded() {}
	virtual void OnBlinded(float Seconds) {}
	virtual void OnStunned(float Seconds) {}
	virtual void OnStimmed() {}
	virtual void OnHealthChanged(float Delta, const FVector& From) {}
	virtual void OnDied(ABWCharacter* Killer) {}
	virtual bool HasInfiniteReserve() const { return false; }
	virtual void Landed(const FHitResult& Hit) override;

	void UpdateMovement(float DeltaSeconds);
	void UpdateWeapon(float DeltaSeconds);
	void UpdateFootsteps(float DeltaSeconds);
	void StopSlide();
	bool CanFire() const;
	void FireShot();
	void UpdateThrow();
	void EndThrow();
	void LetGo();
	void UseStim();
	void DressHand();
	void UpdateAction();
	float Clock() const;
	/** Where the gun's slide or bolt is right now, relative to the gun. */
	FTransform GetActionPose() const;
	void Die(ABWCharacter* Killer, const FHitResult& Hit, const FVector& Direction, bool bHeadshot, EBWCause Cause);
	UBWSoldierAnim* GetSoldierAnim() const;

	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> GunMesh;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> MagMesh;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> ActionMesh;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> HandGrenade;
	UPROPERTY() TObjectPtr<const UBWAssets> Assets;
	UPROPERTY() TObjectPtr<ABWQuad> Quad;

	static constexpr float MaxHealth = 100.f;
	static constexpr float RegenDelay = 4.5f;
	static constexpr float RegenRate = 45.f;
	static constexpr float WalkSpeed = 455.f;
	static constexpr float SprintSpeed = 620.f;
	static constexpr float AimSpeed = 270.f;
	static constexpr float CrouchSpeed = 240.f;

	float Health = MaxHealth;
	bool bAlive = true;
	bool bWantsSprint = false;
	bool bSprinting = false;
	bool bSliding = false;
	bool bWantsAim = false;
	bool bTrigger = false;
	bool bTriggerConsumed = false;
	bool bReloading = false;
	bool bReloadWasEmpty = false;
	int32 ReloadSoundStep = 0;

	EBWWeapon Weapon = EBWWeapon::Carbine;
	int32 Ammo[(int32)EBWWeapon::Count] = {};
	int32 Reserve[(int32)EBWWeapon::Count] = {};
	float Bloom = 0.f;
	float NextShotTime = 0.f;
	float LastShotTime = -100.f;
	float LastHurtTime = -100.f;
	float SprintEndTime = -100.f;
	float SlideEndTime = 0.f;
	float NextSlideTime = 0.f;
	float ReloadStartTime = 0.f;
	float ReloadEndTime = 0.f;
	float EquipEndTime = 0.f;
	float SpawnTime = 0.f;
	float StepDistance = 0.f;
	float CycleStart = -100.f;
	int32 CycleSoundStep = 2;
	EBWGear Gear[BWSlot::Count] = { EBWGear::Frag, EBWGear::Flash };
	int32 GearLeft[BWSlot::Count] = { 0, 0 };
	int32 HandSlot = BWSlot::Lethal;
	float BlindFrom = -100.f;
	float BlindUntil = -100.f;
	float StunFrom = -100.f;
	float StunUntil = -100.f;
	float StimUntil = -100.f;
	float ThrowStart = -1.f;
	float TossStart = -1.f;
	float ThrowPhase = 0.f;
	bool bGrenadeHeld = false;
	bool bThrown = false;
	FVector PlannedThrow = FVector::ZeroVector;		// zero means along the view
	TWeakObjectPtr<ABWCharacter> LastAttacker;
};
