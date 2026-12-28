#pragma once

#include "CoreMinimal.h"

/** Where somebody was at one moment, by the clock of the PC that moves them. */
struct FBWMark
{
	double Time = 0.0;
	FVector Feet = FVector::ZeroVector;
	FVector Velocity = FVector::ZeroVector;
	float Yaw = 0.f;
	float Pitch = 0.f;
	uint32 Doing = 0;			// BWDoing bits
	uint8 Weapon = 0;
};

/**
 * The last few marks of somebody moved by another PC. They are shown slightly in the past, so that there is nearly
 * always a mark on either side to go between, however unevenly the network delivers them.
 */
struct FBWTrail
{
	static constexpr int32 Room = 32;
	static constexpr double Guess = 0.10;		// carry on in a straight line for this long when nothing new arrives

	bool IsEmpty() const { return Count == 0; }
	/** Seconds behind the newest mark that this person is being shown at the moment. */
	double GetDelay() const { return Delay; }

	void Add(const FBWMark& New, double Now)
	{
		if (Count > 0 && New.Time <= Newest().Time) { return; }		// late, and something newer has already been
		const double Lead = New.Time - Now;							// their clock against ours, less the time it took to get here
		if (Count == 0)
		{
			Ahead = Lead;
			Late = 0.0;
			Gap = 1.0 / 30.0;
		}
		else
		{
			const double Behind = Ahead - Lead;						// how much slower this one was than the quickest
			Ahead = Behind < 0.0 ? Lead : Ahead - FMath::Min(Behind, 0.05) * 0.02;		// drifts, in case the clocks do
			Late = Behind > Late ? FMath::Min(Behind, 0.4) : Late + (FMath::Max(0.0, Behind) - Late) * 0.03;
			Gap += (FMath::Clamp(New.Time - Newest().Time, 0.0, 0.2) - Gap) * 0.08;
		}
		Delay = FMath::Clamp(Gap * 1.4 + Late + 0.008, 0.035, 0.35);
		if (Count == Room)
		{
			for (int32 i = 1; i < Room; ++i) { Marks[i - 1] = Marks[i]; }
			--Count;
		}
		Marks[Count++] = New;
	}

	/** Where to draw them now. Call it once a frame. False until the first mark arrives. */
	bool At(double Now, FBWMark& Out)
	{
		if (Count == 0) { return false; }
		const double Wanted = Now + Ahead - Delay;
		if (!bRunning || FMath::Abs(Wanted - Shown) > 0.5)
		{
			bRunning = true;
			Shown = Wanted;
		}
		else
		{
			// Time for this person may run a little fast or slow, but it never jumps.
			const double Step = FMath::Max(0.0, Now - Last);
			Shown += Step;
			Shown += FMath::Clamp(Wanted - Shown, -Step * 0.12, Step * 0.20);
		}
		Last = Now;

		if (Shown <= Marks[0].Time)
		{
			Out = Marks[0];
			return true;
		}
		const FBWMark& End = Newest();
		if (Shown >= End.Time)
		{
			Out = End;
			Out.Feet = End.Feet + FVector(End.Velocity.X, End.Velocity.Y, 0.0) * FMath::Min(Shown - End.Time, Guess);
			return true;
		}
		int32 i = Count - 1;
		while (Marks[i - 1].Time > Shown) { --i; }
		const FBWMark& A = Marks[i - 1];
		const FBWMark& B = Marks[i];
		const double Length = B.Time - A.Time;
		const double T = (Shown - A.Time) / Length;
		Out = T < 0.5 ? A : B;
		// Too far to have walked: they were put there, so don't slide them across the map.
		if ((B.Feet - A.Feet).Size() > 120.0 + 1800.0 * Length)
		{
			Out = A;
			return true;
		}
		Out.Time = Shown;
		Out.Feet = A.Feet + (B.Feet - A.Feet) * T;
		Out.Velocity = A.Velocity + (B.Velocity - A.Velocity) * T;
		Out.Yaw = A.Yaw + Turn(A.Yaw, B.Yaw) * (float)T;
		Out.Pitch = A.Pitch + (B.Pitch - A.Pitch) * (float)T;
		return true;
	}

private:
	const FBWMark& Newest() const { return Marks[Count - 1]; }
	/** The short way round from one heading to another, in degrees. */
	static float Turn(float From, float To)
	{
		float Way = To - From;
		while (Way > 180.f) { Way -= 360.f; }
		while (Way < -180.f) { Way += 360.f; }
		return Way;
	}

	FBWMark Marks[Room];
	int32 Count = 0;
	double Ahead = 0.0;
	double Late = 0.0;
	double Gap = 1.0 / 30.0;
	double Delay = 0.06;
	double Shown = 0.0;
	double Last = 0.0;
	bool bRunning = false;
};
