#pragma once

#include "CoreMinimal.h"
#include "BWSettings.h"

class ABWPlayerController;

/**
 * The frame rate test. Bots fight a match by themselves while the camera stands in a few places and turns right round in each.
 * It sees the same things at every quality level, so the numbers can be compared. They end up on the screen, on the clipboard and in a text file.
 */
class FBWSpeedTest
{
public:
	struct FRow
	{
		FString Name;
		FString Setup;
		float Average = 0.f;		// frames per second
		float Low = 0.f;			// the slowest one in a hundred, the same way
		float Worst = 0.f;			// the slowest frame of all, in milliseconds
		float Card = 0.f;			// milliseconds a frame: the graphics card, then the two halves of the game
		float Render = 0.f;
		float Game = 0.f;
		const TCHAR* HeldBack() const { return Card >= Render && Card >= Game ? TEXT("Graphics card") : TEXT("Processor"); }
	};
	struct FReport
	{
		TArray<FRow> Rows;
		TArray<FString> About;		// the PC, the screen and the map
		FString Advice;
		FString File;
	};

	explicit FBWSpeedTest(ABWPlayerController& InPlayer);
	/** However it ends, your own settings come back. */
	~FBWSpeedTest();

	/** Once a frame. False when it is over. */
	bool Tick();
	void GetView(FVector& OutLocation, FRotator& OutRotation) const;
	FString GetLine() const;
	static const FReport& Last();

private:
	enum class EStep : uint8 { Settle, Measure };
	void Use(int32 Index);
	void Finish();
	static FString Describe(const UBWSettings& S);

	struct FLevel { FString Name; EBWPreset Preset; };
	struct FOwn
	{
		EBWPreset Preset;
		EBWRayTracing RayTracing;
		int32 ResolutionScale, TargetRate, AntiAliasing, Textures, Shadows, Distance, Foliage, Effects, PostProcess, RateCap;
		bool bSync;
	};
	static FOwn Take(const UBWSettings& S);
	static void Give(UBWSettings& S, const FOwn& Was);

	static constexpr double SettleTime = 6.0;
	static constexpr double ViewTime = 6.0;
	static constexpr double LongestWait = 150.0;		// for shaders that have never been needed before

	TWeakObjectPtr<ABWPlayerController> Player;
	TArray<FVector> Places;
	TArray<FLevel> Levels;
	TArray<FRow> Rows;
	FOwn Own;
	int32 Now = 0;
	EStep Step = EStep::Settle;
	double StepAt = 0.0;		// when this step began, in real time
	double LevelAt = 0.0;
	double LastAt = 0.0;
	TArray<float> Frames;		// milliseconds
	double Card = 0.0;
	double Render = 0.0;
	double Game = 0.0;
	bool bCompiling = false;
};
