#include "BWGrenade.h"
#include "BWAssets.h"
#include "BWCharacter.h"
#include "BWEffects.h"
#include "BWExplosive.h"
#include "BWGameMode.h"
#include "BWQuad.h"
#include "Breakwater.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "Sound/SoundWave.h"

static constexpr float ArmTime = 1.1f;			// before a mine starts watching
static constexpr float TripRadius = 190.f;
static constexpr float TripDelay = 0.32f;		// long enough to know what you just did
static constexpr float FlightsPerSecond = 12.f;

/** The time everybody agrees on. */
static float HostClock(const AActor* Asking)
{
	const ABWGameState* Match = ABWGameState::Get(Asking);
	return Match ? (float)Match->GetServerWorldTimeSeconds() : Asking->GetWorld()->GetTimeSeconds();
}

ABWGrenade::ABWGrenade()
{
	PrimaryActorTick.bCanEverTick = true;
	Shell = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Shell"));
	RootComponent = Shell;
	Shell->SetCollisionObjectType(ECC_PhysicsBody);
	Shell->SetCollisionResponseToAllChannels(ECR_Ignore);
	Shell->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Shell->bReceivesDecals = false;
	// We send where it is ourselves, see FBWToss.
	bReplicates = true;
	bAlwaysRelevant = true;
	SetReplicatingMovement(false);
	SetNetUpdateFrequency(FlightsPerSecond);
	SetMinNetUpdateFrequency(FlightsPerSecond);
}

void ABWGrenade::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABWGrenade, Thrower);
	DOREPLIFETIME(ABWGrenade, Toss);
	DISABLE_REPLICATED_PRIVATE_PROPERTY(AActor, AttachmentReplication);
}

void ABWGrenade::PreReplication(IRepChangedPropertyTracker& ChangedPropertyTracker)
{
	Super::PreReplication(ChangedPropertyTracker);
	if (Toss.Stage != EBWToss::Flying) { return; }
	Toss.At = Spot;
	Toss.Velocity = Velocity;
	Toss.Boom = GoesOffAt;
}

bool ABWGrenade::Decides() const
{
	return !bGhost && HasAuthority();
}

void ABWGrenade::BeginPlay()
{
	Super::BeginPlay();
	Spot = GetActorLocation();
	if (ABWGameState* Match = ABWGameState::Get(this)) { Match->Keep(this, true); }
	if (!HasAuthority()) { OnRep_Toss(FBWToss()); }
}

void ABWGrenade::EndPlay(const EEndPlayReason::Type Reason)
{
	if (ABWGameState* Match = ABWGameState::Get(this)) { Match->Keep(this, false); }
	Super::EndPlay(Reason);
}

void ABWGrenade::Dress()
{
	if (const UBWAssets* Assets = UBWAssets::Get(this)) { Shell->SetStaticMesh(Assets->GearMesh(Toss.Kind)); }
}

void ABWGrenade::Launch(ABWCharacter* InThrower, EBWGear InKind, const FVector& InVelocity, float FuseLeft, uint8 Token)
{
	Thrower = InThrower;
	bGhost = InThrower && !InThrower->HasAuthority();
	Toss.Kind = InKind;
	Toss.Token = Token;
	Toss.Stage = EBWToss::Flying;
	Velocity = InVelocity;
	Spot = GetActorLocation();
	const bool bMine = FBWData::Gear(InKind).Style == EBWGearStyle::Planted;
	const bool bBlade = FBWData::Gear(InKind).Style == EBWGearStyle::Blade;
	Spin = bMine ? FVector::ZeroVector : bBlade ? InVelocity.Rotation().RotateVector(FVector(0.f, 26.f, 0.f)) : FMath::VRand() * FMath::FRandRange(7.f, 13.f);		// a knife turns end over end
	GoesOffAt = GetWorld()->GetTimeSeconds() + FMath::Max(FuseLeft, 0.02f);
	Dress();
	if (bMine) { SetActorRotation(FRotator(0.f, GetActorRotation().Yaw, 0.f)); }
	if (bGhost) { SetLifeSpan(6.f); }		// in case the real one never comes
}

// ---------------------------------------------------------------- on everybody else's PC

void ABWGrenade::FindGhost()
{
	const ABWGameState* Match = ABWGameState::Get(this);
	if (!Match || !Thrower.IsValid() || Toss.Token == 0) { return; }
	bOurs = Thrower->IsMine();
	for (ABWGrenade* Other : Match->GetGrenades())
	{
		if (!Other || !Other->bGhost || Other->Toss.Token != Toss.Token || Other->Thrower != Thrower) { continue; }
		bOurs = true;
		Spot = Other->Spot;
		Velocity = Other->Velocity;
		Spin = Other->Spin;
		bStopped = Other->bStopped;
		Shell->SetVisibility(Other->Shell->IsVisible());
		SetActorLocationAndRotation(Spot, Other->GetActorRotation());
		Other->Destroy();
		return;
	}
}

void ABWGrenade::OnRep_Toss(const FBWToss& Before)
{
	if (!HasActorBegunPlay() && !IsActorBeginningPlay()) { return; }		// BeginPlay calls this again
	if (Toss.Stage == EBWToss::Waiting) { return; }
	const float Now = GetWorld()->GetTimeSeconds();
	GoesOffAt = Now + Toss.Boom - HostClock(this);
	const UBWAssets* Assets = UBWAssets::Get(this);
	const bool bFirst = !bSeen;
	bSeen = true;
	if (bFirst)
	{
		Dress();
		const bool bMine = FBWData::Gear(Toss.Kind).Style == EBWGearStyle::Planted;
		Spin = bMine ? FVector::ZeroVector : FMath::VRand() * FMath::FRandRange(7.f, 13.f);
		if (Toss.Stage == EBWToss::Flying)
		{
			Spot = Toss.At;
			Velocity = Toss.Velocity;
		}
		FindGhost();
		if (Toss.Stage == EBWToss::Flying) { return; }
	}
	if (Toss.Stage == EBWToss::Flying)
	{
		// Ours left the hand sooner than the host's did, so it is only wrong if it is somewhere else altogether.
		if (bOurs && FVector::Dist(Spot, Toss.At) < 350.0) { return; }
		Slip.Start(GetActorLocation() - Toss.At, 0.f);
		Spot = Toss.At;
		Velocity = Toss.Velocity;
		bStopped = false;
		Shell->SetVisibility(true);
		return;
	}
	if (!bFirst && Toss.Stage == Before.Stage && Toss.Onto == Before.Onto) { return; }		// what it is on can take a moment longer to turn up
	if (Toss.Stage == EBWToss::Tripped)
	{
		if (Assets) { Assets->PlayAt(this, Assets->MineTrip, GetActorLocation(), 1.f); }
		if (Before.Stage == EBWToss::Planted) { return; }
	}

	// It has come to rest.
	if (Toss.bOnto && !Toss.Onto) { return; }
	Shell->SetVisibility(true);
	Slip.Start(GetActorLocation() - Toss.At, 0.f);
	Spot = Toss.At;
	Velocity = FVector::ZeroVector;
	SetActorRotation(Toss.Turn);
	if (Toss.bOnto)
	{
		AttachToComponent(Toss.Onto, FAttachmentTransformRules::KeepWorldTransform, Toss.Bone);
		SetActorRelativeLocation(Toss.At);
		SetActorRelativeRotation(Toss.Turn);
	}
	if (Toss.Stage == EBWToss::Lying) { return; }		// Tick slides it the last little way
	if (!Toss.bOnto) { SetActorLocation(Spot); }
	if (Toss.Kind != EBWGear::Knife) { MakeSolid(); }
	ArmedAt = Now + ArmTime;
	if (Assets && Toss.Stage == EBWToss::Holding) { Assets->PlayAt(this, Toss.Kind == EBWGear::Knife ? Assets->KnifeStick : Assets->SemtexStick, GetActorLocation(), 0.8f); }
	if (Assets && Toss.Stage == EBWToss::Planted) { Assets->PlayAt(this, Assets->MineArm, GetActorLocation(), 0.7f); }
}

// ---------------------------------------------------------------- what it does

bool ABWGrenade::Aim(const FVector& From, const FVector& Target, float Speed, FVector& OutVelocity)
{
	const FVector Flat(Target.X - From.X, Target.Y - From.Y, 0.0);
	const float D = Flat.Size();
	const float H = Target.Z - From.Z;
	if (D < 1.f) { return false; }
	const float V2 = Speed * Speed;
	const float Root = V2 * V2 - Gravity * (Gravity * D * D + 2.f * H * V2);
	if (Root < 0.f) { return false; }
	const float Angle = FMath::Atan2(V2 - FMath::Sqrt(Root), Gravity * D);
	OutVelocity = Flat / D * Speed * FMath::Cos(Angle) + FVector(0.f, 0.f, Speed * FMath::Sin(Angle));
	return true;
}

void ABWGrenade::SetOff(ABWCharacter* Who, float Delay)
{
	const EBWGearStyle Style = FBWData::Gear(Toss.Kind).Style;
	if (!Decides() || (Style != EBWGearStyle::Planted && Style != EBWGearStyle::Sticky)) { return; }
	if (Who) { Thrower = Who; }
	if (Style == EBWGearStyle::Planted) { Toss.Stage = EBWToss::Tripped; }
	GoesOffAt = FMath::Min(GoesOffAt, (float)GetWorld()->GetTimeSeconds() + Delay);
}

void ABWGrenade::GoOff()
{
	UWorld* World = GetWorld();
	const FVector At = GetActorLocation();
	ABWCharacter* Who = Thrower.Get();
	switch (Toss.Kind)
	{
	case EBWGear::Flash: BWBlast::Blind(World, At, Who, this); break;
	case EBWGear::Stun: BWBlast::Stun(World, At, Who, this); break;
	case EBWGear::Smoke: World->SpawnActor<ABWSmoke>(At, FRotator::ZeroRotator); break;
	case EBWGear::Molotov: break;		// never hit anything, so it never broke
	case EBWGear::Knife: break;			// tidied away
	case EBWGear::Mine: BWBlast::Detonate(World, At, Who, EBWCause::Mine, 0.85f, this); break;
	case EBWGear::Semtex: BWBlast::Detonate(World, At, Who, EBWCause::Semtex, 1.f, this); break;
	default: BWBlast::Detonate(World, At, Who, EBWCause::Grenade, 1.f, this); break;
	}
	Destroy();
}

/** Shots can set it off from now on. */
void ABWGrenade::MakeSolid()
{
	Shell->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Shell->SetCollisionResponseToChannel(ECC_BWBullet, ECR_Block);
}

/** It is where the caller has put it, and stays there, whatever it is on does. */
void ABWGrenade::HoldOn(const FHitResult& Hit, EBWToss Stage)
{
	Toss.Stage = Stage;
	Toss.bOnto = false;
	Toss.Onto = nullptr;
	Toss.Bone = NAME_None;
	USceneComponent* Touched = Hit.GetComponent();
	if (Touched && Touched->Mobility == EComponentMobility::Movable)
	{
		Toss.bOnto = true;
		Toss.Onto = Touched;
		Toss.Bone = Hit.BoneName;
		AttachToComponent(Touched, FAttachmentTransformRules::KeepWorldTransform, Toss.Bone);
	}
	// Against whatever it is stuck to, if it is stuck to something.
	Toss.At = RootComponent->GetRelativeLocation();
	Toss.Turn = RootComponent->GetRelativeRotation();
	Toss.Velocity = FVector::ZeroVector;
	Toss.Boom = GoesOffAt;
	Spot = GetActorLocation();
	if (Toss.Kind != EBWGear::Knife) { MakeSolid(); }
	ForceNetUpdate();
}

void ABWGrenade::Bury(const FHitResult& Hit)
{
	const FVector Way = Velocity.GetSafeNormal();
	SetActorLocationAndRotation(FVector(Hit.ImpactPoint) - Way * 7.f, Way.Rotation());		// the point goes in, the handle stays out
	HoldOn(Hit, EBWToss::Holding);
	const UBWAssets* Assets = UBWAssets::Get(this);
	ABWCharacter* Who = Cast<ABWCharacter>(Hit.GetActor());
	if (Assets) { Assets->PlayAt(this, Who ? Assets->RandomOf(Assets->ImpactFlesh) : Assets->KnifeStick.Get(), GetActorLocation(), 0.9f); }
	if (!Who) { return; }
	if (ABWEffects* Effects = ABWEffects::Get(this)) { Effects->Impact(Hit, Way, EBWSurface::Flesh); }
	const EBWHitZone Zone = Hit.BoneName.IsNone() ? EBWHitZone::Torso : ABWCharacter::ZoneForBone(Hit.BoneName);
	Who->ReceiveHit(150.f, Zone, Thrower.Get(), Hit, Way, EBWCause::Knife);
}

void ABWGrenade::Stick(const FHitResult& Hit)
{
	SetActorLocationAndRotation(Hit.ImpactPoint + Hit.ImpactNormal * 1.6f, FRotationMatrix::MakeFromY(Hit.ImpactNormal).Rotator());
	HoldOn(Hit, EBWToss::Holding);
	if (const UBWAssets* Assets = UBWAssets::Get(this)) { Assets->PlayAt(this, Assets->SemtexStick, GetActorLocation(), 0.8f); }
	if (ABWCharacter* Onto = Cast<ABWCharacter>(Hit.GetActor())) { Onto->TellStuck(Thrower.Get()); }
}

void ABWGrenade::Plant(const FHitResult& Hit)
{
	ArmedAt = GetWorld()->GetTimeSeconds() + ArmTime;
	const FVector Forward = FVector::VectorPlaneProject(GetActorForwardVector(), Hit.ImpactNormal).GetSafeNormal();
	SetActorLocationAndRotation(Hit.ImpactPoint + Hit.ImpactNormal * 1.7f, FRotationMatrix::MakeFromZX(Hit.ImpactNormal, Forward).Rotator());
	HoldOn(Hit, EBWToss::Planted);
	if (const UBWAssets* Assets = UBWAssets::Get(this)) { Assets->PlayAt(this, Assets->MineArm, GetActorLocation(), 0.7f); }

	// Two each. A third one retires the oldest.
	const ABWGameState* Match = ABWGameState::Get(this);
	if (!Match || !Thrower.IsValid()) { return; }
	int32 Mine = 0;
	ABWGrenade* Oldest = nullptr;
	for (ABWGrenade* Other : Match->GetGrenades())
	{
		if (!Other || Other->GetKind() != EBWGear::Mine || !Other->IsPlanted() || Other->Thrower != Thrower) { continue; }
		++Mine;
		if (!Oldest || Other->ArmedAt < Oldest->ArmedAt) { Oldest = Other; }
	}
	if (Mine > MaxMines && Oldest && Oldest != this) { Oldest->Destroy(); }
}

void ABWGrenade::Shatter(const FVector& At, const FVector& Normal)
{
	if (!Decides())
	{
		bStopped = true;
		Shell->SetVisibility(false);
		GoesOffAt = FMath::Min(GoesOffAt, (float)GetWorld()->GetTimeSeconds());
		return;
	}
	if (ABWFire* Fire = GetWorld()->SpawnActor<ABWFire>(At, FRotator::ZeroRotator)) { Fire->Light(Thrower.Get(), Normal); }
	Destroy();
}

void ABWGrenade::Trip()
{
	Toss.Stage = EBWToss::Tripped;
	GoesOffAt = GetWorld()->GetTimeSeconds() + TripDelay;
	Toss.Boom = GoesOffAt;
	ForceNetUpdate();
	if (const UBWAssets* Assets = UBWAssets::Get(this)) { Assets->PlayAt(this, Assets->MineTrip, GetActorLocation(), 1.f); }
}

void ABWGrenade::WatchForFeet()
{
	const float Now = GetWorld()->GetTimeSeconds();
	const ABWGameState* Match = ABWGameState::Get(this);
	if (!Match || !Decides() || Now < ArmedAt || Toss.Stage != EBWToss::Planted) { return; }
	const FVector Me = GetActorLocation() + GetActorUpVector() * 12.f;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BWMine), false, this);
	FHitResult Wall;
	for (const ABWCharacter* Who : Match->GetFighters())
	{
		if (!Who || !Who->IsAlive() || Who == Thrower.Get() || (Thrower.IsValid() && !Who->IsEnemyOf(Thrower.Get()))) { continue; }
		const FVector Feet = Who->GetActorLocation() - FVector(0.f, 0.f, 60.f);
		if (FVector::Dist2D(Feet, Me) > TripRadius || FMath::Abs(Feet.Z - Me.Z) > 150.f) { continue; }
		if (Who->GetVelocity().Size() < 130.f) { continue; }		// creep past it and it stays asleep
		if (GetWorld()->LineTraceSingleByObjectType(Wall, Me, Feet, FCollisionObjectQueryParams(ECC_TO_BITFIELD(ECC_WorldStatic)), Params)) { continue; }
		Trip();
		return;
	}
}

void ABWGrenade::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (Toss.Stage == EBWToss::Waiting) { return; }
	const float Now = GetWorld()->GetTimeSeconds();
	const EBWGearStyle Style = FBWData::Gear(Toss.Kind).Style;
	ABWEffects* Effects = ABWEffects::Get(this);
	const UBWAssets* Assets = UBWAssets::Get(this);

	if (Now >= GoesOffAt && (Style != EBWGearStyle::Planted || Toss.Stage == EBWToss::Tripped))
	{
		if (Decides())
		{
			GoOff();
			return;
		}
		if (bGhost && Now > GoesOffAt + 0.5f)
		{
			Destroy();		// the real one never came
			return;
		}
	}
	if (Style == EBWGearStyle::Sticky && Now >= NextBeep)
	{
		// Quicker and quicker.
		NextBeep = Now + FMath::GetMappedRangeValueClamped(FVector2D(0.2f, 2.f), FVector2D(0.07f, 0.34f), GoesOffAt - Now);
		if (Assets) { Assets->PlayAt(this, Assets->ChargeBeep, GetActorLocation(), 0.5f); }
		if (Effects) { Effects->Blink(GetActorLocation() + GetActorRightVector() * 4.f, FLinearColor(1.f, 0.06f, 0.03f), 16.f); }
	}
	else if (IsPlanted() && Now >= NextBeep)
	{
		NextBeep = Now + (Now < ArmedAt ? 0.25f : 1.5f);
		if (Effects) { Effects->Blink(GetActorLocation() + GetActorUpVector() * 4.f, FLinearColor(1.f, 0.05f, 0.03f), 9.f); }
	}
	if (Style == EBWGearStyle::Shatter && Now >= NextFlame && Effects && !bStopped)
	{
		NextFlame = Now + 0.05f;
		Effects->Flame(GetActorLocation() + GetActorUpVector() * 12.f, 0.16f);
	}
	WatchForFeet();
	if (Style == EBWGearStyle::Blade && Toss.Stage == EBWToss::Holding && Decides() && Thrower.IsValid() && Thrower->IsStanding() && FVector::Dist(Thrower->GetActorLocation(), GetActorLocation()) < 135.0)
	{
		Thrower->TakeBack();
		Destroy();
		return;
	}
	if (Toss.Stage == EBWToss::Flying && !bStopped) { Fly(DeltaSeconds); }
	else if (!HasAuthority() && Toss.Stage == EBWToss::Lying && !Slip.Off.IsNearlyZero(0.1))
	{
		Slip.Ease(DeltaSeconds);
		SetActorLocation(Spot + Slip.Off);
	}
}

void ABWGrenade::Fly(float DeltaSeconds)
{
	UWorld* World = GetWorld();
	const float Now = World->GetTimeSeconds();
	const EBWGearStyle Style = FBWData::Gear(Toss.Kind).Style;
	const bool bBlade = Style == EBWGearStyle::Blade;
	const bool bCatches = Style == EBWGearStyle::Sticky || Style == EBWGearStyle::Shatter || bBlade;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BWGrenade), false, this);
	if (Thrower.IsValid())
	{
		Params.AddIgnoredActor(Thrower.Get());
		if (Thrower->GetQuad()) { Params.AddIgnoredActor(Thrower->GetQuad()); }		// thrown over the side
	}
	const FCollisionObjectQueryParams Solid(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_WorldDynamic) | ECC_TO_BITFIELD(ECC_Vehicle));
	const FCollisionShape Ball = FCollisionShape::MakeSphere(Radius);
	FVector At = Spot;
	float Left = FMath::Min(DeltaSeconds, 0.1f);
	for (int32 Step = 0; Step < 12 && Left > 0.0001f; ++Step)
	{
		const float Dt = FMath::Min(Left, 1.f / 90.f);
		Left -= Dt;
		Velocity.Z -= GetFall() * Dt;
		const FVector Move = Velocity * Dt;
		FHitResult Hit;
		// People have bodies made of small shapes that only bullets notice, so things that stick look for those as well.
		if (bCatches && World->SweepSingleByChannel(Hit, At, At + Move, FQuat::Identity, ECC_BWBullet, FCollisionShape::MakeSphere(bBlade ? 5.f : 2.f), Params) && Cast<ABWCharacter>(Hit.GetActor()))
		{
			if (bBlade && Decides()) { Bury(Hit); }
			else if (Style == EBWGearStyle::Shatter) { Shatter(Hit.ImpactPoint, FVector::UpVector); }
			else if (Decides()) { Stick(Hit); }
			else { bStopped = true; }
			return;
		}
		if (!World->SweepSingleByObjectType(Hit, At, At + Move, FQuat::Identity, Solid, Ball, Params))
		{
			At += Move;
			continue;
		}
		const FVector N = Hit.bStartPenetrating ? Hit.Normal : Hit.ImpactNormal;
		if (Style == EBWGearStyle::Shatter)
		{
			Shatter(Hit.bStartPenetrating ? At : FVector(Hit.Location), N);
			return;
		}
		if (bBlade)
		{
			if (Decides())
			{
				Bury(Hit);
				return;
			}
			Spot = Hit.Location;
			SetActorLocationAndRotation(Spot + Slip.Off, Velocity.Rotation());
			bStopped = true;
			return;
		}
		if ((Style == EBWGearStyle::Sticky || (Style == EBWGearStyle::Planted && N.Z > 0.6f)) && !Hit.bStartPenetrating)
		{
			if (!Decides())
			{
				Spot = Hit.Location;
				SetActorLocation(Spot + Slip.Off);
				bStopped = true;
			}
			else if (Style == EBWGearStyle::Sticky) { Stick(Hit); }
			else { Plant(Hit); }
			return;
		}
		At = Hit.bStartPenetrating ? At + N * (Hit.PenetrationDepth + 0.3f) : Hit.Location + N * 0.15f;
		const float Into = -FVector::DotProduct(Velocity, N);
		if (Into > 0.f)
		{
			const FVector Along = Velocity + N * Into;
			// Hard knocks bounce, soft ones just roll on and lose speed.
			Velocity = Along * (Into > 90.f ? 0.70f : 1.f) + N * (Into > 60.f ? Into * 0.36f : 0.f);
			if (N.Z > 0.6f) { Velocity *= FMath::Exp(-3.2f * Dt); }
			Spin = FVector::CrossProduct(N, Along) / 5.5f + FMath::VRand() * FMath::Min(Into * 0.012f, 6.f);
			if (Into > 130.f && Now > NextClink)
			{
				NextClink = Now + 0.07f;
				if (const UBWAssets* Assets = UBWAssets::Get(this)) { Assets->PlayAt(this, Assets->RandomOf(Assets->GrenadeBounce), At, FMath::Clamp(Into / 700.f, 0.25f, 0.9f)); }
			}
			if (N.Z > 0.8f && Velocity.SizeSquared() < FMath::Square(14.f))
			{
				bStopped = true;
				break;
			}
		}
	}
	Spot = At;
	const float Turn = Spin.Size();
	const FQuat Rotation = Turn > 0.01f ? FQuat(Spin / Turn, Turn * DeltaSeconds) * GetActorQuat() : GetActorQuat();
	Slip.Ease(DeltaSeconds);
	SetActorLocationAndRotation(Spot + Slip.Off, Rotation);
	if (bStopped && Decides())
	{
		Toss.Stage = EBWToss::Lying;
		Toss.At = Spot;
		Toss.Velocity = FVector::ZeroVector;
		Toss.Turn = Rotation.Rotator();
		Toss.Boom = GoesOffAt;
		ForceNetUpdate();
	}
}

// ---------------------------------------------------------------- smoke

ABWSmoke::ABWSmoke()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	bReplicates = true;
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(2.f);		// it is told where and when, and sees to the rest itself
}

void ABWSmoke::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABWSmoke, BornAt);
}

void ABWSmoke::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority()) { BornAt = GetWorld()->GetTimeSeconds(); }
	else { Age = FMath::Max(0.f, HostClock(this) - BornAt); }		// it may have been here for a while
	const UBWAssets* Assets = UBWAssets::Get(this);
	if (Assets && Age < 1.f) { Assets->PlayAt(this, Assets->SmokePop, GetActorLocation(), 1.f, 1.f, true); }
	if (ABWGameState* Match = ABWGameState::Get(this)) { Match->Keep(this, true); }
}

void ABWSmoke::EndPlay(const EEndPlayReason::Type Reason)
{
	if (ABWGameState* Match = ABWGameState::Get(this)) { Match->Keep(this, false); }
	Super::EndPlay(Reason);
}

float ABWSmoke::RadiusNow() const
{
	const float Out = FMath::Clamp(Age / 2.2f, 0.f, 1.f);
	return Full * Out * (2.f - Out) * FMath::Clamp((Lasts + 2.5f - Age) / 3.f, 0.f, 1.f);
}

bool ABWSmoke::Blocks(const FVector& From, const FVector& To) const
{
	const float R = RadiusNow() * 0.92f;
	const FVector Line = To - From;
	const float Length = (float)Line.Size();
	if (R < 90.f || Length < 1.f) { return false; }
	const FVector Way = Line / Length;
	const FVector Off = From - Heart();
	const float B = (float)Off.Dot(Way);
	const float Under = B * B - ((float)Off.SizeSquared() - R * R);
	if (Under <= 0.f) { return false; }
	const float Root = FMath::Sqrt(Under);
	return FMath::Min(Length, -B + Root) - FMath::Max(0.f, -B - Root) > 170.f;
}

float ABWSmoke::Depth(const FVector& Eye) const
{
	const float R = RadiusNow();
	return R > 60.f ? FMath::Clamp((R - (float)FVector::Dist(Eye, Heart())) / 150.f, 0.f, 1.f) : 0.f;
}

void ABWSmoke::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	if (Age > Lasts + 3.f)
	{
		if (HasAuthority()) { Destroy(); }
		return;
	}
	if (Age < NextPuff || Age > Lasts - 1.2f) { return; }
	NextPuff = Age + (Age < 1.4f ? 0.06f : 0.125f);
	ABWEffects* Effects = ABWEffects::Get(this);
	if (!Effects) { return; }
	// Somewhere in the cloud, but not through a wall.
	const FVector Middle = Heart();
	FVector To = Middle + FMath::VRand() * RadiusNow() * FMath::Pow(FMath::FRand(), 0.45f) * FVector(0.86f, 0.86f, 0.55f);
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BWSmoke), false, this);
	if (GetWorld()->LineTraceSingleByObjectType(Hit, Middle, To, FCollisionObjectQueryParams(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_WorldDynamic)), Params)) { To = FMath::Lerp(Middle, FVector(Hit.ImpactPoint), 0.7); }
	Effects->Cloud(To, FMath::FRandRange(430.f, 560.f) * FMath::Clamp(0.5f + RadiusNow() / Full * 0.5f, 0.5f, 1.f));
}

// ---------------------------------------------------------------- burning petrol

ABWFire::ABWFire()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Glow = CreateDefaultSubobject<UPointLightComponent>(TEXT("Glow"));
	Glow->SetupAttachment(RootComponent);
	Glow->SetRelativeLocation(FVector(0.f, 0.f, 95.f));
	Glow->SetIntensityUnits(ELightUnits::Candelas);
	Glow->SetIntensity(0.f);
	Glow->SetLightColor(FLinearColor(1.f, 0.42f, 0.12f));
	Glow->SetAttenuationRadius(1300.f);
	Glow->SetSourceRadius(80.f);
	Glow->SetCastShadows(false);
	bReplicates = true;
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(2.f);
}

void ABWFire::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABWFire, Thrower);
	DOREPLIFETIME(ABWFire, Middle);
	DOREPLIFETIME(ABWFire, LitAt);
}

void ABWFire::BeginPlay()
{
	Super::BeginPlay();
	if (ABWGameState* Match = ABWGameState::Get(this)) { Match->Keep(this, true); }
	if (!HasAuthority()) { Pour(); }		// the host does it from Light
}

void ABWFire::EndPlay(const EEndPlayReason::Type Reason)
{
	if (ABWGameState* Match = ABWGameState::Get(this)) { Match->Keep(this, false); }
	if (Roar) { Roar->Stop(); }
	Super::EndPlay(Reason);
}

float ABWFire::GetAge() const
{
	return HostClock(this) - LitAt;
}

void ABWFire::Light(ABWCharacter* InThrower, const FVector& InNormal)
{
	Thrower = InThrower;
	LitAt = GetWorld()->GetTimeSeconds();
	// Broken against a wall, it runs down to the floor first.
	FVector From = GetActorLocation() + InNormal * 14.f;
	FHitResult Hit;
	if (GetWorld()->LineTraceSingleByObjectType(Hit, From, From - FVector(0.f, 0.f, 600.f), FCollisionObjectQueryParams(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_WorldDynamic)), FCollisionQueryParams(SCENE_QUERY_STAT(BWFire), false, this))) { From = Hit.ImpactPoint; }
	Middle = From;
	Pour();
	if (ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>()) { Mode->ReportNoise(InThrower, From, 2200.f); }
}

void ABWFire::Pour()
{
	UWorld* World = GetWorld();
	const FVector From = Middle;
	SetActorLocation(From);
	Pools.Reset();
	Pools.Add(From);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BWFire), false, this);
	const FCollisionObjectQueryParams Solid(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_WorldDynamic));
	FHitResult Hit;
	const FVector Above = From + FVector(0.f, 0.f, 45.f);
	for (int32 i = 0; i < 26; ++i)
	{
		// Sunflower spacing fills the circle evenly.
		const float R = Spread * FMath::Sqrt((i + 1.f) / 26.f);
		const float A = i * 2.39996f;
		const FVector To = Above + FVector(FMath::Cos(A), FMath::Sin(A), 0.f) * R;
		if (World->LineTraceSingleByObjectType(Hit, Above, To, Solid, Params)) { continue; }
		if (World->LineTraceSingleByObjectType(Hit, To, To - FVector(0.f, 0.f, 260.f), Solid, Params) && Hit.ImpactNormal.Z > 0.5f) { Pools.Add(Hit.ImpactPoint); }
	}

	const bool bFresh = GetAge() < 1.f;
	ABWEffects* Effects = ABWEffects::Get(this);
	if (Effects && bFresh) { Effects->FireBurst(From); }
	if (const UBWAssets* Assets = UBWAssets::Get(this))
	{
		if (bFresh) { Assets->PlayAt(this, Assets->MolotovBreak, From, 1.f, 1.f, true); }
		if (Assets->FireLoop) { Roar = UGameplayStatics::SpawnSoundAttached(Assets->FireLoop, GetRootComponent(), NAME_None, FVector(ForceInitToZero), EAttachLocation::KeepRelativeOffset, true, 0.9f, 1.f, 0.f, Assets->GetVehicleFalloff()); }
	}
}

bool ABWFire::Covers(const FVector& Feet, float Margin) const
{
	if (FVector::Dist2D(Feet, GetActorLocation()) > Spread + 60.f + Margin) { return false; }
	for (const FVector& P : Pools)
	{
		const float Height = Feet.Z - P.Z;
		if (Height > -70.f && Height < 95.f && FVector::Dist2D(Feet, P) < 62.f + Margin) { return true; }
	}
	return false;
}

void ABWFire::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Now = GetWorld()->GetTimeSeconds();
	const float Age = GetAge();
	if (!Pools.Num()) { return; }
	if (Age > BurnTime + 0.8f)
	{
		Glow->SetIntensity(0.f);
		if (HasAuthority()) { Destroy(); }
		return;
	}
	const float Strong = FMath::Clamp(Age / 0.25f, 0.3f, 1.f) * FMath::Clamp((BurnTime + 0.6f - Age) / 1.6f, 0.f, 1.f);
	Glow->SetIntensity(85.f * Strong * (0.8f + 0.2f * FMath::Sin(Now * 23.f) * FMath::Sin(Now * 7.3f)));
	if (Age > BurnTime - 1.f && Roar)
	{
		Roar->FadeOut(1.4f, 0.f);
		Roar = nullptr;
	}
	if (Now >= NextFlame && Strong > 0.05f)
	{
		NextFlame = Now + 0.035f;
		if (ABWEffects* Effects = ABWEffects::Get(this))
		{
			const FVector& P = Pools[FMath::RandHelper(Pools.Num())];
			Effects->Flame(P + FVector(FMath::FRandRange(-20.f, 20.f), FMath::FRandRange(-20.f, 20.f), -4.f), FMath::FRandRange(0.45f, 0.9f) * Strong);
			if (FMath::FRand() < 0.10f) { Effects->BlackSmoke(P + FVector(0.f, 0.f, 80.f), 0.4f); }
		}
	}
	if (Now >= NextBite && Age < BurnTime)
	{
		NextBite = Now + 0.2f;
		const ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>();
		if (!Mode) { return; }
		const TArray<TObjectPtr<ABWCharacter>> Everyone = Mode->GetFighters();		// copied, because killing somebody changes the list
		for (ABWCharacter* Victim : Everyone)
		{
			if (!Victim || !Victim->IsAlive()) { continue; }
			const FVector Feet = Victim->GetActorLocation() - FVector(0.f, 0.f, Victim->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
			if (!Covers(Feet, 0.f)) { continue; }
			FHitResult Hit;
			Hit.ImpactPoint = Victim->GetActorLocation();
			Victim->ReceiveHit(15.f, EBWHitZone::Limb, Thrower.Get(), Hit, FVector::UpVector, EBWCause::Fire);
		}
		for (TActorIterator<ABWExplosive> It(GetWorld()); It; ++It)
		{
			if (!It->IsWrecked() && It->GetComponentsBoundingBox().ExpandBy(20.f).ComputeSquaredDistanceToPoint(GetActorLocation()) < FMath::Square(Spread * 0.7f)) { It->Damage(26.f, Thrower.Get()); }
		}
	}
}
