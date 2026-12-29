#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BWEffects.generated.h"

class UBWAssets;
class UDecalComponent;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class UStaticMeshComponent;

UENUM()
enum class EBWSurface : uint8
{
	Metal,
	Concrete,
	Flesh
};

/** One pooled camera-facing sprite. */
USTRUCT()
struct FBWSprite
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<UStaticMeshComponent> Mesh;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Material;
	FVector Location = FVector::ZeroVector;
	FVector Velocity = FVector::ZeroVector;
	float Drag = 3.f;
	float Gravity = 0.f;
	float Age = 0.f;
	float Life = 0.f;
	float SizeStart = 10.f;
	float SizeEnd = 40.f;
	float Opacity = 1.f;
	float Roll = 0.f;
	float RollSpeed = 0.f;
	bool bHold = false;			// stays thick for most of its life instead of thinning from the start
	int32 Frames = 0;			// film strip to play over its life; 0 is a still
	float FirstFrame = 0.f;
};

USTRUCT()
struct FBWTracer
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<UStaticMeshComponent> Mesh;
	FVector Start = FVector::ZeroVector;
	FVector End = FVector::ZeroVector;
	float Travelled = 0.f;
	float Length = 0.f;
	bool bActive = false;
};

USTRUCT()
struct FBWCasing
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<UStaticMeshComponent> Mesh;
	FVector Velocity = FVector::ZeroVector;
	FRotator Spin = FRotator::ZeroRotator;
	float FloorZ = 0.f;
	float Life = 0.f;
	int32 Bounces = 0;
	float Size = 1.f;
};

/** Pools every short-lived visual: muzzle flashes, smoke, sparks, tracers, brass and bullet holes. Nothing is spawned mid-fight. */
UCLASS(NotPlaceable, Transient)
class BREAKWATER_API ABWEffects : public AActor
{
	GENERATED_BODY()

public:
	ABWEffects();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	static ABWEffects* Get(const UObject* WorldContext);

	void MuzzleFlash(const FTransform& Muzzle, float Scale, bool bSuppressed);
	void Tracer(const FVector& From, const FVector& To);
	void Impact(const FHitResult& Hit, const FVector& ShotDirection, EBWSurface Surface);
	void EjectCasing(const FTransform& Port, const FVector& InheritedVelocity);
	void Dust(const FVector& Location, float Scale);
	/** What a rocket leaves behind it. */
	void Trail(const FVector& At);
	void ClearDecals();

	/** Fireball, sparks, flying bits, smoke, light and a scorch mark. Scale 1 is a hand grenade. */
	void Explosion(const FVector& At, float Scale);
	void Flame(const FVector& At, float Scale);
	void BlackSmoke(const FVector& At, float Scale);
	/** One slow, thick puff of a smoke grenade. */
	void Cloud(const FVector& At, float Size);
	/** A flash grenade: far too much light and hardly any smoke. */
	void WhiteFlash(const FVector& At);
	/** A stun grenade: a thump of dust and a ring of sparks. */
	void Thump(const FVector& At);
	/** A bottle of petrol breaking. */
	void FireBurst(const FVector& At);
	/** A little winking light. */
	void Blink(const FVector& At, const FLinearColor& Colour, float Size);

private:
	FBWSprite& NextSprite(bool bAdditive);
	FBWSprite& NextOf(TArray<FBWSprite>& Pool, int32& Index);
	void TickBits(TArray<FBWCasing>& Pool, float DeltaSeconds);
	void Launch(FBWSprite& Sprite, const FVector& Location, const FVector& Velocity, float Life, float SizeStart, float SizeEnd, float Opacity, const FLinearColor& Colour);

	UPROPERTY() TArray<FBWSprite> Glows;
	UPROPERTY() TArray<FBWSprite> Smokes;
	UPROPERTY() TArray<FBWSprite> Clouds;
	UPROPERTY() TArray<FBWSprite> Booms;
	UPROPERTY() TArray<FBWSprite> Flames;
	UPROPERTY() TArray<FBWTracer> Tracers;
	UPROPERTY() TArray<FBWCasing> Casings;
	UPROPERTY() TArray<FBWCasing> Chunks;
	UPROPERTY() TArray<TObjectPtr<UDecalComponent>> Holes;
	UPROPERTY() TArray<TObjectPtr<UDecalComponent>> Scorches;
	UPROPERTY() TArray<TObjectPtr<UPointLightComponent>> Blasts;
	UPROPERTY() TArray<TObjectPtr<UPointLightComponent>> Lights;
	TArray<float> LightAge;
	TArray<float> BlastAge;
	TArray<float> BlastPower;

	int32 GlowIndex = 0;
	int32 SmokeIndex = 0;
	int32 CloudIndex = 0;
	int32 TracerIndex = 0;
	int32 CasingIndex = 0;
	int32 HoleIndex = 0;
	int32 LightIndex = 0;
	int32 BoomIndex = 0;
	int32 FlameIndex = 0;
	int32 ChunkIndex = 0;
	int32 ScorchIndex = 0;
	int32 BlastIndex = 0;
};
