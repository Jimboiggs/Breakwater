#pragma once

#include "CoreMinimal.h"
#include "BWSettings.h"

class ABWPlayerController;
class UPrimitiveComponent;

/**
 * The frame rate test. Bots fight a match by themselves while the camera stands in a few places and turns right round in each.
 * It sees the same things at every quality level, so the numbers can be compared. They end up on the screen, on the clipboard and in a text file.
 *
 * The detailed one carries on at Medium, leaving out one thing at a time. Whatever saves the most is what the map is paying for.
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
		float LongestCard = 0.f;	// the same three at their very worst, which says what a freeze was waiting for
		float LongestRender = 0.f;
		float LongestGame = 0.f;
		int32 Freezes = 0;			// frames that took a twentieth of a second or more
		TArray<float> Views;		// the average from each place
		const TCHAR* HeldBack() const { return Card >= Render && Card >= Game ? TEXT("Graphics card") : TEXT("Processor"); }
	};
	struct FReport
	{
		TArray<FRow> Rows;
		TArray<FRow> Details;		// Medium, then Medium without one thing or another
		TArray<FString> About;		// the PC, the screen and the map
		FString Advice;
		FString File;
	};

	FBWSpeedTest(ABWPlayerController& InPlayer, bool bDetailed);
	/** However it ends, your own settings come back. */
	~FBWSpeedTest();

	/** Once a frame. False when it is over. */
	bool Tick();
	void GetView(FVector& OutLocation, FRotator& OutRotation) const;
	FString GetLine() const;
	static const FReport& Last();

private:
	enum class EStep : uint8 { Settle, Measure };
	/** What to do without. */
	enum class ELess : uint8 { Nothing, SunShadows, Bounce, Mirrors, Lumen, Tracing, LitPlants, TracedPlants, Plants, Lamps, People, Updates, Textures, Pixels };
	void Use(int32 Index);
	void Leave(ELess What);
	/** Puts back whatever Leave took away. */
	void Return();
	void SetFor(const TCHAR* Name, float Value);
	double Settling() const { return Levels[Now].bBrief ? 4.0 : 6.0; }
	double Viewing() const { return Levels[Now].bBrief ? 3.0 : 6.0; }
	/** Everything Unreal can say about each frame, one line each, in a file to be picked apart later. Not in the finished game, which is built without it. */
	void Record(bool bStart);
	void Finish();
	static FString Describe(const UBWSettings& S);

	struct FLevel { FString Name; EBWPreset Preset; ELess Less = ELess::Nothing; bool bBrief = false; };
	struct FKept { TWeakObjectPtr<UPrimitiveComponent> Part; bool bLight, bTraced, bSeen; };
	struct FOwn
	{
		EBWPreset Preset;
		EBWRayTracing RayTracing;
		int32 ResolutionScale, TargetRate, AntiAliasing, Textures, Shadows, Distance, Foliage, Effects, PostProcess, RateCap;
		bool bSync;
	};
	static FOwn Take(const UBWSettings& S);
	static void Give(UBWSettings& S, const FOwn& Was);

	static constexpr double LongestWait = 150.0;		// for shaders that have never been needed before

	TWeakObjectPtr<ABWPlayerController> Player;
	TArray<FVector> Places;
	TArray<FLevel> Levels;
	TArray<FRow> Rows;
	TArray<FRow> Details;
	TArray<FKept> Parts;
	TArray<TPair<FString, float>> Switches;
	TArray<TWeakObjectPtr<class ULightComponent>> Lamps;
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
	FRow Worst;					// only the parts of it that are the most of something
	TArray<double> ViewSum;		// milliseconds spent in each place, and how many frames
	TArray<int32> ViewCount;
	bool bCompiling = false;
	bool bRecording = false;
};
