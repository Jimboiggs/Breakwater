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
	UPROPERTY() TObjectPtr<UStaticMesh> Action;			// slide or bolt, if it has one
	UPROPERTY() TObjectPtr<UAnimSequence> ArmsIdle;
	UPROPERTY() TObjectPtr<UAnimSequence> ArmsReload;
	UPROPERTY() TObjectPtr<UAnimSequence> ArmsReloadEmpty;
	UPROPERTY() TObjectPtr<UAnimSequence> ArmsThrow;
	UPROPERTY() TObjectPtr<UAnimSequence> ArmsCycle;
	UPROPERTY() TObjectPtr<UAnimSequence> Idle;
	UPROPERTY() TObjectPtr<UAnimSequence> Walk;
	UPROPERTY() TObjectPtr<UAnimSequence> Run;
	UPROPERTY() TObjectPtr<UAnimSequence> Sprint;
	UPROPERTY() TObjectPtr<UAnimSequence> Crouch;
	UPROPERTY() TObjectPtr<UAnimSequence> Reload;
	UPROPERTY() TObjectPtr<UAnimSequence> Throw;
	UPROPERTY() TArray<TObjectPtr<USoundWave>> Fire;
	UPROPERTY() TObjectPtr<USoundWave> FireDistant;
	FVector Muzzle = FVector(61.f, 0.f, 6.2f);
	FVector Eject = FVector(10.9f, 2.f, 6.2f);
};

/** Everything that belongs to one kind of vehicle you can drive. */
USTRUCT()
struct FBWRideAssets
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<UStaticMesh> Body;
	UPROPERTY() TObjectPtr<UStaticMesh> Bars;
	UPROPERTY() TObjectPtr<UStaticMesh> WheelFront;
	UPROPERTY() TObjectPtr<UStaticMesh> WheelBack;
	UPROPERTY() TObjectPtr<UAnimSequence> Pose;
	UPROPERTY() TArray<TObjectPtr<UMaterialInterface>> Paints;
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

	const FBWRideAssets& Ride(EBWRide Kind) const { return Rides[FMath::Clamp((int32)Kind, 0, Rides.Num() - 1)]; }

	/** 3D sound at a point. Handles pitch variation and falloff. */
	void PlayAt(const UObject* WorldContext, USoundWave* Sound, const FVector& Location, float Volume = 1.f, float Pitch = 1.f, bool bLoud = false) const;
	void Play2D(const UObject* WorldContext, USoundWave* Sound, float Volume = 1.f, float Pitch = 1.f) const;
	USoundAttenuation* GetVehicleFalloff() const { return VehicleFalloff; }
	/** For what can be heard a hundred metres off. */
	USoundAttenuation* GetLoudFalloff() const { return GunFalloff; }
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

	UPROPERTY() TArray<FBWRideAssets> Rides;
	UPROPERTY() TObjectPtr<USoundWave> QuadEngine;
	UPROPERTY() TObjectPtr<USoundWave> QuadSkid;
	UPROPERTY() TObjectPtr<USoundWave> QuadStart;
	UPROPERTY() TObjectPtr<USoundWave> QuadHit;

	const TObjectPtr<UStaticMesh>& GearMesh(EBWGear Kind) const { return Gear[FMath::Clamp((int32)Kind, 0, Gear.Num() - 1)]; }
	UPROPERTY() TArray<TObjectPtr<UStaticMesh>> Gear;
	UPROPERTY() TObjectPtr<USoundWave> FlashBang;
	UPROPERTY() TObjectPtr<USoundWave> StunBang;
	UPROPERTY() TObjectPtr<USoundWave> Ringing;
	UPROPERTY() TObjectPtr<USoundWave> MolotovBreak;
	UPROPERTY() TObjectPtr<USoundWave> SemtexStick;
	UPROPERTY() TObjectPtr<USoundWave> ChargeBeep;
	UPROPERTY() TObjectPtr<USoundWave> MineArm;
	UPROPERTY() TObjectPtr<USoundWave> MineTrip;
	UPROPERTY() TObjectPtr<USoundWave> Stim;
	UPROPERTY() TObjectPtr<USoundWave> SmokePop;
	UPROPERTY() TObjectPtr<USoundWave> Swing;
	UPROPERTY() TArray<TObjectPtr<USoundWave>> Thud;			// a rifle butt landing
	UPROPERTY() TObjectPtr<USoundWave> JetPass;
	UPROPERTY() TObjectPtr<USoundWave> DroneLoop;
	UPROPERTY() TObjectPtr<USoundWave> UavPing;
	UPROPERTY() TObjectPtr<USoundWave> Earned;
	UPROPERTY() TObjectPtr<USoundWave> PointTaken;
	UPROPERTY() TObjectPtr<USoundWave> PointLost;
	UPROPERTY() TObjectPtr<USoundWave> TargetRing;
	UPROPERTY() TObjectPtr<UStaticMesh> FlagPole;
	UPROPERTY() TObjectPtr<UStaticMesh> FlagCloth;
	UPROPERTY() TArray<TObjectPtr<UMaterialInterface>> FlagPaints;	// nobody's, Home's, Away's
	UPROPERTY() TObjectPtr<UStaticMesh> Bomb;						// the one people plant
	// Battle royale.
	UPROPERTY() TObjectPtr<UStaticMesh> DropPlane;
	UPROPERTY() TObjectPtr<UStaticMesh> Canopy;						// a parachute, lines and all, hung from the shoulders
	UPROPERTY() TObjectPtr<UStaticMesh> RingWall;					// a tube one metre in radius and one metre high
	UPROPERTY() TObjectPtr<UStaticMesh> LootAmmo;
	UPROPERTY() TObjectPtr<UStaticMesh> LootPlate;
	UPROPERTY() TObjectPtr<UStaticMesh> LootRing;					// the glow on the floor round something worth having
	UPROPERTY() TArray<TObjectPtr<UMaterialInterface>> LootLooks;	// for guns, armour and the rest
	UPROPERTY() TObjectPtr<USoundWave> PlaneLoop;
	UPROPERTY() TObjectPtr<USoundWave> WindLoop;					// in your ears on the way down
	UPROPERTY() TObjectPtr<USoundWave> ChuteOpen;
	UPROPERTY() TObjectPtr<USoundWave> PickUp;
	UPROPERTY() TObjectPtr<USoundWave> PlateOn;
	UPROPERTY() TObjectPtr<UStaticMesh> Rocket;
	UPROPERTY() TObjectPtr<USoundWave> RocketLoop;
	UPROPERTY() TObjectPtr<USoundWave> KnifeStick;
	UPROPERTY() TObjectPtr<USoundWave> Ping;
	UPROPERTY() TObjectPtr<UStaticMesh> Jet;
	UPROPERTY() TObjectPtr<UStaticMesh> Drone;
	UPROPERTY() TArray<TObjectPtr<UStaticMesh>> Targets;			// firing range: the plate that falls and the stand it falls from
	UPROPERTY() TArray<TObjectPtr<USoundWave>> Splashes;
	UPROPERTY() TArray<TObjectPtr<USoundWave>> Radio;
	UPROPERTY() TArray<TObjectPtr<USoundWave>> Explosions;
	UPROPERTY() TArray<TObjectPtr<USoundWave>> GrenadeBounce;
	UPROPERTY() TObjectPtr<USoundWave> ExplosionFar;
	UPROPERTY() TObjectPtr<USoundWave> GrenadePin;
	UPROPERTY() TObjectPtr<USoundWave> GrenadeThrow;
	UPROPERTY() TObjectPtr<USoundWave> FireLoop;
	UPROPERTY() TObjectPtr<USoundWave> BoltBack;
	UPROPERTY() TObjectPtr<USoundWave> BoltForward;
	UPROPERTY() TObjectPtr<UMaterialInterface> BurntMaterial;

	UPROPERTY() TObjectPtr<UStaticMesh> FxQuad;
	UPROPERTY() TObjectPtr<UStaticMesh> FxTracer;
	UPROPERTY() TObjectPtr<UStaticMesh> FxCasing;
	UPROPERTY() TObjectPtr<UMaterialInterface> FlashMaterial;
	UPROPERTY() TObjectPtr<UMaterialInterface> SmokeMaterial;
	UPROPERTY() TObjectPtr<UMaterialInterface> TracerMaterial;
	UPROPERTY() TObjectPtr<UMaterialInterface> BulletHoleMaterial;
	UPROPERTY() TObjectPtr<UMaterialInterface> BoomMaterial;
	UPROPERTY() TObjectPtr<UMaterialInterface> FlameMaterial;
	UPROPERTY() TObjectPtr<UMaterialInterface> ScorchMaterial;
	UPROPERTY() TObjectPtr<UStaticMesh> FxChunk;

private:
	template <typename T> T* Load(const FString& Path);
	void LoadSet(TArray<TObjectPtr<USoundWave>>& Out, const TCHAR* Prefix, int32 Count);
	int32 Missing = 0;

	UPROPERTY() TObjectPtr<USoundAttenuation> NearFalloff;
	UPROPERTY() TObjectPtr<USoundAttenuation> GunFalloff;
	UPROPERTY() TObjectPtr<USoundAttenuation> VehicleFalloff;
};
