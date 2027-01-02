#pragma once

#include "CoreMinimal.h"
#include "BWCharacter.h"
#include "BWPlayerCharacter.generated.h"

class UAudioComponent;
class UCameraComponent;

/** The person you play: camera, first-person arms, recoil, sway and everything else that sells the gun. */
UCLASS()
class BREAKWATER_API ABWPlayerCharacter : public ABWCharacter
{
	GENERATED_BODY()

public:
	ABWPlayerCharacter(const FObjectInitializer& ObjectInitializer);

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;
	virtual void EnterQuad(ABWQuad* InQuad, int32 InPlace) override;
	virtual void LeaveQuad(const FVector& Carry) override;
	virtual void PawnClientRestart() override;

	/** Look input after sensitivity, in degrees. Feeds the weapon sway. */
	void AddLook(float Yaw, float Pitch);
	float GetAimAlpha() const { return AimAlpha; }
	float GetCurrentFOV() const;
	bool IsScopedIn() const { return GetSpec().bScoped && AimAlpha > 0.86f; }
	float GetDamageFlash() const { return DamageFlash; }
	/** 1 just after a stim goes in, fading out. */
	float GetStimFlash() const { return StimFlash; }
	/** World time a charge was last stuck to you. */
	float GetStuckTime() const { return StuckTime; }
	virtual void OnStuck(ABWCharacter* By) override;
	/** Rattles the view. 1 is an explosion right next to you. */
	void AddShake(float Amount) { Trauma = FMath::Min(1.f, Trauma + Amount); }

protected:
	virtual void GetShotView(FVector& OutOrigin, FRotator& OutRotation) const override;
	virtual FTransform GetMuzzleTransform() const override;
	virtual FTransform GetEjectTransform() const override;
	virtual void OnShotFired() override;
	virtual void OnWeaponChanged() override;
	virtual void OnReloadStarted(bool bEmpty) override;
	virtual void OnMelee(bool bHit) override;
	virtual void OnPlateHit(float Damage, float Range, bool bHead, bool bDown) override;
	virtual bool HasInfiniteReserve() const override;
	virtual void OnThrowStarted() override;
	virtual void OnThrowEnded() override;
	virtual void OnBlinded(float Seconds) override;
	virtual void OnStunned(float Seconds) override;
	virtual void OnStimmed() override;
	virtual void OnHealthChanged(float Delta, const FVector& From) override;
	virtual void OnDied(ABWCharacter* Killer) override;
	virtual void Landed(const FHitResult& Hit) override;
	virtual void OnDrop(EBWDrop Before) override;

private:
	void UpdateCamera(float DeltaSeconds);
	void UpdateViewmodel(float DeltaSeconds);
	void ShowOwnBody(bool bShow);
	void RestArms();

	UPROPERTY(VisibleAnywhere) TObjectPtr<UCameraComponent> Camera;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USkeletalMeshComponent> Arms;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> ViewGun;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> ViewMag;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> ViewLens;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> ViewAction;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> ViewGrenade;

	float AimAlpha = 0.f;
	float SprintAlpha = 0.f;
	float SlideAlpha = 0.f;
	float EquipAlpha = 1.f;
	float EyeHeight = 74.f;
	float BobPhase = 0.f;
	float BobAmount = 0.f;
	float LandDip = 0.f;
	float MeleeJolt = 0.f;
	float LandVelocity = 0.f;
	float DamageFlash = 0.f;
	float StimFlash = 0.f;
	float StuckTime = -100.f;
	float ReloadArmsUntil = 0.f;
	bool bArmsReloading = false;
	bool bArmsCycling = false;
	bool bArmsThrowing = false;
	bool bSeenByOthers = false;						// somebody else plays this one, so show the whole body and no first-person arms
	float Trauma = 0.f;

	FVector2D LookDelta = FVector2D::ZeroVector;
	FVector2D Sway = FVector2D::ZeroVector;
	FVector Kick = FVector::ZeroVector;				// back, up (deg), roll (deg)
	FVector KickVelocity = FVector::ZeroVector;
	FRotator ViewPunch = FRotator::ZeroRotator;
	float ChaseDistance = 300.f;					// third-person camera on a quad bike
	UPROPERTY() TObjectPtr<UAudioComponent> Wind;	// on the way down
	float RecoilDebt = 0.f;							// pitch the gun has pushed up and may settle back
	int32 ShotsInString = 0;
};
