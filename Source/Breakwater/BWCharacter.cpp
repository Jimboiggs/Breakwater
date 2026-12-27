#include "BWCharacter.h"
#include "BWAssets.h"
#include "BWGameMode.h"
#include "BWQuad.h"
#include "BWSoldierAnim.h"
#include "Breakwater.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "PhysicsEngine/PhysicsAsset.h"

static constexpr float StandingHalfHeight = 90.f;
static constexpr float SpawnProtection = 1.2f;
static constexpr float EquipTime = 0.45f;

ABWCharacter::ABWCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = true;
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
	EquipWeapon(Weapon, true);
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
	Super::Tick(DeltaSeconds);
	if (!bAlive) { return; }

	if (!IsRiding())
	{
		UpdateMovement(DeltaSeconds);
		UpdateWeapon(DeltaSeconds);
		UpdateFootsteps(DeltaSeconds);
	}

	if (Health < MaxHealth && GetWorld()->GetTimeSeconds() - LastHurtTime > RegenDelay)
	{
		Health = FMath::Min(MaxHealth, Health + RegenRate * DeltaSeconds);
	}
}

// ---------------------------------------------------------------- riding

FVector ABWCharacter::GetVelocity() const
{
	return Quad ? Quad->GetVelocity() : Super::GetVelocity();
}

void ABWCharacter::EnterQuad(ABWQuad* InQuad)
{
	StopSlide();
	UnCrouch();
	SetTrigger(false);
	bWantsAim = false;
	bSprinting = false;
	bReloading = false;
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
	if (Quad) { RemoveTickPrerequisiteActor(Quad); }
	Quad = nullptr;
	if (!bAlive) { return; }
	bUseControllerRotationYaw = true;
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	GetCharacterMovement()->SetMovementMode(MOVE_Falling);
	GetCharacterMovement()->Velocity = Carry * 0.55f;
	EquipEndTime = GetWorld()->GetTimeSeconds() + EquipTime;		// the gun comes back off your shoulder
}

// ---------------------------------------------------------------- movement

void ABWCharacter::UpdateMovement(float DeltaSeconds)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	const float Now = GetWorld()->GetTimeSeconds();
	const FVector Facing = GetActorForwardVector();
	const FVector Velocity2D = FVector(Move->Velocity.X, Move->Velocity.Y, 0.f);

	if (bSliding)
	{
		if (Now >= SlideEndTime || Velocity2D.Size() < 260.f || !Move->IsMovingOnGround()) { StopSlide(); }
	}

	// Sprinting needs forward movement, and shooting, aiming or reloading cancels it.
	const bool bMovingForward = Move->GetCurrentAcceleration().GetSafeNormal2D().Dot(Facing) > 0.5f;
	const bool bCanSprint = bWantsSprint && bMovingForward && !bSliding && !bTrigger && !bWantsAim && !IsCrouched() && Move->IsMovingOnGround();
	if (bSprinting && !bCanSprint) { SprintEndTime = Now; }
	bSprinting = bCanSprint;

	const float Scale = GetSpec().MoveSpeedScale;
	Move->MaxWalkSpeed = (bSprinting ? SprintSpeed : IsAiming() ? AimSpeed : WalkSpeed) * Scale;
	Move->MaxWalkSpeedCrouched = (IsAiming() ? CrouchSpeed * 0.75f : CrouchSpeed) * Scale;
}

void ABWCharacter::PressCrouch()
{
	if (!bAlive || IsRiding()) { return; }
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
	if (!bAlive || IsRiding()) { return; }
	if (bSliding) { StopSlide(); }
	if (IsCrouched())
	{
		UnCrouch();
		return;
	}
	Jump();
}

void ABWCharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	const float Speed = FMath::Abs(GetCharacterMovement()->Velocity.Z);
	if (Assets) { Assets->PlayAt(this, Assets->Land, Hit.ImpactPoint, FMath::GetMappedRangeValueClamped(FVector2D(200.f, 900.f), FVector2D(0.25f, 0.9f), Speed)); }
}

void ABWCharacter::UpdateFootsteps(float DeltaSeconds)
{
	const UCharacterMovementComponent* Move = GetCharacterMovement();
	if (!Move->IsMovingOnGround() || bSliding || !Assets) { return; }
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
		const bool bOwn = IsPlayerControlled();
		Assets->PlayAt(this, Assets->RandomOf(Assets->Footsteps), GetActorLocation() - FVector(0.f, 0.f, 80.f), bOwn ? Volume * 0.45f : Volume);
		if (ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>()) { Mode->ReportNoise(this, GetActorLocation(), bSprinting ? 1100.f : IsCrouched() ? 0.f : 600.f); }
	}
}

// ---------------------------------------------------------------- the gun

void ABWCharacter::EquipWeapon(EBWWeapon InWeapon, bool bInstant)
{
	Weapon = InWeapon;
	bReloading = false;
	bTriggerConsumed = bTrigger;
	Bloom = 0.f;
	EquipEndTime = GetWorld()->GetTimeSeconds() + (bInstant ? 0.f : EquipTime);
	if (Assets)
	{
		const FBWWeaponAssets& W = Assets->Weapon(Weapon);
		GunMesh->SetStaticMesh(W.Body);
		MagMesh->SetStaticMesh(W.Magazine);
	}
	if (UBWSoldierAnim* Anim = GetSoldierAnim())
	{
		Anim->SetWeapon(Weapon);
		Anim->StopReload();
	}
	OnWeaponChanged();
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
	const float Moving = FMath::Clamp(Speed / WalkSpeed, 0.f, 1.3f);
	if (IsAiming()) { return Spec.AimSpread + Moving * 0.12f; }
	float Spread = Spec.HipSpread + Spec.MoveSpread * Moving + Bloom;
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
	return bAlive && !IsRiding() && !bReloading && !IsEquipping() && Now >= NextShotTime && Now >= SprintEndTime + GetSpec().SprintToFireTime && !bSprinting;
}

void ABWCharacter::UpdateWeapon(float DeltaSeconds)
{
	const FBWWeaponSpec& Spec = GetSpec();
	const float Now = GetWorld()->GetTimeSeconds();
	Bloom = FMath::FInterpTo(Bloom, 0.f, DeltaSeconds, 6.f);

	if (bReloading)
	{
		const float Alpha = GetReloadAlpha();
		// Sound cues line up with the hand animation.
		static constexpr float Cues[] = { 0.30f, 0.65f, 0.82f };
		if (Assets && ReloadSoundStep < 3 && Alpha >= Cues[ReloadSoundStep])
		{
			USoundWave* Sound = ReloadSoundStep == 0 ? Assets->MagOut : ReloadSoundStep == 1 ? Assets->MagIn : Assets->BoltCatch;
			if (ReloadSoundStep < 2 || bReloadWasEmpty) { Assets->PlayAt(this, Sound, GetEyeLocation() - FVector(0.f, 0.f, 25.f), IsPlayerControlled() ? 0.8f : 0.5f); }
			++ReloadSoundStep;
		}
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
	if (!bAlive || IsRiding() || bReloading || IsEquipping() || GetAmmo() >= Spec.MagazineSize || (GetReserve() <= 0 && !HasInfiniteReserve())) { return; }
	bReloading = true;
	bReloadWasEmpty = GetAmmo() <= 0;
	ReloadSoundStep = 0;
	ReloadStartTime = GetWorld()->GetTimeSeconds();
	const float Duration = bReloadWasEmpty ? Spec.ReloadEmptyTime : Spec.ReloadTime;
	ReloadEndTime = ReloadStartTime + Duration;
	if (UBWSoldierAnim* Anim = GetSoldierAnim()) { Anim->PlayReload(Duration); }
	OnReloadStarted(bReloadWasEmpty);
}

static EBWSurface SurfaceOf(const FHitResult& Hit)
{
	// The yard's meshes carry a tag for what they are made of; anything untagged counts as concrete.
	const UPrimitiveComponent* Component = Hit.GetComponent();
	const AActor* Actor = Hit.GetActor();
	const bool bMetal = (Component && Component->ComponentHasTag(TEXT("Metal"))) || (Actor && Actor->ActorHasTag(TEXT("Metal")));
	return bMetal ? EBWSurface::Metal : EBWSurface::Concrete;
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
	const FVector Direction = FMath::VRandCone(Rotation.Vector(), FMath::DegreesToRadians(GetSpread()));
	const FVector End = Origin + Direction * 20000.f;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(BWShot), true, this);	// true: test real triangles, so shots pass under trailers and between pallets
	FHitResult Hit;
	const bool bHit = World->LineTraceSingleByChannel(Hit, Origin, End, ECC_BWBullet, Params);
	const FVector ImpactPoint = bHit ? Hit.ImpactPoint : End;

	ABWEffects* Effects = ABWEffects::Get(this);
	if (bHit)
	{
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
				if (Assets) { Assets->PlayAt(this, Assets->RandomOf(Assets->ImpactFlesh), Hit.ImpactPoint, 0.7f); }
				Victim->ReceiveHit(Damage, Zone, this, Hit, Direction);
			}
		}
		else
		{
			const EBWSurface Surface = SurfaceOf(Hit);
			if (Effects) { Effects->Impact(Hit, Direction, Surface); }
			if (Assets) { Assets->PlayAt(this, Assets->RandomOf(Surface == EBWSurface::Metal ? Assets->ImpactMetal : Assets->ImpactConcrete), Hit.ImpactPoint, 0.55f); }
		}
	}

	const FTransform Muzzle = GetMuzzleTransform();
	if (Effects)
	{
		Effects->MuzzleFlash(Muzzle, IsPlayerControlled() ? 0.75f : 1.1f, Spec.bSuppressed);
		Effects->Tracer(Muzzle.GetLocation(), ImpactPoint);
		Effects->EjectCasing(GetEjectTransform(), GetVelocity());
	}

	if (Assets)
	{
		const FBWWeaponAssets& W = Assets->Weapon(Weapon);
		if (IsPlayerControlled()) { Assets->Play2D(this, Assets->RandomOf(W.Fire), 0.85f, FMath::FRandRange(0.97f, 1.03f)); }
		else
		{
			const APlayerController* Listener = World->GetFirstPlayerController();
			const float Distance = Listener && Listener->PlayerCameraManager ? FVector::Dist(Listener->PlayerCameraManager->GetCameraLocation(), Muzzle.GetLocation()) : 0.f;
			const bool bFar = Distance > 2600.f && W.FireDistant;
			Assets->PlayAt(this, bFar ? W.FireDistant.Get() : Assets->RandomOf(W.Fire), Muzzle.GetLocation(), 0.9f, 1.f, true);
		}
	}

	Bloom = FMath::Min(Bloom + Spec.SpreadPerShot, 4.f);
	if (UBWSoldierAnim* Anim = GetSoldierAnim()) { Anim->AddKick(1.f); }
	if (ABWGameMode* Mode = World->GetAuthGameMode<ABWGameMode>())
	{
		Mode->ReportNoise(this, GetActorLocation(), Spec.bSuppressed ? 1900.f : 5200.f);
		Mode->ReportBulletPath(this, Origin, ImpactPoint);
	}
	OnShotFired();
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
	if (!bAlive || IsProtected() || Damage <= 0.f || (Shooter && !IsEnemyOf(Shooter))) { return; }
	const ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>();
	if (Mode && !Mode->IsPlaying()) { return; }

	Health -= Damage;
	LastHurtTime = GetWorld()->GetTimeSeconds();
	LastAttacker = Shooter;
	if (UBWSoldierAnim* Anim = GetSoldierAnim())
	{
		const float Side = Direction.Dot(GetActorRightVector());
		Anim->AddFlinch(FVector2D(FMath::FRandRange(-4.f, 9.f), Side * 14.f));
	}

	const bool bKilled = Health <= 0.f;
	OnHealthChanged(-Damage, Shooter ? Shooter->GetActorLocation() : GetActorLocation() - Direction * 100.f);
	if (ABWGameMode* MutableMode = GetWorld()->GetAuthGameMode<ABWGameMode>()) { MutableMode->ReportHit(Shooter, this, bKilled, Zone == EBWHitZone::Head); }
	if (bKilled) { Die(Shooter, Hit, Direction, Zone == EBWHitZone::Head, Cause); }
}

void ABWCharacter::Die(ABWCharacter* Killer, const FHitResult& Hit, const FVector& Direction, bool bHeadshot, EBWCause Cause)
{
	bAlive = false;
	Health = 0.f;
	bTrigger = false;
	bSprinting = false;
	StopSlide();
	const FVector Carry = GetVelocity();
	if (Quad) { Quad->Dismount(); }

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
		const FName Bone = Hit.BoneName.IsNone() ? FName(TEXT("spine_02")) : Hit.BoneName;
		if (Cause == EBWCause::Quad)
		{
			// Thrown by the bike: the whole body goes, then tumbles.
			Body->SetAllPhysicsLinearVelocity(Direction * 780.f);
			Body->AddImpulse(Direction * 420.f, TEXT("pelvis"), true);
		}
		else { Body->AddImpulse(Direction * 260.f, Bone, true); }
	}
	else { Body->SetVisibility(false, true); }

	OnDied(Killer);
	SetLifeSpan(12.f);
	if (ABWGameMode* Mode = GetWorld()->GetAuthGameMode<ABWGameMode>()) { Mode->ReportKill(Killer, this, bHeadshot, Cause); }
}
