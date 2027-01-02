#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "BWCharacter.h"
#include "BWTypes.h"
#include "BWDriver.h"
#include "BWBotController.generated.h"

class ABWAirstrike;
class ABWLoot;
class ABWPoint;
class ABWQuad;

UCLASS()
class BREAKWATER_API ABWBotCharacter : public ABWCharacter
{
	GENERATED_BODY()

public:
	ABWBotCharacter(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}

protected:
	virtual bool HasInfiniteReserve() const override { return true; }
};

/**
 * One opponent. It only knows what it could see or hear: it has a field of view, a reaction time and aim that
 * starts off wrong and settles. It roams, investigates shots, fights, breaks off to reload or heal, and hunts
 * whoever it lost sight of.
 */
UCLASS()
class BREAKWATER_API ABWBotController : public AAIController
{
	GENERATED_BODY()

public:
	ABWBotController();

	virtual void Tick(float DeltaSeconds) override;
	virtual void UpdateControlRotation(float DeltaTime, bool bUpdatePawn = true) override {}	// we aim ourselves

	void SetSkill(EBWDifficulty InDifficulty) { Difficulty = InDifficulty; }
	// ---- What to do when there is nobody to fight. Left alone, a bot roams the whole map.
	/** Stay around one place. */
	void SetPost(const FVector& Place, float Radius)
	{
		Duty = EDuty::Guard;
		Post = Place;
		PostRadius = Radius;
	}
	/** Go and find the player. */
	void SetHunter() { Duty = EDuty::Hunt; }
	/** Stay with the player. */
	void SetFollower() { Duty = EDuty::Follow; }
	bool IsFollower() const { return Duty == EDuty::Follow; }
	/** Search and destroy: the site to attack or defend this round. */
	void SetSite(int32 InSite) { Site = InSite; }
	void OnNoise(ABWCharacter* Source, const FVector& Location);
	void OnShotBy(ABWCharacter* Attacker);
	/** Blinded or stunned. */
	void OnDazed(ABWCharacter* By);
	ABWCharacter* GetTarget() const { return Target.Get(); }
	/** A team mate has pointed somewhere. */
	void OnPing(const FVector& Place);
	/** A UAV has shown it somebody. */
	void OnTip(const FVector& Place);
	/** An airstrike has been called, by anybody. */
	void OnStrike(const ABWAirstrike* Coming);
	void OnRewardEarned();
	/** The vehicle it is walking to or driving. */
	const ABWQuad* GetMount() const { return Plan == EPlan::Ride ? Mount.Get() : nullptr; }

	int32 Outfit = 0;

protected:
	virtual void OnPossess(APawn* InPawn) override;

private:
	enum class EPlan : uint8
	{
		Roam,
		Investigate,
		Fight,
		Retreat,
		Hunt,
		Ride			// walking to a vehicle, then driving it at people
	};

	enum class EDuty : uint8
	{
		Free,
		Guard,
		Hunt,
		Follow
	};

	struct FSighting
	{
		TWeakObjectPtr<ABWCharacter> Who;
		float FirstSeen = 0.f;
		float LastSeen = -100.f;
		FVector LastPlace = FVector::ZeroVector;
		FVector LastVelocity = FVector::ZeroVector;
		bool bVisible = false;
	};

	const FBWBotSkill& Skill() const { return FBWData::Skill(Difficulty); }
	bool CanSee(const ABWCharacter* Other, bool bAlreadyTracking) const;
	bool HasLine(const FVector& From, const FVector& To) const;
	void Look();
	void ChooseTarget();
	void Think();
	void SetPlan(EPlan NewPlan);
	/** Moves according to our duty, if we have one. */
	bool DoDuty();
	void GoTo(const FVector& Place, bool bSprint);
	bool FindCover(const FVector& Threat, FVector& OutPlace) const;
	bool FindFightingSpot(const FVector& Threat, FVector& OutPlace) const;
	void Steer(float DeltaSeconds);
	void Aim(float DeltaSeconds);
	void Shoot(float DeltaSeconds);
	bool DodgeQuads(FVector& Direction);
	/** Runs from a grenade or a fire it has noticed. */
	bool FleeGrenades();
	/** Throws something at someone who is hard to get at with a gun. */
	bool TryGrenade(const FSighting& Seen);
	/** Equipment that isn't thrown at anybody: mines on the way past, a stim when it hurts. */
	bool TryQuietGear();
	/** Domination: goes to a place worth having, and stays until it is taken. */
	bool DoPoints();
	/** Search and destroy: plants it, picks it up, guards it or defuses it. */
	bool DoBomb();
	/** Survival: gets to whoever is down and picks them up. */
	bool TryHelp();
	/** Throws a knife at somebody near enough. */
	bool TryKnife(const FSighting& Seen);
	/** Whoever this one is after, or looks after. */
	const ABWCharacter* FindThem() const;
	/** Uses up whatever a run of kills has earned. */
	void TryReward();
	/** Hits whoever is close enough to hit. */
	bool TryMelee();
	// ---- Battle royale, in BWBotRoyale.cpp
	/** Out of the plane at the right moment, and down to the place it has picked. */
	void Descend();
	void PickLanding();
	/** Just landed. If that was somewhere with no way down, it is helped to the nearest place there is. */
	void Settle();
	/** Gets inside the next circle in time. True if that is what it is doing. */
	bool MindTheRing();
	/** Goes and gets something off the ground that it could use. */
	bool SeekLoot();
	bool TryRide();
	/** Hops on behind somebody on our side who has pulled up. */
	bool TryBoard();
	void ThinkAboard();
	void ThinkRide();
	void Drive(float DeltaSeconds);
	void LeaveRide(float NotBefore);

	UPROPERTY() TObjectPtr<ABWCharacter> Body;
	TWeakObjectPtr<ABWCharacter> Target;
	TArray<FSighting> Memory;
	EBWDifficulty Difficulty = EBWDifficulty::Regular;
	EPlan Plan = EPlan::Roam;
	EDuty Duty = EDuty::Free;
	FVector Post = FVector::ZeroVector;
	float PostRadius = 500.f;

	TArray<FVector> Path;
	TArray<bool> Climbs;			// which steps of the path go over something
	int32 PathIndex = 0;
	bool bPathSprint = false;
	FVector LastProgress = FVector::ZeroVector;
	float LastProgressTime = 0.f;

	float NextLook = 0.f;
	float NextThink = 0.f;
	float NextStrafe = 0.f;
	float NextCrouchChoice = 0.f;
	float PlanStarted = 0.f;
	float PauseUntil = 0.f;
	float NoticedQuad = -1.f;
	float NoticedGrenade = -1.f;
	float FleeUntil = 0.f;
	float NextGrenade = 0.f;
	float NextQuiet = 0.f;
	float NoClimbUntil = 0.f;
	float NextMelee = 0.f;
	float RewardAt = -1.f;
	float NextRide = 0.f;
	float ParkedSince = 0.f;
	float NextRoute = 0.f;
	int32 DeadEnds = 0;
	int32 Site = 0;
	bool bRamming = false;
	FBWDriver Driver;
	TWeakObjectPtr<ABWQuad> Mount;
	TWeakObjectPtr<ABWPoint> Heading;
	TWeakObjectPtr<ABWLoot> Prize;
	float PrizeSince = 0.f;
	float NextPrize = 0.f;
	float NextLeg = 0.f;
	FVector Landing = FVector::ZeroVector;
	float JumpLead = 0.f;			// how far short of it to jump
	bool bFalling = false;

	FVector2D AimOffset = FVector2D::ZeroVector;
	FVector2D AimDrift = FVector2D::ZeroVector;
	float DriftSeed = 0.f;
	float TrackTime = 0.f;
	float OnTargetTime = 0.f;
	float BurstEnd = 0.f;
	float NextBurst = 0.f;
	float NextTap = 0.f;
	FVector Curiosity = FVector::ZeroVector;
	FRotator IdleLook = FRotator::ZeroRotator;
	float NextIdleLook = 0.f;

	const FSighting* FindSighting(const ABWCharacter* Who) const { return Memory.FindByPredicate([Who](const FSighting& S) { return S.Who.Get() == Who; }); }
	FSighting& Remember(ABWCharacter* Who);
};
