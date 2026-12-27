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
	bool IsAiming() const { return bWantsAim && !bSprinting && !bReloading && !IsEquipping(); }
	bool IsEquipping() const;
	void StartReload();
	int32 GetAmmo() const { return Ammo[(int32)Weapon]; }
	int32 GetReserve() const { return Reserve[(int32)Weapon]; }
	float GetReloadAlpha() const;
	virtual float GetSpread() const;

	// ---- Damage
	void ReceiveHit(float Damage, EBWHitZone Zone, ABWCharacter* Shooter, const FHitResult& Hit, const FVector& Direction, EBWCause Cause = EBWCause::Bullet);
	static EBWHitZone ZoneForBone(FName Bone);

	/** Changes how much damage this character deals (bot difficulty). */
	float DamageScale = 1.f;
	int32 OutfitIndex = 0;

protected:
	virtual void GetShotView(FVector& OutOrigin, FRotator& OutRotation) const;
	virtual FTransform GetMuzzleTransform() const;
	virtual FTransform GetEjectTransform() const;
	virtual void OnShotFired() {}
	virtual void OnWeaponChanged() {}
	virtual void OnReloadStarted(bool bEmpty) {}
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
	void Die(ABWCharacter* Killer, const FHitResult& Hit, const FVector& Direction, bool bHeadshot, EBWCause Cause);
	UBWSoldierAnim* GetSoldierAnim() const;

	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> GunMesh;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> MagMesh;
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
	TWeakObjectPtr<ABWCharacter> LastAttacker;
};
