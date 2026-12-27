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

	static ABWYard* Get(const UObject* WorldContext);

protected:
	virtual void OnConstruction(const FTransform& Transform) override;

	/** Invisible walls round the edge. They stop people, not bullets. */
	UPROPERTY() TArray<TObjectPtr<UBoxComponent>> Walls;
};

/**
 * A small walkability grid with A* on top, built by probing the level when a match starts.
 * It means the bots need no baked navigation: move the containers around in the editor and it just works.
 */
UCLASS()
class BREAKWATER_API UBWNavGrid : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	void Build(const FVector2D& HalfExtent);
	bool IsBuilt() const { return Cells.Num() > 0; }

	bool FindPath(const FVector& From, const FVector& To, TArray<FVector>& OutPath) const;
	bool Nearest(const FVector& Point, FVector& OutPoint, float MaxDistance = 400.f) const;
	bool RandomNear(const FVector& Centre, float MinRadius, float MaxRadius, FVector& OutPoint) const;
	bool CanWalkStraight(const FVector& From, const FVector& To) const;
	int32 WalkableCount() const { return Walkable; }

private:
	struct FCell
	{
		float Height = 0.f;
		uint8 bOpen : 1;
		uint8 Clearance : 7;	// how many cells to the nearest obstacle, capped
		FCell() : bOpen(false), Clearance(0) {}
	};

	static constexpr float CellSize = 50.f;
	int32 SizeX = 0;
	int32 SizeY = 0;
	int32 Walkable = 0;
	FVector2D Origin = FVector2D::ZeroVector;
	TArray<FCell> Cells;

	int32 Index(int32 X, int32 Y) const { return Y * SizeX + X; }
	bool Inside(int32 X, int32 Y) const { return X >= 0 && Y >= 0 && X < SizeX && Y < SizeY; }
	bool Open(int32 X, int32 Y) const { return Inside(X, Y) && Cells[Index(X, Y)].bOpen; }
	FIntPoint ToCell(const FVector& P) const { return FIntPoint(FMath::FloorToInt((P.X - Origin.X) / CellSize), FMath::FloorToInt((P.Y - Origin.Y) / CellSize)); }
	FVector ToWorld(int32 X, int32 Y) const { return FVector(Origin.X + (X + 0.5f) * CellSize, Origin.Y + (Y + 0.5f) * CellSize, Cells[Index(X, Y)].Height); }
	bool Step(int32 X0, int32 Y0, int32 X1, int32 Y1) const;
	int32 NearestOpen(const FVector& P, float MaxDistance) const;
};
