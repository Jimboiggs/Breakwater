#include "BWCharacter.h"
#include "BWAssets.h"
#include "BWExplosive.h"
#include "BWGameMode.h"
#include "BWGrenade.h"
#include "BWMovement.h"
#include "BWPlayerCharacter.h"
#include "BWPlayerController.h"
#include "BWQuad.h"
#include "BWReplay.h"
#include "BWRewards.h"
#include "BWSettings.h"
#include "BWSoldierAnim.h"
#include "BWTarget.h"
#include "Breakwater.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "Net/UnrealNetwork.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "PhysicsEngine/PhysicsAsset.h"

static constexpr float StandingHalfHeight = 90.f;
static constexpr float SpawnProtection = 1.2f;
static constexpr float EquipTime = 0.45f;
static constexpr float PosesPerSecond = 30.f;

static EBWSurface SurfaceOf(const FHitResult& Hit)
{
	// The yard's meshes carry a tag for what they are made of; anything untagged counts as concrete.
	const UPrimitiveComponent* Component = Hit.GetComponent();
	const AActor* Actor = Hit.GetActor();
	const bool bMetal = (Component && Component->ComponentHasTag(TEXT("Metal"))) || (Actor && Actor->ActorHasTag(TEXT("Metal")));
	return bMetal ? EBWSurface::Metal : EBWSurface::Concrete;
}

ABWCharacter::ABWCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UBWMovement>(ACharacter::CharacterMovementComponentName))
{
	PrimaryActorTick.bCanEverTick = true;
	// Between PCs we send our own small summary instead of the engine's movement, see FBWPose.
	bReplicates = true;
	bAlwaysRelevant = true;
	SetReplicatingMovement(false);
	SetNetUpdateFrequency(PosesPerSecond);
	SetMinNetUpdateFrequency(PosesPerSecond);
	SpawnCollisionHandlingMethod = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;

	GetCapsuleComponent()->InitCapsuleSize(34.f, StandingHalfHeight);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_BWBullet, ECR_Ignore);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);

	USkeletalMeshComponent* Body = GetMesh();
	Body->SetRelativeLocationAndRotation(FVector(0.f, 0.f, -StandingHalfHeight - 1.f), FRotator(0.f, -90.f, 0.f));
	Body->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Body->SetCollisionObjectType(ECC_Pawn);
	Body->SetCollisionResponseToAllChannels(ECR_Ignore);
	Body->SetCollisionResponseToChannel(ECC_BWBullet, ECR_Block);
	Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Body->SetAnimationMode(EAnimationMode::AnimationBlueprint);
	Body->AnimClass = UBWSoldierAnim::StaticClass();
	Body->bReceivesDecals = false;

	auto MakeGunPart = [this, Body](const TCHAR* Name, const TCHAR* Bone)
	{
		UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Part->SetupAttachment(Body, Bone);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->bReceivesDecals = false;
		return Part;
	};
	GunMesh = MakeGunPart(TEXT("Gun"), TEXT("weapon"));
	MagMesh = MakeGunPart(TEXT("Magazine"), TEXT("mag"));
	ActionMesh = MakeGunPart(TEXT("Action"), TEXT("weapon"));
	HandGrenade = MakeGunPart(TEXT("HandGrenade"), TEXT("item"));
	HandGrenade->SetVisibility(false);

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->MaxWalkSpeed = WalkSpeed;
	Move->MaxWalkSpeedCrouched = CrouchSpeed;
	Move->MaxAcceleration = 3200.f;
	Move->BrakingDecelerationWalking = 2600.f;
	Move->GroundFriction = 9.f;
	Move->JumpZVelocity = 410.f;
	Move->AirControl = 0.35f;
	Move->GravityScale = 1.15f;
	Move->MaxStepHeight = 46.f;
	Move->SetWalkableFloorAngle(48.f);
	Move->SetCrouchedHalfHeight(60.f);
	Move->NavAgentProps.bCanCrouch = true;
	Move->bCanWalkOffLedgesWhenCrouching = true;
	Move->bOrientRotationToMovement = false;
	bUseControllerRotationYaw = true;
	BaseEyeHeight = 74.f;
	CrouchedEyeHeight = 44.f;
}

void ABWCharacter::BeginPlay()
{
	Super::BeginPlay();
	Assets = UBWAssets::Get(this);
	SpawnTime = GetWorld()->GetTimeSeconds();

	if (Assets && Assets->Soldiers.Num())
	{
		GetMesh()->SetSkeletalMesh(Assets->Soldiers[OutfitIndex % Assets->Soldiers.Num()]);
		GetMesh()->SetAnimInstanceClass(UBWSoldierAnim::StaticClass());
		if (!GetMesh()->GetPhysicsAsset())
		{
			// No per-limb bodies: let bullets hit the capsule so the match still works.
			GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_BWBullet, ECR_Block);
			UE_LOG(LogBreakwater, Warning, TEXT("%s has no physics asset, so headshots and ragdolls are off."), *GetNameSafe(GetMesh()->GetSkeletalMeshAsset()));
		}
	}
	else
	{
		GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_BWBullet, ECR_Block);
	}

	for (int32 i = 0; i < (int32)EBWWeapon::Count; ++i)
	{
		Ammo[i] = FBWData::Weapon((EBWWeapon)i).MagazineSize;
		Reserve[i] = FBWData::Weapon((EBWWeapon)i).ReserveAmmo;
	}
	DressHand();
	EquipWeapon(Weapon, true);
	if (bStandIn) { return; }
	if (ABWGameState* Match = ABWGameState::Get(this)) { Match->AddFighter(this); }
	if (bDropsIn) { SetDrop(EBWDrop::Aboard); }
}

void ABWCharacter::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Quad && Reason == EEndPlayReason::Destroyed) { Quad->Alight(this); }		// left the match at the wheel
	if (ABWGameState* Match = ABWGameState::Get(this)) { Match->DropFighter(this); }
	if (ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>()) { Mode->ForgetBody(this); }
	Super::EndPlay(Reason);
}

void ABWCharacter::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);
	Mind = NewController;
}

float ABWCharacter::Clock() const
{
	return GetWorld()->GetTimeSeconds();
}

UBWSoldierAnim* ABWCharacter::GetSoldierAnim() const
{
	return Cast<UBWSoldierAnim>(GetMesh()->GetAnimInstance());
}

bool ABWCharacter::IsProtected() const
{
	return GetWorld()->GetTimeSeconds() - SpawnTime < SpawnProtection && LastShotTime < SpawnTime;
}

float ABWCharacter::SecondsSinceShot() const
{
	return GetWorld()->GetTimeSeconds() - LastShotTime;
}

float ABWCharacter::GetAimPitch() const
{
	if (IsPuppet()) { return ShownPitch; }
	return GetController() ? FRotator::NormalizeAxis(GetController()->GetControlRotation().Pitch) : 0.f;
}

FVector ABWCharacter::GetEyeLocation() const
{
	return GetActorLocation() + FVector(0.f, 0.f, IsCrouched() ? CrouchedEyeHeight : BaseEyeHeight);
}

FVector ABWCharacter::GetChestLocation() const
{
	return GetActorLocation() + FVector(0.f, 0.f, IsCrouched() ? 18.f : 42.f);
}

void ABWCharacter::Tick(float DeltaSeconds)
{
	BW_TIME(FighterTick);
	Super::Tick(DeltaSeconds);
	if (!bAlive) { return; }

	if (IsPuppet())
	{
		FollowTrail();
		MimeThrow();
		CueReload();
		UpdateAction();
		if (!IsSeated()) { UpdateFootsteps(DeltaSeconds); }
	}
	else if (IsDropping()) { UpdateDrop(DeltaSeconds); }
	else if (!IsRiding())
	{
		UpdateClimb();
		UpdateMovement(DeltaSeconds);
		UpdateMelee();
		UpdateThrow();
		if (!bAlive) { return; }		// held on to it too long
		UpdateWeapon(DeltaSeconds);
		UpdateAction();
		UpdateFootsteps(DeltaSeconds);
	}

	if (IsDropping()) { DressDrop(DeltaSeconds); }
	if (bStandIn) { return; }
	if (!HasAuthority())
	{
		SendPose();
		return;		// the host looks after everybody's health
	}
	TickHelp(DeltaSeconds);
	if (!bAlive) { return; }		// nobody came
	if (Health < MaxHealth && !IsDown() && (IsStimmed() || GetWorld()->GetTimeSeconds() - LastHurtTime > RegenDelay))
	{
		Health = FMath::Min(MaxHealth, Health + (IsStimmed() ? 150.f : RegenRate) * DeltaSeconds);
	}
}

// ---------------------------------------------------------------- between friends' PCs

void ABWCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABWCharacter, Team);
	DOREPLIFETIME(ABWCharacter, OutfitIndex);
	DOREPLIFETIME(ABWCharacter, Health);
	DOREPLIFETIME(ABWCharacter, Death);
	DOREPLIFETIME(ABWCharacter, DownUntil);
	DOREPLIFETIME(ABWCharacter, Using);
	DOREPLIFETIME_CONDITION(ABWCharacter, bDropsIn, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ABWCharacter, Arsenal, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(ABWCharacter, Armour, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(ABWCharacter, LatestPose, COND_SkipOwner);
	// Our pose covers these two, and they would arrive at a different moment.
	DISABLE_REPLICATED_PRIVATE_PROPERTY(ACharacter, bIsCrouched);
	DISABLE_REPLICATED_PRIVATE_PROPERTY(ACharacter, ReplicatedMovementMode);
	DISABLE_REPLICATED_PRIVATE_PROPERTY(AActor, AttachmentReplication);		// and vehicles say for themselves who is in them
}

void ABWCharacter::MakeNoise(float Radius)
{
	ABWGameMode* Mode = bStandIn ? nullptr : GetWorld()->GetAuthGameMode<ABWGameMode>();
	if (Mode) { Mode->ReportNoise(this, GetActorLocation(), Radius); }
}

bool ABWCharacter::IsPuppet() const
{
	if (bStandIn) { return true; }
	if (!HasAuthority()) { return GetLocalRole() != ROLE_AutonomousProxy; }
	const APlayerController* Player = Cast<APlayerController>(GetController());
	return Player && !Player->IsLocalController();
}

bool ABWCharacter::IsMine() const
{
	return Cast<APlayerController>(GetController()) && !IsPuppet();
}

void ABWCharacter::PreReplication(IRepChangedPropertyTracker& ChangedPropertyTracker)
{
	Super::PreReplication(ChangedPropertyTracker);
	if (bAlive && !IsPuppet()) { LatestPose = MakePose(); }
}

FBWPose ABWCharacter::MakePose() const
{
	const UCharacterMovementComponent* Move = GetCharacterMovement();
	FBWPose New;
	New.Time = Clock();
	New.Feet = GetActorLocation() - FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	New.Velocity = GetVelocity();
	New.Yaw = FRotator::CompressAxisToShort(GetActorRotation().Yaw);
	New.Pitch = FRotator::CompressAxisToShort(GetAimPitch());
	New.Weapon = Weapon;
	uint32 Doing = 0;
	if (IsCrouched()) { Doing |= BWDoing::Crouch; }
	if (bSprinting) { Doing |= BWDoing::Sprint; }
	if (bSliding) { Doing |= BWDoing::Slide; }
	if (bWantsAim) { Doing |= BWDoing::Aim; }
	if (IsClimbing()) { Doing |= BWDoing::Climb; }
	if (IsMeleeing()) { Doing |= BWDoing::Melee; }
	if (bReloading) { Doing |= bReloadWasEmpty ? BWDoing::Reload | BWDoing::ReloadEmpty : BWDoing::Reload; }
	if (!IsClimbing() && Move->IsFalling()) { Doing |= BWDoing::Air; }
	if (IsDropping()) { Doing |= Drop == EBWDrop::Aboard ? BWDoing::Aboard : Drop == EBWDrop::Dive ? BWDoing::Dive : BWDoing::Chute; }
	if (IsThrowing())
	{
		New.Hand = GetGearInHand();
		Doing |= FBWData::Gear(New.Hand).Style == EBWGearStyle::Self ? BWDoing::Jab : TossStart < 0.f ? BWDoing::Hold : BWDoing::Toss;
	}
	New.Doing = (uint16)Doing;
	return New;
}

void ABWCharacter::SendPose()
{
	const float Now = Clock();
	if (IsPuppet() || !IsMine() || Now < NextPose) { return; }
	NextPose = FMath::Max(NextPose + 1.f / PosesPerSecond, Now);
	ServerPose(MakePose());
	if (Quad && Quad->GetDriver() == this) { ServerRide(Quad, Quad->MakePose()); }
}

void ABWCharacter::ServerPose_Implementation(const FBWPose& New)
{
	LatestPose = New;		// and on to everybody else
	TakePose(New);
}

void ABWCharacter::OnRep_Pose()
{
	if (IsPuppet()) { TakePose(LatestPose); }
}

void ABWCharacter::TakePose(const FBWPose& New)
{
	FBWMark Mark;
	Mark.Time = New.Time;
	Mark.Feet = New.Feet;
	Mark.Velocity = New.Velocity;
	Mark.Yaw = (float)FRotator::DecompressAxisFromShort(New.Yaw);
	Mark.Pitch = (float)FRotator::NormalizeAxis(FRotator::DecompressAxisFromShort(New.Pitch));
	Mark.Doing = New.Doing;
	Mark.Weapon = (uint8)New.Weapon;
	Mark.Hand = (uint8)New.Hand;
	Trail.Add(Mark, GetWorld()->GetTimeSeconds());
}

void ABWCharacter::FollowTrail()
{
	FBWMark Now;
	if (!Trail.At(GetWorld()->GetTimeSeconds(), Now)) { return; }
	auto Began = [this, &Now](uint32 What) { return (Now.Doing & What) != 0 && (Shown & What) == 0; };
	auto Ended = [this, &Now](uint32 What) { return (Now.Doing & What) == 0 && (Shown & What) != 0; };
	UCharacterMovementComponent* Move = GetCharacterMovement();
	SetDrop((Now.Doing & BWDoing::Aboard) ? EBWDrop::Aboard : (Now.Doing & BWDoing::Dive) ? EBWDrop::Dive : (Now.Doing & BWDoing::Chute) ? EBWDrop::Chute : EBWDrop::None);

	const bool bLow = (Now.Doing & BWDoing::Crouch) != 0;
	if (bLow != IsCrouched())
	{
		SetIsCrouched(bLow);
		if (bLow) { Move->Crouch(true); }
		else { Move->UnCrouch(true); }
	}
	if (IsAboard()) { SetActorRotation(FRotator(0.f, Now.Yaw, 0.f)); }		// carried, but looking wherever they like
	else if (!IsRiding())		// the vehicle carries them if they are
	{
		SetActorLocationAndRotation(Now.Feet + FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight()), FRotator(0.f, Now.Yaw, 0.f));
		Move->Velocity = Now.Velocity;
	}
	ShownPitch = Now.Pitch;
	if (HasAuthority() && GetController()) { GetController()->SetControlRotation(FRotator(Now.Pitch, Now.Yaw, 0.f)); }

	const EBWWeapon Held = (EBWWeapon)FMath::Min<int32>(Now.Weapon, (int32)EBWWeapon::Count - 1);
	if (Held != Weapon) { EquipWeapon(Held); }
	bSprinting = (Now.Doing & BWDoing::Sprint) != 0;
	bSliding = (Now.Doing & BWDoing::Slide) != 0;
	bWantsAim = (Now.Doing & BWDoing::Aim) != 0;

	if (Began(BWDoing::Slide) && Assets) { Assets->PlayAt(this, Assets->Slide, GetActorLocation(), 0.6f); }
	if (Ended(BWDoing::Air) && Assets) { Assets->PlayAt(this, Assets->Land, Now.Feet, 0.5f); }
	if (Began(BWDoing::Climb))
	{
		ClimbStart = Clock();
		if (Assets) { Assets->PlayAt(this, Assets->Slide, GetActorLocation(), 0.6f, 1.25f); }
		MakeNoise(700.f);
	}
	else if (Ended(BWDoing::Climb)) { ClimbStart = -1.f; }
	if (Began(BWDoing::Melee))
	{
		MeleeStart = Clock();
		if (Assets) { Assets->PlayAt(this, Assets->Swing, GetEyeLocation(), 0.6f); }
	}
	if (Began(BWDoing::Reload))
	{
		const FBWWeaponSpec& Spec = GetSpec();
		bReloading = true;
		bReloadWasEmpty = (Now.Doing & BWDoing::ReloadEmpty) != 0;
		ReloadSoundStep = 0;
		ReloadStartTime = Clock();
		ReloadEndTime = ReloadStartTime + (bReloadWasEmpty ? Spec.ReloadEmptyTime : Spec.ReloadTime);
		if (UBWSoldierAnim* Anim = GetSoldierAnim()) { Anim->PlayReload(ReloadEndTime - ReloadStartTime); }
	}
	else if (Ended(BWDoing::Reload))
	{
		bReloading = false;
		if (UBWSoldierAnim* Anim = GetSoldierAnim()) { Anim->StopReload(); }
	}
	if (Began(BWDoing::Hold) || Began(BWDoing::Jab) || (Began(BWDoing::Toss) && !IsThrowing()))
	{
		const EBWGear InHand = (EBWGear)FMath::Min<int32>(Now.Hand, (int32)EBWGear::Count - 1);
		HandSlot = FBWData::Gear(InHand).Slot;
		Gear[HandSlot] = InHand;
		ThrowStart = Clock();
		TossStart = -1.f;
		ThrowPhase = 0.f;
		bThrown = false;
		DressHand();
		HandGrenade->SetVisibility(true);
		if (Assets && FBWData::Gear(InHand).Style == EBWGearStyle::Timed) { Assets->PlayAt(this, Assets->GrenadePin, GetEyeLocation(), 0.45f); }
	}
	if (Began(BWDoing::Toss))
	{
		TossStart = Clock();
		if (Assets) { Assets->PlayAt(this, Assets->GrenadeThrow, GetEyeLocation(), 0.5f); }
	}
	else if (Ended(BWDoing::Hand)) { EndThrow(); }
	Shown = Now.Doing;
}

void ABWCharacter::Strike(ABWCharacter* Victim, float Damage, EBWHitZone Zone, const FHitResult& Hit, const FVector& Direction, EBWCause Cause)
{
	if (HasAuthority())
	{
		Victim->ReceiveHit(Damage, Zone, this, Hit, Direction, Cause);
		return;
	}
	if (!Victim->IsAlive() || Victim->IsProtected()) { return; }
	// Show the hit at once. Whether it killed them is for the host to say.
	if (ABWPlayerController* Player = Cast<ABWPlayerController>(GetController())) { Player->OnLandedHit(false, Zone == EBWHitZone::Head); }
	ServerStrike(Victim, Damage, Zone, Hit.BoneName, Hit.ImpactPoint, Direction, Cause, Weapon);
}

void ABWCharacter::ServerStrike_Implementation(ABWCharacter* Victim, float Damage, EBWHitZone Zone, FName Bone, FVector_NetQuantize At, FVector_NetQuantizeNormal Direction, EBWCause Cause, EBWWeapon Gun)
{
	if (!bAlive || !Victim) { return; }
	if (Gun != Weapon && Gun < EBWWeapon::Count) { EquipWeapon(Gun, true); }		// so that the right one gets the credit
	FHitResult Hit;
	Hit.BoneName = Bone;
	Hit.ImpactPoint = At;
	Hit.Location = At;
	TGuardValue<bool> Known(bKnowsAlready, true);
	Victim->ReceiveHit(FMath::Clamp(Damage, 0.f, 400.f), Zone, this, Hit, Direction, Cause);
}

void ABWCharacter::Scorch(AActor* Thing, float Amount)
{
	if (HasAuthority()) { Burn(Thing, Amount); }
	else { ServerScorch(Thing, Amount); }
}

void ABWCharacter::ServerScorch_Implementation(AActor* Thing, float Amount)
{
	if (bAlive && Thing) { Burn(Thing, FMath::Clamp(Amount, 0.f, 400.f)); }
}

void ABWCharacter::Burn(AActor* Thing, float Amount)
{
	if (ABWExplosive* Tank = Cast<ABWExplosive>(Thing)) { Tank->Damage(Amount, this); }
	else if (ABWDrone* Drone = Cast<ABWDrone>(Thing)) { Drone->Damage(Amount); }
	else if (ABWGrenade* Device = Cast<ABWGrenade>(Thing)) { Device->SetOff(this, 0.02f); }
}

void ABWCharacter::ServerPlate_Implementation(ABWTarget* Plate, float Damage)
{
	if (Plate) { Plate->Take(FMath::Clamp(Damage, 0.f, 400.f), this); }
}

void ABWCharacter::BeKnocked(const FVector& Velocity)
{
	if (!bAlive) { return; }
	if (IsPuppet()) { ClientKnocked(Velocity); }
	else if (!IsSeated()) { LaunchCharacter(Velocity, true, true); }
}

void ABWCharacter::ClientKnocked_Implementation(FVector_NetQuantize Velocity)
{
	if (bAlive && !IsSeated()) { LaunchCharacter(Velocity, true, true); }
}

void ABWCharacter::ServerKnock_Implementation(ABWCharacter* Victim, FVector_NetQuantize Velocity)
{
	if (Victim) { Victim->BeKnocked(Velocity.GetClampedToMaxSize(4000.0)); }
}

void ABWCharacter::TellStuck(ABWCharacter* By)
{
	if (IsPuppet()) { ClientStuck(); }
	else { OnStuck(By); }
}

void ABWCharacter::ClientStuck_Implementation() { OnStuck(nullptr); }
void ABWCharacter::ServerMount_Implementation(ABWQuad* Which) { if (Which) { Which->AskedToMount(this); } }
void ABWCharacter::ServerDismount_Implementation(ABWQuad* Which, const FBWRidePose& Last) { if (Which) { Which->Left(this, Last); } }
void ABWCharacter::ServerRide_Implementation(ABWQuad* Which, const FBWRidePose& New) { if (Which) { Which->Moved(this, New); } }

void ABWCharacter::ClientRearm_Implementation(EBWWeapon InWeapon, bool bInBare, bool bInstant)
{
	// Only a gun game does this, and there is nothing in your pockets there.
	bKitted = true;
	EmptyPockets();
	if (bAlive) { Rearm(InWeapon, bInBare, bInstant); }
}

void ABWCharacter::Kit(EBWGear Lethal, EBWGear Tactical)
{
	if (IsPuppet()) { ClientKit(); }		// their own PC knows what they picked
	else { SetGear(Lethal, Tactical, true); }
}

void ABWCharacter::ClientKit_Implementation()
{
	const UBWSettings* Settings = UBWSettings::Get();
	bKitted = true;
	if (!Settings || !bAlive) { return; }
	EquipWeapon(Settings->Loadout, true);
	SetGear(Settings->Lethal, Settings->Tactical, true);
}

void ABWCharacter::ClientHurt_Implementation(float Damage, FVector_NetQuantize From)
{
	OnHealthChanged(-Damage, From);
}

void ABWCharacter::OnRep_Health(float Before)
{
	if (Health < Before - 1.f && bAlive && HasActorBegunPlay())
	{
		if (UBWSoldierAnim* Anim = GetSoldierAnim()) { Anim->AddFlinch(FVector2D(FMath::FRandRange(-4.f, 9.f), FMath::FRandRange(-12.f, 12.f))); }
	}
}

void ABWCharacter::OnRep_Death()
{
	if (!Death.bDead || !bAlive) { return; }
	bAlive = false;
	// Whoever was driving heard it happen.
	const ABWPlayerController* Player = Cast<ABWPlayerController>(GetWorld()->GetFirstPlayerController());
	const bool bDriving = Player && Player->GetFighter() && Player->GetFighter()->IsRiding();
	if (Death.Cause == EBWCause::Quad && Assets && !bDriving) { Assets->PlayAt(this, Assets->QuadHit, GetActorLocation(), 1.f, 0.9f); }
	Collapse(Death.Bone, Death.Way, Death.Cause);
	OnDied(nullptr);
}

void ABWCharacter::ServerShot_Implementation(EBWWeapon Gun, const TArray<FVector_NetQuantize>& Ends)
{
	if (!bAlive || !Ends.Num() || Ends.Num() > 8 || Gun >= EBWWeapon::Count) { return; }
	ShowShot(Gun, Ends);
	if (ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>())
	{
		Mode->ReportNoise(this, GetActorLocation(), GetSpec().NoiseRadius);
		Mode->ReportBulletPath(this, GetEyeLocation(), Ends[0]);
	}
	MulticastShot(Gun, Ends);
}

void ABWCharacter::MulticastShot_Implementation(EBWWeapon Gun, const TArray<FVector_NetQuantize>& Ends)
{
	// The host has dealt with it already, and so has whoever fired.
	if (HasAuthority() || !IsPuppet() || !bAlive || !HasActorBegunPlay() || !Ends.Num()) { return; }
	ShowShot(Gun, Ends);
	if (ABWPlayerController* Player = Cast<ABWPlayerController>(GetWorld()->GetFirstPlayerController()))
	{
		if (GetSpec().NoiseRadius > 1500.f) { Player->OnGunfire(this, GetSpec().NoiseRadius < 2500.f); }
		Player->OnBulletPath(this, GetEyeLocation(), Ends[0]);
	}
}

void ABWCharacter::ShowShot(EBWWeapon Gun, const TArray<FVector_NetQuantize>& Ends)
{
	if (!bStandIn) { ABWReplay::Note(this, Gun, Ends); }
	if (Gun != Weapon) { EquipWeapon(Gun, true); }
	LastShotTime = Clock();
	ABWEffects* Effects = ABWEffects::Get(this);
	const FVector Eye = GetEyeLocation();
	const FVector Barrel = GetMuzzleTransform().GetLocation();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BWShownShot), true, this);
	if (Quad) { Params.AddIgnoredActor(Quad); }
	for (int32 i = 0; i < Ends.Num(); ++i)
	{
		const FVector End = Ends[i];
		const FVector Way = (End - Eye).GetSafeNormal();
		if (Effects) { Effects->Tracer(Barrel, End); }
		// Look up what is there on this PC, which saves sending it.
		FHitResult Hit;
		if (!GetWorld()->LineTraceSingleByChannel(Hit, Eye, End + Way * 40.f, ECC_BWBullet, Params)) { continue; }
		const bool bBody = Cast<ABWCharacter>(Hit.GetActor()) != nullptr;
		const EBWSurface Surface = bBody ? EBWSurface::Flesh : SurfaceOf(Hit);
		if (Effects) { Effects->Impact(Hit, Way, Surface); }
		if (Assets && i == 0) { Assets->PlayAt(this, Assets->RandomOf(bBody ? Assets->ImpactFlesh : Surface == EBWSurface::Metal ? Assets->ImpactMetal : Assets->ImpactConcrete), Hit.ImpactPoint, bBody ? 0.7f : 0.55f); }
	}
	ShowMuzzle();
}

// ---------------------------------------------------------------- riding

FVector ABWCharacter::GetVelocity() const
{
	return Quad ? Quad->GetVelocity() : Super::GetVelocity();
}

void ABWCharacter::EnterQuad(ABWQuad* InQuad, int32 InPlace)
{
	StopSlide();
	ClimbStart = -1.f;
	MeleeStart = -100.f;
	Place = InPlace;
	if (InPlace > 0)
	{
		// The gun stays up. Only the legs have nothing to do.
		const bool bLow = InQuad->GetSpec().Places[InPlace - 1].bLow;
		UCharacterMovementComponent* Move = GetCharacterMovement();
		if (bLow != IsCrouched())
		{
			SetIsCrouched(bLow);
			if (bLow) { Move->Crouch(true); }
			else { Move->UnCrouch(true); }
		}
		SetTrigger(false);
		bSprinting = false;
		Quad = InQuad;
		Move->StopMovementImmediately();
		Move->DisableMovement();
		GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		AddTickPrerequisiteActor(InQuad);
		return;
	}
	UnCrouch();
	SetTrigger(false);
	bWantsAim = false;
	bSprinting = false;
	bReloading = false;
	EndThrow();
	if (UBWSoldierAnim* Anim = GetSoldierAnim()) { Anim->StopReload(); }
	Quad = InQuad;
	bUseControllerRotationYaw = false;
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	AddTickPrerequisiteActor(InQuad);
}

void ABWCharacter::LeaveQuad(const FVector& Carry)
{
	const bool bDrove = IsRiding();
	if (Quad) { RemoveTickPrerequisiteActor(Quad); }
	Quad = nullptr;
	Place = 0;
	if (!bAlive) { return; }
	bUseControllerRotationYaw = true;
	if (!bDrove && !IsPuppet()) { UnCrouch(); }
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	GetCharacterMovement()->SetMovementMode(IsPuppet() ? MOVE_Walking : MOVE_Falling);
	GetCharacterMovement()->Velocity = Carry * 0.55f;
	if (bDrove) { EquipEndTime = GetWorld()->GetTimeSeconds() + EquipTime; }		// the gun comes back off your shoulder
}

// ---------------------------------------------------------------- movement

void ABWCharacter::UpdateMovement(float DeltaSeconds)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	const float Now = GetWorld()->GetTimeSeconds();
	const FVector Facing = GetActorForwardVector();
	const FVector Velocity2D = FVector(Move->Velocity.X, Move->Velocity.Y, 0.f);

	if (Move->IsMovingOnGround()) { FloorBelow = GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight(); }
	if (bSliding)
	{
		if (Now >= SlideEndTime || Velocity2D.Size() < 260.f || !Move->IsMovingOnGround()) { StopSlide(); }
	}

	// Sprinting needs forward movement, and shooting, aiming or reloading cancels it.
	const bool bMovingForward = Move->GetCurrentAcceleration().GetSafeNormal2D().Dot(Facing) > 0.5f;
	const bool bCanSprint = bWantsSprint && !IsBusy() && GetStun() < 0.5f && bMovingForward && !bSliding && !bTrigger && !bWantsAim && !IsThrowing() && !IsMeleeing() && !IsCrouched() && Move->IsMovingOnGround();
	if (bSprinting && !bCanSprint) { SprintEndTime = Now; }
	bSprinting = bCanSprint;

	const float Scale = GetSpec().MoveSpeedScale * (IsStimmed() ? 1.1f : 1.f) * (1.f - 0.62f * GetStun());
	Move->MaxWalkSpeed = (bSprinting ? SprintSpeed : IsAiming() ? AimSpeed : WalkSpeed) * Scale;
	Move->MaxWalkSpeedCrouched = (IsAiming() ? CrouchSpeed * 0.75f : CrouchSpeed) * Scale;
	if (IsUsing()) { Move->MaxWalkSpeed = Move->MaxWalkSpeedCrouched = 0.f; }
	else if (IsDown()) { Move->MaxWalkSpeed = Move->MaxWalkSpeedCrouched = 85.f; }		// dragging yourself along
}

void ABWCharacter::PressCrouch()
{
	if (!bAlive || IsBusy() || IsSeated() || IsClimbing()) { return; }
	UCharacterMovementComponent* Move = GetCharacterMovement();
	const float Now = GetWorld()->GetTimeSeconds();
	if (bSliding)
	{
		StopSlide();
		UnCrouch();
		return;
	}
	if (bSprinting && Now >= NextSlideTime && Move->IsMovingOnGround())
	{
		bSliding = true;
		bSprinting = false;
		SprintEndTime = Now;
		SlideEndTime = Now + 0.75f;
		NextSlideTime = Now + 1.4f;
		Move->GroundFriction = 0.6f;
		Move->BrakingDecelerationWalking = 520.f;
		Move->MaxAcceleration = 500.f;
		Move->Velocity = Move->Velocity.GetSafeNormal2D() * 830.f;
		Crouch();
		if (Assets) { Assets->PlayAt(this, Assets->Slide, GetActorLocation(), 0.6f); }
		return;
	}
	if (IsCrouched()) { UnCrouch(); }
	else { Crouch(); }
}

void ABWCharacter::StopSlide()
{
	if (!bSliding) { return; }
	bSliding = false;
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->GroundFriction = 9.f;
	Move->BrakingDecelerationWalking = 2600.f;
	Move->MaxAcceleration = 3200.f;
}

void ABWCharacter::PressJump()
{
	if (!bAlive || IsBusy() || IsSeated() || IsClimbing()) { return; }
	const FVector Pushing = GetCharacterMovement()->GetCurrentAcceleration().GetSafeNormal2D();
	const FVector Facing = GetActorForwardVector();
	// Straight ahead, or wherever you are heading if that is more or less ahead.
	if (Pushing.IsNearlyZero() || Pushing.Dot(Facing) > 0.35f)
	{
		if (TryClimb(Pushing.IsNearlyZero() || Pushing.Dot(Facing) > 0.8f ? Facing : Pushing)) { return; }
	}
	if (bSliding) { StopSlide(); }
	if (IsCrouched())
	{
		UnCrouch();
		return;
	}
	Jump();
}

namespace
{
	/** Shows the world to FBWClimb. Everything that stops a person counts, so people themselves do too. */
	struct FBWClimbProbe
	{
		const UWorld* World;
		FCollisionQueryParams Params;

		float Ray(const FVector& From, const FVector& To) const
		{
			FHitResult Hit;
			return World->LineTraceSingleByChannel(Hit, From, To, ECC_Pawn, Params) ? (float)Hit.Distance : -1.f;
		}
		bool Fits(const FVector& Feet) const
		{
			return !World->OverlapBlockingTestByChannel(Feet + FVector(0.f, 0.f, StandingHalfHeight + 1.f), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(33.f, StandingHalfHeight - 1.f), Params);
		}
	};
}

bool ABWCharacter::TryClimb(const FVector& Way)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	const FVector Level = Way.GetSafeNormal2D();
	if (!bAlive || IsBusy() || IsSeated() || IsClimbing() || IsThrowing() || IsMeleeing() || GetStun() > 0.6f || Level.IsNearlyZero()) { return false; }
	const FVector Feet = GetActorLocation() - FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	// As high as you can get your hands. A hop first doesn't add to it, or people would end up on every roof.
	const float Highest = 212.f - FMath::Max(0.f, (float)Feet.Z - FloorBelow);
	if (Highest < FBWClimb::Lowest) { return false; }

	const FBWClimbProbe Probe{ GetWorld(), FCollisionQueryParams(SCENE_QUERY_STAT(BWClimb), false, this) };
	FBWClimb Found;
	if (!Found.Find(Probe, Feet, Level, Highest)) { return false; }

	StopSlide();
	UnCrouch();
	bSprinting = false;
	SprintEndTime = Clock();
	Climb = Found;
	ClimbFrom = Feet;
	ClimbWay = Level;
	ClimbStart = Clock();
	Move->StopMovementImmediately();
	Move->DisableMovement();
	if (Assets) { Assets->PlayAt(this, Assets->Slide, GetActorLocation(), IsMine() ? 0.4f : 0.6f, 1.25f); }
	MakeNoise(700.f);
	return true;
}

float ABWCharacter::GetClimbTuck() const
{
	if (!IsClimbing()) { return 0.f; }
	const float Alpha = GetClimbAlpha();
	const float Down = FMath::SmoothStep(0.02f, 0.42f, Alpha) * (1.f - FMath::SmoothStep(0.62f, 0.98f, Alpha));
	return Down * (Climb.bLow ? 164.f - FMath::Clamp(Climb.Headroom - 22.f, 40.f, 100.f) : 58.f);
}

void ABWCharacter::UpdateClimb()
{
	if (!IsClimbing()) { return; }
	const float Alpha = GetClimbAlpha();
	const float HalfHeight = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	SetActorLocation(Climb.At(ClimbFrom, Alpha) + FVector(0.f, 0.f, HalfHeight + 1.f), false, nullptr, ETeleportType::None);
	if (Alpha < 1.f) { return; }
	ClimbStart = -1.f;
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->SetMovementMode(MOVE_Falling);
	Move->Velocity = ClimbWay * (Climb.bVault ? 330.f : 160.f) - FVector(0.f, 0.f, 60.f);
	if (Assets) { Assets->PlayAt(this, Assets->Land, GetActorLocation() - FVector(0.f, 0.f, HalfHeight), 0.4f); }
}

// ---------------------------------------------------------------- up close

void ABWCharacter::PressMelee()
{
	if (!bAlive || IsBusy() || IsSeated() || IsClimbing() || IsThrowing() || Clock() - MeleeStart < MeleeTime + (GetSpec().bBlade ? 0.f : 0.12f)) { return; }
	const ABWGameState* Mode = ABWGameState::Get(this);
	if (!Mode || !Mode->IsPlaying()) { return; }
	MeleeStart = Clock();
	bMeleeLanded = false;
	bReloading = false;
	CycleStart = -100.f;
	bSprinting = false;
	SprintEndTime = MeleeStart;
	if (UBWSoldierAnim* Anim = GetSoldierAnim()) { Anim->StopReload(); }
	if (Assets) { Assets->PlayAt(this, Assets->Swing, GetEyeLocation(), IsMine() ? 0.8f : 0.6f); }

	// A step towards somebody who is just out of reach.
	FVector Eye;
	FRotator View;
	GetShotView(Eye, View);
	const FVector Forward = View.Vector();
	const ABWCharacter* Near = nullptr;
	float Best = 330.f;
	for (const ABWCharacter* Other : Mode->GetFighters())
	{
		if (!Other || Other == this || !Other->IsAlive() || !Other->IsEnemyOf(this)) { continue; }
		const FVector To = Other->GetChestLocation() - Eye;
		const float Distance = (float)To.Size();
		if (Distance < Best && To.GetSafeNormal().Dot(Forward) > 0.82f && FMath::Abs(To.Z) < 130.f)
		{
			Best = Distance;
			Near = Other;
		}
	}
	if (Near && Best > 95.f && GetCharacterMovement()->IsMovingOnGround()) { GetCharacterMovement()->Velocity = (Near->GetActorLocation() - GetActorLocation()).GetSafeNormal2D() * FMath::Clamp((Best - 60.f) * 5.f, 250.f, 900.f); }
	OnMelee(false);
}

void ABWCharacter::UpdateMelee()
{
	if (bMeleeLanded || Clock() - MeleeStart < MeleeLands) { return; }
	bMeleeLanded = true;
	FVector Eye;
	FRotator View;
	GetShotView(Eye, View);
	const FVector Forward = View.Vector();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BWMelee), false, this);
	FHitResult Wall;
	const bool bWall = GetWorld()->SweepSingleByObjectType(Wall, Eye, Eye + Forward * (MeleeReach - 35.f), FQuat::Identity, FCollisionObjectQueryParams(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_WorldDynamic)), FCollisionShape::MakeSphere(6.f), Params);
	const float Reach = MeleeReach + (GetSpec().bBlade ? 25.f : 0.f);
	const float Clear = bWall ? FMath::Min((float)Wall.Distance + 40.f, Reach) : Reach;

	ABWCharacter* Victim = nullptr;
	float Best = Clear;
	if (const ABWGameState* Mode = ABWGameState::Get(this))
	{
		for (ABWCharacter* Other : Mode->GetFighters())
		{
			if (!Other || Other == this || !Other->IsAlive() || Other->IsSeated() || !Other->IsEnemyOf(this)) { continue; }
			// Measured to the nearest point of an upright body, so tall, short and crouching people are all fair game.
			const FVector Middle = Other->GetActorLocation();
			const float Tall = Other->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 20.f;
			const FVector Spot(Middle.X, Middle.Y, FMath::Clamp((float)(Eye.Z + Forward.Z * 90.f), (float)Middle.Z - Tall, (float)Middle.Z + Tall));
			const FVector To = Spot - Eye;
			const float Distance = (float)To.Size();
			if (Distance < Best && (Distance < 60.f || To.GetSafeNormal().Dot(Forward) > 0.66f))
			{
				Best = Distance;
				Victim = Other;
			}
		}
	}
	if (Victim)
	{
		FHitResult Hit;
		Hit.ImpactPoint = Victim->GetChestLocation() - Forward * 20.f;
		Hit.Location = Hit.ImpactPoint;
		Hit.ImpactNormal = Hit.Normal = -Forward;
		if (Assets)
		{
			Assets->PlayAt(this, Assets->RandomOf(Assets->Thud), Hit.ImpactPoint, 1.f);
		}
		if (ABWEffects* Effects = ABWEffects::Get(this)) { Effects->Impact(Hit, Forward, EBWSurface::Flesh); }
		Strike(Victim, 135.f * DamageScale, EBWHitZone::Torso, Hit, (Forward + FVector(0.f, 0.f, 0.25f)).GetSafeNormal(), EBWCause::Melee);
		OnMelee(true);
	}
	else if (bWall && Wall.Distance < MeleeReach - 60.f)
	{
		const EBWSurface Surface = SurfaceOf(Wall);
		if (Assets) { Assets->PlayAt(this, Assets->RandomOf(Surface == EBWSurface::Metal ? Assets->ImpactMetal : Assets->ImpactConcrete), Wall.ImpactPoint, 0.5f, 0.8f); }
		if (ABWExplosive* Tank = Cast<ABWExplosive>(Wall.GetActor())) { Scorch(Tank, 20.f); }
		OnMelee(true);
	}
}

void ABWCharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	SetDrop(EBWDrop::None);
	const float Speed = FMath::Abs(GetCharacterMovement()->Velocity.Z);
	if (Assets) { Assets->PlayAt(this, Assets->Land, Hit.ImpactPoint, FMath::GetMappedRangeValueClamped(FVector2D(200.f, 900.f), FVector2D(0.25f, 0.9f), Speed)); }
}

void ABWCharacter::UpdateFootsteps(float DeltaSeconds)
{
	const UCharacterMovementComponent* Move = GetCharacterMovement();
	const bool bGround = IsPuppet() ? (Shown & (BWDoing::Air | BWDoing::Climb)) == 0 : Move->IsMovingOnGround();
	if (!bGround || bSliding || !Assets) { return; }
	const float Speed = Move->Velocity.Size2D();
	if (Speed < 60.f)
	{
		StepDistance = 90.f;
		return;
	}
	StepDistance += Speed * DeltaSeconds;
	const float Stride = bSprinting ? 205.f : IsCrouched() ? 110.f : 150.f;
	if (StepDistance >= Stride)
	{
		StepDistance = 0.f;
		const float Volume = bSprinting ? 0.75f : IsCrouched() || bWantsAim ? 0.14f : 0.42f;
		const bool bOwn = IsMine();
		Assets->PlayAt(this, Assets->RandomOf(Assets->Footsteps), GetActorLocation() - FVector(0.f, 0.f, 80.f), bOwn ? Volume * 0.45f : Volume);
		MakeNoise(bSprinting ? 1100.f : IsCrouched() ? 0.f : 600.f);
	}
}

// ---------------------------------------------------------------- the gun

void ABWCharacter::EquipWeapon(EBWWeapon InWeapon, bool bInstant)
{
	Weapon = InWeapon;
	bReloading = false;
	bTriggerConsumed = bTrigger;
	Bloom = 0.f;
	CycleStart = -100.f;
	EndThrow();
	EquipEndTime = GetWorld()->GetTimeSeconds() + (bInstant ? 0.f : EquipTime);
	if (Assets)
	{
		const FBWWeaponAssets& W = Assets->Weapon(Weapon);
		GunMesh->SetStaticMesh(W.Body);
		MagMesh->SetStaticMesh(W.Magazine);
		ActionMesh->SetStaticMesh(W.Action);
		ActionMesh->SetRelativeTransform(GetActionPose());
	}
	if (UBWSoldierAnim* Anim = GetSoldierAnim())
	{
		Anim->SetWeapon(Weapon);
		Anim->StopReload();
	}
	OnWeaponChanged();
}

void ABWCharacter::Rearm(EBWWeapon InWeapon, bool bInBare, bool bInstant)
{
	bBare = bInBare;
	if (HasAuthority() && IsPuppet())
	{
		ClientRearm(InWeapon, bInBare, bInstant);		// it is their hands that have to change
		return;
	}
	Ammo[(int32)InWeapon] = bBare ? 0 : FBWData::Weapon(InWeapon).MagazineSize;
	Reserve[(int32)InWeapon] = bBare ? 0 : FBWData::Weapon(InWeapon).ReserveAmmo;
	EquipWeapon(InWeapon, bInstant);
}

bool ABWCharacter::IsEquipping() const
{
	return GetWorld()->GetTimeSeconds() < EquipEndTime;
}

void ABWCharacter::SetTrigger(bool bHeld)
{
	if (bHeld && !bTrigger) { bTriggerConsumed = false; }
	bTrigger = bHeld;
}

float ABWCharacter::GetReloadAlpha() const
{
	return bReloading ? FMath::Clamp((GetWorld()->GetTimeSeconds() - ReloadStartTime) / FMath::Max(ReloadEndTime - ReloadStartTime, 0.01f), 0.f, 1.f) : 0.f;
}

float ABWCharacter::GetSpread() const
{
	const FBWWeaponSpec& Spec = GetSpec();
	const float Speed = GetVelocity().Size2D();
	const float Moving = IsAboard() ? FMath::Clamp(Speed / 1500.f, 0.f, 0.8f) : FMath::Clamp(Speed / WalkSpeed, 0.f, 1.3f);
	if (IsAiming()) { return Spec.AimSpread + Spec.PelletSpread + Moving * 0.12f; }
	float Spread = Spec.HipSpread + Spec.PelletSpread + Spec.MoveSpread * Moving + Bloom;
	if (IsCrouched() && !bSliding) { Spread *= 0.75f; }
	if (GetCharacterMovement()->IsFalling()) { Spread += 2.5f; }
	return Spread;
}

void ABWCharacter::GetShotView(FVector& OutOrigin, FRotator& OutRotation) const
{
	OutOrigin = GetEyeLocation();
	OutRotation = GetController() ? GetController()->GetControlRotation() : GetActorRotation();
}

FTransform ABWCharacter::GetMuzzleTransform() const
{
	const FVector Local = Assets ? Assets->Weapon(Weapon).Muzzle : FVector(60.f, 0.f, 6.f);
	return FTransform(Local) * GunMesh->GetComponentTransform();
}

FTransform ABWCharacter::GetEjectTransform() const
{
	const FVector Local = Assets ? Assets->Weapon(Weapon).Eject : FVector(11.f, 2.f, 6.f);
	return FTransform(Local) * GunMesh->GetComponentTransform();
}

bool ABWCharacter::CanFire() const
{
	const float Now = GetWorld()->GetTimeSeconds();
	return bAlive && !IsUsing() && !IsDropping() && !IsRiding() && !IsClimbing() && !IsMeleeing() && !bReloading && !IsThrowing() && !IsEquipping() && Now >= NextShotTime && Now >= SprintEndTime + GetSpec().SprintToFireTime && !bSprinting;
}

void ABWCharacter::CueReload()
{
	// Sound cues line up with the hand animation.
	static constexpr float Cues[] = { 0.30f, 0.65f, 0.82f };
	if (!bReloading || !Assets || ReloadSoundStep >= 3 || GetReloadAlpha() < Cues[ReloadSoundStep]) { return; }
	USoundWave* Sound = ReloadSoundStep == 0 ? Assets->MagOut : ReloadSoundStep == 1 ? Assets->MagIn : Assets->BoltCatch;
	if (ReloadSoundStep < 2 || bReloadWasEmpty) { Assets->PlayAt(this, Sound, GetEyeLocation() - FVector(0.f, 0.f, 25.f), IsMine() ? 0.8f : 0.5f); }
	++ReloadSoundStep;
}

void ABWCharacter::UpdateWeapon(float DeltaSeconds)
{
	const FBWWeaponSpec& Spec = GetSpec();
	const float Now = GetWorld()->GetTimeSeconds();
	Bloom = FMath::FInterpTo(Bloom, 0.f, DeltaSeconds, 6.f);
	if (Spec.bBlade)
	{
		if (bTrigger) { PressMelee(); }
		return;
	}

	if (bReloading)
	{
		CueReload();
		if (Now >= ReloadEndTime)
		{
			bReloading = false;
			int32& Mag = Ammo[(int32)Weapon];
			int32& Spare = Reserve[(int32)Weapon];
			const int32 Wanted = Spec.MagazineSize - Mag;
			const int32 Taken = HasInfiniteReserve() ? Wanted : FMath::Min(Wanted, Spare);
			Mag += Taken;
			if (!HasInfiniteReserve()) { Spare -= Taken; }
			if (bTrigger) { bTriggerConsumed = !Spec.bAutomatic; }
		}
		return;
	}

	if (!bTrigger) { return; }
	if (GetAmmo() <= 0)
	{
		if (!bTriggerConsumed)
		{
			bTriggerConsumed = true;
			if (bBare)
			{
				PressMelee();
				return;
			}
			if (Assets) { Assets->PlayAt(this, Assets->DryFire, GetEyeLocation(), 0.5f); }
			StartReload();
		}
		return;
	}
	if (!Spec.bAutomatic && bTriggerConsumed) { return; }

	// Catch up when the frame rate dips below the fire rate, so slow frames don't slow the gun.
	int32 Shots = 0;
	while (CanFire() && GetAmmo() > 0 && Shots < 3)
	{
		FireShot();
		++Shots;
		NextShotTime = FMath::Max(NextShotTime, Now - 0.1f) + Spec.SecondsPerShot();
		if (!Spec.bAutomatic)
		{
			bTriggerConsumed = true;
			break;
		}
	}
	if (Shots > 0 && GetAmmo() <= 0) { StartReload(); }
}

void ABWCharacter::StartReload()
{
	const FBWWeaponSpec& Spec = GetSpec();
	if (!bAlive || IsBare() || IsUsing() || IsDropping() || IsRiding() || bReloading || IsThrowing() || IsMeleeing() || IsEquipping() || GetAmmo() >= Spec.MagazineSize || (GetReserve() <= 0 && !HasInfiniteReserve())) { return; }
	bReloading = true;
	CycleStart = -100.f;
	bReloadWasEmpty = GetAmmo() <= 0;
	ReloadSoundStep = 0;
	ReloadStartTime = GetWorld()->GetTimeSeconds();
	const float Duration = bReloadWasEmpty ? Spec.ReloadEmptyTime : Spec.ReloadTime;
	ReloadEndTime = ReloadStartTime + Duration;
	if (UBWSoldierAnim* Anim = GetSoldierAnim()) { Anim->PlayReload(Duration); }
	OnReloadStarted(bReloadWasEmpty);
}

void ABWCharacter::FireShot()
{
	const FBWWeaponSpec& Spec = GetSpec();
	UWorld* World = GetWorld();
	--Ammo[(int32)Weapon];
	LastShotTime = World->GetTimeSeconds();

	FVector Origin;
	FRotator Rotation;
	GetShotView(Origin, Rotation);
	if (Spec.RocketSpeed > 0.f)
	{
		FireRocket(Origin, FMath::VRandCone(Rotation.Vector(), FMath::DegreesToRadians(GetSpread())));
		Bloom = FMath::Min(Bloom + Spec.SpreadPerShot, 4.f);
		OnShotFired();
		return;
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BWShot), true, this);	// true: test real triangles, so shots pass under trailers and between pallets
	if (Quad) { Params.AddIgnoredActor(Quad); }		// over the side of it, not through it
	ABWEffects* Effects = ABWEffects::Get(this);
	FVector ImpactPoint = Origin + Rotation.Vector() * 20000.f;

	// Pellets that land on the same person count as one hit.
	struct FWound
	{
		ABWCharacter* Victim = nullptr;
		float Damage = 0.f;
		EBWHitZone Zone = EBWHitZone::Limb;
		FHitResult Hit;
		FVector Direction = FVector::ForwardVector;
	};
	TArray<FWound, TInlineAllocator<4>> Wounds;
	float PlateDamage = 0.f;
	TArray<FVector_NetQuantize> Ends;		// where the first few pellets went, for the other PCs

	for (int32 Pellet = 0; Pellet < Spec.Pellets; ++Pellet)
	{
		const FVector Direction = FMath::VRandCone(Rotation.Vector(), FMath::DegreesToRadians(GetSpread()));
		const FVector End = Origin + Direction * 20000.f;
		FHitResult Hit;
		if (!World->LineTraceSingleByChannel(Hit, Origin, End, ECC_BWBullet, Params))
		{
			if (Pellet < 4) { Ends.Add(End); }
			if (Pellet == 0) { ImpactPoint = End; }
			else if (Pellet < 4 && Effects) { Effects->Tracer(GetMuzzleTransform().GetLocation(), End); }
			continue;
		}
		if (Pellet < 4) { Ends.Add(Hit.ImpactPoint); }
		if (Pellet == 0) { ImpactPoint = Hit.ImpactPoint; }
		else if (Pellet < 4 && Effects) { Effects->Tracer(GetMuzzleTransform().GetLocation(), Hit.ImpactPoint); }
		if (ABWCharacter* Victim = Cast<ABWCharacter>(Hit.GetActor()))
		{
			const EBWHitZone Zone = Hit.BoneName.IsNone()
				? (Hit.ImpactPoint.Z > Victim->GetEyeLocation().Z - 16.f ? EBWHitZone::Head : EBWHitZone::Torso)
				: ZoneForBone(Hit.BoneName);
			float Damage = Spec.DamageAt(FVector::Dist(Origin, Hit.ImpactPoint)) * DamageScale;
			Damage *= Zone == EBWHitZone::Head ? Spec.HeadMultiplier : Zone == EBWHitZone::Limb ? Spec.LimbMultiplier : 1.f;
			if (Victim->IsEnemyOf(this))		// rounds stop on a team mate without hurting them
			{
				if (Effects) { Effects->Impact(Hit, Direction, EBWSurface::Flesh); }
				FWound* Known = Wounds.FindByPredicate([Victim](const FWound& W) { return W.Victim == Victim; });
				FWound& Wound = Known ? *Known : Wounds.AddDefaulted_GetRef();
				Wound.Damage += Damage;
				if (!Known || Zone < Wound.Zone)		// the zones run from worst to least
				{
					Wound.Zone = Zone;
					Wound.Hit = Hit;
					Wound.Direction = Direction;
				}
				Wound.Victim = Victim;
			}
		}
		else
		{
			const EBWSurface Surface = SurfaceOf(Hit);
			if (ABWGrenade* Device = Cast<ABWGrenade>(Hit.GetActor()); Device && !Device->IsGhost()) { Scorch(Device, 1.f); }
			if (ABWDrone* Drone = Cast<ABWDrone>(Hit.GetActor())) { Scorch(Drone, Spec.DamageAt(FVector::Dist(Origin, Hit.ImpactPoint))); }
			if (ABWTarget* Plate = Cast<ABWTarget>(Hit.GetActor()))
			{
				bool bHead = false;
				bool bDown = false;
				const float Range = (float)FVector::Dist(Origin, Hit.ImpactPoint);
				const float Did = Plate->Hit(Spec.DamageAt(Range), Spec.HeadMultiplier, Hit.ImpactPoint, bHead, bDown);
				PlateDamage += Did;
				if (HasAuthority()) { Plate->Take(Did, this); }
				else { ServerPlate(Plate, Did); }
				OnPlateHit(PlateDamage, Range, bHead, bDown);
			}
			if (ABWExplosive* Tank = Cast<ABWExplosive>(Hit.GetActor())) { Scorch(Tank, Spec.DamageAt(FVector::Dist(Origin, Hit.ImpactPoint)) * 0.75f); }
			if (Effects) { Effects->Impact(Hit, Direction, Surface); }
			if (Assets && Pellet % 3 == 0) { Assets->PlayAt(this, Assets->RandomOf(Surface == EBWSurface::Metal ? Assets->ImpactMetal : Assets->ImpactConcrete), Hit.ImpactPoint, 0.55f); }
		}
	}

	for (const FWound& Wound : Wounds)
	{
		if (Assets) { Assets->PlayAt(this, Assets->RandomOf(Assets->ImpactFlesh), Wound.Hit.ImpactPoint, 0.7f); }
		Strike(Wound.Victim, Wound.Damage, Wound.Zone, Wound.Hit, Wound.Direction, EBWCause::Bullet);
	}

	if (Effects) { Effects->Tracer(GetMuzzleTransform().GetLocation(), ImpactPoint); }
	ShowMuzzle();
	Bloom = FMath::Min(Bloom + Spec.SpreadPerShot, 4.f);
	if (ABWGameMode* Mode = World->GetAuthGameMode<ABWGameMode>())
	{
		Mode->ReportNoise(this, GetActorLocation(), Spec.NoiseRadius);
		Mode->ReportBulletPath(this, Origin, ImpactPoint);
	}
	ABWReplay::Note(this, Weapon, Ends);
	if (!HasAuthority()) { ServerShot(Weapon, Ends); }
	else if (GetNetMode() != NM_Standalone) { MulticastShot(Weapon, Ends); }
	OnShotFired();
}

void ABWCharacter::ShowMuzzle()
{
	const FBWWeaponSpec& Spec = GetSpec();
	const FTransform Muzzle = GetMuzzleTransform();
	if (ABWEffects* Effects = ABWEffects::Get(this))
	{
		Effects->MuzzleFlash(Muzzle, IsMine() ? 0.75f : 1.1f, Spec.bSuppressed);
		if (Spec.CycleTime <= 0.f && Spec.RocketSpeed <= 0.f && Spec.Action != EBWAction::Drum) { Effects->EjectCasing(GetEjectTransform(), GetVelocity()); }		// a bolt action throws its case when the bolt comes back
	}
	if (Assets)
	{
		const FBWWeaponAssets& W = Assets->Weapon(Weapon);
		if (IsMine()) { Assets->Play2D(this, Assets->RandomOf(W.Fire), 0.85f, FMath::FRandRange(0.97f, 1.03f)); }
		else
		{
			const APlayerController* Listener = GetWorld()->GetFirstPlayerController();
			const float Distance = Listener && Listener->PlayerCameraManager ? FVector::Dist(Listener->PlayerCameraManager->GetCameraLocation(), Muzzle.GetLocation()) : 0.f;
			const bool bFar = Distance > 2600.f && W.FireDistant;
			Assets->PlayAt(this, bFar ? W.FireDistant.Get() : Assets->RandomOf(W.Fire), Muzzle.GetLocation(), 0.9f, 1.f, true);
		}
	}
	if (Spec.CycleTime > 0.f && GetAmmo() > 0)
	{
		CycleStart = Clock() + 0.14f;
		CycleSoundStep = 0;
	}
	if (UBWSoldierAnim* Anim = GetSoldierAnim()) { Anim->AddKick(1.f); }
}

// ---------------------------------------------------------------- bolts and slides

float ABWCharacter::GetCycleAlpha() const
{
	const float Length = GetSpec().CycleTime;
	const float Since = Clock() - CycleStart;
	return Length > 0.f && Since >= 0.f && Since < Length ? Since / Length : -1.f;
}

FTransform ABWCharacter::GetActionPose() const
{
	const FBWWeaponSpec& Spec = GetSpec();
	FTransform Pose(Spec.ActionAt);
	if (Spec.Action == EBWAction::Slide)
	{
		const float Since = SecondsSinceShot();
		float Back = Since < 0.03f ? Since / 0.03f : FMath::Clamp(1.f - (Since - 0.03f) / 0.06f, 0.f, 1.f);
		if (GetAmmo() <= 0 && Since >= 0.03f && (!bReloading || GetReloadAlpha() < 0.82f)) { Back = 1.f; }
		Pose.AddToTranslation(FVector(-4.1f * Back, 0.f, 0.f));
	}
	else if (Spec.Action == EBWAction::Drum)
	{
		// Five parts of a turn are behind it and one is happening now. It empties and fills while the hand is on it.
		const float Turned = FMath::Clamp(SecondsSinceShot() / 0.09f, 0.f, 1.f);
		const float Gone = (float)(Spec.MagazineSize - GetAmmo()) - 1.f + Turned;
		Pose.SetRotation(FQuat(FVector::ForwardVector, FMath::DegreesToRadians(-60.f * FMath::Max(0.f, Gone))));
		if (bReloading)
		{
			// Swung out to the left on its arm while it is filled.
			const float T = GetReloadAlpha();
			const float Out = FMath::SmoothStep(0.10f, 0.24f, T) * (1.f - FMath::SmoothStep(0.70f, 0.82f, T));
			Pose.AddToTranslation(FVector(0.f, -3.6f, -1.4f) * Out);
		}
	}
	else if (Spec.Action == EBWAction::Bolt)
	{
		float T = GetCycleAlpha();
		if (bReloading && bReloadWasEmpty) { T = FMath::GetMappedRangeValueClamped(FVector2D(0.70f, 0.97f), FVector2D(0.f, 1.f), GetReloadAlpha()); }
		if (T >= 0.f)
		{
			auto Ease = [T](float A, float B) { const float X = FMath::Clamp((T - A) / (B - A), 0.f, 1.f); return X * X * (3.f - 2.f * X); };
			const float Lift = Ease(0.16f, 0.30f) * (1.f - Ease(0.74f, 0.88f));
			const float Back = Ease(0.30f, 0.48f) * (1.f - Ease(0.55f, 0.74f));
			Pose.SetRotation(FQuat(FVector::ForwardVector, FMath::DegreesToRadians(58.f * Lift)));
			Pose.AddToTranslation(FVector(-8.6f * Back, 0.f, 0.f));
		}
	}
	return Pose;
}

void ABWCharacter::UpdateAction()
{
	const FBWWeaponSpec& Spec = GetSpec();
	MagMesh->SetRelativeScale3D(FVector(ShowsMagazine() ? 1.f : 0.001f));
	if (Spec.Action == EBWAction::None) { return; }
	ActionMesh->SetRelativeTransform(GetActionPose());
	const float Alpha = GetCycleAlpha();
	if (Alpha >= 0.f && CycleSoundStep < 2 && Alpha >= (CycleSoundStep == 0 ? 0.26f : 0.62f))
	{
		if (Assets) { Assets->PlayAt(this, CycleSoundStep == 0 ? Assets->BoltBack : Assets->BoltForward, GetEyeLocation() - FVector(0.f, 0.f, 20.f), IsMine() ? 0.85f : 0.5f); }
		if (CycleSoundStep == 0)
		{
			if (ABWEffects* Effects = ABWEffects::Get(this)) { Effects->EjectCasing(GetEjectTransform(), GetVelocity()); }
		}
		++CycleSoundStep;
	}
}

// ---------------------------------------------------------------- equipment

void ABWCharacter::SetGear(EBWGear Lethal, EBWGear Tactical, bool bRefill)
{
	const EBWGear Wanted[BWSlot::Count] = { Lethal, Tactical };
	for (int32 Slot = 0; Slot < BWSlot::Count; ++Slot)
	{
		if (IsThrowing() && HandSlot == Slot && !bRefill) { continue; }		// not while it is in your hand
		const int32 Full = FBWData::Gear(Wanted[Slot]).Carried;
		GearLeft[Slot] = bRefill ? Full : FMath::Min(GearLeft[Slot], Full);
		Gear[Slot] = Wanted[Slot];
	}
}

void ABWCharacter::DressHand()
{
	if (Assets) { HandGrenade->SetStaticMesh(Assets->GearMesh(GetGearInHand())); }
}

void ABWCharacter::PressGear(int32 Slot)
{
	if (!bAlive || IsBusy() || IsRiding() || IsClimbing() || IsMeleeing() || IsThrowing() || GearLeft[Slot] <= 0 || IsEquipping()) { return; }
	const ABWGameState* Mode = ABWGameState::Get(this);
	if (!Mode || !Mode->IsPlaying()) { return; }
	const FBWGearSpec& Spec = FBWData::Gear(Gear[Slot]);
	if (Spec.Style == EBWGearStyle::Self && Health >= MaxHealth && IsStimmed()) { return; }
	HandSlot = Slot;
	bReloading = false;
	CycleStart = -100.f;
	bSprinting = false;
	if (UBWSoldierAnim* Anim = GetSoldierAnim()) { Anim->StopReload(); }
	ThrowStart = Clock();
	TossStart = -1.f;
	ThrowPhase = 0.f;
	bGrenadeHeld = true;
	bThrown = false;
	PlannedThrow = FVector::ZeroVector;
	DressHand();
	HandGrenade->SetVisibility(true);
	const bool bPin = Spec.Style == EBWGearStyle::Timed;
	if (Assets && bPin) { Assets->PlayAt(this, Assets->GrenadePin, GetEyeLocation(), IsMine() ? 0.8f : 0.45f); }
	OnThrowStarted();
}

void ABWCharacter::ReleaseGear(int32 Slot)
{
	if (HandSlot == Slot) { bGrenadeHeld = false; }
}

void ABWCharacter::ThrowGear(int32 Slot, const FVector& Velocity)
{
	PressGear(Slot);
	if (!IsThrowing() || HandSlot != Slot) { return; }
	PlannedThrow = Velocity;
	bGrenadeHeld = false;
}

void ABWCharacter::UseStim()
{
	bThrown = true;
	--GearLeft[HandSlot];
	StimUntil = Clock() + 5.f;
	if (Assets) { Assets->PlayAt(this, Assets->Stim, GetEyeLocation(), IsMine() ? 0.9f : 0.5f); }
	if (!HasAuthority()) { ServerStim(); }
	OnStimmed();
}

void ABWCharacter::ServerStim_Implementation()
{
	StimUntil = Clock() + 5.f;
}

float ABWCharacter::FindThrowPhase() const
{
	const float Now = Clock();
	if (FBWData::Gear(GetGearInHand()).Style == EBWGearStyle::Self)
	{
		// Up, a push, and away again.
		const float T = (Now - ThrowStart) / JabTime;
		const float Up = FMath::SmoothStep(0.f, 0.42f, T) * (1.f - FMath::SmoothStep(0.68f, 1.f, T));
		const float Push = FMath::Exp(-FMath::Square((T - 0.5f) / 0.07f)) * 0.12f;
		return FMath::Clamp(HoldPhase * (Up - Push), 0.f, HoldPhase);
	}
	if (TossStart < 0.f) { return HoldPhase * FMath::Clamp((Now - ThrowStart) / PinTime, 0.f, 1.f); }
	return HoldPhase + (1.f - HoldPhase) * (Now - TossStart) / TossTime;
}

void ABWCharacter::MimeThrow()
{
	if (!IsThrowing()) { return; }
	ThrowPhase = FMath::Min(FindThrowPhase(), 1.f);
	if (FBWData::Gear(GetGearInHand()).Style == EBWGearStyle::Self)
	{
		if (!bThrown && Clock() - ThrowStart >= JabTime * 0.5f)
		{
			bThrown = true;
			if (Assets) { Assets->PlayAt(this, Assets->Stim, GetEyeLocation(), 0.5f); }
		}
	}
	else if (TossStart >= 0.f && ThrowPhase >= TossPhase)
	{
		bThrown = true;
		HandGrenade->SetVisibility(false);
	}
}

void ABWCharacter::UpdateThrow()
{
	if (!IsThrowing()) { return; }
	const float Now = Clock();
	const FBWGearSpec& Spec = FBWData::Gear(GetGearInHand());
	if (Spec.Style == EBWGearStyle::Self)
	{
		const float T = (Now - ThrowStart) / JabTime;
		if (!bThrown && T >= 0.5f) { UseStim(); }
		ThrowPhase = FindThrowPhase();
		if (T >= 1.f) { EndThrow(); }
		return;
	}
	if (TossStart < 0.f)
	{
		ThrowPhase = FindThrowPhase();
		if (!bGrenadeHeld && Now - ThrowStart >= PinTime)
		{
			TossStart = Now;
			if (Assets) { Assets->PlayAt(this, Assets->GrenadeThrow, GetEyeLocation(), 0.5f); }
		}
		else if (Spec.bCook && GetCookTime() >= Spec.Fuse)
		{
			LetGo();		// it goes off in your hand
			EndThrow();
			return;
		}
	}
	if (TossStart >= 0.f)
	{
		ThrowPhase = FindThrowPhase();
		if (!bThrown && ThrowPhase >= TossPhase) { LetGo(); }
		if (ThrowPhase >= 1.f) { EndThrow(); }
	}
}

void ABWCharacter::LetGo()
{
	const EBWGear Kind = GetGearInHand();
	const FBWGearSpec& Spec = FBWData::Gear(Kind);
	const float Cooked = GetCookTime();
	bThrown = true;
	--GearLeft[HandSlot];
	HandGrenade->SetVisibility(false);
	FVector Eye;
	FRotator View;
	GetShotView(Eye, View);
	const FVector Forward = View.Vector();
	FVector Velocity = PlannedThrow;
	if (Velocity.IsZero())
	{
		Velocity = Forward * Spec.ThrowSpeed + FVector(0.f, 0.f, Spec.Lift) + GetVelocity() * 0.6f;
		if (TossStart < 0.f) { Velocity = FVector::ZeroVector; }
	}
	// Start as far in front as there is room for, so it can't begin inside a wall.
	const FVector Wanted = Eye + Forward * 45.f - FRotationMatrix(View).GetUnitAxis(EAxis::Y) * 12.f;
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BWThrow), false, this);
	const bool bBlocked = GetWorld()->SweepSingleByObjectType(Hit, Eye, Wanted, FQuat::Identity, FCollisionObjectQueryParams(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_WorldDynamic)), FCollisionShape::MakeSphere(ABWGrenade::Radius + 1.f), Params);
	const FVector From = bBlocked ? FVector(Hit.Location) : Wanted;
	// Numbered from 1. One that the host drops for a guest who has been shot is number 0, because they never let go of it themselves.
	if (!IsPuppet()) { Throws = Throws == 255 ? 1 : Throws + 1; }
	const uint8 Token = IsPuppet() ? 0 : Throws;
	if (ABWGrenade* Live = GetWorld()->SpawnActor<ABWGrenade>(From, View)) { Live->Launch(this, Kind, Velocity, Spec.Fuse - Cooked, Token); }
	if (!HasAuthority()) { ServerThrow(Kind, From, View, Velocity, Spec.Fuse - Cooked, Token); }		// ours is only for show
}

void ABWCharacter::ServerThrow_Implementation(EBWGear Kind, FVector_NetQuantize10 From, FRotator Turn, FVector_NetQuantize Velocity, float Fuse, uint8 Token)
{
	// Dead by the time we hear of it? It still counts, unless it has already dropped at their feet.
	if (Kind >= EBWGear::Count || (!bAlive && bThrown)) { return; }
	bThrown = true;
	HandGrenade->SetVisibility(false);
	const FBWGearSpec& Spec = FBWData::Gear(Kind);
	if (ABWGrenade* Live = GetWorld()->SpawnActor<ABWGrenade>(From, Turn)) { Live->Launch(this, Kind, Velocity.GetClampedToMaxSize(Spec.ThrowSpeed * 2.0), FMath::Clamp(Fuse, 0.02f, Spec.Fuse), Token); }
}

void ABWCharacter::EndThrow()
{
	if (!IsThrowing()) { return; }
	// Shot with the pin already out: it drops at your feet, still burning.
	if (HasAuthority() && !bAlive && !bThrown && FBWData::Gear(GetGearInHand()).bCook && Clock() - ThrowStart > PinTime)
	{
		TossStart = -1.f;
		PlannedThrow = FVector(0.f, 0.f, 60.f);
		LetGo();
	}
	ThrowStart = -1.f;
	TossStart = -1.f;
	ThrowPhase = 0.f;
	bGrenadeHeld = false;
	HandGrenade->SetVisibility(false);
	if (bTrigger) { bTriggerConsumed = !GetSpec().bAutomatic; }
	OnThrowEnded();
}

void ABWCharacter::Blind(float Seconds, ABWCharacter* By)
{
	const float Now = Clock();
	if (!bAlive || Now + Seconds < BlindUntil) { return; }
	BlindFrom = Now;
	BlindUntil = Now + Seconds;
	if (HasAuthority() && IsPuppet()) { ClientDaze(false, Seconds); }
	else { OnBlinded(Seconds); }
	if (ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>()) { Mode->ReportDazed(this, By); }
}

void ABWCharacter::Stun(float Seconds, ABWCharacter* By)
{
	const float Now = Clock();
	if (!bAlive || Now + Seconds < StunUntil) { return; }
	StunFrom = Now;
	StunUntil = Now + Seconds;
	if (HasAuthority() && IsPuppet()) { ClientDaze(true, Seconds); }
	else { OnStunned(Seconds); }
	if (ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>()) { Mode->ReportDazed(this, By); }
}

void ABWCharacter::ClientDaze_Implementation(bool bStun, float Seconds)
{
	if (bStun) { Stun(Seconds, nullptr); }
	else { Blind(Seconds, nullptr); }
}

float ABWCharacter::GetBlindness() const
{
	const float Length = BlindUntil - BlindFrom;
	return Length > 0.f ? FMath::Clamp((BlindUntil - Clock()) / Length * 1.9f, 0.f, 1.f) : 0.f;
}

float ABWCharacter::GetStun() const
{
	return FMath::Clamp((StunUntil - Clock()) / 0.9f, 0.f, 1.f);
}

// ---------------------------------------------------------------- damage

EBWHitZone ABWCharacter::ZoneForBone(FName Bone)
{
	const FString Name = Bone.ToString();
	if (Name == TEXT("head") || Name == TEXT("neck")) { return EBWHitZone::Head; }
	if (Name == TEXT("pelvis") || Name.StartsWith(TEXT("spine")) || Name.StartsWith(TEXT("clavicle"))) { return EBWHitZone::Torso; }
	return EBWHitZone::Limb;
}

void ABWCharacter::ReceiveHit(float Damage, EBWHitZone Zone, ABWCharacter* Shooter, const FHitResult& Hit, const FVector& Direction, EBWCause Cause)
{
	if (!bAlive || IsProtected() || Damage <= 0.f || (Shooter && Shooter != this && !IsEnemyOf(Shooter))) { return; }
	const ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>();
	if (Mode && !Mode->IsPlaying()) { return; }

	float Hurts = Damage / FMath::Max(0.1f, Toughness);
	if (Armour > 0.f)
	{
		const float Stopped = FMath::Min(Armour, Hurts);
		Armour -= Stopped;
		Hurts -= Stopped;
		if (Assets) { Assets->PlayAt(this, Assets->RandomOf(Assets->ImpactMetal), GetChestLocation(), 0.35f, Armour > 0.f ? 1.25f : 0.7f); }
	}
	Health -= Hurts;
	LastHurtTime = GetWorld()->GetTimeSeconds();
	LastAttacker = Shooter;
	if (UBWSoldierAnim* Anim = GetSoldierAnim())
	{
		const float Side = Direction.Dot(GetActorRightVector());
		Anim->AddFlinch(FVector2D(FMath::FRandRange(-4.f, 9.f), Side * 14.f));
	}

	const bool bKilled = Health <= 0.f;
	const FVector From = Shooter ? Shooter->GetActorLocation() : GetActorLocation() - Direction * 100.f;
	if (IsPuppet()) { ClientHurt(Damage, From); }
	else { OnHealthChanged(-Damage, From); }
	if (ABWGameMode* MutableMode = GetWorld()->GetAuthGameMode<ABWGameMode>()) { MutableMode->ReportHit(Shooter, this, bKilled, Zone == EBWHitZone::Head); }
	if (bKilled && Mode && Mode->GoesDown(this)) { GoDown(Shooter); }
	else if (bKilled) { Die(Shooter, Hit, Direction, Zone == EBWHitZone::Head, Cause); }
}

void ABWCharacter::Perish(EBWCause Cause)
{
	const ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>();
	if (!bAlive || !Mode || !Mode->IsPlaying()) { return; }
	// Whoever put you in this state gets the credit, if it was only a moment ago.
	ABWCharacter* Blame = Clock() - LastHurtTime < 5.f && LastAttacker.IsValid() && LastAttacker.Get() != this ? LastAttacker.Get() : nullptr;
	Die(Blame, FHitResult(), FVector::DownVector, false, Cause);
}

void ABWCharacter::Die(ABWCharacter* Killer, const FHitResult& Hit, const FVector& Direction, bool bHeadshot, EBWCause Cause)
{
	bAlive = false;
	Health = 0.f;
	Death.bDead = true;
	Death.Cause = Cause;
	Death.Bone = Hit.BoneName;
	Death.Way = Direction;
	Collapse(Hit.BoneName, Direction, Cause);
	OnDied(Killer);
	SetLifeSpan(12.f);
	ForceNetUpdate();
	if (ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>()) { Mode->ReportKill(Killer, this, bHeadshot, Cause); }
}

void ABWCharacter::Collapse(FName HitBone, const FVector& Direction, EBWCause Cause)
{
	BW_TIME(Collapse);
	bTrigger = false;
	bSprinting = false;
	bReloading = false;
	ClimbStart = -1.f;
	StopSlide();
	const FVector Carry = GetVelocity();
	SetDrop(EBWDrop::None);
	if (Quad) { Quad->Alight(this); }
	EndThrow();

	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();

	USkeletalMeshComponent* Body = GetMesh();
	if (Body->GetPhysicsAsset())
	{
		Body->SetCollisionProfileName(TEXT("Ragdoll"));
		Body->SetCollisionResponseToChannel(ECC_BWBullet, ECR_Ignore);
		Body->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		Body->SetAllBodiesSimulatePhysics(true);
		Body->SetSimulatePhysics(true);
		Body->WakeAllRigidBodies();
		Body->SetAllPhysicsLinearVelocity(Carry);
		const FName Bone = HitBone.IsNone() ? FName(TEXT("spine_02")) : HitBone;
		if (Cause == EBWCause::Quad)
		{
			// Thrown by the bike: the whole body goes, then tumbles.
			Body->SetAllPhysicsLinearVelocity(Direction * 780.f);
			Body->AddImpulse(Direction * 420.f, TEXT("pelvis"), true);
		}
		else if (Cause == EBWCause::Grenade || Cause == EBWCause::Vehicle || Cause == EBWCause::Semtex || Cause == EBWCause::Mine || Cause == EBWCause::Rocket || Cause == EBWCause::Bomb)
		{
			Body->SetAllPhysicsLinearVelocity(Direction * 620.f + Carry * 0.5f);
			Body->AddImpulse(Direction * 380.f, TEXT("spine_02"), true);
			Body->AddImpulse(FMath::VRand() * 300.f, TEXT("calf_l"), true);
		}
		else { Body->AddImpulse(Direction * 260.f, Bone, true); }
	}
	else { Body->SetVisibility(false, true); }
}
