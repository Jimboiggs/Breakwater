#include "BWBotController.h"
#include "Breakwater.h"
#include "BWBomb.h"
#include "BWGameMode.h"
#include "BWGrenade.h"
#include "BWPoint.h"
#include "BWQuad.h"
#include "BWRewards.h"
#include "BWRoyale.h"
#include "BWYard.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"

static constexpr float ArriveDistance = 70.f;

ABWBotController::ABWBotController()
{
	PrimaryActorTick.bCanEverTick = true;
	bWantsPlayerState = true;
	bAttachToPawn = false;
	bSetControlRotationFromPawnOrientation = false;
	DriftSeed = FMath::FRandRange(0.f, 1000.f);
}

void ABWBotController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	Body = Cast<ABWCharacter>(InPawn);
	Target = nullptr;
	Memory.Reset();
	Path.Reset();
	SetPlan(EPlan::Roam);
	const float Now = GetWorld()->GetTimeSeconds();
	NextLook = Now + FMath::FRandRange(0.f, 0.12f);
	NextThink = Now + FMath::FRandRange(0.f, 0.2f);
	PauseUntil = 0.f;
	FleeUntil = 0.f;
	NoticedGrenade = -1.f;
	NextGrenade = Now + FMath::FRandRange(4.f, 14.f);
	NextQuiet = Now + FMath::FRandRange(2.f, 10.f);
	NoClimbUntil = 0.f;
	NextMelee = Now + 0.5f;
	RewardAt = -1.f;
	NextRide = Now + FMath::FRandRange(3.f, 30.f);
	Mount = nullptr;
	Heading = nullptr;
	Prize = nullptr;
	NextPrize = 0.f;
	NextLeg = 0.f;
	bFalling = false;
}

// ---------------------------------------------------------------- senses

bool ABWBotController::HasLine(const FVector& From, const FVector& To) const
{
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BWBotSight), false, Body);
	return !GetWorld()->LineTraceSingleByObjectType(Hit, From, To, FCollisionObjectQueryParams(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_WorldDynamic)), Params);
}

bool ABWBotController::CanSee(const ABWCharacter* Other, bool bAlreadyTracking) const
{
	const FVector Eye = Body->GetEyeLocation();
	const FVector To = Other->GetChestLocation() - Eye;
	const float Distance = To.Size();
	const ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>();
	// The dark and the rain are as bad for them as they are for you, until you fire.
	const bool bLit = Other->SecondsSinceShot() < 0.6f;
	const float Sight = Skill().ViewDistance * (!Mode || bLit ? 1.f : (Mode->GetOptions().IsDark() ? 0.55f : 1.f) * (Mode->GetOptions().IsWet() ? 0.8f : 1.f));
	if (Distance > Sight) { return false; }
	const float Facing = GetControlRotation().Vector().Dot(To / FMath::Max(Distance, 1.f));
	const float Needed = bAlreadyTracking ? 0.05f : Distance < 450.f ? -0.1f : 0.5f;		// about 120 degrees, wider when close
	if (Facing < Needed) { return false; }
	if (Mode && Mode->IsSmokeBetween(Eye, Other->GetChestLocation())) { return false; }
	return HasLine(Eye, Other->GetChestLocation()) || HasLine(Eye, Other->GetEyeLocation());
}

ABWBotController::FSighting& ABWBotController::Remember(ABWCharacter* Who)
{
	if (FSighting* Found = Memory.FindByPredicate([Who](const FSighting& S) { return S.Who.Get() == Who; })) { return *Found; }
	FSighting& New = Memory.AddDefaulted_GetRef();
	New.Who = Who;
	return New;
}

void ABWBotController::Look()
{
	BW_TIME(BotLook);
	const ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>();
	if (!Mode) { return; }
	const float Now = GetWorld()->GetTimeSeconds();
	if (Body->GetBlindness() > 0.3f)
	{
		for (FSighting& S : Memory) { S.bVisible = false; }
		return;
	}
	Memory.RemoveAll([Now](const FSighting& S) { return !S.Who.IsValid() || !S.Who->IsAlive() || Now - S.LastSeen > 12.f; });

	for (ABWCharacter* Other : Mode->GetFighters())
	{
		if (!Other || !Other->IsAlive() || !Other->IsEnemyOf(Body) || Other->GetDrop() == EBWDrop::Aboard) { continue; }
		const FSighting* Known = FindSighting(Other);
		const bool bTracked = Known && Known->bVisible;
		if (CanSee(Other, bTracked))
		{
			FSighting& S = Remember(Other);
			if (!S.bVisible) { S.FirstSeen = Now; }
			S.bVisible = true;
			S.LastSeen = Now;
			S.LastPlace = Other->GetActorLocation();
			S.LastVelocity = Other->GetVelocity();
		}
		else if (Known) { Remember(Other).bVisible = false; }
	}
}

void ABWBotController::OnNoise(ABWCharacter* Source, const FVector& Location)
{
	if (!Body || !Body->IsAlive() || !Source || Target.IsValid() || Plan == EPlan::Ride) { return; }
	const float Now = GetWorld()->GetTimeSeconds();
	const float Distance = FVector::Dist(Body->GetActorLocation(), Location);
	if (const ABWPoint* Point = Heading.Get(); Point && Point->Covers(Body) && Point->GetHolder() != Body->Team && Distance > 800.f) { return; }		// busy taking this place
	if (!Source->IsEnemyOf(Body))
	{
		// A team mate is shooting at somebody. Go and help, if it is near enough to matter.
		const ABWBotController* Friend = Cast<ABWBotController>(Source->GetController());
		const ABWCharacter* Theirs = Friend ? Friend->GetTarget() : nullptr;
		if (Plan == EPlan::Roam && Distance < 3000.f && Source->SecondsSinceShot() < 0.2f && FMath::FRand() < 0.04f + Skill().Aggression * 0.08f)
		{
			Curiosity = Theirs ? Theirs->GetActorLocation() + FMath::VRand() * FVector(400.f, 400.f, 0.f) : Location + Source->GetActorForwardVector() * 700.f;
			SetPlan(EPlan::Investigate);
			NextThink = Now + FMath::FRandRange(0.1f, 0.35f);
		}
		return;
	}
	const FVector Guess = Location + FMath::VRand() * FVector(1.f, 1.f, 0.f) * Distance * 0.12f;
	// Not every shot is worth walking towards.
	const bool bInterested = Distance < 1200.f || FMath::FRand() < 0.10f + Skill().Aggression * 0.12f;
	if (bInterested && (Plan == EPlan::Roam || (Plan == EPlan::Investigate && Now - PlanStarted > 2.f)))
	{
		Curiosity = Guess;
		SetPlan(EPlan::Investigate);
		NextThink = Now + FMath::FRandRange(0.1f, 0.35f);
	}
}

void ABWBotController::OnShotBy(ABWCharacter* Attacker)
{
	if (!Body || !Attacker || !Attacker->IsAlive() || !Attacker->IsEnemyOf(Body)) { return; }
	const float Now = GetWorld()->GetTimeSeconds();
	FSighting& S = Remember(Attacker);
	S.LastSeen = Now;
	S.LastPlace = Attacker->GetActorLocation();
	if (!Target.IsValid())
	{
		Target = Attacker;
		TrackTime = 0.f;
		const float Spread = Skill().AimError * 1.6f;
		AimOffset = FVector2D(FMath::FRandRange(-Spread, Spread), FMath::FRandRange(-Spread, Spread) * 0.6f);
		if (!Body->IsRiding()) { SetPlan(EPlan::Fight); }
	}
	NextThink = FMath::Min(NextThink, Now + 0.1f);
}

void ABWBotController::OnDazed(ABWCharacter* By)
{
	if (!Body || !Body->IsAlive()) { return; }
	const float Now = GetWorld()->GetTimeSeconds();
	const float Spread = Skill().AimError * 2.5f + 6.f;
	AimOffset = FVector2D(FMath::FRandRange(-Spread, Spread), FMath::FRandRange(-Spread, Spread) * 0.6f);
	OnTargetTime = 0.f;
	Body->SetTrigger(false);
	if (By && By != Body && FMath::FRand() < 0.5f)
	{
		// Knows roughly where it came from, and somebody will follow it in.
		Curiosity = By->GetActorLocation() + FMath::VRand() * FVector(350.f, 350.f, 0.f);
		if (Plan == EPlan::Roam) { SetPlan(EPlan::Investigate); }
	}
	NextThink = Now + 0.3f;
}

void ABWBotController::OnPing(const FVector& Place)
{
	if (!Body || !Body->IsStanding() || Body->IsUsing() || Target.IsValid() || Plan == EPlan::Ride || Plan == EPlan::Retreat || FMath::FRand() > 0.75f) { return; }
	Curiosity = Place + FMath::VRand() * FVector(220.f, 220.f, 0.f);
	SetPlan(EPlan::Investigate);
	NextThink = GetWorld()->GetTimeSeconds() + FMath::FRandRange(0.2f, 0.9f);
}

void ABWBotController::OnTip(const FVector& Place)
{
	if (!Body || !Body->IsAlive() || Target.IsValid() || Plan != EPlan::Roam || FMath::FRand() > 0.35f + 0.3f * Skill().Aggression) { return; }
	Curiosity = Place + FMath::VRand() * FVector(300.f, 300.f, 0.f);
	SetPlan(EPlan::Investigate);
}

void ABWBotController::OnStrike(const ABWAirstrike* Coming)
{
	// Everyone hears the call. Whoever is standing under it has a moment to do something about it.
	if (!Body || !Body->IsAlive() || !Coming) { return; }
	NextThink = GetWorld()->GetTimeSeconds() + Skill().ReactionTime * FMath::FRandRange(1.f, 2.5f);
}

void ABWBotController::OnRewardEarned()
{
	RewardAt = GetWorld()->GetTimeSeconds() + FMath::FRandRange(1.5f, 7.f);
}

void ABWBotController::TryReward()
{
	const float Now = GetWorld()->GetTimeSeconds();
	ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>();
	const ABWPlayerState* State = GetPlayerState<ABWPlayerState>();
	if (!Mode || !State || Now < RewardAt || !Mode->HasRewards() || Body->IsRiding()) { return; }
	RewardAt = Now + 1.f;
	const FSighting* Seen = Target.IsValid() ? FindSighting(Target.Get()) : nullptr;
	if (Seen && Seen->bVisible) { return; }		// hands full
	for (const EBWReward Reward : { EBWReward::Drones, EBWReward::Uav })
	{
		if (State->Held[(int32)Reward] > 0 && Mode->CallReward(this, Reward, Body->GetActorLocation()))
		{
			RewardAt = Now + FMath::FRandRange(3.f, 9.f);
			return;
		}
	}
	if (State->Held[(int32)EBWReward::Airstrike] <= 0 || Mode->GetStrike()) { return; }

	// Somebody out in the open, not too near, with none of our own beside them. It guesses rather than knows where they are.
	const FVector Me = Body->GetActorLocation();
	FVector Best = FVector::ZeroVector;
	float BestScore = 0.f;
	for (const ABWCharacter* Other : Mode->GetFighters())
	{
		if (!Other || !Other->IsAlive() || !Other->IsEnemyOf(Body)) { continue; }
		const FVector At = Other->GetActorLocation();
		if (FVector::Dist2D(At, Me) < 1900.f || !HasLine(At + FVector(0.f, 0.f, 100.f), At + FVector(0.f, 0.f, 6000.f))) { continue; }
		bool bOurs = false;
		for (const ABWCharacter* Mate : Mode->GetFighters()) { bOurs |= Mate && Mate != Body && Mate->IsAlive() && !Mate->IsEnemyOf(Body) && FVector::Dist2D(Mate->GetActorLocation(), At) < 900.f; }
		const float Score = bOurs ? 0.f : FMath::FRandRange(0.2f, 1.f);
		if (Score > BestScore)
		{
			BestScore = Score;
			const float Guess = 350.f + Skill().AimFloor * 260.f;
			Best = At + FVector(FMath::FRandRange(-Guess, Guess), FMath::FRandRange(-Guess, Guess), 0.f);
		}
	}
	if (BestScore > 0.f) { Mode->CallReward(this, EBWReward::Airstrike, Best); }
	RewardAt = Now + 3.f;
}

bool ABWBotController::TryMelee()
{
	const float Now = GetWorld()->GetTimeSeconds();
	const FSighting* Seen = Target.IsValid() ? FindSighting(Target.Get()) : nullptr;
	if (!Seen || !Seen->bVisible || Now < NextMelee || Body->GetBlindness() > 0.3f) { return false; }
	const FVector To = Target->GetActorLocation() - Body->GetActorLocation();
	if (To.Size() > (Body->IsBare() ? 230.f : 165.f) || GetControlRotation().Vector().GetSafeNormal2D().Dot(To.GetSafeNormal2D()) < 0.8f) { return false; }
	NextMelee = Now + (Body->IsBare() ? FMath::FRandRange(0.8f, 1.2f) : FMath::FRandRange(1.f, 2.6f));
	if (!Body->IsBare() && !Body->IsReloading() && FMath::FRand() > 0.35f + 0.4f * Skill().Aggression) { return false; }
	Body->SetTrigger(false);
	Body->PressMelee();
	return true;
}

void ABWBotController::ChooseTarget()
{
	const float Now = GetWorld()->GetTimeSeconds();
	ABWCharacter* Best = nullptr;
	float BestScore = TNumericLimits<float>::Max();
	const FVector Me = Body->GetActorLocation();
	for (const FSighting& S : Memory)
	{
		ABWCharacter* Who = S.Who.Get();
		if (!Who || !Who->IsAlive()) { continue; }
		if (S.bVisible && Now - S.FirstSeen < Skill().ReactionTime * FMath::GetMappedRangeValueClamped(FVector2D(500.f, 4000.f), FVector2D(0.6f, 1.4f), FVector::Dist(Me, S.LastPlace)) && Who != Target) { continue; }
		if (!S.bVisible && Now - S.LastSeen > 5.f) { continue; }
		float Score = FVector::Dist(Me, S.LastPlace);
		if (!S.bVisible) { Score += 1800.f; }
		if (Who->IsDown()) { Score += 2600.f; }		// the ones still standing first
		if (Who == Target) { Score *= 0.65f; }		// don't flit between people
		if (Score < BestScore)
		{
			BestScore = Score;
			Best = Who;
		}
	}
	if (Best != Target.Get())
	{
		Target = Best;
		TrackTime = 0.f;
		OnTargetTime = 0.f;
		const float Spread = Skill().AimError;
		AimOffset = FVector2D(FMath::FRandRange(-Spread, Spread), FMath::FRandRange(-Spread, Spread) * 0.6f);
	}
}

// ---------------------------------------------------------------- decisions

void ABWBotController::SetPlan(EPlan NewPlan)
{
	Plan = NewPlan;
	PlanStarted = GetWorld()->GetTimeSeconds();
	Path.Reset();
	Climbs.Reset();
	PathIndex = 0;
}

void ABWBotController::GoTo(const FVector& Place, bool bSprint)
{
	const UBWNavGrid* Grid = GetWorld()->GetSubsystem<UBWNavGrid>();
	Climbs.Reset();
	if (Grid && Grid->FindPath(Body->GetActorLocation(), Place, Path, GetWorld()->GetTimeSeconds() > NoClimbUntil ? &Climbs : nullptr))
	{
		PathIndex = Path.Num() > 1 ? 1 : 0;
		bPathSprint = bSprint;
		LastProgress = Body->GetActorLocation();
		LastProgressTime = GetWorld()->GetTimeSeconds();
	}
	else { Path.Reset(); }
}

bool ABWBotController::FindCover(const FVector& Threat, FVector& OutPlace) const
{
	const UBWNavGrid* Grid = GetWorld()->GetSubsystem<UBWNavGrid>();
	const FVector Me = Body->GetActorLocation();
	float Best = TNumericLimits<float>::Max();
	bool bFound = false;
	for (int32 i = 0; i < 12; ++i)
	{
		FVector P;
		if (!Grid->RandomNear(Me, 150.f, 1100.f, P) || HasLine(Threat + FVector(0.f, 0.f, 60.f), P + FVector(0.f, 0.f, 120.f))) { continue; }
		const float Score = FVector::Dist2D(Me, P) - 0.35f * FVector::Dist2D(Threat, P);
		if (Score < Best)
		{
			Best = Score;
			OutPlace = P;
			bFound = true;
		}
	}
	return bFound;
}

bool ABWBotController::FindFightingSpot(const FVector& Threat, FVector& OutPlace) const
{
	const UBWNavGrid* Grid = GetWorld()->GetSubsystem<UBWNavGrid>();
	const FVector Me = Body->GetActorLocation();
	const float Preferred = Body->GetSpec().BotRange;
	float Best = TNumericLimits<float>::Max();
	bool bFound = false;
	for (int32 i = 0; i < 8; ++i)
	{
		FVector P;
		if (!Grid->RandomNear(Me, 120.f, 520.f, P) || !Grid->CanWalkStraight(Me, P) || !HasLine(P + FVector(0.f, 0.f, 160.f), Threat + FVector(0.f, 0.f, 40.f))) { continue; }
		const float Score = FMath::Abs(FVector::Dist2D(P, Threat) - Preferred) * Skill().Aggression + FMath::FRandRange(0.f, 500.f);
		if (Score < Best)
		{
			Best = Score;
			OutPlace = P;
			bFound = true;
		}
	}
	return bFound;
}

bool ABWBotController::FleeGrenades()
{
	const ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>();
	const UBWNavGrid* Grid = GetWorld()->GetSubsystem<UBWNavGrid>();
	if (!Mode || !Grid) { return false; }
	const float Now = GetWorld()->GetTimeSeconds();
	const FVector Me = Body->GetActorLocation();
	const ABWGrenade* Threat = nullptr;
	FVector Bang = Me;
	for (const ABWGrenade* Grenade : Mode->GetGrenades())
	{
		if (!Grenade || Grenade->IsPlanted() || Grenade->GetKind() == EBWGear::Smoke || Grenade->GetKind() == EBWGear::Knife || (Grenade->GetThrower() && Grenade->GetThrower() != Body && !Body->IsEnemyOf(Grenade->GetThrower()))) { continue; }
		const FVector At = Grenade->GetActorLocation();
		if (FVector::Dist(At, Me) < 720.f && HasLine(Body->GetEyeLocation(), At + FVector(0.f, 0.f, 6.f)))
		{
			Threat = Grenade;
			Bang = At;
		}
	}
	bool bHot = Threat != nullptr;
	for (const ABWFire* Fire : Mode->GetFires())
	{
		if (Fire && (!Fire->GetThrower() || Fire->GetThrower() == Body || Body->IsEnemyOf(Fire->GetThrower())) && Fire->Covers(Me - FVector(0.f, 0.f, 88.f), 45.f))
		{
			bHot = true;
			Bang = Fire->GetActorLocation();
			NoticedGrenade = FMath::Min(NoticedGrenade < 0.f ? Now : NoticedGrenade, Now - 0.25f);		// nobody needs long to notice being on fire
		}
	}
	for (const ABWDrone* Drone : Mode->GetDrones())
	{
		const ABWCharacter* Sender = Drone ? Drone->GetCaller() : nullptr;
		if (!Drone || (Sender && Sender != Body && !Body->IsEnemyOf(Sender)) || FVector::Dist(Drone->GetActorLocation(), Me) > 650.f || !HasLine(Body->GetEyeLocation(), Drone->GetActorLocation())) { continue; }
		bHot = true;
		Bang = Drone->GetActorLocation();
	}
	if (const ABWAirstrike* Coming = Mode->GetStrike())
	{
		// Under a roof there is nothing to run from.
		const ABWCharacter* Caller = Coming->GetCaller();
		const FVector Way = Coming->GetActorForwardVector();
		const FVector Off = (Me - Coming->GetTarget()) * FVector(1.f, 1.f, 0.f);
		const float Along = FMath::Clamp((float)Off.Dot(Way), -1300.f, 1300.f);
		const bool bOurs = Caller && Caller != Body && !Body->IsEnemyOf(Caller);
		if (!bOurs && (Off - Way * Along).Size2D() < 900.f && HasLine(Me + FVector(0.f, 0.f, 100.f), Me + FVector(0.f, 0.f, 4000.f)))
		{
			bHot = true;
			Bang = Coming->GetTarget() + Way * Along;
			Bang.Z = Me.Z;
		}
	}
	if (!bHot)
	{
		NoticedGrenade = -1.f;
		return Now < FleeUntil;
	}
	if (NoticedGrenade < 0.f) { NoticedGrenade = Now; }
	if (Now - NoticedGrenade < Skill().ReactionTime * 1.6f || Now < FleeUntil) { return Now < FleeUntil; }

	FVector Best = Me;
	float BestScore = -TNumericLimits<float>::Max();
	for (int32 i = 0; i < 14; ++i)
	{
		FVector P;
		if (!Grid->RandomNear(Me, 250.f, 950.f, P)) { continue; }
		const bool bSafe = !HasLine(Bang + FVector(0.f, 0.f, 25.f), P + FVector(0.f, 0.f, 90.f));
		const float Score = FMath::Min((float)FVector::Dist2D(P, Bang), 950.f) + (bSafe ? 700.f : 0.f) - 0.6f * FVector::Dist2D(P, Me);
		if (Score > BestScore)
		{
			BestScore = Score;
			Best = P;
		}
	}
	GoTo(Best, true);
	FleeUntil = Now + 1.8f;
	return true;
}

bool ABWBotController::TryGrenade(const FSighting& Seen)
{
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now < NextGrenade || Body->IsThrowing() || Body->IsReloading() || Body->IsProtected() || Body->GetStun() > 0.2f || Body->GetBlindness() > 0.2f) { return false; }
	NextGrenade = Now + 1.2f;
	// A flash or a stun first if there is one, half the time. Mines and stims aren't for throwing at people.
	auto Throwable = [this](int32 Slot)
	{
		const EBWGearStyle Style = FBWData::Gear(Body->GetGear(Slot)).Style;
		return Body->GetGearLeft(Slot) > 0 && Style != EBWGearStyle::Planted && Style != EBWGearStyle::Self && Style != EBWGearStyle::Blade;
	};
	const bool bSoft = Throwable(BWSlot::Tactical);
	const bool bHard = Throwable(BWSlot::Lethal);
	if (!bSoft && !bHard) { return false; }
	const int32 Slot = bSoft && (!bHard || FMath::FRand() < 0.5f) ? BWSlot::Tactical : BWSlot::Lethal;
	const float Hardest = FBWData::Gear(Body->GetGear(Slot)).ThrowSpeed;
	const FVector Me = Body->GetActorLocation();
	const float Distance = FVector::Dist2D(Me, Seen.LastPlace);
	// Someone behind cover is what grenades are for. In the open a gun is quicker.
	if (Distance < 750.f || Distance > 2400.f || FMath::FRand() > (Seen.bVisible ? 0.10f : 0.55f) * (0.6f + Skill().Aggression)) { return false; }
	const ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>();
	for (const ABWCharacter* Mate : Mode->GetFighters())
	{
		if (Mate && Mate != Body && Mate->IsAlive() && !Mate->IsEnemyOf(Body) && FVector::Dist(Mate->GetActorLocation(), Seen.LastPlace) < 500.f) { return false; }
	}

	const float Miss = 40.f + Skill().AimFloor * 90.f;
	const FVector Mark = Seen.LastPlace + FVector(FMath::FRandRange(-Miss, Miss), FMath::FRandRange(-Miss, Miss), -80.f);
	const FVector From = Body->GetEyeLocation();
	FVector Velocity;
	if (!ABWGrenade::Aim(From, Mark, FMath::Clamp(Distance * 0.55f + 620.f, 1000.f, Hardest), Velocity) && !ABWGrenade::Aim(From, Mark, Hardest, Velocity)) { return false; }

	// Follow the arc first: bouncing it off a wall straight back is embarrassing.
	FVector At = From;
	FVector V = Velocity;
	for (int32 i = 0; i < 40; ++i)
	{
		const FVector Next = At + V * 0.07f;
		if (!HasLine(At, Next))
		{
			if (FVector::Dist2D(At, Mark) > 320.f) { return false; }
			break;
		}
		V.Z -= ABWGrenade::Gravity * 0.07f;
		At = Next;
	}
	Body->SetTrigger(false);
	Body->ThrowGear(Slot, Velocity);
	NextGrenade = Now + FMath::FRandRange(9.f, 22.f);
	return true;
}

bool ABWBotController::TryKnife(const FSighting& Seen)
{
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now < NextGrenade || !Seen.bVisible || Body->GetGear(BWSlot::Lethal) != EBWGear::Knife || Body->GetGearLeft(BWSlot::Lethal) <= 0 || Body->IsThrowing() || Body->IsReloading() || Body->GetStun() > 0.2f || Body->GetBlindness() > 0.2f) { return false; }
	NextGrenade = Now + 0.9f;
	const FBWGearSpec& Spec = FBWData::Gear(EBWGear::Knife);
	const FVector From = Body->GetEyeLocation();
	const FVector Mark = Target.IsValid() ? Target->GetChestLocation() : Seen.LastPlace;
	const float Distance = (float)FVector::Dist(From, Mark);
	if (Distance < 330.f || Distance > 1700.f || FMath::FRand() > (Body->IsBare() ? 0.5f : 0.2f) * (0.5f + Skill().Aggression)) { return false; }
	// Ahead of them, and high enough for the drop.
	const float Flight = Distance / Spec.ThrowSpeed + 0.3f;
	const float Miss = Distance * FMath::Tan(FMath::DegreesToRadians(1.2f + Skill().AimFloor * 1.7f));
	const FVector To = Mark + Seen.LastVelocity * Flight * 0.8f + FVector(FMath::FRandRange(-Miss, Miss), FMath::FRandRange(-Miss, Miss), FMath::FRandRange(-Miss, Miss) * 0.6f);
	const float Air = (float)FVector::Dist(From, To) / Spec.ThrowSpeed;
	Body->SetTrigger(false);
	Body->ThrowGear(BWSlot::Lethal, (To - From).GetSafeNormal() * Spec.ThrowSpeed + FVector(0.f, 0.f, 0.5f * ABWGrenade::Gravity * 0.55f * Air));
	NextGrenade = Now + FMath::FRandRange(6.f, 14.f);
	return true;
}

bool ABWBotController::TryQuietGear()
{
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now < NextQuiet || Body->IsThrowing() || Body->IsReloading()) { return false; }
	NextQuiet = Now + 0.8f;
	const FSighting* Seen = Target.IsValid() ? FindSighting(Target.Get()) : nullptr;
	if (Seen && Seen->bVisible) { return false; }
	if (Body->GetGear(BWSlot::Tactical) == EBWGear::Stim && Body->GetGearLeft(BWSlot::Tactical) > 0 && Body->GetHealthFraction() < 0.55f)
	{
		Body->ThrowGear(BWSlot::Tactical, FVector::UpVector);
		NextQuiet = Now + 5.f;
		return true;
	}
	if (Body->GetGear(BWSlot::Lethal) == EBWGear::Mine && Body->GetGearLeft(BWSlot::Lethal) > 0 && Plan != EPlan::Fight && FMath::FRand() < 0.09f)
	{
		// Only somewhere people will actually walk: a doorway, an alley, the foot of some stairs.
		const FVector Me = Body->GetActorLocation();
		int32 Close = 0;
		for (int32 i = 0; i < 8; ++i)
		{
			const float A = UE_TWO_PI * i / 8.f;
			Close += HasLine(Me, Me + FVector(FMath::Cos(A), FMath::Sin(A), 0.f) * 230.f) ? 0 : 1;
		}
		if (Close < 3 || Close > 6) { return false; }
		Body->ThrowGear(BWSlot::Lethal, Body->GetActorForwardVector() * 150.f + FVector(0.f, 0.f, 40.f));
		NextQuiet = Now + FMath::FRandRange(12.f, 25.f);
		return true;
	}
	return false;
}

bool ABWBotController::DoPoints()
{
	const ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>();
	const UBWNavGrid* Grid = GetWorld()->GetSubsystem<UBWNavGrid>();
	if (!Mode || !Grid || !(Mode->IsDomination() || Mode->Is(EBWMode::Hardpoint)) || Mode->GetPoints().Num() == 0) { return false; }
	const float Now = GetWorld()->GetTimeSeconds();
	const FVector Me = Body->GetActorLocation();
	FVector P;
	for (ABWPoint* Point : Mode->GetPoints())
	{
		const bool bZone = Point && Point->GetKind() == EBWPlace::Zone;
		if (!Point || !Point->Covers(Body) || (!bZone && Point->GetHolder() == Body->Team && Point->CountOf(1 - Body->Team) == 0)) { continue; }
		// It isn't ours yet, or it only is while we are in it. So stay on it, and keep moving about.
		Heading = Point;
		if (Path.Num() == 0 && Now >= PauseUntil)
		{
			if (Grid->RandomNear(Point->GetActorLocation(), 0.f, Point->GetRadius() * 0.65f, P)) { GoTo(P, false); }
			PauseUntil = Now + FMath::FRandRange(1.2f, 3.5f);
		}
		return true;
	}
	// Somebody else has taken it since we set off.
	if (const ABWPoint* Point = Heading.Get(); Point && Path.Num() && Now - PlanStarted > 3.f && Point->GetHolder() == Body->Team && Point->CountOf(1 - Body->Team) == 0 && FMath::FRand() < 0.05f) { Path.Reset(); }
	if (Path.Num() > 0 || Now < PauseUntil) { return true; }

	ABWPoint* Best = nullptr;
	float BestScore = -TNumericLimits<float>::Max();
	for (ABWPoint* Point : Mode->GetPoints())
	{
		if (!Point) { continue; }
		const bool bOurs = Point->GetHolder() == Body->Team;
		const bool bInDanger = bOurs && Point->CountOf(1 - Body->Team) > 0;
		float Score = FMath::FRandRange(0.f, 1700.f) - (float)FVector::Dist2D(Point->GetActorLocation(), Me) * 0.32f + (bInDanger ? 2200.f : bOurs ? 0.f : 1900.f);
		for (const ABWCharacter* Mate : Mode->GetFighters())
		{
			if (Mate && Mate != Body && Mate->IsAlive() && Mate->Team == Body->Team && FVector::Dist2D(Mate->GetActorLocation(), Point->GetActorLocation()) < 700.f) { Score -= bOurs ? 900.f : 450.f; }
		}
		if (Score > BestScore)
		{
			BestScore = Score;
			Best = Point;
		}
	}
	Heading = Best;
	PlanStarted = Now;
	if (Best && Grid->RandomNear(Best->GetActorLocation(), 0.f, Best->GetHolder() == Body->Team ? 650.f : 230.f, P)) { GoTo(P, FMath::FRand() < 0.75f); }
	PauseUntil = Now + (Best && Best->GetHolder() == Body->Team ? FMath::FRandRange(1.5f, 5.f) : FMath::FRandRange(0.f, 0.5f));
	return true;
}

bool ABWBotController::DoBomb()
{
	const ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>();
	const UBWNavGrid* Grid = GetWorld()->GetSubsystem<UBWNavGrid>();
	const ABWBomb* Bomb = Mode ? Mode->GetBomb() : nullptr;
	if (!Bomb || !Grid || !Mode->Is(EBWMode::Search) || Mode->GetRound().bOver || Mode->GetPoints().Num() == 0) { return false; }
	const float Now = GetWorld()->GetTimeSeconds();
	const FVector Me = Body->GetActorLocation();
	const bool bAttack = Body->Team == Mode->GetRound().Attackers;
	const FVector Goal = Mode->GetPoints()[Site % Mode->GetPoints().Num()]->GetActorLocation();
	FVector P;
	auto Head = [&](const FVector& To, float Near, float Far, bool bRun, float Least, float Most)
	{
		if (Path.Num() > 0 || Now < PauseUntil) { return; }
		if (Grid->RandomNear(To, Near, Far, P)) { GoTo(P, bRun); }
		PauseUntil = Now + FMath::FRandRange(Least, Most);
	};
	auto Hold = [&](EBWUse What)
	{
		Path.Reset();
		Body->SetTrigger(false);
		Body->AskToUse(What, nullptr);
	};
	if (Bomb->IsPlanted())
	{
		const FVector At = Bomb->GetPlace();
		if (bAttack)
		{
			Head(At, 260.f, 1100.f, FVector::Dist2D(Me, At) > 1600.0, 1.5f, 5.f);
			return true;
		}
		bool bTaken = false;
		for (const ABWCharacter* Mate : Mode->GetFighters()) { bTaken |= Mate && Mate != Body && Mate->IsAlive() && Mate->GetUse() == EBWUse::Defuse; }
		if (!bTaken && Body->CanUse(EBWUse::Defuse, nullptr))
		{
			Hold(EBWUse::Defuse);
			return true;
		}
		if (Path.Num() > 0 && !bTaken && FVector::Dist2D(Path.Last(), At) > 220.0) { Path.Reset(); }		// on the way to somewhere else when it was planted
		if (bTaken) { Head(At, 180.f, 700.f, false, 1.f, 3.f); }
		else { Head(At, 0.f, 110.f, true, 0.2f, 0.5f); }
		return true;
	}
	if (!bAttack)
	{
		Head(Goal, 80.f, 850.f, FVector::Dist2D(Me, Goal) > 1500.0, 2.5f, 8.f);
		return true;
	}
	if (Bomb->GetCarrier() == Body)
	{
		if (Body->CanUse(EBWUse::Plant, nullptr)) { Hold(EBWUse::Plant); }
		else { Head(Goal, 0.f, 170.f, FMath::FRand() < 0.6f, 0.2f, 0.6f); }
		return true;
	}
	if (!Bomb->GetCarrier()) { Head(Bomb->GetPlace(), 0.f, 60.f, true, 0.3f, 1.f); }
	else { Head(Goal, 120.f, 900.f, FMath::FRand() < 0.6f, 0.8f, 3.5f); }
	return true;
}

bool ABWBotController::TryHelp()
{
	const ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>();
	if (!Mode || !Mode->Is(EBWMode::Survival) || Body->Team != BWTeam::Home) { return false; }
	const FSighting* Seen = Target.IsValid() ? FindSighting(Target.Get()) : nullptr;
	const FVector Me = Body->GetActorLocation();
	if (Seen && Seen->bVisible && FVector::Dist(Seen->LastPlace, Me) < 1300.0) { return false; }		// deal with them first
	ABWCharacter* Worst = nullptr;
	float Best = 4500.f;
	for (ABWCharacter* Mate : Mode->GetFighters())
	{
		if (!Mate || !Mate->IsDown() || Mate->Team != Body->Team) { continue; }
		const float Mine = (float)FVector::Dist(Mate->GetActorLocation(), Me);
		// One of us is enough, so leave it to whoever is nearest.
		bool bCovered = false;
		for (const ABWCharacter* Other : Mode->GetFighters())
		{
			if (!Other || Other == Body || !Other->IsStanding() || Other->Team != Body->Team) { continue; }
			bCovered |= Other->GetHelping() == Mate || (!Other->IsPlayerControlled() && FVector::Dist(Other->GetActorLocation(), Mate->GetActorLocation()) < Mine - 150.f);
		}
		if (!bCovered && Mine < Best)
		{
			Best = Mine;
			Worst = Mate;
		}
	}
	if (!Worst) { return false; }
	if (Body->CanUse(EBWUse::Revive, Worst))
	{
		Path.Reset();
		Body->SetTrigger(false);
		Body->AskToUse(EBWUse::Revive, Worst);
		return true;
	}
	const FVector At = Worst->GetActorLocation() - FVector(0.f, 0.f, 60.f);
	if (Path.Num() == 0 || FVector::Dist2D(Path.Last(), At) > 170.0) { GoTo(At, true); }
	return Path.Num() > 0;
}

// ---------------------------------------------------------------- driving

/** Squares of clearance a vehicle wants on each side. */
static int32 RoomFor(const ABWQuad* Quad)
{
	return Quad->GetSpec().HullHalf.Y > 80.0 ? 3 : 2;
}

bool ABWBotController::TryRide()
{
	const ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>();
	const float Now = GetWorld()->GetTimeSeconds();
	if (!Mode || Now < NextRide || Duty != EDuty::Free || Mode->IsGunGame() || Mode->Is(EBWMode::Search) || Mode->Is(EBWMode::Royale) || !Mode->GetOptions().HasRides() || Mode->GetQuads().Num() == 0) { return false; }
	NextRide = Now + FMath::FRandRange(4.f, 9.f);
	// Only so many on the road at once.
	int32 Busy = 0;
	for (const ABWCharacter* Other : Mode->GetFighters())
	{
		const ABWBotController* Bot = Other && Other->IsAlive() ? Cast<ABWBotController>(Other->GetController()) : nullptr;
		Busy += Bot && Bot->GetMount() ? 1 : 0;
	}
	if (Busy >= FMath::Clamp(Mode->GetFighters().Num() / 5, 1, 4)) { return false; }
	const FVector Me = Body->GetActorLocation();
	ABWQuad* Best = nullptr;
	float BestOff = 1800.f;
	for (ABWQuad* Quad : Mode->GetQuads())
	{
		if (!Quad || Quad->GetDriver() || Quad->IsWrecked() || Quad->IsBurning() || Quad->GetSpeed() > 50.f || FMath::Abs(Quad->GetActorLocation().Z + 90.f - Me.Z) > 150.f) { continue; }
		const float Off = (float)FVector::Dist2D(Quad->GetActorLocation(), Me);
		if (Off >= BestOff) { continue; }
		bool bSpoken = false;
		for (const ABWCharacter* Other : Mode->GetFighters())
		{
			const ABWBotController* Bot = Other && Other != Body ? Cast<ABWBotController>(Other->GetController()) : nullptr;
			bSpoken |= Bot && Bot->GetMount() == Quad;
		}
		if (bSpoken) { continue; }
		BestOff = Off;
		Best = Quad;
	}
	if (!Best) { return false; }
	SetPlan(EPlan::Ride);
	Mount = Best;
	GoTo(Best->GetActorLocation() + Best->GetActorRightVector() * (Best->GetSpec().HullHalf.Y + 60.0), true);
	if (Path.Num() == 0)
	{
		SetPlan(EPlan::Roam);
		return false;
	}
	return true;
}

bool ABWBotController::TryBoard()
{
	const ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>();
	if (!Mode || !Mode->IsTeamGame() || Mode->IsStory() || !Mode->GetOptions().HasRides()) { return false; }
	const FVector Me = Body->GetActorLocation();
	for (ABWQuad* Quad : Mode->GetQuads())
	{
		// Only behind people. Bots drive to run others over, and nobody wants to be along for that.
		const ABWCharacter* At = Quad ? Quad->GetDriver() : nullptr;
		if (!At || !At->IsPlayerControlled() || At->IsEnemyOf(Body) || Quad->GetSpeed() > 160.f || Quad->IsBurning() || Quad->FreePlace() < 0 || FVector::Dist(Quad->GetActorLocation(), Me) > 1500.0) { continue; }
		if (Quad->CanBoard(Body))
		{
			Path.Reset();
			Quad->Mount(Body);
			ParkedSince = GetWorld()->GetTimeSeconds();
			return true;
		}
		const FVector Side = Quad->GetActorRightVector() * (Quad->GetSpec().HullHalf.Y + 60.0);
		const FVector To = Quad->GetActorLocation() + ((Me - Quad->GetActorLocation()).Dot(Side) >= 0.0 ? Side : -Side);
		if (Path.Num() == 0 || FVector::Dist2D(Path.Last(), To) > 260.0) { GoTo(To, true); }
		return Path.Num() > 0;
	}
	return false;
}

void ABWBotController::ThinkAboard()
{
	const float Now = GetWorld()->GetTimeSeconds();
	const ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>();
	ABWQuad* Quad = Body->GetQuad();
	Path.Reset();
	if (Quad->GetSpeed() > 80.f) { ParkedSince = Now; }
	const float Parked = Now - ParkedSince;
	bool bWork = false;		// something to do on foot, right here
	for (const ABWPoint* Point : Mode->GetPoints()) { bWork |= Point && Point->GetHolder() != Body->Team && FVector::Dist2D(Point->GetActorLocation(), Body->GetActorLocation()) < 800.0; }
	const bool bLeft = !Quad->GetDriver() || Quad->GetDriver()->IsEnemyOf(Body);
	if (Quad->IsBurning() || Quad->IsWrecked() || (Quad->GetSpeed() < 300.f && ((bLeft && Parked > 1.5f) || (bWork && Parked > 1.2f) || Parked > 9.f)))
	{
		Quad->Alight(Body);
		SetPlan(Target.IsValid() ? EPlan::Fight : EPlan::Roam);
		return;
	}
	if (Plan != EPlan::Roam && !Target.IsValid()) { SetPlan(EPlan::Roam); }
}

void ABWBotController::LeaveRide(float NotBefore)
{
	if (Body->IsRiding()) { Body->GetQuad()->Dismount(); }
	Mount = nullptr;
	bRamming = false;
	NextRide = GetWorld()->GetTimeSeconds() + NotBefore;
	SetPlan(Target.IsValid() ? EPlan::Fight : EPlan::Roam);
}

void ABWBotController::ThinkRide()
{
	const float Now = GetWorld()->GetTimeSeconds();
	const ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>();
	const UBWNavGrid* Grid = GetWorld()->GetSubsystem<UBWNavGrid>();
	const ABWYard* Yard = ABWYard::Get(this);
	ABWQuad* Quad = Mount.Get();
	if (!Quad || !Mode || !Grid || !Yard)
	{
		LeaveRide(20.f);
		return;
	}
	const FVector Me = Body->GetActorLocation();
	if (!Body->IsRiding())
	{
		// Still on foot. Somebody to shoot at comes first, and so does somebody else getting in.
		const FSighting* Seen = Target.IsValid() ? FindSighting(Target.Get()) : nullptr;
		if (Quad->GetDriver() || Quad->IsWrecked() || Quad->IsBurning() || Now - PlanStarted > 14.f || (Seen && Seen->bVisible && FVector::Dist(Me, Seen->LastPlace) < 2500.f && FVector::Dist2D(Me, Quad->GetActorLocation()) > 300.f))
		{
			LeaveRide(15.f);
			return;
		}
		if (Quad->CanMount(Body))
		{
			Path.Reset();
			Quad->Mount(Body);
			if (!Body->IsRiding()) { return; }
			PlanStarted = Now;
			NextRoute = 0.f;
			DeadEnds = 0;
			Driver.Begin();
			Body->SetTrigger(false);
		}
		else if (Path.Num() == 0) { LeaveRide(15.f); }
		return;
	}

	// Time to get off?
	const bool bStuckFast = Driver.Jams >= 4 || DeadEnds >= 4;
	if (Quad->IsBurning() || bStuckFast || Body->GetHealthFraction() < 0.35f || Now - PlanStarted > 55.f)
	{
		if (Quad->GetSpeed() < 420.f || Quad->IsBurning())
		{
			LeaveRide(FMath::FRandRange(20.f, 50.f));
			return;
		}
		Path.Reset();		// roll to a stop first
		return;
	}
	if (Now < NextRoute) { return; }
	NextRoute = Now + 0.55f;

	// Somebody on foot and in the open is what this is for.
	const ABWCharacter* Prey = nullptr;
	FVector PreyAt = FVector::ZeroVector;
	float Best = 7000.f;
	for (const FSighting& S : Memory)
	{
		const ABWCharacter* Who = S.Who.Get();
		if (!Who || !Who->IsAlive() || Who->IsRiding() || Now - S.LastSeen > 4.f || FMath::Abs(S.LastPlace.Z - Me.Z) > 170.f) { continue; }
		const float Off = (float)FVector::Dist2D(S.LastPlace, Me);
		if (Off < Best)
		{
			Best = Off;
			Prey = Who;
			PreyAt = S.bVisible ? Who->GetActorLocation() + Who->GetVelocity() * FMath::Clamp(Off / FMath::Max(500.f, Quad->GetSpeed()), 0.f, 0.9f) : S.LastPlace;
		}
	}
	const FVector From = Quad->GetActorLocation() + FVector(0.f, 0.f, 60.f);
	const int32 Room = RoomFor(Quad);
	if (Prey)
	{
		TArray<FVector> Route;
		// Straight at them if there is nothing in the way, otherwise round by the road.
		if (Best < 1500.f && HasLine(From, PreyAt) && Grid->CanWalkStraight(From, PreyAt)) { Route = { From, PreyAt + (PreyAt - From).GetSafeNormal2D() * 350.f }; }
		else { Grid->FindRoad(From, PreyAt, Room, Route); }
		if (Route.Num() > 1)
		{
			Path = Route;
			Driver.At = 1;
			bRamming = true;
			DeadEnds = 0;
			return;
		}
	}
	if (Path.Num() > 0 && !bRamming) { return; }		// already on its way somewhere
	bRamming = false;

	// Otherwise drive about, or to somewhere that needs taking.
	TArray<FVector> Places = Yard->Hotspots;
	if (Mode->IsDomination())
	{
		Places.Reset();
		for (const ABWPoint* Point : Mode->GetPoints())
		{
			if (Point && Point->GetHolder() != Body->Team) { Places.Add(Point->GetActorLocation()); }
		}
		for (const FVector& Place : Places)
		{
			if (FVector::Dist2D(Place, Me) < 750.f)
			{
				DeadEnds = 4;		// near enough to walk
				Path.Reset();
				return;
			}
		}
		if (Places.Num() == 0) { Places = Yard->Hotspots; }
	}
	for (int32 Try = 0; Try < 3 && Places.Num(); ++Try)
	{
		const FVector Place = Places[FMath::RandHelper(Places.Num())];
		if (FVector::Dist2D(Place, Me) < 900.f || FMath::Abs(Place.Z - Quad->GetActorLocation().Z) > 170.f) { continue; }
		if (Grid->FindRoad(From, Place, Room, Path) && Path.Num() > 1)
		{
			Driver.Begin();
			Driver.At = 1;
			DeadEnds = 0;
			return;
		}
	}
	Path.Reset();
	++DeadEnds;
}

void ABWBotController::Drive(float DeltaSeconds)
{
	ABWQuad* Quad = Body->GetQuad();
	if (!Quad) { return; }
	const bool bGoing = Driver.Drive(Quad->GetMotion(), Path, bRamming, FMath::Min(DeltaSeconds, 0.1f));
	if (!bGoing)
	{
		Path.Reset();
		Quad->SetControls(0.f, 0.f, Quad->GetSpeed() > 60.f);
	}
	else { Quad->SetControls(Driver.Throttle, Driver.Steer, Driver.bHandbrake); }

	// Eyes on the road, or on whoever is in it.
	const float Yaw = (float)Quad->GetActorRotation().Yaw;
	const FSighting* Seen = Target.IsValid() ? FindSighting(Target.Get()) : nullptr;
	const float Wanted = Seen && Seen->bVisible ? Yaw + FMath::Clamp(FRotator::NormalizeAxis((float)(Seen->LastPlace - Body->GetActorLocation()).Rotation().Yaw - Yaw), -70.f, 70.f) : Yaw + FMath::Sin((float)GetWorld()->GetTimeSeconds() * 0.9f + DriftSeed) * 32.f;
	SetControlRotation(FMath::RInterpTo(GetControlRotation(), FRotator(0.f, Wanted, 0.f), DeltaSeconds, 5.f));
}

const ABWCharacter* ABWBotController::FindThem() const
{
	const ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>();
	if (!Mode || Mode->IsStory())
	{
		const APlayerController* Player = GetWorld()->GetFirstPlayerController();
		return Player ? Cast<ABWCharacter>(Player->GetPawn()) : nullptr;
	}
	// Anywhere else: the nearest of them, or the nearest person on our own side.
	const ABWCharacter* Best = nullptr;
	float Nearest = TNumericLimits<float>::Max();
	for (const ABWCharacter* Who : Mode->GetFighters())
	{
		if (!Who || Who == Body || !Who->IsAlive() || Who->IsEnemyOf(Body) != (Duty == EDuty::Hunt)) { continue; }
		if (Duty == EDuty::Follow && !Who->IsPlayerControlled()) { continue; }
		const float Off = (float)FVector::Dist(Who->GetActorLocation(), Body->GetActorLocation()) + (Who->IsDown() ? 1800.f : 0.f);
		if (Off < Nearest)
		{
			Nearest = Off;
			Best = Who;
		}
	}
	return Best;
}

bool ABWBotController::DoDuty()
{
	const float Now = GetWorld()->GetTimeSeconds();
	const UBWNavGrid* Grid = GetWorld()->GetSubsystem<UBWNavGrid>();
	if (Duty == EDuty::Free || !Grid) { return false; }
	FVector P;
	if (Duty == EDuty::Guard)
	{
		// Wander about the place, stopping now and then to look round.
		if (Path.Num() == 0 && Now >= PauseUntil)
		{
			const bool bAway = FVector::Dist2D(Body->GetActorLocation(), Post) > PostRadius + 200.f;
			if (Grid->RandomNear(Post, 0.f, PostRadius, P) && FMath::Abs(P.Z - Post.Z) < 160.f) { GoTo(P, bAway); }
			PauseUntil = Now + FMath::FRandRange(1.5f, 5.f);
		}
		return true;
	}

	const ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>();
	const ABWCharacter* Them = FindThem();
	if (!Them || !Them->IsAlive()) { return Mode && Mode->IsStory(); }
	const FVector Theirs = Them->GetActorLocation() - FVector(0.f, 0.f, 90.f);
	const float Gap = FVector::Dist2D(Body->GetActorLocation(), Theirs) + 2.f * FMath::Abs(Body->GetActorLocation().Z - Them->GetActorLocation().Z);
	const float Near = Duty == EDuty::Follow ? 420.f : 600.f;
	// The place we are heading for goes stale as they move.
	const bool bStale = Path.Num() > 0 && FVector::Dist2D(Path.Last(), Theirs) > Near * 1.9f && Now - PlanStarted > 1.f;
	if ((Path.Num() == 0 && Now >= PauseUntil && (Gap > Near || Duty == EDuty::Hunt)) || bStale)
	{
		if (Grid->RandomNear(Theirs, 130.f, Near, P)) { GoTo(P, Gap > (Duty == EDuty::Follow ? 700.f : 1500.f)); }
		PauseUntil = Now + (Duty == EDuty::Follow ? FMath::FRandRange(0.2f, 0.7f) : FMath::FRandRange(0.5f, 2.f));
		PlanStarted = Now;
	}
	return true;
}

void ABWBotController::Think()
{
	BW_TIME(BotThink);
	const float Now = GetWorld()->GetTimeSeconds();
	const UBWNavGrid* Grid = GetWorld()->GetSubsystem<UBWNavGrid>();
	const ABWYard* Yard = ABWYard::Get(this);
	if (!Grid || !Yard) { return; }
	ChooseTarget();
	TryReward();
	if (Body->IsAboard())
	{
		ThinkAboard();
		return;
	}
	if (Plan == EPlan::Ride)
	{
		ThinkRide();
		return;
	}
	if (Body->IsClimbing()) { return; }
	if (Body->IsUsing())
	{
		// Carry on, unless somebody has turned up who won't wait.
		const FSighting* Threat = Target.IsValid() ? FindSighting(Target.Get()) : nullptr;
		const bool bLast = Body->GetUse() == EBWUse::Defuse && GetWorld()->GetAuthGameMode<ABWGameMode>()->GetTimeRemaining() < 9.f;
		if (!bLast && Threat && Threat->bVisible && Body->GetUseAlpha() < 0.75f && FVector::Dist(Threat->LastPlace, Body->GetActorLocation()) < 2200.0) { Body->AskToUse(EBWUse::None, nullptr); }
		return;
	}
	if (Body->IsDown())
	{
		Path.Reset();
		return;
	}
	if (FleeGrenades()) { return; }
	if (Body->GetBlindness() > 0.3f && Path.Num() == 0 && Now - PlanStarted > 0.6f)
	{
		// Can't see a thing: get out of the way.
		FVector Aside;
		if (Grid->RandomNear(Body->GetActorLocation(), 150.f, 500.f, Aside)) { GoTo(Aside, false); }
		return;
	}
	if (TryQuietGear() || TryHelp() || MindTheRing()) { return; }

	const FSighting* Seen = Target.IsValid() ? FindSighting(Target.Get()) : nullptr;
	const bool bVisible = Seen && Seen->bVisible;
	const bool bHurt = Body->GetHealthFraction() < FMath::Lerp(0.55f, 0.3f, Skill().Aggression);
	if (Seen && TryKnife(*Seen)) { return; }
	if (Body->IsBare() && Seen && Now - Seen->LastSeen < 6.f)
	{
		// Nothing left to shoot with. The only way is in.
		if (Plan != EPlan::Fight) { SetPlan(EPlan::Fight); }
		if (Path.Num() == 0 || FVector::Dist2D(Path.Last(), Seen->LastPlace) > 120.f) { GoTo(Seen->LastPlace, true); }
		return;
	}

	if (Target.IsValid() && (bHurt || (Body->IsReloading() && Body->GetReloadAlpha() < 0.6f)) && Plan != EPlan::Retreat && Now - PlanStarted > 0.5f)
	{
		FVector Cover;
		if (Seen && FindCover(Seen->LastPlace, Cover))
		{
			SetPlan(EPlan::Retreat);
			GoTo(Cover, !bVisible);
			return;
		}
	}

	if (Seen && (Plan == EPlan::Fight || Plan == EPlan::Hunt) && Now - Seen->LastSeen < 3.5f && TryGrenade(*Seen)) { return; }

	switch (Plan)
	{
	case EPlan::Retreat:
		if (Now - PlanStarted > 6.f || (Path.Num() == 0 && !Body->IsReloading() && Body->GetHealthFraction() > 0.75f)) { SetPlan(Target.IsValid() ? EPlan::Hunt : EPlan::Roam); }
		else if (bVisible && Path.Num() == 0) { SetPlan(EPlan::Fight); }
		break;

	case EPlan::Fight:
		if (!Target.IsValid())
		{
			SetPlan(EPlan::Roam);
			break;
		}
		if (!bVisible && Seen && Now - Seen->LastSeen > 0.7f)
		{
			SetPlan(EPlan::Hunt);
			break;
		}
		if (Now >= NextStrafe && Seen)
		{
			NextStrafe = Now + FMath::FRandRange(0.7f, 1.7f);
			FVector Spot;
			if (FMath::FRand() < 0.85f && FindFightingSpot(Seen->LastPlace, Spot)) { GoTo(Spot, false); }
		}
		break;

	case EPlan::Hunt:
		// Whoever is with you doesn't run off after stragglers.
		if (!bVisible && Duty == EDuty::Follow && Now - PlanStarted > 2.5f)
		{
			Target = nullptr;
			SetPlan(EPlan::Roam);
			break;
		}
		if (bVisible)
		{
			SetPlan(EPlan::Fight);
			break;
		}
		if (!Seen || Now - PlanStarted > 7.f)
		{
			Target = nullptr;
			SetPlan(EPlan::Roam);
			break;
		}
		if (Path.Num() == 0)
		{
			const FVector Ahead = Seen->LastPlace + Seen->LastVelocity * 0.8f;
			FVector P;
			if (FVector::Dist2D(Body->GetActorLocation(), Ahead) > 250.f || FMath::Abs(Body->GetActorLocation().Z - Ahead.Z) > 160.f) { GoTo(Ahead, FMath::FRand() < Skill().Aggression); }
			else if (Grid->RandomNear(Ahead, 200.f, 900.f, P)) { GoTo(P, false); }
		}
		break;

	case EPlan::Investigate:
		if (Target.IsValid())
		{
			SetPlan(EPlan::Fight);
			break;
		}
		if (Path.Num() == 0)
		{
			if ((FVector::Dist2D(Body->GetActorLocation(), Curiosity) < 350.f && FMath::Abs(Body->GetActorLocation().Z - Curiosity.Z) < 200.f) || Now - PlanStarted > 10.f)
			{
				SetPlan(EPlan::Roam);
				PauseUntil = Now + FMath::FRandRange(0.4f, 1.4f);
			}
			else { GoTo(Curiosity, FMath::FRand() < 0.6f); }
		}
		break;

	case EPlan::Roam:
	default:
		if (Target.IsValid())
		{
			SetPlan(EPlan::Fight);
			break;
		}
		if (SeekLoot() || DoBomb() || TryBoard() || DoDuty() || TryRide() || DoPoints()) { break; }
		if (Path.Num() == 0 && Now >= PauseUntil)
		{
			// Prefer places a fight is likely, but not the one we're standing in, and not where a crowd already is.
			const ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>();
			const ABWRing* Ring = Mode->GetRing();
			FVector Best = FVector::ZeroVector;
			float BestScore = -TNumericLimits<float>::Max();
			for (const FVector& Spot : Yard->Hotspots)
			{
				if (Ring && !Ring->WillCover(Spot, 250.f)) { continue; }		// it won't be there much longer
				const float Distance = FVector::Dist2D(Spot, Body->GetActorLocation());
				float Score = FMath::FRandRange(0.f, 1800.f) - Distance * 0.25f;
				const float Climb = FMath::Abs(Spot.Z + 90.f - Body->GetActorLocation().Z);
				if (Distance < 700.f) { Score -= Climb > 180.f ? 300.f : 2500.f; }
				bool bCompany = false;
				for (const ABWCharacter* Other : Mode->GetFighters())
				{
					if (!Other || Other == Body || !Other->IsAlive()) { continue; }
					const float Off = FVector::Dist2D(Other->GetActorLocation(), Spot);
					if (!Other->IsPlayerControlled() && Off < 700.f) { Score -= 350.f; }
					bCompany |= Off < 4500.f && Other->IsEnemyOf(Body);
				}
				if (!bCompany) { Score -= 900.f; }		// a quiet corner of a big map
				if (Score > BestScore)
				{
					BestScore = Score;
					Best = Spot;
				}
			}
			FVector P;
			if (Ring && Best.IsZero()) { Best = FVector(Ring->GetStep().To) + FMath::VRand() * FVector(0.5f, 0.5f, 0.f) * Ring->GetStep().ToRadius + FVector(0.f, 0.f, Body->GetActorLocation().Z); }		// nowhere in particular left
			if (Grid->RandomNear(Best, 0.f, 350.f, P)) { GoTo(P, FMath::FRand() < 0.55f); }
			PauseUntil = Now + (FMath::FRand() < 0.25f ? FMath::FRandRange(0.5f, 1.8f) : 0.f);
		}
		break;
	}

	// Dropping to a knee steadies longer shots.
	if (Now >= NextCrouchChoice)
	{
		NextCrouchChoice = Now + FMath::FRandRange(1.2f, 2.6f);
		const bool bWantCrouch = Plan == EPlan::Fight && bVisible && Path.Num() == 0 && FVector::Dist(Body->GetActorLocation(), Seen->LastPlace) > 1000.f && FMath::FRand() < 0.45f;
		if (bWantCrouch != Body->IsCrouched()) { Body->PressCrouch(); }
	}
	else if (Body->IsCrouched() && Path.Num() > 0 && !Body->IsSliding()) { Body->PressCrouch(); }
}

// ---------------------------------------------------------------- acting

bool ABWBotController::DodgeQuads(FVector& Direction)
{
	const ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>();
	if (!Mode) { return false; }
	const float Now = GetWorld()->GetTimeSeconds();
	const FVector Me = Body->GetActorLocation();
	bool bDanger = false;
	for (const ABWQuad* Quad : Mode->GetQuads())
	{
		if (!Quad) { continue; }
		const FVector Offset = Me - Quad->GetActorLocation();
		const float Speed = Quad->GetSpeed();
		if (Speed > 330.f)
		{
			// Will it pass within reach of me in the next second or so?
			const FVector Way = Quad->GetVelocity().GetSafeNormal2D();
			const float Ahead = Offset.Dot(Way);
			const FVector Miss = (Offset - Way * Ahead) * FVector(1.f, 1.f, 0.f);
			if (Ahead > -60.f && Ahead < Speed * 1.25f && Miss.Size2D() < Quad->GetSpec().HullHalf.Y + 125.f)
			{
				bDanger = true;
				if (NoticedQuad < 0.f) { NoticedQuad = Now; }
				// Sharper bots start moving sooner. Everyone can still be caught out at close range.
				if (Now - NoticedQuad > Skill().ReactionTime * 0.8f)
				{
					const FVector Right = FVector::CrossProduct(FVector::UpVector, Way);
					Direction = (Right * (Miss.Dot(Right) >= 0.f ? 1.f : -1.f) + Way * 0.15f).GetSafeNormal2D();
					return true;
				}
			}
		}
		else if (!Direction.IsNearlyZero())
		{
			// A parked one is just something to walk round, by whichever end is nearer unless the way there leans clearly to one side.
			const FVector& Half = Quad->GetSpec().HullHalf;
			if (Offset.SizeSquared2D() > FMath::Square(Half.X + Half.Y + 110.f) || FMath::Abs(Offset.Z) > 260.f) { continue; }
			const FRotator Level(0.f, Quad->GetActorRotation().Yaw, 0.f);
			const FVector Local = Level.UnrotateVector(Offset);
			const FVector Gap(Local.X - FMath::Clamp(Local.X, -Half.X, Half.X), Local.Y - FMath::Clamp(Local.Y, -Half.Y, Half.Y), 0.0);
			const float Distance = Gap.Size2D();
			const FVector Out = Level.RotateVector(Gap).GetSafeNormal2D();
			if (Distance < 95.f && Distance > 1.f && Direction.Dot(Out) < 0.f)
			{
				const FVector Round = FVector::CrossProduct(FVector::UpVector, Out);
				const float Lean = Direction.Dot(Round);
				const float Way = FMath::Abs(Lean) > 0.35f ? Lean : (float)Offset.Dot(Round);
				Direction = (Round * (Way >= 0.f ? 1.f : -1.f) + Out * 0.4f).GetSafeNormal2D();
			}
		}
	}
	if (!bDanger) { NoticedQuad = -1.f; }
	return false;
}

void ABWBotController::Steer(float DeltaSeconds)
{
	const float Now = GetWorld()->GetTimeSeconds();
	if (Body->IsClimbing())
	{
		LastProgressTime = Now;
		LastProgress = Body->GetActorLocation();
		return;
	}
	FVector Away = FVector::ZeroVector;
	if (DodgeQuads(Away))
	{
		Body->SetWantsSprint(false);
		Body->AddMovementInput(Away, 1.f);
		LastProgressTime = Now;
		return;
	}
	if (!Path.IsValidIndex(PathIndex))
	{
		Path.Reset();
		Body->SetWantsSprint(false);
		return;
	}
	const FVector Me = Body->GetActorLocation();
	// Line up properly for a window or a wall. Anywhere else, near enough is good enough.
	auto OverNext = [this](int32 i) { return Climbs.IsValidIndex(i + 1) && Climbs[i + 1]; };
	auto Reached = [&](int32 i) { return FVector::Dist2D(Me, Path[i]) < (OverNext(i) ? 32.f : ArriveDistance) && FMath::Abs(Me.Z - 90.f - Path[i].Z) < 110.f; };
	while (Path.IsValidIndex(PathIndex) && Reached(PathIndex)) { ++PathIndex; }
	if (Path.IsValidIndex(PathIndex) && Climbs.IsValidIndex(PathIndex) && Climbs[PathIndex] && FVector::Dist2D(Me, Path[PathIndex - 1]) < 60.f)
	{
		if (Body->TryClimb(Path[PathIndex] - Me)) { return; }
	}
	if (!Path.IsValidIndex(PathIndex))
	{
		Path.Reset();
		return;
	}

	// If nothing has moved for a moment, hop and then replan.
	if (FVector::Dist2D(Me, LastProgress) > 60.f)
	{
		LastProgress = Me;
		LastProgressTime = Now;
	}
	else if (Now - LastProgressTime > 0.8f)
	{
		Body->PressJump();
		LastProgressTime = Now;
		NoClimbUntil = Now + 6.f;
		if (Body->IsClimbing()) { return; }
		const FVector Goal = Path.Last();
		FVector Side;
		if (FMath::FRand() < 0.5f && GetWorld()->GetSubsystem<UBWNavGrid>()->RandomNear(Me, 100.f, 300.f, Side)) { GoTo(Side, false); }
		else { GoTo(Goal, false); }
		if (!Path.IsValidIndex(PathIndex)) { return; }
	}

	FVector Direction = (Path[PathIndex] - Me).GetSafeNormal2D();
	// Keep a little room between bodies.
	if (const ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>())
	{
		for (const ABWCharacter* Other : Mode->GetFighters())
		{
			if (!Other || Other == Body || !Other->IsAlive()) { continue; }
			const FVector Gap = Me - Other->GetActorLocation();
			const float Distance = Gap.Size2D();
			if (Distance < 110.f && Distance > 1.f) { Direction += Gap.GetSafeNormal2D() * (1.f - Distance / 110.f); }
		}
	}
	Direction = Direction.GetSafeNormal2D();
	DodgeQuads(Direction);
	// Go round a fire rather than through it.
	if (const ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>())
	{
		for (const ABWFire* Fire : Mode->GetFires())
		{
			const FVector Feet = Me - FVector(0.f, 0.f, 88.f);
			if (!Fire || Fire->Covers(Feet, 0.f) || !Fire->Covers(Feet + Direction * 90.f, 20.f)) { continue; }
			const FVector Out = (Me - Fire->GetActorLocation()).GetSafeNormal2D();
			const FVector Round = FVector::CrossProduct(FVector::UpVector, Out);
			const FVector Side = Round * (Direction.Dot(Round) >= 0.f ? 1.f : -1.f);
			if (Fire->Covers(Feet + Side * 90.f, 0.f) || !HasLine(Me, Me + Side * 90.f))
			{
				LastProgressTime = Now;		// no way past, so wait for it to burn out
				return;
			}
			Direction = (Side + Out * 0.25f).GetSafeNormal2D();
		}
	}
	Body->SetWantsSprint(bPathSprint && !Body->IsReloading() && (!Target.IsValid() || Plan == EPlan::Retreat || Now < FleeUntil || Body->IsBare()));
	Body->AddMovementInput(Direction, 1.f);
}

void ABWBotController::Aim(float DeltaSeconds)
{
	const float Now = GetWorld()->GetTimeSeconds();
	const FBWBotSkill& S = Skill();
	const FVector Eye = Body->GetEyeLocation();
	const FRotator Current = GetControlRotation();
	FRotator Wanted = Current;
	float Turn = S.TurnRate * (1.f - 0.65f * Body->GetStun());

	const FSighting* Seen = Target.IsValid() ? FindSighting(Target.Get()) : nullptr;
	const bool bRunningAway = Plan == EPlan::Retreat && Body->WantsSprint();
	if (Seen && !bRunningAway && Now - Seen->LastSeen < 3.f)
	{
		FVector Place = Seen->bVisible ? Target->GetChestLocation() : Seen->LastPlace + FVector(0.f, 0.f, 35.f);
		if (Seen->bVisible && !HasLine(Eye, Place)) { Place = Target->GetEyeLocation() - FVector(0.f, 0.f, 6.f); }		// only the head is showing
		Wanted = (Place - Eye).Rotation();

		// The first look is off; it settles while the target stays in view, and moving targets keep it honest.
		TrackTime += Seen->bVisible ? DeltaSeconds : 0.f;
		const float Settle = FMath::Exp(-DeltaSeconds * 2.6f / S.AimSettleTime);
		AimOffset *= Settle;
		const FVector Relative = Target->GetVelocity() - Body->GetVelocity();
		const FVector Across = FVector::VectorPlaneProject(Relative, (Place - Eye).GetSafeNormal());
		const float Sideways = FMath::RadiansToDegrees(Across.Size() / FMath::Max((Place - Eye).Size(), 200.f));
		const float Drift = S.AimFloor * (1.f + FMath::Min(Sideways / 22.f, 2.2f));
		const float T = Now * 1.3f + DriftSeed;
		AimDrift = FVector2D(FMath::PerlinNoise1D(T) * 2.f, FMath::PerlinNoise1D(T + 71.3f) * 1.3f) * Drift;
		Wanted.Yaw += AimOffset.X + AimDrift.X;
		Wanted.Pitch += AimOffset.Y + AimDrift.Y;
	}
	else if (Path.IsValidIndex(PathIndex))
	{
		// Look where we're going, glancing about on the way.
		if (Now >= NextIdleLook)
		{
			NextIdleLook = Now + FMath::FRandRange(0.8f, 2.2f);
			IdleLook = FRotator(FMath::FRandRange(-4.f, 3.f), bPathSprint ? 0.f : FMath::FRandRange(-38.f, 38.f), 0.f);
		}
		const int32 Ahead = FMath::Min(PathIndex + (FVector::Dist2D(Path[PathIndex], Eye) < 250.f ? 1 : 0), Path.Num() - 1);
		Wanted = (Path[Ahead] - Eye).Rotation();
		Wanted.Pitch = 0.f;
		Wanted += IdleLook;
		Turn = S.TurnRate * 0.55f;
	}
	else if (Now >= NextIdleLook)
	{
		NextIdleLook = Now + FMath::FRandRange(0.6f, 1.6f);
		IdleLook = FRotator(0.f, Current.Yaw + FMath::FRandRange(-90.f, 90.f), 0.f);
		Wanted = IdleLook;
		Turn = S.TurnRate * 0.4f;
	}
	else if (Plan != EPlan::Fight)
	{
		Wanted = FRotator(0.f, IdleLook.Yaw, 0.f);
		Turn = S.TurnRate * 0.4f;
	}

	// Ease in near the target so turns don't look robotic.
	const FRotator Delta = (Wanted - Current).GetNormalized();
	const float Size = FMath::Sqrt(FMath::Square(Delta.Yaw) + FMath::Square(Delta.Pitch));
	const float Step = FMath::Min(Size, FMath::Clamp(Size * 9.f, 12.f, Turn) * DeltaSeconds);
	const float Part = Size > KINDA_SMALL_NUMBER ? Step / Size : 0.f;
	FRotator New = Current + Delta * Part;
	New.Pitch = FMath::Clamp(FRotator::NormalizeAxis(New.Pitch), -75.f, 75.f);
	New.Roll = 0.f;
	SetControlRotation(New);
	Body->FaceRotation(New, DeltaSeconds);
}

void ABWBotController::Shoot(float DeltaSeconds)
{
	const float Now = GetWorld()->GetTimeSeconds();
	const FSighting* Seen = Target.IsValid() ? FindSighting(Target.Get()) : nullptr;
	TryMelee();
	if (Body->IsBare())
	{
		Body->SetAiming(false);
		Body->SetTrigger(false);
		return;
	}
	const bool bCanShoot = Seen && Seen->bVisible && Body->GetBlindness() < 0.3f && !Body->IsReloading() && !Body->IsSprinting() && !Body->IsThrowing();
	const FVector To = Seen ? Target->GetChestLocation() - Body->GetEyeLocation() : FVector::ForwardVector;
	const float Distance = To.Size();
	Body->SetAiming(bCanShoot && Distance > 550.f);
	if (!bCanShoot)
	{
		Body->SetTrigger(false);
		OnTargetTime = 0.f;
		if (!Seen && Body->GetAmmo() < Body->GetSpec().MagazineSize / 2) { Body->StartReload(); }
		return;
	}

	const float Off = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(GetControlRotation().Vector().Dot(To.GetSafeNormal()), -1.f, 1.f)));
	const float Allowed = FMath::RadiansToDegrees(FMath::Atan(55.f / FMath::Max(Distance, 100.f))) + Skill().AimFloor * 1.6f;
	const bool bOnTarget = Off < Allowed;
	OnTargetTime = bOnTarget ? OnTargetTime + DeltaSeconds : 0.f;

	if (Body->GetSpec().RocketSpeed > 0.f)
	{
		// Not at its own feet, not at a friend's, and not one after another.
		Body->SetTrigger(false);
		if (!bOnTarget || OnTargetTime < 0.35f || Now < NextTap || Distance < 750.f) { return; }
		for (const ABWCharacter* Mate : GetWorld()->GetAuthGameMode<ABWGameMode>()->GetFighters())
		{
			if (Mate && Mate != Body && Mate->IsAlive() && !Mate->IsEnemyOf(Body) && FVector::Dist(Mate->GetActorLocation(), Seen->LastPlace) < 550.0) { return; }
		}
		Body->SetTrigger(true);
		NextTap = Now + FMath::FRandRange(4.5f, 8.f);
		return;
	}
	if (Body->GetSpec().Pellets > 1 && Distance > Body->GetSpec().RangeFar * 1.3f)
	{
		Body->SetTrigger(false);		// too far to bother; close in instead
		return;
	}
	if (Body->GetSpec().bAutomatic)
	{
		if (Now < BurstEnd && Off < Allowed * 2.2f)
		{
			Body->SetTrigger(true);
			return;
		}
		Body->SetTrigger(false);
		if (bOnTarget && Now >= NextBurst)
		{
			const float Near = FMath::GetMappedRangeValueClamped(FVector2D(500.f, 3500.f), FVector2D(1.f, 0.f), Distance);
			BurstEnd = Now + FMath::Lerp(0.18f, 0.7f, Near) * FMath::FRandRange(0.8f, 1.3f);
			NextBurst = BurstEnd + FMath::Lerp(0.42f, 0.12f, Near) * FMath::FRandRange(0.7f, 1.5f);
		}
	}
	else
	{
		Body->SetTrigger(false);
		if (bOnTarget && OnTargetTime > 0.12f && Now >= NextTap)
		{
			Body->SetTrigger(true);
			NextTap = Now + FMath::Max(Body->GetSpec().SecondsPerShot(), Body->GetSpec().CycleTime) + FMath::FRandRange(0.18f, 0.6f) + Skill().AimFloor * 0.12f;
		}
	}
}

void ABWBotController::Tick(float DeltaSeconds)
{
	BW_TIME(BotTick);
	Super::Tick(DeltaSeconds);
	const ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>();
	if (!Body || !Body->IsAlive() || GetPawn() != Body || !Mode) { return; }
	if (!Mode->IsPlaying())
	{
		Body->SetTrigger(false);
		return;
	}
	if (Body->IsDropping())
	{
		Descend();
		return;
	}
	if (bFalling) { Settle(); }

	const float Now = GetWorld()->GetTimeSeconds();
	if (Now >= NextLook)
	{
		NextLook = Now + 0.12f;
		Look();
	}
	if (Now >= NextThink)
	{
		NextThink = Now + 0.18f;
		Think();
	}
	if (!Body->IsAlive()) { return; }
	if (Body->IsUsing())
	{
		Body->SetTrigger(false);
		return;
	}
	if (Body->IsRiding())
	{
		if (Plan != EPlan::Ride) { Body->GetQuad()->Dismount(); }
		else { Drive(DeltaSeconds); }
		return;
	}
	if (!Body->IsAboard()) { Steer(DeltaSeconds); }
	Aim(DeltaSeconds);
	Shoot(DeltaSeconds);
}
