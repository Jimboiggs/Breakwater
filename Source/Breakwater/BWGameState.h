#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"
#include "BWTypes.h"
#include "BWGameState.generated.h"

class ABWAirstrike;
class ABWCharacter;
class ABWDrone;
class ABWGameMode;
class ABWGrenade;
class ABWPoint;
class ABWQuad;
class ABWStory;

/** One name on the scoreboard, bots included. Everybody's PC has a copy. */
UCLASS()
class BREAKWATER_API ABWPlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	ABWPlayerState();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(Replicated) int32 Kills = 0;
	UPROPERTY(Replicated) int32 Deaths = 0;
	UPROPERTY(Replicated) int32 Headshots = 0;
	UPROPERTY(Replicated) int32 BestStreak = 0;
	UPROPERTY(Replicated) int32 Rung = 0;				// gun game: how many guns are done
	UPROPERTY(Replicated) int32 Captures = 0;
	UPROPERTY(Replicated) int32 Team = BWTeam::None;
	UPROPERTY(Replicated) bool bIn = false;				// taking part, so on the scoreboard

	// Only the host needs these.
	int32 Streak = 0;
	int32 Run = 0;				// kills towards the next reward
	int32 Held[(int32)EBWReward::Count] = {};		// rewards earned and not used yet
	EBWWeapon Weapon = EBWWeapon::Carbine;

	void ResetMatch()
	{
		Kills = Deaths = Headshots = Streak = BestStreak = Rung = Captures = Run = 0;
		for (int32& Number : Held) { Number = 0; }
	}
};

/**
 * What everybody may know about the match: how it stands, who is in it and how long is left. ABWGameMode runs the match and
 * only exists on the host; this is on every PC, so the HUD, the menus and the controls all ask here.
 */
UCLASS()
class BREAKWATER_API ABWGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	ABWGameState();
	/** Null for the first moments after joining somebody. */
	static ABWGameState* Get(const UObject* WorldContext);

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** From the game mode, whenever any of it changes. */
	void Publish(EBWMatchPhase InPhase, float InPhaseEnds, const FBWMatchOptions& InOptions, int32 HomeScore, int32 AwayScore);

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
	bool HasRewards() const { return Options.bRewards && !IsStory() && !IsGunGame() && !IsRange(); }
	/** What the mode counts for one player: kills, or guns in a gun game. */
	int32 ScoreOf(const ABWPlayerState* Who) const { return !Who ? 0 : IsGunGame() ? Who->Rung : Who->Kills; }
	int32 GetTeamScore(int32 Team) const { return Team == BWTeam::Home ? Scores[0] : Team == BWTeam::Away ? Scores[1] : 0; }
	/** Everyone in the match, best first. */
	TArray<ABWPlayerState*> GetStandings() const;

	/** Every body there is, the freshly dead included. */
	const TArray<TObjectPtr<ABWCharacter>>& GetFighters() const { return Fighters; }
	void AddFighter(ABWCharacter* Who) { Fighters.AddUnique(Who); }
	void DropFighter(ABWCharacter* Who) { Fighters.Remove(Who); }

	// ---- Things that only exist on the host for now. Everywhere else the answer is that there aren't any.
	const TArray<TObjectPtr<ABWQuad>>& GetQuads() const;
	const TArray<TObjectPtr<ABWGrenade>>& GetGrenades() const;
	const TArray<TObjectPtr<ABWDrone>>& GetDrones() const;
	const TArray<TObjectPtr<ABWPoint>>& GetPoints() const;
	ABWStory* GetStory() const;
	const ABWAirstrike* GetStrike() const;
	int32 CostOf(EBWReward Reward) const;
	float GetUavTime(const ABWPlayerState* For) const;
	bool IsSmokeBetween(const FVector& From, const FVector& To) const;
	float GetSmokeAt(const FVector& Eye) const;

private:
	const ABWGameMode* Mode() const;

	UPROPERTY(Replicated) EBWMatchPhase Phase = EBWMatchPhase::Menu;
	UPROPERTY(Replicated) float PhaseEnds = 0.f;		// by the host's clock
	UPROPERTY(Replicated) FBWMatchOptions Options;
	UPROPERTY(Replicated) int32 Scores[2] = {};
	UPROPERTY() TArray<TObjectPtr<ABWCharacter>> Fighters;

	EBWMatchPhase Heard = EBWMatchPhase::Menu;			// the last phase there was a sound for
	int32 LastBeep = 0;
};
