#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerState.h"
#include "BWTypes.h"
#include "BWGameMode.generated.h"

class ABWCharacter;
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

	void ResetMatch()
	{
		Kills = Deaths = Headshots = Streak = BestStreak = 0;
	}
};

/** Free-for-all: everyone against everyone, most kills wins, the dead come back after a short wait. */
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

	/** Everyone in the match, best first. */
	TArray<ABWPlayerState*> GetStandings() const;
	const TArray<TObjectPtr<ABWCharacter>>& GetFighters() const { return Fighters; }

	// ---- Reports from characters
	void ReportHit(ABWCharacter* Shooter, ABWCharacter* Victim, bool bKilled, bool bHeadshot);
	void ReportKill(ABWCharacter* Killer, ABWCharacter* Victim, bool bHeadshot);
	void ReportNoise(ABWCharacter* Source, const FVector& Location, float Radius);
	void ReportBulletPath(ABWCharacter* Shooter, const FVector& From, const FVector& To);

private:
	struct FPendingSpawn
	{
		TWeakObjectPtr<AController> Who;
		float Time = 0.f;
	};

	void SetPhase(EBWMatchPhase NewPhase, float Duration);
	void FinishMatch();
	void ClearFighters();
	void SpawnBots();
	void SpawnFighter(AController* Who);
	FTransform ChooseSpawn(const AController* Who);

	UPROPERTY() FBWMatchOptions Options;
	UPROPERTY() TArray<TObjectPtr<ABWCharacter>> Fighters;
	UPROPERTY() TArray<TObjectPtr<AController>> Bots;
	UPROPERTY() TObjectPtr<ABWYard> Yard;

	TArray<FPendingSpawn> Pending;
	TArray<float> SpawnLastUsed;
	EBWMatchPhase Phase = EBWMatchPhase::Menu;
	float PhaseEndTime = 0.f;
	int32 LastBeep = 0;
};
