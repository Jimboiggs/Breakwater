#pragma once

/**
 * How a quad bike handles. Plain numbers in and out, no engine calls beyond FMath, so it can be tested on its own.
 * Units are cm, seconds and radians. X, Y, Z is the ground point under the middle of the bike.
 */
struct FBWQuadMotion
{
	// ---- Tuning
	static constexpr float TopSpeed = 1450.f;		// about 52 km/h
	static constexpr float TopReverse = 430.f;
	static constexpr float Pull = 1050.f;			// acceleration from rest
	static constexpr float Brakes = 2100.f;
	static constexpr float Grip = 7.f;				// how fast sideways sliding dies away
	static constexpr float DriftGrip = 1.7f;		// the same with the handbrake on
	static constexpr float TightestTurn = 230.f;	// radius at walking pace
	static constexpr float Cornering = 1500.f;		// sideways acceleration the tyres hold
	static constexpr float Gravity = 1250.f;

	float X = 0.f, Y = 0.f, Z = 0.f;
	float VX = 0.f, VY = 0.f, VZ = 0.f;
	float Yaw = 0.f;
	float Steer = 0.f;			// smoothed, -1 left to 1 right
	bool bAirborne = false;

	float Forward() const { return VX * FMath::Cos(Yaw) + VY * FMath::Sin(Yaw); }
	float Sideways() const { return -VX * FMath::Sin(Yaw) + VY * FMath::Cos(Yaw); }
	float Speed() const { return FMath::Sqrt(VX * VX + VY * VY); }

	/** Throttle and SteerInput run -1 to 1. Updates heading and level velocity; moving the bike is up to the caller. */
	void Drive(float Throttle, float SteerInput, bool bHandbrake, float Dt)
	{
		Steer += FMath::Clamp(SteerInput - Steer, -5.5f * Dt, 5.5f * Dt);
		const float C = FMath::Cos(Yaw);
		const float S = FMath::Sin(Yaw);
		float Along = Forward();
		float Across = Sideways();

		if (!bAirborne)
		{
			if (Throttle > 0.05f)
			{
				const float Left = 1.f - FMath::Square(FMath::Clamp(Along / TopSpeed, 0.f, 1.f));
				Along += (Along < -20.f ? Brakes : Pull * Left) * Throttle * Dt;
			}
			else if (Throttle < -0.05f)
			{
				if (Along > 20.f) { Along = FMath::Max(0.f, Along + Brakes * Throttle * Dt); }
				else { Along = FMath::Max(-TopReverse, Along + Pull * 0.7f * Throttle * Dt); }
			}
			else { Along = Slow(Along, (170.f + 0.28f * FMath::Abs(Along)) * Dt); }
			if (bHandbrake) { Along = Slow(Along, 620.f * Dt); }
			Across *= FMath::Exp(-(bHandbrake ? DriftGrip : Grip) * Dt);

			const float Radius = FMath::Max(TightestTurn, Along * Along / Cornering);
			float Turn = Along * Steer / Radius;
			if (bHandbrake) { Turn *= 1.9f; }
			Yaw += FMath::Clamp(Turn, -2.6f, 2.6f) * Dt;
		}
		else { Yaw += Steer * 0.5f * Dt; }

		if (bAirborne) { return; }				// in the air it keeps going where it was going
		// Turning the bike does not turn its momentum. The tyres have to drag that round, which is what makes it slide.
		VX = C * Along - S * Across;
		VY = S * Along + C * Across;
	}

	/** Follows the ground, or flies when it drops away. Returns the speed of a landing, otherwise 0. */
	float Settle(float Ground, float Dt)
	{
		const float Falling = VZ - Gravity * Dt;
		const float Free = Z + Falling * Dt;
		if (Ground >= Free - 0.5f)
		{
			const float Landing = bAirborne ? FMath::Max(0.f, -VZ) : 0.f;
			VZ = bAirborne ? 0.f : FMath::Clamp((Ground - Z) / FMath::Max(Dt, 0.001f), -700.f, 620.f);
			Z = Ground;
			bAirborne = false;
			return Landing;
		}
		VZ = Falling;
		Z = Free;
		bAirborne = bAirborne || Z - Ground > 4.f;
		return 0.f;
	}

	/** Takes the part of the velocity that runs into a wall away, and some of the rest with it. Returns how hard it hit. */
	float Bounce(float NX, float NY)
	{
		const float Into = -(VX * NX + VY * NY);
		if (Into <= 0.f) { return 0.f; }
		VX += NX * Into * 1.12f;
		VY += NY * Into * 1.12f;
		const float Keep = 1.f - 0.25f * FMath::Clamp(Into / 900.f, 0.f, 1.f);
		VX *= Keep;
		VY *= Keep;
		return Into;
	}

	void Stop() { VX = VY = VZ = 0.f; Steer = 0.f; bAirborne = false; }

private:
	static float Slow(float V, float Amount) { return V > 0.f ? FMath::Max(0.f, V - Amount) : FMath::Min(0.f, V + Amount); }
};
