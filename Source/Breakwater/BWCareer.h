#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "BWTypes.h"
#include "BWCareer.generated.h"

/** Your numbers on one map or with one gun. */
USTRUCT()
struct FBWCareerRow
{
	GENERATED_BODY()

	UPROPERTY() FName Name;
	UPROPERTY() int32 Kills = 0;
	UPROPERTY() int32 Deaths = 0;
	UPROPERTY() int32 Headshots = 0;
	UPROPERTY() int32 Matches = 0;
	UPROPERTY() int32 Wins = 0;
};

/** Everything you have done so far, on this PC. Kept in Saved/SaveGames/Career.sav. */
UCLASS()
class BREAKWATER_API UBWCareer : public USaveGame
{
	GENERATED_BODY()

public:
	/** Loads it the first time it is asked for. Never null. */
	static UBWCareer& Get();
	/** Writes it out if anything has changed. */
	void Save();
	void Forget();

	void AddKill(FName Map, EBWWeapon Weapon, EBWCause Cause, bool bHeadshot, int32 Streak);
	void AddDeath(FName Map);
	void AddMatch(FName Map, int32 Result);
	void AddWave(int32 Wave) { bChanged |= Wave > BestWave; BestWave = FMath::Max(BestWave, Wave); }
	void AddCapture() { ++Captures; bChanged = true; }
	void AddTime(float Seconds) { SecondsPlayed += Seconds; bChanged = true; }

	const FBWCareerRow* FindMap(FName Map) const { return Find(Maps, Map); }
	const FBWCareerRow* FindGun(EBWWeapon Weapon) const { return Find(Guns, FBWData::Weapon(Weapon).AssetName); }

	UPROPERTY() int32 Kills = 0;
	UPROPERTY() int32 Deaths = 0;
	UPROPERTY() int32 Headshots = 0;
	UPROPERTY() int32 BestStreak = 0;
	UPROPERTY() int32 Matches = 0;
	UPROPERTY() int32 Wins = 0;
	UPROPERTY() int32 Captures = 0;
	UPROPERTY() int32 BestWave = 0;				// survival
	UPROPERTY() int32 MeleeKills = 0;
	UPROPERTY() int32 VehicleKills = 0;
	UPROPERTY() int32 ExplosiveKills = 0;		// anything that goes bang, or burns
	UPROPERTY() int32 RewardKills = 0;			// airstrikes and drones
	UPROPERTY() float SecondsPlayed = 0.f;
	UPROPERTY() TArray<FBWCareerRow> Maps;
	UPROPERTY() TArray<FBWCareerRow> Guns;

private:
	static const FBWCareerRow* Find(const TArray<FBWCareerRow>& Rows, FName Name) { return Rows.FindByPredicate([Name](const FBWCareerRow& R) { return R.Name == Name; }); }
	static FBWCareerRow& RowFor(TArray<FBWCareerRow>& Rows, FName Name);
	bool bChanged = false;
};
