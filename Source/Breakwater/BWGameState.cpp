#include "BWGameState.h"
#include "BWAssets.h"
#include "BWCharacter.h"
#include "BWGameMode.h"
#include "BWRewards.h"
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
	DOREPLIFETIME(ABWPlayerState, Team);
	DOREPLIFETIME(ABWPlayerState, bIn);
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
}

void ABWGameState::BeginPlay()
{
	Super::BeginPlay();
	// Joining a match in progress, some of the bodies get here first.
	for (TActorIterator<ABWCharacter> It(GetWorld()); It; ++It) { AddFighter(*It); }
}

void ABWGameState::Publish(EBWMatchPhase InPhase, float InPhaseEnds, const FBWMatchOptions& InOptions, int32 HomeScore, int32 AwayScore)
{
	Phase = InPhase;
	PhaseEnds = InPhaseEnds;
	Options = InOptions;
	Scores[0] = HomeScore;
	Scores[1] = AwayScore;
	ForceNetUpdate();
}

void ABWGameState::Tick(float DeltaSeconds)
{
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
	Out.StableSort([this](const ABWPlayerState& A, const ABWPlayerState& B) { return ScoreOf(&A) != ScoreOf(&B) ? ScoreOf(&A) > ScoreOf(&B) : A.Kills != B.Kills ? A.Kills > B.Kills : A.Deaths < B.Deaths; });
	return Out;
}

const ABWGameMode* ABWGameState::Mode() const
{
	return GetWorld()->GetAuthGameMode<ABWGameMode>();
}

const TArray<TObjectPtr<ABWQuad>>& ABWGameState::GetQuads() const
{
	static const TArray<TObjectPtr<ABWQuad>> None;
	return Mode() ? Mode()->GetQuads() : None;
}

const TArray<TObjectPtr<ABWGrenade>>& ABWGameState::GetGrenades() const
{
	static const TArray<TObjectPtr<ABWGrenade>> None;
	return Mode() ? Mode()->GetGrenades() : None;
}

const TArray<TObjectPtr<ABWDrone>>& ABWGameState::GetDrones() const
{
	static const TArray<TObjectPtr<ABWDrone>> None;
	return Mode() ? Mode()->GetDrones() : None;
}

const TArray<TObjectPtr<ABWPoint>>& ABWGameState::GetPoints() const
{
	static const TArray<TObjectPtr<ABWPoint>> None;
	return Mode() ? Mode()->GetPoints() : None;
}

ABWStory* ABWGameState::GetStory() const
{
	return Mode() ? Mode()->GetStory() : nullptr;
}

const ABWAirstrike* ABWGameState::GetStrike() const
{
	return Mode() ? Mode()->GetStrike() : nullptr;
}

int32 ABWGameState::CostOf(EBWReward Reward) const
{
	return Mode() ? Mode()->CostOf(Reward) : 0;
}

float ABWGameState::GetUavTime(const ABWPlayerState* For) const
{
	return Mode() ? Mode()->GetUavTime(For) : 0.f;
}

bool ABWGameState::IsSmokeBetween(const FVector& From, const FVector& To) const
{
	return Mode() && Mode()->IsSmokeBetween(From, To);
}

float ABWGameState::GetSmokeAt(const FVector& Eye) const
{
	return Mode() ? Mode()->GetSmokeAt(Eye) : 0.f;
}
