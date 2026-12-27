#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "BWTypes.h"
#include "BWAssets.generated.h"

class UAnimSequence;
class UMaterialInterface;
class USkeletalMesh;
class USoundAttenuation;
class USoundWave;
class UStaticMesh;
class UTexture2D;

/** Everything that belongs to one gun. */
USTRUCT()
struct FBWWeaponAssets
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<UStaticMesh> Body;
	UPROPERTY() TObjectPtr<UStaticMesh> Magazine;
	UPROPERTY() TObjectPtr<UStaticMesh> Lens;
	UPROPERTY() TObjectPtr<UAnimSequence> ArmsIdle;
	UPROPERTY() TObjectPtr<UAnimSequence> ArmsReload;
	UPROPERTY() TObjectPtr<UAnimSequence> ArmsReloadEmpty;
	UPROPERTY() TObjectPtr<UAnimSequence> Idle;
	UPROPERTY() TObjectPtr<UAnimSequence> Walk;
	UPROPERTY() TObjectPtr<UAnimSequence> Run;
	UPROPERTY() TObjectPtr<UAnimSequence> Sprint;
	UPROPERTY() TObjectPtr<UAnimSequence> Crouch;
	UPROPERTY() TObjectPtr<UAnimSequence> Reload;
	UPROPERTY() TArray<TObjectPtr<USoundWave>> Fire;
	UPROPERTY() TObjectPtr<USoundWave> FireDistant;
	FVector Muzzle = FVector(61.f, 0.f, 6.2f);
	FVector Eject = FVector(10.9f, 2.f, 6.2f);
};

/** Loads the generated content once and keeps it referenced. Missing files are logged, never fatal. */
UCLASS()
class BREAKWATER_API UBWAssets : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	static UBWAssets* Get(const UObject* WorldContext);

	const FBWWeaponAssets& Weapon(EBWWeapon Weapon) const { return Weapons[FMath::Clamp((int32)Weapon, 0, Weapons.Num() - 1)]; }

	/** 3D sound at a point. Handles pitch variation and falloff. */
	void PlayAt(const UObject* WorldContext, USoundWave* Sound, const FVector& Location, float Volume = 1.f, float Pitch = 1.f, bool bLoud = false) const;
	void Play2D(const UObject* WorldContext, USoundWave* Sound, float Volume = 1.f, float Pitch = 1.f) const;
	USoundAttenuation* GetVehicleFalloff() const { return VehicleFalloff; }
	USoundWave* RandomOf(const TArray<TObjectPtr<USoundWave>>& Sounds) const;

	UPROPERTY() TArray<FBWWeaponAssets> Weapons;
	UPROPERTY() TArray<TObjectPtr<USkeletalMesh>> Soldiers;
	UPROPERTY() TObjectPtr<USkeletalMesh> Arms;

	UPROPERTY() TArray<TObjectPtr<USoundWave>> Footsteps;
	UPROPERTY() TArray<TObjectPtr<USoundWave>> ImpactMetal;
	UPROPERTY() TArray<TObjectPtr<USoundWave>> ImpactConcrete;
	UPROPERTY() TArray<TObjectPtr<USoundWave>> ImpactFlesh;
	UPROPERTY() TArray<TObjectPtr<USoundWave>> Whiz;
	UPROPERTY() TObjectPtr<USoundWave> MagOut;
	UPROPERTY() TObjectPtr<USoundWave> MagIn;
	UPROPERTY() TObjectPtr<USoundWave> BoltCatch;
	UPROPERTY() TObjectPtr<USoundWave> DryFire;
	UPROPERTY() TObjectPtr<USoundWave> AimIn;
	UPROPERTY() TObjectPtr<USoundWave> HitMarker;
	UPROPERTY() TObjectPtr<USoundWave> KillMarker;
	UPROPERTY() TObjectPtr<USoundWave> Hurt;
	UPROPERTY() TObjectPtr<USoundWave> Land;
	UPROPERTY() TObjectPtr<USoundWave> Slide;
	UPROPERTY() TObjectPtr<USoundWave> MenuMove;
	UPROPERTY() TObjectPtr<USoundWave> MenuSelect;
	UPROPERTY() TObjectPtr<USoundWave> CountdownBeep;
	UPROPERTY() TObjectPtr<USoundWave> MatchEnd;

	UPROPERTY() TObjectPtr<UStaticMesh> QuadBody;
	UPROPERTY() TObjectPtr<UStaticMesh> QuadBars;
	UPROPERTY() TObjectPtr<UStaticMesh> QuadWheelFront;
	UPROPERTY() TObjectPtr<UStaticMesh> QuadWheelBack;
	UPROPERTY() TArray<TObjectPtr<UMaterialInterface>> QuadPaints;
	UPROPERTY() TObjectPtr<UAnimSequence> Ride;
	UPROPERTY() TObjectPtr<USoundWave> QuadEngine;
	UPROPERTY() TObjectPtr<USoundWave> QuadSkid;
	UPROPERTY() TObjectPtr<USoundWave> QuadStart;
	UPROPERTY() TObjectPtr<USoundWave> QuadHit;

	UPROPERTY() TObjectPtr<UStaticMesh> FxQuad;
	UPROPERTY() TObjectPtr<UStaticMesh> FxTracer;
	UPROPERTY() TObjectPtr<UStaticMesh> FxCasing;
	UPROPERTY() TObjectPtr<UMaterialInterface> FlashMaterial;
	UPROPERTY() TObjectPtr<UMaterialInterface> SmokeMaterial;
	UPROPERTY() TObjectPtr<UMaterialInterface> TracerMaterial;
	UPROPERTY() TObjectPtr<UMaterialInterface> BulletHoleMaterial;

private:
	template <typename T> T* Load(const FString& Path);
	void LoadSet(TArray<TObjectPtr<USoundWave>>& Out, const TCHAR* Prefix, int32 Count);
	int32 Missing = 0;

	UPROPERTY() TObjectPtr<USoundAttenuation> NearFalloff;
	UPROPERTY() TObjectPtr<USoundAttenuation> GunFalloff;
	UPROPERTY() TObjectPtr<USoundAttenuation> VehicleFalloff;
};
