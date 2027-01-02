// The rest of ABWBotController: jumping out of the plane, finding a gun and keeping ahead of the ring.

#include "BWBotController.h"
#include "BWCharacter.h"
#include "BWGameMode.h"
#include "BWRoyale.h"
#include "BWYard.h"
#include "Engine/World.h"

static constexpr float DropReach = 24000.f;		// how far to the side of the plane's way anybody can get

// ---------------------------------------------------------------- the way down

void ABWBotController::PickLanding()
{
	const ABWGameState* Match = ABWGameState::Get(this);
	const ABWPlane* Plane = Match ? Match->GetPlane() : nullptr;
	const ABWYard* Yard = ABWYard::Get(this);
	bFalling = true;
	JumpLead = FMath::FRandRange(2500.f, 11000.f);
	Landing = Plane ? FMath::Lerp(Plane->GetStart(), Plane->GetFinish(), (double)FMath::FRand()) : Body->GetActorLocation();
	Landing.Z = 0.0;
	if (!Plane || !Yard) { return; }

	// Somewhere with something in it, that can be reached from here and has nothing over it.
	const FVector From = Plane->GetStart();
	const FVector Way = Plane->GetWay();
	const double Length = FVector::Dist2D(From, Plane->GetFinish());
	const TArray<TObjectPtr<ABWLoot>>& Things = Match->GetLoot();
	float Best = -TNumericLimits<float>::Max();
	for (int32 Try = 0; Try < 24; ++Try)
	{
		FVector Spot = FVector::ZeroVector;
		bool bGun = false;
		if (Things.Num() && Try < 20)
		{
			const ABWLoot* Thing = Things[FMath::RandHelper(Things.Num())];
			if (!Thing) { continue; }
			Spot = Thing->GetActorLocation();
			bGun = Thing->GetKind() == EBWLoot::Gun;
		}
		else if (Yard->Hotspots.Num()) { Spot = Yard->Hotspots[FMath::RandHelper(Yard->Hotspots.Num())]; }
		const FVector To = (Spot - From) * FVector(1.0, 1.0, 0.0);
		const double Along = To.Dot(Way);
		const double Aside = (To - Way * Along).Size2D();
		if (Aside > DropReach || Along < -4000.0 || Along > Length + DropReach * 0.5) { continue; }
		if (!HasLine(Spot + FVector(0.f, 0.f, 120.f), Spot + FVector(0.f, 0.f, 9000.f))) { continue; }
		const float Score = (bGun ? 0.7f : 0.f) + FMath::FRand() - (float)(Aside / DropReach) * 0.5f;
		if (Score > Best)
		{
			Best = Score;
			Landing = Spot;
		}
	}
}

void ABWBotController::Descend()
{
	if (!bFalling) { PickLanding(); }
	Body->SetTrigger(false);
	const ABWGameState* Match = ABWGameState::Get(this);
	const ABWPlane* Plane = Match ? Match->GetPlane() : nullptr;
	if (Body->GetDrop() == EBWDrop::Aboard)
	{
		if (Plane && (Landing - Plane->GetPlace()).Dot(Plane->GetWay()) < JumpLead) { Body->PullCord(); }
		return;
	}
	const FVector Me = Body->GetActorLocation();
	const FVector To = (Landing - Me) * FVector(1.0, 1.0, 0.0);
	const float Off = (float)To.Size2D();
	const bool bOpen = Body->GetDrop() == EBWDrop::Chute;
	// Flat out while there is a way to go, and straight down once it is underneath.
	const float Pitch = bOpen ? -20.f : Off > 0.35f * Body->GetFall() ? -12.f : -68.f;
	const FRotator Facing(Pitch, Off > 250.f ? (float)To.Rotation().Yaw : (float)GetControlRotation().Yaw, 0.f);
	SetControlRotation(FMath::RInterpTo(GetControlRotation(), Facing, GetWorld()->GetDeltaSeconds(), 3.f));
	Body->FaceRotation(GetControlRotation(), GetWorld()->GetDeltaSeconds());
	// What the body does on its own counts too, see ABWCharacter::UpdateDrop.
	const FVector Want = (To * 0.6).GetClampedToMaxSize(bOpen ? 1100.0 : 2400.0);
	const FVector Push = ((Want - Body->GetActorForwardVector().GetSafeNormal2D() * (bOpen ? 320.0 : 250.0)) / (bOpen ? 850.0 : 1700.0)).GetClampedToMaxSize(1.0);
	Body->AddMovementInput(Push.GetSafeNormal(), (float)Push.Size());
}

void ABWBotController::Settle()
{
	bFalling = false;
	const UBWNavGrid* Grid = GetWorld()->GetSubsystem<UBWNavGrid>();
	const FVector Feet = Body->GetActorLocation() - FVector(0.f, 0.f, 88.f);
	FVector Floor;
	if (!Grid || (Grid->Nearest(Feet + FVector(0.f, 0.f, 60.f), Floor, 250.f) && FMath::Abs(Floor.Z - Feet.Z) < 140.0)) { return; }
	if (Grid->Nearest(Feet, Floor, 6000.f)) { Body->PutAt(Floor); }
}

// ---------------------------------------------------------------- on the ground

bool ABWBotController::MindTheRing()
{
	const ABWGameState* Match = ABWGameState::Get(this);
	const ABWRing* Ring = Match ? Match->GetRing() : nullptr;
	const UBWNavGrid* Grid = GetWorld()->GetSubsystem<UBWNavGrid>();
	if (!Ring || !Grid) { return false; }
	const float Now = GetWorld()->GetTimeSeconds();
	const FVector Me = Body->GetActorLocation();
	const FBWRingStep& Step = Ring->GetStep();
	const float Short = (float)FVector::Dist2D(Me, FVector(Step.To)) - Step.ToRadius;		// of being inside when it stops
	if (Short <= 0.f) { return false; }
	const float Outside = Ring->GetDistance(Me);
	const float Spare = (Ring->IsMoving() ? 0.f : Ring->GetCountdown()) - Short / 380.f;		// it is never a straight line
	const FSighting* Seen = Target.IsValid() ? FindSighting(Target.Get()) : nullptr;
	if (Outside < -300.f && (Spare > 8.f || (Seen && Seen->bVisible))) { return false; }		// time enough, or something more pressing
	if (Path.Num() && (Ring->WillCover(Path.Last(), 100.f) || FVector::Dist2D(Path.Last(), FVector(Step.To)) < FVector::Dist2D(Me, FVector(Step.To)) - 1500.0)) { return true; }		// on the way
	if (Now < NextLeg) { return Path.Num() > 0; }
	NextLeg = Now + 0.9f;
	// A stretch at a time, because looking for a way right across the city takes too long.
	const FVector Way = (FVector(Step.To) - Me).GetSafeNormal2D();
	const float Leg = FMath::Min(Short + FMath::FRandRange(0.2f, 1.f) * FMath::Max(500.f, Step.ToRadius * 0.6f), 8000.f);
	for (int32 Try = 0; Try < 5; ++Try)
	{
		const FVector There = Me + Way.RotateAngleAxis(FMath::FRandRange(-16.f, 16.f) * Try, FVector::UpVector) * Leg;
		FVector Floor;
		if (!Grid->RandomNear(There, 0.f, 700.f, Floor) && !Grid->Nearest(There, Floor, 1500.f)) { continue; }
		if (Plan != EPlan::Roam) { SetPlan(EPlan::Roam); }
		GoTo(Floor, true);
		if (Path.Num()) { return true; }
	}
	return false;
}

bool ABWBotController::SeekLoot()
{
	const ABWGameState* Match = ABWGameState::Get(this);
	if (!Match || !Match->Is(EBWMode::Royale)) { return false; }
	const float Now = GetWorld()->GetTimeSeconds();
	const FVector Me = Body->GetActorLocation();
	const int32 Guns = Body->GetGuns().Num() - 1;		// besides the pistol
	if (ABWLoot* Thing = Prize.Get(); Thing && !Thing->IsTaken() && Body->Wants(*Thing) && Now - PrizeSince < 16.f)
	{
		const FVector Off = Thing->GetActorLocation() - Me;
		if (Off.Size2D() < 120.0 && FMath::Abs(Off.Z + 88.0) < 130.0)
		{
			Body->AskFor(Thing);
			Prize = nullptr;
			NextPrize = Now + FMath::FRandRange(0.5f, 1.3f);
			return true;
		}
		if (Path.Num() == 0) { GoTo(Thing->GetActorLocation(), Guns <= 0 || Off.Size2D() > 2500.0); }
		if (Path.Num()) { return true; }
	}
	Prize = nullptr;
	if (Now < NextPrize) { return false; }
	NextPrize = Now + 0.6f;

	// Nearly anything will do until there is a proper gun. After that it has to be on the way.
	const ABWRing* Ring = Match->GetRing();
	const float Far = Guns <= 0 ? 8000.f : Guns < 2 ? 3500.f : 2200.f;
	float Best = Far;
	for (ABWLoot* Thing : Match->GetLoot())
	{
		if (!Thing || Thing->IsTaken() || Thing->GetKind() == EBWLoot::Ammo) { continue; }
		const bool bGun = Thing->GetKind() == EBWLoot::Gun;
		if (bGun ? Guns >= 2 || Body->Has(Thing->GetGun()) : Guns <= 0 || !Body->Wants(*Thing)) { continue; }
		const FVector Off = Thing->GetActorLocation() - Me;
		const float Price = (float)Off.Size2D() * FMath::FRandRange(0.8f, 1.25f) + 4.f * FMath::Max(0.f, FMath::Abs((float)Off.Z + 88.f) - 100.f);
		if (Price >= Best || (Ring && !Ring->WillCover(Thing->GetActorLocation(), 0.f) && Ring->GetCountdown() < 25.f)) { continue; }
		Best = Price;
		Prize = Thing;
	}
	if (!Prize.IsValid()) { return false; }
	PrizeSince = Now;
	GoTo(Prize->GetActorLocation(), true);
	if (Path.Num() == 0)
	{
		Prize = nullptr;
		NextPrize = Now + 2.f;
	}
	return Path.Num() > 0;
}
