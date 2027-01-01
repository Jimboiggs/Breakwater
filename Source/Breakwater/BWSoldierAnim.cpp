#include "BWSoldierAnim.h"
#include "Animation/AnimNodeBase.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "AnimationRuntime.h"
#include "BWAssets.h"
#include "BWCharacter.h"
#include "BWQuad.h"

// Ground speed of each clip as captured, in cm/s. The stride is retimed so the feet match the real speed.
static constexpr float WalkClipSpeed = 150.f;
static constexpr float RunClipSpeed = 288.f;
static constexpr float SprintClipSpeed = 584.f;

void UBWSoldierAnim::SetWeapon(EBWWeapon InWeapon)
{
	Weapon = InWeapon;
	bWeaponDirty = true;
}

void UBWSoldierAnim::PlayReload(float Duration)
{
	ReloadTime = 0.f;
	ReloadDuration = Duration;
}

void UBWSoldierAnim::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);

	if (bWeaponDirty)
	{
		if (const UBWAssets* Assets = UBWAssets::Get(this))
		{
			const FBWWeaponAssets& W = Assets->Weapon(Weapon);
			Current.Idle = W.Idle;
			Current.Walk = W.Walk;
			Current.Run = W.Run;
			Current.Sprint = W.Sprint;
			Current.Crouch = W.Crouch;
			Current.Reload = W.Reload;
			Current.Throw = W.Throw;
			bWeaponDirty = false;
		}
	}

	const ABWCharacter* Owner = Cast<ABWCharacter>(TryGetPawnOwner());
	if (!Owner || DeltaSeconds <= 0.f) { return; }

	const ABWQuad* Quad = Owner->IsRiding() ? Owner->GetQuad() : nullptr;
	Current.DownWeight = FMath::FInterpTo(Current.DownWeight, Owner->IsDown() ? 1.f : 0.f, DeltaSeconds, 7.f);
	Current.RideWeight = FMath::FInterpTo(Current.RideWeight, Quad ? 1.f : 0.f, DeltaSeconds, 11.f);
	if (Quad)
	{
		if (const UBWAssets* Assets = UBWAssets::Get(this)) { Current.Ride = Assets->Ride(Quad->GetKind()).Pose; }
	}
	if (Quad) { Current.RidePhase = FMath::Clamp(Quad->GetSteer() * 0.5f + 0.5f, 0.f, 1.f); }

	const FVector Velocity = Owner->GetWalking();
	const FVector Local = Owner->GetActorRotation().UnrotateVector(Velocity);
	const float Speed = Local.Size2D();
	SmoothedSpeed = FMath::FInterpTo(SmoothedSpeed, Speed, DeltaSeconds, 12.f);

	// Which clip carries the legs at this speed.
	const float Sprint = FMath::GetMappedRangeValueClamped(FVector2D(480.f, 580.f), FVector2D(0.f, 1.f), SmoothedSpeed) * (Owner->IsSprinting() ? 1.f : 0.f);
	const float Run = FMath::GetMappedRangeValueClamped(FVector2D(170.f, 300.f), FVector2D(0.f, 1.f), SmoothedSpeed);
	const float Walk = FMath::GetMappedRangeValueClamped(FVector2D(10.f, 110.f), FVector2D(0.f, 1.f), SmoothedSpeed);
	Current.SprintWeight = FMath::FInterpTo(Current.SprintWeight, Sprint, DeltaSeconds, 9.f);
	Current.RunWeight = FMath::FInterpTo(Current.RunWeight, Run, DeltaSeconds, 12.f);
	Current.WalkWeight = FMath::FInterpTo(Current.WalkWeight, Walk, DeltaSeconds, 12.f);
	Current.CrouchWeight = FMath::FInterpTo(Current.CrouchWeight, Owner->IsCrouchedOrSliding() || Owner->IsClimbing() ? 1.f : 0.f, DeltaSeconds, 10.f);

	// Legs turn towards the direction of travel. Past roughly sideways they run backwards instead.
	float TargetYaw = 0.f;
	if (Speed > 30.f)
	{
		const float Heading = FMath::RadiansToDegrees(FMath::Atan2(Local.Y, Local.X));
		const float Limit = bBackpedal ? 85.f : 105.f;
		bBackpedal = FMath::Abs(Heading) > Limit;
		TargetYaw = bBackpedal ? FRotator::NormalizeAxis(Heading + 180.f) : Heading;
	}
	else { bBackpedal = false; }
	Current.HipYaw = FMath::FInterpTo(Current.HipYaw, FMath::Clamp(TargetYaw, -78.f, 78.f), DeltaSeconds, 10.f);

	// Advance one shared stride so walk, run and sprint stay in step while they blend.
	const float WalkStride = WalkClipSpeed * (Current.Walk ? Current.Walk->GetPlayLength() : 1.f);
	const float RunStride = RunClipSpeed * (Current.Run ? Current.Run->GetPlayLength() : 1.f);
	const float SprintStride = SprintClipSpeed * (Current.Sprint ? Current.Sprint->GetPlayLength() : 1.f);
	const float Stride = FMath::Lerp(FMath::Lerp(WalkStride, RunStride, Current.RunWeight), SprintStride, Current.SprintWeight);
	const float Rate = FMath::Min(SmoothedSpeed / FMath::Max(Stride, 1.f), 2.6f);
	Current.StridePhase = FMath::Frac(Current.StridePhase + (bBackpedal ? -1.f : 1.f) * Rate * DeltaSeconds + 1.f);
	Current.IdleTime += DeltaSeconds;

	Current.AimPitch = FMath::FInterpTo(Current.AimPitch, FMath::Clamp(Owner->GetAimPitch(), -65.f, 65.f) * (1.f - 0.8f * Current.SprintWeight), DeltaSeconds, 18.f);

	Kick = FMath::FInterpTo(Kick, 0.f, DeltaSeconds, 14.f);
	Flinch = FMath::Vector2DInterpTo(Flinch, FVector2D::ZeroVector, DeltaSeconds, 9.f);
	Current.Kick = Kick;
	Current.Flinch = Flinch;

	float ReloadTarget = 0.f;
	if (ReloadDuration > 0.f)
	{
		ReloadTime += DeltaSeconds;
		Current.ReloadPhase = FMath::Clamp(ReloadTime / ReloadDuration, 0.f, 1.f);
		ReloadTarget = 1.f;
		if (ReloadTime >= ReloadDuration) { ReloadDuration = 0.f; }
	}
	Current.ReloadWeight = FMath::FInterpTo(Current.ReloadWeight, ReloadTarget, DeltaSeconds, 12.f);
	// A blow with the gun borrows the arm from the throw: back, and over.
	const bool bBlow = Owner->IsMeleeing();
	Current.ThrowWeight = FMath::FInterpTo(Current.ThrowWeight, Owner->IsThrowing() || bBlow ? 1.f : 0.f, DeltaSeconds, bBlow ? 26.f : 14.f);
	if (bBlow) { Current.ThrowPhase = FMath::Lerp(0.30f, 0.85f, FMath::SmoothStep(0.f, 0.7f, Owner->GetMeleeClock() / ABWCharacter::MeleeTime)); }
	if (Owner->IsThrowing()) { Current.ThrowPhase = Owner->GetThrowPhase(); }
}

void FBWSoldierAnimProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
	State = CastChecked<UBWSoldierAnim>(InAnimInstance)->Current;
}

static void SamplePose(const UAnimSequence* Clip, float Time, FPoseContext& Out)
{
	if (Clip)
	{
		FAnimationPoseData Data(Out);
		Clip->GetAnimationPose(Data, FAnimExtractContext((double)FMath::Fmod(Time, FMath::Max(Clip->GetPlayLength(), 0.01f)), false, {}, true));
	}
	else { Out.ResetToRefPose(); }
}

bool FBWSoldierAnimProxy::Evaluate(FPoseContext& Output)
{
	FCompactPose& Pose = Output.Pose;
	const FBoneContainer& Bones = Pose.GetBoneContainer();

	auto Blend = [&](const UAnimSequence* Clip, float Time, float Weight)
	{
		if (!Clip || Weight <= 0.002f) { return; }
		FPoseContext Other(Output);
		SamplePose(Clip, Time, Other);
		for (const FCompactPoseBoneIndex Bone : Pose.ForEachBoneIndex())
		{
			Pose[Bone].BlendWith(Other.Pose[Bone], FMath::Min(Weight, 1.f));
		}
	};
	auto Phase = [&](const UAnimSequence* Clip) { return Clip ? State.StridePhase * Clip->GetPlayLength() * 0.9999f : 0.f; };

	SamplePose(State.Idle, State.IdleTime, Output);
	Blend(State.Walk, Phase(State.Walk), State.WalkWeight);
	Blend(State.Run, Phase(State.Run), State.RunWeight);
	Blend(State.Sprint, Phase(State.Sprint), State.SprintWeight);
	Blend(State.Crouch, State.IdleTime, State.CrouchWeight * (1.f - 0.45f * State.WalkWeight));

	const FReferenceSkeleton& Ref = Bones.GetReferenceSkeleton();
	auto Find = [&](const TCHAR* Name) { return Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Ref.FindBoneIndex(Name))); };
	const FCompactPoseBoneIndex Pelvis = Find(TEXT("pelvis"));
	const FCompactPoseBoneIndex Spine1 = Find(TEXT("spine_01"));
	const FCompactPoseBoneIndex Spine2 = Find(TEXT("spine_02"));
	const FCompactPoseBoneIndex Spine3 = Find(TEXT("spine_03"));
	if (Pelvis.GetInt() == INDEX_NONE || Spine1.GetInt() == INDEX_NONE || Spine2.GetInt() == INDEX_NONE || Spine3.GetInt() == INDEX_NONE) { return true; }

	// Reloading and throwing play over everything from the chest up.
	auto Over = [&](const UAnimSequence* Clip, float At, float Weight)
	{
		if (!Clip || Weight <= 0.002f) { return; }
		FPoseContext Other(Output);
		SamplePose(Clip, FMath::Clamp(At, 0.f, 1.f) * Clip->GetPlayLength() * 0.999f, Other);
		for (const FCompactPoseBoneIndex Bone : Pose.ForEachBoneIndex())
		{
			if (Bone != Spine3 && Bones.BoneIsChildOf(Bone, Spine3)) { Pose[Bone].BlendWith(Other.Pose[Bone], Weight); }
		}
	};
	Over(State.Reload, State.ReloadPhase, State.ReloadWeight);
	Over(State.Throw, State.ThrowPhase, State.ThrowWeight);

	// The mesh faces +Y with Z up, so yaw is about Z and pitch is about X.
	const FQuat RootQ = Pose[FCompactPoseBoneIndex(0)].GetRotation();
	const FQuat PelvisQ = RootQ * Pose[Pelvis].GetRotation();
	const FQuat Spine1Q = PelvisQ * Pose[Spine1].GetRotation();
	const FQuat Spine2Q = Spine1Q * Pose[Spine2].GetRotation();
	const FQuat Spine3Q = Spine2Q * Pose[Spine3].GetRotation();

	const FQuat HipTurn(FVector::UpVector, FMath::DegreesToRadians(State.HipYaw));
	const float Third = FMath::DegreesToRadians(State.AimPitch + State.Kick * 1.2f + State.Flinch.X) / 3.f;
	const float Twist = FMath::DegreesToRadians(State.Flinch.Y) / 3.f;
	const FQuat Step = FQuat(FVector::ForwardVector, Third) * FQuat(FVector::UpVector, Twist);

	// Hurt: down on the seat of the trousers with the knees up, while the chest still follows the aim.
	const FQuat NewPelvis = HipTurn * FQuat(FVector::ForwardVector, FMath::DegreesToRadians(58.f * State.DownWeight)) * PelvisQ;
	Pose[Pelvis].AddToTranslation(RootQ.Inverse().RotateVector(FVector(0.f, 0.f, -40.f * State.DownWeight)));
	const FQuat NewSpine1 = Step * Spine1Q;
	const FQuat NewSpine2 = Step * Step * Spine2Q;
	const FQuat NewSpine3 = Step * Step * Step * Spine3Q;
	Pose[Pelvis].SetRotation((RootQ.Inverse() * NewPelvis).GetNormalized());
	Pose[Spine1].SetRotation((NewPelvis.Inverse() * NewSpine1).GetNormalized());
	Pose[Spine2].SetRotation((NewSpine1.Inverse() * NewSpine2).GetNormalized());
	Pose[Spine3].SetRotation((NewSpine2.Inverse() * NewSpine3).GetNormalized());

	// Sitting on a quad bike replaces the lot.
	if (State.Ride && State.RideWeight > 0.002f) { Blend(State.Ride, State.RidePhase * State.Ride->GetPlayLength() * 0.999f, State.RideWeight); }

	Pose.NormalizeRotations();
	return true;
}
