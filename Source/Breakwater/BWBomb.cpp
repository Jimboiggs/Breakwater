#include "BWBomb.h"
#include "BWAssets.h"
#include "BWCharacter.h"
#include "BWExplosive.h"
#include "BWGameMode.h"
#include "BWPoint.h"
#include "CollisionQueryParams.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Net/UnrealNetwork.h"

ABWBomb::ABWBomb()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Shell = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Shell"));
	Shell->SetupAttachment(RootComponent);
	Shell->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Shell->SetCanEverAffectNavigation(false);
	Lamp = CreateDefaultSubobject<UPointLightComponent>(TEXT("Lamp"));
	Lamp->SetupAttachment(Shell);
	Lamp->SetRelativeLocation(FVector(0.f, 0.f, 22.f));
	Lamp->SetIntensityUnits(ELightUnits::Candelas);
	Lamp->SetIntensity(0.f);
	Lamp->SetLightColor(FLinearColor(1.f, 0.05f, 0.03f));
	Lamp->SetAttenuationRadius(420.f);
	Lamp->SetCastShadows(false);
	bReplicates = true;
	bAlwaysRelevant = true;
	SetReplicatingMovement(false);
	SetNetUpdateFrequency(10.f);
}

void ABWBomb::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABWBomb, State);
	DISABLE_REPLICATED_PRIVATE_PROPERTY(AActor, AttachmentReplication);
}

void ABWBomb::BeginPlay()
{
	Super::BeginPlay();
	if (const UBWAssets* Assets = UBWAssets::Get(this)) { Shell->SetStaticMesh(Assets->Bomb); }
	if (ABWGameState* Match = ABWGameState::Get(this)) { Match->Keep(this); }
	Show();
}

FVector ABWBomb::GetPlace() const
{
	const ABWCharacter* Who = GetCarrier();
	return Who ? Who->GetActorLocation() : FVector(State.At);
}

float ABWBomb::GetTimeLeft() const
{
	const ABWGameState* Match = ABWGameState::Get(this);
	return Match && IsPlanted() ? FMath::Max(0.f, State.Boom - (float)Match->GetServerWorldTimeSeconds()) : 0.f;
}

const ABWPoint* ABWBomb::SiteUnder(const ABWCharacter* Who) const
{
	const ABWGameState* Match = ABWGameState::Get(this);
	for (const ABWPoint* Point : Match->GetPoints())
	{
		if (Point && Point->GetKind() == EBWPlace::Site && Point->Covers(Who)) { return Point; }
	}
	return nullptr;
}

bool ABWBomb::CanPlant(const ABWCharacter* Who) const
{
	return Who && GetCarrier() == Who && !bRetired && SiteUnder(Who) && !Who->GetCharacterMovement()->IsFalling();
}

bool ABWBomb::CanDefuse(const ABWCharacter* Who) const
{
	const ABWGameState* Match = ABWGameState::Get(this);
	if (!Who || !Match || !IsPlanted() || bRetired || Who->Team == Match->GetRound().Attackers) { return false; }
	const FVector To = Who->GetActorLocation() - FVector(State.At);
	return To.Size2D() < 165.0 && To.Z > -40.0 && To.Z < 190.0;
}

/** Puts it where the state says, on whichever PC this is. */
void ABWBomb::Show()
{
	const ABWCharacter* Who = GetCarrier();
	if (Who && Who->GetMesh())
	{
		// Flat against the back. The body faces +Y, and this bone runs up the spine.
		AttachToComponent(Who->GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("spine_03"));
		SetActorRelativeTransform(FTransform::Identity);
		SetActorRotation(Who->GetMesh()->GetComponentRotation());
		AddActorWorldOffset(Who->GetMesh()->GetComponentRotation().RotateVector(FVector(0.f, -21.f, -6.f)));
		Shell->SetRelativeRotation(FRotator(0.f, 90.f, 90.f));
	}
	else if (State.Stage != EBWBombStage::Carried)
	{
		DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		Shell->SetRelativeRotation(FRotator::ZeroRotator);
		SetActorLocationAndRotation(State.At, FRotator(0.f, State.Yaw, 0.f));
	}
	SetActorHiddenInGame(State.Stage == EBWBombStage::Blown);
}

void ABWBomb::GiveTo(ABWCharacter* Who)
{
	State.Stage = EBWBombStage::Carried;
	State.Carrier = Who;
	State.Site = -1;
	Show();
	ForceNetUpdate();
	if (ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>()) { Mode->ReportBomb(State.Stage, Who); }
}

void ABWBomb::Drop(const FVector& From, float Yaw)
{
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BWBombDrop), false, this);
	const bool bFloor = GetWorld()->LineTraceSingleByObjectType(Hit, From + FVector(0.f, 0.f, 40.f), From - FVector(0.f, 0.f, 900.f), FCollisionObjectQueryParams(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_WorldDynamic)), Params);
	State.At = bFloor ? FVector(Hit.ImpactPoint) : From - FVector(0.f, 0.f, 88.f);
	State.Yaw = Yaw;
	State.Carrier = nullptr;
}

void ABWBomb::Plant(ABWCharacter* Who)
{
	const ABWPoint* Site = SiteUnder(Who);
	if (!CanPlant(Who) || !Site) { return; }
	Drop(Who->GetActorLocation() + Who->GetActorForwardVector() * 42.f, Who->GetActorRotation().Yaw);
	State.Stage = EBWBombStage::Planted;
	State.Site = Site->GetLetter();
	State.Boom = GetWorld()->GetTimeSeconds() + FuseTime;
	Show();
	ForceNetUpdate();
	if (ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>()) { Mode->ReportBomb(State.Stage, Who); }
}

void ABWBomb::Defuse(ABWCharacter* Who)
{
	if (!CanDefuse(Who)) { return; }
	State.Stage = EBWBombStage::Defused;
	ForceNetUpdate();
	if (ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>()) { Mode->ReportBomb(State.Stage, Who); }
}

void ABWBomb::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Now = GetWorld()->GetTimeSeconds();
	Lamp->SetIntensity(Now < LampUntil ? 9.f : 0.f);
	const float Left = GetTimeLeft();
	if (IsPlanted() && Now >= NextBeep)
	{
		// Quicker as it runs down.
		NextBeep = Now + FMath::GetMappedRangeValueClamped(FVector2D(1.f, FuseTime), FVector2D(0.12f, 1.f), Left);
		LampUntil = Now + 0.07f;
		if (const UBWAssets* Assets = UBWAssets::Get(this)) { Assets->PlayAt(this, Assets->ChargeBeep, GetActorLocation(), 1.f, Left < 10.f ? 1.15f : 0.9f, true); }
	}
	ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>();
	if (!Mode || bRetired) { return; }

	if (State.Stage == EBWBombStage::Carried)
	{
		const ABWCharacter* Who = State.Carrier;
		if (Who && Who->IsAlive())
		{
			State.At = Who->GetActorLocation();
			State.Yaw = Who->GetActorRotation().Yaw;
			return;
		}
		State.Stage = EBWBombStage::Dropped;
		Drop(State.At, State.Yaw);
		Show();
		ForceNetUpdate();
		Mode->ReportBomb(State.Stage, nullptr);
	}
	else if (State.Stage == EBWBombStage::Dropped)
	{
		for (ABWCharacter* Who : Mode->GetFighters())
		{
			if (!Who || !Who->IsAlive() || Who->Team != Mode->GetRound().Attackers || Who->IsRiding()) { continue; }
			const FVector To = Who->GetActorLocation() - FVector(State.At);
			if (To.Size2D() > 105.0 || To.Z < -40.0 || To.Z > 190.0) { continue; }
			GiveTo(Who);
			return;
		}
	}
	else if (State.Stage == EBWBombStage::Planted && Now >= State.Boom)
	{
		State.Stage = EBWBombStage::Blown;
		Show();
		ForceNetUpdate();
		Mode->ReportBomb(State.Stage, nullptr);		// first, so that it doesn't matter who it takes with it
		BWBlast::Detonate(GetWorld(), FVector(State.At) + FVector(0.f, 0.f, 30.f), nullptr, EBWCause::Bomb, 2.6f, this);
	}
}
