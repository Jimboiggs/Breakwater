#include "BWPoint.h"
#include "BWAssets.h"
#include "BWCharacter.h"
#include "BWGameMode.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"

ABWPoint::ABWPoint()
{
	PrimaryActorTick.bCanEverTick = true;
	Pole = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Pole"));
	RootComponent = Pole;
	Cloth = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Cloth"));
	Cloth->SetupAttachment(Pole);
	for (UStaticMeshComponent* Part : { Pole.Get(), Cloth.Get() })
	{
		Part->SetMobility(EComponentMobility::Movable);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCanEverAffectNavigation(false);
	}
	bReplicates = true;
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(10.f);
}

void ABWPoint::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABWPoint, Letter);
	DOREPLIFETIME(ABWPoint, Holder);
	DOREPLIFETIME(ABWPoint, Taker);
	DOREPLIFETIME(ABWPoint, Grip);
	DOREPLIFETIME(ABWPoint, There);
	DOREPLIFETIME(ABWPoint, bContested);
}

void ABWPoint::EndPlay(const EEndPlayReason::Type Reason)
{
	if (ABWGameState* Match = ABWGameState::Get(this)) { Match->Keep(this, false); }
	Super::EndPlay(Reason);
}

void ABWPoint::OnRep_Holder()
{
	if (HasActorBegunPlay()) { Show(); }
}

void ABWPoint::BeginPlay()
{
	Super::BeginPlay();
	if (const UBWAssets* Assets = UBWAssets::Get(this))
	{
		Pole->SetStaticMesh(Assets->FlagPole);
		Cloth->SetStaticMesh(Assets->FlagCloth);
	}
	if (ABWGameState* Match = ABWGameState::Get(this)) { Match->Keep(this, true); }
	Raised = FMath::Abs(Grip);
	Show();
}

bool ABWPoint::Covers(const ABWCharacter* Who) const
{
	if (!Who || !Who->IsAlive()) { return false; }
	const FVector To = Who->GetActorLocation() - GetActorLocation();
	return To.Size2D() < Radius && To.Z > -60.f && To.Z < 260.f;
}

void ABWPoint::Show()
{
	const UBWAssets* Assets = UBWAssets::Get(this);
	const int32 Look = Holder == BWTeam::Home ? 1 : Holder == BWTeam::Away ? 2 : 0;
	if (Assets && Assets->FlagPaints.IsValidIndex(Look) && Assets->FlagPaints[Look]) { Cloth->SetMaterial(0, Assets->FlagPaints[Look]); }
}

void ABWPoint::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// It hangs lower while nobody holds it, and turns a little in the wind.
	const float Now = GetWorld()->GetTimeSeconds();
	Raised = HasAuthority() ? FMath::Abs(Grip) : FMath::FInterpTo(Raised, FMath::Abs(Grip), DeltaSeconds, 8.f);
	Cloth->SetRelativeLocation(FVector(0.f, 0.f, -110.f * (1.f - Raised)));
	Cloth->SetRelativeRotation(FRotator(0.f, FMath::Sin(Now * 0.8f + Letter) * 9.f + FMath::Sin(Now * 2.3f + Letter * 2.f) * 4.f, 0.f));
	if (HasAuthority()) { Decide(DeltaSeconds); }
}

void ABWPoint::Decide(float DeltaSeconds)
{
	ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>();
	Taker = BWTeam::None;
	There[0] = There[1] = 0;
	bContested = false;
	if (!Mode || !Mode->IsPlaying()) { return; }
	for (const ABWCharacter* Who : Mode->GetFighters())
	{
		if (Who && (Who->Team == BWTeam::Home || Who->Team == BWTeam::Away) && !Who->IsRiding() && Covers(Who)) { ++There[Who->Team]; }
	}
	bContested = There[0] > 0 && There[1] > 0;
	if (bContested) { return; }

	const float Before = Grip;
	if (There[0] || There[1])
	{
		Taker = There[0] ? BWTeam::Home : BWTeam::Away;
		// Two are quicker than one, but not twice as quick.
		const int32 Hands = FMath::Min(There[Taker], 3);
		const float Speed = (Hands == 1 ? 1.f : Hands == 2 ? 1.6f : 2.f) / SecondsPerHalf;
		Grip = FMath::Clamp(Grip + (Taker == BWTeam::Home ? Speed : -Speed) * DeltaSeconds, -1.f, 1.f);
		if (Grip == Before) { Taker = BWTeam::None; }		// already all theirs
	}
	else
	{
		// Left alone, it goes back to how it was.
		const float Rest = Holder == BWTeam::Home ? 1.f : Holder == BWTeam::Away ? -1.f : 0.f;
		Grip = FMath::FInterpConstantTo(Grip, Rest, DeltaSeconds, 0.5f / SecondsPerHalf);
	}

	if (Holder != BWTeam::None && ((Holder == BWTeam::Home && Grip <= 0.f) || (Holder == BWTeam::Away && Grip >= 0.f)))
	{
		const int32 Lost = Holder;
		Holder = BWTeam::None;
		Show();
		Mode->ReportPointLost(this, Lost);
	}
	if (Holder == BWTeam::None && FMath::Abs(Grip) >= 1.f)
	{
		Holder = Grip > 0.f ? BWTeam::Home : BWTeam::Away;
		Show();
		Mode->ReportPointTaken(this);
	}
}
