#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "BWTypes.h"
#include "BWYard.generated.h"

class UBoxComponent;

/** A box drawn on the minimap. */
USTRUCT(BlueprintType)
struct FBWMapBlock
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere) FVector2D Centre = FVector2D::ZeroVector;
	UPROPERTY(EditAnywhere) FVector2D HalfSize = FVector2D(50.f, 50.f);
	UPROPERTY(EditAnywhere) float Yaw = 0.f;
	UPROPERTY(EditAnywhere) bool bTall = true;
	UPROPERTY(EditAnywhere) float Low = -100000.f;		// only shown to somebody between these heights
	UPROPERTY(EditAnywhere) float High = 100000.f;
};

/** Describes a map: its edges, where fights happen, where people spawn and what the minimap shows. */
UCLASS()
class BREAKWATER_API ABWYard : public AActor
{
	GENERATED_BODY()

public:
	ABWYard();

	UPROPERTY(EditAnywhere, Category = "Yard") FVector2D HalfExtent = FVector2D(3000.f, 2300.f);
	UPROPERTY(EditAnywhere, Category = "Yard") TArray<FVector> Hotspots;
	UPROPERTY(EditAnywhere, Category = "Yard") TArray<FTransform> Spawns;
	UPROPERTY(EditAnywhere, Category = "Yard") TArray<FTransform> Quads;		// where vehicles you can drive are parked
	UPROPERTY(EditAnywhere, Category = "Yard") TArray<EBWRide> RideKinds;		// what each of them is; a quad bike if this is short
	UPROPERTY(EditAnywhere, Category = "Yard") TArray<FBWMapBlock> Blocks;
	UPROPERTY(EditAnywhere, Category = "Yard") FTransform MenuCamera;
	UPROPERTY(EditAnywhere, Category = "Yard") float Ceiling = 150.f;			// where the bots' grid starts looking down from
	UPROPERTY(EditAnywhere, Category = "Yard") float Abyss = -2000.f;			// anyone below this is gone
	UPROPERTY(EditAnywhere, Category = "Yard") bool bSea = false;				// and goes with a splash

	static ABWYard* Get(const UObject* WorldContext);

protected:
	virtual void OnConstruction(const FTransform& Transform) override;

	/** Invisible walls round the edge. They stop people, not bullets. */
	UPROPERTY() TArray<TObjectPtr<UBoxComponent>> Walls;
};

/**
 * A small walkability grid with A* on top, built by probing the level when a match starts.
 * It means the bots need no baked navigation: move the containers around in the editor and it just works.
 * Each square can hold several floors, one above another, joined by stairs and slopes.
 */
UCLASS()
class BREAKWATER_API UBWNavGrid : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** Ceiling is where probing starts: above the top floor, but below any roof nobody should stand on. Seeds are places known to be good. */
	void Build(const FVector2D& HalfExtent, float Ceiling, const TArray<FTransform>& Seeds);
	bool IsBuilt() const { return Walkable > 0; }

	bool FindPath(const FVector& From, const FVector& To, TArray<FVector>& OutPath) const;
	bool Nearest(const FVector& Point, FVector& OutPoint, float MaxDistance = 400.f) const;
	bool RandomNear(const FVector& Centre, float MinRadius, float MaxRadius, FVector& OutPoint) const;
	bool CanWalkStraight(const FVector& From, const FVector& To) const;
	int32 WalkableCount() const { return Walkable; }

private:
	/** Somewhere to stand. */
	struct FSpot
	{
		float Height = 0.f;
		int32 Column = 0;
		uint8 bOpen : 1;		// can be walked to
		uint8 Clearance : 7;	// how many squares to the nearest obstacle, capped
		FSpot() : bOpen(false), Clearance(0) {}
	};

	static constexpr float CellSize = 50.f;
	static constexpr float MaxStep = 42.f;
	int32 SizeX = 0;
	int32 SizeY = 0;
	int32 Walkable = 0;
	FVector2D Origin = FVector2D::ZeroVector;
	TArray<FSpot> Spots;
	TArray<int32> First;		// where each column's spots start; one extra at the end

	// Working space for FindPath, kept between searches. Only the game thread looks for paths.
	mutable TArray<float> Cost;
	mutable TArray<int32> Parent;
	mutable TBitArray<> Settled;
	mutable TArray<int32> Touched;

	bool Inside(int32 X, int32 Y) const { return X >= 0 && Y >= 0 && X < SizeX && Y < SizeY; }
	FIntPoint ToCell(const FVector& P) const { return FIntPoint(FMath::FloorToInt((P.X - Origin.X) / CellSize), FMath::FloorToInt((P.Y - Origin.Y) / CellSize)); }
	FVector ToWorld(int32 Spot) const { const FSpot& S = Spots[Spot]; return FVector(Origin.X + (S.Column % SizeX + 0.5f) * CellSize, Origin.Y + (S.Column / SizeX + 0.5f) * CellSize, S.Height); }
	/** The spot one square over, if a person can get there in a stride. */
	int32 Neighbour(int32 Spot, int32 DX, int32 DY) const;
	/** The same for a diagonal, which must not cut a corner. */
	int32 Stride(int32 Spot, int32 DX, int32 DY) const;
	/** How far a floor is from where somebody at this height would be standing. */
	static float Off(float Floor, float Z) { return FMath::Max(0.f, Floor - Z - 35.f) + FMath::Max(0.f, Z - 135.f - Floor); }
	int32 SpotIn(const FIntPoint& Cell, float Z, float MaxOff) const;
	int32 NearestOpen(const FVector& P, float MaxDistance) const;
};
