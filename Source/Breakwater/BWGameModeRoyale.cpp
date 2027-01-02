// The rules of a battle royale: one life each, whatever you can find, and a ring that closes until one is left.

#include "BWGameMode.h"
#include "BWBotController.h"
#include "BWCharacter.h"
#include "BWExplosive.h"
#include "BWPlayerController.h"
#include "BWRoyale.h"
#include "BWYard.h"
#include "Engine/World.h"

static constexpr float TakeOff = 5.f;			// seconds before the doors open
static constexpr float DropTakes = 24.f;		// and more or less how long it is until everybody is down
static constexpr float LookBack = 11.f;			// to see how it ended, once nobody who is playing has a chance left

bool ABWGameMode::IsArriving() const
{
	const ABWPlane* Plane = Match().GetPlane();
	return Plane && !Plane->IsPast();
}

void ABWGameMode::StartRoyale()
{
	// It ends when there is one left, however long that takes.
	Options.TimeLimit = 360000.f;
	Options.ScoreLimit = 1000000;
	RingSaid = 0;
	NextTally = 0.f;
	Rescued.Reset();

	UWorld* World = GetWorld();
	if (ABWPlane* Plane = World->SpawnActorDeferred<ABWPlane>(ABWPlane::StaticClass(), FTransform::Identity, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
	{
		Plane->Chart(Yard->HalfExtent, TakeOff);
		Plane->FinishSpawning(FTransform::Identity);
	}
	if (ABWRing* Ring = World->SpawnActor<ABWRing>()) { Ring->Begin(Yard->Hotspots, Yard->HalfExtent, TakeOff + DropTakes); }

	// Most places have something, and about half of it is guns.
	for (const FVector& At : Yard->Loot.Num() ? Yard->Loot : Yard->Hotspots)
	{
		const float Roll = FMath::FRand();
		if (Roll < 0.44f) { ABWLoot::Put(World, At, EBWLoot::Gun, (int32)ABWLoot::RandomGun()); }
		else if (Roll < 0.64f) { ABWLoot::Put(World, At, EBWLoot::Ammo); }
		else if (Roll < 0.84f) { ABWLoot::Put(World, At, EBWLoot::Plate); }
		else if (Roll < 0.97f) { ABWLoot::Put(World, At, EBWLoot::Gear, (int32)FBWData::RandomGear(FMath::RandBool() ? BWSlot::Lethal : BWSlot::Tactical)); }
	}

	SetPhase(EBWMatchPhase::Countdown, TakeOff);
	for (ABWPlayerController* Each : People()) { SpawnFighter(Each); }
	FitBots(true);
}

void ABWGameMode::Board(AController* Who)
{
	const ABWPlane* Plane = Match().GetPlane();
	if (!Plane || Plane->IsPast())
	{
		// Too late for this one. They can watch, and they are in the next.
		if (ABWPlayerState* State = Who->GetPlayerState<ABWPlayerState>()) { State->bIn = false; }
		if (ABWPlayerController* Player = Cast<ABWPlayerController>(Who)) { Player->OnKilledBy(nullptr, nullptr, -1.f); }
		return;
	}
	SpawnFighterAt(Who, FTransform(Plane->GetWay().Rotation(), Plane->GetPlace() - FVector(0.f, 0.f, 500.f)), Options.Difficulty);
}

void ABWGameMode::Rescue(ABWCharacter* Who)
{
	const float Now = GetWorld()->GetTimeSeconds();
	float& Last = Rescued.FindOrAdd(Who, -100.f);
	if (Now - Last < 1.5f) { return; }		// it takes a moment for somebody on another PC to hear about it
	Last = Now;
	const FVector At = Who->GetActorLocation();
	if (Yard->bSea) { BWBlast::Tell(GetWorld(), EBWBang::Splash, At, 1.f, nullptr); }
	FVector Dry;
	const UBWNavGrid* Grid = GetWorld()->GetSubsystem<UBWNavGrid>();
	if (!Grid || !Grid->Nearest(At, Dry, 9000.f))
	{
		Who->Perish(EBWCause::Fall);
		return;
	}
	Who->PutAt(Dry);
	Who->Sear(FMath::Min(30.f, Who->GetHealth() - 5.f), EBWCause::Fall, At);		// it hurts, but it never kills
}

void ABWGameMode::Retire(ABWCharacter* Body, ABWPlayerState* State)
{
	if (State && State->Finish == 0)
	{
		State->Finish = FMath::Max(2, Match().CountLeft());		// with themselves still counted
		State->ForceNetUpdate();
	}
	Body->Spill();
}

void ABWGameMode::CheckLast()
{
	if (!IsPlaying()) { return; }
	ABWPlayerState* Last = nullptr;
	int32 Left = 0;
	for (ABWPlayerState* State : Match().GetStandings())
	{
		if (State->Finish != 0) { continue; }
		++Left;
		Last = State;
	}
	if (Left <= 1)
	{
		if (Last)
		{
			Last->Finish = 1;
			Last->ForceNetUpdate();
		}
		FinishMatch();
		return;
	}
	bool bAnybody = false;
	for (const ABWPlayerController* Player : People())
	{
		const ABWPlayerState* State = Player->GetPlayerState<ABWPlayerState>();
		bAnybody |= State->bIn && State->Finish == 0;
	}
	// Nobody wants to sit through the rest of it.
	if (!bAnybody && NextStep <= 0.f) { NextStep = GetWorld()->GetTimeSeconds() + LookBack; }
}

void ABWGameMode::TickRoyale()
{
	const float Now = GetWorld()->GetTimeSeconds();
	if (NextStep > 0.f && Now >= NextStep)
	{
		FinishMatch();
		return;
	}
	const ABWRing* Ring = Match().GetRing();
	if (!Ring || Now < NextTally) { return; }
	NextTally = Now + 1.f;

	// Once a second: what the ring does to anybody it has left behind, and what everybody should know about it.
	const FVector Middle = Ring->GetMiddle();
	const TArray<TObjectPtr<ABWCharacter>> Everyone = Fighters;
	for (ABWCharacter* Who : Everyone)
	{
		if (!Who || !Who->IsAlive() || Who->IsDropping() || Ring->Covers(Who->GetActorLocation())) { continue; }
		const FVector Out = (Who->GetActorLocation() - Middle).GetSafeNormal2D();
		Who->Sear(Ring->GetStep().Damage, EBWCause::Ring, Who->GetActorLocation() + Out * 600.f);
		if (!IsPlaying()) { return; }		// that was the last of them
	}
	const int32 Say = Ring->GetStep().Number * 2 + (Ring->IsMoving() ? 1 : 0);
	if (Say == RingSaid || IsArriving()) { return; }
	RingSaid = Say;
	if (Ring->IsMoving()) { TellAll(BWTeam::None, TEXT("THE RING IS CLOSING"), FString::Printf(TEXT("%d of you left"), Match().CountLeft()), EBWTone::Bad, EBWCue::Radio); }
	else { TellAll(BWTeam::None, FString::Printf(TEXT("THE RING MOVES IN %.0f SECONDS"), Ring->GetCountdown()), TEXT("The white circle on the map is where it stops"), EBWTone::Plain); }
}
