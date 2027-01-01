#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "GameFramework/Actor.h"
#include "BWCharacter.h"
#include "BWReplay.generated.h"

class ABWPlayerController;

/** Somebody acting out what a real person did a few seconds ago. Only on this PC, and nobody can touch it. */
UCLASS(NotPlaceable, Transient)
class BREAKWATER_API ABWStandIn : public ABWCharacter
{
	GENERATED_BODY()

public:
	ABWStandIn(const FObjectInitializer& ObjectInitializer);
	virtual void BeginPlay() override;

protected:
	virtual bool HasInfiniteReserve() const override { return true; }
};

/**
 * Remembers the last few seconds of everybody in the match, and plays the end of your life back from behind whoever ended it.
 *
 * Every PC films for itself, whatever it saw, so nothing goes over the network. The match doesn't stop for it: while it plays
 * the real people are left out of your view, and stand-ins act out where they were.
 */
UCLASS(NotPlaceable, Transient)
class BREAKWATER_API ABWReplay : public AActor
{
	GENERATED_BODY()

public:
	ABWReplay();
	virtual void Tick(float DeltaSeconds) override;

	/** Remembers a shot. */
	static void Note(const ABWCharacter* Who, EBWWeapon Gun, const TArray<FVector_NetQuantize>& Ends);
	/** Is there enough film of this to be worth watching? */
	bool CanShow(const ABWCharacter* Killer, const ABWCharacter* Victim) const;
	void Begin(ABWPlayerController* InWatcher, ABWCharacter* Killer, ABWCharacter* Victim);
	void End();
	bool IsShowing() const { return bShowing; }
	/** 0 to 1. */
	float GetAlpha() const { return bShowing ? FMath::Clamp((float)((At - From) / FMath::Max(To - From, 0.1)), 0.f, 1.f) : 0.f; }
	/** Over the shoulder of whoever did it. */
	void GetView(FVector& OutLocation, FRotator& OutRotation, float& OutFOV) const;

	static constexpr double Before = 4.2;		// seconds of film before the end
	static constexpr double After = 0.55;

private:
	struct FFrame
	{
		double Time = 0.0;
		FBWPose Pose;
		bool bRiding = false;
	};

	struct FFilm
	{
		TWeakObjectPtr<ABWCharacter> Who;
		TWeakObjectPtr<ABWStandIn> Actor;
		int32 Outfit = 0;
		int32 Team = -1;
		TArray<FFrame> Frames;
		bool bFell = false;			// the stand-in has

		/** Where they were at this moment. False if there is no film of it. */
		bool Find(double Time, FBWPose& Out) const;
	};

	struct FShot
	{
		double Time = 0.0;
		TWeakObjectPtr<const ABWCharacter> Who;
		EBWWeapon Gun = EBWWeapon::Carbine;
		TArray<FVector_NetQuantize> Ends;
	};

	void Film();
	void Play(float DeltaSeconds);
	ABWStandIn* Place(FFilm& Part);
	FFilm* FilmOf(const ABWCharacter* Who) { return Films.FindByPredicate([Who](const FFilm& F) { return F.Who.Get() == Who; }); }
	const FFilm* FilmOf(const ABWCharacter* Who) const { return Films.FindByPredicate([Who](const FFilm& F) { return F.Who.Get() == Who; }); }

	TArray<FFilm> Films;
	TArray<FShot> Shots;
	double NextFrame = 0.0;

	// What is being shown.
	bool bShowing = false;
	TWeakObjectPtr<ABWPlayerController> Watcher;
	TWeakObjectPtr<ABWCharacter> Doer;
	TWeakObjectPtr<ABWCharacter> Done;
	TArray<FFilm> Troupe;				// copied, because filming goes on
	TArray<FShot> Script;
	int32 NextShot = 0;
	double From = 0.0;
	double To = 0.0;
	double At = 0.0;
	double Fell = 0.0;
};
