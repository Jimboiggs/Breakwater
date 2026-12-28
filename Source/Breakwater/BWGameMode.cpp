#include "BWGameMode.h"
#include "BWAssets.h"
#include "BWBotController.h"
#include "BWCareer.h"
#include "BWEffects.h"
#include "BWExplosive.h"
#include "BWGrenade.h"
#include "BWPlayerCharacter.h"
#include "BWPlayerController.h"
#include "BWPoint.h"
#include "BWQuad.h"
#include "BWRewards.h"
#include "BWSettings.h"
#include "BWStory.h"
#include "BWTarget.h"
#include "BWYard.h"
#include "Breakwater.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/WorldSettings.h"
#include "Kismet/GameplayStatics.h"

static constexpr float SweepLasts = 25.f;
static constexpr float TallyEvery = 4.f;		// seconds between points for each place held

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
	Here = FName(*UGameplayStatics::GetCurrentLevelName(this, true));
	Yard = ABWYard::Get(this);
	if (Yard)
	{
		SpawnLastUsed.Init(-100.f, Yard->Spawns.Num());
		GetWorld()->GetSubsystem<UBWNavGrid>()->Build(Yard->HalfExtent, Yard->Ceiling, Yard->Spawns, Yard->Passes);
		SpawnQuads();
	}
	else
	{
		UE_LOG(LogBreakwater, Error, TEXT("This level has no BWYard actor, so there is nowhere to spawn. Run 2_BuildContent.bat."));
	}
	ABWEffects::Get(this);
}

void ABWGameMode::EndPlay(const EEndPlayReason::Type Reason)
{
	SaveCareer();
	Super::EndPlay(Reason);
}

void ABWGameMode::SaveCareer()
{
	UBWCareer& Career = UBWCareer::Get();
	if (PlayedFrom > 0.f && !IsRange()) { Career.AddTime(FMath::Max(0.f, (float)GetWorld()->GetTimeSeconds() - PlayedFrom)); }
	PlayedFrom = 0.f;
	Career.Save();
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
	if (IsRange())
	{
		// No clock, no score, nobody to wait for.
		Options.TimeLimit = 360000.f;
		Options.ScoreLimit = 1000000;
		SetTargets();
		if (Player) { SpawnFighterAt(Player, Yard->Spawns[0], Options.Difficulty); }
		SetPhase(EBWMatchPhase::Playing, Options.TimeLimit);
		return;
	}
	if (IsGunGame()) { Options.ScoreLimit = FBWData::Ladder().Num() + 1; }
	if (IsDomination()) { SetPoints(); }
	SpawnBots();
	SetPhase(EBWMatchPhase::Countdown, 3.f);
	LastBeep = 4;
	if (Player) { SpawnFighter(Player); }
	for (AController* Bot : Bots) { SpawnFighter(Bot); }
}

void ABWGameMode::ReturnToMenu()
{
	SaveCareer();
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
	const TArray<TObjectPtr<ABWSmoke>> Drifting = Smokes;
	for (ABWSmoke* Smoke : Drifting)
	{
		if (Smoke) { Smoke->Destroy(); }
	}
	Smokes.Reset();
	const TArray<TObjectPtr<ABWDrone>> Flying = Drones;
	for (ABWDrone* Drone : Flying)
	{
		if (Drone) { Drone->Destroy(); }
	}
	Drones.Reset();
	if (ABWAirstrike* Coming = Strike.Get()) { Coming->Destroy(); }
	Strike = nullptr;
	Sweeps.Reset();
	ClearPoints();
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

// ---------------------------------------------------------------- places worth holding

void ABWGameMode::ClearPoints()
{
	for (ABWPoint* Point : Points)
	{
		if (Point) { Point->Destroy(); }
	}
	Points.Reset();
	for (ABWTarget* Plate : Plates)
	{
		if (Plate) { Plate->Destroy(); }
	}
	Plates.Reset();
}

void ABWGameMode::SetPoints()
{
	TArray<FVector> Places = Yard->Points;
	if (Places.Num() < 3)
	{
		// A map without any marked: one at each end and one in between.
		TArray<FVector> Spots = Yard->Hotspots;
		Spots.Sort([](const FVector& P, const FVector& Q) { return P.X < Q.X; });
		if (Spots.Num() < 3) { return; }
		Places = { Spots[0], Spots[Spots.Num() / 2], Spots.Last() };
	}
	for (int32 i = 0; i < 3; ++i)
	{
		if (ABWPoint* Point = GetWorld()->SpawnActor<ABWPoint>(Places[i], FRotator(0.f, 40.f * i, 0.f)))
		{
			Point->SetLetter(i);
			Points.Add(Point);
		}
	}
	NextTally = 0.f;
}

void ABWGameMode::SetTargets()
{
	for (const FBWRangeTarget& Each : Yard->Targets)
	{
		if (ABWTarget* Plate = GetWorld()->SpawnActor<ABWTarget>(Each.Spot.GetLocation(), Each.Spot.Rotator()))
		{
			Plate->SetUp(Each.Slide, Each.Speed);
			Plates.Add(Plate);
		}
	}
}

/** What the player calls a side. */
static bool IsPlayerSide(const UWorld* World, int32 Team)
{
	const APlayerController* Player = World->GetFirstPlayerController();
	const ABWPlayerState* Mine = Player ? Player->GetPlayerState<ABWPlayerState>() : nullptr;
	return Mine && Mine->Team == Team;
}

void ABWGameMode::ReportPointTaken(ABWPoint* Point)
{
	const bool bOurs = IsPlayerSide(GetWorld(), Point->GetHolder());
	for (const ABWCharacter* Who : Fighters)
	{
		if (!Who || Who->Team != Point->GetHolder() || !Point->Covers(Who) || !Who->GetController()) { continue; }
		if (ABWPlayerState* State = Who->GetController()->GetPlayerState<ABWPlayerState>()) { ++State->Captures; }
		if (Who->IsPlayerControlled()) { UBWCareer::Get().AddCapture(); }
	}
	if (ABWPlayerController* Player = Cast<ABWPlayerController>(GetWorld()->GetFirstPlayerController()))
	{
		Player->Notify(FString::Printf(TEXT("%s %s"), bOurs ? TEXT("WE HAVE TAKEN") : TEXT("THEY HAVE TAKEN"), Point->GetLabel()), FString(), bOurs ? EBWTone::Good : EBWTone::Bad);
	}
	if (const UBWAssets* Assets = UBWAssets::Get(this)) { Assets->Play2D(this, bOurs ? Assets->PointTaken : Assets->PointLost, 0.6f); }
}

void ABWGameMode::ReportPointLost(ABWPoint* Point, int32 By)
{
	if (!IsPlayerSide(GetWorld(), By)) { return; }
	if (ABWPlayerController* Player = Cast<ABWPlayerController>(GetWorld()->GetFirstPlayerController())) { Player->Notify(FString::Printf(TEXT("LOSING %s"), Point->GetLabel()), FString(), EBWTone::Bad); }
}

void ABWGameMode::TickPoints()
{
	const float Now = GetWorld()->GetTimeSeconds();
	if (NextTally <= 0.f) { NextTally = Now + TallyEvery; }
	if (Now < NextTally) { return; }
	NextTally = Now + TallyEvery;
	for (const ABWPoint* Point : Points)
	{
		if (Point && Point->GetHolder() != BWTeam::None) { ++TeamScores[Point->GetHolder()]; }
	}
	if (FMath::Max(TeamScores[0], TeamScores[1]) >= Options.ScoreLimit && TeamScores[0] != TeamScores[1]) { FinishMatch(); }
}

// ---------------------------------------------------------------- killstreak rewards

int32 ABWGameMode::CostOf(EBWReward Reward) const
{
	if (!Options.bRoof) { return FBWData::Reward(Reward).Kills; }
	// Under a roof the airstrike goes, and the drones take its place.
	return Reward == EBWReward::Airstrike ? 0 : Reward == EBWReward::Drones ? FBWData::Reward(EBWReward::Airstrike).Kills : FBWData::Reward(Reward).Kills;
}

void ABWGameMode::Earn(AController* Who, ABWPlayerState* State)
{
	++State->Run;
	int32 Top = 0;
	for (int32 i = 0; i < (int32)EBWReward::Count; ++i)
	{
		const EBWReward Reward = (EBWReward)i;
		const int32 Cost = CostOf(Reward);
		Top = FMath::Max(Top, Cost);
		if (Cost <= 0 || State->Run != Cost) { continue; }
		++State->Held[i];
		if (ABWPlayerController* Player = Cast<ABWPlayerController>(Who)) { Player->OnRewardEarned(Reward); }
		else if (ABWBotController* Bot = Cast<ABWBotController>(Who)) { Bot->OnRewardEarned(); }
	}
	if (State->Run >= Top) { State->Run = 0; }		// and round again
}

bool ABWGameMode::CallReward(AController* Who, EBWReward Reward, const FVector& Target)
{
	ABWPlayerState* State = Who ? Who->GetPlayerState<ABWPlayerState>() : nullptr;
	ABWCharacter* Body = Who ? Cast<ABWCharacter>(Who->GetPawn()) : nullptr;
	if (!IsPlaying() || !HasRewards() || !State || !Body || !Body->IsAlive() || State->Held[(int32)Reward] <= 0) { return false; }
	const bool bMine = Who->IsPlayerController();
	const bool bOurs = bMine || (State->Team != BWTeam::None && IsPlayerSide(GetWorld(), State->Team));
	const float Now = GetWorld()->GetTimeSeconds();
	FString Line;
	switch (Reward)
	{
	case EBWReward::Uav:
	{
		FSweep& Sweep = Sweeps.AddDefaulted_GetRef();
		Sweep.Owner = Who;
		Sweep.Team = State->Team;
		Sweep.Until = Now + SweepLasts;
		NextSweep = 0.f;
		Line = bOurs ? TEXT("UAV OVERHEAD") : TEXT("ENEMY UAV OVERHEAD");
		break;
	}
	case EBWReward::Airstrike:
	{
		if (Strike.IsValid() || CostOf(Reward) <= 0) { return false; }		// one at a time
		ABWAirstrike* Coming = GetWorld()->SpawnActor<ABWAirstrike>();
		if (!Coming) { return false; }
		Coming->Begin(Body, Target, Target - Body->GetActorLocation());
		Strike = Coming;
		for (AController* C : Bots)
		{
			if (ABWBotController* Bot = Cast<ABWBotController>(C)) { Bot->OnStrike(Coming); }
		}
		Line = bOurs ? TEXT("AIRSTRIKE ON ITS WAY") : TEXT("ENEMY AIRSTRIKE. GET UNDER COVER");
		break;
	}
	case EBWReward::Drones:
	default:
	{
		const FVector Way = Body->GetActorForwardVector();
		const FVector Side = Body->GetActorRightVector();
		for (int32 i = 0; i < 3; ++i)
		{
			// Over your head, as high as the ceiling allows.
			const FVector From = Body->GetEyeLocation() + Way * 40.f + Side * (i - 1) * 45.f;
			FHitResult Hit;
			FCollisionQueryParams Params(SCENE_QUERY_STAT(BWDroneStart), false, Body);
			FVector At = From + FVector(0.f, 0.f, 90.f);
			if (GetWorld()->LineTraceSingleByChannel(Hit, Body->GetEyeLocation(), At, ECC_Visibility, Params)) { At = Body->GetEyeLocation() + FVector(0.f, 0.f, 8.f + i * 4.f); }
			if (ABWDrone* Drone = GetWorld()->SpawnActor<ABWDrone>(At, Way.Rotation())) { Drone->Begin(Body, 0.8f + 0.35f * i); }
		}
		Line = bOurs ? TEXT("HUNTER DRONES OUT") : TEXT("ENEMY DRONES. SHOOT THEM DOWN");
		break;
	}
	}
	--State->Held[(int32)Reward];
	if (ABWPlayerController* Player = Cast<ABWPlayerController>(GetWorld()->GetFirstPlayerController())) { Player->Notify(Line, bMine ? FString() : State->GetPlayerName(), bOurs ? EBWTone::Good : EBWTone::Bad); }
	if (const UBWAssets* Assets = UBWAssets::Get(this)) { Assets->Play2D(this, Assets->RandomOf(Assets->Radio), 0.5f); }
	return true;
}

float ABWGameMode::GetUavTime(const ABWPlayerState* For) const
{
	const float Now = GetWorld()->GetTimeSeconds();
	float Best = 0.f;
	for (const FSweep& Sweep : Sweeps)
	{
		const AController* Sender = Sweep.Owner.Get();
		if (!For || !Sender || (Sender->PlayerState != For && (Sweep.Team == BWTeam::None || Sweep.Team != For->Team))) { continue; }
		Best = FMath::Max(Best, Sweep.Until - Now);
	}
	return Best;
}

void ABWGameMode::TickRewards()
{
	const float Now = GetWorld()->GetTimeSeconds();
	Sweeps.RemoveAll([Now](const FSweep& S) { return Now >= S.Until || !S.Owner.IsValid(); });
	if (!Sweeps.Num() || Now < NextSweep) { return; }
	NextSweep = Now + 1.7f;
	ABWPlayerController* Player = Cast<ABWPlayerController>(GetWorld()->GetFirstPlayerController());
	if (Player && GetUavTime(Player->GetPlayerState<ABWPlayerState>()) > 0.f) { Player->OnSweep(); }
	for (AController* C : Bots)
	{
		ABWBotController* Bot = Cast<ABWBotController>(C);
		const ABWCharacter* Body = Bot ? Cast<ABWCharacter>(Bot->GetPawn()) : nullptr;
		if (!Body || !Body->IsAlive() || GetUavTime(Bot->GetPlayerState<ABWPlayerState>()) <= 0.f) { continue; }
		ABWCharacter* Nearest = nullptr;
		float Best = 6000.f;
		for (ABWCharacter* Other : Fighters)
		{
			if (!Other || !Other->IsAlive() || !Other->IsEnemyOf(Body)) { continue; }
			const float Distance = (float)FVector::Dist(Other->GetActorLocation(), Body->GetActorLocation());
			if (Distance < Best)
			{
				Best = Distance;
				Nearest = Other;
			}
		}
		if (Nearest) { Bot->OnTip(Nearest->GetActorLocation()); }
	}
}

bool ABWGameMode::IsSmokeBetween(const FVector& From, const FVector& To) const
{
	for (const ABWSmoke* Smoke : Smokes)
	{
		if (Smoke && Smoke->Blocks(From, To)) { return true; }
	}
	return false;
}

float ABWGameMode::GetSmokeAt(const FVector& Eye) const
{
	float Deepest = 0.f;
	for (const ABWSmoke* Smoke : Smokes) { Deepest = Smoke ? FMath::Max(Deepest, Smoke->Depth(Eye)) : Deepest; }
	return Deepest;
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
		if (!bOpening)
		{
			// Near a place your side holds, and not on top of one they do.
			float Pull = 0.f;
			for (const ABWPoint* Point : Points)
			{
				if (!Point || Point->GetHolder() == BWTeam::None) { continue; }
				const float Off = (float)FVector::Dist2D(Point->GetActorLocation(), At);
				if (Point->GetHolder() == Team) { Pull = FMath::Max(Pull, FMath::GetMappedRangeValueClamped(FVector2D(900.f, 4000.f), FVector2D(1500.f, 0.f), Off)); }
				else { Score -= FMath::GetMappedRangeValueClamped(FVector2D(500.f, 2600.f), FVector2D(1500.f, 0.f), Off); }
			}
			Score += Pull;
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
	Arm(Fighter, Identity, true);
	if (IsGunGame())
	{
		Fighter->EmptyPockets();
		return Fighter;
	}
	const UBWSettings* Settings = UBWSettings::Get();
	if (bPlayer && Settings) { Fighter->SetGear(Settings->Lethal, Settings->Tactical, true); }
	else { Fighter->SetGear(FBWData::RandomGear(BWSlot::Lethal), FBWData::RandomGear(BWSlot::Tactical), true); }
	return Fighter;
}

void ABWGameMode::Arm(ABWCharacter* Fighter, const ABWPlayerState* Who, bool bInstant)
{
	if (!Fighter || !Who) { return; }
	if (!IsGunGame())
	{
		Fighter->EquipWeapon(Who->Weapon, bInstant);
		return;
	}
	const TArray<EBWWeapon>& Guns = FBWData::Ladder();
	Fighter->Rearm(Guns[FMath::Clamp(Who->Rung, 0, Guns.Num() - 1)], Who->Rung >= Guns.Num(), bInstant);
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
	Out.StableSort([this](const ABWPlayerState& A, const ABWPlayerState& B) { return ScoreOf(&A) != ScoreOf(&B) ? ScoreOf(&A) > ScoreOf(&B) : A.Kills != B.Kills ? A.Kills > B.Kills : A.Deaths < B.Deaths; });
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
		if (S != Mine) { BestOther = FMath::Max(BestOther, ScoreOf(S)); }
	}
	return FMath::Sign(ScoreOf(Mine) - BestOther);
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
			PlayedFrom = Now;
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
		TickRewards();
		if (IsDomination())
		{
			TickPoints();
			if (!IsPlaying()) { return; }
		}
		if (IsRange())
		{
			// Help yourself.
			const APlayerController* Player = GetWorld()->GetFirstPlayerController();
			ABWCharacter* Shooter = Player ? Cast<ABWCharacter>(Player->GetPawn()) : nullptr;
			if (Shooter && !Shooter->IsThrowing() && (Shooter->GetGearLeft(BWSlot::Lethal) <= 0 || Shooter->GetGearLeft(BWSlot::Tactical) <= 0)) { Shooter->SetGear(Shooter->GetGear(BWSlot::Lethal), Shooter->GetGear(BWSlot::Tactical), true); }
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
	AController* KillerMind = Killer && Killer != Victim ? Killer->GetMind() : nullptr;		// who may be dead by now
	ABWPlayerState* KillerState = KillerMind ? KillerMind->GetPlayerState<ABWPlayerState>() : nullptr;
	const EBWWeapon Gun = Killer ? Killer->GetWeapon() : EBWWeapon::Carbine;
	UBWCareer& Career = UBWCareer::Get();
	if (VictimState)
	{
		++VictimState->Deaths;
		VictimState->Streak = 0;
		VictimState->Run = 0;
		if (VictimController->IsPlayerController() && !IsRange()) { Career.AddDeath(Here); }
	}
	if (KillerState)
	{
		++KillerState->Kills;
		KillerState->Headshots += bHeadshot ? 1 : 0;
		KillerState->BestStreak = FMath::Max(KillerState->BestStreak, ++KillerState->Streak);
		if (IsTeamGame() && !IsDomination() && KillerState->Team != BWTeam::None) { ++TeamScores[KillerState->Team]; }
		if (KillerMind->IsPlayerController() && !IsRange()) { Career.AddKill(Here, Gun, Cause, bHeadshot, KillerState->Streak); }
		if (HasRewards() && Cause != EBWCause::Airstrike && Cause != EBWCause::Drone) { Earn(KillerMind, KillerState); }		// rewards don't pay for more rewards
		if (IsGunGame())
		{
			// A blow with the gun sets whoever took it back one.
			if (Cause == EBWCause::Melee && VictimState) { VictimState->Rung = FMath::Max(0, VictimState->Rung - 1); }
			++KillerState->Rung;
			if (KillerState->Rung < Options.ScoreLimit && Killer->IsAlive())
			{
				Arm(Killer, KillerState, false);
				if (ABWPlayerController* Player = Cast<ABWPlayerController>(KillerMind)) { Player->OnGunUp(KillerState->Rung); }
			}
		}
	}
	if (ABWPlayerController* Player = Cast<ABWPlayerController>(GetWorld()->GetFirstPlayerController()))
	{
		Player->OnKillReported(KillerState, VictimState, Gun, bHeadshot, Cause);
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
	if (KillerState && !IsDomination() && (IsTeamGame() ? GetTeamScore(KillerState->Team) : ScoreOf(KillerState)) >= Options.ScoreLimit) { FinishMatch(); }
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

void ABWGameMode::SmokeOut(ABWSmoke* Smoke, bool bLive)
{
	if (bLive) { Smokes.AddUnique(Smoke); }
	else { Smokes.Remove(Smoke); }
}

void ABWGameMode::DroneOut(ABWDrone* Drone, bool bLive)
{
	if (bLive) { Drones.AddUnique(Drone); }
	else { Drones.Remove(Drone); }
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
	if (!IsStory() && !IsRange()) { UBWCareer::Get().AddMatch(Here, GetPlayerResult()); }
	SaveCareer();
	GetWorldSettings()->SetTimeDilation(0.25f);
	if (const UBWAssets* Assets = UBWAssets::Get(this)) { Assets->Play2D(this, Assets->MatchEnd, 0.9f); }
	SetPhase(EBWMatchPhase::Finished, 0.f);
}
