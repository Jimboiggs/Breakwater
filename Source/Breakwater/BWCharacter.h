#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "GameFramework/Character.h"
#include "BWEffects.h"
#include "BWClimb.h"
#include "BWTrail.h"
#include "BWTypes.h"
#include "BWCharacter.generated.h"

class ABWExplosive;
class ABWGrenade;
class ABWLoot;
class ABWQuad;
class ABWTarget;
struct FBWRidePose;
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

/** What somebody is up to, for the PCs that only watch them. */
namespace BWDoing
{
	static constexpr uint32 Crouch = 1;
	static constexpr uint32 Sprint = 2;
	static constexpr uint32 Slide = 4;
	static constexpr uint32 Aim = 8;
	static constexpr uint32 Climb = 16;
	static constexpr uint32 Melee = 32;
	static constexpr uint32 Reload = 64;
	static constexpr uint32 ReloadEmpty = 128;
	static constexpr uint32 Air = 256;
	static constexpr uint32 Hold = 512;			// something in the hand, waiting to be thrown
	static constexpr uint32 Toss = 1024;		// the throw itself
	static constexpr uint32 Jab = 2048;			// a stim going in
	static constexpr uint32 Hand = Hold | Toss | Jab;
	static constexpr uint32 Aboard = 4096;		// not out of the plane yet
	static constexpr uint32 Dive = 8192;
	static constexpr uint32 Chute = 16384;
}

/** The way down into a battle royale. */
enum class EBWDrop : uint8
{
	None,			// feet on the ground
	Aboard,			// still in the plane
	Dive,
	Chute
};

/** Where a body is and what it is doing, as sent from the PC that moves it to all the others about thirty times a second. */
USTRUCT()
struct FBWPose
{
	GENERATED_BODY()

	UPROPERTY() float Time = 0.f;		// on the sender's clock
	UPROPERTY() FVector_NetQuantize10 Feet = FVector::ZeroVector;
	UPROPERTY() FVector_NetQuantize Velocity = FVector::ZeroVector;
	UPROPERTY() uint16 Yaw = 0;
	UPROPERTY() uint16 Pitch = 0;
	UPROPERTY() uint16 Doing = 0;		// BWDoing
	UPROPERTY() EBWWeapon Weapon = EBWWeapon::Carbine;
	UPROPERTY() EBWGear Hand = EBWGear::Frag;		// what is being thrown, if anything is
};

/** How somebody died, so that every PC can drop the body the same way. */
USTRUCT()
struct FBWDeath
{
	GENERATED_BODY()

	UPROPERTY() bool bDead = false;
	UPROPERTY() EBWCause Cause = EBWCause::Bullet;
	UPROPERTY() FName Bone;
	UPROPERTY() FVector_NetQuantizeNormal Way = FVector::ZeroVector;
};

/** Standing still with a button held: what it is for, and since when by the host's clock. */
USTRUCT()
struct FBWUsing
{
	GENERATED_BODY()

	UPROPERTY() EBWUse What = EBWUse::None;
	UPROPERTY() TObjectPtr<ABWCharacter> Whom = nullptr;
	UPROPERTY() float Since = 0.f;
};

/**
 * Shared by the player and the bots: health, movement, the gun and dying.
 *
 * Between friends' PCs: the host moves the bots and decides who is hurt and who is dead. Each player's own PC moves that
 * player and decides what their shots hit, then tells the host. On every other PC the body is a puppet, which only copies.
 */
UCLASS(Abstract)
class BREAKWATER_API ABWCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	ABWCharacter(const FObjectInitializer& ObjectInitializer);

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual FVector GetVelocity() const override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void PreReplication(IRepChangedPropertyTracker& ChangedPropertyTracker) override;

	// ---- Whose is it?
	/** Moved by a different PC. */
	bool IsPuppet() const;
	/** Only here to act out something that has already happened, see ABWReplay. */
	bool IsStandIn() const { return bStandIn; }
	/** The one you play, on this PC. */
	bool IsMine() const;
	/** True while the host deals with a hit that whoever fired it has already seen land. */
	bool KnowsAlready() const { return bKnowsAlready; }
	/** Hands out what somebody picked in their menu. Call it on the host. */
	void Kit(EBWGear Lethal, EBWGear Tactical);
	/** Hurts them if this is the host, and asks the host to if it isn't. */
	void Strike(ABWCharacter* Victim, float Damage, EBWHitZone Zone, const FHitResult& Hit, const FVector& Direction, EBWCause Cause);
	/** Sends them flying, on whichever PC moves them. Call it on the host. */
	void BeKnocked(const FVector& Velocity);
	/** A sticky charge has landed on them. Call it on the host. */
	void TellStuck(ABWCharacter* By);

	// ---- What a guest asks the host for
	UFUNCTION(Server, Reliable) void ServerMount(ABWQuad* Which);
	virtual void ServerMount_Implementation(ABWQuad* Which);
	UFUNCTION(Server, Reliable) void ServerDismount(ABWQuad* Which, const FBWRidePose& Last);
	virtual void ServerDismount_Implementation(ABWQuad* Which, const FBWRidePose& Last);
	UFUNCTION(Server, Unreliable) void ServerRide(ABWQuad* Which, const FBWRidePose& New);
	virtual void ServerRide_Implementation(ABWQuad* Which, const FBWRidePose& New);
	UFUNCTION(Server, Reliable) void ServerKnock(ABWCharacter* Victim, FVector_NetQuantize Velocity);
	virtual void ServerKnock_Implementation(ABWCharacter* Victim, FVector_NetQuantize Velocity);

	// ---- State
	bool IsAlive() const { return bAlive; }
	float GetHealth() const { return Health; }
	float GetHealthFraction() const { return Health / MaxHealth; }
	bool IsSprinting() const { return bSprinting; }
	bool IsSliding() const { return bSliding; }
	bool IsCrouchedOrSliding() const { return IsCrouched() || bSliding; }
	bool IsReloading() const { return bReloading; }

	// ---- Down but not out. Only in survival, and only on the side that has to survive.
	bool IsDown() const { return bAlive && DownUntil > 0.f; }
	/** Alive and on their feet. */
	bool IsStanding() const { return bAlive && DownUntil <= 0.f; }
	/** Seconds before it is too late to help. */
	float GetTimeToHelp() const;
	/** Back on their feet. Call it on the host. */
	void PickUp(ABWCharacter* By);
	static constexpr float BleedTime = 35.f;

	// ---- Things that take a while with a button held: picking somebody up, or the bomb
	bool IsUsing() const { return bAlive && Using.What != EBWUse::None; }
	EBWUse GetUse() const { return Using.What; }
	const ABWCharacter* GetHelping() const { return Using.What == EBWUse::Revive ? Using.Whom.Get() : nullptr; }
	/** 0 to 1. */
	float GetUseAlpha() const;
	static float UseTime(EBWUse What);
	/** Would it work right now? */
	bool CanUse(EBWUse What, const ABWCharacter* Whom) const;
	/** Starts, or stops with None. The host has the last word. */
	void AskToUse(EBWUse What, ABWCharacter* Whom);
	/** Has their hands or their legs taken away from them. */
	bool IsBusy() const { return IsDown() || IsUsing() || IsDropping(); }
	bool IsThrowing() const { return ThrowStart >= 0.f; }
	/** 0 to 1 while the bolt is being worked, otherwise -1. */
	float GetCycleAlpha() const;
	bool IsProtected() const;
	float GetAimPitch() const;
	FVector GetEyeLocation() const;
	FVector GetChestLocation() const;
	float SecondsSinceShot() const;

	/** Whoever is, or was, in charge of this body. Still answers once it is dead, so that a grenade thrown just before counts. */
	AController* GetMind() const { return Mind.Get(); }
	virtual void PossessedBy(AController* NewController) override;

	// ---- Sides
	UPROPERTY(Replicated) int32 Team = BWTeam::None;
	bool IsEnemyOf(const ABWCharacter* Other) const { return Other && Other != this && (Team == BWTeam::None || Team != Other->Team); }

	// ---- Vehicles. Call these on the vehicle (Mount, Dismount); it calls back here.
	/** At the wheel, so with no hands free. */
	bool IsRiding() const { return Quad != nullptr && Place == 0; }
	/** Along for the ride, with a gun in your hands. */
	bool IsAboard() const { return Quad != nullptr && Place > 0; }
	/** Either of those. */
	bool IsSeated() const { return Quad != nullptr; }
	int32 GetPlace() const { return Place; }
	ABWQuad* GetQuad() const { return Quad; }
	/** How fast they are going on their own feet. */
	FVector GetWalking() const { return IsSeated() ? FVector::ZeroVector : GetVelocity(); }
	/** Place 0 is the wheel, and the rest are for passengers. */
	virtual void EnterQuad(ABWQuad* InQuad, int32 InPlace);
	virtual void LeaveQuad(const FVector& Carry);

	// ---- Coming down by parachute
	EBWDrop GetDrop() const { return Drop; }
	bool IsDropping() const { return Drop != EBWDrop::None; }
	/** Out of the door, or opens the parachute, whichever comes next. */
	void PullCord();
	/** How far there is to fall, in cm. */
	float GetFall() const { return Fall; }
	/** Starts this life in the plane. Set it before FinishSpawning. */
	UPROPERTY(Replicated) bool bDropsIn = false;
	/** Somewhere dry, after landing in the water or off the map. Call it on the host. */
	void PutAt(const FVector& Floor);
	static constexpr float OpensAt = 9000.f;		// by itself, if you leave it that late

	// ---- What you have found, in a battle royale
	/** Down to a pistol. Call it on the host. */
	void Strip();
	bool Has(EBWWeapon Gun) const { return (Arsenal & (1u << (uint32)Gun)) != 0; }
	/** False wherever you start with the guns you picked. */
	bool HasFoundGuns() const { return Arsenal != 0; }
	/** Every gun you have, the pistol last. */
	TArray<EBWWeapon> GetGuns() const;
	float GetArmour() const { return Armour; }
	static constexpr float PlateStops = 50.f;
	static constexpr float MostArmour = 150.f;
	/** Is there any use for it? */
	bool Wants(const ABWLoot& What) const;
	/** Takes it, if nobody else has. Call it on the PC that moves this body. */
	void AskFor(ABWLoot* What);
	/** Straight to the health, whatever you are wearing. Call it on the host. */
	void Sear(float Amount, EBWCause Cause, const FVector& From);
	/** Leaves whatever was found where the body lies. Call it on the host. */
	void Spill();

	// ---- Movement
	void SetWantsSprint(bool bWants) { bWantsSprint = bWants; }
	bool WantsSprint() const { return bWantsSprint; }
	void PressCrouch();
	/** Climbs over what is in front if it can be climbed, and hops if not. */
	void PressJump();
	/** Over a wall, up on to a crate or through a window. Way is roughly where to; false if there is nothing to climb there. */
	bool TryClimb(const FVector& Way);
	bool IsClimbing() const { return ClimbStart >= 0.f; }
	/** 0 to 1 through a climb. */
	float GetClimbAlpha() const { return IsClimbing() ? FMath::Clamp((Clock() - ClimbStart) / Climb.Seconds(), 0.f, 1.f) : 0.f; }
	/** How far the head has to come down to fit, in cm. */
	float GetClimbTuck() const;

	// ---- Up close
	/** A blow with the butt of the gun. */
	void PressMelee();
	bool IsMeleeing() const { return Clock() - MeleeStart < MeleeTime; }
	/** Seconds since the last blow started. */
	float GetMeleeClock() const { return Clock() - MeleeStart; }
	static constexpr float MeleeTime = 0.62f;
	static constexpr float MeleeLands = 0.15f;
	static constexpr float MeleeReach = 175.f;

	// ---- Gun
	void EquipWeapon(EBWWeapon InWeapon, bool bInstant = false);
	EBWWeapon GetWeapon() const { return Weapon; }
	const FBWWeaponSpec& GetSpec() const { return FBWData::Weapon(Weapon); }
	void SetTrigger(bool bHeld);
	/** Puts one gun in your hands with a full magazine. Bare means it has no rounds and never will: use the other end of it. */
	void Rearm(EBWWeapon InWeapon, bool bInBare, bool bInstant);
	/** Nothing to shoot with: an empty gun, or a knife. */
	bool IsBare() const { return bBare || GetSpec().bBlade; }
	void EmptyPockets() { GearLeft[0] = GearLeft[1] = 0; }
	/** Full pockets and full magazines for every gun. Call it on the host. */
	void Refill();
	/** Only this in their pockets. Call it on the host. */
	void Pocket(EBWGear Lethal, int32 Number);
	/** One of your own knives, picked up again. Call it on the host. */
	void TakeBack();
	void SetAiming(bool bAim) { bWantsAim = bAim; }
	bool IsAiming() const { return bWantsAim && !GetSpec().bBlade && !bSprinting && !IsClimbing() && !IsMeleeing() && !bReloading && !IsEquipping() && !IsThrowing() && GetCycleAlpha() < 0.f; }
	bool IsEquipping() const;
	void StartReload();
	int32 GetAmmo() const { return Ammo[(int32)Weapon]; }
	/** False for an empty rocket launcher, until the next rocket is out of the bag. */
	bool ShowsMagazine() const { return GetSpec().RocketSpeed <= 0.f || GetAmmo() > 0 || (bReloading && GetReloadAlpha() > 0.45f); }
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
	UPROPERTY(Replicated) int32 OutfitIndex = 0;

protected:
	virtual void GetShotView(FVector& OutOrigin, FRotator& OutRotation) const;
	virtual FTransform GetMuzzleTransform() const;
	virtual FTransform GetEjectTransform() const;
	virtual void OnShotFired() {}
	virtual void OnWeaponChanged() {}
	virtual void OnReloadStarted(bool bEmpty) {}
	virtual void OnMelee(bool bHit) {}
	virtual void OnPlateHit(float Damage, float Range, bool bHead, bool bDown) {}
	virtual void OnThrowStarted() {}
	virtual void OnThrowEnded() {}
	virtual void OnBlinded(float Seconds) {}
	virtual void OnStunned(float Seconds) {}
	virtual void OnStimmed() {}
	virtual void OnHealthChanged(float Delta, const FVector& From) {}
	virtual void OnDied(ABWCharacter* Killer) {}
	virtual void OnDowned(bool bDown) {}
	virtual void OnDrop(EBWDrop Before) {}
	virtual bool HasInfiniteReserve() const { return false; }
	virtual void Landed(const FHitResult& Hit) override;

	/** In BWCharacterDrop.cpp, with everything else about the way down. */
	void UpdateDrop(float DeltaSeconds);
	/** The body and the canopy, on every PC. */
	void DressDrop(float DeltaSeconds);
	void SetDrop(EBWDrop New);
	/** Tips the body over: 0 is upright and 90 is face down. */
	void Lean(float Degrees);
	void Receive(EBWLoot Kind, int32 Which, uint32 NowHas, bool bNew);
	void UpdateMovement(float DeltaSeconds);
	void UpdateWeapon(float DeltaSeconds);
	void UpdateFootsteps(float DeltaSeconds);
	void StopSlide();
	void UpdateClimb();
	void UpdateMelee();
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
	void GoDown(ABWCharacter* By);
	/** What going down, or getting up again, does to whoever is moving this body. */
	void ShowDown();
	void ShowUse();
	void TickHelp(float DeltaSeconds);
	void FireRocket(const FVector& From, const FVector& Way);
	/** The body goes limp. Runs on every PC. */
	void Collapse(FName HitBone, const FVector& Direction, EBWCause Cause);
	UBWSoldierAnim* GetSoldierAnim() const;

	friend class ABWReplay;
	bool bStandIn = false;
	void MakeNoise(float Radius);

	// ---- Between PCs
	FBWPose MakePose() const;
	void TakePose(const FBWPose& New);
	/** Copies whoever is really moving this body, a moment behind. */
	void FollowTrail();
	void SendPose();
	/** The same for things: vehicles, drones, and anything lying about that goes off when it is shot. */
	void Scorch(AActor* Thing, float Amount);
	void Burn(AActor* Thing, float Amount);
	/** Works the throwing arm of somebody on another PC. */
	void MimeThrow();
	/** Where the arm should be by now, 0 to 1. */
	float FindThrowPhase() const;
	/** Flash, smoke, brass and noise at the gun's end of a shot. */
	void ShowMuzzle();
	/** Somebody else's shot, as seen from here. */
	void ShowShot(EBWWeapon Gun, const TArray<FVector_NetQuantize>& Ends);
	void CueReload();

	UFUNCTION(Server, Unreliable) void ServerPose(const FBWPose& New);
	virtual void ServerPose_Implementation(const FBWPose& New);
	UFUNCTION(Server, Unreliable) void ServerShot(EBWWeapon Gun, const TArray<FVector_NetQuantize>& Ends);
	virtual void ServerShot_Implementation(EBWWeapon Gun, const TArray<FVector_NetQuantize>& Ends);
	UFUNCTION(NetMulticast, Unreliable) void MulticastShot(EBWWeapon Gun, const TArray<FVector_NetQuantize>& Ends);
	virtual void MulticastShot_Implementation(EBWWeapon Gun, const TArray<FVector_NetQuantize>& Ends);
	UFUNCTION(Server, Reliable) void ServerStrike(ABWCharacter* Victim, float Damage, EBWHitZone Zone, FName Bone, FVector_NetQuantize At, FVector_NetQuantizeNormal Direction, EBWCause Cause, EBWWeapon Gun);
	virtual void ServerStrike_Implementation(ABWCharacter* Victim, float Damage, EBWHitZone Zone, FName Bone, FVector_NetQuantize At, FVector_NetQuantizeNormal Direction, EBWCause Cause, EBWWeapon Gun);
	UFUNCTION(Server, Reliable) void ServerScorch(AActor* Thing, float Amount);
	virtual void ServerScorch_Implementation(AActor* Thing, float Amount);
	UFUNCTION(Server, Reliable) void ServerPlate(ABWTarget* Plate, float Damage);
	virtual void ServerPlate_Implementation(ABWTarget* Plate, float Damage);
	UFUNCTION(Server, Reliable) void ServerThrow(EBWGear Kind, FVector_NetQuantize10 From, FRotator Turn, FVector_NetQuantize Velocity, float Fuse, uint8 Token);
	virtual void ServerThrow_Implementation(EBWGear Kind, FVector_NetQuantize10 From, FRotator Turn, FVector_NetQuantize Velocity, float Fuse, uint8 Token);
	UFUNCTION(Server, Reliable) void ServerStim();
	virtual void ServerStim_Implementation();
	UFUNCTION(Client, Reliable) void ClientDaze(bool bStun, float Seconds);
	virtual void ClientDaze_Implementation(bool bStun, float Seconds);
	UFUNCTION(Client, Reliable) void ClientStuck();
	virtual void ClientStuck_Implementation();
	UFUNCTION(Client, Reliable) void ClientKnocked(FVector_NetQuantize Velocity);
	virtual void ClientKnocked_Implementation(FVector_NetQuantize Velocity);
	/** Your own guns and equipment, please. */
	UFUNCTION(Client, Reliable) void ClientKit();
	virtual void ClientKit_Implementation();
	UFUNCTION(Client, Reliable) void ClientRearm(EBWWeapon InWeapon, bool bInBare, bool bInstant);
	virtual void ClientRearm_Implementation(EBWWeapon InWeapon, bool bInBare, bool bInstant);
	UFUNCTION(Client, Reliable) void ClientStock(bool bRefill, EBWGear Lethal, int32 Number);
	virtual void ClientStock_Implementation(bool bRefill, EBWGear Lethal, int32 Number);
	UFUNCTION(Client, Reliable) void ClientStrip();
	virtual void ClientStrip_Implementation();
	UFUNCTION(Client, Reliable) void ClientPutAt(FVector_NetQuantize Floor);
	virtual void ClientPutAt_Implementation(FVector_NetQuantize Floor);
	UFUNCTION(Server, Reliable) void ServerAskFor(ABWLoot* What);
	virtual void ServerAskFor_Implementation(ABWLoot* What);
	UFUNCTION(Client, Reliable) void ClientReceive(EBWLoot Kind, uint8 Which, uint32 NowHas, bool bNew);
	virtual void ClientReceive_Implementation(EBWLoot Kind, uint8 Which, uint32 NowHas, bool bNew);
	UFUNCTION(Server, Reliable) void ServerUse(EBWUse What, ABWCharacter* Whom);
	virtual void ServerUse_Implementation(EBWUse What, ABWCharacter* Whom);
	UFUNCTION(Server, Reliable) void ServerRocket(FVector_NetQuantize10 From, FVector_NetQuantizeNormal Way);
	virtual void ServerRocket_Implementation(FVector_NetQuantize10 From, FVector_NetQuantizeNormal Way);
	UFUNCTION(NetMulticast, Reliable) void MulticastRocket(FVector_NetQuantize10 From, FVector_NetQuantizeNormal Way);
	virtual void MulticastRocket_Implementation(FVector_NetQuantize10 From, FVector_NetQuantizeNormal Way);
	UFUNCTION(Client, Reliable) void ClientHurt(float Damage, FVector_NetQuantize From);
	virtual void ClientHurt_Implementation(float Damage, FVector_NetQuantize From);
	UFUNCTION() void OnRep_Pose();
	UFUNCTION() void OnRep_Health(float Before);
	UFUNCTION() void OnRep_Death();
	UFUNCTION() void OnRep_Down() { ShowDown(); }
	UFUNCTION() void OnRep_Using() { ShowUse(); }

	UPROPERTY(ReplicatedUsing = OnRep_Pose) FBWPose LatestPose;
	UPROPERTY(ReplicatedUsing = OnRep_Death) FBWDeath Death;
	FBWTrail Trail;
	uint32 Shown = 0;				// what the puppet was doing last frame
	float ShownPitch = 0.f;
	float NextPose = 0.f;
	bool bKnowsAlready = false;
	bool bKitted = false;			// a guest's: the host has said what this life starts with

	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> GunMesh;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> MagMesh;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> ActionMesh;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> HandGrenade;
	UPROPERTY() TObjectPtr<const UBWAssets> Assets;
	UPROPERTY() TObjectPtr<ABWQuad> Quad;
	int32 Place = 0;

	EBWDrop Drop = EBWDrop::None;
	float Fall = 0.f;
	float Leaning = 0.f;
	float Hanging = 0.f;			// seconds without getting any lower
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Canopy;		// while it is open
	UPROPERTY(Replicated) uint32 Arsenal = 0;					// a bit for each gun
	UPROPERTY(Replicated) float Armour = 0.f;

	static constexpr float MaxHealth = 100.f;
	static constexpr float RegenDelay = 4.5f;
	static constexpr float RegenRate = 45.f;
	static constexpr float WalkSpeed = 455.f;
	static constexpr float SprintSpeed = 620.f;
	static constexpr float AimSpeed = 270.f;
	static constexpr float CrouchSpeed = 240.f;

	UPROPERTY(ReplicatedUsing = OnRep_Health) float Health = MaxHealth;
	UPROPERTY(ReplicatedUsing = OnRep_Down) float DownUntil = 0.f;		// when it is too late, by the host's clock, or 0
	UPROPERTY(ReplicatedUsing = OnRep_Using) FBWUsing Using;
	EBWWeapon StoodWith = EBWWeapon::Carbine;		// back in hand once they are up
	bool bShownDown = false;
	bool bKnelt = false;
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
	FBWClimb Climb;
	FVector ClimbFrom = FVector::ZeroVector;		// where the feet were
	FVector ClimbWay = FVector::ForwardVector;
	float ClimbStart = -1.f;
	float FloorBelow = 0.f;							// height of the last ground stood on, so a jump doesn't add to your reach
	float MeleeStart = -100.f;
	bool bMeleeLanded = true;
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
	uint8 Throws = 0;				// so far, on the PC that throws them
	bool bBare = false;
	TWeakObjectPtr<AController> Mind;
	FVector PlannedThrow = FVector::ZeroVector;		// zero means along the view
	TWeakObjectPtr<ABWCharacter> LastAttacker;
};
