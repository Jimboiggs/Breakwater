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
	float Roll = 0.f;			// the last three are for vehicles
	float Steer = 0.f;
	float Push = 0.f;
	uint32 Doing = 0;			// BWDoing bits
	uint8 Weapon = 0;
	uint8 Hand = 0;				// what is being thrown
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
		Out.Roll = A.Roll + (B.Roll - A.Roll) * (float)T;
		Out.Steer = A.Steer + (B.Steer - A.Steer) * (float)T;
		Out.Push = A.Push + (B.Push - A.Push) * (float)T;
		return true;
	}

	/** The short way round from one heading to another, in degrees. */
	static float Turn(float From, float To)
	{
		float Way = To - From;
		while (Way > 180.f) { Way -= 360.f; }
		while (Way < -180.f) { Way += 360.f; }
		return Way;
	}

private:
	const FBWMark& Newest() const { return Marks[Count - 1]; }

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

/** The gap between where something is shown and where it has turned out to be, closed over a moment instead of in one jump. */
struct FBWSlip
{
	FVector Off = FVector::ZeroVector;
	float Yaw = 0.f;

	void Start(const FVector& InOff, float InYaw)
	{
		const bool bFar = InOff.Size() > 700.0;		// it was put somewhere else, so let it jump
		Off = bFar ? FVector::ZeroVector : InOff;
		Yaw = bFar ? 0.f : FBWTrail::Turn(0.f, InYaw);
	}
	void Ease(float Dt)
	{
		const float Keep = FMath::Exp(-6.f * Dt);
		Off = Off.Size() * Keep < 0.02 ? FVector::ZeroVector : Off * Keep;
		Yaw = FMath::Abs(Yaw) * Keep < 0.005f ? 0.f : Yaw * Keep;
	}
};

/**
 * A trail for something that can change hands, such as a vehicle. Whoever is driving sends marks by their own clock, so each
 * change of driver starts a new trail.
 */
struct FBWFollow
{
	FBWSlip Slip;

	void Add(const FBWMark& New, uint8 InTurn, double Now)
	{
		if (InTurn != Turn || Trail.IsEmpty())
		{
			Trail = FBWTrail();
			Turn = InTurn;
			bJoin = true;
		}
		Trail.Add(New, Now);
	}

	/** We are moving it ourselves, so whatever the last driver sent is out of date. */
	void Forget()
	{
		if (!Trail.IsEmpty()) { Trail = FBWTrail(); }
	}

	/** Where it is by now. Place and Yaw say where it is being shown. Add Slip to the answer before drawing it. */
	bool At(double Now, float Dt, const FVector& Place, float Yaw, FBWMark& Out)
	{
		if (!Trail.At(Now, Out)) { return false; }
		if (bJoin) { Slip.Start(Place - Out.Feet, Yaw - Out.Yaw); }
		else { Slip.Ease(Dt); }
		bJoin = false;
		return true;
	}

private:
	FBWTrail Trail;
	uint8 Turn = 0;
	bool bJoin = false;
};
