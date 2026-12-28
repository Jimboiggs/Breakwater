#include "BWGameMode.h"
#include "BWAssets.h"
#include "BWBotController.h"
#include "BWEffects.h"
#include "BWExplosive.h"
#include "BWGrenade.h"
#include "BWPlayerCharacter.h"
#include "BWPlayerController.h"
#include "BWQuad.h"
#include "BWSettings.h"
#include "BWStory.h"
#include "BWYard.h"
#include "Breakwater.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/WorldSettings.h"

ABWGameMode::ABWGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	DefaultPawnClass = nullptr;
	PlayerControllerClass = ABWPlayerController::StaticClass();
	PlayerStateClass = ABWPlayerState::StaticClass();
	HUDClass = nullptr;
}

void ABWGameMode::BeginPlay()
{
	Super::BeginPlay();
	Yard = ABWYard::Get(this);
	if (Yard)
	{
		SpawnLastUsed.Init(-100.f, Yard->Spawns.Num());
		GetWorld()->GetSubsystem<UBWNavGrid>()->Build(Yard->HalfExtent, Yard->Ceiling, Yard->Spawns);
		SpawnQuads();
	}
	else
	{
		UE_LOG(LogBreakwater, Error, TEXT("This level has no BWYard actor, so there is nowhere to spawn. Run 2_BuildContent.bat."));
	}
	ABWEffects::Get(this);
}

void ABWGameMode::SetPhase(EBWMatchPhase NewPhase, float Duration)
{
	Phase = NewPhase;
	PhaseEndTime = GetWorld()->GetTimeSeconds() + Duration;
	if (ABWPlayerController* Player = Cast<ABWPlayerController>(GetWorld()->GetFirstPlayerController())) { Player->OnPhaseChanged(Phase); }
}

float ABWGameMode::GetTimeRemaining() const
{
	return Phase == EBWMatchPhase::Playing ? FMath::Max(0.f, PhaseEndTime - GetWorld()->GetTimeSeconds()) : Phase == EBWMatchPhase::Finished ? 0.f : Options.TimeLimit;
}

float ABWGameMode::GetCountdown() const
{
	return FMath::Max(0.f, PhaseEndTime - GetWorld()->GetTimeSeconds());
}

void ABWGameMode::StartMatch(const FBWMatchOptions& InOptions)
{
	if (!Yard || !Yard->Spawns.Num()) { return; }
	Options = InOptions;
	TeamScores[0] = TeamScores[1] = 0;
	bSwapSides = FMath::RandBool();
	GetWorldSettings()->SetTimeDilation(1.f);
	ClearFighters();
	if (ABWEffects* Effects = ABWEffects::Get(this)) { Effects->ClearDecals(); }

	APlayerController* Player = GetWorld()->GetFirstPlayerController();
	if (ABWPlayerState* State = Player ? Player->GetPlayerState<ABWPlayerState>() : nullptr)
	{
		State->ResetMatch();
		State->Team = IsTeamGame() ? BWTeam::Home : BWTeam::None;
	}
	if (Story)
	{
		Story->Destroy();
		Story = nullptr;
	}
	if (IsStory())
	{
		// No clock and no score. The mission decides when it is over.
		Options.TimeLimit = 360000.f;
		Options.ScoreLimit = 1000000;
		Story = GetWorld()->SpawnActor<ABWStory>();
		if (Story && Story->Begin(Options.Mission))
		{
			SetPhase(EBWMatchPhase::Countdown, 4.f);
			LastBeep = 0;
			return;
		}
		UE_LOG(LogBreakwater, Error, TEXT("Mission %d can't be played: %s"), Options.Mission + 1, *FBWStoryBook::Get().Problem);
		if (Story) { Story->Destroy(); }
		Story = nullptr;
		if (ABWPlayerController* Me = Cast<ABWPlayerController>(Player)) { Me->QuitToMenu(); }
		return;
	}
	SpawnBots();
	SetPhase(EBWMatchPhase::Countdown, 3.f);
	LastBeep = 4;
	if (Player) { SpawnFighter(Player); }
	for (AController* Bot : Bots) { SpawnFighter(Bot); }
}

void ABWGameMode::ReturnToMenu()
{
	GetWorldSettings()->SetTimeDilation(1.f);
	ClearFighters();
	if (Story)
	{
		Story->Destroy();
		Story = nullptr;
	}
	SetPhase(EBWMatchPhase::Menu, 0.f);
}

void ABWGameMode::ClearFighters()
{
	Pending.Reset();
	for (ABWQuad* Quad : Quads)
	{
		if (Quad) { Quad->GoHome(); }
	}
	for (TActorIterator<ABWExplosive> It(GetWorld()); It; ++It) { It->Restore(); }
	const TArray<TObjectPtr<ABWGrenade>> Live = Grenades;		// copied, because each one takes itself off the list
	for (ABWGrenade* Grenade : Live)
	{
		if (Grenade) { Grenade->Destroy(); }
	}
	Grenades.Reset();
	const TArray<TObjectPtr<ABWFire>> Burning = Fires;
	for (ABWFire* Fire : Burning)
	{
		if (Fire) { Fire->Destroy(); }
	}
	Fires.Reset();
	for (TActorIterator<ABWCharacter> It(GetWorld()); It; ++It)
	{
		if (AController* C = It->GetController()) { C->UnPossess(); }
		It->Destroy();
	}
	Fighters.Reset();
	for (AController* Bot : Bots)
	{
		if (Bot) { Bot->Destroy(); }
	}
	Bots.Reset();
}

/** Some guns turn up more often than others. */
static EBWWeapon BotWeapon()
{
	float Total = 0.f;
	for (int32 i = 0; i < (int32)EBWWeapon::Count; ++i) { Total += FBWData::Weapon((EBWWeapon)i).BotShare; }
	float Roll = FMath::FRand() * Total;
	for (int32 i = 0; i < (int32)EBWWeapon::Count; ++i)
	{
		Roll -= FBWData::Weapon((EBWWeapon)i).BotShare;
		if (Roll <= 0.f) { return (EBWWeapon)i; }
	}
	return EBWWeapon::Carbine;
}

void ABWGameMode::SpawnBots()
{
	TArray<FString> Names = FBWData::Callsigns();
	for (int32 i = Names.Num() - 1; i > 0; --i) { Names.Swap(i, FMath::RandRange(0, i)); }
	const int32 Count = IsTeamGame() ? Options.TeamSize * 2 - 1 : Options.BotCount;
	for (int32 i = 0; i < Count; ++i)
	{
		ABWBotController* Bot = GetWorld()->SpawnActor<ABWBotController>();
		if (!Bot) { continue; }
		Bot->SetSkill(Options.Difficulty);
		// In a team game your side wears olive and theirs wears black, so you can tell at a glance.
		const int32 Team = !IsTeamGame() ? BWTeam::None : i < Options.TeamSize - 1 ? BWTeam::Home : BWTeam::Away;
		Bot->Outfit = Team == BWTeam::None ? i : Team == BWTeam::Home ? 1 : 2;
		if (ABWPlayerState* State = Bot->GetPlayerState<ABWPlayerState>())
		{
			State->SetPlayerName(Names[i % Names.Num()]);
			State->ResetMatch();
			State->Team = Team;
			State->Weapon = BotWeapon();
		}
		Bots.Add(Bot);
	}
}

FTransform ABWGameMode::ChooseSpawn(const AController* Who)
{
	const float Now = GetWorld()->GetTimeSeconds();
	const ABWPlayerState* Mine = Who->GetPlayerState<ABWPlayerState>();
	const int32 Team = Mine ? Mine->Team : BWTeam::None;
	const bool bOpening = Phase == EBWMatchPhase::Countdown && Team != BWTeam::None;
	int32 Best = 0;
	float BestScore = -TNumericLimits<float>::Max();
	for (int32 i = 0; i < Yard->Spawns.Num(); ++i)
	{
		const FVector At = Yard->Spawns[i].GetLocation() + FVector(0.f, 0.f, 60.f);
		float Nearest = 30000.f;
		float NearestFriend = 6000.f;
		float Score = FMath::FRandRange(0.f, 350.f);
		for (const ABWCharacter* Other : Fighters)
		{
			if (!Other || !Other->IsAlive() || Other->GetController() == Who) { continue; }
			const float Distance = FVector::Dist(Other->GetActorLocation(), At);
			if (Team != BWTeam::None && Other->Team == Team)
			{
				NearestFriend = FMath::Min(NearestFriend, Distance);
				continue;
			}
			Nearest = FMath::Min(Nearest, Distance);
			// Being seen the moment you appear is the worst thing a spawn can do.
			FHitResult Hit;
			FCollisionQueryParams Params(SCENE_QUERY_STAT(BWSpawn), false);
			if (!GetWorld()->LineTraceSingleByChannel(Hit, Other->GetEyeLocation(), At, ECC_Visibility, Params)) { Score -= Distance < 2500.f ? 2600.f : 1300.f; }
		}
		Score += FMath::Min(Nearest, 2600.f);
		if (Nearest < 700.f) { Score -= 3000.f; }
		if (Nearest < 29000.f) { Score -= FMath::Clamp((Nearest - 4500.f) * 0.25f, 0.f, 1800.f); }		// on a big map, not miles from anybody
		if (Team != BWTeam::None)
		{
			if (bOpening) { Score += ((At.X < 0.f) == ((Team == BWTeam::Home) != bSwapSides)) ? 6000.f : 0.f; }		// sides start at opposite ends
			else if (NearestFriend < 2200.f) { Score += 700.f; }		// and come back near their own
			if (NearestFriend < 150.f) { Score -= 4000.f; }
		}
		if (Now - SpawnLastUsed[i] < 4.f) { Score -= 2500.f; }
		if (Score > BestScore)
		{
			BestScore = Score;
			Best = i;
		}
	}
	SpawnLastUsed[Best] = Now;
	return Yard->Spawns[Best];
}

void ABWGameMode::SpawnFighter(AController* Who)
{
	if (Who && Yard) { SpawnFighterAt(Who, ChooseSpawn(Who), Options.Difficulty); }
}

ABWCharacter* ABWGameMode::SpawnFighterAt(AController* Who, const FTransform& Spot, EBWDifficulty Skill)
{
	const bool bPlayer = Who->IsPlayerController();
	const FTransform At(Spot.GetRotation(), Spot.GetLocation() + FVector(0.f, 0.f, 95.f));
	UClass* Class = bPlayer ? ABWPlayerCharacter::StaticClass() : ABWBotCharacter::StaticClass();

	ABWCharacter* Fighter = GetWorld()->SpawnActorDeferred<ABWCharacter>(Class, At, Who, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
	if (!Fighter) { return nullptr; }
	if (const ABWBotController* Bot = Cast<ABWBotController>(Who))
	{
		Fighter->OutfitIndex = Bot->Outfit;
		Fighter->DamageScale = FBWData::Skill(Skill).DamageScale;
	}
	else { Fighter->OutfitIndex = 1; }		// matches the sleeves you see in first person
	const ABWPlayerState* Identity = Who->GetPlayerState<ABWPlayerState>();
	Fighter->Team = Identity ? Identity->Team : BWTeam::None;
	Fighter->FinishSpawning(At);

	Fighters.RemoveAll([](const TObjectPtr<ABWCharacter>& F) { return !F || !F->IsAlive(); });
	Fighters.Add(Fighter);
	Who->Possess(Fighter);
	Who->SetControlRotation(FRotator(0.f, Spot.Rotator().Yaw, 0.f));
	if (Identity) { Fighter->EquipWeapon(Identity->Weapon, true); }
	const UBWSettings* Settings = UBWSettings::Get();
	if (bPlayer && Settings) { Fighter->SetGear(Settings->Lethal, Settings->Tactical, true); }
	else { Fighter->SetGear(FBWData::RandomGear(BWSlot::Lethal), FBWData::RandomGear(BWSlot::Tactical), true); }
	return Fighter;
}

ABWBotController* ABWGameMode::AddFighter(int32 Team, const FString& Name, const FVector& Floor, float Yaw, EBWDifficulty Skill, float Toughness)
{
	ABWBotController* Bot = GetWorld()->SpawnActor<ABWBotController>();
	if (!Bot) { return nullptr; }
	Bot->SetSkill(Skill);
	Bot->Outfit = Team == BWTeam::Home ? 1 : 2;
	if (ABWPlayerState* State = Bot->GetPlayerState<ABWPlayerState>())
	{
		State->SetPlayerName(Name);
		State->ResetMatch();
		State->Team = Team;
		State->Weapon = BotWeapon();
	}
	ABWCharacter* Fighter = SpawnFighterAt(Bot, FTransform(FRotator(0.f, Yaw, 0.f), Floor), Skill);
	if (!Fighter)
	{
		Bot->Destroy();
		return nullptr;
	}
	Fighter->Toughness = Toughness;
	Bots.Add(Bot);
	return Bot;
}

void ABWGameMode::PutPlayer(const FVector& Floor, float Yaw)
{
	if (APlayerController* Player = GetWorld()->GetFirstPlayerController()) { SpawnFighterAt(Player, FTransform(FRotator(0.f, Yaw, 0.f), Floor), Options.Difficulty); }
}

void ABWGameMode::DropBot(ABWBotController* Bot)
{
	if (!Bot) { return; }
	Bots.Remove(Bot);
	if (ABWCharacter* Body = Cast<ABWCharacter>(Bot->GetPawn()))
	{
		// Leaving on their own two feet.
		Fighters.Remove(Body);
		Bot->UnPossess();
		Body->Destroy();
	}
	Bot->SetLifeSpan(1.f);		// not at once: whoever told us about a death may still be using it
}

void ABWGameMode::CompleteStory()
{
	if (UBWSettings* Settings = UBWSettings::Get())
	{
		Settings->MissionsOpen = FMath::Clamp(FMath::Max(Settings->MissionsOpen, Options.Mission + 2), 1, FMath::Max(1, FBWStoryBook::Get().Missions.Num()));
		Settings->SaveSettings();
	}
	FinishMatch();
}

float ABWGameMode::GetRespawnRemaining(const AController* Who) const
{
	if (IsStory()) { return Story ? Story->GetRetryIn() : 0.f; }
	for (const FPendingSpawn& P : Pending)
	{
		if (P.Who.Get() == Who) { return FMath::Max(0.f, P.Time - GetWorld()->GetTimeSeconds()); }
	}
	return 0.f;
}

TArray<ABWPlayerState*> ABWGameMode::GetStandings() const
{
	TArray<ABWPlayerState*> Out;
	if (const APlayerController* Player = GetWorld()->GetFirstPlayerController())
	{
		if (ABWPlayerState* State = Player->GetPlayerState<ABWPlayerState>()) { Out.Add(State); }
	}
	for (const AController* Bot : Bots)
	{
		if (ABWPlayerState* State = Bot ? Bot->GetPlayerState<ABWPlayerState>() : nullptr) { Out.Add(State); }
	}
	Out.StableSort([](const ABWPlayerState& A, const ABWPlayerState& B) { return A.Kills != B.Kills ? A.Kills > B.Kills : A.Deaths < B.Deaths; });
	return Out;
}

int32 ABWGameMode::GetPlayerResult() const
{
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	const ABWPlayerState* Mine = Player ? Player->GetPlayerState<ABWPlayerState>() : nullptr;
	if (!Mine) { return 0; }
	if (IsStory()) { return Story && Story->IsComplete() ? 1 : -1; }
	if (IsTeamGame()) { return FMath::Sign(TeamScores[BWTeam::Home] - TeamScores[BWTeam::Away]); }
	int32 BestOther = 0;
	for (const ABWPlayerState* S : GetStandings())
	{
		if (S != Mine) { BestOther = FMath::Max(BestOther, S->Kills); }
	}
	return FMath::Sign(Mine->Kills - BestOther);
}

void ABWGameMode::SpawnQuads()
{
	for (int32 i = 0; i < Yard->Quads.Num(); ++i)
	{
		const FTransform& Spot = Yard->Quads[i];
		if (ABWQuad* Quad = GetWorld()->SpawnActor<ABWQuad>(Spot.GetLocation(), Spot.Rotator()))
		{
			Quad->SetHome(Spot, Yard->RideKinds.IsValidIndex(i) ? Yard->RideKinds[i] : EBWRide::Quad, Quads.Num());
			Quads.Add(Quad);
		}
	}
}

void ABWGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Now = GetWorld()->GetTimeSeconds();

	if (Phase == EBWMatchPhase::Countdown)
	{
		const int32 Left = FMath::CeilToInt(GetCountdown());
		if (Left < LastBeep && Left > 0)
		{
			LastBeep = Left;
			if (const UBWAssets* Assets = UBWAssets::Get(this)) { Assets->Play2D(this, Assets->CountdownBeep, 0.6f); }
		}
		if (Now >= PhaseEndTime)
		{
			SetPhase(EBWMatchPhase::Playing, Options.TimeLimit);
			if (const UBWAssets* Assets = UBWAssets::Get(this)) { Assets->Play2D(this, Assets->CountdownBeep, 0.8f, 1.5f); }
		}
	}
	else if (Phase == EBWMatchPhase::Playing)
	{
		if (Now >= PhaseEndTime)
		{
			FinishMatch();
			return;
		}
		if (Yard)
		{
			const TArray<TObjectPtr<ABWCharacter>> Everyone = Fighters;
			for (ABWCharacter* Fighter : Everyone)
			{
				if (!Fighter || !Fighter->IsAlive() || Fighter->GetActorLocation().Z > Yard->Abyss) { continue; }
				const UBWAssets* Assets = UBWAssets::Get(this);
				if (Yard->bSea && Assets) { Assets->PlayAt(this, Assets->RandomOf(Assets->Splashes), Fighter->GetActorLocation(), 1.f, 1.f, true); }
				Fighter->Perish(EBWCause::Fall);
			}
		}
		for (int32 i = Pending.Num() - 1; i >= 0; --i)
		{
			if (Now < Pending[i].Time) { continue; }
			AController* Who = Pending[i].Who.Get();
			Pending.RemoveAt(i);
			if (Who) { SpawnFighter(Who); }
		}
	}
}

void ABWGameMode::ReportHit(ABWCharacter* Shooter, ABWCharacter* Victim, bool bKilled, bool bHeadshot)
{
	if (!Shooter || Shooter == Victim) { return; }		// your own grenade
	if (ABWPlayerController* Player = Shooter ? Cast<ABWPlayerController>(Shooter->GetController()) : nullptr) { Player->OnLandedHit(bKilled, bHeadshot); }
	if (ABWBotController* Bot = Victim ? Cast<ABWBotController>(Victim->GetController()) : nullptr) { Bot->OnShotBy(Shooter); }
}

void ABWGameMode::ReportKill(ABWCharacter* Killer, ABWCharacter* Victim, bool bHeadshot, EBWCause Cause)
{
	if (!Victim) { return; }
	AController* VictimController = Victim->GetController();
	ABWPlayerState* VictimState = VictimController ? VictimController->GetPlayerState<ABWPlayerState>() : nullptr;
	ABWPlayerState* KillerState = Killer && Killer != Victim && Killer->GetController() ? Killer->GetController()->GetPlayerState<ABWPlayerState>() : nullptr;
	if (VictimState)
	{
		++VictimState->Deaths;
		VictimState->Streak = 0;
	}
	if (KillerState)
	{
		++KillerState->Kills;
		KillerState->Headshots += bHeadshot ? 1 : 0;
		KillerState->BestStreak = FMath::Max(KillerState->BestStreak, ++KillerState->Streak);
		if (IsTeamGame() && KillerState->Team != BWTeam::None) { ++TeamScores[KillerState->Team]; }
	}
	if (ABWPlayerController* Player = Cast<ABWPlayerController>(GetWorld()->GetFirstPlayerController()))
	{
		Player->OnKillReported(KillerState, VictimState, Killer ? Killer->GetWeapon() : EBWWeapon::Carbine, bHeadshot, Cause);
	}
	if (VictimController)
	{
		VictimController->UnPossess();
		if (ABWPlayerController* Player = Cast<ABWPlayerController>(VictimController)) { Player->OnKilledBy(Killer, Victim); }
		if (IsStory())
		{
			if (Story) { Story->OnDown(VictimController, Killer); }
			return;
		}
		const float Wait = Options.RespawnDelay + (VictimController->IsPlayerController() ? 0.f : FMath::FRandRange(0.f, 1.5f));
		Pending.Add({ VictimController, (float)GetWorld()->GetTimeSeconds() + Wait });
	}
	if (KillerState && (IsTeamGame() ? GetTeamScore(KillerState->Team) : KillerState->Kills) >= Options.ScoreLimit) { FinishMatch(); }
}

void ABWGameMode::ReportNoise(ABWCharacter* Source, const FVector& Location, float Radius)
{
	if (Radius <= 0.f) { return; }
	for (AController* C : Bots)
	{
		ABWBotController* Bot = Cast<ABWBotController>(C);
		const APawn* Pawn = Bot ? Bot->GetPawn() : nullptr;
		if (Pawn && Pawn != Source && FVector::DistSquared(Pawn->GetActorLocation(), Location) < FMath::Square(Radius)) { Bot->OnNoise(Source, Location); }
	}
	if (Radius > 1500.f)
	{
		if (ABWPlayerController* Player = Cast<ABWPlayerController>(GetWorld()->GetFirstPlayerController())) { Player->OnGunfire(Source, Radius < 2500.f); }
	}
}

void ABWGameMode::GrenadeOut(ABWGrenade* Grenade, bool bLive)
{
	if (bLive) { Grenades.AddUnique(Grenade); }
	else { Grenades.Remove(Grenade); }
}

void ABWGameMode::FireOut(ABWFire* Fire, bool bLive)
{
	if (bLive) { Fires.AddUnique(Fire); }
	else { Fires.Remove(Fire); }
}

void ABWGameMode::ReportDazed(ABWCharacter* Victim, ABWCharacter* By)
{
	if (ABWBotController* Bot = Victim ? Cast<ABWBotController>(Victim->GetController()) : nullptr) { Bot->OnDazed(By); }
}

void ABWGameMode::ReportBulletPath(ABWCharacter* Shooter, const FVector& From, const FVector& To)
{
	if (ABWPlayerController* Player = Cast<ABWPlayerController>(GetWorld()->GetFirstPlayerController()))
	{
		if (!Shooter || Shooter->GetController() == Player || !Player->PlayerCameraManager) { return; }
		const FVector Ear = Player->PlayerCameraManager->GetCameraLocation();
		const FVector Closest = FMath::ClosestPointOnSegment(Ear, From, To);
		if (FVector::Dist(Closest, Ear) < 170.f && FVector::Dist(From, Ear) > 500.f)
		{
			if (const UBWAssets* Assets = UBWAssets::Get(this)) { Assets->PlayAt(this, Assets->RandomOf(Assets->Whiz), Closest, 0.8f); }
		}
	}
}

void ABWGameMode::FinishMatch()
{
	if (Phase == EBWMatchPhase::Finished) { return; }
	Pending.Reset();
	GetWorldSettings()->SetTimeDilation(0.25f);
	if (const UBWAssets* Assets = UBWAssets::Get(this)) { Assets->Play2D(this, Assets->MatchEnd, 0.9f); }
	SetPhase(EBWMatchPhase::Finished, 0.f);
}
