#include "BWReplay.h"
#include "Breakwater.h"
#include "BWGameState.h"
#include "BWPlayerController.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"

static constexpr double FramesPerSecond = 30.0;
static constexpr double Remembers = 7.0;		// seconds

ABWStandIn::ABWStandIn(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
	bReplicates = false;
	bAlwaysRelevant = false;
	bStandIn = true;
	AutoPossessAI = EAutoPossessAI::Disabled;
}

void ABWStandIn::BeginPlay()
{
	Super::BeginPlay();
	SetActorEnableCollision(false);
	GetCharacterMovement()->DisableMovement();
}

ABWReplay::ABWReplay()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;		// once everybody is where they are going to be this frame
}

// ---------------------------------------------------------------- filming

void ABWReplay::Note(const ABWCharacter* Who, EBWWeapon Gun, const TArray<FVector_NetQuantize>& Ends)
{
	const ABWPlayerController* Player = Who && Who->GetWorld() ? Cast<ABWPlayerController>(Who->GetWorld()->GetFirstPlayerController()) : nullptr;
	ABWReplay* Mine = Player ? Player->GetReplay() : nullptr;
	if (!Mine) { return; }
	FShot& New = Mine->Shots.AddDefaulted_GetRef();
	New.Time = Who->GetWorld()->GetTimeSeconds();
	New.Who = Who;
	New.Gun = Gun;
	New.Ends = Ends;
}

void ABWReplay::Film()
{
	const double Now = GetWorld()->GetTimeSeconds();
	const ABWGameState* Match = ABWGameState::Get(this);
	if (!Match || Now < NextFrame) { return; }
	NextFrame = FMath::Max(NextFrame + 1.0 / FramesPerSecond, Now - 0.02);
	for (ABWCharacter* Who : Match->GetFighters())
	{
		if (!Who || !Who->IsAlive()) { continue; }
		FFilm* Known = FilmOf(Who);
		FFilm& Mine = Known ? *Known : Films.AddDefaulted_GetRef();
		if (!Known)
		{
			Mine.Who = Who;
			Mine.Outfit = Who->OutfitIndex;
			Mine.Team = Who->Team;
		}
		FFrame& New = Mine.Frames.AddDefaulted_GetRef();
		New.Time = Now;
		New.Pose = Who->MakePose();
		New.bRiding = Who->IsSeated();
	}
	for (FFilm& Each : Films)
	{
		int32 Old = 0;
		while (Each.Frames.IsValidIndex(Old) && Now - Each.Frames[Old].Time > Remembers) { ++Old; }
		if (Old > 0) { Each.Frames.RemoveAt(0, Old, EAllowShrinking::No); }
	}
	Films.RemoveAll([](const FFilm& F) { return F.Frames.Num() == 0; });
	Shots.RemoveAll([Now](const FShot& S) { return Now - S.Time > Remembers; });
}

bool ABWReplay::FFilm::Find(double Time, FBWPose& Out) const
{
	if (Frames.Num() < 2 || Time < Frames[0].Time || Time > Frames.Last().Time + 0.05) { return false; }
	int32 Next = 1;
	while (Next < Frames.Num() - 1 && Frames[Next].Time < Time) { ++Next; }
	const FFrame& A = Frames[Next - 1];
	const FFrame& B = Frames[Next];
	if (A.bRiding || B.bRiding) { return false; }
	const float T = FMath::Clamp((float)((Time - A.Time) / FMath::Max(B.Time - A.Time, 0.001)), 0.f, 1.f);
	auto Turn = [T](uint16 X, uint16 Y)
	{
		const double Start = FRotator::DecompressAxisFromShort(X);
		return FRotator::CompressAxisToShort(Start + FRotator::NormalizeAxis(FRotator::DecompressAxisFromShort(Y) - Start) * T);
	};
	Out = B.Pose;
	Out.Feet = FMath::Lerp(FVector(A.Pose.Feet), FVector(B.Pose.Feet), (double)T);
	Out.Velocity = FMath::Lerp(FVector(A.Pose.Velocity), FVector(B.Pose.Velocity), (double)T);
	Out.Yaw = Turn(A.Pose.Yaw, B.Pose.Yaw);
	Out.Pitch = Turn(A.Pose.Pitch, B.Pose.Pitch);
	return true;
}

// ---------------------------------------------------------------- playing it back

bool ABWReplay::CanShow(const ABWCharacter* Killer, const ABWCharacter* Victim) const
{
	const FFilm* Theirs = FilmOf(Killer);
	const FFilm* Yours = FilmOf(Victim);
	if (!Theirs || !Yours || Killer == Victim || Theirs->Frames.Num() < 30 || Yours->Frames.Num() < 30) { return false; }
	// Nobody in a vehicle: there is no film of those.
	for (const FFilm* Each : { Theirs, Yours })
	{
		for (const FFrame& F : Each->Frames)
		{
			if (F.bRiding) { return false; }
		}
	}
	return true;
}

ABWStandIn* ABWReplay::Place(FFilm& Part)
{
	FBWPose First;
	if (Part.Actor.IsValid() || Part.bFell || !Part.Find(At, First)) { return Part.Actor.Get(); }
	const FTransform Spot(FRotator(0.f, (float)FRotator::DecompressAxisFromShort(First.Yaw), 0.f), FVector(First.Feet) + FVector(0.f, 0.f, 90.f));
	ABWStandIn* New = GetWorld()->SpawnActorDeferred<ABWStandIn>(ABWStandIn::StaticClass(), Spot, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!New) { return nullptr; }
	New->OutfitIndex = Part.Outfit;
	New->Team = Part.Team;
	New->FinishSpawning(Spot);
	Part.Actor = New;
	return New;
}

void ABWReplay::Begin(ABWPlayerController* InWatcher, ABWCharacter* Killer, ABWCharacter* Victim)
{
	End();
	const FFilm* Yours = FilmOf(Victim);
	if (!InWatcher || !Yours) { return; }
	Watcher = InWatcher;
	Doer = Killer;
	Done = Victim;
	Fell = Yours->Frames.Last().Time;
	To = Fell + After;
	From = FMath::Max(Fell - Before, FMath::Max(Yours->Frames[0].Time, FilmOf(Killer)->Frames[0].Time) + 0.05);
	At = From;
	Script = Shots.FilterByPredicate([this](const FShot& S) { return S.Time >= From && S.Time <= To; });
	NextShot = 0;
	// The two of you, and whoever else was near enough to matter.
	const FVector Middle = FVector(Yours->Frames.Last().Pose.Feet);
	Troupe = Films;
	Troupe.RemoveAll([&](const FFilm& F) { return !F.Who.IsValid() || F.Frames.Last().Time < From || FVector::Dist(FVector(F.Frames.Last().Pose.Feet), Middle) > 6000.0; });
	Troupe.Sort([&](const FFilm& A, const FFilm& B)
	{
		auto Rank = [&](const FFilm& F) { return F.Who == Doer ? -2.0 : F.Who == Done ? -1.0 : FVector::Dist(FVector(F.Frames.Last().Pose.Feet), Middle); };
		return Rank(A) < Rank(B);
	});
	if (Troupe.Num() > 9) { Troupe.SetNum(9); }
	bShowing = Troupe.Num() >= 2 && Troupe[0].Who == Doer && Troupe[1].Who == Done;
	if (bShowing) { Play(0.f); }
}

void ABWReplay::End()
{
	bShowing = false;
	for (FFilm& Each : Troupe)
	{
		if (ABWStandIn* Actor = Each.Actor.Get()) { Actor->Destroy(); }
	}
	Troupe.Reset();
	Script.Reset();
	if (Watcher.IsValid()) { Watcher->HiddenActors.Reset(); }
}

void ABWReplay::Play(float DeltaSeconds)
{
	const ABWGameState* Match = ABWGameState::Get(this);
	const double Now = GetWorld()->GetTimeSeconds();
	if (!Watcher.IsValid() || !Match)
	{
		End();
		return;
	}
	// The last moments go by more slowly.
	At += DeltaSeconds * (At > Fell - 0.45 ? 0.5 : 1.0);
	if (At >= To)
	{
		End();
		return;
	}
	// Whoever is really here stays out of the picture. New arrivals too, so it is done afresh each time.
	Watcher->HiddenActors.Reset();
	for (ABWCharacter* Who : Match->GetFighters()) { Watcher->HiddenActors.Add(Who); }

	for (FFilm& Each : Troupe)
	{
		ABWStandIn* Actor = Place(Each);
		if (!Actor || Each.bFell) { continue; }
		FBWPose Pose;
		if (Each.Find(At, Pose))
		{
			Pose.Time = (float)Now;
			Actor->TakePose(Pose);
			continue;
		}
		if (At <= Each.Frames.Last().Time) { continue; }
		// The film stops because they did.
		Each.bFell = true;
		const ABWCharacter* Real = Each.Who.Get();
		if (!Real || Real->IsAlive())
		{
			Actor->Destroy();
			continue;
		}
		Actor->bAlive = false;
		Actor->Collapse(Real->Death.Bone, Real->Death.Way, Real->Death.Cause);
	}
	while (Script.IsValidIndex(NextShot) && Script[NextShot].Time <= At)
	{
		const FShot& Shot = Script[NextShot++];
		const FFilm* Part = Troupe.FindByPredicate([&Shot](const FFilm& F) { return F.Who.Get() == Shot.Who.Get(); });
		ABWStandIn* Actor = Part && !Part->bFell ? Part->Actor.Get() : nullptr;
		if (Actor && Shot.Ends.Num()) { Actor->ShowShot(Shot.Gun, Shot.Ends); }
	}
}

void ABWReplay::Tick(float DeltaSeconds)
{
	BW_TIME(ReplayTick);
	Super::Tick(DeltaSeconds);
	Film();
	if (bShowing) { Play(DeltaSeconds); }
}

void ABWReplay::GetView(FVector& OutLocation, FRotator& OutRotation, float& OutFOV) const
{
	FBWPose Pose;
	const FFilm* Lead = Troupe.Num() ? &Troupe[0] : nullptr;
	const FFilm* Fallen = Troupe.Num() > 1 ? &Troupe[1] : nullptr;
	// If they died as well, stay with the last place they were.
	if (!Lead || (!Lead->Find(At, Pose) && !Lead->Find(Lead->Frames.Last().Time, Pose))) { return; }
	const bool bLow = (Pose.Doing & BWDoing::Crouch) != 0;
	const bool bAim = (Pose.Doing & BWDoing::Aim) != 0;
	const FBWWeaponSpec& Gun = FBWData::Weapon(Pose.Weapon);
	const FVector Eye = FVector(Pose.Feet) + FVector(0.f, 0.f, bLow ? 104.f : 164.f);
	FRotator View((float)FRotator::NormalizeAxis(FRotator::DecompressAxisFromShort(Pose.Pitch)), (float)FRotator::DecompressAxisFromShort(Pose.Yaw), 0.f);
	const FVector Wanted = Eye + FRotationMatrix(View).TransformVector(bAim ? FVector(-72.f, 30.f, 9.f) : FVector(-125.f, 44.f, 16.f));
	FHitResult Hit;
	OutLocation = Wanted;
	if (GetWorld()->SweepSingleByObjectType(Hit, Eye, Wanted, FQuat::Identity, FCollisionObjectQueryParams(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_WorldDynamic)), FCollisionShape::MakeSphere(11.f), FCollisionQueryParams(SCENE_QUERY_STAT(BWReplay), false))) { OutLocation = Hit.Location; }
	// Lean a little towards where you were, so that you are in the picture even if they threw something round a corner.
	FBWPose Yours;
	if (Fallen && (Fallen->Find(At, Yours) || Fallen->Find(Fallen->Frames.Last().Time, Yours)))
	{
		const FRotator Off = ((FVector(Yours.Feet) + FVector(0.f, 0.f, 100.f)) - OutLocation).Rotation();
		const FRotator Gap = (Off - View).GetNormalized();
		const float Lean = FMath::Abs((float)Gap.Yaw) < 60.f ? 0.35f : 0.f;
		View += FRotator(Gap.Pitch * Lean, Gap.Yaw * Lean, 0.f);
	}
	OutRotation = View;
	OutFOV = !bAim ? 82.f : Gun.bScoped ? 34.f : 62.f;
}
