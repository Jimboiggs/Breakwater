#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "BWCharacter.h"
#include "BWTypes.h"
#include "BWBotController.generated.h"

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
	void OnNoise(ABWCharacter* Source, const FVector& Location);
	void OnShotBy(ABWCharacter* Attacker);
	/** Blinded or stunned. */
	void OnDazed(ABWCharacter* By);
	ABWCharacter* GetTarget() const { return Target.Get(); }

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
		Hunt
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

	UPROPERTY() TObjectPtr<ABWCharacter> Body;
	TWeakObjectPtr<ABWCharacter> Target;
	TArray<FSighting> Memory;
	EBWDifficulty Difficulty = EBWDifficulty::Regular;
	EPlan Plan = EPlan::Roam;
	EDuty Duty = EDuty::Free;
	FVector Post = FVector::ZeroVector;
	float PostRadius = 500.f;

	TArray<FVector> Path;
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
