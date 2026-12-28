#include "BWStory.h"
#include "BWAssets.h"
#include "BWBotController.h"
#include "BWCharacter.h"
#include "BWExplosive.h"
#include "BWGameMode.h"
#include "BWPlayerController.h"
#include "BWQuad.h"
#include "BWYard.h"
#include "Breakwater.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

// ---------------------------------------------------------------- reading the book

using FJson = TSharedPtr<FJsonObject>;

static FVector ReadPlace(const FJson& From, const TCHAR* Field)
{
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (!From->TryGetArrayField(Field, List) || List->Num() < 3) { return FVector::ZeroVector; }
	return FVector((*List)[0]->AsNumber(), (*List)[1]->AsNumber(), (*List)[2]->AsNumber());
}

static TArray<FString> ReadTexts(const FJson& From, const TCHAR* Field)
{
	TArray<FString> Out;
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (From->TryGetArrayField(Field, List))
	{
		for (const TSharedPtr<FJsonValue>& V : *List) { Out.Add(V->AsString()); }
	}
	return Out;
}

static TArray<FBWLine> ReadLines(const FJson& From, const TCHAR* Field)
{
	TArray<FBWLine> Out;
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (From->TryGetArrayField(Field, List))
	{
		for (const TSharedPtr<FJsonValue>& V : *List)
		{
			const TArray<TSharedPtr<FJsonValue>>* Pair = nullptr;
			if (V->TryGetArray(Pair) && Pair->Num() >= 2) { Out.Add({ (*Pair)[0]->AsString(), (*Pair)[1]->AsString() }); }
		}
	}
	return Out;
}

static float ReadNumber(const FJson& From, const TCHAR* Field, float Usual)
{
	double Number = 0.0;
	return From->TryGetNumberField(Field, Number) ? (float)Number : Usual;
}

static TArray<FBWWave> ReadWaves(const FJson& From, const TCHAR* Field)
{
	TArray<FBWWave> Out;
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (!From->TryGetArrayField(Field, List)) { return Out; }
	for (const TSharedPtr<FJsonValue>& V : *List)
	{
		const FJson W = V->AsObject();
		if (!W) { continue; }
		FBWWave& Wave = Out.AddDefaulted_GetRef();
		Wave.Count = FMath::Clamp(FMath::RoundToInt32(ReadNumber(W, TEXT("count"), 3.f)), 1, 12);
		Wave.At = ReadPlace(W, TEXT("at"));
		Wave.Spread = ReadNumber(W, TEXT("spread"), 500.f);
		Wave.Delay = ReadNumber(W, TEXT("delay"), 0.f);
		Wave.Tough = FMath::Max(0.2f, ReadNumber(W, TEXT("tough"), 1.f));
		Wave.Sharper = FMath::RoundToInt32(ReadNumber(W, TEXT("sharper"), 0.f));
		W->TryGetBoolField(TEXT("hunt"), Wave.bHunt);
		W->TryGetStringField(TEXT("name"), Wave.Name);
	}
	return Out;
}

const FBWStoryBook& FBWStoryBook::Get()
{
	static const FBWStoryBook Book = []
	{
		FBWStoryBook B;
		FString Text;
		FJson Root;
		if (!FFileHelper::LoadFileToString(Text, *(FPaths::ProjectContentDir() / TEXT("UI/Story.json")))) { B.Problem = TEXT("Content/UI/Story.json is missing."); }
		else if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root) { B.Problem = TEXT("Content/UI/Story.json has a mistake in it, so the story can't be read."); }
		else
		{
			Root->TryGetStringField(TEXT("title"), B.Title);
			const TArray<TSharedPtr<FJsonValue>>* Listed = nullptr;
			if (Root->TryGetArrayField(TEXT("missions"), Listed))
			{
				for (const TSharedPtr<FJsonValue>& V : *Listed)
				{
					const FJson M = V->AsObject();
					if (!M) { continue; }
					FBWMission& Mission = B.Missions.AddDefaulted_GetRef();
					M->TryGetStringField(TEXT("level"), Mission.Level);
					M->TryGetStringField(TEXT("title"), Mission.Title);
					M->TryGetStringField(TEXT("where"), Mission.Where);
					Mission.Brief = ReadTexts(M, TEXT("brief"));
					Mission.Ending = ReadTexts(M, TEXT("ending"));
					Mission.Squad = ReadTexts(M, TEXT("squad"));
					Mission.Start = ReadPlace(M, TEXT("start"));
					Mission.StartYaw = ReadNumber(M, TEXT("yaw"), 0.f);
					const TArray<TSharedPtr<FJsonValue>>* Steps = nullptr;
					if (!M->TryGetArrayField(TEXT("objectives"), Steps)) { continue; }
					for (const TSharedPtr<FJsonValue>& W : *Steps)
					{
						const FJson O = W->AsObject();
						if (!O) { continue; }
						FBWObjective& Goal = Mission.Objectives.AddDefaulted_GetRef();
						FString Kind;
						O->TryGetStringField(TEXT("goal"), Kind);
						Goal.Goal = Kind == TEXT("clear") ? EBWGoal::Clear : Kind == TEXT("hold") ? EBWGoal::Hold : Kind == TEXT("use") ? EBWGoal::Use : Kind == TEXT("destroy") ? EBWGoal::Destroy : EBWGoal::Reach;
						O->TryGetStringField(TEXT("text"), Goal.Text);
						O->TryGetStringField(TEXT("verb"), Goal.Verb);
						Goal.At = ReadPlace(O, TEXT("at"));
						O->TryGetStringField(TEXT("leaves"), Goal.Leaves);
						O->TryGetStringField(TEXT("joins"), Goal.Joins);
						const TArray<TSharedPtr<FJsonValue>>* Places = nullptr;
						if (O->TryGetArrayField(TEXT("places"), Places))
						{
							for (const TSharedPtr<FJsonValue>& P : *Places)
							{
								const TArray<TSharedPtr<FJsonValue>>* Three = nullptr;
								if (P->TryGetArray(Three) && Three->Num() >= 3) { Goal.Places.Add(FVector((*Three)[0]->AsNumber(), (*Three)[1]->AsNumber(), (*Three)[2]->AsNumber())); }
							}
						}
						Goal.Radius = ReadNumber(O, TEXT("radius"), Goal.Goal == EBWGoal::Use ? 190.f : 260.f);
						Goal.Seconds = ReadNumber(O, TEXT("seconds"), Goal.Goal == EBWGoal::Hold ? 45.f : 3.f);
						Goal.Every = ReadNumber(O, TEXT("every"), 0.f);
						Goal.Waves = ReadWaves(O, TEXT("waves"));
						Goal.More = ReadWaves(O, TEXT("more"));
						Goal.Say = ReadLines(O, TEXT("say"));
						Goal.Then = ReadLines(O, TEXT("then"));
					}
				}
			}
			if (!B.Missions.Num()) { B.Problem = TEXT("Content/UI/Story.json has no missions in it."); }
		}
		if (!B.Problem.IsEmpty()) { UE_LOG(LogBreakwater, Error, TEXT("%s"), *B.Problem); }
		return B;
	}();
	return Book;
}

const FBWMission* FBWStoryBook::Mission(int32 Index)
{
	const TArray<FBWMission>& All = Get().Missions;
	return All.IsValidIndex(Index) ? &All[Index] : nullptr;
}

int32 FBWStoryBook::MapOf(int32 Index)
{
	const FBWMission* M = Mission(Index);
	return M ? FBWData::Maps().IndexOfByPredicate([M](const FBWMapInfo& Map) { return M->Level == Map.Level; }) : INDEX_NONE;
}

// ---------------------------------------------------------------- running a mission

ABWStory::ABWStory()
{
	PrimaryActorTick.bCanEverTick = true;
}

float ABWStory::Now() const
{
	return GetWorld()->GetTimeSeconds();
}

ABWCharacter* ABWStory::GetPlayer() const
{
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	ABWCharacter* Body = Player ? Cast<ABWCharacter>(Player->GetPawn()) : nullptr;
	return Body && Body->IsAlive() ? Body : nullptr;
}

const FBWObjective* ABWStory::GetObjective() const
{
	const FBWMission* M = GetMission();
	return M && bBegun && M->Objectives.IsValidIndex(Step) ? &M->Objectives[Step] : nullptr;
}

bool ABWStory::Begin(int32 InMission)
{
	Mode = GetWorld()->GetAuthGameMode<ABWGameMode>();
	MissionIndex = InMission;
	const FBWMission* M = GetMission();
	if (!Mode || !M || !M->Objectives.Num()) { return false; }
	Company = M->Squad;
	Checkpoint = M->Start;
	CheckpointYaw = M->StartYaw;
	Step = 0;
	Mode->PutPlayer(Checkpoint, CheckpointYaw);
	PutSquad(Checkpoint, CheckpointYaw);
	bBegun = true;
	StartObjective(0);
	return true;
}

void ABWStory::Retry()
{
	if (!Mode || bComplete) { return; }
	RetryAt = 0.f;
	Pending.Reset();
	Lines.Reset();
	bTalking = false;
	Enemies.Reset();
	Squad.Reset();
	Leaving.Reset();
	Mode->ClearFighters();
	Mode->PutPlayer(Checkpoint, CheckpointYaw);
	PutSquad(Checkpoint, CheckpointYaw);
	StartObjective(Step);
}

void ABWStory::StartObjective(int32 Index)
{
	const FBWMission* M = GetMission();
	Step = Index;
	Progress = 0.f;
	Turn = 0;
	StepStarted = Now();
	Targets.Reset();
	const FBWObjective* Goal = GetObjective();
	if (!M || !Goal)
	{
		// That was the last one. Let whatever is being said finish first.
		bComplete = true;
		FinishAt = Now() + 2.5f;
		return;
	}
	NextMore = Now() + Goal->Every;
	Queue(Goal->Say);
	for (const FBWWave& Wave : Goal->Waves)
	{
		if (Wave.Delay > 0.f) { Pending.Add({ Wave, Now() + Wave.Delay }); }
		else { Send(Wave); }
	}
	if (Goal->Goal == EBWGoal::Destroy)
	{
		for (TActorIterator<ABWExplosive> It(GetWorld()); It; ++It)
		{
			const FVector Here = It->GetActorLocation();
			if (!It->IsA<ABWQuad>() && Goal->Places.ContainsByPredicate([&Here, Goal](const FVector& P) { return FVector::Dist2D(Here, P) < Goal->Radius; })) { Targets.Add(*It); }
		}
		if (!Targets.Num()) { UE_LOG(LogBreakwater, Warning, TEXT("Story: nothing to destroy for \"%s\""), *Goal->Text); }
	}
}

void ABWStory::FinishObjective()
{
	const FBWObjective* Goal = GetObjective();
	if (!Goal) { return; }
	const TArray<FBWLine> Said = Goal->Then;
	if (!Goal->Leaves.IsEmpty())
	{
		Company.Remove(Goal->Leaves);
		for (ABWBotController* Bot : Squad)
		{
			const APlayerState* State = Bot ? Bot->GetPlayerState<APlayerState>() : nullptr;
			if (State && State->GetPlayerName() == Goal->Leaves) { Leaving.Add({ Bot, Now() + 9.f }); }
		}
	}
	if (!Goal->Joins.IsEmpty())
	{
		Posted.Add({ Goal->Joins, Goal->At });
		AddWarden(Goal->Joins, Goal->At, 0.f, false);
	}
	if (const UBWAssets* Assets = UBWAssets::Get(this)) { Assets->Play2D(this, Assets->CountdownBeep, 0.5f, 1.5f); }

	// Dying from here on brings you back to this spot, as long as it is somewhere you can stand.
	if (const ABWCharacter* Me = GetPlayer())
	{
		const UBWNavGrid* Grid = GetWorld()->GetSubsystem<UBWNavGrid>();
		FVector Floor;
		if (Grid && Grid->Nearest(Me->GetActorLocation(), Floor, 300.f) && FMath::Abs(Floor.Z + 90.f - Me->GetActorLocation().Z) < 130.f)
		{
			Checkpoint = Floor;
			CheckpointYaw = Me->GetControlRotation().Yaw;
			CheckpointAt = Now();
		}
	}
	Queue(Said);
	StartObjective(Step + 1);
}

bool ABWStory::FindPlace(const FVector& Centre, float Spread, bool bOutOfSight, FVector& Out) const
{
	const UBWNavGrid* Grid = GetWorld()->GetSubsystem<UBWNavGrid>();
	const ABWCharacter* Me = GetPlayer();
	if (!Grid) { return false; }
	bool bAny = false;
	for (int32 Try = 0; Try < 24; ++Try)
	{
		FVector P;
		if (!Grid->RandomNear(Centre, 0.f, Spread, P) || FMath::Abs(P.Z - Centre.Z) > 140.f) { continue; }
		bool bCrowded = false;
		for (const ABWCharacter* Other : Mode->GetFighters())
		{
			if (Other && Other->IsAlive() && FVector::Dist(Other->GetActorLocation(), P + FVector(0.f, 0.f, 90.f)) < 110.f) { bCrowded = true; }
		}
		if (bCrowded) { continue; }
		Out = P;
		bAny = true;
		if (!bOutOfSight || !Me) { return true; }
		// Nobody should pop up in front of you, and only a fair way off where you could turn round and see them.
		const FVector To = P + FVector(0.f, 0.f, 120.f) - Me->GetEyeLocation();
		if (To.Size() < 500.f) { continue; }
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(BWStoryPlace), false, Me);
		if (GetWorld()->LineTraceSingleByChannel(Hit, Me->GetEyeLocation(), P + FVector(0.f, 0.f, 120.f), ECC_Visibility, Params)) { return true; }
	}
	return bAny;
}

void ABWStory::Send(const FBWWave& Wave)
{
	if (!Mode) { return; }
	const int32 Skill = FMath::Clamp((int32)Mode->GetOptions().Difficulty + Wave.Sharper, 0, (int32)EBWDifficulty::Count - 1);
	for (int32 i = 0; i < Wave.Count; ++i)
	{
		FVector Floor;
		if (!FindPlace(Wave.At, Wave.Spread, true, Floor))
		{
			UE_LOG(LogBreakwater, Warning, TEXT("Story: nowhere to stand near %s"), *Wave.At.ToString());
			continue;
		}
		ABWBotController* Bot = Mode->AddFighter(BWTeam::Away, Wave.Name.IsEmpty() ? FString(TEXT("Raider")) : Wave.Name, Floor, FMath::FRandRange(-180.f, 180.f), (EBWDifficulty)Skill, Wave.Tough);
		if (!Bot) { continue; }
		if (Wave.bHunt) { Bot->SetHunter(); }
		else { Bot->SetPost(Wave.At, FMath::Max(Wave.Spread, 250.f)); }
		Enemies.Add(Bot);
	}
}

void ABWStory::PutSquad(const FVector& Near, float Yaw)
{
	for (const FString& Name : Company) { AddWarden(Name, Near, Yaw, true); }
	for (const TPair<FString, FVector>& P : Posted) { AddWarden(P.Key, P.Value, 0.f, false); }
}

void ABWStory::AddWarden(const FString& Name, const FVector& Near, float Yaw, bool bFollows)
{
	FVector Floor;
	if (!Mode) { return; }
	if (!FindPlace(Near, 420.f, !bFollows, Floor)) { Floor = Near; }
	// They take a fair bit of punishment, because the story needs them.
	if (ABWBotController* Bot = Mode->AddFighter(BWTeam::Home, Name, Floor, Yaw, EBWDifficulty::Regular, 3.f))
	{
		if (bFollows) { Bot->SetFollower(); }
		else { Bot->SetPost(Near, 250.f); }
		Squad.Add(Bot);
	}
}

void ABWStory::TickSquad()
{
	ABWCharacter* Me = GetPlayer();
	const UBWNavGrid* Grid = GetWorld()->GetSubsystem<UBWNavGrid>();
	if (!Me || !Grid || !Mode) { return; }
	Squad.RemoveAll([](const TObjectPtr<ABWBotController>& B) { return !B; });
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	const FVector Eye = Me->GetEyeLocation();
	const FVector Ahead = Player ? Player->GetControlRotation().Vector() : FVector::ForwardVector;
	for (int32 i = Leaving.Num() - 1; i >= 0; --i)
	{
		ABWBotController* Bot = Leaving[i].Key.Get();
		APawn* Body = Bot ? Bot->GetPawn() : nullptr;
		// Gone the moment you look away, or before long in any case.
		if (Body && Now() < Leaving[i].Value && (Body->GetActorLocation() - Eye).GetSafeNormal().Dot(Ahead) > 0.5f && Player && Player->LineOfSightTo(Body)) { continue; }
		Leaving.RemoveAt(i);
		if (!Bot) { continue; }
		Squad.Remove(Bot);
		Mode->DropBot(Bot);
	}
	for (ABWBotController* Bot : Squad)
	{
		APawn* Body = Bot->GetPawn();
		if (!Body) { continue; }
		// Stairs and doorways are narrow. Friends can squeeze past each other.
		Body->MoveIgnoreActorAdd(Me);
		Me->MoveIgnoreActorAdd(Body);
		if (!Bot->IsFollower()) { continue; }
		const FVector To = Body->GetActorLocation() - Eye;
		if (To.Size() < 4200.f || Me->IsRiding()) { continue; }
		// Left far behind, perhaps by a quad bike. Catch up while nobody is looking.
		FVector Floor;
		if (!Grid->RandomNear(Me->GetActorLocation(), 500.f, 1100.f, Floor)) { continue; }
		const FVector There = Floor + FVector(0.f, 0.f, 95.f);
		if ((There - Eye).GetSafeNormal().Dot(Ahead) < 0.2f && To.GetSafeNormal().Dot(Ahead) < 0.5f) { Body->TeleportTo(There, Body->GetActorRotation()); }
	}
}

void ABWStory::OnDown(AController* Who, ABWCharacter* Killer)
{
	if (Who && Who->IsPlayerController())
	{
		++Falls;
		if (!bComplete) { RetryAt = Now() + 3.2f; }
		return;
	}
	ABWBotController* Bot = Cast<ABWBotController>(Who);
	if (!Bot) { return; }
	if (Enemies.Remove(Bot) > 0)
	{
		if (Killer && Killer->IsPlayerControlled()) { ++Kills; }
	}
	else { Squad.Remove(Bot); }
	Mode->DropBot(Bot);
}

int32 ABWStory::CountEnemies() const
{
	int32 Count = 0;
	for (const FLater& L : Pending) { Count += L.Wave.Count; }
	for (const ABWBotController* Bot : Enemies)
	{
		if (Bot && Bot->GetPawn()) { ++Count; }
	}
	return Count;
}

bool ABWStory::PlayerHolds(const FVector& Place, float Radius) const
{
	const ABWCharacter* Me = GetPlayer();
	return Me && FVector::Dist2D(Me->GetActorLocation(), Place) < Radius && FMath::Abs(Me->GetActorLocation().Z - 90.f - Place.Z) < 170.f;
}

bool ABWStory::CanUse() const
{
	const FBWObjective* Goal = GetObjective();
	const ABWCharacter* Me = GetPlayer();
	return Goal && Goal->Goal == EBWGoal::Use && Me && !Me->IsRiding() && PlayerHolds(Goal->At, Goal->Radius);
}

float ABWStory::GetProgress() const
{
	const FBWObjective* Goal = GetObjective();
	return Goal && (Goal->Goal == EBWGoal::Hold || Goal->Goal == EBWGoal::Use) ? FMath::Clamp(Progress / FMath::Max(0.1f, Goal->Seconds), 0.f, 1.f) : -1.f;
}

float ABWStory::GetRetryIn() const { return RetryAt > 0.f ? FMath::Max(0.f, RetryAt - Now()) : 0.f; }
float ABWStory::SinceObjective() const { return Now() - StepStarted; }
float ABWStory::SinceCheckpoint() const { return Now() - CheckpointAt; }

void ABWStory::GetMarkers(TArray<FVector>& Out) const
{
	Out.Reset();
	const FBWObjective* Goal = GetObjective();
	if (!Goal) { return; }
	if (Goal->Goal == EBWGoal::Clear)
	{
		// Point at the stragglers once there are only a few, so nobody has to go hunting for the last one.
		if (CountEnemies() > 3) { return; }
		for (const ABWBotController* Bot : Enemies)
		{
			if (const APawn* Body = Bot ? Bot->GetPawn() : nullptr) { Out.Add(Body->GetActorLocation() + FVector(0.f, 0.f, 40.f)); }
		}
	}
	else if (Goal->Goal == EBWGoal::Destroy)
	{
		for (const TWeakObjectPtr<ABWExplosive>& T : Targets)
		{
			if (T.IsValid() && !T->IsWrecked()) { Out.Add(T->GetActorLocation() + FVector(0.f, 0.f, 190.f)); }
		}
	}
	else { Out.Add(Goal->At + FVector(0.f, 0.f, 130.f)); }
}

void ABWStory::Queue(const TArray<FBWLine>& New)
{
	// Old chatter gives way, so nobody talks about something that is already over.
	if (Lines.Num() > 3) { Lines.RemoveAt(0, Lines.Num() - 1); }
	Lines.Append(New);
}

void ABWStory::TickTalk()
{
	if (bTalking && Now() >= LineEnds) { bTalking = false; }
	if (bTalking || !Lines.Num() || Now() < LineEnds + 0.35f) { return; }
	Current = Lines[0];
	Lines.RemoveAt(0);
	bTalking = true;
	LineEnds = Now() + Current.GetSeconds();
	const UBWAssets* Assets = UBWAssets::Get(this);
	if (Assets && Assets->Radio.Num()) { Assets->Play2D(this, Assets->RandomOf(Assets->Radio), 0.45f); }
}

void ABWStory::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Mode || !bBegun || !Mode->IsPlaying()) { return; }
	TickTalk();
	if (bComplete)
	{
		if (Now() >= FinishAt && !bTalking && !Lines.Num()) { Mode->CompleteStory(); }
		return;
	}
	Clock += DeltaSeconds;
	if (RetryAt > 0.f)
	{
		if (Now() >= RetryAt) { Retry(); }
		return;
	}
	for (int32 i = Pending.Num() - 1; i >= 0; --i)
	{
		if (Now() < Pending[i].Time) { continue; }
		const FBWWave Wave = Pending[i].Wave;
		Pending.RemoveAt(i);
		Send(Wave);
	}
	if (Now() >= NextSquad)
	{
		NextSquad = Now() + 1.f;
		TickSquad();
	}

	const FBWObjective* Goal = GetObjective();
	if (!Goal || !GetPlayer()) { return; }
	bool bDone = false;
	switch (Goal->Goal)
	{
	case EBWGoal::Reach:
		bDone = PlayerHolds(Goal->At, Goal->Radius);
		break;

	case EBWGoal::Clear:
		bDone = SinceObjective() > 1.f && CountEnemies() == 0;
		break;

	case EBWGoal::Hold:
		if (PlayerHolds(Goal->At, Goal->Radius)) { Progress += DeltaSeconds; }
		if (Goal->Every > 0.f && Goal->More.Num() && Now() >= NextMore && Goal->Seconds - Progress > 6.f)
		{
			NextMore = Now() + Goal->Every;
			if (CountEnemies() < 7) { Send(Goal->More[Turn++ % Goal->More.Num()]); }
		}
		bDone = Progress >= Goal->Seconds;
		break;

	case EBWGoal::Use:
	{
		const ABWPlayerController* Player = Cast<ABWPlayerController>(GetWorld()->GetFirstPlayerController());
		const bool bHeld = Player && CanUse() && (Player->IsInputKeyDown(EKeys::F) || Player->IsInputKeyDown(EKeys::Gamepad_DPad_Up));
		Progress = bHeld ? Progress + DeltaSeconds : FMath::Max(0.f, Progress - DeltaSeconds * 0.5f);
		bDone = Progress >= Goal->Seconds;
		break;
	}

	case EBWGoal::Destroy:
	{
		// Off the list for good, because wrecks get replaced after a while.
		Targets.RemoveAll([](const TWeakObjectPtr<ABWExplosive>& T) { return !T.IsValid() || T->IsWrecked(); });
		bDone = Targets.Num() == 0;
		break;
	}
	}
	if (bDone) { FinishObjective(); }
}
