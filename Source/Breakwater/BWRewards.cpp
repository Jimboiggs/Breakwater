#include "BWRewards.h"
#include "BWAssets.h"
#include "BWCharacter.h"
#include "BWEffects.h"
#include "BWExplosive.h"
#include "BWGameMode.h"
#include "BWYard.h"
#include "Breakwater.h"
#include "Camera/PlayerCameraManager.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "Sound/SoundWave.h"

static constexpr float JetSpeed = 15000.f;
static constexpr float BombGap = 0.14f;

ABWAirstrike::ABWAirstrike()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	for (int32 i = 0; i < 2; ++i)
	{
		UStaticMeshComponent* Jet = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Jet%d"), i));
		Jet->SetupAttachment(RootComponent);
		Jet->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Jet->SetVisibility(false);
		Jets.Add(Jet);
	}
	bReplicates = true;
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(2.f);		// once is enough
}

void ABWAirstrike::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABWAirstrike, Target);
	DOREPLIFETIME(ABWAirstrike, Way);
	DOREPLIFETIME(ABWAirstrike, CalledAt);
}

void ABWAirstrike::BeginPlay()
{
	Super::BeginPlay();
	if (ABWGameState* Match = ABWGameState::Get(this)) { Match->Keep(this); }
	if (!HasAuthority()) { Prepare(); }
}

float ABWAirstrike::GetClock() const
{
	const ABWGameState* Match = ABWGameState::Get(this);
	return (Match ? (float)Match->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds()) - CalledAt;
}

void ABWAirstrike::Begin(ABWCharacter* InCaller, const FVector& InTarget, const FVector& InWay)
{
	Caller = InCaller;
	Target = InTarget;
	Way = InWay.GetSafeNormal2D();
	if (Way.IsNearlyZero()) { Way = FVector::ForwardVector; }
	CalledAt = GetWorld()->GetTimeSeconds();
	Prepare();
}

void ABWAirstrike::Prepare()
{
	const UBWAssets* Assets = UBWAssets::Get(this);
	for (UStaticMeshComponent* Jet : Jets) { Jet->SetStaticMesh(Assets ? Assets->Jet : nullptr); }
	SetActorRotation(Way.Rotation());
}

void ABWAirstrike::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Clock = GetClock();
	UWorld* World = GetWorld();
	const UBWAssets* Assets = UBWAssets::Get(this);
	if (!bHeard && Clock > Warning - 2.4f)
	{
		bHeard = true;
		if (Assets && Clock < Warning) { Assets->Play2D(this, Assets->JetPass, 0.9f); }
	}

	// The jets cross the target just as the first bomb lands.
	const float From = (Clock - Warning - 0.1f) * JetSpeed;
	const FVector Side(-Way.Y, Way.X, 0.f);
	for (int32 i = 0; i < Jets.Num(); ++i)
	{
		Jets[i]->SetVisibility(FMath::Abs(From) < 60000.f);
		Jets[i]->SetWorldLocationAndRotation(Target + Way * (From - i * 1400.f) + Side * (i ? 1100.f : -300.f) + FVector(0.f, 0.f, Height + i * 260.f), Way.Rotation() + FRotator(0.f, 0.f, 4.f));
	}

	const ABWGameMode* Mode = World->GetAuthGameMode<ABWGameMode>();		// the bombs are the host's to drop
	while (Mode && Dropped < Bombs && Clock >= Warning + Dropped * BombGap)
	{
		const FVector Over = BombAt(Target, Way, Dropped++) + FVector(FMath::FRandRange(-60.f, 60.f), FMath::FRandRange(-60.f, 60.f), 0.f);
		if (!Mode->IsPlaying()) { continue; }
		// Whatever is under it takes it: a roof, a vehicle, the ground.
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(BWBomb), false, this);
		const FVector Top(Over.X, Over.Y, Target.Z + 9000.f);
		if (!World->LineTraceSingleByObjectType(Hit, Top, FVector(Over.X, Over.Y, Target.Z - 2500.f), FCollisionObjectQueryParams(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_WorldDynamic)), Params)) { continue; }
		BWBlast::Detonate(World, Hit.ImpactPoint + FVector(0.f, 0.f, 8.f), Caller.Get(), EBWCause::Airstrike, 1.45f, this);
	}
	if (Clock > Warning + 5.f && HasAuthority()) { Destroy(); }
}

// ---------------------------------------------------------------- drones

ABWDrone::ABWDrone()
{
	PrimaryActorTick.bCanEverTick = true;
	Shell = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Shell"));
	RootComponent = Shell;
	Shell->SetMobility(EComponentMobility::Movable);
	Shell->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Shell->SetCollisionObjectType(ECC_Pawn);
	Shell->SetCollisionResponseToAllChannels(ECR_Ignore);
	Shell->SetCollisionResponseToChannel(ECC_BWBullet, ECR_Block);
	bReplicates = true;
	bAlwaysRelevant = true;
	SetReplicatingMovement(false);
	SetNetUpdateFrequency(20.f);
	SetMinNetUpdateFrequency(20.f);
}

void ABWDrone::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABWDrone, Caller);
	DOREPLIFETIME(ABWDrone, Pose);
}

void ABWDrone::PreReplication(IRepChangedPropertyTracker& ChangedPropertyTracker)
{
	Super::PreReplication(ChangedPropertyTracker);
	Pose.Time = GetWorld()->GetTimeSeconds();
	Pose.At = GetActorLocation();
	Pose.Velocity = Velocity;
	Pose.Turn = GetActorRotation();
	Pose.bDiving = bDiving;
}

void ABWDrone::OnRep_Pose()
{
	FBWMark Mark;
	Mark.Time = Pose.Time;
	Mark.Feet = Pose.At;
	Mark.Velocity = Pose.Velocity;
	Mark.Yaw = (float)Pose.Turn.Yaw;
	Mark.Pitch = (float)FRotator::NormalizeAxis(Pose.Turn.Pitch);
	Mark.Roll = (float)FRotator::NormalizeAxis(Pose.Turn.Roll);
	Mark.Doing = Pose.bDiving ? 1 : 0;
	Follow.Add(Mark, 0, GetWorld()->GetTimeSeconds());
}

void ABWDrone::BeginPlay()
{
	Super::BeginPlay();
	if (const UBWAssets* Assets = UBWAssets::Get(this))
	{
		Shell->SetStaticMesh(Assets->Drone);
		if (Assets->DroneLoop) { Buzz = UGameplayStatics::SpawnSoundAttached(Assets->DroneLoop, GetRootComponent(), NAME_None, FVector(ForceInitToZero), EAttachLocation::KeepRelativeOffset, true, 1.f, FMath::FRandRange(0.94f, 1.06f), 0.f, Assets->GetVehicleFalloff()); }
	}
	if (ABWGameState* Match = ABWGameState::Get(this)) { Match->Keep(this, true); }
}

void ABWDrone::EndPlay(const EEndPlayReason::Type Reason)
{
	if (ABWGameState* Match = ABWGameState::Get(this)) { Match->Keep(this, false); }
	if (Buzz) { Buzz->Stop(); }
	Super::EndPlay(Reason);
}

void ABWDrone::Begin(ABWCharacter* InCaller, float Delay)
{
	Caller = InCaller;
	StartAt = Delay;
	Velocity = FVector(FMath::FRandRange(-60.f, 60.f), FMath::FRandRange(-60.f, 60.f), 90.f);
}

void ABWDrone::Damage(float Amount)
{
	if (!HasAuthority()) { return; }
	Health -= Amount;
	if (Health > 0.f || bGone) { return; }
	bGone = true;
	BWBlast::Tell(GetWorld(), EBWBang::Pop, GetActorLocation(), 1.f, nullptr);
	Destroy();
}

void ABWDrone::GoOff()
{
	if (bGone) { return; }
	bGone = true;
	BWBlast::Detonate(GetWorld(), GetActorLocation() - FVector(0.f, 0.f, 10.f), Caller.Get(), EBWCause::Drone, 0.8f, this);
	Destroy();
}

void ABWDrone::Choose()
{
	const ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>();
	const UBWNavGrid* Grid = GetWorld()->GetSubsystem<UBWNavGrid>();
	const ABWCharacter* Who = Caller.Get();
	if (!Mode || !Grid || !Who) { return; }
	ABWCharacter* Best = nullptr;
	float BestScore = TNumericLimits<float>::Max();
	for (ABWCharacter* Other : Mode->GetFighters())
	{
		if (!Other || !Other->IsAlive() || !Other->IsEnemyOf(Who)) { continue; }
		float Score = (float)FVector::Dist(Other->GetActorLocation(), GetActorLocation()) * (Other == Prey.Get() ? 0.6f : 1.f);
		// Leave the ones another drone is after, if there is anybody else.
		for (const ABWDrone* Twin : Mode->GetDrones())
		{
			if (Twin && Twin != this && Twin->GetPrey() == Other) { Score += 4000.f; }
		}
		if (Score < BestScore)
		{
			BestScore = Score;
			Best = Other;
		}
	}
	Prey = Best;
	Path.Reset();
	PathIndex = 0;
	if (Best && Grid->FindPath(GetActorLocation() - FVector(0.f, 0.f, 80.f), Best->GetActorLocation(), Path)) { PathIndex = Path.Num() > 1 ? 1 : 0; }
}

void ABWDrone::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	if (HasAuthority())
	{
		if (Think(DeltaSeconds)) { Show(); }
		return;
	}
	FBWMark Now;
	if (Follow.At(GetWorld()->GetTimeSeconds(), DeltaSeconds, GetActorLocation(), (float)GetActorRotation().Yaw, Now))
	{
		Velocity = Now.Velocity;
		bDiving = Now.Doing != 0;
		SetActorLocationAndRotation(Now.Feet + Follow.Slip.Off, FRotator(Now.Pitch, Now.Yaw, Now.Roll));
	}
	Show();
}

bool ABWDrone::Think(float DeltaSeconds)
{
	const ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>();
	if (!Mode || !Mode->IsPlaying())
	{
		Destroy();
		return false;
	}
	if (Age > Lasts)
	{
		GoOff();
		return false;
	}
	const float Dt = FMath::Min(DeltaSeconds, 0.05f);
	const FVector Me = GetActorLocation();
	FVector Wanted(0.f, 0.f, Age < StartAt ? 60.f : 0.f);
	const ABWCharacter* Them = Prey.Get();
	if (Age >= StartAt)
	{
		if (Age >= NextChoice || !Them || !Them->IsAlive())
		{
			NextChoice = Age + 0.7f;
			Choose();
			Them = Prey.Get();
		}
		if (Them)
		{
			const FVector To = Them->GetChestLocation() - Me;
			const float Distance = (float)To.Size();
			FHitResult Wall;
			FCollisionQueryParams Params(SCENE_QUERY_STAT(BWDrone), false, this);
			const bool bClear = !GetWorld()->LineTraceSingleByObjectType(Wall, Me, Them->GetChestLocation(), FCollisionObjectQueryParams(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_WorldDynamic)), Params) || Wall.GetActor() == Them || Wall.GetActor() == (const AActor*)Them->GetQuad();
			bDiving = bClear && Distance < 900.f;
			if (Distance < 125.f)
			{
				GoOff();
				return false;
			}
			if (bDiving) { Wanted = To.GetSafeNormal() * Dive; }
			else if (bClear && Distance < 2600.f) { Wanted = (To + FVector(0.f, 0.f, 70.f)).GetSafeNormal() * Cruise; }
			else if (Path.IsValidIndex(PathIndex))
			{
				const FVector Next = Path[PathIndex] + FVector(0.f, 0.f, 165.f);
				if (FVector::Dist2D(Next, Me) < 70.f && FMath::Abs(Next.Z - Me.Z) < 140.f) { ++PathIndex; }
				Wanted = (Next - Me).GetSafeNormal() * Cruise;
			}
		}
	}
	Velocity = FMath::VInterpTo(Velocity, Wanted, Dt, bDiving ? 5.f : 3.6f);

	// Slides along whatever it touches. In a dive it doesn't mind.
	FVector Step = Velocity * Dt;
	for (int32 Try = 0; Try < 2 && !Step.IsNearlyZero(0.01); ++Try)
	{
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(BWDroneMove), false, this);
		if (!GetWorld()->SweepSingleByObjectType(Hit, GetActorLocation(), GetActorLocation() + Step, FQuat::Identity, FCollisionObjectQueryParams(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_WorldDynamic)), FCollisionShape::MakeSphere(17.f), Params))
		{
			SetActorLocation(GetActorLocation() + Step);
			break;
		}
		if (bDiving && Hit.Time < 0.9f && Them && FVector::Dist(Hit.Location, Them->GetActorLocation()) < 320.f)
		{
			GoOff();
			return false;
		}
		SetActorLocation(Hit.Location + Hit.ImpactNormal * 0.5f);
		Velocity = FVector::VectorPlaneProject(Velocity, Hit.ImpactNormal) + Hit.ImpactNormal * 25.f;
		Step = FVector::VectorPlaneProject(Step * (1.f - Hit.Time), Hit.ImpactNormal);
	}

	// Leans the way it is going, like the real thing.
	const FVector Flat(Velocity.X, Velocity.Y, 0.f);
	const float Yaw = Flat.SizeSquared() > 900.f ? (float)Flat.Rotation().Yaw : (float)GetActorRotation().Yaw;
	const FRotator Lean(-FMath::Clamp((float)Flat.Size() * 0.028f, 0.f, 30.f), Yaw, FMath::Sin(Age * 7.f) * 3.f);
	SetActorRotation(FMath::RInterpTo(GetActorRotation(), Lean, Dt, 7.f));
	return true;
}

void ABWDrone::Show()
{
	if (Buzz) { Buzz->SetPitchMultiplier(bDiving ? 1.45f : 0.95f + (float)Velocity.Size() * 0.0002f); }

	if (Age >= NextBeep)
	{
		NextBeep = Age + (bDiving ? 0.12f : 0.6f);
		if (ABWEffects* Effects = ABWEffects::Get(this)) { Effects->Blink(GetActorLocation() - GetActorForwardVector() * 12.f + FVector(0.f, 0.f, 6.f), FLinearColor(1.f, 0.08f, 0.03f), 13.f); }
		const UBWAssets* Assets = UBWAssets::Get(this);
		if (Assets && bDiving) { Assets->PlayAt(this, Assets->ChargeBeep, GetActorLocation(), 0.8f, 1.2f); }
	}
}
