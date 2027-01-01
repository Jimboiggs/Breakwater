#include "BWEffects.h"
#include "BWAssets.h"
#include "BWSettings.h"
#include "Breakwater.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DecalComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"

static constexpr int32 GlowCount = 72;
static constexpr int32 SmokeCount = 150;
static constexpr int32 CloudCount = 96;		// about three smoke grenades at once
static constexpr int32 BoomCount = 22;
static constexpr int32 FlameCount = 64;
static constexpr int32 ChunkCount = 40;
static constexpr int32 ScorchCount = 14;
static constexpr int32 BlastCount = 4;
static constexpr int32 FilmFrames = 64;			// both film strips are eight by eight
static constexpr int32 TracerCount = 32;
static constexpr int32 CasingCount = 28;
static constexpr int32 HoleCount = 80;
static constexpr int32 LightCount = 6;
static constexpr float TracerSpeed = 42000.f;

ABWEffects::ABWEffects()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

ABWEffects* ABWEffects::Get(const UObject* WorldContext)
{
	UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World || !World->IsGameWorld()) { return nullptr; }
	TActorIterator<ABWEffects> It(World);
	if (It) { return *It; }
	return World->SpawnActor<ABWEffects>();
}

void ABWEffects::BeginPlay()
{
	Super::BeginPlay();
	const UBWAssets* Assets = UBWAssets::Get(this);
	if (!Assets) { return; }

	auto MakeMesh = [this](UStaticMesh* Mesh, UMaterialInterface* Material)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
		C->SetMobility(EComponentMobility::Movable);
		C->SetStaticMesh(Mesh);
		if (Material) { C->SetMaterial(0, Material); }
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->SetVisibleInRayTracing(false);
		C->bAffectDynamicIndirectLighting = false;
		C->bAffectDistanceFieldLighting = false;
		C->bReceivesDecals = false;
		C->SetVisibility(false);
		C->SetupAttachment(RootComponent);
		C->SetUsingAbsoluteLocation(true);
		C->SetUsingAbsoluteRotation(true);
		C->SetUsingAbsoluteScale(true);
		C->RegisterComponent();
		return C;
	};
	auto MakeSprites = [&](TArray<FBWSprite>& Pool, int32 Count, UMaterialInterface* Material)
	{
		Pool.SetNum(Count);
		for (FBWSprite& S : Pool)
		{
			S.Mesh = MakeMesh(Assets->FxQuad, nullptr);
			if (Material)
			{
				S.Material = UMaterialInstanceDynamic::Create(Material, this);
				S.Mesh->SetMaterial(0, S.Material);
			}
		}
	};
	MakeSprites(Glows, GlowCount, Assets->FlashMaterial);
	MakeSprites(Smokes, SmokeCount, Assets->SmokeMaterial);
	MakeSprites(Clouds, CloudCount, Assets->SmokeMaterial);
	MakeSprites(Booms, BoomCount, Assets->BoomMaterial);
	MakeSprites(Flames, FlameCount, Assets->FlameMaterial);

	Tracers.SetNum(TracerCount);
	for (FBWTracer& T : Tracers) { T.Mesh = MakeMesh(Assets->FxTracer, Assets->TracerMaterial); }
	Casings.SetNum(CasingCount);
	for (FBWCasing& C : Casings) { C.Mesh = MakeMesh(Assets->FxCasing, nullptr); }
	Chunks.SetNum(ChunkCount);
	for (FBWCasing& C : Chunks) { C.Mesh = MakeMesh(Assets->FxChunk, nullptr); }

	for (int32 i = 0; i < HoleCount && Assets->BulletHoleMaterial; ++i)
	{
		UDecalComponent* D = NewObject<UDecalComponent>(this);
		D->SetDecalMaterial(Assets->BulletHoleMaterial);
		D->DecalSize = FVector(4.f, 6.f, 6.f);
		D->SetFadeScreenSize(0.002f);
		D->SetVisibility(false);
		D->SetupAttachment(RootComponent);
		D->SetUsingAbsoluteLocation(true);
		D->SetUsingAbsoluteRotation(true);
		D->RegisterComponent();
		Holes.Add(D);
	}
	for (int32 i = 0; i < ScorchCount && Assets->ScorchMaterial; ++i)
	{
		UDecalComponent* D = NewObject<UDecalComponent>(this);
		D->SetDecalMaterial(Assets->ScorchMaterial);
		D->DecalSize = FVector(40.f, 200.f, 200.f);
		D->SetVisibility(false);
		D->SetupAttachment(RootComponent);
		D->SetUsingAbsoluteLocation(true);
		D->SetUsingAbsoluteRotation(true);
		D->RegisterComponent();
		Scorches.Add(D);
	}
	for (int32 i = 0; i < BlastCount; ++i)
	{
		UPointLightComponent* L = NewObject<UPointLightComponent>(this);
		L->SetMobility(EComponentMobility::Movable);
		L->SetIntensityUnits(ELightUnits::Candelas);
		L->SetLightColor(FLinearColor(1.f, 0.55f, 0.22f));
		L->SetAttenuationRadius(3000.f);
		L->SetSourceRadius(60.f);
		L->SetCastShadows(true);
		L->SetVisibility(false);
		L->SetupAttachment(RootComponent);
		L->SetUsingAbsoluteLocation(true);
		L->RegisterComponent();
		Blasts.Add(L);
		BlastAge.Add(10.f);
		BlastPower.Add(0.f);
	}
	for (int32 i = 0; i < LightCount; ++i)
	{
		UPointLightComponent* L = NewObject<UPointLightComponent>(this);
		L->SetMobility(EComponentMobility::Movable);
		L->SetIntensityUnits(ELightUnits::Candelas);
		L->SetLightColor(FLinearColor(1.f, 0.62f, 0.28f));
		L->SetAttenuationRadius(650.f);
		L->SetCastShadows(false);
		L->SetVisibility(false);
		L->SetupAttachment(RootComponent);
		L->SetUsingAbsoluteLocation(true);
		L->RegisterComponent();
		Lights.Add(L);
		LightAge.Add(1.f);
	}
}

FBWSprite& ABWEffects::NextOf(TArray<FBWSprite>& Pool, int32& Index)
{
	Index = (Index + 1) % Pool.Num();
	return Pool[Index];
}

FBWSprite& ABWEffects::NextSprite(bool bAdditive)
{
	return bAdditive ? NextOf(Glows, GlowIndex) : NextOf(Smokes, SmokeIndex);
}

void ABWEffects::Launch(FBWSprite& S, const FVector& Location, const FVector& Velocity, float Life, float SizeStart, float SizeEnd, float Opacity, const FLinearColor& Colour)
{
	S.Location = Location;
	S.Velocity = Velocity;
	S.Age = 0.f;
	S.Life = Life;
	S.SizeStart = SizeStart;
	S.SizeEnd = SizeEnd;
	S.Opacity = Opacity;
	S.Drag = 3.f;
	S.Gravity = 0.f;
	S.Roll = FMath::FRandRange(0.f, 360.f);
	S.RollSpeed = FMath::FRandRange(-40.f, 40.f);
	S.Frames = 0;
	S.bHold = false;
	if (S.Material)
	{
		S.Material->SetVectorParameterValue(TEXT("Colour"), Colour);
		S.Material->SetScalarParameterValue(TEXT("Frame"), (float)FMath::RandHelper(4));
	}
}

void ABWEffects::MuzzleFlash(const FTransform& Muzzle, float Scale, bool bSuppressed)
{
	if (!Glows.Num() || !Smokes.Num()) { return; }
	const FVector At = Muzzle.GetLocation();
	const FVector Forward = Muzzle.GetUnitAxis(EAxis::X);
	if (!bSuppressed)
	{
		Launch(NextSprite(true), At + Forward * 5.f * Scale, Forward * 60.f, 0.045f, 20.f * Scale, 30.f * Scale, 1.f, FLinearColor(1.f, 0.72f, 0.38f) * 26.f);
		Launch(NextSprite(true), At + Forward * 15.f * Scale, Forward * 80.f, 0.038f, 12.f * Scale, 19.f * Scale, 1.f, FLinearColor(1.f, 0.58f, 0.24f) * 18.f);
		if (Lights.Num())
		{
			LightIndex = (LightIndex + 1) % Lights.Num();
			Lights[LightIndex]->SetWorldLocation(At + Forward * 12.f);
			Lights[LightIndex]->SetIntensity(18.f * Scale);
			Lights[LightIndex]->SetVisibility(true);
			LightAge[LightIndex] = 0.f;
		}
	}
	FBWSprite& Smoke = NextSprite(false);
	Launch(Smoke, At + Forward * 8.f, Forward * 130.f + FVector(0.f, 0.f, 25.f), 0.55f, 6.f * Scale, 34.f * Scale, bSuppressed ? 0.05f : 0.08f, FLinearColor(0.55f, 0.55f, 0.56f));
	Smoke.Drag = 5.f;
}

void ABWEffects::Tracer(const FVector& From, const FVector& To)
{
	const float Distance = FVector::Dist(From, To);
	if (!Tracers.Num() || Distance < 300.f) { return; }
	TracerIndex = (TracerIndex + 1) % Tracers.Num();
	FBWTracer& T = Tracers[TracerIndex];
	T.Start = From;
	T.End = To;
	T.Length = Distance;
	T.Travelled = FMath::FRandRange(0.f, 250.f);
	T.bActive = true;
	T.Mesh->SetWorldRotation((To - From).Rotation());
}

void ABWEffects::Impact(const FHitResult& Hit, const FVector& ShotDirection, EBWSurface Surface)
{
	if (!Glows.Num() || !Smokes.Num()) { return; }
	const FVector P = Hit.ImpactPoint;
	const FVector N = Hit.ImpactNormal;
	const FVector Bounce = FMath::GetReflectionVector(ShotDirection, N);

	if (Surface == EBWSurface::Flesh)
	{
		for (int32 i = 0; i < 3; ++i)
		{
			FBWSprite& S = NextSprite(false);
			Launch(S, P, (ShotDirection * 90.f + FMath::VRand() * 55.f), 0.42f, 5.f, 24.f, 0.5f, FLinearColor(0.13f, 0.012f, 0.01f));
			S.Gravity = 220.f;
		}
		return;
	}

	const bool bMetal = Surface == EBWSurface::Metal;
	const int32 Sparks = bMetal ? 7 : 2;
	for (int32 i = 0; i < Sparks; ++i)
	{
		FBWSprite& S = NextSprite(true);
		const FVector Dir = (Bounce * 0.6f + N * 0.5f + FMath::VRand() * 0.75f).GetSafeNormal();
		Launch(S, P + N * 1.5f, Dir * FMath::FRandRange(250.f, 850.f), FMath::FRandRange(0.12f, 0.36f), 1.7f, 0.5f, 1.f, FLinearColor(1.f, 0.55f, 0.18f) * 22.f);
		S.Gravity = 980.f;
		S.Drag = 1.6f;
	}
	const FLinearColor Dust = bMetal ? FLinearColor(0.34f, 0.33f, 0.32f) : FLinearColor(0.46f, 0.43f, 0.39f);
	for (int32 i = 0; i < (bMetal ? 1 : 4); ++i)
	{
		FBWSprite& S = NextSprite(false);
		Launch(S, P + N * 3.f, (N * FMath::FRandRange(60.f, 230.f) + FMath::VRand() * 50.f), FMath::FRandRange(0.5f, 1.05f), 5.f, bMetal ? 22.f : 44.f, bMetal ? 0.16f : 0.34f, Dust);
		S.Gravity = 60.f;
		S.Drag = 4.5f;
	}

	if (Holes.Num())
	{
		HoleIndex = (HoleIndex + 1) % Holes.Num();
		UDecalComponent* D = Holes[HoleIndex];
		FRotator Rotation = (-N).Rotation();
		Rotation.Roll = FMath::FRandRange(0.f, 360.f);
		const float Size = FMath::FRandRange(4.2f, 6.2f) * (bMetal ? 0.8f : 1.2f);
		D->DecalSize = FVector(5.f, Size, Size);
		D->SetWorldLocationAndRotation(P, Rotation);
		D->SetVisibility(true);
		D->MarkRenderStateDirty();
	}
}

void ABWEffects::EjectCasing(const FTransform& Port, const FVector& InheritedVelocity)
{
	if (!Casings.Num()) { return; }
	CasingIndex = (CasingIndex + 1) % Casings.Num();
	FBWCasing& C = Casings[CasingIndex];
	const FVector At = Port.GetLocation();
	C.Velocity = InheritedVelocity + Port.TransformVectorNoScale(FVector(FMath::FRandRange(-50.f, 20.f), FMath::FRandRange(170.f, 250.f), FMath::FRandRange(110.f, 190.f)));
	C.Spin = FRotator(FMath::FRandRange(-900.f, 900.f), FMath::FRandRange(-900.f, 900.f), FMath::FRandRange(-900.f, 900.f));
	C.Life = 2.5f;
	C.Bounces = 0;
	FHitResult Floor;
	C.FloorZ = GetWorld()->LineTraceSingleByChannel(Floor, At, At - FVector(0.f, 0.f, 400.f), ECC_Visibility) ? Floor.ImpactPoint.Z + 0.6f : At.Z - 400.f;
	C.Mesh->SetWorldLocationAndRotation(At, Port.GetRotation());
	C.Mesh->SetVisibility(true);
}

void ABWEffects::Dust(const FVector& Location, float Scale)
{
	if (!Smokes.Num()) { return; }
	for (int32 i = 0; i < 3; ++i)
	{
		FBWSprite& S = NextSprite(false);
		Launch(S, Location + FMath::VRand() * 8.f * Scale, FMath::VRand() * 45.f + FVector(0.f, 0.f, 20.f), 0.7f, 10.f * Scale, 48.f * Scale, 0.14f, FLinearColor(0.44f, 0.41f, 0.37f));
	}
}

void ABWEffects::Trail(const FVector& At)
{
	if (!Smokes.Num() || !Glows.Num()) { return; }
	Launch(NextSprite(true), At, FVector::ZeroVector, 0.07f, 34.f, 16.f, 1.f, FLinearColor(1.f, 0.55f, 0.2f) * 9.f);
	FBWSprite& S = NextSprite(false);
	Launch(S, At + FMath::VRand() * 4.f, FMath::VRand() * 14.f, FMath::FRandRange(0.8f, 1.2f), 14.f, 62.f, 0.34f, FLinearColor(0.40f, 0.40f, 0.40f));
	S.RollSpeed = FMath::FRandRange(-40.f, 40.f);
}

void ABWEffects::Explosion(const FVector& At, float Scale)
{
	if (!Glows.Num() || !Smokes.Num() || !Booms.Num()) { return; }
	const float Rich = UBWSettings::Get() ? UBWSettings::Get()->GetEffectsDetail() : 1.f;
	const FVector Middle = At + FVector(0.f, 0.f, 45.f * Scale);

	// The flash, over in a blink.
	Launch(NextSprite(true), Middle, FVector::ZeroVector, 0.10f, 260.f * Scale, 420.f * Scale, 1.f, FLinearColor(1.f, 0.74f, 0.42f) * 60.f);

	// Rolling fire and smoke, filmed from a fluid simulation.
	const int32 Balls = Scale > 1.2f ? 4 : 2;
	for (int32 i = 0; i < Balls; ++i)
	{
		FBWSprite& S = NextOf(Booms, BoomIndex);
		const FVector Off = i == 0 ? FVector::ZeroVector : FVector(FMath::FRandRange(-90.f, 90.f), FMath::FRandRange(-90.f, 90.f), FMath::FRandRange(0.f, 70.f)) * Scale;
		const float Size = (i == 0 ? 640.f : FMath::FRandRange(380.f, 520.f)) * Scale;
		Launch(S, Middle + Off + FVector(0.f, 0.f, Size * 0.14f), FVector(0.f, 0.f, 70.f * Scale), FMath::FRandRange(1.5f, 1.9f) * FMath::Sqrt(Scale), Size * 0.72f, Size, 1.f, FLinearColor::White);
		S.Frames = FilmFrames;
		S.Roll = FMath::FRandRange(-22.f, 22.f);
		S.RollSpeed = FMath::FRandRange(-5.f, 5.f);
		S.Drag = 1.6f;
	}

	// Sparks thrown clear.
	for (int32 i = 0; i < FMath::RoundToInt(22.f * Rich); ++i)
	{
		FBWSprite& S = NextSprite(true);
		const FVector Dir = (FMath::VRand() + FVector(0.f, 0.f, 0.65f)).GetSafeNormal();
		Launch(S, Middle, Dir * FMath::FRandRange(700.f, 2100.f) * FMath::Sqrt(Scale), FMath::FRandRange(0.35f, 0.95f), 4.2f, 1.2f, 1.f, FLinearColor(1.f, 0.50f, 0.16f) * 30.f);
		S.Gravity = 980.f;
		S.Drag = 1.3f;
	}

	// Dust driven out along the ground, then a haze that hangs about.
	const int32 Puffs = FMath::RoundToInt(12.f * Rich);
	for (int32 i = 0; i < Puffs; ++i)
	{
		const float A = UE_TWO_PI * i / Puffs + FMath::FRandRange(-0.2f, 0.2f);
		FBWSprite& S = NextSprite(false);
		Launch(S, At + FVector(0.f, 0.f, 18.f), FVector(FMath::Cos(A), FMath::Sin(A), 0.12f) * FMath::FRandRange(700.f, 1100.f) * Scale, FMath::FRandRange(1.1f, 1.9f), 50.f * Scale, 260.f * Scale, 0.36f, FLinearColor(0.42f, 0.38f, 0.33f));
		S.Drag = 3.6f;
	}
	for (int32 i = 0; i < FMath::RoundToInt(6.f * Rich); ++i)
	{
		FBWSprite& S = NextSprite(false);
		Launch(S, Middle + FMath::VRand() * 80.f * Scale, FVector(FMath::FRandRange(-40.f, 40.f), FMath::FRandRange(-40.f, 40.f), FMath::FRandRange(60.f, 150.f)), FMath::FRandRange(3.f, 4.6f), 140.f * Scale, 420.f * Scale, 0.30f, FLinearColor(0.10f, 0.095f, 0.09f));
		S.Drag = 0.8f;
		S.RollSpeed = FMath::FRandRange(-12.f, 12.f);
	}

	// Bits that bounce.
	FHitResult Floor;
	const bool bFloor = GetWorld()->LineTraceSingleByChannel(Floor, At + FVector(0.f, 0.f, 60.f), At - FVector(0.f, 0.f, 300.f), ECC_Visibility);
	for (int32 i = 0; i < FMath::RoundToInt((Scale > 1.2f ? 18.f : 10.f) * Rich) && Chunks.Num(); ++i)
	{
		ChunkIndex = (ChunkIndex + 1) % Chunks.Num();
		FBWCasing& C = Chunks[ChunkIndex];
		C.Velocity = (FMath::VRand() * FVector(1.f, 1.f, 0.5f) + FVector(0.f, 0.f, 0.75f)).GetSafeNormal() * FMath::FRandRange(450.f, 1150.f) * FMath::Sqrt(Scale);
		C.Spin = FRotator(FMath::FRandRange(-700.f, 700.f), FMath::FRandRange(-700.f, 700.f), FMath::FRandRange(-700.f, 700.f));
		C.Life = FMath::FRandRange(3.5f, 6.f);
		C.Bounces = 0;
		C.Size = FMath::FRandRange(0.35f, 1.1f) * Scale;
		C.FloorZ = (bFloor ? Floor.ImpactPoint.Z : At.Z) + 1.5f;
		C.Mesh->SetWorldScale3D(FVector(C.Size));
		C.Mesh->SetWorldLocationAndRotation(Middle, FMath::VRand().Rotation());
		C.Mesh->SetVisibility(true);
	}

	if (bFloor && Scorches.Num())
	{
		ScorchIndex = (ScorchIndex + 1) % Scorches.Num();
		UDecalComponent* D = Scorches[ScorchIndex];
		FRotator Rotation = (-Floor.ImpactNormal).Rotation();
		Rotation.Roll = FMath::FRandRange(0.f, 360.f);
		const float Size = 210.f * Scale * FMath::FRandRange(0.9f, 1.15f);
		D->DecalSize = FVector(45.f, Size, Size);
		D->SetWorldLocationAndRotation(Floor.ImpactPoint, Rotation);
		D->SetVisibility(true);
		D->MarkRenderStateDirty();
	}
	if (Blasts.Num())
	{
		BlastIndex = (BlastIndex + 1) % Blasts.Num();
		Blasts[BlastIndex]->SetWorldLocation(Middle + FVector(0.f, 0.f, 60.f));
		Blasts[BlastIndex]->SetLightColor(FLinearColor(1.f, 0.55f, 0.22f));
		Blasts[BlastIndex]->SetCastShadows(Rich > 0.9f);
		Blasts[BlastIndex]->SetVisibility(true);
		BlastAge[BlastIndex] = 0.f;
		BlastPower[BlastIndex] = 420.f * Scale;
	}
}

void ABWEffects::Flame(const FVector& At, float Scale)
{
	if (!Flames.Num()) { return; }
	FBWSprite& S = NextOf(Flames, FlameIndex);
	const float Size = FMath::FRandRange(120.f, 190.f) * Scale;
	Launch(S, At + FVector(0.f, 0.f, Size * 0.3f), FVector(0.f, 0.f, 65.f), 0.75f, Size * 0.75f, Size, 1.f, FLinearColor::White);
	S.Frames = 26;
	S.FirstFrame = (float)FMath::RandHelper(FilmFrames);
	S.Roll = FMath::FRandRange(-8.f, 8.f);
	S.RollSpeed = 0.f;
	S.Drag = 0.4f;
}

void ABWEffects::BlackSmoke(const FVector& At, float Scale)
{
	if (!Smokes.Num()) { return; }
	FBWSprite& S = NextSprite(false);
	Launch(S, At + FMath::VRand() * 25.f, FVector(FMath::FRandRange(-20.f, 45.f), FMath::FRandRange(-20.f, 30.f), FMath::FRandRange(170.f, 240.f)), FMath::FRandRange(2.8f, 4.f), 70.f * Scale, 380.f * Scale, 0.55f, FLinearColor(0.028f, 0.027f, 0.026f));
	S.Drag = 0.35f;
	S.RollSpeed = FMath::FRandRange(-22.f, 22.f);
}

void ABWEffects::Cloud(const FVector& At, float Size)
{
	if (!Clouds.Num()) { return; }
	FBWSprite& S = NextOf(Clouds, CloudIndex);
	const float Shade = FMath::FRandRange(0.86f, 1.05f);
	Launch(S, At, FVector(FMath::FRandRange(-14.f, 14.f), FMath::FRandRange(-14.f, 14.f), FMath::FRandRange(2.f, 16.f)), FMath::FRandRange(3.3f, 4.1f), Size * 0.72f, Size, 0.96f, FLinearColor(0.50f, 0.51f, 0.52f) * Shade);
	S.Drag = 0.2f;
	S.RollSpeed = FMath::FRandRange(-9.f, 9.f);
	S.bHold = true;
}

void ABWEffects::Blink(const FVector& At, const FLinearColor& Colour, float Size)
{
	if (Glows.Num()) { Launch(NextSprite(true), At, FVector::ZeroVector, 0.16f, Size, Size * 0.6f, 1.f, Colour * 14.f); }
}

void ABWEffects::WhiteFlash(const FVector& At)
{
	if (!Glows.Num() || !Smokes.Num()) { return; }
	const FVector Middle = At + FVector(0.f, 0.f, 12.f);
	Launch(NextSprite(true), Middle, FVector::ZeroVector, 0.20f, 520.f, 900.f, 1.f, FLinearColor(0.92f, 0.96f, 1.f) * 110.f);
	Launch(NextSprite(true), Middle, FVector::ZeroVector, 0.45f, 90.f, 260.f, 1.f, FLinearColor(1.f, 0.96f, 0.88f) * 50.f);
	for (int32 i = 0; i < 14; ++i)
	{
		FBWSprite& S = NextSprite(true);
		Launch(S, Middle, (FMath::VRand() + FVector(0.f, 0.f, 0.5f)).GetSafeNormal() * FMath::FRandRange(300.f, 1100.f), FMath::FRandRange(0.25f, 0.6f), 3.6f, 1.f, 1.f, FLinearColor(1.f, 0.95f, 0.85f) * 34.f);
		S.Gravity = 980.f;
		S.Drag = 2.f;
	}
	for (int32 i = 0; i < 4; ++i)
	{
		FBWSprite& S = NextSprite(false);
		Launch(S, Middle, FMath::VRand() * 60.f + FVector(0.f, 0.f, 50.f), FMath::FRandRange(1.6f, 2.6f), 30.f, 190.f, 0.26f, FLinearColor(0.75f, 0.75f, 0.76f));
		S.Drag = 1.6f;
	}
	if (Blasts.Num())
	{
		BlastIndex = (BlastIndex + 1) % Blasts.Num();
		Blasts[BlastIndex]->SetWorldLocation(Middle + FVector(0.f, 0.f, 30.f));
		Blasts[BlastIndex]->SetLightColor(FLinearColor(0.92f, 0.96f, 1.f));
		Blasts[BlastIndex]->SetCastShadows(false);
		Blasts[BlastIndex]->SetVisibility(true);
		BlastAge[BlastIndex] = 0.f;
		BlastPower[BlastIndex] = 900.f;
	}
}

void ABWEffects::Thump(const FVector& At)
{
	if (!Glows.Num() || !Smokes.Num()) { return; }
	const FVector Middle = At + FVector(0.f, 0.f, 15.f);
	Launch(NextSprite(true), Middle, FVector::ZeroVector, 0.10f, 150.f, 330.f, 1.f, FLinearColor(1.f, 0.82f, 0.55f) * 36.f);
	for (int32 i = 0; i < 12; ++i)
	{
		const float A = UE_TWO_PI * i / 12.f + FMath::FRandRange(-0.2f, 0.2f);
		FBWSprite& S = NextSprite(false);
		Launch(S, Middle, FVector(FMath::Cos(A), FMath::Sin(A), 0.15f) * FMath::FRandRange(520.f, 820.f), FMath::FRandRange(0.7f, 1.3f), 36.f, 180.f, 0.34f, FLinearColor(0.50f, 0.48f, 0.45f));
		S.Drag = 4.2f;
		FBWSprite& G = NextSprite(true);
		Launch(G, Middle, (FMath::VRand() + FVector(0.f, 0.f, 0.8f)).GetSafeNormal() * FMath::FRandRange(400.f, 1000.f), FMath::FRandRange(0.2f, 0.5f), 3.2f, 1.f, 1.f, FLinearColor(1.f, 0.6f, 0.25f) * 22.f);
		G.Gravity = 980.f;
	}
}

void ABWEffects::FireBurst(const FVector& At)
{
	if (!Glows.Num() || !Smokes.Num() || !Flames.Num()) { return; }
	Launch(NextSprite(true), At + FVector(0.f, 0.f, 50.f), FVector::ZeroVector, 0.18f, 190.f, 380.f, 1.f, FLinearColor(1.f, 0.48f, 0.14f) * 16.f);
	for (int32 i = 0; i < 9; ++i) { Flame(At + FVector(FMath::FRandRange(-150.f, 150.f), FMath::FRandRange(-150.f, 150.f), FMath::FRandRange(0.f, 40.f)), FMath::FRandRange(0.9f, 1.5f)); }
	for (int32 i = 0; i < 12; ++i)
	{
		FBWSprite& S = NextSprite(true);
		Launch(S, At + FVector(0.f, 0.f, 20.f), (FMath::VRand() + FVector(0.f, 0.f, 0.7f)).GetSafeNormal() * FMath::FRandRange(250.f, 750.f), FMath::FRandRange(0.4f, 0.9f), 4.5f, 1.4f, 1.f, FLinearColor(1.f, 0.42f, 0.10f) * 18.f);
		S.Gravity = 980.f;
	}
	for (int32 i = 0; i < 3; ++i) { BlackSmoke(At + FVector(0.f, 0.f, 90.f), 0.7f); }
}

void ABWEffects::ClearDecals()
{
	for (UDecalComponent* D : Scorches) { D->SetVisibility(false); }
	for (UDecalComponent* D : Holes) { D->SetVisibility(false); }
}

void ABWEffects::TickBits(TArray<FBWCasing>& Pool, float DeltaSeconds)
{
	for (FBWCasing& C : Pool)
	{
		if (C.Life <= 0.f) { continue; }
		C.Life -= DeltaSeconds;
		if (C.Life <= 0.f)
		{
			C.Mesh->SetVisibility(false);
			continue;
		}
		if (C.Bounces > 3) { continue; }
		C.Velocity.Z -= 980.f * DeltaSeconds;
		FVector At = C.Mesh->GetComponentLocation() + C.Velocity * DeltaSeconds;
		if (At.Z < C.FloorZ && C.Velocity.Z < 0.f)
		{
			At.Z = C.FloorZ;
			C.Velocity *= FVector(0.5f, 0.5f, -0.35f);
			C.Spin *= 0.5f;
			++C.Bounces;
		}
		C.Mesh->SetWorldLocationAndRotation(At, C.Mesh->GetComponentQuat() * (C.Spin * DeltaSeconds).Quaternion());
	}
}

void ABWEffects::Tick(float DeltaSeconds)
{
	BW_TIME(EffectsTick);
	Super::Tick(DeltaSeconds);

	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
	const FVector Eye = Camera ? Camera->GetCameraLocation() : FVector::ZeroVector;

	auto TickPool = [&](TArray<FBWSprite>& Pool)
	{
		for (FBWSprite& S : Pool)
		{
			if (S.Life <= 0.f) { continue; }
			S.Age += DeltaSeconds;
			if (S.Age >= S.Life)
			{
				S.Life = 0.f;
				S.Mesh->SetVisibility(false);
				continue;
			}
			S.Velocity *= FMath::Exp(-S.Drag * DeltaSeconds);
			S.Velocity.Z -= S.Gravity * DeltaSeconds;
			S.Location += S.Velocity * DeltaSeconds;
			S.Roll += S.RollSpeed * DeltaSeconds;
			const float T = S.Age / S.Life;
			const float Size = FMath::Lerp(S.SizeStart, S.SizeEnd, FMath::InterpEaseOut(0.f, 1.f, T, 2.f));
			// The quad's face looks down +X; its mesh is 1 cm across.
			FQuat Face = (Eye - S.Location).ToOrientationQuat() * FQuat(FVector::ForwardVector, FMath::DegreesToRadians(S.Roll));
			S.Mesh->SetWorldTransform(FTransform(Face, S.Location, FVector(1.f, Size, Size)));
			if (S.Material)
			{
				// Film strips fade by themselves, apart from flames, which are cut out of a longer film.
				const bool bFilm = S.Frames > 0;
				const bool bCut = bFilm && S.Frames < FilmFrames;
				S.Material->SetScalarParameterValue(TEXT("Opacity"), S.Opacity * (bCut ? FMath::Sin(T * UE_PI) : bFilm ? FMath::Clamp((1.f - T) * 6.f, 0.f, 1.f) : S.bHold ? FMath::Clamp(T * 5.f, 0.f, 1.f) * FMath::Clamp((1.f - T) * 2.6f, 0.f, 1.f) : FMath::Square(1.f - T)));
				if (bFilm) { S.Material->SetScalarParameterValue(TEXT("Frame"), FMath::Fmod(S.FirstFrame + T * (bCut ? S.Frames : FilmFrames - 1.01f), (float)FilmFrames)); }
			}
			S.Mesh->SetVisibility(true);
		}
	};
	TickPool(Glows);
	TickPool(Smokes);
	TickPool(Clouds);
	TickPool(Booms);
	TickPool(Flames);

	for (FBWTracer& T : Tracers)
	{
		if (!T.bActive) { continue; }
		T.Travelled += TracerSpeed * DeltaSeconds;
		const float Tail = FMath::Clamp(T.Travelled - 420.f, 0.f, T.Length);
		const float Head = FMath::Clamp(T.Travelled, 0.f, T.Length);
		if (Tail >= T.Length)
		{
			T.bActive = false;
			T.Mesh->SetVisibility(false);
			continue;
		}
		const FVector Dir = (T.End - T.Start) / T.Length;
		T.Mesh->SetWorldLocation(T.Start + Dir * (Tail + Head) * 0.5f);
		T.Mesh->SetWorldScale3D(FVector(FMath::Max(Head - Tail, 1.f), 1.1f, 1.1f));
		T.Mesh->SetVisibility(true);
	}

	TickBits(Casings, DeltaSeconds);
	TickBits(Chunks, DeltaSeconds);

	for (int32 i = 0; i < Blasts.Num(); ++i)
	{
		if (!Blasts[i]->IsVisible()) { continue; }
		BlastAge[i] += DeltaSeconds;
		const float Glow = FMath::Exp(-BlastAge[i] * 7.5f);
		if (Glow < 0.02f) { Blasts[i]->SetVisibility(false); }
		else { Blasts[i]->SetIntensity(BlastPower[i] * Glow); }
	}
	for (int32 i = 0; i < Lights.Num(); ++i)
	{
		LightAge[i] += DeltaSeconds;
		if (LightAge[i] > 0.045f && Lights[i]->IsVisible()) { Lights[i]->SetVisibility(false); }
	}
}
