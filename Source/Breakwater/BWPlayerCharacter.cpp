#include "BWPlayerCharacter.h"
#include "Animation/AnimSequence.h"
#include "BWAssets.h"
#include "BWGameState.h"
#include "BWPlayerController.h"
#include "BWQuad.h"
#include "BWSettings.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundWave.h"

ABWPlayerCharacter::ABWPlayerCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(GetCapsuleComponent());
	Camera->SetRelativeLocation(FVector(0.f, 0.f, BaseEyeHeight));
	Camera->bUsePawnControlRotation = true;
	Camera->SetFieldOfView(90.f);
	Camera->bEnableFirstPersonFieldOfView = true;
	Camera->bEnableFirstPersonScale = true;
	Camera->FirstPersonFieldOfView = 70.f;
	Camera->FirstPersonScale = 0.5f;			// shrinks the gun towards the eye so it never pokes through walls

	Arms = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Arms"));
	Arms->SetupAttachment(Camera);
	Arms->SetOnlyOwnerSee(true);
	Arms->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Arms->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
	Arms->bReceivesDecals = false;
	Arms->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Arms->SetAnimationMode(EAnimationMode::AnimationSingleNode);

	auto MakePart = [this](const TCHAR* Name, const TCHAR* Bone)
	{
		UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Part->SetupAttachment(Arms, Bone);
		Part->SetOnlyOwnerSee(true);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
		Part->bReceivesDecals = false;
		return Part;
	};
	ViewGun = MakePart(TEXT("ViewGun"), TEXT("weapon"));
	ViewMag = MakePart(TEXT("ViewMag"), TEXT("mag"));
	ViewLens = MakePart(TEXT("ViewLens"), TEXT("weapon"));
	ViewAction = MakePart(TEXT("ViewAction"), TEXT("weapon"));
	ViewGrenade = MakePart(TEXT("ViewGrenade"), TEXT("item"));
	ViewGrenade->SetVisibility(false);

	// The full body is hidden from your own eyes but still casts your shadow and shows up in puddles.
	for (UPrimitiveComponent* Part : TArray<UPrimitiveComponent*>{ GetMesh(), GunMesh, MagMesh, ActionMesh, HandGrenade })
	{
		Part->SetOwnerNoSee(true);
		Part->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::WorldSpaceRepresentation;
	}
}

void ABWPlayerCharacter::BeginPlay()
{
	if (const UBWAssets* Content = UBWAssets::Get(this))
	{
		Arms->SetSkeletalMesh(Content->Arms);
		ViewGrenade->SetStaticMesh(Content->GearMesh(EBWGear::Frag));
	}
	Super::BeginPlay();
	EyeHeight = BaseEyeHeight;
	EquipAlpha = 0.f;
}

float ABWPlayerCharacter::GetCurrentFOV() const
{
	const UBWSettings* Settings = UBWSettings::Get();
	const float Base = Settings ? Settings->FieldOfView : 90.f;
	if (IsRiding()) { return Base + 9.f * FMath::Clamp(Quad->GetSpeed() / Quad->GetTopSpeed(), 0.f, 1.f); }
	// Weapon zoom is authored for a 90 degree view; keep the same magnification at other settings.
	const float Zoomed = 2.f * FMath::RadiansToDegrees(FMath::Atan(FMath::Tan(FMath::DegreesToRadians(GetSpec().AimFOV * 0.5f)) * FMath::Tan(FMath::DegreesToRadians(Base * 0.5f))));
	return FMath::Lerp(Base + SprintAlpha * 3.f + SlideAlpha * 4.f, Zoomed, AimAlpha);
}

void ABWPlayerCharacter::AddLook(float Yaw, float Pitch)
{
	LookDelta += FVector2D(Yaw, Pitch);
	// Pulling down against the climb pays the recoil off, so the view doesn't also drop afterwards.
	if (Pitch < 0.f) { RecoilDebt = FMath::Max(0.f, RecoilDebt + Pitch); }
}

void ABWPlayerCharacter::PawnClientRestart()
{
	Super::PawnClientRestart();
	const UBWSettings* Settings = UBWSettings::Get();
	// In somebody else's match, something to hold until the host says how this life starts: ClientKit, or ClientRearm in a gun game.
	if (!HasAuthority() && !bKitted && Settings && IsAlive()) { EquipWeapon(Settings->Loadout, true); }
}

void ABWPlayerCharacter::GetShotView(FVector& OutOrigin, FRotator& OutRotation) const
{
	if (IsPuppet())
	{
		Super::GetShotView(OutOrigin, OutRotation);
		return;
	}
	OutOrigin = Camera->GetComponentLocation();
	OutRotation = GetController() ? GetController()->GetControlRotation() : GetActorRotation();
}

FTransform ABWPlayerCharacter::GetMuzzleTransform() const
{
	if (IsPuppet()) { return Super::GetMuzzleTransform(); }
	const FVector Local = Assets ? Assets->Weapon(Weapon).Muzzle : FVector(60.f, 0.f, 6.f);
	return FTransform(Local) * ViewGun->GetComponentTransform();
}

FTransform ABWPlayerCharacter::GetEjectTransform() const
{
	if (IsPuppet()) { return Super::GetEjectTransform(); }
	const FVector Local = Assets ? Assets->Weapon(Weapon).Eject : FVector(11.f, 2.f, 6.f);
	return FTransform(Local) * ViewGun->GetComponentTransform();
}

void ABWPlayerCharacter::OnWeaponChanged()
{
	if (!Assets) { return; }
	const FBWWeaponAssets& W = Assets->Weapon(Weapon);
	ViewGun->SetStaticMesh(W.Body);
	ViewMag->SetStaticMesh(W.Magazine);
	ViewLens->SetStaticMesh(W.Lens);
	ViewAction->SetStaticMesh(W.Action);
	ViewLens->SetRelativeLocation(FVector::ZeroVector);
	RestArms();
	EquipAlpha = 0.f;
	AimAlpha = 0.f;
	RecoilDebt = 0.f;
}

void ABWPlayerCharacter::RestArms()
{
	bArmsReloading = bArmsCycling = bArmsThrowing = false;
	if (Assets && Assets->Weapon(Weapon).ArmsIdle)
	{
		Arms->PlayAnimation(Assets->Weapon(Weapon).ArmsIdle, true);
		Arms->SetPlayRate(1.f);
	}
}

void ABWPlayerCharacter::OnThrowStarted()
{
	UAnimSequence* Clip = Assets ? Assets->Weapon(Weapon).ArmsThrow.Get() : nullptr;
	if (!Clip) { return; }
	bArmsReloading = bArmsCycling = false;
	bArmsThrowing = true;
	Arms->PlayAnimation(Clip, false);
	Arms->SetPlayRate(0.f);			// the motion is stepped by hand, because it waits while you hold the button
	ViewGrenade->SetStaticMesh(Assets->GearMesh(GetGearInHand()));
	ViewGrenade->SetVisibility(true);
}

void ABWPlayerCharacter::OnThrowEnded()
{
	ViewGrenade->SetVisibility(false);
	if (bArmsThrowing) { RestArms(); }
}

void ABWPlayerCharacter::OnBlinded(float Seconds)
{
	if (Assets && Seconds > 1.2f) { Assets->Play2D(this, Assets->Ringing, FMath::GetMappedRangeValueClamped(FVector2D(1.2f, 4.f), FVector2D(0.35f, 0.9f), Seconds)); }
	if (ABWPlayerController* Player = Cast<ABWPlayerController>(GetController())) { Player->Rumble(0.5f, 0.3f); }
}

void ABWPlayerCharacter::OnStunned(float Seconds)
{
	if (Assets) { Assets->Play2D(this, Assets->Ringing, 0.45f, 0.72f); }
	if (ABWPlayerController* Player = Cast<ABWPlayerController>(GetController())) { Player->Rumble(0.8f, 0.5f); }
}

void ABWPlayerCharacter::OnStimmed()
{
	StimFlash = 1.f;
}

void ABWPlayerCharacter::OnStuck(ABWCharacter* By)
{
	StuckTime = GetWorld()->GetTimeSeconds();
}

void ABWPlayerCharacter::OnReloadStarted(bool bEmpty)
{
	bArmsCycling = false;
	if (!Assets) { return; }
	const FBWWeaponAssets& W = Assets->Weapon(Weapon);
	UAnimSequence* Clip = bEmpty ? W.ArmsReloadEmpty : W.ArmsReload;
	if (Clip)
	{
		Arms->PlayAnimation(Clip, false);
		Arms->SetPlayRate(Clip->GetPlayLength() / FMath::Max(ReloadEndTime - ReloadStartTime, 0.1f));
		ReloadArmsUntil = ReloadEndTime;
		bArmsReloading = true;
	}
}

bool ABWPlayerCharacter::HasInfiniteReserve() const
{
	const ABWGameState* Mode = ABWGameState::Get(this);
	return Mode && Mode->IsRange();
}

void ABWPlayerCharacter::OnPlateHit(float Damage, float Range, bool bHead, bool bDown)
{
	if (ABWPlayerController* Player = Cast<ABWPlayerController>(GetController())) { Player->OnPlateHit(Damage, Range, bHead, bDown); }
}

void ABWPlayerCharacter::OnMelee(bool bHit)
{
	ABWPlayerController* Player = Cast<ABWPlayerController>(GetController());
	if (!bHit)
	{
		if (bArmsReloading || bArmsCycling) { RestArms(); }
		ViewPunch += FRotator(0.6f, 0.f, 1.8f);
		return;
	}
	MeleeJolt = 1.f;
	ViewPunch += FRotator(-1.6f, 0.f, -3.2f);
	if (Player) { Player->Rumble(0.7f, 0.12f); }
}

void ABWPlayerCharacter::OnShotFired()
{
	if (ABWPlayerController* Player = Cast<ABWPlayerController>(GetController())) { Player->OnShot(); }
	const FBWWeaponSpec& Spec = GetSpec();
	ShotsInString = SecondsSinceShot() < 0.001f && RecoilDebt > 0.01f ? ShotsInString + 1 : 1;

	// The first few shots climb, then the gun starts to wander. Aiming and crouching both help.
	constexpr float Overall = 0.82f;		// how hard every gun climbs and wanders; 1 is the figures in BWTypes.cpp as written
	const float Steady = Overall * (IsAiming() ? 1.f : 1.2f) * (IsCrouched() ? 0.82f : 1.f);
	const float Rise = Spec.RecoilPitch * Steady * FMath::GetMappedRangeValueClamped(FVector2D(1.f, 10.f), FVector2D(1.15f, 0.72f), (float)ShotsInString) * FMath::FRandRange(0.88f, 1.12f);
	const float Wander = Spec.RecoilYaw * Steady * (FMath::Sin(ShotsInString * 0.62f) * 0.8f + FMath::FRandRange(-0.6f, 0.6f));
	if (AController* C = GetController())
	{
		FRotator View = C->GetControlRotation();
		View.Pitch += Rise;
		View.Yaw += Wander;
		C->SetControlRotation(View);
	}
	RecoilDebt += Rise;
	if (Spec.CycleTime > 0.f && GetAmmo() > 0 && Assets && Assets->Weapon(Weapon).ArmsCycle)
	{
		// Starts from the idle pose, so the short wait before the hand moves doesn't show.
		UAnimSequence* Clip = Assets->Weapon(Weapon).ArmsCycle;
		Arms->PlayAnimation(Clip, false);
		Arms->SetPlayRate(0.f);
		bArmsCycling = true;
	}

	const float Aim = FMath::Lerp(1.f, 0.55f, AimAlpha);
	KickVelocity += FVector(Spec.KickBack * 26.f, 40.f * Spec.RecoilPitch * Aim, FMath::FRandRange(-34.f, 34.f) * Aim);
	ViewPunch.Pitch += 0.135f * Spec.KickBack * Aim;
	ViewPunch.Roll += FMath::FRandRange(-0.28f, 0.28f) * Spec.KickBack * 0.5f;

	if (ABWPlayerController* Player = Cast<ABWPlayerController>(GetController())) { Player->Rumble(0.12f + Spec.KickBack * 0.09f, 0.07f); }
}

void ABWPlayerCharacter::OnHealthChanged(float Delta, const FVector& From)
{
	if (Delta >= 0.f) { return; }
	DamageFlash = 1.f;
	ViewPunch += FRotator(FMath::FRandRange(-1.f, 1.6f), FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-2.2f, 2.2f));
	if (ABWPlayerController* Player = Cast<ABWPlayerController>(GetController()))
	{
		Player->OnHurt(From);
		Player->Rumble(0.55f, 0.16f);
	}
	if (Assets) { Assets->Play2D(this, Assets->Hurt, 0.7f, FMath::FRandRange(0.94f, 1.06f)); }
}

void ABWPlayerCharacter::ShowOwnBody(bool bShow)
{
	Arms->SetVisibility(!bShow, true);
	if (bShow) { ViewGrenade->SetVisibility(false); }
	else { ViewGrenade->SetVisibility(IsThrowing()); }
	for (UPrimitiveComponent* Part : TArray<UPrimitiveComponent*>{ GetMesh(), GunMesh, MagMesh, ActionMesh, HandGrenade })
	{
		Part->SetFirstPersonPrimitiveType(bShow ? EFirstPersonPrimitiveType::None : EFirstPersonPrimitiveType::WorldSpaceRepresentation);
		Part->SetOwnerNoSee(!bShow);
	}
}

void ABWPlayerCharacter::OnDied(ABWCharacter* Killer)
{
	ShowOwnBody(true);		// for the death camera
}

void ABWPlayerCharacter::EnterQuad(ABWQuad* InQuad, int32 InPlace)
{
	Super::EnterQuad(InQuad, InPlace);
	if (InPlace > 0) { return; }		// still through your own eyes
	ShowOwnBody(true);
	ChaseDistance = 220.f;
	AimAlpha = SprintAlpha = SlideAlpha = 0.f;
	RecoilDebt = 0.f;
	if (ABWPlayerController* Player = IsMine() ? Cast<ABWPlayerController>(GetController()) : nullptr) { Player->OnMounted(InQuad); }
}

void ABWPlayerCharacter::LeaveQuad(const FVector& Carry)
{
	const bool bDrove = IsRiding();
	Super::LeaveQuad(Carry);
	if (!IsAlive() || !bDrove) { return; }
	ShowOwnBody(IsPuppet());
	EquipAlpha = 0.f;
}

void ABWPlayerCharacter::OnDrop(EBWDrop Before)
{
	if (!IsAlive()) { return; }
	const bool bDown = GetDrop() == EBWDrop::None;
	ShowOwnBody(!bDown || IsPuppet());		// from outside until they land
	if (Before == EBWDrop::None) { ChaseDistance = 5200.f; }
	if (bDown)
	{
		EquipAlpha = 0.f;
		AimAlpha = SprintAlpha = SlideAlpha = 0.f;
		if (Wind) { Wind->FadeOut(0.5f, 0.f); }
		Wind = nullptr;
	}
	else if (!Wind && IsMine() && Assets && Assets->WindLoop) { Wind = UGameplayStatics::SpawnSound2D(this, Assets->WindLoop.Get(), 0.01f); }
	if (!IsMine()) { return; }
	if (ABWPlayerController* Player = Cast<ABWPlayerController>(GetController()))
	{
		if (GetDrop() == EBWDrop::Chute) { Player->Rumble(0.8f, 0.35f); }
		// On to the horizon once you are down, rather than your own boots.
		if (bDown && Before != EBWDrop::None) { Player->SetControlRotation(FRotator(0.f, Player->GetControlRotation().Yaw, 0.f)); }
	}
}

void ABWPlayerCharacter::Landed(const FHitResult& Hit)
{
	LandVelocity -= FMath::GetMappedRangeValueClamped(FVector2D(150.f, 900.f), FVector2D(20.f, 130.f), FMath::Abs(GetCharacterMovement()->Velocity.Z));
	Super::Landed(Hit);
}

void ABWPlayerCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!IsAlive()) { return; }
	const bool bPuppet = IsPuppet();
	const ABWGameState* Match = ABWGameState::Get(this);
	if (!bPuppet && Match && Match->IsRange() && !IsThrowing() && (GearLeft[BWSlot::Lethal] <= 0 || GearLeft[BWSlot::Tactical] <= 0))
	{
		SetGear(Gear[BWSlot::Lethal], Gear[BWSlot::Tactical], true);		// help yourself
	}
	if (bPuppet != bSeenByOthers)
	{
		bSeenByOthers = bPuppet;
		ShowOwnBody(bPuppet);
		Arms->SetComponentTickEnabled(!bPuppet);
	}
	if (bPuppet) { return; }		// the rest is what it looks like from inside
	if (Wind)
	{
		const float Rush = FMath::Clamp((float)GetCharacterMovement()->Velocity.Size() / 5600.f, 0.f, 1.f);
		Wind->SetVolumeMultiplier(GetDrop() == EBWDrop::Aboard ? 0.05f : 0.06f + 0.55f * Rush);
		Wind->SetPitchMultiplier(0.8f + 0.45f * Rush);
	}
	if (IsRiding() || IsDropping())
	{
		DamageFlash = FMath::FInterpTo(DamageFlash, 0.f, DeltaSeconds, 3.f);
		Trauma = FMath::Max(0.f, Trauma - DeltaSeconds * 1.15f);
		ViewPunch = FMath::RInterpTo(ViewPunch, FRotator::ZeroRotator, DeltaSeconds, 11.f);
		LookDelta = FVector2D::ZeroVector;
		return;
	}

	const FBWWeaponSpec& Spec = GetSpec();
	const float AimStep = DeltaSeconds / Spec.AimTime;
	AimAlpha = FMath::Clamp(AimAlpha + (IsAiming() ? AimStep : -AimStep * 1.15f), 0.f, 1.f);
	SprintAlpha = FMath::FInterpConstantTo(SprintAlpha, IsSprinting() ? 1.f : 0.f, DeltaSeconds, 1.f / FMath::Max(Spec.SprintToFireTime * 1.15f, 0.05f));
	SlideAlpha = FMath::FInterpConstantTo(SlideAlpha, IsSliding() || IsDown() ? 1.f : 0.f, DeltaSeconds, 6.f);
	EquipAlpha = FMath::FInterpConstantTo(EquipAlpha, 1.f, DeltaSeconds, 2.4f);
	DamageFlash = FMath::FInterpTo(DamageFlash, 0.f, DeltaSeconds, 3.f);
	StimFlash = FMath::FInterpTo(StimFlash, 0.f, DeltaSeconds, 1.6f);
	Trauma = FMath::Max(FMath::Max(0.f, Trauma - DeltaSeconds * 1.15f), GetStun() * 0.36f);

	if (bArmsReloading && GetWorld()->GetTimeSeconds() >= ReloadArmsUntil)
	{
		RestArms();
	}
	if (bArmsThrowing && IsThrowing() && Assets && Assets->Weapon(Weapon).ArmsThrow)
	{
		Arms->SetPosition(GetThrowPhase() * Assets->Weapon(Weapon).ArmsThrow->GetPlayLength() * 0.999f, false);
		if (bThrown && ViewGrenade->IsVisible() && FBWData::Gear(GetGearInHand()).Style != EBWGearStyle::Self) { ViewGrenade->SetVisibility(false); }
	}
	if (bArmsCycling)
	{
		const float Alpha = GetCycleAlpha();
		if (Alpha >= 0.f && Assets->Weapon(Weapon).ArmsCycle) { Arms->SetPosition(Alpha * Assets->Weapon(Weapon).ArmsCycle->GetPlayLength() * 0.999f, false); }
		else if (Clock() > CycleStart + Spec.CycleTime) { RestArms(); }
	}
	ViewMag->SetRelativeScale3D(FVector(ShowsMagazine() ? 1.f : 0.001f));
	const FTransform Action = GetActionPose();
	ViewAction->SetRelativeTransform(Action);
	if (Spec.Action == EBWAction::Slide) { /* the sight is on the slide */ ViewLens->SetRelativeLocation(Action.GetLocation() - Spec.ActionAt); }

	// Let some of the climb settle once you stop shooting.
	if (RecoilDebt > 0.f && SecondsSinceShot() > 0.11f)
	{
		const float Settle = FMath::Min(RecoilDebt, (RecoilDebt * 5.f + 0.6f) * DeltaSeconds);
		RecoilDebt -= Settle;
		if (AController* C = GetController())
		{
			FRotator View = C->GetControlRotation();
			View.Pitch -= Settle * 0.62f;
			C->SetControlRotation(View);
		}
	}

	UpdateCamera(DeltaSeconds);
	UpdateViewmodel(DeltaSeconds);
	LookDelta = FVector2D::ZeroVector;
}

void ABWPlayerCharacter::UpdateCamera(float DeltaSeconds)
{
	// Measured from the feet, so crouching glides instead of snapping with the capsule.
	const float HalfHeight = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const float FeetToEye = FMath::Min(IsDown() ? 58.f : IsSliding() ? 78.f : IsCrouched() ? 104.f : 164.f, 164.f - GetClimbTuck());
	EyeHeight = FMath::FInterpTo(EyeHeight, FeetToEye, DeltaSeconds, IsClimbing() ? 30.f : 13.f);

	LandVelocity += (-LandDip * 170.f - LandVelocity * 17.f) * DeltaSeconds;
	LandDip += LandVelocity * DeltaSeconds;

	const float Speed = GetWalking().Size2D();
	const bool bGrounded = GetCharacterMovement()->IsMovingOnGround() && !IsSliding();
	BobAmount = FMath::FInterpTo(BobAmount, bGrounded ? FMath::Clamp(Speed / WalkSpeed, 0.f, 1.35f) : 0.f, DeltaSeconds, 8.f);
	BobPhase += DeltaSeconds * FMath::Lerp(7.5f, 10.8f, SprintAlpha) * FMath::Clamp(Speed / WalkSpeed, 0.4f, 1.2f);
	const float CameraBob = BobAmount * FMath::Lerp(1.f, 0.25f, AimAlpha) * FMath::Lerp(0.45f, 1.1f, SprintAlpha);
	const FVector Bob(0.f, FMath::Cos(BobPhase) * 0.8f * CameraBob, FMath::Sin(BobPhase * 2.f) * 1.05f * CameraBob);

	Camera->SetRelativeLocation(FVector(0.f, 0.f, EyeHeight - HalfHeight + LandDip * 0.5f) + Bob);
	Camera->SetFieldOfView(GetCurrentFOV());
	Camera->SetFirstPersonFieldOfView(FMath::Lerp(70.f, GetSpec().AimViewmodelFOV, AimAlpha));

	ViewPunch = FMath::RInterpTo(ViewPunch, FRotator::ZeroRotator, DeltaSeconds, 11.f);
}

void ABWPlayerCharacter::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
	Super::CalcCamera(DeltaTime, OutResult);
	if (IsRiding())
	{
		// Chase camera: behind and above, pulled in when something is in the way.
		const FRotator View = GetController() ? GetController()->GetControlRotation() : Quad->GetActorRotation();
		const float Fast = FMath::Clamp(Quad->GetSpeed() / Quad->GetTopSpeed(), 0.f, 1.f);
		const FVector Focus = Quad->GetActorLocation() + FVector(0.f, 0.f, Quad->GetSpec().CameraHeight);
		const float Wanted = Quad->GetSpec().CameraBack + 70.f * Fast;
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(BWChaseCamera), false, this);
		Params.AddIgnoredActor(Quad);
		float Room = Wanted;
		if (GetWorld()->SweepSingleByObjectType(Hit, Focus, Focus - View.Vector() * Wanted, FQuat::Identity, FCollisionObjectQueryParams(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_WorldDynamic)), FCollisionShape::MakeSphere(18.f), Params)) { Room = FMath::Max(60.f, Wanted * Hit.Time); }
		ChaseDistance = Room < ChaseDistance ? Room : FMath::FInterpTo(ChaseDistance, Room, DeltaTime, 5.f);
		OutResult.Location = Focus - View.Vector() * ChaseDistance;
		OutResult.Rotation = (View.Quaternion() * FRotator(ViewPunch.Pitch * 0.3f, 0.f, ViewPunch.Roll * 0.6f + Quad->GetSteer() * Fast * 2.2f).Quaternion()).Rotator();
		OutResult.FOV = GetCurrentFOV();
		return;
	}
	if (IsDropping())
	{
		// A long way back from the plane, and close behind once they are out of it.
		const FRotator View = GetController() ? GetController()->GetControlRotation() : GetActorRotation();
		const bool bIn = GetDrop() == EBWDrop::Aboard;
		const float Wanted = bIn ? 5200.f : GetDrop() == EBWDrop::Chute ? 620.f : 380.f;
		ChaseDistance = FMath::FInterpTo(ChaseDistance, Wanted, DeltaTime, ChaseDistance > 1500.f ? 2.6f : 2.f);
		const FVector Focus = GetActorLocation() + FVector(0.f, 0.f, bIn ? 700.f : GetDrop() == EBWDrop::Chute ? 190.f : 70.f);
		FHitResult Hit;
		const FCollisionQueryParams Params(SCENE_QUERY_STAT(BWDropCamera), false, this);
		const FVector Back = Focus - View.Vector() * ChaseDistance;
		const bool bBlocked = GetWorld()->SweepSingleByObjectType(Hit, Focus, Back, FQuat::Identity, FCollisionObjectQueryParams(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_WorldDynamic)), FCollisionShape::MakeSphere(14.f), Params);
		OutResult.Location = bBlocked ? FVector(Hit.Location) : Back;
		const float Rush = FMath::Clamp((float)GetCharacterMovement()->Velocity.Size() / 5600.f, 0.f, 1.f) * (bIn ? 0.f : 1.f);
		const float T = GetWorld()->GetTimeSeconds() * 17.f;
		OutResult.Rotation = (View.Quaternion() * (FRotator(FMath::PerlinNoise1D(T), FMath::PerlinNoise1D(T + 33.1f), FMath::PerlinNoise1D(T + 71.9f)) * (0.7f * Rush)).Quaternion()).Rotator();
		OutResult.FOV = GetCurrentFOV() + 12.f * Rush;
		return;
	}
	// Shakes are visual only. Bullets still follow the control rotation.
	const float Strafe = GetWalking().Dot(GetActorRightVector()) / WalkSpeed;
	const float Steady = FMath::Lerp(1.f, 0.3f, AimAlpha);
	FRotator Extra(ViewPunch.Pitch * 0.35f * Steady + FMath::Sin(BobPhase * 2.f) * 0.12f * BobAmount * SprintAlpha, 0.f, ViewPunch.Roll * Steady + Strafe * 0.7f * Steady + SlideAlpha * (IsDown() ? -9.f : -3.2f) + FMath::Cos(BobPhase) * 0.35f * BobAmount * SprintAlpha);
	if (Trauma > 0.f)
	{
		const float T = GetWorld()->GetTimeSeconds() * 21.f;
		const float Strong = Trauma * Trauma;
		Extra += FRotator(FMath::PerlinNoise1D(T) * 5.f, FMath::PerlinNoise1D(T + 40.7f) * 4.f, FMath::PerlinNoise1D(T + 90.1f) * 7.f) * Strong;
		OutResult.Location += FVector(FMath::PerlinNoise1D(T + 11.3f), FMath::PerlinNoise1D(T + 23.9f), FMath::PerlinNoise1D(T + 57.7f)) * 7.f * Strong;
	}
	OutResult.Rotation = (OutResult.Rotation.Quaternion() * Extra.Quaternion()).Rotator();
}

void ABWPlayerCharacter::UpdateViewmodel(float DeltaSeconds)
{
	const FBWWeaponSpec& Spec = GetSpec();
	const float Aim = FMath::InterpEaseInOut(0.f, 1.f, AimAlpha, 2.f);
	const float Loose = 1.f - Aim;
	const float Run = FMath::InterpEaseInOut(0.f, 1.f, SprintAlpha, 2.f);
	const float Now = GetWorld()->GetTimeSeconds();

	// The arms are animated around the aimed pose, where the optic sits exactly on the camera axis.
	// Everything here is an offset from that, so aiming is simply the offset going to zero.
	FVector Offset = Spec.HipOffset * Loose;
	FRotator Turn(-0.8f * Loose, 1.4f * Loose, 0.f);

	// Sway: the gun lags a touch behind the view.
	const FVector2D Target = FVector2D(FMath::Clamp(LookDelta.X / FMath::Max(DeltaSeconds, 0.001f) * -0.011f, -4.f, 4.f), FMath::Clamp(LookDelta.Y / FMath::Max(DeltaSeconds, 0.001f) * -0.011f, -3.2f, 3.2f));
	Sway = FMath::Vector2DInterpTo(Sway, Target, DeltaSeconds, 9.f);
	const float SwayScale = FMath::Lerp(1.f, 0.16f, Aim);
	Turn += FRotator(Sway.Y, Sway.X, Sway.X * 0.7f) * SwayScale;
	Offset += FVector(0.f, Sway.X * 0.16f, Sway.Y * 0.14f) * SwayScale;

	// Bob and breathing.
	const float BobScale = BobAmount * FMath::Lerp(1.f, 0.12f, Aim);
	Offset += FVector(0.f, FMath::Cos(BobPhase) * 0.55f, -FMath::Abs(FMath::Sin(BobPhase)) * 0.6f + 0.3f) * BobScale * (1.f + Run * 1.7f);
	Turn += FRotator(FMath::Sin(BobPhase * 2.f) * 0.3f, FMath::Cos(BobPhase) * 0.5f, FMath::Cos(BobPhase) * 0.9f) * BobScale * (1.f + Run);
	Turn += FRotator(FMath::Sin(Now * 1.1f) * 0.12f, FMath::Sin(Now * 0.73f) * 0.10f, 0.f) * FMath::Lerp(1.f, 0.35f, Aim);

	// Strafing leans the gun, airborne it floats up.
	const float Strafe = GetWalking().Dot(GetActorRightVector()) / WalkSpeed;
	Turn.Roll += Strafe * 2.6f * Loose;
	Offset.Z += FMath::Clamp(-GetCharacterMovement()->Velocity.Z * 0.0035f, -1.6f, 1.8f) * (GetCharacterMovement()->IsFalling() ? 1.f : 0.f) * FMath::Lerp(1.f, 0.3f, Aim) + LandDip * 0.22f;

	// Sprint carries it low and across the body; sliding cants it.
	Offset += FVector(-3.f, -3.5f, -4.6f) * Run;
	Turn += FRotator(-13.f, -34.f, -14.f) * Run;
	Offset += FVector(-1.5f, -1.f, -1.2f) * SlideAlpha * Loose;
	Turn.Roll += -16.f * SlideAlpha * Loose;

	// Climbing: the gun drops out of the way and tips, as if one hand had let go of it.
	if (IsClimbing())
	{
		const float Busy = FMath::Sin(FMath::Clamp(GetClimbAlpha() * 1.08f, 0.f, 1.f) * UE_PI);
		Offset += FVector(-6.f, 3.f, -19.f) * Busy;
		Turn += FRotator(-26.f, 16.f, 34.f) * Busy;
	}

	// The butt of the gun: drawn back, swung across, and away again.
	MeleeJolt = FMath::FInterpTo(MeleeJolt, 0.f, DeltaSeconds, 12.f);
	if (IsMeleeing())
	{
		const float T = GetMeleeClock() / MeleeTime;
		const float Back = FMath::SmoothStep(0.f, 0.12f, T) * (1.f - FMath::SmoothStep(0.13f, 0.25f, T));
		const float Swing = FMath::SmoothStep(0.12f, 0.26f, T) * (1.f - FMath::SmoothStep(0.42f, 1.f, T));
		Offset += FVector(-7.f, 6.f, 2.f) * Back + FVector(17.f - 7.f * MeleeJolt, -15.f, 4.f) * Swing;
		Turn += FRotator(6.f, 22.f, 10.f) * Back + FRotator(8.f, -72.f, -38.f) * Swing;
	}

	// Raising a freshly drawn weapon.
	const float Raise = 1.f - FMath::InterpEaseOut(0.f, 1.f, EquipAlpha, 3.f);
	Offset += FVector(-4.f, 2.f, -26.f) * Raise;
	Turn += FRotator(-32.f, 8.f, 12.f) * Raise;

	// Recoil spring: fast shove, quick settle. Sub-stepped so it behaves at low frame rates.
	float Remaining = FMath::Min(DeltaSeconds, 0.1f);
	while (Remaining > 0.f)
	{
		const float Step = FMath::Min(Remaining, 1.f / 120.f);
		KickVelocity += (-Kick * 420.f - KickVelocity * 30.f) * Step;
		Kick += KickVelocity * Step;
		Remaining -= Step;
	}
	const float KickScale = FMath::Lerp(1.f, 0.62f, Aim);
	Offset += FVector(-Kick.X * KickScale, 0.f, Kick.Y * 0.05f * Loose);
	// Pivot near the shoulder so the muzzle rises while the stock stays put.
	const FRotator KickTurn(Kick.Y * KickScale * FMath::Lerp(1.f, 0.35f, Aim), 0.f, Kick.Z * KickScale * 0.5f);

	const FVector Pivot(-4.f, 4.f, -14.f);
	const FQuat Rotation = (Turn + KickTurn).Quaternion();
	Arms->SetRelativeLocationAndRotation(Pivot + Rotation.RotateVector(-Pivot) + Offset, Rotation);

	// A real scope fills your eye, so the gun gets out of the way and the HUD draws the glass.
	const bool bShow = !IsScopedIn();
	if (Arms->IsVisible() != bShow)
	{
		Arms->SetVisibility(bShow, true);
		ViewGrenade->SetVisibility(false);
	}
}
