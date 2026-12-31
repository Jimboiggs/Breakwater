#include "BWYard.h"
#include "Breakwater.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Algo/Reverse.h"
#include "Async/ParallelFor.h"
#include "EngineUtils.h"
#include "UObject/UObjectIterator.h"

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
		Walls[i]->SetRelativeLocation(bEastWest ? FVector(Side * (HalfExtent.X + Thick), 0.f, 900.f) : FVector(0.f, Side * (HalfExtent.Y + Thick), 900.f));
		Walls[i]->SetBoxExtent(bEastWest ? FVector(Thick, HalfExtent.Y + 200.f, 1100.f) : FVector(HalfExtent.X + 200.f, Thick, 1100.f));
	}
}

bool ABWYard::IsPlant(const UStaticMeshComponent& Part)
{
	if (!Part.GetStaticMesh()) { return false; }
	const FString Name = Part.GetStaticMesh()->GetName();
	return Name.Contains(TEXT("Tree")) || Name.StartsWith(TEXT("SM_Bush")) || Name.StartsWith(TEXT("SM_Shrub"));
}

void ABWYard::BeginPlay()
{
	Super::BeginPlay();
	// Trees and bushes nobody can walk up to, which are the ones in batches, don't bounce any light. They are still lit by it and still cast shadows.
	// Privolye has over a thousand, and keeping track of the light on every one took more than half of each frame.
	for (TObjectIterator<UInstancedStaticMeshComponent> It; It; ++It)
	{
		if (It->GetWorld() == GetWorld() && IsPlant(**It)) { It->SetAffectDynamicIndirectLighting(false); }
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

void UBWNavGrid::Build(const FVector2D& HalfExtent, float Ceiling, const TArray<FTransform>& Seeds, const TArray<FBWPass>& Passes)
{
	const double Started = FPlatformTime::Seconds();
	UWorld* World = GetWorld();
	SizeX = FMath::CeilToInt(HalfExtent.X * 2.f / CellSize);
	SizeY = FMath::CeilToInt(HalfExtent.Y * 2.f / CellSize);
	Origin = -HalfExtent;
	Spots.Reset();
	First.Reset(SizeX * SizeY + 1);
	Walkable = 0;

	// Room for a body from the knees up. Anything lower can be stepped onto, and gets its own spot if it is wide enough.
	const FCollisionShape Body = FCollisionShape::MakeCapsule(36.f, 70.f);
	const float Lowest = -120.f;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BWNavGrid), false);
	const FCollisionObjectQueryParams Solid(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_WorldDynamic));
	auto Probe = [&](int32 Column, TArray<FSpot>& Out)
	{
		// Down through one floor after another. Starting under container roofs means their insides count as ground too.
		FVector From(Origin.X + (Column % SizeX + 0.5f) * CellSize, Origin.Y + (Column / SizeX + 0.5f) * CellSize, Ceiling);
		float Above = Ceiling + 1000.f;
		for (int32 Try = 0; Try < 60 && From.Z > Lowest; ++Try)
		{
			FHitResult Hit;
			if (!World->LineTraceSingleByObjectType(Hit, From, FVector(From.X, From.Y, Lowest), Solid, Params)) { break; }
			if (Hit.bStartPenetrating)
			{
				From.Z -= 20.f;		// inside something: keep going until we are out the bottom of it
				continue;
			}
			From.Z = Hit.ImpactPoint.Z - 4.f;
			const float Headroom = Above - Hit.ImpactPoint.Z;
			Above = Hit.ImpactPoint.Z;
			if (Headroom < 150.f) { continue; }		// the floor a stair tread stands on is not somewhere to be
			if (Hit.ImpactNormal.Z < 0.7f || World->OverlapAnyTestByObjectType(Hit.ImpactPoint + FVector(0.f, 0.f, 40.f + 70.f), FQuat::Identity, Solid, Body, Params)) { continue; }
			FSpot& Spot = Out.AddDefaulted_GetRef();
			Spot.Height = Hit.ImpactPoint.Z;
			Spot.Column = Column;
		}
	};
	// A row at a time on every core. Nothing moves while a match is being set up, and only looking is safe from any thread.
	TArray<TArray<FSpot>> Rows;
	Rows.SetNum(SizeY);
	ParallelFor(SizeY, [&](int32 Y)
	{
		for (int32 X = 0; X < SizeX; ++X) { Probe(Y * SizeX + X, Rows[Y]); }
	});
	int32 Filled = 0;
	for (const TArray<FSpot>& Row : Rows)
	{
		for (const FSpot& Spot : Row)
		{
			for (; Filled <= Spot.Column; ++Filled) { First.Add(Spots.Num()); }
			Spots.Add(Spot);
		}
	}
	for (; Filled <= SizeX * SizeY; ++Filled) { First.Add(Spots.Num()); }
	Rows.Empty();

	Cost.Init(TNumericLimits<float>::Max(), Spots.Num());
	Parent.Init(INDEX_NONE, Spots.Num());
	Settled.Init(false, Spots.Num());
	Touched.Reset();

	// Keep only what can be walked to from where people appear, so nobody is sent to a roof.
	TArray<int32> Open;
	for (const FTransform& Seed : Seeds)
	{
		const int32 Spot = SpotIn(ToCell(Seed.GetLocation()), Seed.GetLocation().Z + 60.f, 60.f);
		if (Spot != INDEX_NONE && !Spots[Spot].bOpen)
		{
			Spots[Spot].bOpen = true;
			Open.Add(Spot);
		}
	}
	while (Open.Num())
	{
		const int32 Spot = Open.Pop(EAllowShrinking::No);
		++Walkable;
		for (const FIntPoint& Way : { FIntPoint(1, 0), FIntPoint(-1, 0), FIntPoint(0, 1), FIntPoint(0, -1) })
		{
			const int32 Next = Neighbour(Spot, Way.X, Way.Y);
			if (Next != INDEX_NONE && !Spots[Next].bOpen)
			{
				Spots[Next].bOpen = true;
				Open.Add(Next);
			}
		}
	}

	// Distance to the nearest obstacle, so paths keep a natural gap from walls.
	for (int32 Pass = 1; Pass <= 3; ++Pass)
	{
		for (int32 i = 0; i < Spots.Num(); ++i)
		{
			if (!Spots[i].bOpen || Spots[i].Clearance != Pass - 1) { continue; }
			bool bEdge = false;
			for (int32 D = 0; D < 8 && !bEdge; ++D)
			{
				static constexpr int32 DX[] = { 1, -1, 0, 0, 1, 1, -1, -1 };
				static constexpr int32 DY[] = { 0, 0, 1, -1, 1, -1, 1, -1 };
				const int32 Next = Neighbour(i, DX[D], DY[D]);
				bEdge = Next == INDEX_NONE || !Spots[Next].bOpen || Spots[Next].Clearance < Pass - 1;
			}
			if (!bEdge) { Spots[i].Clearance = Pass; }
		}
	}
	FindWays();
	for (int32 Room = 2; Room <= Widest; ++Room) { FindRoads(Room); }
	Climbs.Reset();
	for (const FBWPass& Pass : Passes)
	{
		const int32 A = NearestOpen(Pass.From + FVector(0.f, 0.f, 60.f), 60.f);
		const int32 B = NearestOpen(Pass.To + FVector(0.f, 0.f, 60.f), 90.f);
		if (A != INDEX_NONE && B != INDEX_NONE && A != B && FMath::Abs(Spots[B].Height - Pass.To.Z) < 60.f) { Climbs.AddUnique(A, B); }
	}
	UE_LOG(LogBreakwater, Log, TEXT("Walkability grid: %d squares, %d places to stand, %d within reach, built in %.0f ms"), SizeX * SizeY, Spots.Num(), Walkable, (FPlatformTime::Seconds() - Started) * 1000.0);
}

int32 UBWNavGrid::Neighbour(int32 Spot, int32 DX, int32 DY) const
{
	const int32 Column = Spots[Spot].Column;
	const int32 X = Column % SizeX + DX;
	const int32 Y = Column / SizeX + DY;
	if (!Inside(X, Y)) { return INDEX_NONE; }
	int32 Best = INDEX_NONE;
	float BestGap = MaxStep;
	const int32 There = Y * SizeX + X;
	for (int32 i = First[There]; i < First[There + 1]; ++i)
	{
		const float Gap = FMath::Abs(Spots[i].Height - Spots[Spot].Height);
		if (Gap < BestGap)
		{
			BestGap = Gap;
			Best = i;
		}
	}
	return Best;
}

int32 UBWNavGrid::Stride(int32 Spot, int32 DX, int32 DY) const
{
	const int32 Next = Neighbour(Spot, DX, DY);
	if (Next == INDEX_NONE || !Spots[Next].bOpen) { return INDEX_NONE; }
	if (DX && DY && (Neighbour(Spot, DX, 0) == INDEX_NONE || Neighbour(Spot, 0, DY) == INDEX_NONE)) { return INDEX_NONE; }
	return Next;
}

void UBWNavGrid::FindWays()
{
	Ways.SetNumUninitialized(Spots.Num() * 8);
	ParallelFor(Spots.Num(), [this](int32 Spot)
	{
		int32* Out = &Ways[Spot * 8];
		for (int32 DY = -1; DY <= 1; ++DY)
		{
			for (int32 DX = -1; DX <= 1; ++DX)
			{
				if (DX || DY) { *Out++ = Spots[Spot].bOpen ? Stride(Spot, DX, DY) : INDEX_NONE; }
			}
		}
	});
}

void UBWNavGrid::FindRoads(int32 Room)
{
	// Everything starts as a piece of its own, and pieces that touch are joined. A piece goes by its lowest spot.
	TArray<int32> Up;
	Up.SetNumUninitialized(Spots.Num());
	for (int32 i = 0; i < Up.Num(); ++i) { Up[i] = i; }
	auto Lowest = [&Up](int32 i)
	{
		while (Up[i] != i)
		{
			Up[i] = Up[Up[i]];
			i = Up[i];
		}
		return i;
	};
	auto Wide = [&](int32 i) { return Spots[i].bOpen && Spots[i].Clearance >= Room; };
	for (int32 i = 0; i < Up.Num(); ++i)
	{
		for (int32 D = 0; D < 8 && Wide(i); ++D)
		{
			const int32 Next = Ways[i * 8 + D];
			if (Next == INDEX_NONE || !Wide(Next) || FMath::Abs(Spots[Next].Height - Spots[i].Height) > RoadStep) { continue; }
			const int32 A = Lowest(i);
			const int32 B = Lowest(Next);
			if (A != B) { Up[FMath::Max(A, B)] = FMath::Min(A, B); }
		}
	}
	Roads[Room].SetNumUninitialized(Spots.Num());
	for (int32 i = 0; i < Up.Num(); ++i) { Roads[Room][i] = Wide(i) ? Lowest(i) : INDEX_NONE; }
}

void UBWNavGrid::Tidy() const
{
	for (const int32 Spot : Touched)		// tidy up after the last search, rather than wiping the whole map every time
	{
		Cost[Spot] = TNumericLimits<float>::Max();
		Parent[Spot] = INDEX_NONE;
		Settled[Spot] = false;
	}
	Touched.Reset();
}

bool UBWNavGrid::CanDrive(int32 Start, int32 Goal, int32 Room) const
{
	if (Room < 2 || Room > Widest || Roads[Room][Goal] == INDEX_NONE) { return true; }		// can't say, so go and look
	const int32 Want = Roads[Room][Goal];
	if (Spots[Start].Clearance >= Room) { return Roads[Room][Start] == Want; }
	// Parked somewhere tight. Try every way out of it, as far as the first open road.
	FTravel Travel;
	Travel.Room = Room;
	Travel.Step = RoadStep;
	Tidy();
	Touched.Add(Start);
	Settled[Start] = true;
	for (int32 i = 0; i < Touched.Num(); ++i)
	{
		const int32 From = Touched[i];
		for (int32 D = 0; D < 8; ++D)
		{
			const int32 Next = Ways[From * 8 + D];
			if (Next == INDEX_NONE || Settled[Next] || !Fits(Next, From, Travel)) { continue; }
			if (Spots[Next].Clearance < Room)
			{
				Settled[Next] = true;
				Touched.Add(Next);
			}
			else if (Roads[Room][Next] == Want) { return true; }
		}
	}
	return false;
}

int32 UBWNavGrid::SpotIn(const FIntPoint& Cell, float Z, float MaxOff) const
{
	if (!Inside(Cell.X, Cell.Y)) { return INDEX_NONE; }
	const int32 Column = Cell.Y * SizeX + Cell.X;
	int32 Best = INDEX_NONE;
	float BestGap = TNumericLimits<float>::Max();
	for (int32 i = First[Column]; i < First[Column + 1]; ++i)
	{
		const float Gap = FMath::Abs(Spots[i].Height + 60.f - Z);
		if (Off(Spots[i].Height, Z) <= MaxOff && Gap < BestGap)
		{
			BestGap = Gap;
			Best = i;
		}
	}
	return Best;
}

int32 UBWNavGrid::NearestOpen(const FVector& P, float MaxDistance) const
{
	if (!Walkable) { return INDEX_NONE; }
	const FIntPoint C = ToCell(P);
	const int32 Here = SpotIn(C, P.Z, 0.f);
	if (Here != INDEX_NONE && Spots[Here].bOpen) { return Here; }

	// Outwards in rings. The right floor a little way off beats the wrong floor close by.
	const int32 Rings = FMath::CeilToInt(MaxDistance / CellSize);
	int32 Best = INDEX_NONE;
	float BestCost = TNumericLimits<float>::Max();
	for (int32 R = 0; R <= Rings && R * CellSize < BestCost; ++R)
	{
		for (int32 Y = -R; Y <= R; ++Y)
		{
			for (int32 X = -R; X <= R; ++X)
			{
				if (FMath::Max(FMath::Abs(X), FMath::Abs(Y)) != R || !Inside(C.X + X, C.Y + Y)) { continue; }
				const int32 Column = (C.Y + Y) * SizeX + C.X + X;
				for (int32 i = First[Column]; i < First[Column + 1]; ++i)
				{
					if (!Spots[i].bOpen) { continue; }
					const float Price = FVector::Dist2D(ToWorld(i), P) + Off(Spots[i].Height, P.Z) * 2.5f;
					if (Price < BestCost)
					{
						BestCost = Price;
						Best = i;
					}
				}
			}
		}
	}
	return Best;
}

bool UBWNavGrid::Nearest(const FVector& Point, FVector& OutPoint, float MaxDistance) const
{
	const int32 Spot = NearestOpen(Point, MaxDistance);
	if (Spot == INDEX_NONE) { return false; }
	OutPoint = ToWorld(Spot);
	return true;
}

bool UBWNavGrid::RandomNear(const FVector& Centre, float MinRadius, float MaxRadius, FVector& OutPoint) const
{
	for (int32 Try = 0; Try < 14 && Walkable; ++Try)
	{
		const float Angle = FMath::FRandRange(0.f, UE_TWO_PI);
		const float Radius = FMath::FRandRange(MinRadius, MaxRadius);
		const FIntPoint C = ToCell(Centre + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.f) * Radius);
		if (!Inside(C.X, C.Y)) { continue; }
		// The same floor most of the time, but any floor will do now and then.
		const int32 Column = C.Y * SizeX + C.X;
		const int32 Floors = First[Column + 1] - First[Column];
		const int32 Spot = Floors > 1 && FMath::FRand() < 0.2f ? First[Column] + FMath::RandHelper(Floors) : SpotIn(C, Centre.Z, 130.f);
		if (Spot != INDEX_NONE && Spots[Spot].bOpen)
		{
			OutPoint = ToWorld(Spot);
			return true;
		}
	}
	return false;
}

bool UBWNavGrid::CanWalkStraight(const FVector& From, const FVector& To) const
{
	if (!Walkable) { return false; }
	const float Distance = FVector::Dist2D(From, To);
	const int32 Steps = FMath::Max(1, FMath::CeilToInt(Distance / (CellSize * 0.4f)));
	FIntPoint Last = ToCell(From);
	int32 Spot = SpotIn(Last, From.Z, 0.f);
	if (Spot == INDEX_NONE || !Spots[Spot].bOpen) { return false; }
	for (int32 i = 1; i <= Steps; ++i)
	{
		const FIntPoint C = ToCell(FMath::Lerp(From, To, (float)i / Steps));
		if (C == Last) { continue; }
		Spot = Stride(Spot, C.X - Last.X, C.Y - Last.Y);
		if (Spot == INDEX_NONE) { return false; }
		Last = C;
	}
	return Off(Spots[Spot].Height, To.Z) <= 0.f;		// and on the right floor
}

bool UBWNavGrid::Search(int32 Start, int32 Goal, const FTravel& Travel) const
{
	struct FNode
	{
		float Priority;
		int32 Spot;
		bool operator<(const FNode& Other) const { return Priority < Other.Priority; }
	};
	Tidy();
	TArray<FNode> Heap;
	const FIntPoint G(Spots[Goal].Column % SizeX, Spots[Goal].Column / SizeX);
	const float GoalHeight = Spots[Goal].Height;
	auto Estimate = [&](int32 Spot)
	{
		const int32 DX = FMath::Abs(Spots[Spot].Column % SizeX - G.X);
		const int32 DY = FMath::Abs(Spots[Spot].Column / SizeX - G.Y);
		const float Flat = (float)FMath::Max(DX, DY) + 0.4142f * FMath::Min(DX, DY);
		return FMath::Max(Flat, FMath::Abs(Spots[Spot].Height - GoalHeight) / MaxStep);		// climbing takes at least this many strides
	};
	// Across a big map, lean towards the goal: a path a tenth longer for an eighth of the work.
	const float Lean = FMath::GetMappedRangeValueClamped(FVector2D(60.f, 260.f), FVector2D(1.f, 2.f), Estimate(Start));
	Cost[Start] = 0.f;
	Touched.Add(Start);
	Heap.HeapPush({ 0.f, Start });

	auto Offer = [&](int32 From, int32 Next, float Price)
	{
		const float NewCost = Cost[From] + Price;
		if (NewCost >= Cost[Next]) { return; }
		if (Parent[Next] == INDEX_NONE) { Touched.Add(Next); }
		Cost[Next] = NewCost;
		Parent[Next] = From;
		Heap.HeapPush({ NewCost + Lean * Estimate(Next), Next });
	};
	while (Heap.Num())
	{
		FNode Node;
		Heap.HeapPop(Node, EAllowShrinking::No);
		if (Node.Spot == Goal) { return true; }
		if (Settled[Node.Spot]) { continue; }	// an older, longer entry
		Settled[Node.Spot] = true;
		for (int32 D = 0; D < 8; ++D)
		{
			const int32 Next = Ways[Node.Spot * 8 + D];
			if (Next == INDEX_NONE || Settled[Next] || (Next != Goal && !Fits(Next, Node.Spot, Travel))) { continue; }
			static constexpr float WallCost[] = { 1.1f, 0.45f, 0.12f, 0.f };
			const bool bCorner = D == 0 || D == 2 || D == 5 || D == 7;
			Offer(Node.Spot, Next, (bCorner ? 1.4142f : 1.f) * (1.f + WallCost[FMath::Min<int32>(Spots[Next].Clearance, 3)]));
		}
		if (Travel.bClimb && Climbs.Num())
		{
			for (TMultiMap<int32, int32>::TConstKeyIterator It(Climbs, Node.Spot); It; ++It)
			{
				if (!Settled[It.Value()]) { Offer(Node.Spot, It.Value(), 9.f); }		// worth it if it saves four or five metres
			}
		}
	}
	return false;
}

bool UBWNavGrid::StraightFor(int32 From, int32 To, const FTravel& Travel) const
{
	const FVector A = ToWorld(From);
	const FVector B = ToWorld(To);
	const int32 Steps = FMath::Max(1, FMath::CeilToInt((float)FVector::Dist2D(A, B) / (CellSize * 0.4f)));
	FIntPoint Last = ToCell(A);
	int32 Spot = From;
	for (int32 i = 1; i <= Steps; ++i)
	{
		const FIntPoint C = ToCell(FMath::Lerp(A, B, (double)i / Steps));
		if (C == Last) { continue; }
		const int32 Next = Stride(Spot, C.X - Last.X, C.Y - Last.Y);
		if (Next == INDEX_NONE || !Fits(Next, Spot, Travel)) { return false; }
		Spot = Next;
		Last = C;
	}
	return Spot == To;
}

void UBWNavGrid::PullTight(const TArray<int32>& Raw, const FTravel& Travel, TArray<FVector>& OutPath, TArray<bool>* OutClimbs) const
{
	auto IsClimb = [&](int32 At)		// the step that ends here
	{
		if (!Travel.bClimb || At < 1) { return false; }
		const FIntPoint A(Spots[Raw[At - 1]].Column % SizeX, Spots[Raw[At - 1]].Column / SizeX);
		const FIntPoint B(Spots[Raw[At]].Column % SizeX, Spots[Raw[At]].Column / SizeX);
		if (FMath::Max(FMath::Abs(A.X - B.X), FMath::Abs(A.Y - B.Y)) > 1) { return true; }
		return Stride(Raw[At - 1], B.X - A.X, B.Y - A.Y) != Raw[At];
	};
	OutPath.Add(ToWorld(Raw[0]));
	if (OutClimbs) { OutClimbs->Add(false); }
	int32 Anchor = 0;
	while (Anchor < Raw.Num() - 1)
	{
		int32 Far = Anchor + 1;
		const bool bOver = IsClimb(Far);
		if (!bOver)
		{
			int32 End = Anchor + 1;
			while (End < FMath::Min(Raw.Num() - 1, Anchor + 24) && !IsClimb(End + 1)) { ++End; }
			for (int32 i = End; i > Anchor + 1; --i)
			{
				if (StraightFor(Raw[Anchor], Raw[i], Travel))
				{
					Far = i;
					break;
				}
			}
		}
		OutPath.Add(ToWorld(Raw[Far]));
		if (OutClimbs) { OutClimbs->Add(bOver); }
		Anchor = Far;
	}
}

bool UBWNavGrid::FindPath(const FVector& From, const FVector& To, TArray<FVector>& OutPath, TArray<bool>* OutClimbs) const
{
	BW_TIME(FindPath);
	OutPath.Reset();
	if (OutClimbs) { OutClimbs->Reset(); }
	const int32 Start = NearestOpen(From, 300.f);
	const int32 Goal = NearestOpen(To, 400.f);
	if (Start == INDEX_NONE || Goal == INDEX_NONE) { return false; }
	FTravel Travel;
	Travel.bClimb = OutClimbs != nullptr;
	if (!Search(Start, Goal, Travel)) { return false; }
	TArray<int32> Raw;
	for (int32 C = Goal; C != INDEX_NONE; C = Parent[C]) { Raw.Add(C); }
	Algo::Reverse(Raw);
	PullTight(Raw, Travel, OutPath, OutClimbs);
	return true;
}

bool UBWNavGrid::FindRoad(const FVector& From, const FVector& To, int32 Room, TArray<FVector>& OutPath) const
{
	BW_TIME(FindRoad);
	OutPath.Reset();
	const int32 Start = NearestOpen(From, 300.f);
	int32 Goal = NearestOpen(To, 400.f);
	if (Start == INDEX_NONE || Goal == INDEX_NONE) { return false; }
	// The last bit may be too tight to drive. Make for the nearest place that isn't.
	if (Spots[Goal].Clearance < Room)
	{
		const FIntPoint C(Spots[Goal].Column % SizeX, Spots[Goal].Column / SizeX);
		int32 Best = INDEX_NONE;
		int32 BestOff = 1000;
		for (int32 Y = -8; Y <= 8; ++Y)
		{
			for (int32 X = -8; X <= 8; ++X)
			{
				if (!Inside(C.X + X, C.Y + Y) || X * X + Y * Y >= BestOff) { continue; }
				const int32 Spot = SpotIn(FIntPoint(C.X + X, C.Y + Y), Spots[Goal].Height + 60.f, 60.f);
				if (Spot == INDEX_NONE || !Spots[Spot].bOpen || Spots[Spot].Clearance < Room) { continue; }
				Best = Spot;
				BestOff = X * X + Y * Y;
			}
		}
		if (Best == INDEX_NONE) { return false; }
		Goal = Best;
	}
	if (!CanDrive(Start, Goal, Room)) { return false; }
	FTravel Travel;
	Travel.Room = Room;
	Travel.Step = RoadStep;
	if (!Search(Start, Goal, Travel)) { return false; }
	TArray<int32> Raw;
	for (int32 C = Goal; C != INDEX_NONE; C = Parent[C]) { Raw.Add(C); }
	Algo::Reverse(Raw);
	PullTight(Raw, Travel, OutPath, nullptr);
	return true;
}
