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
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInterface.h"
#include "Sound/SoundWave.h"

// Where the wheels sit, matching the model: front left, front right, back left, back right.
static const FVector2D WheelAt[4] = { { 64.0, -43.0 }, { 64.0, 43.0 }, { -62.0, -43.0 }, { -62.0, 43.0 } };
static constexpr float WheelRadius = 29.f;
static const FVector HullHalf(88.f, 50.f, 30.f);
static constexpr float HullHeight = 64.f;
static const FVector BarsAt(38.f, 0.f, 84.f);
static constexpr float LethalSpeed = 640.f;
static constexpr float HarmlessSpeed = 260.f;
static constexpr float AnswerFor = 4.f;

ABWQuad::ABWQuad()
{
	PrimaryActorTick.bCanEverTick = true;
	Tags.Add(TEXT("Metal"));

	Hull = CreateDefaultSubobject<UBoxComponent>(TEXT("Hull"));
	RootComponent = Hull;
	Hull->SetBoxExtent(FVector(HullHalf.X, HullHalf.Y, 1.f));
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
	Bars->SetRelativeLocation(BarsAt);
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
		Body->SetStaticMesh(Assets->QuadBody);
		Bars->SetStaticMesh(Assets->QuadBars);
		for (int32 i = 0; i < 4; ++i) { Wheels[i]->SetStaticMesh(i < 2 ? Assets->QuadWheelFront : Assets->QuadWheelBack); }
		Engine->SetSound(Assets->QuadEngine);
		Skid->SetSound(Assets->QuadSkid);
		Engine->AttenuationSettings = Assets->GetVehicleFalloff();
		Skid->AttenuationSettings = Assets->GetVehicleFalloff();
	}
}

void ABWQuad::SetHome(const FTransform& Where, int32 PaintIndex)
{
	Home = Where;
	if (const UBWAssets* Assets = UBWAssets::Get(this))
	{
		// The painted panels are the one slot named after the paint.
		const int32 Slot = Body->GetMaterialIndex(TEXT("MI_QuadPaint"));
		if (Slot != INDEX_NONE && Assets->QuadPaints.Num()) { Body->SetMaterial(Slot, Assets->QuadPaints[PaintIndex % Assets->QuadPaints.Num()]); }
	}
	GoHome();
}

void ABWQuad::GoHome()
{
	if (Driver.IsValid()) { Dismount(); }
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
	SetActorLocationAndRotation(FVector(Motion.X, Motion.Y, Motion.Z), FRotator(0.f, FMath::RadiansToDegrees(Motion.Yaw), 0.f), false, nullptr, ETeleportType::TeleportPhysics);
}

void ABWQuad::SetControls(float InThrottle, float InSteer, bool bInHandbrake)
{
	Throttle = FMath::Clamp(InThrottle, -1.f, 1.f);
	SteerInput = FMath::Clamp(InSteer, -1.f, 1.f);
	bHandbrake = bInHandbrake;
	if (Throttle != 0.f) { bResting = false; }
}

// ---------------------------------------------------------------- getting on and off

bool ABWQuad::CanMount(const ABWCharacter* Who) const
{
	return Who && Who->IsAlive() && !Who->IsRiding() && !Driver.IsValid() && GetSpeed() < 450.f && FVector::Dist2D(Who->GetActorLocation(), GetActorLocation()) < ReachDistance
		&& FMath::Abs(Who->GetActorLocation().Z - RiderHeight - GetActorLocation().Z) < 120.f;
}

void ABWQuad::Mount(ABWCharacter* Who)
{
	if (!CanMount(Who)) { return; }
	Driver = Who;
	LastDriver = Who;
	bResting = false;
	Who->EnterQuad(this);
	Who->AttachToComponent(Hull, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	Who->SetActorRelativeLocation(FVector(0.f, 0.f, RiderHeight));
	Who->SetActorRelativeRotation(FRotator::ZeroRotator);
	Revs = 0.f;
	Engine->SetVolumeMultiplier(0.4f);
	Engine->Play();
	if (const UBWAssets* Assets = UBWAssets::Get(this)) { Assets->PlayAt(this, Assets->QuadStart, GetActorLocation(), 0.8f); }
}

bool ABWQuad::FindExit(FVector& OutPlace) const
{
	const ABWCharacter* Who = Driver.Get();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BWQuadExit), false, this);
	Params.AddIgnoredActor(Who);
	const FCollisionObjectQueryParams Solid(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_WorldDynamic) | ECC_TO_BITFIELD(ECC_Vehicle) | ECC_TO_BITFIELD(ECC_Pawn));
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(36.f, 88.f);
	const FVector Seat = GetActorLocation() + FVector(0.f, 0.f, RiderHeight + 20.f);
	const FRotator Level(0.f, GetActorRotation().Yaw, 0.f);
	for (const FVector& Way : { FVector(-10.f, -105.f, 0.f), FVector(-10.f, 105.f, 0.f), FVector(-155.f, 0.f, 0.f), FVector(160.f, 0.f, 0.f), FVector(-120.f, -100.f, 0.f), FVector(-120.f, 100.f, 0.f), FVector(0.f, 0.f, 75.f) })
	{
		const FVector Place = Seat + Level.RotateVector(Way);
		FHitResult Hit;
		// Nothing in the way, and not on the far side of a wall.
		if (GetWorld()->OverlapAnyTestByObjectType(Place, FQuat::Identity, Solid, Shape, Params)) { continue; }
		if (GetWorld()->LineTraceSingleByObjectType(Hit, Seat, Place, FCollisionObjectQueryParams(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_WorldDynamic)), Params)) { continue; }
		OutPlace = Place;
		return true;
	}
	OutPlace = Seat + FVector(0.f, 0.f, 75.f);
	return false;
}

void ABWQuad::Dismount()
{
	ABWCharacter* Who = Driver.Get();
	Driver = nullptr;
	Throttle = SteerInput = 0.f;
	bHandbrake = false;
	LeftAt = GetWorld()->GetTimeSeconds();
	Engine->FadeOut(0.5f, 0.f);
	Skid->Stop();
	if (!Who) { return; }
	Driver = Who;
	FVector Place;
	FindExit(Place);
	Driver = nullptr;
	const bool bAlive = Who->IsAlive();
	Who->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	if (bAlive) { Who->SetActorLocationAndRotation(Place, FRotator(0.f, GetActorRotation().Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics); }
	Who->LeaveQuad(GetVelocity());
}

// ---------------------------------------------------------------- moving

float ABWQuad::ProbeGround(float Dt)
{
	// One trace per wheel. Their heights also give the bike its lean on slopes and kerbs.
	const FRotator Level(0.f, FMath::RadiansToDegrees(Motion.Yaw), 0.f);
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
		const float Fast = Motion.Forward() / FBWQuadMotion::TopSpeed;
		WantRoll += -Motion.Steer * Fast * 5.5f;					// leans out of the corner on its springs
		WantPitch += FMath::Clamp(Throttle, -1.f, 1.f) * 1.8f * (1.f - FMath::Abs(Fast));
	}
	Pitch = FMath::FInterpTo(Pitch, FMath::Clamp(WantPitch, -34.f, 34.f), Dt, Motion.bAirborne ? 3.f : 13.f);
	Roll = FMath::FInterpTo(Roll, FMath::Clamp(WantRoll, -26.f, 26.f), Dt, Motion.bAirborne ? 2.f : 11.f);
	return Ground;
}

void ABWQuad::MoveLevel(float Dt)
{
	UWorld* World = GetWorld();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BWQuadMove), false, this);
	if (Driver.IsValid()) { Params.AddIgnoredActor(Driver.Get()); }
	const FCollisionObjectQueryParams Solid(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_WorldDynamic));
	const FCollisionShape Shape = FCollisionShape::MakeBox(FVector3f(HullHalf));
	FVector Left(Motion.VX * Dt, Motion.VY * Dt, 0.f);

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
		const FVector2D Edge = Yard->HalfExtent - FVector2D(110.0, 110.0);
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
	Super::Tick(DeltaSeconds);
	const ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>();
	if (Mode && Mode->GetPhase() == EBWMatchPhase::Finished) { SetControls(0.f, 0.f, true); }

	if (!bResting)
	{
		const int32 Steps = FMath::Clamp(FMath::CeilToInt(DeltaSeconds * 60.f), 1, 6);
		const float Dt = FMath::Min(DeltaSeconds, 0.1f) / Steps;
		for (int32 i = 0; i < Steps; ++i) { Step(Dt); }
		ShoveQuads();
		SetActorLocationAndRotation(FVector(Motion.X, Motion.Y, Motion.Z), FRotator(Pitch, FMath::RadiansToDegrees(Motion.Yaw), Roll), false, nullptr, ETeleportType::None);
		RunPeopleOver();
		bResting = !Driver.IsValid() && !Motion.bAirborne && Motion.Speed() < 2.f && FMath::Abs(Motion.VZ) < 5.f;
	}
	UpdateWheels(DeltaSeconds);
	UpdateSound(DeltaSeconds);

	// Dust off the back wheels.
	const float Now = GetWorld()->GetTimeSeconds();
	const float Sliding = FMath::Abs(Motion.Sideways());
	if (!Motion.bAirborne && Now > NextDust && (Motion.Speed() > 350.f || Sliding > 140.f))
	{
		NextDust = Now + FMath::GetMappedRangeValueClamped(FVector2D(350.f, 1400.f), FVector2D(0.14f, 0.06f), Motion.Speed() + Sliding);
		if (ABWEffects* Effects = ABWEffects::Get(this))
		{
			const int32 Side = FMath::RandRange(2, 3);
			Effects->Dust(GetActorTransform().TransformPosition(FVector(WheelAt[Side].X - 18.0, WheelAt[Side].Y, 8.0)), 1.1f + Sliding * 0.002f);
		}
	}

	// Left far from where it belongs with nobody about: put it back so there is always one to find.
	if (!Driver.IsValid() && bResting && Now - LeftAt > 35.f && FVector::Dist2D(GetActorLocation(), Home.GetLocation()) > 600.f && Mode)
	{
		bool bNear = false;
		for (const ABWCharacter* Who : Mode->GetFighters()) { bNear |= Who && Who->IsPlayerControlled() && FVector::Dist2D(Who->GetActorLocation(), GetActorLocation()) < 2500.f; }
		if (!bNear) { GoHome(); }
	}
}

void ABWQuad::ShoveQuads()
{
	const ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>();
	if (!Mode) { return; }
	for (ABWQuad* Other : Mode->GetQuads())
	{
		if (!Other || Other == this) { continue; }
		const FVector2D Apart(Motion.X - Other->Motion.X, Motion.Y - Other->Motion.Y);
		const float Distance = Apart.Size();
		if (Distance > 165.f || Distance < 1.f || FMath::Abs(Motion.Z - Other->Motion.Z) > 90.f) { continue; }
		const FVector2D N = Apart / Distance;
		const float Closing = -((Motion.VX - Other->Motion.VX) * N.X + (Motion.VY - Other->Motion.VY) * N.Y);
		const float Overlap = (165.f - Distance) * 0.5f;
		Motion.X += N.X * Overlap;
		Motion.Y += N.Y * Overlap;
		if (Closing > 0.f)
		{
			Motion.VX += N.X * Closing * 0.7f;
			Motion.VY += N.Y * Closing * 0.7f;
			Other->Motion.VX -= N.X * Closing * 0.7f;
			Other->Motion.VY -= N.Y * Closing * 0.7f;
			Other->bResting = false;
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
	const ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>();
	const float Speed = Motion.Speed();
	if (!Mode || Speed < 90.f) { return; }
	const float Now = GetWorld()->GetTimeSeconds();
	ABWCharacter* Blame = Driver.IsValid() ? Driver.Get() : Now - LeftAt < AnswerFor ? LastDriver.Get() : nullptr;
	const FVector Velocity = GetVelocity();
	const FTransform Me = GetActorTransform();

	// Copied, because running somebody over can change the list.
	const TArray<TObjectPtr<ABWCharacter>> Everyone = Mode->GetFighters();
	for (ABWCharacter* Who : Everyone)
	{
		if (!Who || !Who->IsAlive() || Who == Driver.Get() || Who->IsRiding() || (Who == LastDriver.Get() && Now - LeftAt < 1.5f)) { continue; }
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
		if (bFoe && Speed > HarmlessSpeed)
		{
			const float Damage = Speed >= LethalSpeed ? 250.f : FMath::GetMappedRangeValueClamped(FVector2D(HarmlessSpeed, LethalSpeed), FVector2D(18.f, 95.f), Speed);
			FHitResult Hit;
			Hit.ImpactPoint = Who->GetChestLocation();
			Who->ReceiveHit(Damage, EBWHitZone::Torso, Blame, Hit, Way, EBWCause::Quad);
		}
		if (const UBWAssets* Assets = UBWAssets::Get(this)) { Assets->PlayAt(this, Assets->QuadHit, Who->GetActorLocation(), FMath::Clamp(Speed / 900.f, 0.25f, 1.f), 0.9f); }
		if (Who->IsAlive())
		{
			// Survivors and team mates are knocked clear.
			const float Side = Local.Y >= 0.f ? 1.f : -1.f;
			Who->LaunchCharacter(GetActorRightVector() * Side * (220.f + Speed * 0.25f) + Velocity * 0.45f + FVector(0.f, 0.f, 170.f), true, true);
		}
		Motion.VX *= 0.93f;
		Motion.VY *= 0.93f;
		if (Driver.IsValid())
		{
			if (ABWPlayerController* Player = Cast<ABWPlayerController>(Driver->GetController())) { Player->Rumble(0.8f, 0.2f); }
		}
	}
}

// ---------------------------------------------------------------- what you see and hear

void ABWQuad::UpdateWheels(float DeltaSeconds)
{
	WheelSpin = FMath::Fmod(WheelSpin + FMath::RadiansToDegrees(Motion.Forward() / WheelRadius) * DeltaSeconds, 360.f);
	const float Lock = Motion.Steer * FMath::GetMappedRangeValueClamped(FVector2D(0.f, FBWQuadMotion::TopSpeed), FVector2D(28.f, 13.f), Motion.Speed());
	for (int32 i = 0; i < 4; ++i)
	{
		Wheels[i]->SetRelativeLocation(FVector(WheelAt[i].X, WheelAt[i].Y, WheelRadius + WheelDrop[i]));
		// Steer first, then roll about the axle. Left wheels are the same model turned round, so they roll the other way.
		const bool bLeft = i % 2 == 0;
		const FQuat Turn(FVector::UpVector, FMath::DegreesToRadians((i < 2 ? Lock : 0.f) + (bLeft ? 180.f : 0.f)));
		const FQuat Spin(FVector::RightVector, FMath::DegreesToRadians(bLeft ? -WheelSpin : WheelSpin));
		Wheels[i]->SetRelativeRotation(Turn * Spin);
	}
	// The column leans back 25 degrees, and the bars turn about it.
	const FVector Column = FVector(-0.4226f, 0.f, 0.9063f);
	Bars->SetRelativeRotation(FQuat(Column, FMath::DegreesToRadians(Motion.Steer * 24.f)));
}

void ABWQuad::UpdateSound(float DeltaSeconds)
{
	if (!Driver.IsValid()) { return; }
	const float Fast = FMath::Abs(Motion.Forward()) / FBWQuadMotion::TopSpeed;
	// Three gears' worth of climbing and dropping.
	const float Gear = FMath::Min(Fast * 3.f, 2.999f);
	const float Wanted = 0.30f + 0.48f * FMath::Frac(Gear) + 0.10f * FMath::FloorToFloat(Gear) + (Motion.bAirborne ? 0.3f : 0.f) + 0.12f * FMath::Abs(Throttle);
	Revs = FMath::FInterpTo(Revs, FMath::Min(Wanted, 1.f), DeltaSeconds, 7.f);
	Engine->SetPitchMultiplier(FMath::Lerp(0.62f, 1.75f, Revs));
	Engine->SetVolumeMultiplier(FMath::Lerp(0.38f, 0.85f, Revs) * (0.75f + 0.25f * FMath::Abs(Throttle)));

	const float Slide = Motion.bAirborne ? 0.f : FMath::Clamp((FMath::Abs(Motion.Sideways()) - 120.f) / 400.f, 0.f, 1.f);
	if (Slide > 0.02f && !Skid->IsPlaying()) { Skid->Play(); }
	if (Skid->IsPlaying())
	{
		Skid->SetVolumeMultiplier(FMath::Max(Slide * 0.7f, 0.001f));
		if (Slide <= 0.f) { Skid->Stop(); }
	}
}
