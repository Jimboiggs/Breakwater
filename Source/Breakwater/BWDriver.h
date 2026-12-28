#pragma once

#include "CoreMinimal.h"
#include "BWQuadMotion.h"

/** Hands and feet for a bot behind the wheel. Follows a line of places on the ground; no engine calls, so it can be tested on its own. */
struct FBWDriver
{
	float Throttle = 0.f;
	float Steer = 0.f;
	bool bHandbrake = false;
	int32 At = 0;				// the place on the path it is making for
	int32 Jams = 0;				// times it has had to back out of something on this path
	float Backing = 0.f;		// seconds of reversing left
	float Slow = 0.f;			// seconds spent hardly moving

	void Begin()
	{
		At = 0;
		Jams = 0;
		Backing = Slow = 0.f;
	}

	/** Places needs Num() and [] giving something with X and Y. bRam doesn't slow down for the last one. Returns false once it is there. */
	template <typename TPlaces>
	bool Drive(const FBWQuadMotion& Car, const TPlaces& Places, bool bRam, float Dt)
	{
		Throttle = Steer = 0.f;
		bHandbrake = false;
		const int32 Count = (int32)Places.Num();
		if (Count == 0) { return false; }
		const float Speed = Car.Forward();
		const float Quick = FMath::Abs(Speed);
		auto Gap = [&](int32 i) { return FMath::Sqrt(FMath::Square((float)Places[i].X - Car.X) + FMath::Square((float)Places[i].Y - Car.Y)); };

		// Tick places off once they are near, or once they are behind us with the next one ahead.
		const float Near = FMath::Max(120.f, Car.TightestTurn * 0.40f) + Quick * 0.08f;
		while (At < Count - 1)
		{
			const float AX = (float)Places[At + 1].X - (float)Places[At].X;
			const float AY = (float)Places[At + 1].Y - (float)Places[At].Y;
			const float Past = (Car.X - (float)Places[At].X) * AX + (Car.Y - (float)Places[At].Y) * AY;
			if (Gap(At) > Near && !(Past > 0.f && Gap(At) < Near * 2.5f)) { break; }
			++At;
		}
		const float Left = Gap(At);
		if (At == Count - 1 && Left < (bRam ? 90.f : Near)) { return false; }

		// Aim at a spot some way along the line rather than at the corner itself.
		const float Look = FMath::Clamp(180.f + Quick * 0.30f, 180.f, 700.f);
		float TX = (float)Places[At].X;
		float TY = (float)Places[At].Y;
		if (Left < Look && At < Count - 1)
		{
			const float NX = (float)Places[At + 1].X - TX;
			const float NY = (float)Places[At + 1].Y - TY;
			const float Long = FMath::Max(1.f, FMath::Sqrt(NX * NX + NY * NY));
			const float On = FMath::Min(Long, Look - Left);
			TX += NX / Long * On;
			TY += NY / Long * On;
		}
		const float DX = TX - Car.X;
		const float DY = TY - Car.Y;
		const float Reach = FMath::Max(60.f, FMath::Sqrt(DX * DX + DY * DY));
		const float Off = FMath::UnwindRadians(FMath::Atan2(DY, DX) - Car.Yaw);

		if (Backing > 0.f)
		{
			// Out backwards, swinging the nose towards where we want to go.
			Backing -= Dt;
			Throttle = -0.85f;
			Steer = Off > 0.f ? -1.f : 1.f;
			if (Speed > 50.f) { Steer = 0.f; }
			return true;
		}

		// How fast the bend ahead can be taken.
		float Limit = Car.TopSpeed * FMath::Clamp(1.15f - FMath::Abs(Off) * 1.05f, 0.2f, 1.f);
		if (At < Count - 1)
		{
			const float NX = (float)Places[At + 1].X - (float)Places[At].X;
			const float NY = (float)Places[At + 1].Y - (float)Places[At].Y;
			const float Bend = FMath::Abs(FMath::UnwindRadians(FMath::Atan2(NY, NX) - FMath::Atan2((float)Places[At].Y - Car.Y, (float)Places[At].X - Car.X)));
			const float Tight = FMath::Sqrt(Car.Cornering * Car.TightestTurn) * 0.65f;
			const float Corner = FMath::Lerp(Car.TopSpeed, Tight, FMath::Clamp(Bend / 1.2f, 0.f, 1.f));
			Limit = FMath::Min(Limit, FMath::Sqrt(Corner * Corner + Car.Brakes * 0.9f * FMath::Max(0.f, Left - Near)));
		}
		else if (!bRam) { Limit = FMath::Min(Limit, FMath::Sqrt(200.f * 200.f + Car.Brakes * 0.8f * FMath::Max(0.f, Left - Near))); }

		if (Speed < Limit - 40.f) { Throttle = FMath::Clamp((Limit - Speed) / 260.f, 0.25f, 1.f); }
		else if (Speed > Limit + 70.f) { Throttle = -FMath::Clamp((Speed - Limit) / 380.f, 0.15f, 1.f); }

		// The curve that passes through that spot, as a share of the tightest this thing can do at this speed.
		const float Tightest = FMath::Max(Car.TightestTurn, Quick * Quick / Car.Cornering);
		Steer = FMath::Clamp(2.f * FMath::Sin(FMath::Clamp(Off, -1.5f, 1.5f)) / Reach * Tightest * 1.15f, -1.f, 1.f);
		if (FMath::Abs(Off) > 1.5f) { Steer = Off > 0.f ? 1.f : -1.f; }

		// Behind us and no room to swing round, or simply not getting anywhere.
		Slow = Quick < 70.f ? Slow + Dt : FMath::Max(0.f, Slow - Dt * 2.f);
		if (Slow > 0.8f || (FMath::Abs(Off) > 2.2f && Quick < 200.f && Reach < Car.TightestTurn * 2.2f))
		{
			++Jams;
			Slow = 0.f;
			Backing = FMath::Abs(Off) > 1.4f ? 1.5f : 1.0f;
		}
		return true;
	}
};
