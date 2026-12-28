#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BWTypes.h"
#include "BWStory.generated.h"

class ABWBotController;
class ABWCharacter;
class ABWExplosive;
class ABWGameMode;
class FJsonObject;

/** What an objective asks for. */
enum class EBWGoal : uint8
{
	Reach,		// get to a place
	Clear,		// nobody left standing
	Hold,		// stay near a place for a while
	Use,		// hold the interact button at a place
	Destroy		// blow up the vehicles near a place
};

/** Something somebody says over the radio. */
struct FBWLine
{
	FString Who;
	FString Text;
	float GetSeconds() const { return FMath::Clamp(1.4f + Text.Len() * 0.052f, 2.2f, 7.5f); }
};

/** Some Raiders. */
struct FBWWave
{
	int32 Count = 3;
	FVector At = FVector::ZeroVector;
	float Spread = 500.f;
	float Delay = 0.f;
	bool bHunt = false;			// comes looking for you, instead of guarding the place
	float Tough = 1.f;			// how much more punishment than usual they take
	int32 Sharper = 0;			// steps above the skill picked in the menu
	FString Name;				// for somebody who matters
};

struct FBWObjective
{
	EBWGoal Goal = EBWGoal::Reach;
	FString Text;
	FString Verb;				// what holding the button does
	FVector At = FVector::ZeroVector;
	float Radius = 260.f;
	float Seconds = 0.f;
	float Every = 0.f;			// while holding: seconds between more Raiders
	TArray<FVector> Places;		// for things to destroy that are not all in one spot
	FString Leaves;				// a Warden who slips away once it is done
	FString Joins;				// and one who turns up there
	TArray<FBWWave> Waves;		// when it starts
	TArray<FBWWave> More;		// one of these each time round while holding
	TArray<FBWLine> Say;		// as it starts
	TArray<FBWLine> Then;		// once it is done
};

struct FBWMission
{
	FString Level;
	FString Title;
	FString Where;
	TArray<FString> Brief;		// on the loading page and in the menu
	TArray<FString> Ending;		// on the last page
	TArray<FString> Squad;		// Wardens who come with you
	FVector Start = FVector::ZeroVector;
	float StartYaw = 0.f;
	TArray<FBWObjective> Objectives;
};

/** The missions, read from Content/UI/Story.json so they can be changed without building the game again. */
struct BREAKWATER_API FBWStoryBook
{
	FString Title;
	TArray<FBWMission> Missions;
	FString Problem;			// why it could not be read, if it could not

	static const FBWStoryBook& Get();
	static const FBWMission* Mission(int32 Index);
	/** The entry in FBWData::Maps a mission takes place on, or -1. */
	static int32 MapOf(int32 Index);
};

/** Runs one mission: objectives in order, who turns up when, what gets said, and where you come back after dying. */
UCLASS()
class BREAKWATER_API ABWStory : public AActor
{
	GENERATED_BODY()

public:
	ABWStory();
	virtual void Tick(float DeltaSeconds) override;

	bool Begin(int32 InMission);
	/** Back to where the current objective started. */
	void Retry();
	/** Somebody died. The controller has already let go of the body. */
	void OnDown(AController* Who, ABWCharacter* Killer);

	// ---- For the HUD
	const FBWMission* GetMission() const { return FBWStoryBook::Mission(MissionIndex); }
	int32 GetMissionIndex() const { return MissionIndex; }
	const FBWObjective* GetObjective() const;
	/** 0 to 1 for objectives that take time, or -1. */
	float GetProgress() const;
	const FBWLine* GetLine() const { return bTalking ? &Current : nullptr; }
	/** Places to point at. */
	void GetMarkers(TArray<FVector>& Out) const;
	int32 CountEnemies() const;
	/** Whether the player stands where the interact button does the objective. */
	bool CanUse() const;
	bool IsComplete() const { return bComplete; }
	float GetRetryIn() const;
	float SinceObjective() const;
	float SinceCheckpoint() const;
	int32 GetKills() const { return Kills; }
	int32 GetFalls() const { return Falls; }
	float GetMinutes() const { return Clock / 60.f; }

private:
	struct FLater
	{
		FBWWave Wave;
		float Time = 0.f;
	};

	ABWCharacter* GetPlayer() const;
	float Now() const;
	void StartObjective(int32 Index);
	void FinishObjective();
	void Send(const FBWWave& Wave);
	void Queue(const TArray<FBWLine>& Lines);
	void TickTalk();
	void TickSquad();
	void PutSquad(const FVector& Near, float Yaw);
	void AddWarden(const FString& Name, const FVector& Near, float Yaw, bool bFollows);
	bool FindPlace(const FVector& Centre, float Spread, bool bOutOfSight, FVector& Out) const;
	bool PlayerHolds(const FVector& Place, float Radius) const;

	UPROPERTY() TObjectPtr<ABWGameMode> Mode;
	UPROPERTY() TArray<TObjectPtr<ABWBotController>> Enemies;
	UPROPERTY() TArray<TObjectPtr<ABWBotController>> Squad;
	TArray<TWeakObjectPtr<ABWExplosive>> Targets;
	TArray<FString> Company;			// Wardens who follow you
	TArray<TPair<FString, FVector>> Posted;	// and those who stay in one place
	TArray<TPair<TWeakObjectPtr<ABWBotController>, float>> Leaving;
	TArray<FLater> Pending;
	TArray<FBWLine> Lines;
	FBWLine Current;
	int32 MissionIndex = 0;
	int32 Step = 0;
	int32 Kills = 0;
	int32 Falls = 0;
	int32 Turn = 0;
	float Clock = 0.f;
	float Progress = 0.f;
	float StepStarted = 0.f;
	float CheckpointAt = -100.f;
	float NextMore = 0.f;
	float LineEnds = 0.f;
	float NextSquad = 0.f;
	float RetryAt = 0.f;
	float FinishAt = 0.f;
	FVector Checkpoint = FVector::ZeroVector;
	float CheckpointYaw = 0.f;
	bool bTalking = false;
	bool bBegun = false;
	bool bComplete = false;
};
