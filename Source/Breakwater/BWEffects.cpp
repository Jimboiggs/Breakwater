#include "BWEffects.h"
#include "BWAssets.h"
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
static constexpr int32 SmokeCount = 64;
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

	Tracers.SetNum(TracerCount);
	for (FBWTracer& T : Tracers) { T.Mesh = MakeMesh(Assets->FxTracer, Assets->TracerMaterial); }
	Casings.SetNum(CasingCount);
	for (FBWCasing& C : Casings) { C.Mesh = MakeMesh(Assets->FxCasing, nullptr); }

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

FBWSprite& ABWEffects::NextSprite(bool bAdditive)
{
	TArray<FBWSprite>& Pool = bAdditive ? Glows : Smokes;
	int32& Index = bAdditive ? GlowIndex : SmokeIndex;
	Index = (Index + 1) % Pool.Num();
	return Pool[Index];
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

void ABWEffects::ClearDecals()
{
	for (UDecalComponent* D : Holes) { D->SetVisibility(false); }
}

void ABWEffects::Tick(float DeltaSeconds)
{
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
			if (S.Material) { S.Material->SetScalarParameterValue(TEXT("Opacity"), S.Opacity * FMath::Square(1.f - T)); }
			S.Mesh->SetVisibility(true);
		}
	};
	TickPool(Glows);
	TickPool(Smokes);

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

	for (FBWCasing& C : Casings)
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

	for (int32 i = 0; i < Lights.Num(); ++i)
	{
		LightAge[i] += DeltaSeconds;
		if (LightAge[i] > 0.045f && Lights[i]->IsVisible()) { Lights[i]->SetVisibility(false); }
	}
}
