#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "GameFramework/Actor.h"
#include "BWTrail.h"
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
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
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
	void Prepare();
	float GetClock() const;

	UPROPERTY(VisibleAnywhere, Category = "Breakwater") TArray<TObjectPtr<UStaticMeshComponent>> Jets;
	TWeakObjectPtr<ABWCharacter> Caller;
	UPROPERTY(Replicated) FVector Target = FVector::ZeroVector;
	UPROPERTY(Replicated) FVector Way = FVector::ForwardVector;
	UPROPERTY(Replicated) float CalledAt = 0.f;		// by the host's clock
	int32 Dropped = 0;
	bool bHeard = false;
};

/** Where a drone is, for the PCs that only watch it. */
USTRUCT()
struct FBWDronePose
{
	GENERATED_BODY()

	UPROPERTY() float Time = 0.f;
	UPROPERTY() FVector_NetQuantize10 At = FVector::ZeroVector;
	UPROPERTY() FVector_NetQuantize Velocity = FVector::ZeroVector;
	UPROPERTY() FRotator Turn = FRotator::ZeroRotator;
	UPROPERTY() bool bDiving = false;
};

/** A small drone that finds its own way to somebody and goes off. It can be shot down. The host flies it. */
UCLASS()
class BREAKWATER_API ABWDrone : public AActor
{
	GENERATED_BODY()

public:
	ABWDrone();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void PreReplication(IRepChangedPropertyTracker& ChangedPropertyTracker) override;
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
	/** Moves it. False if that was the end of it. */
	bool Think(float DeltaSeconds);
	void Show();
	UFUNCTION() void OnRep_Pose();

	UPROPERTY(VisibleAnywhere, Category = "Breakwater") TObjectPtr<UStaticMeshComponent> Shell;
	UPROPERTY() TObjectPtr<UAudioComponent> Buzz;
	UPROPERTY(Replicated) TWeakObjectPtr<ABWCharacter> Caller;
	UPROPERTY(ReplicatedUsing = OnRep_Pose) FBWDronePose Pose;
	FBWFollow Follow;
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
