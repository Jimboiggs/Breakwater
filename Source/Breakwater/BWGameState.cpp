#include "BWGameState.h"
#include "Breakwater.h"
#include "BWBomb.h"
#include "BWAssets.h"
#include "BWCharacter.h"
#include "BWExplosive.h"
#include "BWGameMode.h"
#include "BWGrenade.h"
#include "BWPlayerController.h"
#include "BWPoint.h"
#include "BWQuad.h"
#include "BWRewards.h"
#include "BWRoyale.h"
#include "BWStory.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"

ABWPlayerState::ABWPlayerState()
{
	SetNetUpdateFrequency(8.f);
	SetMinNetUpdateFrequency(4.f);
}

void ABWPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABWPlayerState, Kills);
	DOREPLIFETIME(ABWPlayerState, Deaths);
	DOREPLIFETIME(ABWPlayerState, Headshots);
	DOREPLIFETIME(ABWPlayerState, BestStreak);
	DOREPLIFETIME(ABWPlayerState, Rung);
	DOREPLIFETIME(ABWPlayerState, Captures);
	DOREPLIFETIME(ABWPlayerState, Finish);
	DOREPLIFETIME(ABWPlayerState, Team);
	DOREPLIFETIME(ABWPlayerState, bIn);
	DOREPLIFETIME_CONDITION(ABWPlayerState, Run, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(ABWPlayerState, Held, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(ABWPlayerState, UavUntil, COND_OwnerOnly);
}

ABWGameState::ABWGameState()
{
	PrimaryActorTick.bCanEverTick = true;
	ServerWorldTimeSecondsUpdateFrequency = 2.f;
}

ABWGameState* ABWGameState::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetGameState<ABWGameState>() : nullptr;
}

void ABWGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABWGameState, Phase);
	DOREPLIFETIME(ABWGameState, PhaseEnds);
	DOREPLIFETIME(ABWGameState, Options);
	DOREPLIFETIME(ABWGameState, Scores);
	DOREPLIFETIME(ABWGameState, Round);
}

void ABWGameState::BeginPlay()
{
	Super::BeginPlay();
	// Joining a match in progress, some of what is in it gets here first.
	for (TActorIterator<ABWCharacter> It(GetWorld()); It; ++It) { AddFighter(*It); }
	for (TActorIterator<ABWQuad> It(GetWorld()); It; ++It) { Keep(*It, true); }
	for (TActorIterator<ABWGrenade> It(GetWorld()); It; ++It) { Keep(*It, true); }
	for (TActorIterator<ABWFire> It(GetWorld()); It; ++It) { Keep(*It, true); }
	for (TActorIterator<ABWSmoke> It(GetWorld()); It; ++It) { Keep(*It, true); }
	for (TActorIterator<ABWDrone> It(GetWorld()); It; ++It) { Keep(*It, true); }
	for (TActorIterator<ABWPoint> It(GetWorld()); It; ++It) { Keep(*It, true); }
	for (TActorIterator<ABWAirstrike> It(GetWorld()); It; ++It) { Keep(*It); }
	for (TActorIterator<ABWBomb> It(GetWorld()); It; ++It) { Keep(*It); }
	for (TActorIterator<ABWLoot> It(GetWorld()); It; ++It) { Keep(*It, true); }
	for (TActorIterator<ABWRing> It(GetWorld()); It; ++It) { Keep(*It, true); }
	for (TActorIterator<ABWPlane> It(GetWorld()); It; ++It) { Keep(*It, true); }
}

void ABWGameState::Publish(EBWMatchPhase InPhase, float InPhaseEnds, const FBWMatchOptions& InOptions, int32 HomeScore, int32 AwayScore, const FBWRound& InRound)
{
	Round = InRound;
	Phase = InPhase;
	PhaseEnds = InPhaseEnds;
	Options = InOptions;
	Scores[0] = HomeScore;
	Scores[1] = AwayScore;
	ForceNetUpdate();
}

void ABWGameState::Tick(float DeltaSeconds)
{
	BW_TIME(StateTick);
	Super::Tick(DeltaSeconds);
	const UBWAssets* Assets = UBWAssets::Get(this);
	if (Phase != Heard)
	{
		if (Assets && Heard == EBWMatchPhase::Countdown && Phase == EBWMatchPhase::Playing) { Assets->Play2D(this, Assets->CountdownBeep, 0.8f, 1.5f); }
		if (Assets && Phase == EBWMatchPhase::Finished) { Assets->Play2D(this, Assets->MatchEnd, 0.9f); }
		LastBeep = 4;
		Heard = Phase;
	}
	if (Phase == EBWMatchPhase::Countdown && !IsStory())
	{
		const int32 Left = FMath::CeilToInt(GetCountdown());
		if (Left < LastBeep && Left > 0)
		{
			LastBeep = Left;
			if (Assets) { Assets->Play2D(this, Assets->CountdownBeep, 0.6f); }
		}
	}
}

float ABWGameState::GetTimeRemaining() const
{
	return Phase == EBWMatchPhase::Playing ? FMath::Max(0.f, PhaseEnds - (float)GetServerWorldTimeSeconds()) : Phase == EBWMatchPhase::Finished ? 0.f : Options.TimeLimit;
}

float ABWGameState::GetCountdown() const
{
	return FMath::Max(0.f, PhaseEnds - (float)GetServerWorldTimeSeconds());
}

TArray<ABWPlayerState*> ABWGameState::GetStandings() const
{
	TArray<ABWPlayerState*> Out;
	for (APlayerState* Each : PlayerArray)
	{
		ABWPlayerState* State = Cast<ABWPlayerState>(Each);
		if (State && State->bIn) { Out.Add(State); }
	}
	if (Is(EBWMode::Royale))
	{
		// Whoever is still in it, then everybody else in the order they lasted.
		Out.StableSort([](const ABWPlayerState& A, const ABWPlayerState& B) { return A.Finish != B.Finish ? A.Finish < B.Finish : A.Kills > B.Kills; });
		return Out;
	}
	Out.StableSort([this](const ABWPlayerState& A, const ABWPlayerState& B) { return ScoreOf(&A) != ScoreOf(&B) ? ScoreOf(&A) > ScoreOf(&B) : A.Kills != B.Kills ? A.Kills > B.Kills : A.Deaths < B.Deaths; });
	return Out;
}

// ---------------------------------------------------------------- what is loose in the match

template <typename T>
static void KeepIn(TArray<TObjectPtr<T>>& List, T* Each, bool bHere)
{
	if (bHere) { List.AddUnique(Each); }
	else { List.Remove(Each); }
}

void ABWGameState::Keep(ABWQuad* Each, bool bHere) { KeepIn(Quads, Each, bHere); }
void ABWGameState::Keep(ABWGrenade* Each, bool bHere) { KeepIn(Grenades, Each, bHere); }
void ABWGameState::Keep(ABWFire* Each, bool bHere) { KeepIn(Fires, Each, bHere); }
void ABWGameState::Keep(ABWSmoke* Each, bool bHere) { KeepIn(Smokes, Each, bHere); }
void ABWGameState::Keep(ABWDrone* Each, bool bHere) { KeepIn(Drones, Each, bHere); }

void ABWGameState::Keep(ABWLoot* Each, bool bHere) { KeepIn(Loot, Each, bHere); }

void ABWGameState::Keep(ABWRing* Each, bool bHere)
{
	if (bHere) { Ring = Each; }
	else if (Ring.Get() == Each) { Ring = nullptr; }		// unless the next one is here already
}

void ABWGameState::Keep(ABWPlane* Each, bool bHere)
{
	if (bHere) { Plane = Each; }
	else if (Plane.Get() == Each) { Plane = nullptr; }
}

void ABWGameState::Keep(ABWBomb* Each) { Bomb = Each; }
void ABWGameState::Keep(ABWAirstrike* Each) { Strike = Each; }

void ABWGameState::Keep(ABWPoint* Each, bool bHere)
{
	Points.Remove(Each);
	if (!bHere) { return; }
	// In order, whichever got here first.
	int32 Place = 0;
	while (Points.IsValidIndex(Place) && Points[Place] && Points[Place]->GetLetter() < Each->GetLetter()) { ++Place; }
	Points.Insert(Each, Place);
}

ABWStory* ABWGameState::GetStory() const
{
	const ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>();
	return Mode ? Mode->GetStory() : nullptr;
}

int32 ABWGameState::CountAlive(int32 Team) const
{
	int32 Out = 0;
	for (const ABWCharacter* Who : Fighters) { Out += Who && Who->IsAlive() && Who->Team == Team ? 1 : 0; }
	return Out;
}

int32 ABWGameState::CountLeft() const
{
	int32 Out = 0;
	for (const APlayerState* Each : PlayerArray)
	{
		const ABWPlayerState* State = Cast<ABWPlayerState>(Each);
		Out += State && State->bIn && State->Finish == 0 ? 1 : 0;
	}
	return Out;
}

int32 ABWGameState::CostOf(EBWReward Reward) const
{
	if (Is(EBWMode::Survival)) { return FBWData::Reward(Reward).Kills * (Options.bRoof && Reward == EBWReward::Airstrike ? 0 : 3); }		// there are a lot of them to shoot
	if (!Options.bRoof) { return FBWData::Reward(Reward).Kills; }
	// Under a roof the airstrike goes, and the drones take its place.
	return Reward == EBWReward::Airstrike ? 0 : Reward == EBWReward::Drones ? FBWData::Reward(EBWReward::Airstrike).Kills : FBWData::Reward(Reward).Kills;
}

float ABWGameState::GetUavTime(const ABWPlayerState* For) const
{
	return For ? FMath::Max(0.f, For->UavUntil - (float)GetServerWorldTimeSeconds()) : 0.f;
}

bool ABWGameState::IsSmokeBetween(const FVector& From, const FVector& To) const
{
	for (const ABWSmoke* Smoke : Smokes)
	{
		if (Smoke && Smoke->Blocks(From, To)) { return true; }
	}
	return false;
}

float ABWGameState::GetSmokeAt(const FVector& Eye) const
{
	float Deepest = 0.f;
	for (const ABWSmoke* Smoke : Smokes) { Deepest = Smoke ? FMath::Max(Deepest, Smoke->Depth(Eye)) : Deepest; }
	return Deepest;
}

void ABWGameState::Bang(EBWBang What, const FVector& At, float Scale, ABWCharacter* Who)
{
	BWBlast::Show(GetWorld(), What, At, Scale);
	if (HasAuthority() && GetNetMode() != NM_Standalone) { MulticastBang(What, At, Scale, Who); }
}

void ABWGameState::MulticastBang_Implementation(EBWBang What, FVector_NetQuantize At, float Scale, ABWCharacter* Who)
{
	if (HasAuthority()) { return; }		// seen it
	BWBlast::Show(GetWorld(), What, At, Scale);
	ABWPlayerController* Player = Cast<ABWPlayerController>(GetWorld()->GetFirstPlayerController());
	if (Player && What != EBWBang::Pop && What != EBWBang::Splash) { Player->OnGunfire(Who, false); }
}
