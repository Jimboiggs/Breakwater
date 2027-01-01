#include "BWQuad.h"
#include "BWAssets.h"
#include "BWCharacter.h"
#include "BWEffects.h"
#include "BWGameMode.h"
#include "BWPlayerController.h"
#include "BWYard.h"
#include "Breakwater.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "Sound/SoundWave.h"

const FBWRideSpec& ABWQuad::SpecOf(EBWRide Which)
{
	static const TArray<FBWRideSpec> Table = []
	{
		TArray<FBWRideSpec> T;
		T.AddDefaulted();		// the quad bike is what the defaults describe
		T[0].Places = { { FVector(-54.f, 0.f, 84.f), true } };						// squatting on the rack

		FBWRideSpec Tug;
		Tug.Name = TEXT("BAGGAGE TUG");
		Tug.Model = TEXT("Tug");
		Tug.Paints = 3;
		Tug.bAstride = false;
		Tug.Weight = 3.f;
		Tug.WheelAt[0] = { 88.0, -54.0 };
		Tug.WheelAt[1] = { 88.0, 54.0 };
		Tug.WheelAt[2] = { -72.0, -56.0 };
		Tug.WheelAt[3] = { -72.0, 56.0 };
		Tug.WheelFront = 27.f;
		Tug.WheelBack = 32.f;
		Tug.HullHalf = FVector(138.f, 68.f, 34.f);
		Tug.HullHeight = 70.f;
		Tug.BarsAt = FVector(14.f, 0.f, 108.f);
		Tug.Column = FVector(-0.5f, 0.f, 0.866f);
		Tug.BarsLock = 95.f;
		Tug.Seat = FVector(-42.f, 0.f, 96.f);
		Tug.Reach = 270.f;
		Tug.CameraHeight = 165.f;
		Tug.CameraBack = 520.f;
		Tug.Lean = 0.25f;
		Tug.SoundPitch = 0.62f;
		Tug.Toughness = 420.f;
		Tug.BlastScale = 1.5f;
		Tug.Heart = FVector(70.f, 0.f, 85.f);
		Tug.Motion.TopSpeed = 980.f;
		Tug.Motion.TopReverse = 380.f;
		Tug.Motion.Pull = 620.f;
		Tug.Motion.Brakes = 1500.f;
		Tug.Motion.Grip = 9.f;
		Tug.Motion.DriftGrip = 3.f;
		Tug.Motion.TightestTurn = 260.f;
		Tug.Motion.Cornering = 900.f;
		Tug.Places = { { FVector(-122.f, 0.f, 82.f), false } };						// on the back, behind the seat
		T.Add(Tug);

		FBWRideSpec Suv;
		Suv.Name = TEXT("4X4");
		Suv.Model = TEXT("Suv");
		Suv.Paints = 4;
		Suv.bAstride = false;
		Suv.WheelAt[0] = { 122.0, -74.0 };
		Suv.WheelAt[1] = { 122.0, 74.0 };
		Suv.WheelAt[2] = { -114.0, -74.0 };
		Suv.WheelAt[3] = { -114.0, 74.0 };
		Suv.WheelFront = 38.f;
		Suv.WheelBack = 38.f;
		Suv.HullHalf = FVector(204.f, 88.f, 72.f);
		Suv.HullHeight = 118.f;
		Suv.BarsAt = FVector(44.f, -38.f, 106.f);
		Suv.Column = FVector(-0.5f, 0.f, 0.866f);
		Suv.BarsLock = 130.f;
		Suv.Seat = FVector(-12.f, -38.f, 94.f);
		Suv.Reach = 310.f;
		Suv.CameraHeight = 205.f;
		Suv.CameraBack = 640.f;
		Suv.Lean = 0.55f;
		Suv.SoundPitch = 0.72f;
		Suv.Toughness = 620.f;
		Suv.BlastScale = 1.7f;
		Suv.Weight = 5.f;
		Suv.Lethal = 560.f;
		Suv.Heart = FVector(140.f, 0.f, 85.f);
		Suv.Motion.TopSpeed = 1950.f;		// 70 km/h
		Suv.Motion.TopReverse = 560.f;
		Suv.Motion.Pull = 860.f;
		Suv.Motion.Brakes = 1900.f;
		Suv.Motion.Grip = 6.f;
		Suv.Motion.DriftGrip = 1.7f;
		Suv.Motion.TightestTurn = 420.f;
		Suv.Motion.Cornering = 1200.f;
		Suv.Places = { { FVector(-30.f, 108.f, 46.f), false }, { FVector(-30.f, -108.f, 46.f), false } };		// on the running boards
		T.Add(Suv);

		FBWRideSpec Truck;
		Truck.Name = TEXT("TRUCK");
		Truck.Model = TEXT("Truck");
		Truck.Paints = 3;
		Truck.bAstride = false;
		Truck.WheelAt[0] = { 205.0, -92.0 };
		Truck.WheelAt[1] = { 205.0, 92.0 };
		Truck.WheelAt[2] = { -178.0, -92.0 };
		Truck.WheelAt[3] = { -178.0, 92.0 };
		Truck.WheelFront = 56.f;
		Truck.WheelBack = 56.f;
		Truck.HullHalf = FVector(318.f, 112.f, 118.f);
		Truck.HullHeight = 180.f;
		Truck.BarsAt = FVector(262.f, -55.f, 212.f);
		Truck.Column = FVector(-0.5f, 0.f, 0.866f);
		Truck.BarsLock = 160.f;
		Truck.Seat = FVector(206.f, -55.f, 200.f);
		Truck.Reach = 430.f;
		Truck.CameraHeight = 320.f;
		Truck.CameraBack = 980.f;
		Truck.Lean = 0.4f;
		Truck.SoundPitch = 0.46f;
		Truck.Toughness = 1000.f;
		Truck.BlastScale = 2.3f;
		Truck.Weight = 16.f;
		Truck.Lethal = 420.f;
		Truck.Heart = FVector(190.f, 0.f, 120.f);
		Truck.Motion.TopSpeed = 1380.f;		// 50 km/h
		Truck.Motion.TopReverse = 420.f;
		Truck.Motion.Pull = 460.f;
		Truck.Motion.Brakes = 1350.f;
		Truck.Motion.Grip = 8.f;
		Truck.Motion.DriftGrip = 2.6f;
		Truck.Motion.TightestTurn = 640.f;
		Truck.Motion.Cornering = 760.f;
		Truck.Places = { { FVector(-150.f, 55.f, 128.f), false }, { FVector(-150.f, -55.f, 128.f), false }, { FVector(-262.f, 45.f, 128.f), false }, { FVector(-262.f, -45.f, 128.f), false } };		// in the open half of the bed
		T.Add(Truck);
		return T;
	}();
	return Table[FMath::Clamp((int32)Which, 0, Table.Num() - 1)];
}

static constexpr float HarmlessSpeed = 260.f;
static constexpr float AnswerFor = 4.f;

ABWQuad::ABWQuad()
{
	PrimaryActorTick.bCanEverTick = true;
	Tags.Add(TEXT("Metal"));
	// We send where it is ourselves, see FBWRidePose.
	bReplicates = true;
	bAlwaysRelevant = true;
	SetReplicatingMovement(false);
	SetNetUpdateFrequency(30.f);
	SetMinNetUpdateFrequency(30.f);

	Hull = CreateDefaultSubobject<UBoxComponent>(TEXT("Hull"));
	RootComponent = Hull;
	Hull->SetBoxExtent(FVector(80.f, 50.f, 1.f));
	Hull->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	// The body blocks people and bullets. The bike's own movement uses the box above, tested by hand.
	auto MakePart = [this](const TCHAR* Name)
	{
		UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Part->SetupAttachment(Hull);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->bReceivesDecals = false;
		return Part;
	};
	Body = MakePart(TEXT("Body"));
	Body->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Body->SetCollisionObjectType(ECC_Vehicle);
	Body->SetCollisionResponseToAllChannels(ECR_Ignore);
	Body->SetCollisionResponseToChannel(ECC_BWBullet, ECR_Block);
	Body->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	Body->SetCanEverAffectNavigation(false);
	Body->CanCharacterStepUpOn = ECB_No;
	Bars = MakePart(TEXT("Bars"));
	for (int32 i = 0; i < 4; ++i) { Wheels.Add(MakePart(*FString::Printf(TEXT("Wheel%d"), i))); }

	auto MakeSound = [this](const TCHAR* Name)
	{
		UAudioComponent* Sound = CreateDefaultSubobject<UAudioComponent>(Name);
		Sound->SetupAttachment(Hull);
		Sound->SetRelativeLocation(FVector(0.f, 0.f, 60.f));
		Sound->bAutoActivate = false;
		Sound->bAllowSpatialization = true;
		return Sound;
	};
	Engine = MakeSound(TEXT("Engine"));
	Skid = MakeSound(TEXT("Skid"));
}

void ABWQuad::BeginPlay()
{
	Super::BeginPlay();
	if (const UBWAssets* Assets = UBWAssets::Get(this))
	{
		Engine->SetSound(Assets->QuadEngine);
		Skid->SetSound(Assets->QuadSkid);
		Engine->AttenuationSettings = Assets->GetVehicleFalloff();
		Skid->AttenuationSettings = Assets->GetVehicleFalloff();
	}
	if (ABWGameState* Match = ABWGameState::Get(this)) { Match->Keep(this, true); }
	if (HasAuthority()) { return; }
	const FVector At = GetActorLocation();
	Motion.X = At.X;
	Motion.Y = At.Y;
	Motion.Z = At.Z;
	Motion.Yaw = FMath::DegreesToRadians(GetActorRotation().Yaw);
	Dress();
	Blacken();
	TakePose(LatestPose);
	TakeSeats();
	TakePlaces();
}

void ABWQuad::EndPlay(const EEndPlayReason::Type Reason)
{
	if (ABWGameState* Match = ABWGameState::Get(this)) { Match->Keep(this, false); }
	Super::EndPlay(Reason);
}

void ABWQuad::SetHome(const FTransform& Where, EBWRide InKind, int32 PaintIndex)
{
	Home = Where;
	Kind = InKind;
	Paint = PaintIndex;
	Dress();
	GoHome();
}

void ABWQuad::Dress()
{
	const FBWRideSpec& Spec = GetSpec();
	// The tuning is this kind's, but it stays where it is.
	const FBWQuadMotion Was = Motion;
	Motion = Spec.Motion;
	Motion.X = Was.X;
	Motion.Y = Was.Y;
	Motion.Z = Was.Z;
	Motion.Yaw = Was.Yaw;
	Toughness = Spec.Toughness;
	BlastScale = Spec.BlastScale;
	Heart = Spec.Heart;
	ReplaceAfter = 30.f;
	Bars->SetRelativeLocation(Spec.BarsAt);
	if (const UBWAssets* Assets = UBWAssets::Get(this))
	{
		const FBWRideAssets& Parts = Assets->Ride(Kind);
		Body->SetStaticMesh(Parts.Body);
		Bars->SetStaticMesh(Parts.Bars);
		for (int32 i = 0; i < 4; ++i) { Wheels[i]->SetStaticMesh(i < 2 ? Parts.WheelFront : Parts.WheelBack); }
		// The painted panels are the one slot named after the paint.
		const int32 Slot = Body->GetMaterialIndex(*FString::Printf(TEXT("MI_%sPaint"), Spec.Model));
		if (Slot != INDEX_NONE && Parts.Paints.Num()) { Body->SetMaterial(Slot, Parts.Paints[Paint % Parts.Paints.Num()]); }
	}
}

void ABWQuad::GoHome()
{
	if (Driver.IsValid()) { Dismount(); }
	for (int32 i = 0; i < MostPlaces; ++i)
	{
		if (Riders[i]) { SetPlace(i, nullptr); }
	}
	LastDriver = nullptr;
	LeftAt = -100.f;
	Struck.Reset();
	Motion.Stop();
	Motion.X = Home.GetLocation().X;
	Motion.Y = Home.GetLocation().Y;
	Motion.Z = Home.GetLocation().Z + 30.f;
	Motion.Yaw = FMath::DegreesToRadians(Home.Rotator().Yaw);
	Motion.bAirborne = true;		// drops the last few centimetres onto its wheels
	Throttle = SteerInput = 0.f;
	bHandbrake = false;
	bResting = false;
	Pitch = Roll = 0.f;
	Follow.Slip = FBWSlip();
	LatestPose = MakePose();
	SetActorLocationAndRotation(FVector(Motion.X, Motion.Y, Motion.Z), FRotator(0.f, FMath::RadiansToDegrees(Motion.Yaw), 0.f), false, nullptr, ETeleportType::TeleportPhysics);
}

void ABWQuad::GetPanels(TArray<UStaticMeshComponent*>& Out) const
{
	Out.Add(Body);
	Out.Add(Bars);
	for (UStaticMeshComponent* Wheel : Wheels) { Out.Add(Wheel); }
}

void ABWQuad::OnBlown()
{
	if (!HasAuthority()) { return; }		// the host throws them off, and moves what is left
	// The rider is dealt with by the blast itself, a moment after this.
	if (ABWCharacter* Rider = Driver.Get())
	{
		Dismount();
		if (Rider->IsAlive() && !Rider->IsPuppet()) { Rider->LaunchCharacter(FVector(0.f, 0.f, 380.f), true, true); }
	}
	for (int32 i = 0; i < MostPlaces; ++i)
	{
		if (Riders[i]) { SetPlace(i, nullptr); }
	}
	Throttle = SteerInput = 0.f;
	Motion.VX *= 0.4f;
	Motion.VY *= 0.4f;
	Motion.VZ = 420.f;		// it jumps
	Motion.bAirborne = true;
	bResting = false;
}

void ABWQuad::Restore()
{
	const bool bWas = IsWrecked();
	Super::Restore();
	if (bWas && HasAuthority()) { GoHome(); }
}

void ABWQuad::SetControls(float InThrottle, float InSteer, bool bInHandbrake)
{
	Throttle = FMath::Clamp(InThrottle, -1.f, 1.f);
	SteerInput = FMath::Clamp(InSteer, -1.f, 1.f);
	bHandbrake = bInHandbrake;
	if (Throttle != 0.f) { bResting = false; }
}

// ---------------------------------------------------------------- getting on and off

bool ABWQuad::IsNear(const ABWCharacter* Who, float Times) const
{
	return FVector::Dist2D(Who->GetActorLocation(), GetActorLocation()) < GetSpec().Reach * Times && FMath::Abs(Who->GetActorLocation().Z - 91.f - GetActorLocation().Z) < 120.f * Times;
}

bool ABWQuad::CanMount(const ABWCharacter* Who) const
{
	const ABWGameState* Match = ABWGameState::Get(this);
	if (!Who || !Who->IsAlive() || Who->IsSeated() || Who->IsBusy() || Who->IsThrowing() || Who->IsClimbing() || IsWrecked() || GetSpeed() >= 450.f || !IsNear(Who, 1.f)) { return false; }
	if (Match && !Match->GetOptions().HasRides()) { return false; }
	// Not while somebody from the other side is standing on it.
	for (const TWeakObjectPtr<ABWCharacter>& Each : Aboard)
	{
		if (Each.IsValid() && Each->IsEnemyOf(Who)) { return false; }
	}
	return !Driver.IsValid();
}

int32 ABWQuad::FreePlace() const
{
	for (int32 i = 0; i < FMath::Min(GetSpec().Places.Num(), MostPlaces); ++i)
	{
		if (!Aboard[i].IsValid()) { return i; }
	}
	return -1;
}

bool ABWQuad::CanBoard(const ABWCharacter* Who) const
{
	const ABWCharacter* At = Driver.Get();
	if (!Who || !At || At->IsEnemyOf(Who) || Who->Team == BWTeam::None || !Who->IsAlive() || Who->IsSeated() || Who->IsBusy() || Who->IsThrowing() || Who->IsClimbing()) { return false; }
	return !IsWrecked() && GetSpeed() < 450.f && FreePlace() >= 0 && IsNear(Who, 1.f);
}

void ABWQuad::Mount(ABWCharacter* Who)
{
	if (!CanMount(Who) && !CanBoard(Who)) { return; }
	if (HasAuthority()) { AskedToMount(Who); }
	else { Who->ServerMount(this); }
}

void ABWQuad::AskedToMount(ABWCharacter* Who)
{
	// They could see that it was free and near enough. All that matters here is that nobody else got there first.
	if (!Who || !Who->IsAlive() || IsWrecked()) { return; }
	if (Who->IsAboard() && Who->GetQuad() == this)
	{
		TakeWheel(Who);
		return;
	}
	if (Who->IsSeated() || !IsNear(Who, 2.f)) { return; }
	if (!Driver.IsValid()) { SetSeat(Who); }
	else if (const int32 Free = FreePlace(); Free >= 0 && !Driver->IsEnemyOf(Who)) { SetPlace(Free, Who); }
}

void ABWQuad::TakeWheel(ABWCharacter* Who)
{
	if (!Who || Driver.IsValid() || !Who->IsAboard() || Who->GetQuad() != this) { return; }
	if (!HasAuthority())
	{
		Who->ServerMount(this);
		return;
	}
	SetPlace(Who->GetPlace() - 1, nullptr);
	SetSeat(Who);
}

void ABWQuad::Alight(ABWCharacter* Who)
{
	if (!Who || Who->GetQuad() != this) { return; }
	if (Who->IsRiding())
	{
		Dismount();
		return;
	}
	const int32 Which = Who->GetPlace() - 1;
	if (HasAuthority())
	{
		SetPlace(Which, nullptr);
		return;
	}
	if (Who->IsMine() && Who->IsAlive() && !Who->IsActorBeingDestroyed()) { Who->ServerDismount(this, MakePose()); }
	PutAshore(Which);
}

// ---------------------------------------------------------------- passengers

void ABWQuad::SetPlace(int32 Which, ABWCharacter* Who)
{
	Riders[Which] = Who;
	TakePlaces();
	ForceNetUpdate();
}

void ABWQuad::TakePlaces()
{
	for (int32 i = 0; i < MostPlaces; ++i)
	{
		ABWCharacter* Who = Riders[i];
		if (Aboard[i].Get() == Who) { continue; }
		if (Aboard[i].IsValid()) { PutAshore(i); }
		if (!Who || !Who->IsAlive()) { continue; }
		// News of somebody else getting on can cross with ours of getting off.
		const float* Off = Struck.Find(Who);
		if (!HasAuthority() && Who->IsMine() && Off && GetWorld()->GetTimeSeconds() < *Off) { continue; }
		PutAboard(i, Who);
	}
}

void ABWQuad::PutAboard(int32 Which, ABWCharacter* Who)
{
	if (!GetSpec().Places.IsValidIndex(Which)) { return; }
	if (ABWQuad* Other = Who->GetQuad())
	{
		if (Who->IsRiding()) { Other->PutOff(); }
		else { Other->PutAshore(Who->GetPlace() - 1); }
	}
	Aboard[Which] = Who;
	bResting = false;
	Who->EnterQuad(this, Which + 1);
	Who->AttachToComponent(Hull, FAttachmentTransformRules::KeepWorldTransform);
	CarryPlaces((float)GetActorRotation().Yaw);
	if (const UBWAssets* Assets = UBWAssets::Get(this)) { Assets->PlayAt(this, Assets->Land, Who->GetActorLocation(), 0.6f, 1.1f); }
}

void ABWQuad::PutAshore(int32 Which)
{
	ABWCharacter* Who = Aboard[Which].Get();
	Aboard[Which] = nullptr;
	if (!Who) { return; }
	const bool bPlace = Who->IsAlive() && !Who->IsPuppet() && !Who->IsActorBeingDestroyed();
	FVector Spot = Who->GetActorLocation();
	if (bPlace) { FindExit(Who, Who->GetActorRightVector().Dot(GetActorRightVector()) != 0.f && GetActorTransform().InverseTransformPosition(Spot).Y > 0.0, Spot); }
	Struck.Add(Who, GetWorld()->GetTimeSeconds() + 1.f);		// so that it doesn't run them over as they step off
	Who->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	const float Yaw = Who->GetController() ? (float)Who->GetController()->GetControlRotation().Yaw : (float)Who->GetActorRotation().Yaw;
	if (bPlace) { Who->SetActorLocationAndRotation(Spot, FRotator(0.f, Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics); }
	Who->LeaveQuad(GetVelocity());
}

/** Keeps passengers on their feet and in their places, and turns them as it turns. */
void ABWQuad::CarryPlaces(float YawBefore)
{
	const float Turned = FRotator::NormalizeAxis((float)GetActorRotation().Yaw - YawBefore);
	for (int32 i = 0; i < MostPlaces; ++i)
	{
		ABWCharacter* Who = Aboard[i].Get();
		if (!Who || !Who->IsAlive() || !GetSpec().Places.IsValidIndex(i)) { continue; }
		const FVector Feet = GetActorTransform().TransformPosition(GetSpec().Places[i].Feet);
		float Yaw = (float)Who->GetActorRotation().Yaw;
		if (!Who->IsPuppet() && Who->GetController())
		{
			// What they are looking at swings round with them, or every corner would throw their aim off.
			FRotator View = Who->GetController()->GetControlRotation();
			View.Yaw += Turned;
			Who->GetController()->SetControlRotation(View);
			Yaw = (float)View.Yaw;
		}
		Who->SetActorLocationAndRotation(Feet + FVector(0.f, 0.f, Who->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()), FRotator(0.f, Yaw, 0.f), false, nullptr, ETeleportType::None);
	}
}

void ABWQuad::OnRep_Riders()
{
	if (HasActorBegunPlay()) { TakePlaces(); }
}

void ABWQuad::SetSeat(ABWCharacter* Who)
{
	Seat.Who = Who;
	++Seat.Turn;
	TakeSeats();
	ForceNetUpdate();
}

void ABWQuad::TakeSeats()
{
	ABWCharacter* Who = Seat.Who;
	if (Driver.Get() == Who) { return; }
	if (Driver.IsValid()) { PutOff(); }
	if (Who && Who->IsAlive()) { PutOn(Who); }
}

void ABWQuad::PutOn(ABWCharacter* Who)
{
	if (ABWQuad* Other = Who->GetQuad())
	{
		if (Who->IsAboard()) { Other->PutAshore(Who->GetPlace() - 1); }
		else if (Other != this) { Other->PutOff(); }
	}
	Driver = Who;
	LastDriver = Who;
	bResting = false;
	CoastUntil = 0.f;
	OwnTurn = MovesHere() ? Seat.Turn : -1;
	Who->EnterQuad(this, 0);
	Who->AttachToComponent(Hull, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	Who->SetActorRelativeLocation(GetSpec().Seat);
	Who->SetActorRelativeRotation(FRotator::ZeroRotator);
	Revs = 0.f;
	Engine->SetVolumeMultiplier(0.4f);
	Engine->Play();
	if (const UBWAssets* Assets = UBWAssets::Get(this)) { Assets->PlayAt(this, Assets->QuadStart, GetActorLocation(), 0.8f); }
}

bool ABWQuad::FindExit(const ABWCharacter* Who, bool bRightFirst, FVector& OutPlace) const
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BWQuadExit), false, this);
	Params.AddIgnoredActor(Who);
	const FCollisionObjectQueryParams Solid(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_WorldDynamic) | ECC_TO_BITFIELD(ECC_Vehicle) | ECC_TO_BITFIELD(ECC_Pawn));
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(36.f, 88.f);
	const FVector Sat = GetActorLocation() + FVector(0.f, 0.f, 111.f);
	const float Wide = (GetSpec().HullHalf.Y + 55.f) * (bRightFirst ? -1.f : 1.f);
	const float Long = GetSpec().HullHalf.X + 68.f;
	const FRotator Level(0.f, GetActorRotation().Yaw, 0.f);
	for (const FVector& Way : { FVector(-10.f, -Wide, 0.f), FVector(-10.f, Wide, 0.f), FVector(-Long, 0.f, 0.f), FVector(Long, 0.f, 0.f), FVector(-Long * 0.8f, -Wide, 0.f), FVector(-Long * 0.8f, Wide, 0.f), FVector(0.f, 0.f, 75.f) })
	{
		const FVector Place = Sat + Level.RotateVector(Way);
		FHitResult Hit;
		// Nothing in the way, and not on the far side of a wall.
		if (GetWorld()->OverlapAnyTestByObjectType(Place, FQuat::Identity, Solid, Shape, Params)) { continue; }
		if (GetWorld()->LineTraceSingleByObjectType(Hit, Sat, Place, FCollisionObjectQueryParams(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_WorldDynamic)), Params)) { continue; }
		OutPlace = Place;
		return true;
	}
	OutPlace = Sat + FVector(0.f, 0.f, 75.f);
	return false;
}

void ABWQuad::Dismount()
{
	ABWCharacter* Who = Driver.Get();
	if (!Who) { return; }
	if (!HasAuthority())
	{
		// Off at once, and the host hears about it. Until it has taken over, the thing rolls on from here.
		if (Who->IsMine() && Who->IsAlive() && !Who->IsActorBeingDestroyed())
		{
			CoastUntil = GetWorld()->GetTimeSeconds() + 1.5f;
			Who->ServerDismount(this, MakePose());
		}
		PutOff();
		return;
	}
	if (Who->IsPuppet())
	{
		// We have been watching a moment behind. Pick it up where they really were.
		const FVector Shown = GetActorLocation();
		const float ShownYaw = (float)GetActorRotation().Yaw;
		if (LatestPose.Turn == Seat.Turn)
		{
			Motion.X = LatestPose.At.X;
			Motion.Y = LatestPose.At.Y;
			Motion.Z = LatestPose.At.Z;
			Motion.VX = LatestPose.Velocity.X;
			Motion.VY = LatestPose.Velocity.Y;
			Motion.VZ = LatestPose.Velocity.Z;
			Motion.Yaw = FMath::DegreesToRadians((float)FRotator::DecompressAxisFromShort(LatestPose.Yaw));
			Motion.bAirborne = LatestPose.bAirborne;
		}
		Follow.Slip.Start(Shown - FVector(Motion.X, Motion.Y, Motion.Z), ShownYaw - FMath::RadiansToDegrees(Motion.Yaw));
	}
	SetSeat(nullptr);
}

void ABWQuad::PutOff()
{
	ABWCharacter* Who = Driver.Get();
	Throttle = SteerInput = 0.f;
	bHandbrake = false;
	bResting = false;
	LeftAt = GetWorld()->GetTimeSeconds();
	Engine->FadeOut(0.5f, 0.f);
	Skid->Stop();
	if (!Who)
	{
		Driver = nullptr;
		return;
	}
	// Each PC finds a place for its own people to stand. The rest are told where they went.
	const bool bPlace = Who->IsAlive() && !Who->IsPuppet() && !Who->IsActorBeingDestroyed();
	FVector Place = Who->GetActorLocation();
	if (bPlace) { FindExit(Who, false, Place); }
	Driver = nullptr;
	Who->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	if (bPlace) { Who->SetActorLocationAndRotation(Place, FRotator(0.f, GetActorRotation().Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics); }
	Who->LeaveQuad(GetVelocity());
}

// ---------------------------------------------------------------- between friends' PCs

void ABWQuad::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABWQuad, Kind);
	DOREPLIFETIME(ABWQuad, Paint);
	DOREPLIFETIME(ABWQuad, Seat);
	DOREPLIFETIME(ABWQuad, Riders);
	DOREPLIFETIME(ABWQuad, LatestPose);
}

void ABWQuad::PreReplication(IRepChangedPropertyTracker& ChangedPropertyTracker)
{
	Super::PreReplication(ChangedPropertyTracker);
	if (MovesHere() && !bResting) { LatestPose = MakePose(); }
}

bool ABWQuad::MovesHere() const
{
	if (const ABWCharacter* Who = Driver.Get()) { return !Who->IsPuppet(); }
	return HasAuthority() || GetWorld()->GetTimeSeconds() < CoastUntil;
}

FBWRidePose ABWQuad::MakePose() const
{
	FBWRidePose New;
	New.Time = GetWorld()->GetTimeSeconds();
	New.Turn = Seat.Turn;
	New.At = FVector(Motion.X, Motion.Y, Motion.Z);
	New.Velocity = GetVelocity();
	New.Yaw = FRotator::CompressAxisToShort(FMath::RadiansToDegrees(Motion.Yaw));
	New.Pitch = FRotator::CompressAxisToShort(Pitch);
	New.Roll = FRotator::CompressAxisToShort(Roll);
	New.Steer = (int8)FMath::RoundToInt(FMath::Clamp(Motion.Steer, -1.f, 1.f) * 100.f);
	New.Throttle = (int8)FMath::RoundToInt(Throttle * 100.f);
	New.bAirborne = Motion.bAirborne;
	return New;
}

void ABWQuad::Moved(ABWCharacter* By, const FBWRidePose& New)
{
	if (Driver.Get() != By || New.Turn != Seat.Turn) { return; }		// sent before they knew they were off it
	LatestPose = New;		// and on to everybody else
	TakePose(New);
}

void ABWQuad::Left(ABWCharacter* By, const FBWRidePose& Last)
{
	if (By && By->IsAboard() && By->GetQuad() == this) { SetPlace(By->GetPlace() - 1, nullptr); }
	if (Driver.Get() != By) { return; }
	if (Last.Turn == Seat.Turn) { LatestPose = Last; }
	Dismount();
}

void ABWQuad::TakePose(const FBWRidePose& New)
{
	if (New.Time <= 0.f || New.Turn == OwnTurn) { return; }		// our own, come back to us
	if (Driver.IsValid() && MovesHere()) { return; }
	CoastUntil = 0.f;
	if (New.Turn == LastHeard.Turn)
	{
		// Knocks aren't sent, but they show.
		const bool bLanded = LastHeard.bAirborne && !New.bAirborne;
		const float Jolt = FMath::Max((float)FVector::Dist2D(New.Velocity, LastHeard.Velocity), bLanded ? -(float)LastHeard.Velocity.Z : 0.f);
		const float Now = GetWorld()->GetTimeSeconds();
		if (Jolt > 260.f && Now > NextThud)
		{
			NextThud = Now + 0.25f;
			if (const UBWAssets* Assets = UBWAssets::Get(this)) { Assets->PlayAt(this, Assets->QuadHit, New.At, FMath::Clamp(Jolt / 900.f, 0.2f, 1.f)); }
		}
	}
	LastHeard = New;
	FBWMark Mark;
	Mark.Time = New.Time;
	Mark.Feet = New.At;
	Mark.Velocity = New.Velocity;
	Mark.Yaw = (float)FRotator::DecompressAxisFromShort(New.Yaw);
	Mark.Pitch = (float)FRotator::NormalizeAxis(FRotator::DecompressAxisFromShort(New.Pitch));
	Mark.Roll = (float)FRotator::NormalizeAxis(FRotator::DecompressAxisFromShort(New.Roll));
	Mark.Steer = New.Steer * 0.01f;
	Mark.Push = New.Throttle * 0.01f;
	Mark.Doing = New.bAirborne ? 1 : 0;
	Follow.Add(Mark, New.Turn, GetWorld()->GetTimeSeconds());
}

void ABWQuad::Copy(float DeltaSeconds)
{
	FBWMark Now;
	if (!Follow.At(GetWorld()->GetTimeSeconds(), DeltaSeconds, GetActorLocation(), (float)GetActorRotation().Yaw, Now)) { return; }
	Motion.X = Now.Feet.X;
	Motion.Y = Now.Feet.Y;
	Motion.Z = Now.Feet.Z;
	Motion.VX = Now.Velocity.X;
	Motion.VY = Now.Velocity.Y;
	Motion.VZ = Now.Velocity.Z;
	Motion.Yaw = FMath::DegreesToRadians(Now.Yaw);
	Motion.Steer = Now.Steer;
	Motion.bAirborne = Now.Doing != 0;
	Throttle = Now.Push;
	Pitch = Now.Pitch;
	Roll = Now.Roll;
}

void ABWQuad::OnRep_Seat()
{
	if (HasActorBegunPlay()) { TakeSeats(); }
}

void ABWQuad::OnRep_Pose()
{
	if (HasActorBegunPlay()) { TakePose(LatestPose); }
}

void ABWQuad::OnRep_Look()
{
	if (HasActorBegunPlay()) { Dress(); }
}

// ---------------------------------------------------------------- moving

float ABWQuad::ProbeGround(float Dt)
{
	// One trace per wheel. Their heights also give the bike its lean on slopes and kerbs.
	const FRotator Level(0.f, FMath::RadiansToDegrees(Motion.Yaw), 0.f);
	const FBWRideSpec& Spec = GetSpec();
	const FVector2D (&WheelAt)[4] = Spec.WheelAt;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BWQuadWheel), false, this);
	if (Driver.IsValid()) { Params.AddIgnoredActor(Driver.Get()); }
	const FCollisionObjectQueryParams Solid(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_WorldDynamic));
	float Height[4];
	for (int32 i = 0; i < 4; ++i)
	{
		const FVector At = FVector(Motion.X, Motion.Y, Motion.Z) + Level.RotateVector(FVector(WheelAt[i].X, WheelAt[i].Y, 0.0));
		FHitResult Hit;
		const bool bHit = GetWorld()->LineTraceSingleByObjectType(Hit, At + FVector(0.f, 0.f, 62.f), At - FVector(0.f, 0.f, 420.f), Solid, Params);
		Height[i] = bHit && !Hit.bStartPenetrating ? (float)Hit.ImpactPoint.Z : Motion.Z - (Motion.bAirborne ? 400.f : 0.f);
	}
	const float Front = (Height[0] + Height[1]) * 0.5f;
	const float Back = (Height[2] + Height[3]) * 0.5f;
	const float Ground = (Front + Back) * 0.5f;
	for (int32 i = 0; i < 4; ++i)
	{
		const float Drop = Motion.bAirborne ? -9.f : FMath::Clamp(Height[i] - Ground, -9.f, 9.f) * 0.55f;
		WheelDrop[i] = FMath::FInterpTo(WheelDrop[i], Drop, Dt, 16.f);
	}

	float WantPitch = FMath::RadiansToDegrees(FMath::Atan2(Front - Back, (float)(WheelAt[0].X - WheelAt[2].X)));
	float WantRoll = FMath::RadiansToDegrees(FMath::Atan2((Height[0] + Height[2] - Height[1] - Height[3]) * 0.5f, (float)(WheelAt[1].Y - WheelAt[0].Y)));
	if (Motion.bAirborne)
	{
		WantPitch = FMath::Clamp(Motion.VZ * 0.022f, -16.f, 14.f);
		WantRoll = Motion.Steer * 5.f;
	}
	else
	{
		const float Fast = Motion.Forward() / Motion.TopSpeed;
		WantRoll += -Motion.Steer * Fast * 5.5f * Spec.Lean;					// leans out of the corner on its springs
		WantPitch += FMath::Clamp(Throttle, -1.f, 1.f) * 1.8f * Spec.Lean * (1.f - FMath::Abs(Fast));
	}
	Pitch = FMath::FInterpTo(Pitch, FMath::Clamp(WantPitch, -34.f, 34.f), Dt, Motion.bAirborne ? 3.f : 13.f);
	Roll = FMath::FInterpTo(Roll, FMath::Clamp(WantRoll, -26.f, 26.f), Dt, Motion.bAirborne ? 2.f : 11.f);
	return Ground;
}

void ABWQuad::MoveLevel(float Dt)
{
	// Being pushed by another vehicle goes through the same tests as driving, so nobody is pushed through a wall.
	const FVector2D Push = Shoved.GetClampedToMaxSize(40.0);
	Shoved = FVector2D::ZeroVector;
	UWorld* World = GetWorld();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BWQuadMove), false, this);
	if (Driver.IsValid()) { Params.AddIgnoredActor(Driver.Get()); }
	const FCollisionObjectQueryParams Solid(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_WorldDynamic));
	const float HullHeight = GetSpec().HullHeight;
	const FCollisionShape Shape = FCollisionShape::MakeBox(FVector3f(GetSpec().HullHalf));
	FVector Left(Motion.VX * Dt + Push.X, Motion.VY * Dt + Push.Y, 0.f);

	for (int32 Try = 0; Try < 3 && Left.SizeSquared() > 0.0001; ++Try)
	{
		const FQuat Turn = FRotator(Pitch, FMath::RadiansToDegrees(Motion.Yaw), 0.f).Quaternion();
		const FVector From(Motion.X, Motion.Y, Motion.Z + HullHeight);
		FHitResult Hit;
		if (!World->SweepSingleByObjectType(Hit, From, From + Left, Turn, Solid, Shape, Params))
		{
			Motion.X += Left.X;
			Motion.Y += Left.Y;
			break;
		}
		FVector Normal = Hit.bStartPenetrating ? Hit.Normal : Hit.ImpactNormal;
		if (!Hit.bStartPenetrating && Normal.Z > 0.72f)
		{
			// A slope the wheels can climb: keep going and let the ground probe lift us.
			Motion.X += Left.X;
			Motion.Y += Left.Y;
			break;
		}
		Normal.Z = 0.f;
		if (!Normal.Normalize()) { Normal = -Left.GetSafeNormal(); }
		if (Hit.bStartPenetrating)
		{
			// Turned into something: step back out of it.
			const float Out = FMath::Min(Hit.PenetrationDepth + 0.5f, 14.f);
			Motion.X += Normal.X * Out;
			Motion.Y += Normal.Y * Out;
		}
		else
		{
			const float Safe = FMath::Max(0.f, Hit.Time - 0.02f);
			Motion.X += Left.X * Safe;
			Motion.Y += Left.Y * Safe;
			Left *= 1.f - Hit.Time;
		}
		const float Force = Motion.Bounce(Normal.X, Normal.Y);
		Left -= Normal * FMath::Min(0.0, FVector::DotProduct(Left, Normal));
		const float Now = World->GetTimeSeconds();
		if (Force > 180.f && Now > NextThud)
		{
			NextThud = Now + 0.25f;
			const float Loud = FMath::Clamp(Force / 900.f, 0.2f, 1.f);
			if (const UBWAssets* Assets = UBWAssets::Get(this)) { Assets->PlayAt(this, Assets->QuadHit, From, Loud, 1.1f - 0.25f * Loud); }
			if (Driver.IsValid())
			{
				if (ABWPlayerController* Player = Cast<ABWPlayerController>(Driver->GetController())) { Player->Rumble(Loud, 0.18f); }
			}
		}
	}

	// The edge of the map.
	if (const ABWYard* Yard = ABWYard::Get(this))
	{
		const FVector2D Edge = Yard->HalfExtent - FVector2D(GetSpec().HullHalf.X + 22.0, GetSpec().HullHalf.X + 22.0);
		if (FMath::Abs(Motion.X) > Edge.X)
		{
			Motion.X = FMath::Clamp(Motion.X, -(float)Edge.X, (float)Edge.X);
			Motion.VX *= -0.15f;
		}
		if (FMath::Abs(Motion.Y) > Edge.Y)
		{
			Motion.Y = FMath::Clamp(Motion.Y, -(float)Edge.Y, (float)Edge.Y);
			Motion.VY *= -0.15f;
		}
	}
}

void ABWQuad::Step(float Dt)
{
	Motion.Drive(Throttle, SteerInput, bHandbrake, Dt);
	MoveLevel(Dt);
	const float Landing = Motion.Settle(ProbeGround(Dt), Dt);
	if (Landing > 260.f)
	{
		const float Loud = FMath::Clamp(Landing / 800.f, 0.2f, 1.f);
		if (const UBWAssets* Assets = UBWAssets::Get(this)) { Assets->PlayAt(this, Assets->QuadHit, GetActorLocation(), Loud * 0.8f, 0.8f); }
		if (ABWEffects* Effects = ABWEffects::Get(this)) { Effects->Dust(FVector(Motion.X, Motion.Y, Motion.Z + 10.f), 2.6f); }
		if (Driver.IsValid())
		{
			if (ABWPlayerController* Player = Cast<ABWPlayerController>(Driver->GetController())) { Player->Rumble(Loud, 0.2f); }
		}
	}
}

void ABWQuad::Tick(float DeltaSeconds)
{
	BW_TIME(VehicleTick);
	Super::Tick(DeltaSeconds);
	TickFire(DeltaSeconds);
	const ABWGameState* Match = ABWGameState::Get(this);
	const bool bOurs = MovesHere();
	const float YawBefore = (float)GetActorRotation().Yaw;
	if (HasAuthority())
	{
		// Anybody who has died, or left the match, has let go of it.
		for (int32 i = 0; i < MostPlaces; ++i)
		{
			if (Riders[i] && (!IsValid(Riders[i]) || !Riders[i]->IsAlive())) { SetPlace(i, nullptr); }
		}
	}
	if (bOurs && Match && Match->GetPhase() == EBWMatchPhase::Finished) { SetControls(0.f, 0.f, true); }

	auto Show = [this]
	{
		const FBWSlip& Slip = Follow.Slip;
		SetActorLocationAndRotation(FVector(Motion.X, Motion.Y, Motion.Z) + Slip.Off, FRotator(Pitch, FMath::RadiansToDegrees(Motion.Yaw) + Slip.Yaw, Roll), false, nullptr, ETeleportType::None);
	};
	if (!bOurs)
	{
		Copy(DeltaSeconds);
		Show();
		ShoveQuads();
	}
	else if (!bResting)
	{
		const int32 Steps = FMath::Clamp(FMath::CeilToInt(DeltaSeconds * 60.f), 1, 6);
		const float Dt = FMath::Min(DeltaSeconds, 0.1f) / Steps;
		for (int32 i = 0; i < Steps; ++i) { Step(Dt); }
		ShoveQuads();
		Follow.Forget();
		Follow.Slip.Ease(DeltaSeconds);
		Show();
		RunPeopleOver();
		bResting = !Driver.IsValid() && !Motion.bAirborne && Motion.Speed() < 2.f && FMath::Abs(Motion.VZ) < 5.f && Follow.Slip.Off.IsNearlyZero(0.5);
		if (bResting && HasAuthority()) { LatestPose = MakePose(); }		// the last word until something moves it again
	}
	CarryPlaces(YawBefore);
	UpdateWheels(DeltaSeconds);
	UpdateSound(DeltaSeconds);
	UpdateBeam();

	// Dust off the back wheels.
	const float Now = GetWorld()->GetTimeSeconds();
	const float Sliding = FMath::Abs(Motion.Sideways());
	if (!Motion.bAirborne && Now > NextDust && (Motion.Speed() > 350.f || Sliding > 140.f))
	{
		NextDust = Now + FMath::GetMappedRangeValueClamped(FVector2D(350.f, 1400.f), FVector2D(0.14f, 0.06f), Motion.Speed() + Sliding);
		if (ABWEffects* Effects = ABWEffects::Get(this))
		{
			const int32 Side = FMath::RandRange(2, 3);
			const FVector2D (&WheelAt)[4] = GetSpec().WheelAt;
			Effects->Dust(GetActorTransform().TransformPosition(FVector(WheelAt[Side].X - 18.0, WheelAt[Side].Y, 8.0)), 1.1f + Sliding * 0.002f);
		}
	}

	// Left far from where it belongs with nobody about: put it back so there is always one to find.
	if (HasAuthority() && Match && !Driver.IsValid() && !IsWrecked() && bResting && Now - LeftAt > 35.f && FVector::Dist2D(GetActorLocation(), Home.GetLocation()) > 600.f)
	{
		bool bNear = false;
		for (const ABWCharacter* Who : Match->GetFighters()) { bNear |= Who && Who->IsPlayerControlled() && FVector::Dist2D(Who->GetActorLocation(), GetActorLocation()) < 2500.f; }
		if (!bNear) { GoHome(); }
	}
}

void ABWQuad::UpdateBeam()
{
	const ABWGameState* Match = ABWGameState::Get(this);
	const bool bWant = Driver.IsValid() && !IsWrecked() && Match && Match->GetOptions().IsDark();
	if (bWant && !Beam)
	{
		// One light for both lamps, without shadows: there can be a dozen of these about.
		const FBWRideSpec& Spec = GetSpec();
		Beam = NewObject<USpotLightComponent>(this);
		Beam->SetMobility(EComponentMobility::Movable);
		Beam->SetupAttachment(Hull);
		Beam->SetRelativeLocationAndRotation(FVector(Spec.HullHalf.X + 22.f, 0.f, FMath::Min(Spec.HullHeight + 6.f, 95.f)), FRotator(-5.f, 0.f, 0.f));
		Beam->SetIntensityUnits(ELightUnits::Candelas);
		Beam->SetIntensity(650.f);
		Beam->SetLightColor(FLinearColor(1.f, 0.93f, 0.80f));
		Beam->SetAttenuationRadius(3600.f);
		Beam->SetOuterConeAngle(36.f);
		Beam->SetInnerConeAngle(12.f);
		Beam->SetSourceRadius(9.f);
		Beam->SetCastShadows(false);
		Beam->MaxDrawDistance = 9000.f;
		Beam->MaxDistanceFadeRange = 1500.f;
		Beam->RegisterComponent();
	}
	if (Beam && Beam->IsVisible() != bWant) { Beam->SetVisibility(bWant); }
}

bool ABWQuad::Overlaps(const ABWQuad& Other, FVector2D& OutAway, float& OutDepth) const
{
	// Two boxes seen from above. If there is a side of either one that keeps them apart, they are apart.
	const FVector2D Apart(Motion.X - Other.Motion.X, Motion.Y - Other.Motion.Y);
	const FVector2D A[2] = { FVector2D(FMath::Cos(Motion.Yaw), FMath::Sin(Motion.Yaw)), FVector2D(-FMath::Sin(Motion.Yaw), FMath::Cos(Motion.Yaw)) };
	const FVector2D B[2] = { FVector2D(FMath::Cos(Other.Motion.Yaw), FMath::Sin(Other.Motion.Yaw)), FVector2D(-FMath::Sin(Other.Motion.Yaw), FMath::Cos(Other.Motion.Yaw)) };
	const FVector& P = GetSpec().HullHalf;
	const FVector& Q = Other.GetSpec().HullHalf;
	OutDepth = MAX_flt;
	for (const FVector2D& Way : { A[0], A[1], B[0], B[1] })
	{
		const double Gap = FVector2D::DotProduct(Apart, Way);
		const double Room = P.X * FMath::Abs(FVector2D::DotProduct(A[0], Way)) + P.Y * FMath::Abs(FVector2D::DotProduct(A[1], Way)) + Q.X * FMath::Abs(FVector2D::DotProduct(B[0], Way)) + Q.Y * FMath::Abs(FVector2D::DotProduct(B[1], Way));
		const double Depth = Room - FMath::Abs(Gap);
		if (Depth <= 0.0) { return false; }
		if (Depth < OutDepth)
		{
			OutDepth = (float)Depth;
			OutAway = Gap >= 0.0 ? Way : -Way;
		}
	}
	return true;
}

void ABWQuad::ShoveQuads()
{
	const ABWGameState* Match = ABWGameState::Get(this);
	if (!Match) { return; }
	// Each PC pushes the vehicles that it moves, and leaves the rest to theirs.
	const bool bOurs = MovesHere();
	for (ABWQuad* Other : Match->GetQuads())
	{
		if (!Other || Other == this) { continue; }
		if (FMath::Abs(Motion.Z - Other->Motion.Z) > 90.f) { continue; }
		const bool bTheirs = Other->MovesHere();
		if (!bOurs && (!bTheirs || !Other->bResting)) { continue; }
		FVector2D N;
		float Overlap = 0.f;
		if (!Overlaps(*Other, N, Overlap)) { continue; }
		if (!bOurs)
		{
			Other->bResting = false;		// something from another PC has run into it, so it needs to look for itself
			continue;
		}

		// The heavier one gives less ground and loses less speed.
		const float Mine = GetSpec().Weight;
		const float Theirs = Other->GetSpec().Weight;
		const float MyShare = Theirs / (Mine + Theirs);
		const float Closing = -((Motion.VX - Other->Motion.VX) * N.X + (Motion.VY - Other->Motion.VY) * N.Y);
		Motion.X += N.X * Overlap * MyShare;
		Motion.Y += N.Y * Overlap * MyShare;
		if (bTheirs)
		{
			Other->Shoved += -N * Overlap * (1.f - MyShare);
			Other->bResting = false;
		}
		if (Closing > 0.f)
		{
			Motion.VX += N.X * Closing * 1.4f * MyShare;
			Motion.VY += N.Y * Closing * 1.4f * MyShare;
			if (bTheirs)
			{
				Other->Motion.VX -= N.X * Closing * 1.4f * (1.f - MyShare);
				Other->Motion.VY -= N.Y * Closing * 1.4f * (1.f - MyShare);
			}
			const float Now = GetWorld()->GetTimeSeconds();
			if (Closing > 150.f && Now > NextThud)
			{
				NextThud = Now + 0.3f;
				if (const UBWAssets* Assets = UBWAssets::Get(this)) { Assets->PlayAt(this, Assets->QuadHit, GetActorLocation(), FMath::Clamp(Closing / 800.f, 0.2f, 1.f)); }
			}
		}
	}
}

void ABWQuad::RunPeopleOver()
{
	const ABWGameState* Match = ABWGameState::Get(this);
	const float Speed = Motion.Speed();
	const bool bHost = HasAuthority();
	if (!Match || Speed < 90.f || (!bHost && !Driver.IsValid())) { return; }
	const float Now = GetWorld()->GetTimeSeconds();
	ABWCharacter* Blame = Driver.IsValid() ? Driver.Get() : Now - LeftAt < AnswerFor ? LastDriver.Get() : nullptr;
	const FVector Velocity = GetVelocity();
	const FTransform Me = GetActorTransform();
	const FVector& HullHalf = GetSpec().HullHalf;

	// Copied, because running somebody over can change the list.
	const TArray<TObjectPtr<ABWCharacter>> Everyone = Match->GetFighters();
	for (ABWCharacter* Who : Everyone)
	{
		if (!Who || !Who->IsAlive() || Who == Driver.Get() || Who->IsSeated() || (Who == LastDriver.Get() && Now - LeftAt < 1.5f)) { continue; }
		const FVector Local = Me.InverseTransformPosition(Who->GetActorLocation() - FVector(0.f, 0.f, Who->GetSimpleCollisionHalfHeight()));
		if (FMath::Abs(Local.X) > HullHalf.X + 36.f || FMath::Abs(Local.Y) > HullHalf.Y + 32.f || Local.Z < -150.f || Local.Z > 85.f) { continue; }

		const FVector Towards = (Who->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
		const float Closing = FVector::DotProduct(Velocity - Who->GetVelocity(), Towards);
		if (Closing < 60.f) { continue; }
		const float* Last = Struck.Find(Who);
		if (Last && Now - *Last < 0.45f) { continue; }
		Struck.Add(Who, Now);

		const bool bFoe = !Blame || Who->IsEnemyOf(Blame);
		const FVector Way = (Velocity.GetSafeNormal2D() + Towards * 0.45f + FVector(0.f, 0.f, 0.42f)).GetSafeNormal();
		bool bSurvives = true;
		if (bFoe && Speed > HarmlessSpeed && Match->IsPlaying())
		{
			const float Lethal = GetSpec().Lethal;
			const float Damage = Speed >= Lethal ? 250.f : FMath::GetMappedRangeValueClamped(FVector2D(HarmlessSpeed, Lethal), FVector2D(18.f, 95.f), Speed);
			FHitResult Hit;
			Hit.ImpactPoint = Who->GetChestLocation();
			bSurvives = Who->GetHealth() > Damage;
			if (Blame) { Blame->Strike(Who, Damage, EBWHitZone::Torso, Hit, Way, EBWCause::Quad); }
			else { Who->ReceiveHit(Damage, EBWHitZone::Torso, nullptr, Hit, Way, EBWCause::Quad); }
		}
		if (const UBWAssets* Assets = UBWAssets::Get(this)) { Assets->PlayAt(this, Assets->QuadHit, Who->GetActorLocation(), FMath::Clamp(Speed / 900.f, 0.25f, 1.f), 0.9f); }
		if (Who->IsAlive() && (bHost || bSurvives))
		{
			// Survivors and team mates are knocked clear.
			const float Side = Local.Y >= 0.f ? 1.f : -1.f;
			const FVector Clear = GetActorRightVector() * Side * (220.f + Speed * 0.25f) + Velocity * 0.45f + FVector(0.f, 0.f, 170.f);
			if (bHost) { Who->BeKnocked(Clear); }
			else { Driver->ServerKnock(Who, Clear); }
		}
		const float Keep = 1.f - 0.07f / FMath::Sqrt(GetSpec().Weight);		// a truck hardly notices
		Motion.VX *= Keep;
		Motion.VY *= Keep;
		if (Driver.IsValid())
		{
			if (ABWPlayerController* Player = Cast<ABWPlayerController>(Driver->GetController())) { Player->Rumble(0.8f, 0.2f); }
		}
	}
}

// ---------------------------------------------------------------- what you see and hear

void ABWQuad::UpdateWheels(float DeltaSeconds)
{
	const FBWRideSpec& Spec = GetSpec();
	const FVector2D (&WheelAt)[4] = Spec.WheelAt;
	WheelSpin = FMath::Fmod(WheelSpin + FMath::RadiansToDegrees(Motion.Forward() / Spec.WheelBack) * DeltaSeconds, 360.f);
	const float Lock = Motion.Steer * FMath::GetMappedRangeValueClamped(FVector2D(0.f, Motion.TopSpeed), FVector2D(28.f, 13.f), Motion.Speed());
	for (int32 i = 0; i < 4; ++i)
	{
		Wheels[i]->SetRelativeLocation(FVector(WheelAt[i].X, WheelAt[i].Y, (i < 2 ? Spec.WheelFront : Spec.WheelBack) + WheelDrop[i]));
		// Steer first, then roll about the axle. Left wheels are the same model turned round, so they roll the other way.
		const bool bLeft = i % 2 == 0;
		const FQuat Turn(FVector::UpVector, FMath::DegreesToRadians((i < 2 ? Lock : 0.f) + (bLeft ? 180.f : 0.f)));
		const FQuat Spin(FVector::RightVector, FMath::DegreesToRadians(bLeft ? -WheelSpin : WheelSpin));
		Wheels[i]->SetRelativeRotation(Turn * Spin);
	}
	Bars->SetRelativeRotation(FQuat(Spec.Column, FMath::DegreesToRadians(Motion.Steer * Spec.BarsLock)));
}

void ABWQuad::UpdateSound(float DeltaSeconds)
{
	if (!Driver.IsValid()) { return; }
	const float Fast = FMath::Abs(Motion.Forward()) / Motion.TopSpeed;
	// Three gears' worth of climbing and dropping.
	const float Gear = FMath::Min(Fast * 3.f, 2.999f);
	const float Wanted = 0.30f + 0.48f * FMath::Frac(Gear) + 0.10f * FMath::FloorToFloat(Gear) + (Motion.bAirborne ? 0.3f : 0.f) + 0.12f * FMath::Abs(Throttle);
	Revs = FMath::FInterpTo(Revs, FMath::Min(Wanted, 1.f), DeltaSeconds, 7.f);
	Engine->SetPitchMultiplier(FMath::Lerp(0.62f, 1.75f, Revs) * GetSpec().SoundPitch);
	Engine->SetVolumeMultiplier(FMath::Lerp(0.38f, 0.85f, Revs) * (0.75f + 0.25f * FMath::Abs(Throttle)));

	const float Slide = Motion.bAirborne ? 0.f : FMath::Clamp((FMath::Abs(Motion.Sideways()) - 120.f) / 400.f, 0.f, 1.f);
	if (Slide > 0.02f && !Skid->IsPlaying()) { Skid->Play(); }
	if (Skid->IsPlaying())
	{
		Skid->SetVolumeMultiplier(FMath::Max(Slide * 0.7f, 0.001f));
		if (Slide <= 0.f) { Skid->Stop(); }
	}
}
