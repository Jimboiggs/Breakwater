#pragma once

#include "CoreMinimal.h"

/** A way over something: up on to it, or up and down the other side. Places are where the feet go. */
struct FBWClimb
{
	FVector Over = FVector::ZeroVector;		// on top of whatever it is, at its near edge
	FVector End = FVector::ZeroVector;
	float Height = 0.f;						// from the floor in front to the top
	float Headroom = 200.f;					// clear height above the top
	bool bLow = false;						// there is something overhead, such as the top of a window, so keep down
	bool bVault = false;					// comes down on the far side rather than staying on top

	static constexpr float Lowest = 48.f;	// anything lower is a step
	static constexpr float Reach = 98.f;	// from the middle of the body to the wall
	static constexpr float Thickest = 85.f;	// more than this and you stand on it
	static constexpr float Drop = 340.f;	// how far down the other side can be

	/**
	 * Looks for a way over what is straight ahead. Way is level and one long.
	 * Probe answers two questions about the world:
	 *   float Ray(From, To)   how far along that line the first solid thing is, or -1 if the way is clear
	 *   bool Fits(Feet)       whether there is room to stand there
	 */
	template <typename TProbe>
	bool Find(const TProbe& Probe, const FVector& Feet, const FVector& Way, float Highest)
	{
		constexpr int32 Rows = 30;
		constexpr float First = 38.f;
		constexpr float Every = 10.f;
		constexpr float Look = 260.f;
		constexpr float Room = 62.f;			// clear height needed to get a curled-up body through
		const FVector Side(-Way.Y, Way.X, 0.f);
		const FVector Up(0.f, 0.f, 1.f);

		auto RowAt = [](float Above) { return FMath::Clamp(FMath::CeilToInt((Above - First) / Every), 0, Rows - 1); };

		// How far ahead it is clear at each height, as wide as a pair of shoulders.
		float Clear[Rows];
		auto Sweep = [&](int32 i, float Far)
		{
			float Free = Far;
			for (const float Off : { 0.f, -21.f, 21.f })
			{
				const FVector From = Feet + Up * (First + Every * i) + Side * Off;
				const float Hit = Probe.Ray(From, From + Way * Far);
				if (Hit >= 0.f) { Free = FMath::Min(Free, Hit); }
			}
			return Free;
		};

		// The face of the thing in front. Most of the time there is nothing there and that is the end of it.
		float Face = Look;
		for (int32 i = RowAt(Lowest); i <= RowAt(FMath::Min(Highest, 150.f)); ++i) { Face = FMath::Min(Face, Sweep(i, Reach + 1.f)); }
		if (Face > Reach) { return false; }
		for (int32 i = 0; i < Rows; ++i) { Clear[i] = Sweep(i, Look); }

		// The lowest gap in it that somebody could fit through.
		const int32 Tall = FMath::CeilToInt(Room / Every);
		int32 Gap = INDEX_NONE;
		for (int32 i = RowAt(Lowest); i + Tall < Rows && Gap == INDEX_NONE; ++i)
		{
			bool bOpen = true;
			for (int32 k = 0; k <= Tall && bOpen; ++k) { bOpen = Clear[i + k] > Face + 52.f; }
			if (bOpen) { Gap = i; }
		}
		if (Gap == INDEX_NONE || Gap == RowAt(Lowest)) { return false; }		// a wall, or nothing at all at knee height
		float Top = First + Every * Gap;
		{
			const FVector At = Feet + Way * (Face + 9.f) + Up * (Top + 3.f);
			const float Hit = Probe.Ray(At, At - Up * (Every + 6.f));
			Top = Hit >= 0.f ? Top + 3.f - Hit : Top - Every * 0.5f;
		}
		if (Top < Lowest || Top > Highest) { return false; }

		const float Ceiling = Probe.Ray(Feet + Way * (Face + 12.f) + Up * (Top + 6.f), Feet + Way * (Face + 12.f) + Up * (Top + 186.f));
		bLow = Ceiling >= 0.f;
		Headroom = bLow ? Ceiling + 6.f : 200.f;
		if (Headroom < Room) { return false; }
		Height = Top;
		Over = Feet + Way * (Face + 12.f) + Up * (Top + 1.f);

		// What is behind it, out to where we can see at two heights above the sill.
		const float Ahead = FMath::Min(Clear[FMath::Min(Gap + 2, Rows - 1)], Clear[FMath::Min(Gap + 5, Rows - 1)]);
		auto FloorAt = [&](float Along)			// height above our feet, or far below when there is none
		{
			const FVector At = Feet + Way * Along + Up * (Top + 34.f);
			const float Hit = Probe.Ray(At, At - Up * (34.f + Drop));
			return Hit >= 0.f ? Top + 34.f - Hit : -10000.f;
		};
		float Edge = -1.f;
		for (float Along = Face + 10.f; Along < Face + Thickest + 1.f; Along += 8.f)
		{
			if (FloorAt(Along) < Top - 38.f)
			{
				Edge = Along;
				break;
			}
		}
		if (Edge > 0.f)
		{
			for (float Along = Edge + 26.f; Along <= Edge + 92.f; Along += 11.f)
			{
				if (Along + 20.f > Ahead) { break; }
				const float Floor = FloorAt(Along);
				if (Floor < -9000.f) { continue; }
				End = Feet + Way * Along + Up * (Floor + 2.f);
				if (Probe.Fits(End))
				{
					bVault = true;
					return true;
				}
			}
			return false;
		}
		for (float Along = Face + 36.f; Along <= Face + 78.f; Along += 10.f)
		{
			if (Along + 20.f > Ahead) { break; }
			const float Floor = FloorAt(Along);
			if (FMath::Abs(Floor - Top) > 38.f) { continue; }
			End = Feet + Way * Along + Up * (Floor + 2.f);
			if (Probe.Fits(End))
			{
				bVault = false;
				return true;
			}
		}
		return false;
	}

	/** Where the feet are, Alpha of the way through. */
	FVector At(const FVector& From, float Alpha) const
	{
		constexpr float Half = 0.52f;
		auto Ease = [](float X) { return X * X * (3.f - 2.f * X); };
		if (Alpha < Half)
		{
			// Up first, then in.
			const float T = Alpha / Half;
			const float Rise = Ease(FMath::Min(1.f, T * 1.18f));
			const float In = Ease(FMath::Clamp((T - 0.25f) / 0.75f, 0.f, 1.f));
			return FVector(FMath::Lerp(From.X, Over.X, (double)In), FMath::Lerp(From.Y, Over.Y, (double)In), FMath::Lerp(From.Z, Over.Z, (double)Rise));
		}
		const float T = (Alpha - Half) / (1.f - Half);
		const float Out = FMath::Sin(T * UE_HALF_PI);
		return FVector(FMath::Lerp(Over.X, End.X, (double)Out), FMath::Lerp(Over.Y, End.Y, (double)Out), FMath::Lerp(Over.Z, End.Z, (double)(T * T)));
	}

	float Seconds() const { return 0.30f + 0.32f * FMath::Clamp(Height / 200.f, 0.f, 1.f) + (bVault ? 0.12f : 0.f); }
};
