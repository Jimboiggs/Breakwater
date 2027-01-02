#include "BWRoyale.h"
#include "BWAssets.h"
#include "BWGameState.h"
#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "Sound/SoundWave.h"

/** Seconds by the host's clock, so that every PC sees the same thing in the same place. */
static float TimeByHost(const AActor* Asking)
{
	const ABWGameState* Match = ABWGameState::Get(Asking);
	return Match ? (float)Match->GetServerWorldTimeSeconds() : Asking->GetWorld()->GetTimeSeconds();
}

// ---------------------------------------------------------------- the ring

namespace
{
	struct FRingPlan
	{
		float Wait;			// seconds before it moves
		float Move;			// seconds on the way
		float Keep;			// how much of the last circle is left
		float Damage;		// a second
	};
	/** Seven and a half minutes in all, if anybody lasts that long. Quick enough that nobody has to wait about. */
	const FRingPlan RingPlans[] = {
		{ 70.f, 50.f, 0.62f, 2.f },
		{ 55.f, 40.f, 0.58f, 4.f },
		{ 45.f, 35.f, 0.55f, 7.f },
		{ 35.f, 30.f, 0.50f, 10.f },
		{ 25.f, 25.f, 0.45f, 14.f },
		{ 15.f, 30.f, 0.f, 20.f },
	};
}

ABWRing::ABWRing()
{
	PrimaryActorTick.bCanEverTick = true;
	Wall = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Wall"));
	RootComponent = Wall;
	Wall->SetMobility(EComponentMobility::Movable);
	Wall->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Wall->SetCanEverAffectNavigation(false);
	Wall->SetCastShadow(false);
	Wall->SetVisibleInRayTracing(false);
	Wall->bAffectDynamicIndirectLighting = false;
	Wall->bAffectDistanceFieldLighting = false;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(4.f);
}

void ABWRing::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABWRing, Step);
}

void ABWRing::BeginPlay()
{
	Super::BeginPlay();
	if (const UBWAssets* Assets = UBWAssets::Get(this)) { Wall->SetStaticMesh(Assets->RingWall); }
	if (ABWGameState* Match = ABWGameState::Get(this)) { Match->Keep(this, true); }
}

void ABWRing::EndPlay(const EEndPlayReason::Type Reason)
{
	if (ABWGameState* Match = ABWGameState::Get(this)) { Match->Keep(this, false); }
	Super::EndPlay(Reason);
}

float ABWRing::GetAlpha() const
{
	return FMath::Clamp((TimeByHost(this) - Step.Starts) / FMath::Max(0.1f, Step.Ends - Step.Starts), 0.f, 1.f);
}

void ABWRing::Begin(const TArray<FVector>& InPlaces, const FVector2D& HalfExtent, float Grace)
{
	Places = InPlaces;
	// The first circle has the whole map in it.
	Step = FBWRingStep();
	Step.ToRadius = (float)HalfExtent.Size() * 1.02f;
	Step.FromRadius = Step.ToRadius;
	Next(Grace);
}

void ABWRing::Next(float Grace)
{
	if (Step.Number >= (int32)UE_ARRAY_COUNT(RingPlans)) { return; }
	const FRingPlan& Plan = RingPlans[Step.Number];
	const FVector Old = Step.To;
	const float OldRadius = Step.ToRadius;
	const float NewRadius = OldRadius * Plan.Keep;
	// Somewhere inside the last one, where there is something to fight over.
	TArray<FVector> Able;
	for (const FVector& Place : Places)
	{
		if (FVector::Dist2D(Place, Old) <= OldRadius - NewRadius) { Able.Add(Place); }
	}
	FVector To = Old;
	if (Able.Num()) { To = Able[FMath::RandRange(0, Able.Num() - 1)]; }
	else if (Places.Num())
	{
		// Nothing far enough in. Lean towards the nearest place instead.
		const FVector* Best = Algo::MinElementBy(Places, [&Old](const FVector& P) { return FVector::DistSquared2D(P, Old); });
		To = Old + (*Best - Old).GetClampedToMaxSize2D(FMath::Max(0.f, OldRadius - NewRadius));
	}
	To.Z = 0.0;
	Step.From = Old;
	Step.FromRadius = OldRadius;
	Step.To = To;
	Step.ToRadius = NewRadius;
	Step.Starts = TimeByHost(this) + Plan.Wait + Grace;
	Step.Ends = Step.Starts + Plan.Move;
	Step.Damage = Plan.Damage;
	++Step.Number;
	ForceNetUpdate();
}

FVector ABWRing::GetMiddle() const
{
	return FMath::Lerp(FVector(Step.From), FVector(Step.To), GetAlpha());
}

float ABWRing::GetRadius() const
{
	return FMath::Lerp(Step.FromRadius, Step.ToRadius, GetAlpha());
}

bool ABWRing::IsMoving() const
{
	const float Now = TimeByHost(this);
	return Now >= Step.Starts && Now < Step.Ends;
}

float ABWRing::GetCountdown() const
{
	const float Now = TimeByHost(this);
	return FMath::Max(0.f, (Now < Step.Starts ? Step.Starts : Step.Ends) - Now);
}

float ABWRing::GetDistance(const FVector& Place) const
{
	return (float)FVector::Dist2D(Place, GetMiddle()) - GetRadius();
}

void ABWRing::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (HasAuthority() && TimeByHost(this) >= Step.Ends) { Next(0.f); }
	const float Radius = FMath::Max(GetRadius(), 1.f);
	// The model is one metre across either way and one metre high.
	SetActorLocation(GetMiddle() - FVector(0.0, 0.0, 2500.0));
	SetActorScale3D(FVector(Radius / 100.f, Radius / 100.f, 260.f));
}

// ---------------------------------------------------------------- the way in

ABWPlane::ABWPlane()
{
	PrimaryActorTick.bCanEverTick = true;
	Hull = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Hull"));
	RootComponent = Hull;
	Hull->SetMobility(EComponentMobility::Movable);
	Hull->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Hull->SetCanEverAffectNavigation(false);
	Hull->SetVisibleInRayTracing(false);
	Hull->bAffectDynamicIndirectLighting = false;
	Hull->bAffectDistanceFieldLighting = false;
	Engines = CreateDefaultSubobject<UAudioComponent>(TEXT("Engines"));
	Engines->SetupAttachment(Hull);
	Engines->bAutoActivate = false;
	bReplicates = true;
	bAlwaysRelevant = true;
}

void ABWPlane::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ABWPlane, Door, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ABWPlane, Heading, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ABWPlane, Opens, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ABWPlane, Closes, COND_InitialOnly);
}

void ABWPlane::Chart(const FVector2D& HalfExtent, float OpensIn)
{
	// The long way across, more or less, and never the same way twice. A square map has no long way.
	const double Shape = HalfExtent.X / FMath::Max(1.0, HalfExtent.Y);
	Heading = Shape > 1.3 ? FMath::FRandRange(-26.f, 26.f) : Shape < 0.77 ? FMath::FRandRange(64.f, 116.f) : FMath::FRandRange(-90.f, 90.f);
	if (FMath::RandBool()) { Heading += 180.f; }
	const FVector2D Edge = HalfExtent - FVector2D(1500.0);
	const FVector2D Over(FMath::FRandRange(-0.3, 0.3) * Edge.X, FMath::FRandRange(-0.3, 0.3) * Edge.Y);
	const FVector Way = GetWay();
	// How far that line runs inside the map, each way from there.
	double Back = -1.e6;
	double Ahead = 1.e6;
	for (const int32 Axis : { 0, 1 })
	{
		if (FMath::Abs(Way[Axis]) < 0.001) { continue; }
		const double A = (-Edge[Axis] - Over[Axis]) / Way[Axis];
		const double B = (Edge[Axis] - Over[Axis]) / Way[Axis];
		Back = FMath::Max(Back, FMath::Min(A, B));
		Ahead = FMath::Min(Ahead, FMath::Max(A, B));
	}
	Door = FVector(Over.X + Way.X * Back, Over.Y + Way.Y * Back, Height);
	Opens = TimeByHost(this) + OpensIn;
	Closes = Opens + (float)(Ahead - Back) / Speed;
	SetLifeSpan(OpensIn + Closes - Opens + 15.f);
}

void ABWPlane::BeginPlay()
{
	Super::BeginPlay();
	if (const UBWAssets* Assets = UBWAssets::Get(this))
	{
		Hull->SetStaticMesh(Assets->DropPlane);
		Engines->SetSound(Assets->PlaneLoop.Get());
		Engines->AttenuationSettings = Assets->GetLoudFalloff();
		Engines->SetVolumeMultiplier(0.9f);
		Engines->Play();
	}
	SetActorLocationAndRotation(GetPlace(), GetWay().Rotation());
	if (ABWGameState* Match = ABWGameState::Get(this)) { Match->Keep(this, true); }
}

void ABWPlane::EndPlay(const EEndPlayReason::Type Reason)
{
	if (ABWGameState* Match = ABWGameState::Get(this)) { Match->Keep(this, false); }
	Super::EndPlay(Reason);
}

void ABWPlane::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	SetActorLocationAndRotation(GetPlace(), GetWay().Rotation());
}

FVector ABWPlane::GetPlace() const
{
	return FVector(Door) + GetWay() * (TimeByHost(this) - Opens) * Speed;
}

bool ABWPlane::IsOpen() const
{
	const float Now = TimeByHost(this);
	return Now >= Opens && Now < Closes;
}

bool ABWPlane::IsPast() const
{
	return TimeByHost(this) >= Closes;
}

// ---------------------------------------------------------------- things on the ground

EBWWeapon ABWLoot::RandomGun()
{
	static constexpr struct
	{
		EBWWeapon Gun;
		float Share;
	} Shares[] = {
		{ EBWWeapon::SMG, 20.f }, { EBWWeapon::Carbine, 17.f }, { EBWWeapon::Shotgun, 15.f }, { EBWWeapon::Rifle, 12.f }, { EBWWeapon::Marksman, 10.f },
		{ EBWWeapon::Revolver, 8.f }, { EBWWeapon::LMG, 7.f }, { EBWWeapon::Sniper, 6.f }, { EBWWeapon::Launcher, 2.f },
	};
	float Roll = 0.f;
	for (const auto& Each : Shares) { Roll += Each.Share; }
	Roll *= FMath::FRand();
	for (const auto& Each : Shares)
	{
		Roll -= Each.Share;
		if (Roll <= 0.f) { return Each.Gun; }
	}
	return EBWWeapon::SMG;
}

ABWLoot::ABWLoot()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Thing = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Thing"));
	Mark = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mark"));
	for (UStaticMeshComponent* Part : { Thing.Get(), Mark.Get() })
	{
		Part->SetupAttachment(RootComponent);
		Part->SetMobility(EComponentMobility::Movable);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCanEverAffectNavigation(false);
		Part->bAffectDynamicIndirectLighting = false;
		Part->bAffectDistanceFieldLighting = false;
		Part->SetCullDistance(7000.f);
	}
	Mark->SetCastShadow(false);
	Mark->SetVisibleInRayTracing(false);
	bReplicates = true;
	SetNetUpdateFrequency(2.f);
	SetNetCullDistanceSquared(FMath::Square(12000.f));
}

void ABWLoot::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ABWLoot, Kind, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ABWLoot, Which, COND_InitialOnly);
}

void ABWLoot::Hold(EBWLoot InKind, int32 InWhich)
{
	Kind = InKind;
	Which = (uint8)FMath::Clamp(InWhich, 0, 255);
}

ABWLoot* ABWLoot::Put(UWorld* World, const FVector& Floor, EBWLoot InKind, int32 InWhich)
{
	const FTransform At(FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f), Floor);
	ABWLoot* New = World ? World->SpawnActorDeferred<ABWLoot>(ABWLoot::StaticClass(), At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn) : nullptr;
	if (!New) { return nullptr; }
	New->Hold(InKind, InWhich);
	New->FinishSpawning(At);
	return New;
}

void ABWLoot::BeginPlay()
{
	Super::BeginPlay();
	Show();
	if (ABWGameState* Match = ABWGameState::Get(this)) { Match->Keep(this, true); }
}

void ABWLoot::EndPlay(const EEndPlayReason::Type Reason)
{
	if (ABWGameState* Match = ABWGameState::Get(this)) { Match->Keep(this, false); }
	Super::EndPlay(Reason);
}

void ABWLoot::Show()
{
	const UBWAssets* Assets = UBWAssets::Get(this);
	if (!Assets) { return; }
	UStaticMesh* Mesh = Assets->LootAmmo;
	FRotator Turn = FRotator::ZeroRotator;
	float Lift = 0.f;
	switch (Kind)
	{
	case EBWLoot::Gun:
		Mesh = Assets->Weapon(GetGun()).Body;
		Turn = FRotator(0.f, 0.f, 90.f);		// on its side
		Lift = 5.f;
		break;
	case EBWLoot::Plate: Mesh = Assets->LootPlate; break;
	case EBWLoot::Gear:
		Mesh = Assets->GearMesh(GetGear());
		Lift = 5.f;
		break;
	default: break;
	}
	Thing->SetStaticMesh(Mesh);
	Thing->SetRelativeLocationAndRotation(FVector(0.f, 0.f, Lift), Turn);
	// Middle over the mark, whatever the model thinks its middle is.
	if (Mesh && Kind == EBWLoot::Gun) { Thing->SetRelativeLocation(FVector(0.f, 0.f, Lift) - FVector(Mesh->GetBoundingBox().GetCenter().X, 0.0, 0.0)); }
	Mark->SetStaticMesh(Assets->LootRing);
	Mark->SetRelativeLocation(FVector(0.f, 0.f, 1.5f));
	const int32 Look = Kind == EBWLoot::Gun ? 0 : Kind == EBWLoot::Plate ? 1 : 2;
	if (Assets->LootLooks.IsValidIndex(Look) && Assets->LootLooks[Look]) { Mark->SetMaterial(0, Assets->LootLooks[Look]); }
}

FString ABWLoot::GetLabel() const
{
	switch (Kind)
	{
	case EBWLoot::Gun: return FBWData::Weapon(GetGun()).DisplayName;
	case EBWLoot::Plate: return TEXT("ARMOUR PLATE");
	case EBWLoot::Gear: return FBWData::Gear(GetGear()).DisplayName;
	default: return TEXT("AMMUNITION");
	}
}

void ABWLoot::Take()
{
	if (bTaken) { return; }
	bTaken = true;
	SetActorHiddenInGame(true);
	if (HasAuthority()) { SetLifeSpan(0.2f); }
}
