#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"
#include "BWTypes.h"
#include "BWGameState.generated.h"

class ABWAirstrike;
class ABWBomb;
class ABWCharacter;
class ABWDrone;
class ABWFire;
class ABWGameMode;
class ABWGrenade;
class ABWLoot;
class ABWPlane;
class ABWPoint;
class ABWQuad;
class ABWRing;
class ABWSmoke;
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
	UPROPERTY(Replicated) int32 Finish = 0;				// battle royale: where they came, or 0 while they are still in it
	UPROPERTY(Replicated) int32 Team = BWTeam::None;
	UPROPERTY(Replicated) bool bIn = false;				// taking part, so on the scoreboard

	// Only the host and whoever it is about get these.
	UPROPERTY(Replicated) int32 Run = 0;				// kills towards the next reward
	UPROPERTY(Replicated) int32 Held[3] = {};			// rewards earned and not used yet
	UPROPERTY(Replicated) float UavUntil = 0.f;			// when the UAV working for them goes home, by the host's clock
	static_assert((int32)EBWReward::Count == 3, "one place in Held for each reward");

	// Only the host needs these.
	int32 Streak = 0;
	EBWWeapon Weapon = EBWWeapon::Carbine;

	void ResetMatch()
	{
		Kills = Deaths = Headshots = Streak = BestStreak = Rung = Captures = Finish = Run = 0;
		for (int32& Number : Held) { Number = 0; }
		UavUntil = 0.f;
	}
};

/** How the round or the wave stands, in the modes that have them. */
USTRUCT()
struct FBWRound
{
	GENERATED_BODY()

	UPROPERTY() int32 Number = 0;					// the round, or the wave
	UPROPERTY() int32 Left = 0;						// survival: how many of this wave are still to be dealt with
	UPROPERTY() float Next = 0.f;					// survival: when the next wave comes, by the host's clock, or 0 during one
	UPROPERTY() int32 Attackers = BWTeam::None;		// the side with the bomb
	UPROPERTY() int32 Winner = BWTeam::None;		// of the round that has just ended
	UPROPERTY() bool bOver = false;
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
	void Publish(EBWMatchPhase InPhase, float InPhaseEnds, const FBWMatchOptions& InOptions, int32 HomeScore, int32 AwayScore, const FBWRound& InRound);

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
	/** How many of one side are still alive. */
	int32 CountAlive(int32 Team) const;
	/** Battle royale: how many are still in it. */
	int32 CountLeft() const;
	/** The bomb, in a game that has one. */
	ABWBomb* GetBomb() const { return Bomb.Get(); }
	const TCHAR* TeamName(int32 Team) const { return FBWData::TeamName(Team, Options.Mode); }
	bool IsDomination() const { return Options.Mode == EBWMode::Domination; }
	bool IsGunGame() const { return Options.Mode == EBWMode::GunGame; }
	bool IsRange() const { return Options.Mode == EBWMode::Range; }
	bool HasRewards() const { return Options.HasRewards(); }
	/** What the mode counts for one player: kills, or guns in a gun game. */
	int32 ScoreOf(const ABWPlayerState* Who) const { return !Who ? 0 : IsGunGame() ? Who->Rung : Who->Kills; }
	int32 GetTeamScore(int32 Team) const { return Team == BWTeam::Home ? Scores[0] : Team == BWTeam::Away ? Scores[1] : 0; }
	/** Everyone in the match, best first. */
	TArray<ABWPlayerState*> GetStandings() const;

	/** Every body there is, the freshly dead included. */
	const TArray<TObjectPtr<ABWCharacter>>& GetFighters() const { return Fighters; }
	void AddFighter(ABWCharacter* Who) { Fighters.AddUnique(Who); }
	void DropFighter(ABWCharacter* Who) { Fighters.Remove(Who); }

	// ---- Everything loose in the match. Each of these signs itself in and out, on every PC.
	const TArray<TObjectPtr<ABWQuad>>& GetQuads() const { return Quads; }
	/** Every grenade that has left a hand and not gone off yet. */
	const TArray<TObjectPtr<ABWGrenade>>& GetGrenades() const { return Grenades; }
	/** Patches of burning petrol. */
	const TArray<TObjectPtr<ABWFire>>& GetFires() const { return Fires; }
	const TArray<TObjectPtr<ABWSmoke>>& GetSmokes() const { return Smokes; }
	const TArray<TObjectPtr<ABWDrone>>& GetDrones() const { return Drones; }
	/** A, B and C, in a game of domination. */
	const TArray<TObjectPtr<ABWPoint>>& GetPoints() const { return Points; }
	/** An airstrike on its way, if there is one. */
	const ABWAirstrike* GetStrike() const { return Strike.Get(); }
	void Keep(ABWQuad* Each, bool bHere);
	void Keep(ABWGrenade* Each, bool bHere);
	void Keep(ABWFire* Each, bool bHere);
	void Keep(ABWSmoke* Each, bool bHere);
	void Keep(ABWDrone* Each, bool bHere);
	void Keep(ABWPoint* Each, bool bHere);
	void Keep(ABWAirstrike* Each);
	void Keep(ABWBomb* Each);
	void Keep(ABWLoot* Each, bool bHere);
	void Keep(ABWRing* Each, bool bHere);
	void Keep(ABWPlane* Each, bool bHere);

	// ---- Battle royale
	/** Everything there is to find. */
	const TArray<TObjectPtr<ABWLoot>>& GetLoot() const { return Loot; }
	const ABWRing* GetRing() const { return Ring.Get(); }
	/** What everybody arrives in, until it has gone. */
	const ABWPlane* GetPlane() const { return Plane.Get(); }

	/** The mission being played, if any. Only ever on your own. */
	ABWStory* GetStory() const;
	/** Kills in one life that earn it here, or 0 if this map doesn't have it. */
	int32 CostOf(EBWReward Reward) const;
	/** Seconds left of a UAV that works for this person, or 0. Only known for yourself, except on the host. */
	float GetUavTime(const ABWPlayerState* For) const;
	/** Is there enough smoke between these two places to hide one from the other? */
	bool IsSmokeBetween(const FVector& From, const FVector& To) const;
	/** 0 to 1: how deep in smoke this place is. */
	float GetSmokeAt(const FVector& Eye) const;

	/** Something seen and heard on every PC. Call it on the host. Who is whoever caused it, for the radar. */
	void Bang(EBWBang What, const FVector& At, float Scale, ABWCharacter* Who);

private:
	UFUNCTION(NetMulticast, Reliable) void MulticastBang(EBWBang What, FVector_NetQuantize At, float Scale, ABWCharacter* Who);
	virtual void MulticastBang_Implementation(EBWBang What, FVector_NetQuantize At, float Scale, ABWCharacter* Who);

	UPROPERTY(Replicated) EBWMatchPhase Phase = EBWMatchPhase::Menu;
	UPROPERTY(Replicated) float PhaseEnds = 0.f;		// by the host's clock
	UPROPERTY(Replicated) FBWMatchOptions Options;
	UPROPERTY(Replicated) int32 Scores[2] = {};
	UPROPERTY(Replicated) FBWRound Round;
	UPROPERTY() TArray<TObjectPtr<ABWCharacter>> Fighters;
	UPROPERTY() TArray<TObjectPtr<ABWQuad>> Quads;
	UPROPERTY() TArray<TObjectPtr<ABWGrenade>> Grenades;
	UPROPERTY() TArray<TObjectPtr<ABWFire>> Fires;
	UPROPERTY() TArray<TObjectPtr<ABWSmoke>> Smokes;
	UPROPERTY() TArray<TObjectPtr<ABWDrone>> Drones;
	UPROPERTY() TArray<TObjectPtr<ABWPoint>> Points;
	TWeakObjectPtr<ABWAirstrike> Strike;
	TWeakObjectPtr<ABWBomb> Bomb;
	UPROPERTY() TArray<TObjectPtr<ABWLoot>> Loot;
	TWeakObjectPtr<ABWRing> Ring;
	TWeakObjectPtr<ABWPlane> Plane;

	EBWMatchPhase Heard = EBWMatchPhase::Menu;			// the last phase there was a sound for
	int32 LastBeep = 0;
};
