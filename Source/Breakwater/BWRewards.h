#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BWTypes.h"
#include "BWRewards.generated.h"

class ABWCharacter;
class UAudioComponent;
class UStaticMeshComponent;

/** Two jets and six bombs along a line. Roofs stop them. */
UCLASS()
class BREAKWATER_API ABWAirstrike : public AActor
{
	GENERATED_BODY()

public:
	ABWAirstrike();
	virtual void Tick(float DeltaSeconds) override;
	/** Way is level: the direction the jets fly. */
	void Begin(ABWCharacter* InCaller, const FVector& InTarget, const FVector& InWay);

	const FVector& GetTarget() const { return Target; }
	ABWCharacter* GetCaller() const { return Caller.Get(); }
	/** The middle of each bomb's fall, before finding out what is under it. */
	static FVector BombAt(const FVector& Middle, const FVector& Along, int32 Index) { return Middle + Along * ((Index - (Bombs - 1) * 0.5f) * Spacing); }

	static constexpr int32 Bombs = 6;
	static constexpr float Spacing = 480.f;
	static constexpr float Warning = 3.2f;			// seconds from the call to the first bomb
	static constexpr float Height = 5200.f;

private:
	UPROPERTY(VisibleAnywhere, Category = "Breakwater") TArray<TObjectPtr<UStaticMeshComponent>> Jets;
	TWeakObjectPtr<ABWCharacter> Caller;
	FVector Target = FVector::ZeroVector;
	FVector Way = FVector::ForwardVector;
	float Clock = 0.f;
	int32 Dropped = 0;
	bool bHeard = false;
};

/** A small drone that finds its own way to somebody and goes off. It can be shot down. */
UCLASS()
class BREAKWATER_API ABWDrone : public AActor
{
	GENERATED_BODY()

public:
	ABWDrone();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;
	void Begin(ABWCharacter* InCaller, float Delay);
	void Damage(float Amount);
	ABWCharacter* GetCaller() const { return Caller.Get(); }
	ABWCharacter* GetPrey() const { return Prey.Get(); }

	static constexpr float Cruise = 640.f;
	static constexpr float Dive = 1150.f;
	static constexpr float Lasts = 26.f;

private:
	void Choose();
	void GoOff();

	UPROPERTY(VisibleAnywhere, Category = "Breakwater") TObjectPtr<UStaticMeshComponent> Shell;
	UPROPERTY() TObjectPtr<UAudioComponent> Buzz;
	TWeakObjectPtr<ABWCharacter> Caller;
	TWeakObjectPtr<ABWCharacter> Prey;
	TArray<FVector> Path;
	int32 PathIndex = 0;
	FVector Velocity = FVector::ZeroVector;
	float Health = 45.f;
	float Age = 0.f;
	float StartAt = 0.f;
	float NextChoice = 0.f;
	float NextBeep = 0.f;
	bool bDiving = false;
	bool bGone = false;
};
