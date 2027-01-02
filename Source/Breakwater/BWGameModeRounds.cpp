// The rules of the modes that are more than a score: hardpoint, infected, search and destroy, and survival.

#include "BWGameMode.h"
#include "BWBomb.h"
#include "BWBotController.h"
#include "BWCharacter.h"
#include "BWMovement.h"
#include "BWPlayerController.h"
#include "BWPoint.h"
#include "BWYard.h"
#include "Engine/World.h"

static constexpr float ZoneTime = 60.f;			// how long a hardpoint stays where it is
static constexpr float RoundTime = 120.f;		// search and destroy, before anything is planted
static constexpr float BetweenWaves = 20.f;

// ---------------------------------------------------------------- for all of them

float ABWGameMode::ReturnTime(const AController* Who) const
{
	const ABWPlayerState* State = Who ? Who->GetPlayerState<ABWPlayerState>() : nullptr;
	if (Is(EBWMode::Search) || Is(EBWMode::Survival) || Is(EBWMode::Royale)) { return -1.f; }
	return Is(EBWMode::Infected) ? 2.f : Options.RespawnDelay;
}

void ABWGameMode::ReportReady(AController* Who)
{
	for (FPendingSpawn& Each : Pending)
	{
		if (Each.Who.Get() == Who) { Each.Latest = 0.f; }
	}
}

void ABWGameMode::ReportPing(ABWPlayerController* By, const FVector& At, ABWCharacter* Who)
{
	const ABWPlayerState* State = By->GetPlayerState<ABWPlayerState>();
	if (!State || !State->bIn || !IsPlaying()) { return; }
	const ABWCharacter* Body = Cast<ABWCharacter>(By->GetPawn());
	ABWCharacter* Enemy = Who && Who->IsAlive() && Body && Who->IsEnemyOf(Body) ? Who : nullptr;
	for (ABWPlayerController* Player : People())
	{
		if (Player == By || (State->Team != BWTeam::None && Player->GetPlayerState<ABWPlayerState>()->Team == State->Team)) { Player->OnPing(At, Enemy, State->GetPlayerName()); }
	}
	if (State->Team == BWTeam::None) { return; }
	// Bots on the same side go and look, if they aren't busy.
	for (AController* C : Bots)
	{
		ABWBotController* Bot = Cast<ABWBotController>(C);
		const ABWPlayerState* Theirs = Bot ? Bot->GetPlayerState<ABWPlayerState>() : nullptr;
		if (Theirs && Theirs->Team == State->Team && Bot->GetPawn() && FVector::Dist(Bot->GetPawn()->GetActorLocation(), At) < 4500.0) { Bot->OnPing(At); }
	}
}

/** To everybody on one side, or to everybody. */
void ABWGameMode::TellAll(int32 Team, const FString& Line, const FString& Sub, EBWTone Tone, EBWCue Cue)
{
	for (ABWPlayerController* Player : People())
	{
		if (Team == BWTeam::None || Player->GetPlayerState<ABWPlayerState>()->Team == Team) { Player->Notify(Line, Sub, Tone, Cue); }
	}
}

static ABWPoint* MakePlace(UWorld* World, const FVector& At, int32 Letter, EBWPlace Kind, float Until)
{
	const FTransform Spot(FRotator(0.f, 40.f * Letter, 0.f), At);
	ABWPoint* Point = World->SpawnActorDeferred<ABWPoint>(ABWPoint::StaticClass(), Spot);
	if (!Point) { return nullptr; }
	Point->SetLetter(Letter, Kind, Until);
	Point->FinishSpawning(Spot);
	return Point;
}

// ---------------------------------------------------------------- hardpoint

void ABWGameMode::SetZones()
{
	const TArray<FVector> Places = FindPlaces();
	if (Places.Num() < 3) { return; }
	// The middle first, because it is as far for one side as for the other. Then the ends, and a couple more if there is room for them.
	Zones = { Places[1], Places[bSwapSides ? 0 : 2], Places[bSwapSides ? 2 : 0] };
	TArray<FVector> Spots = Yard->Hotspots;
	for (int32 i = Spots.Num() - 1; i > 0; --i) { Spots.Swap(i, FMath::RandRange(0, i)); }
	for (const FVector& Spot : Spots)
	{
		bool bApart = Zones.Num() < 5;
		for (const FVector& Other : Zones) { bApart &= FVector::Dist(Other, Spot) > 1500.0; }
		if (bApart) { Zones.Add(Spot); }
	}
	ZoneAt = -1;
	MoveZone();
}

void ABWGameMode::MoveZone()
{
	ClearPoints();
	ZoneAt = (ZoneAt + 1) % Zones.Num();
	const float Now = GetWorld()->GetTimeSeconds();
	MakePlace(GetWorld(), Zones[ZoneAt], 0, EBWPlace::Zone, Now + ZoneTime + (IsPlaying() ? 0.f : 3.f));
	NextStep = Now + 1.f;
}

void ABWGameMode::TickZone()
{
	const float Now = GetWorld()->GetTimeSeconds();
	const ABWPoint* Zone = GetPoints().Num() ? GetPoints()[0].Get() : nullptr;
	if (!Zone || !Zones.Num()) { return; }
	if (Now >= Zone->GetUntil())
	{
		MoveZone();
		TellAll(BWTeam::None, TEXT("THE ZONE HAS MOVED"), FString(), EBWTone::Plain, EBWCue::Lost);
		return;
	}
	if (Now < NextStep) { return; }
	NextStep = Now + 1.f;
	if (Zone->GetHolder() == BWTeam::None || Zone->IsContested()) { return; }
	++TeamScores[Zone->GetHolder()];
	Publish();
	if (TeamScores[Zone->GetHolder()] >= Options.ScoreLimit) { FinishMatch(); }
}

// ---------------------------------------------------------------- infected

void ABWGameMode::CountInfected()
{
	if (Phase != EBWMatchPhase::Playing && Phase != EBWMatchPhase::Countdown) { return; }
	int32 Sides[2] = {};
	for (const ABWPlayerState* State : Match().GetStandings())
	{
		if (State->Team == BWTeam::Home || State->Team == BWTeam::Away) { ++Sides[State->Team]; }
	}
	TeamScores[0] = Sides[0];
	TeamScores[1] = Sides[1];
	Publish();
	if (!bTurning) { return; }
	if (Sides[0] == 0) { FinishMatch(); }
	else if (Sides[1] == 0) { bTurning = false; }		// the only one has gone home, so it starts again
}

void ABWGameMode::TickInfected()
{
	const float Now = GetWorld()->GetTimeSeconds();
	if (bTurning) { return; }
	if (NextStep <= 0.f)
	{
		CountInfected();
		NextStep = Now + 7.f;
		TellAll(BWTeam::None, TEXT("SOMEBODY IS INFECTED"), TEXT("You will know who in a moment. Find somewhere to hold"), EBWTone::Plain, EBWCue::Radio);
		// Everybody else makes for somewhere they can defend, two or three together.
		TArray<FVector> Holds;
		for (int32 i = 0; i < 3 && Yard->Hotspots.Num(); ++i) { Holds.Add(Yard->Hotspots[FMath::RandRange(0, Yard->Hotspots.Num() - 1)]); }
		for (AController* C : Bots)
		{
			ABWBotController* Bot = Cast<ABWBotController>(C);
			if (Bot && Holds.Num() && FMath::FRand() < 0.75f) { Bot->SetPost(Holds[FMath::RandRange(0, Holds.Num() - 1)], 520.f); }
		}
	}
	if (Now < NextStep) { return; }
	NextStep = 0.f;
	TArray<ABWCharacter*> Able;
	for (ABWCharacter* Who : Fighters)
	{
		if (Who && Who->IsAlive() && Who->GetController() && Who->Team == BWTeam::Home) { Able.Add(Who); }
	}
	if (Able.Num() < 2) { return; }
	bTurning = true;
	ABWCharacter* First = Able[FMath::RandRange(0, Able.Num() - 1)];
	const FString Name = First->GetController()->PlayerState ? First->GetController()->PlayerState->GetPlayerName() : FString();
	First->Perish(EBWCause::Turned);
	TellAll(BWTeam::Home, FString::Printf(TEXT("%s IS INFECTED"), *Name.ToUpper()), TEXT("Don't let them near you"), EBWTone::Bad, EBWCue::Lost);
}

void ABWGameMode::Turn(AController* Who)
{
	ABWPlayerState* State = Who ? Who->GetPlayerState<ABWPlayerState>() : nullptr;
	if (!State) { return; }
	State->Team = BWTeam::Away;
	State->ForceNetUpdate();
	bTurning = true;
	if (ABWBotController* Bot = Cast<ABWBotController>(Who))
	{
		Bot->Outfit = 2;
		Bot->SetHunter();
	}
	else if (ABWPlayerController* Player = Cast<ABWPlayerController>(Who)) { Player->Notify(TEXT("YOU ARE INFECTED"), TEXT("You have a knife, and quicker legs. Get the rest of them"), EBWTone::Bad); }
	CountInfected();
	if (IsPlaying() && TeamScores[0] == 1)
	{
		TellAll(BWTeam::Home, TEXT("YOU ARE THE LAST ONE"), TEXT("Stay alive until the clock runs out"), EBWTone::Good, EBWCue::Radio);
		TellAll(BWTeam::Away, TEXT("ONE LEFT"), FString(), EBWTone::Good, EBWCue::Radio);
	}
}

// ---------------------------------------------------------------- search and destroy

void ABWGameMode::StartRound()
{
	++Round.Number;
	Round.bOver = false;
	Round.Winner = BWTeam::None;
	Round.Attackers = ((Round.Number - 1) / 2) % 2 == 0 ? BWTeam::Home : BWTeam::Away;		// two rounds each way
	Pending.Reset();
	ClearPoints();
	ClearField();
	SpawnLastUsed.Init(-100.f, Yard->Spawns.Num());
	SetPhase(EBWMatchPhase::Countdown, 5.f);

	// The two places furthest from where the attackers start, so that there is a map between them and the bomb sites.
	TArray<FVector> Places = FindPlaces();
	const bool bLow = (Round.Attackers == BWTeam::Home) != bSwapSides;		// the end ChooseSpawn gives them
	Places.Sort([bLow](const FVector& P, const FVector& Q) { return bLow ? P.X > Q.X : P.X < Q.X; });
	for (int32 i = 0; i < FMath::Min(2, Places.Num()); ++i) { MakePlace(GetWorld(), Places[i], i, EBWPlace::Site, 0.f); }

	for (ABWPlayerController* Each : People())
	{
		if (Each->GetPlayerState<ABWPlayerState>()->bIn) { SpawnFighter(Each); }
	}
	const TArray<TObjectPtr<AController>> Everyone = Bots;
	for (AController* Bot : Everyone) { SpawnFighter(Bot); }

	// Whoever carries it is as likely as not to be a person, if there are any on that side.
	TArray<ABWCharacter*> Able;
	for (ABWCharacter* Who : Fighters)
	{
		if (Who && Who->IsAlive() && Who->Team == Round.Attackers) { Able.Add(Who); }
	}
	if (Able.Num())
	{
		ABWCharacter* Carrier = Able[FMath::RandRange(0, Able.Num() - 1)];
		for (ABWCharacter* Who : Able)
		{
			if (Who->IsPlayerControlled() && FMath::FRand() < 0.35f) { Carrier = Who; }
		}
		if (ABWBomb* New = GetWorld()->SpawnActor<ABWBomb>()) { New->GiveTo(Carrier); }
	}
	for (ABWPlayerController* Player : People())
	{
		const bool bAttack = Player->GetPlayerState<ABWPlayerState>()->Team == Round.Attackers;
		Player->Notify(bAttack ? TEXT("PLANT THE BOMB AT A OR B") : TEXT("KEEP THEM AWAY FROM A AND B"), FString::Printf(TEXT("Round %d. One life each"), Round.Number), EBWTone::Plain, EBWCue::Radio);
	}
	const int32 LeftEnd = Round.Attackers;
	const int32 Site = FMath::RandRange(0, 1);
	for (AController* C : Bots)
	{
		ABWBotController* Bot = Cast<ABWBotController>(C);
		const ABWPlayerState* State = Bot ? Bot->GetPlayerState<ABWPlayerState>() : nullptr;
		// Attackers mostly go together. Defenders split up.
		if (State) { Bot->SetSite(State->Team == LeftEnd && FMath::FRand() < 0.8f ? Site : FMath::RandRange(0, 1)); }
	}
}

void ABWGameMode::EndRound(int32 Winner, const TCHAR* Why)
{
	if (Round.bOver || Phase != EBWMatchPhase::Playing) { return; }
	Round.bOver = true;
	Round.Winner = Winner;
	++TeamScores[Winner];
	NextStep = GetWorld()->GetTimeSeconds() + 5.f;
	if (ABWBomb* Bomb = GetBomb()) { Bomb->Retire(); }
	Publish();
	for (ABWPlayerController* Player : People())
	{
		const bool bOurs = Player->GetPlayerState<ABWPlayerState>()->Team == Winner;
		Player->Notify(bOurs ? TEXT("ROUND WON") : TEXT("ROUND LOST"), Why, bOurs ? EBWTone::Good : EBWTone::Bad, bOurs ? EBWCue::Taken : EBWCue::Lost);
	}
}

void ABWGameMode::CheckRound()
{
	if (Round.bOver || Phase != EBWMatchPhase::Playing || !Is(EBWMode::Search)) { return; }
	const ABWBomb* Bomb = GetBomb();
	const int32 Attack = Round.Attackers;
	const int32 Defend = 1 - Attack;
	if (Match().CountAlive(Defend) == 0) { EndRound(Attack, TEXT("Nobody is left to defend")); }
	else if (Match().CountAlive(Attack) == 0 && !(Bomb && Bomb->IsPlanted())) { EndRound(Defend, TEXT("Nobody is left to attack")); }
}

void ABWGameMode::TickSearch()
{
	const float Now = GetWorld()->GetTimeSeconds();
	if (Round.bOver)
	{
		if (Now < NextStep) { return; }
		if (FMath::Max(TeamScores[0], TeamScores[1]) >= Options.ScoreLimit) { FinishMatch(); }
		else { StartRound(); }
		return;
	}
	const ABWBomb* Bomb = GetBomb();
	if (Now >= PhaseEndTime && !(Bomb && Bomb->IsPlanted())) { EndRound(1 - Round.Attackers, TEXT("They ran out of time")); }
}

void ABWGameMode::ReportBomb(EBWBombStage Stage, ABWCharacter* By)
{
	const ABWBomb* Bomb = GetBomb();
	if (!Bomb || Round.bOver) { return; }
	const int32 Attack = Round.Attackers;
	const AController* Mind = By ? By->GetController() : nullptr;
	ABWPlayerState* State = Mind ? Mind->GetPlayerState<ABWPlayerState>() : nullptr;
	const FString Name = State ? State->GetPlayerName() : FString();
	switch (Stage)
	{
	case EBWBombStage::Carried:
		for (ABWPlayerController* Player : People())
		{
			if (Player == Mind) { Player->Notify(TEXT("YOU HAVE THE BOMB"), TEXT("Take it to A or B"), EBWTone::Good); }
			else if (Phase == EBWMatchPhase::Playing && Player->GetPlayerState<ABWPlayerState>()->Team == Attack) { Player->Notify(FString::Printf(TEXT("%s HAS THE BOMB"), *Name.ToUpper()), FString(), EBWTone::Plain); }
		}
		break;
	case EBWBombStage::Dropped:
		TellAll(Attack, TEXT("THE BOMB IS ON THE GROUND"), TEXT("Walk over it to pick it up"), EBWTone::Bad);
		break;
	case EBWBombStage::Planted:
		if (State) { ++State->Captures; }
		SetPhase(EBWMatchPhase::Playing, ABWBomb::FuseTime);		// the clock is the bomb's from here on
		TellAll(Attack, FString::Printf(TEXT("PLANTED AT %s"), Bomb->GetSite() == 0 ? TEXT("A") : TEXT("B")), TEXT("Keep them off it"), EBWTone::Good, EBWCue::Taken);
		TellAll(1 - Attack, FString::Printf(TEXT("PLANTED AT %s"), Bomb->GetSite() == 0 ? TEXT("A") : TEXT("B")), TEXT("Get there and defuse it"), EBWTone::Bad, EBWCue::Lost);
		break;
	case EBWBombStage::Defused:
		if (State) { ++State->Captures; }
		EndRound(1 - Attack, TEXT("The bomb was defused"));
		break;
	case EBWBombStage::Blown:
		EndRound(Attack, TEXT("The bomb went off"));
		break;
	}
}

// ---------------------------------------------------------------- survival

bool ABWGameMode::GoesDown(const ABWCharacter* Victim) const
{
	if (!Is(EBWMode::Survival) || !Victim || Victim->Team != BWTeam::Home || Victim->IsDown()) { return false; }
	// Only if there is anybody left who could help.
	for (const ABWCharacter* Mate : Fighters)
	{
		if (Mate && Mate != Victim && Mate->Team == BWTeam::Home && Mate->IsStanding()) { return true; }
	}
	return false;
}

void ABWGameMode::ReportDown(ABWCharacter* Victim, ABWCharacter* By)
{
	const APlayerState* State = Victim->GetPlayerState();
	for (ABWPlayerController* Player : People())
	{
		if (Player->GetPawn() != Victim) { Player->Notify(FString::Printf(TEXT("%s IS DOWN"), State ? *State->GetPlayerName().ToUpper() : TEXT("SOMEBODY")), TEXT("Get to them before it is too late"), EBWTone::Bad, EBWCue::Lost); }
	}
}

void ABWGameMode::ReportHelped(ABWCharacter* Who, ABWCharacter* By)
{
	ABWPlayerState* Helper = By && By->GetController() ? By->GetController()->GetPlayerState<ABWPlayerState>() : nullptr;
	if (!Helper) { return; }
	++Helper->Captures;
	if (ABWPlayerController* Player = Cast<ABWPlayerController>(Who->GetController())) { Player->Notify(TEXT("BACK ON YOUR FEET"), FString::Printf(TEXT("Thank %s"), *Helper->GetPlayerName()), EBWTone::Good, EBWCue::Taken); }
}

void ABWGameMode::CheckStanding()
{
	if (Phase != EBWMatchPhase::Playing || !Is(EBWMode::Survival)) { return; }
	for (const ABWCharacter* Who : Fighters)
	{
		if (Who && Who->Team == BWTeam::Home && Who->IsStanding()) { return; }
	}
	FinishMatch();
}

void ABWGameMode::BeginWave()
{
	const int32 Friends = People().Num();
	const bool bBig = FMath::Max(Yard->HalfExtent.X, Yard->HalfExtent.Y) > 9000.0;
	++Round.Number;
	Round.Next = 0.f;
	ToCome = FMath::Min(4 + Round.Number * 2 + 2 * (Friends - 1) + (bBig ? 2 : 0), 44);
	const bool bKnives = Round.Number % 5 == 0;
	Special = bKnives ? 0 : Round.Number / 4;
	NextArrival = 0.f;
	Round.Left = ToCome;
	Publish();
	TellAll(BWTeam::None, FString::Printf(TEXT("WAVE %d"), Round.Number), bKnives ? TEXT("Knives, and they run") : Special > 0 ? TEXT("Some of these take a lot of stopping") : FString::Printf(TEXT("%d of them"), ToCome), EBWTone::Bad, EBWCue::Radio);
}

void ABWGameMode::SendOne()
{
	ABWBotController* Bot = GetWorld()->SpawnActor<ABWBotController>();
	ABWPlayerState* State = Bot ? Bot->GetPlayerState<ABWPlayerState>() : nullptr;
	if (!State) { return; }
	const int32 Wave = Round.Number;
	const bool bKnives = Wave % 5 == 0;
	const bool bHeavy = Special > 0 && FMath::FRand() < (float)Special / FMath::Max(1, ToCome);
	const EBWDifficulty Skill = (EBWDifficulty)FMath::Clamp((int32)Options.Difficulty - 1 + Wave / 3, 0, (int32)EBWDifficulty::Count - 1);
	State->ResetMatch();
	State->Team = BWTeam::Away;
	State->SetPlayerName(bHeavy ? FString(TEXT("Heavy")) : Names.Num() ? Names[NextName++ % Names.Num()] : FString(TEXT("Raider")));
	// Early on they come with whatever they could find.
	static const EBWWeapon Poor[] = { EBWWeapon::Pistol, EBWWeapon::Revolver, EBWWeapon::SMG, EBWWeapon::Shotgun };
	static const EBWWeapon Good[] = { EBWWeapon::Carbine, EBWWeapon::Rifle, EBWWeapon::SMG, EBWWeapon::Shotgun, EBWWeapon::Marksman, EBWWeapon::Carbine };
	State->Weapon = bHeavy ? EBWWeapon::LMG : bKnives && FMath::FRand() < 0.75f ? EBWWeapon::Blade : Wave < 3 || FMath::FRand() < 0.2f ? Poor[FMath::RandRange(0, 3)] : Wave >= 7 && FMath::FRand() < 0.08f ? EBWWeapon::Launcher : Good[FMath::RandRange(0, 5)];
	Bot->SetSkill(Skill);
	Bot->Outfit = 2;
	Bots.Add(Bot);
	ABWCharacter* Body = SpawnFighterAt(Bot, ChooseSpawn(Bot), Skill);
	if (!Body)
	{
		DropBot(Bot);
		return;
	}
	Body->Toughness = (bHeavy ? 3.6f : 1.f) * (1.f + 0.05f * FMath::Max(0, Wave - 6));
	Bot->SetHunter();
	--ToCome;
	Special -= bHeavy ? 1 : 0;
}

void ABWGameMode::EndWave()
{
	const float Now = GetWorld()->GetTimeSeconds();
	TeamScores[0] = Round.Number;
	Round.Left = 0;
	Round.Next = Now + BetweenWaves;
	Publish();
	// Everybody up, everybody back, and everybody full again.
	TArray<AController*> Everyone;
	for (ABWPlayerController* Player : People())
	{
		if (Player->GetPlayerState<ABWPlayerState>()->bIn) { Everyone.Add(Player); }
	}
	for (AController* Bot : Bots) { Everyone.Add(Bot); }
	for (AController* Who : Everyone)
	{
		const ABWPlayerState* State = Who ? Who->GetPlayerState<ABWPlayerState>() : nullptr;
		if (!State || State->Team != BWTeam::Home) { continue; }
		ABWCharacter* Body = Cast<ABWCharacter>(Who->GetPawn());
		if (!Body || !Body->IsAlive())
		{
			SpawnFighter(Who);
			continue;
		}
		Body->PickUp(nullptr);
		Body->Refill();
	}
	TellAll(BWTeam::None, FString::Printf(TEXT("WAVE %d IS OVER"), Round.Number), TEXT("Full ammunition. The next one is in twenty seconds"), EBWTone::Good, EBWCue::Taken);
}

void ABWGameMode::TickSurvival()
{
	const float Now = GetWorld()->GetTimeSeconds();
	if (Round.Number == 0 && Round.Next <= 0.f)
	{
		Round.Next = Now + 8.f;
		Publish();
	}
	if (Round.Next > 0.f)
	{
		if (Now >= Round.Next) { BeginWave(); }
		return;
	}
	const int32 Here = Match().CountAlive(BWTeam::Away);
	const bool bBig = FMath::Max(Yard->HalfExtent.X, Yard->HalfExtent.Y) > 9000.0;
	const int32 AtOnce = FMath::Min(5 + Round.Number / 2 + People().Num(), bBig ? 16 : 11);
	if (ToCome > 0 && Here < AtOnce && Now >= NextArrival)
	{
		NextArrival = Now + FMath::FRandRange(0.5f, 1.3f);
		SendOne();
	}
	const int32 Left = ToCome + Match().CountAlive(BWTeam::Away);
	if (Left != Round.Left)
	{
		Round.Left = Left;
		Publish();
	}
	if (Left == 0) { EndWave(); }
}
