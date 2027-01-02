#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "BWGameState.h"
#include "BWTypes.h"
#include "BWGameMode.generated.h"

class ABWAirstrike;
class ABWBomb;
class ABWBotController;
class ABWCharacter;
class ABWDrone;
class ABWFire;
class ABWGrenade;
class ABWPlayerController;
class ABWPoint;
class ABWQuad;
class ABWRing;
class ABWSmoke;
class ABWStory;
class ABWTarget;
class ABWYard;

enum class EBWBombStage : uint8;

/**
 * Runs a match: who is in it, who comes back and when, and who has won. The rules of the modes with rounds, waves or a zone
 * that moves are in BWGameModeRounds.cpp.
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
	bool IsTeamGame() const { return Options.IsTeamGame(); }
	bool Is(EBWMode Which) const { return Options.Mode == Which; }
	const FBWRound& GetRound() const { return Round; }
	ABWBomb* GetBomb() const { return Match().GetBomb(); }
	/** Would this person go down instead of dying? */
	bool GoesDown(const ABWCharacter* Victim) const;
	bool IsDomination() const { return Options.Mode == EBWMode::Domination; }
	bool IsGunGame() const { return Options.Mode == EBWMode::GunGame; }
	bool IsRange() const { return Options.Mode == EBWMode::Range; }
	/** On the way in, or about to be. */
	bool IsArriving() const;
	/** What the mode counts for one player: kills, or guns in a gun game. */
	int32 ScoreOf(const ABWPlayerState* Who) const { return !Who ? 0 : IsGunGame() ? Who->Rung : Who->Kills; }
	/** The mission being played, if any. */
	ABWStory* GetStory() const { return IsStory() ? Story.Get() : nullptr; }
	int32 GetTeamScore(int32 Team) const { return Team == BWTeam::Home || Team == BWTeam::Away ? TeamScores[Team] : 0; }
	/** 1 they won, 0 a draw, -1 they lost. */
	int32 ResultFor(const ABWPlayerState* Who) const;
	const TArray<TObjectPtr<ABWCharacter>>& GetFighters() const { return Fighters; }
	/** The same things that ABWGameState keeps for everybody. */
	const TArray<TObjectPtr<ABWQuad>>& GetQuads() const { return Match().GetQuads(); }
	const TArray<TObjectPtr<ABWGrenade>>& GetGrenades() const { return Match().GetGrenades(); }
	const TArray<TObjectPtr<ABWFire>>& GetFires() const { return Match().GetFires(); }
	const TArray<TObjectPtr<ABWDrone>>& GetDrones() const { return Match().GetDrones(); }
	const TArray<TObjectPtr<ABWPoint>>& GetPoints() const { return Match().GetPoints(); }
	const ABWAirstrike* GetStrike() const { return Match().GetStrike(); }
	const ABWRing* GetRing() const { return Match().GetRing(); }
	bool IsSmokeBetween(const FVector& From, const FVector& To) const { return Match().IsSmokeBetween(From, To); }

	// ---- Killstreak rewards
	bool HasRewards() const { return Options.HasRewards(); }
	int32 CostOf(EBWReward Reward) const { return Match().CostOf(Reward); }
	/** Uses one up. Target only matters for an airstrike. */
	bool CallReward(AController* Who, EBWReward Reward, const FVector& Target);
	/** Seconds left of a UAV that works for this person, or 0. */
	float GetUavTime(const ABWPlayerState* For) const;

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
	void ReportPointTaken(ABWPoint* Point);
	void ReportPointLost(ABWPoint* Point, int32 By);
	void ReportDown(ABWCharacter* Victim, ABWCharacter* By);
	void ReportHelped(ABWCharacter* Who, ABWCharacter* By);
	void ReportBomb(EBWBombStage Stage, ABWCharacter* By);
	/** Somebody has pointed at a place, or at an enemy. */
	void ReportPing(ABWPlayerController* By, const FVector& At, ABWCharacter* Who);
	/** They have seen all they want to of how they died. */
	void ReportReady(AController* Who);
	/** Somebody has been blinded or stunned. */
	void ReportDazed(ABWCharacter* Victim, ABWCharacter* By);
	void ReportBulletPath(ABWCharacter* Shooter, const FVector& From, const FVector& To);

private:
	struct FPendingSpawn
	{
		TWeakObjectPtr<AController> Who;
		float Time = 0.f;			// not before this
		float Latest = 0.f;			// and no later than this, even if they are still watching how it happened
	};

	const ABWGameState& Match() const;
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
	/** Puts the map back as it was, and takes everybody off it. */
	void ClearField();
	/** The three marked places, or the best this map can do. */
	TArray<FVector> FindPlaces() const;
	void Arm(ABWCharacter* Fighter, const ABWPlayerState* Who, bool bInstant);
	void Earn(AController* Who, ABWPlayerState* State);
	void TickRewards();
	void TickPoints();
	/** Seconds until somebody who has just died is back, or -1 for not until the mode says so. */
	float ReturnTime(const AController* Who) const;
	void TellAll(int32 Team, const FString& Line, const FString& Sub, EBWTone Tone, EBWCue Cue = EBWCue::None);

	// ---- Hardpoint
	void SetZones();
	void MoveZone();
	void TickZone();
	// ---- Infected
	void TickInfected();
	void Turn(AController* Who);
	void CountInfected();
	// ---- Search and destroy
	void StartRound();
	void EndRound(int32 Winner, const TCHAR* Why);
	void CheckRound();
	void TickSearch();
	// ---- Survival
	void BeginWave();
	void EndWave();
	void SendOne();
	void TickSurvival();
	void CheckStanding();
	// ---- Battle royale
	void StartRoyale();
	/** Into the plane, or only to watch if it has gone. */
	void Board(AController* Who);
	void TickRoyale();
	/** Somebody is out of it. */
	void Retire(ABWCharacter* Body, ABWPlayerState* State);
	void CheckLast();
	/** Out of the water, or back from wherever they fell to. */
	void Rescue(ABWCharacter* Who);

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
	UPROPERTY() TArray<TObjectPtr<ABWTarget>> Plates;
	TArray<FSweep> Sweeps;
	FBWRound Round;
	TArray<FVector> Zones;
	int32 ZoneAt = 0;
	float NextStep = 0.f;			// the next thing the mode has to do: score, move, turn somebody, start a round
	float NextArrival = 0.f;
	int32 ToCome = 0;				// survival: of this wave, not here yet
	int32 Special = 0;				// and how many of those are heavies
	bool bTurning = false;			// infected: it has started
	float NextSweep = 0.f;
	float NextTally = 0.f;
	int32 RingSaid = 0;				// battle royale: what everybody has been told about the ring so far
	TMap<TWeakObjectPtr<ABWCharacter>, float> Rescued;

	TArray<FPendingSpawn> Pending;
	TArray<float> SpawnLastUsed;
	EBWMatchPhase Phase = EBWMatchPhase::Menu;
	float PhaseEndTime = 0.f;
	int32 TeamScores[2] = {};
	TArray<FString> Names;			// shuffled at the start of each match
	int32 NextName = 0;
	bool bSwapSides = false;
};
