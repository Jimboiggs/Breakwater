#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "BWExplosive.h"
#include "BWQuadMotion.h"
#include "BWTrail.h"
#include "BWQuad.generated.h"

class ABWCharacter;
class UAudioComponent;
class UBoxComponent;
class USpotLightComponent;
class UStaticMeshComponent;

/** Somewhere for a passenger to stand. */
struct FBWPlaceSpec
{
	FVector Feet = FVector::ZeroVector;		// from the ground under the middle
	bool bLow = false;						// crouching
};

/** The shape and feel of one kind of vehicle. The table is in BWQuad.cpp. */
struct FBWRideSpec
{
	const TCHAR* Name = TEXT("QUAD");
	const TCHAR* Model = TEXT("Quad");		// its meshes are SM_<Model>Body and so on, its paint MI_<Model>Paint_0 upwards
	int32 Paints = 4;
	bool bAstride = true;			// sat on, rather than in
	FVector2D WheelAt[4] = { { 64.0, -43.0 }, { 64.0, 43.0 }, { -62.0, -43.0 }, { -62.0, 43.0 } };	// front left, front right, back left, back right
	float WheelFront = 29.f;		// radius
	float WheelBack = 29.f;
	FVector HullHalf = FVector(88.f, 50.f, 30.f);
	float HullHeight = 64.f;
	FVector BarsAt = FVector(38.f, 0.f, 84.f);
	FVector Column = FVector(-0.4226f, 0.f, 0.9063f);	// what the bars or the wheel turn about
	float BarsLock = 24.f;			// degrees
	FVector Seat = FVector(0.f, 0.f, 91.f);		// from the ground under the middle to the rider's capsule centre
	float Reach = 230.f;
	float CameraHeight = 135.f;
	float CameraBack = 400.f;
	float Lean = 1.f;
	float SoundPitch = 1.f;
	float Toughness = 240.f;
	float BlastScale = 1.2f;
	float Weight = 1.f;				// against other vehicles
	float Lethal = 640.f;			// anyone hit faster than this is dead
	FVector Heart = FVector(5.f, 0.f, 70.f);
	FBWQuadMotion Motion;
	TArray<FBWPlaceSpec> Places;	// for passengers
};

/** Who is driving. The turn goes up with every change, so that getting off and straight back on isn't missed. */
USTRUCT()
struct FBWSeat
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<ABWCharacter> Who = nullptr;
	UPROPERTY() uint8 Turn = 0;
};

/** Where a vehicle is and what it is doing, from the PC that moves it. */
USTRUCT()
struct FBWRidePose
{
	GENERATED_BODY()

	UPROPERTY() float Time = 0.f;		// on that PC's clock
	UPROPERTY() uint8 Turn = 0;			// whose go at the wheel this belongs to
	UPROPERTY() FVector_NetQuantize10 At = FVector::ZeroVector;
	UPROPERTY() FVector_NetQuantize Velocity = FVector::ZeroVector;
	UPROPERTY() uint16 Yaw = 0;
	UPROPERTY() uint16 Pitch = 0;
	UPROPERTY() uint16 Roll = 0;
	UPROPERTY() int8 Steer = 0;
	UPROPERTY() int8 Throttle = 0;
	UPROPERTY() bool bAirborne = false;
};

/**
 * Something to drive: a quad bike, an airport tug, a 4x4 or a truck. Walk up, get on, drive. Anyone in front of it when it is moving gets run over.
 * It is moved by FBWQuadMotion rather than the physics engine, so it always behaves the same.
 *
 * Between friends' PCs, whoever drives it moves it on their own PC, so it answers at once, and decides who it hits. The host
 * moves the ones that bots drive or nobody does, and decides who is in which. Every other PC copies, a moment behind.
 */
UCLASS()
class BREAKWATER_API ABWQuad : public ABWExplosive
{
	GENERATED_BODY()

public:
	ABWQuad();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void PreReplication(IRepChangedPropertyTracker& ChangedPropertyTracker) override;
	virtual FVector GetVelocity() const override { return FVector(Motion.VX, Motion.VY, Motion.VZ); }

	void SetHome(const FTransform& Where, EBWRide InKind, int32 PaintIndex);
	EBWRide GetKind() const { return Kind; }
	const FBWRideSpec& GetSpec() const { return SpecOf(Kind); }
	static const FBWRideSpec& SpecOf(EBWRide Which);
	virtual void Restore() override;
	void GoHome();

	/** Throttle and steering run -1 to 1. Call every frame while driving. */
	void SetControls(float InThrottle, float InSteer, bool bInHandbrake);

	bool CanMount(const ABWCharacter* Who) const;
	/** In somebody else's match this asks the host, and it happens a moment later. */
	void Mount(ABWCharacter* Who);
	/** Takes whoever is on it off, there and then. */
	void Dismount();
	ABWCharacter* GetDriver() const { return Driver.Get(); }

	// ---- Passengers. They stand on it with their guns up and go where it goes.
	static constexpr int32 MostPlaces = 4;
	/** Room for one more? Only behind somebody on your own side, or with nobody at the wheel. */
	bool CanBoard(const ABWCharacter* Who) const;
	/** The first free place, or -1. */
	int32 FreePlace() const;
	ABWCharacter* GetPassenger(int32 Which) const { return Which >= 0 && Which < MostPlaces ? Aboard[Which].Get() : nullptr; }
	/** Gets one person off, whether they drive or not. */
	void Alight(ABWCharacter* Who);
	/** Passenger to driver, if nobody is driving. */
	void TakeWheel(ABWCharacter* Who);

	// ---- Between PCs
	/** This PC is the one that moves it at the moment. */
	bool MovesHere() const;
	/** On the host: somebody on another PC would like to get on, has moved it, or has got off. */
	void AskedToMount(ABWCharacter* Who);
	void Moved(ABWCharacter* By, const FBWRidePose& New);
	void Left(ABWCharacter* By, const FBWRidePose& Last);
	FBWRidePose MakePose() const;

	/** Along the way it faces, cm/s. Negative in reverse. */
	float GetForwardSpeed() const { return Motion.Forward(); }
	float GetSpeed() const { return Motion.Speed(); }
	float GetSteer() const { return Motion.Steer; }
	float GetTopSpeed() const { return Motion.TopSpeed; }
	bool IsAirborne() const { return Motion.bAirborne; }
	const FBWQuadMotion& GetMotion() const { return Motion; }

protected:
	virtual void OnBlown() override;
	virtual void GetPanels(TArray<UStaticMeshComponent*>& Out) const override;

private:
	void Dress();
	/** Host only: puts a passenger in one of the places, or nobody. */
	void SetPlace(int32 Which, ABWCharacter* Who);
	/** Gets the passengers on this PC in line with Riders. */
	void TakePlaces();
	void PutAboard(int32 Which, ABWCharacter* Who);
	void PutAshore(int32 Which);
	void CarryPlaces(float YawBefore);
	bool IsNear(const ABWCharacter* Who, float Times) const;
	UFUNCTION() void OnRep_Riders();
	/** Host only: puts somebody at the wheel, or nobody. */
	void SetSeat(ABWCharacter* Who);
	/** Gets the people on this PC in line with Seat. */
	void TakeSeats();
	void PutOn(ABWCharacter* Who);
	void PutOff();
	void TakePose(const FBWRidePose& New);
	void Copy(float DeltaSeconds);
	UFUNCTION() void OnRep_Seat();
	UFUNCTION() void OnRep_Pose();
	UFUNCTION() void OnRep_Look();

	void Step(float Dt);
	void MoveLevel(float Dt);
	float ProbeGround(float Dt);
	void RunPeopleOver();
	void ShoveQuads();
	bool Overlaps(const ABWQuad& Other, FVector2D& OutAway, float& OutDepth) const;
	void UpdateWheels(float DeltaSeconds);
	void UpdateBeam();
	void UpdateSound(float DeltaSeconds);
	bool FindExit(const ABWCharacter* Who, bool bRightFirst, FVector& OutPlace) const;

	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Hull;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Body;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Bars;
	UPROPERTY() TObjectPtr<USpotLightComponent> Beam;		// headlights, made the first time they are wanted
	UPROPERTY(VisibleAnywhere) TArray<TObjectPtr<UStaticMeshComponent>> Wheels;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UAudioComponent> Engine;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UAudioComponent> Skid;

	UPROPERTY(ReplicatedUsing = OnRep_Look) EBWRide Kind = EBWRide::Quad;
	UPROPERTY(ReplicatedUsing = OnRep_Look) int32 Paint = 0;
	UPROPERTY(ReplicatedUsing = OnRep_Seat) FBWSeat Seat;
	UPROPERTY(ReplicatedUsing = OnRep_Riders) TObjectPtr<ABWCharacter> Riders[4] = {};		// a plain number, because the header tool needs one
	static_assert(MostPlaces == 4, "one entry in Riders for each place");
	TWeakObjectPtr<ABWCharacter> Aboard[MostPlaces];
	UPROPERTY(ReplicatedUsing = OnRep_Pose) FBWRidePose LatestPose;
	FBWRidePose LastHeard;
	FBWFollow Follow;
	int32 OwnTurn = -1;				// the last one we drove from this PC
	float CoastUntil = 0.f;			// we have just got off: keep it rolling until the host has hold of it
	FBWQuadMotion Motion;
	FTransform Home;
	TWeakObjectPtr<ABWCharacter> Driver;
	TWeakObjectPtr<ABWCharacter> LastDriver;		// still answers for the bike for a moment after jumping off
	FVector2D Shoved = FVector2D::ZeroVector;		// by other vehicles, since the last step
	float LeftAt = -100.f;
	TMap<TWeakObjectPtr<ABWCharacter>, float> Struck;

	float Throttle = 0.f;
	float SteerInput = 0.f;
	bool bHandbrake = false;
	bool bResting = false;

	float Pitch = 0.f;
	float Roll = 0.f;
	float WheelDrop[4] = {};
	float WheelSpin = 0.f;
	float Revs = 0.f;
	float NextDust = 0.f;
	float NextThud = 0.f;
};
