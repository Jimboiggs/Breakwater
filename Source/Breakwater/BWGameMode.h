#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerState.h"
#include "BWTypes.h"
#include "BWGameMode.generated.h"

class ABWBotController;
class ABWCharacter;
class ABWFire;
class ABWGrenade;
class ABWQuad;
class ABWStory;
class ABWYard;

UCLASS()
class BREAKWATER_API ABWPlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	int32 Kills = 0;
	int32 Deaths = 0;
	int32 Headshots = 0;
	int32 Streak = 0;
	int32 BestStreak = 0;
	EBWWeapon Weapon = EBWWeapon::Carbine;
	int32 Team = BWTeam::None;

	void ResetMatch()
	{
		Kills = Deaths = Headshots = Streak = BestStreak = 0;
	}
};

/**
 * Runs a match. Free-for-all: most kills wins. Team deathmatch: two sides share a score and can't hurt their own.
 * Either way the dead come back after a short wait.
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

	void StartMatch(const FBWMatchOptions& InOptions);
	void ReturnToMenu();

	EBWMatchPhase GetPhase() const { return Phase; }
	bool IsPlaying() const { return Phase == EBWMatchPhase::Playing; }
	float GetTimeRemaining() const;
	float GetCountdown() const;
	float GetRespawnRemaining(const AController* Who) const;
	const FBWMatchOptions& GetOptions() const { return Options; }
	bool IsStory() const { return Options.Mode == EBWMode::Story; }
	/** Two sides, in other words: true in the story as well. */
	bool IsTeamGame() const { return Options.Mode != EBWMode::FreeForAll; }
	/** The mission being played, if any. */
	ABWStory* GetStory() const { return IsStory() ? Story.Get() : nullptr; }
	int32 GetTeamScore(int32 Team) const { return Team == BWTeam::Home || Team == BWTeam::Away ? TeamScores[Team] : 0; }
	/** 1 the player won, 0 a draw, -1 the player lost. */
	int32 GetPlayerResult() const;

	/** Everyone in the match, best first. */
	TArray<ABWPlayerState*> GetStandings() const;
	const TArray<TObjectPtr<ABWCharacter>>& GetFighters() const { return Fighters; }
	const TArray<TObjectPtr<ABWQuad>>& GetQuads() const { return Quads; }
	/** Every grenade that has left a hand and not gone off yet. */
	const TArray<TObjectPtr<ABWGrenade>>& GetGrenades() const { return Grenades; }
	/** Patches of burning petrol. */
	const TArray<TObjectPtr<ABWFire>>& GetFires() const { return Fires; }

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
	void FinishMatch();
	void SpawnBots();
	void SpawnQuads();
	void SpawnFighter(AController* Who);
	ABWCharacter* SpawnFighterAt(AController* Who, const FTransform& Spot, EBWDifficulty Skill);
	FTransform ChooseSpawn(const AController* Who);

	UPROPERTY() FBWMatchOptions Options;
	UPROPERTY() TArray<TObjectPtr<ABWCharacter>> Fighters;
	UPROPERTY() TArray<TObjectPtr<AController>> Bots;
	UPROPERTY() TObjectPtr<ABWYard> Yard;
	UPROPERTY() TObjectPtr<ABWStory> Story;
	UPROPERTY() TArray<TObjectPtr<ABWQuad>> Quads;
	UPROPERTY() TArray<TObjectPtr<ABWGrenade>> Grenades;
	UPROPERTY() TArray<TObjectPtr<ABWFire>> Fires;

	TArray<FPendingSpawn> Pending;
	TArray<float> SpawnLastUsed;
	EBWMatchPhase Phase = EBWMatchPhase::Menu;
	float PhaseEndTime = 0.f;
	int32 LastBeep = 0;
	int32 TeamScores[2] = {};
	bool bSwapSides = false;
};
