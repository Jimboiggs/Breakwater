#include "BWYard.h"
#include "Breakwater.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "Algo/Reverse.h"
#include "EngineUtils.h"

ABWYard::ABWYard()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	for (int32 i = 0; i < 4; ++i)
	{
		UBoxComponent* Wall = CreateDefaultSubobject<UBoxComponent>(*FString::Printf(TEXT("Wall%d"), i));
		Wall->SetupAttachment(RootComponent);
		Wall->SetCollisionObjectType(ECC_WorldStatic);
		Wall->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Wall->SetCollisionResponseToAllChannels(ECR_Ignore);
		Wall->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
		Wall->SetCanEverAffectNavigation(false);
		Walls.Add(Wall);
	}
}

void ABWYard::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	for (int32 i = 0; i < Walls.Num(); ++i)
	{
		if (!Walls[i]) { continue; }
		const bool bEastWest = i < 2;
		const float Side = i % 2 ? 1.f : -1.f;
		const float Thick = 60.f;
		Walls[i]->SetRelativeLocation(bEastWest ? FVector(Side * (HalfExtent.X + Thick), 0.f, 400.f) : FVector(0.f, Side * (HalfExtent.Y + Thick), 400.f));
		Walls[i]->SetBoxExtent(bEastWest ? FVector(Thick, HalfExtent.Y + 200.f, 600.f) : FVector(HalfExtent.X + 200.f, Thick, 600.f));
	}
}

ABWYard* ABWYard::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (World)
	{
		TActorIterator<ABWYard> It(World);
		if (It) { return *It; }
	}
	return nullptr;
}

void UBWNavGrid::Build(const FVector2D& HalfExtent)
{
	const double Started = FPlatformTime::Seconds();
	UWorld* World = GetWorld();
	SizeX = FMath::CeilToInt(HalfExtent.X * 2.f / CellSize);
	SizeY = FMath::CeilToInt(HalfExtent.Y * 2.f / CellSize);
	Origin = -HalfExtent;
	Cells.Reset();
	Cells.SetNum(SizeX * SizeY);
	Walkable = 0;

	const FCollisionShape Body = FCollisionShape::MakeCapsule(36.f, 84.f);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BWNavGrid), false);
	const FCollisionObjectQueryParams Solid(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_WorldDynamic));
	for (int32 Y = 0; Y < SizeY; ++Y)
	{
		for (int32 X = 0; X < SizeX; ++X)
		{
			// Start low enough to be under container roofs, so the insides count as ground too.
			const FVector Top(Origin.X + (X + 0.5f) * CellSize, Origin.Y + (Y + 0.5f) * CellSize, 150.f);
			FHitResult Hit;
			if (!World->LineTraceSingleByObjectType(Hit, Top, Top - FVector(0.f, 0.f, 260.f), Solid, Params)) { continue; }
			if (Hit.bStartPenetrating || Hit.ImpactPoint.Z > 46.f || Hit.ImpactNormal.Z < 0.7f) { continue; }
			const FVector Centre = Hit.ImpactPoint + FVector(0.f, 0.f, 84.f + 12.f);
			if (World->OverlapAnyTestByObjectType(Centre, FQuat::Identity, Solid, Body, Params)) { continue; }
			FCell& Cell = Cells[Index(X, Y)];
			Cell.bOpen = true;
			Cell.Height = Hit.ImpactPoint.Z;
			++Walkable;
		}
	}

	// Distance to the nearest obstacle, so paths keep a natural gap from walls.
	for (int32 Pass = 1; Pass <= 3; ++Pass)
	{
		for (int32 Y = 0; Y < SizeY; ++Y)
		{
			for (int32 X = 0; X < SizeX; ++X)
			{
				FCell& Cell = Cells[Index(X, Y)];
				if (!Cell.bOpen || Cell.Clearance != Pass - 1) { continue; }
				bool bEdge = false;
				for (int32 D = 0; D < 8 && !bEdge; ++D)
				{
					static constexpr int32 DX[] = { 1, -1, 0, 0, 1, 1, -1, -1 };
					static constexpr int32 DY[] = { 0, 0, 1, -1, 1, -1, 1, -1 };
					const int32 NX = X + DX[D];
					const int32 NY = Y + DY[D];
					bEdge = !Open(NX, NY) || Cells[Index(NX, NY)].Clearance < Pass - 1;
				}
				if (!bEdge) { Cell.Clearance = Pass; }
			}
		}
	}
	UE_LOG(LogBreakwater, Log, TEXT("Walkability grid: %d of %d cells open, built in %.0f ms"), Walkable, Cells.Num(), (FPlatformTime::Seconds() - Started) * 1000.0);
}

bool UBWNavGrid::Step(int32 X0, int32 Y0, int32 X1, int32 Y1) const
{
	if (!Open(X1, Y1)) { return false; }
	if (X0 != X1 && Y0 != Y1 && (!Open(X0, Y1) || !Open(X1, Y0))) { return false; }		// no cutting corners
	return FMath::Abs(Cells[Index(X0, Y0)].Height - Cells[Index(X1, Y1)].Height) < 42.f;
}

int32 UBWNavGrid::NearestOpen(const FVector& P, float MaxDistance) const
{
	const FIntPoint C = ToCell(P);
	if (Open(C.X, C.Y)) { return Index(C.X, C.Y); }
	const int32 Rings = FMath::CeilToInt(MaxDistance / CellSize);
	for (int32 R = 1; R <= Rings; ++R)
	{
		int32 Best = INDEX_NONE;
		float BestDistance = TNumericLimits<float>::Max();
		for (int32 Y = -R; Y <= R; ++Y)
		{
			for (int32 X = -R; X <= R; ++X)
			{
				if (FMath::Max(FMath::Abs(X), FMath::Abs(Y)) != R || !Open(C.X + X, C.Y + Y)) { continue; }
				const float D = FVector::DistSquared2D(ToWorld(C.X + X, C.Y + Y), P);
				if (D < BestDistance)
				{
					BestDistance = D;
					Best = Index(C.X + X, C.Y + Y);
				}
			}
		}
		if (Best != INDEX_NONE) { return Best; }
	}
	return INDEX_NONE;
}

bool UBWNavGrid::Nearest(const FVector& Point, FVector& OutPoint, float MaxDistance) const
{
	const int32 Cell = Cells.Num() ? NearestOpen(Point, MaxDistance) : INDEX_NONE;
	if (Cell == INDEX_NONE) { return false; }
	OutPoint = ToWorld(Cell % SizeX, Cell / SizeX);
	return true;
}

bool UBWNavGrid::RandomNear(const FVector& Centre, float MinRadius, float MaxRadius, FVector& OutPoint) const
{
	for (int32 Try = 0; Try < 14 && Cells.Num(); ++Try)
	{
		const float Angle = FMath::FRandRange(0.f, UE_TWO_PI);
		const float Radius = FMath::FRandRange(MinRadius, MaxRadius);
		const FIntPoint C = ToCell(Centre + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.f) * Radius);
		if (Open(C.X, C.Y))
		{
			OutPoint = ToWorld(C.X, C.Y);
			return true;
		}
	}
	return false;
}

bool UBWNavGrid::CanWalkStraight(const FVector& From, const FVector& To) const
{
	if (!Cells.Num()) { return false; }
	const float Distance = FVector::Dist2D(From, To);
	const int32 Steps = FMath::Max(1, FMath::CeilToInt(Distance / (CellSize * 0.4f)));
	FIntPoint Last = ToCell(From);
	if (!Open(Last.X, Last.Y)) { return false; }
	for (int32 i = 1; i <= Steps; ++i)
	{
		const FIntPoint C = ToCell(FMath::Lerp(From, To, (float)i / Steps));
		if (C == Last) { continue; }
		if (!Inside(C.X, C.Y) || !Step(Last.X, Last.Y, C.X, C.Y)) { return false; }
		Last = C;
	}
	return true;
}

bool UBWNavGrid::FindPath(const FVector& From, const FVector& To, TArray<FVector>& OutPath) const
{
	OutPath.Reset();
	if (!Cells.Num()) { return false; }
	const int32 Start = NearestOpen(From, 300.f);
	const int32 Goal = NearestOpen(To, 400.f);
	if (Start == INDEX_NONE || Goal == INDEX_NONE) { return false; }

	struct FNode
	{
		float Priority;
		int32 Cell;
		bool operator<(const FNode& Other) const { return Priority < Other.Priority; }
	};
	TArray<float> Cost;
	TArray<int32> Parent;
	Cost.Init(TNumericLimits<float>::Max(), Cells.Num());
	Parent.Init(INDEX_NONE, Cells.Num());
	TArray<FNode> Heap;
	const FIntPoint G(Goal % SizeX, Goal / SizeX);
	auto Estimate = [&](int32 X, int32 Y)
	{
		const int32 DX = FMath::Abs(X - G.X);
		const int32 DY = FMath::Abs(Y - G.Y);
		return (float)FMath::Max(DX, DY) + 0.4142f * FMath::Min(DX, DY);
	};
	Cost[Start] = 0.f;
	Heap.HeapPush({ 0.f, Start });

	bool bFound = false;
	while (Heap.Num())
	{
		FNode Node;
		Heap.HeapPop(Node, EAllowShrinking::No);
		if (Node.Cell == Goal)
		{
			bFound = true;
			break;
		}
		const int32 X = Node.Cell % SizeX;
		const int32 Y = Node.Cell / SizeX;
		if (Node.Priority > Cost[Node.Cell] + Estimate(X, Y) + 0.01f) { continue; }	// an older, longer entry
		for (int32 DY = -1; DY <= 1; ++DY)
		{
			for (int32 DX = -1; DX <= 1; ++DX)
			{
				if ((!DX && !DY) || !Step(X, Y, X + DX, Y + DY)) { continue; }
				const int32 Next = Index(X + DX, Y + DY);
				static constexpr float WallCost[] = { 1.1f, 0.45f, 0.12f, 0.f };
				const float NewCost = Cost[Node.Cell] + ((DX && DY) ? 1.4142f : 1.f) * (1.f + WallCost[FMath::Min<int32>(Cells[Next].Clearance, 3)]);
				if (NewCost < Cost[Next])
				{
					Cost[Next] = NewCost;
					Parent[Next] = Node.Cell;
					Heap.HeapPush({ NewCost + Estimate(X + DX, Y + DY), Next });
				}
			}
		}
	}
	if (!bFound) { return false; }

	TArray<FVector> Raw;
	for (int32 C = Goal; C != INDEX_NONE; C = Parent[C]) { Raw.Add(ToWorld(C % SizeX, C / SizeX)); }
	Algo::Reverse(Raw);

	// Pull the string tight.
	OutPath.Add(Raw[0]);
	int32 Anchor = 0;
	while (Anchor < Raw.Num() - 1)
	{
		int32 Far = Anchor + 1;
		for (int32 i = FMath::Min(Raw.Num() - 1, Anchor + 24); i > Anchor + 1; --i)
		{
			if (CanWalkStraight(Raw[Anchor], Raw[i]))
			{
				Far = i;
				break;
			}
		}
		OutPath.Add(Raw[Far]);
		Anchor = Far;
	}
	return true;
}
