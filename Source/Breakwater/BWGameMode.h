#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "BWGameState.h"
#include "BWTypes.h"
#include "BWGameMode.generated.h"

class ABWAirstrike;
class ABWBotController;
class ABWCharacter;
class ABWDrone;
class ABWFire;
class ABWGrenade;
class ABWPlayerController;
class ABWPoint;
class ABWQuad;
class ABWSmoke;
class ABWStory;
class ABWTarget;
class ABWYard;

/**
 * Runs a match. Free-for-all: most kills wins. Team deathmatch: two sides share a score and can't hurt their own.
 * Either way the dead come back after a short wait.
 *
 * In a match between friends this only exists on the host's PC. What everybody needs to know goes through ABWGameState.
 */
UCLASS()
class BREAKWATER_API ABWGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ABWGameMode();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void RestartPlayer(AController* NewPlayer) override {}		// spawning is ours, see SpawnFighter
	virtual void Logout(AController* Exiting) override;

	/** Friends can join, or have. */
	bool IsOnline() const { return GetNetMode() != NM_Standalone; }
	/** Somebody has arrived and said who they are. Drops them into the match, if there is one. */
	void Admit(ABWPlayerController* Player);
	/** A body has gone for good. */
	void ForgetBody(ABWCharacter* Body) { Fighters.Remove(Body); }

	void StartMatch(const FBWMatchOptions& InOptions);
	void ReturnToMenu();

	EBWMatchPhase GetPhase() const { return Phase; }
	bool IsPlaying() const { return Phase == EBWMatchPhase::Playing; }
	float GetTimeRemaining() const;
	float GetCountdown() const;
	const FBWMatchOptions& GetOptions() const { return Options; }
	bool IsStory() const { return Options.Mode == EBWMode::Story; }
	/** Two sides, in other words: true in the story as well. */
	bool IsTeamGame() const { return Options.Mode == EBWMode::TeamDeathmatch || Options.Mode == EBWMode::Story || Options.Mode == EBWMode::Domination; }
	bool IsDomination() const { return Options.Mode == EBWMode::Domination; }
	bool IsGunGame() const { return Options.Mode == EBWMode::GunGame; }
	bool IsRange() const { return Options.Mode == EBWMode::Range; }
	/** What the mode counts for one player: kills, or guns in a gun game. */
	int32 ScoreOf(const ABWPlayerState* Who) const { return !Who ? 0 : IsGunGame() ? Who->Rung : Who->Kills; }
	/** The mission being played, if any. */
	ABWStory* GetStory() const { return IsStory() ? Story.Get() : nullptr; }
	int32 GetTeamScore(int32 Team) const { return Team == BWTeam::Home || Team == BWTeam::Away ? TeamScores[Team] : 0; }
	/** 1 they won, 0 a draw, -1 they lost. */
	int32 ResultFor(const ABWPlayerState* Who) const;
	const TArray<TObjectPtr<ABWCharacter>>& GetFighters() const { return Fighters; }
	const TArray<TObjectPtr<ABWQuad>>& GetQuads() const { return Quads; }
	/** Every grenade that has left a hand and not gone off yet. */
	const TArray<TObjectPtr<ABWGrenade>>& GetGrenades() const { return Grenades; }
	/** Patches of burning petrol. */
	const TArray<TObjectPtr<ABWFire>>& GetFires() const { return Fires; }
	const TArray<TObjectPtr<ABWDrone>>& GetDrones() const { return Drones; }
	/** A, B and C, in a game of domination. */
	const TArray<TObjectPtr<ABWPoint>>& GetPoints() const { return Points; }
	/** Is there enough smoke between these two places to hide one from the other? */
	bool IsSmokeBetween(const FVector& From, const FVector& To) const;
	/** 0 to 1: how deep in smoke this place is. */
	float GetSmokeAt(const FVector& Eye) const;

	// ---- Killstreak rewards
	bool HasRewards() const { return Options.bRewards && !IsStory() && !IsGunGame() && !IsRange(); }
	/** Kills in one life that earn it here, or 0 if this map doesn't have it. */
	int32 CostOf(EBWReward Reward) const;
	/** Uses one up. Target only matters for an airstrike. */
	bool CallReward(AController* Who, EBWReward Reward, const FVector& Target);
	/** Seconds left of a UAV that works for this person, or 0. */
	float GetUavTime(const ABWPlayerState* For) const;
	/** An airstrike on its way, if there is one. */
	const ABWAirstrike* GetStrike() const { return Strike.Get(); }

	// ---- For the story, which decides for itself who turns up and where
	ABWBotController* AddFighter(int32 Team, const FString& Name, const FVector& Floor, float Yaw, EBWDifficulty Skill, float Toughness);
	void PutPlayer(const FVector& Floor, float Yaw);
	void DropBot(ABWBotController* Bot);
	void ClearFighters();
	void CompleteStory();

	// ---- Reports from characters
	void ReportHit(ABWCharacter* Shooter, ABWCharacter* Victim, bool bKilled, bool bHeadshot);
	void ReportKill(ABWCharacter* Killer, ABWCharacter* Victim, bool bHeadshot, EBWCause Cause);
	void ReportNoise(ABWCharacter* Source, const FVector& Location, float Radius);
	void GrenadeOut(ABWGrenade* Grenade, bool bLive);
	void FireOut(ABWFire* Fire, bool bLive);
	void SmokeOut(ABWSmoke* Smoke, bool bLive);
	void DroneOut(ABWDrone* Drone, bool bLive);
	void ReportPointTaken(ABWPoint* Point);
	void ReportPointLost(ABWPoint* Point, int32 By);
	/** Somebody has been blinded or stunned. */
	void ReportDazed(ABWCharacter* Victim, ABWCharacter* By);
	void ReportBulletPath(ABWCharacter* Shooter, const FVector& From, const FVector& To);

private:
	struct FPendingSpawn
	{
		TWeakObjectPtr<AController> Who;
		float Time = 0.f;
	};

	void SetPhase(EBWMatchPhase NewPhase, float Duration);
	/** Tells everybody how things stand. */
	void Publish();
	/** Every person taking part, the host first. */
	TArray<ABWPlayerController*> People() const;
	void Enrol(ABWPlayerController* Player);
	/** Adds bots or takes them away until each side is full. */
	void FitBots(bool bSpawn);
	ABWBotController* AddBot(int32 Team);
	void FinishMatch();
	void SpawnQuads();
	void SpawnFighter(AController* Who);
	ABWCharacter* SpawnFighterAt(AController* Who, const FTransform& Spot, EBWDifficulty Skill);
	FTransform ChooseSpawn(const AController* Who);
	void SetPoints();
	void SetTargets();
	void ClearPoints();
	void Arm(ABWCharacter* Fighter, const ABWPlayerState* Who, bool bInstant);
	void Earn(AController* Who, ABWPlayerState* State);
	void TickRewards();
	void TickPoints();

	struct FSweep
	{
		TWeakObjectPtr<AController> Owner;
		int32 Team = BWTeam::None;
		float Until = 0.f;
	};

	UPROPERTY() FBWMatchOptions Options;
	UPROPERTY() TArray<TObjectPtr<ABWCharacter>> Fighters;
	UPROPERTY() TArray<TObjectPtr<AController>> Bots;
	UPROPERTY() TObjectPtr<ABWYard> Yard;
	UPROPERTY() TObjectPtr<ABWStory> Story;
	UPROPERTY() TArray<TObjectPtr<ABWQuad>> Quads;
	UPROPERTY() TArray<TObjectPtr<ABWGrenade>> Grenades;
	UPROPERTY() TArray<TObjectPtr<ABWFire>> Fires;
	UPROPERTY() TArray<TObjectPtr<ABWSmoke>> Smokes;
	UPROPERTY() TArray<TObjectPtr<ABWDrone>> Drones;
	UPROPERTY() TArray<TObjectPtr<ABWPoint>> Points;
	UPROPERTY() TArray<TObjectPtr<ABWTarget>> Plates;
	TWeakObjectPtr<ABWAirstrike> Strike;
	TArray<FSweep> Sweeps;
	float NextSweep = 0.f;
	float NextTally = 0.f;

	TArray<FPendingSpawn> Pending;
	TArray<float> SpawnLastUsed;
	EBWMatchPhase Phase = EBWMatchPhase::Menu;
	float PhaseEndTime = 0.f;
	int32 TeamScores[2] = {};
	TArray<FString> Names;			// shuffled at the start of each match
	int32 NextName = 0;
	bool bSwapSides = false;
};
