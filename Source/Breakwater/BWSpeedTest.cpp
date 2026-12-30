#include "BWSpeedTest.h"
#include "Breakwater.h"
#include "BWGameState.h"
#include "BWPlayerController.h"
#include "BWYard.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Engine/World.h"
#include "HAL/PlatformApplicationMisc.h"
#include "HAL/PlatformMemory.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RHI.h"
#include "RenderTimer.h"
#include "ShaderCompiler.h"

static FBWSpeedTest::FReport& LastReport()
{
	static FBWSpeedTest::FReport Report;
	return Report;
}

const FBWSpeedTest::FReport& FBWSpeedTest::Last() { return LastReport(); }

FBWSpeedTest::FOwn FBWSpeedTest::Take(const UBWSettings& S)
{
	return { S.Preset, S.RayTracing, S.ResolutionScale, S.TargetRate, S.AntiAliasing, S.Textures, S.Shadows, S.Distance, S.Foliage, S.Effects, S.PostProcess, S.RateCap, S.bSync };
}

void FBWSpeedTest::Give(UBWSettings& S, const FOwn& Was)
{
	S.Preset = Was.Preset;
	S.RayTracing = Was.RayTracing;
	S.ResolutionScale = Was.ResolutionScale;
	S.TargetRate = Was.TargetRate;
	S.AntiAliasing = Was.AntiAliasing;
	S.Textures = Was.Textures;
	S.Shadows = Was.Shadows;
	S.Distance = Was.Distance;
	S.Foliage = Was.Foliage;
	S.Effects = Was.Effects;
	S.PostProcess = Was.PostProcess;
	S.RateCap = Was.RateCap;
	S.bSync = Was.bSync;
	S.ApplyLook();
	S.ApplyDisplay();
}

FString FBWSpeedTest::Describe(const UBWSettings& S)
{
	static const TCHAR* Light[] = { TEXT("off"), TEXT("software"), TEXT("RT balanced"), TEXT("RT high"), TEXT("RT ultra") };
	static const TCHAR* Smooth[] = { TEXT("FXAA"), TEXT("TAA"), TEXT("TSR"), TEXT("TSR high") };
	auto Four = [](int32 Level) { static const TCHAR* Names[] = { TEXT("low"), TEXT("medium"), TEXT("high"), TEXT("ultra") }; return Names[FMath::Clamp(Level, 0, 3)]; };
	return FString::Printf(TEXT("render resolution %d%%, lighting %s, smoothing %s, textures %s, shadows %s, distance %s, grass %s, effects %s, post %s"), S.ResolutionScale, Light[FMath::Clamp((int32)S.RayTracing, 0, 4)],
		Smooth[FMath::Clamp(S.AntiAliasing, 0, 3)], Four(S.Textures), Four(S.Shadows), Four(S.Distance), Four(S.Foliage), Four(S.Effects), Four(S.PostProcess));
}

FBWSpeedTest::FBWSpeedTest(ABWPlayerController& InPlayer) : Player(&InPlayer), Own(Take(*UBWSettings::Get()))
{
	if (const ABWYard* Yard = ABWYard::Get(&InPlayer))
	{
		Places = Yard->Points;
		// One more, as far from the others as there is.
		FVector Far = FVector::ZeroVector;
		double Best = -1.0;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(BWSpeedTest), false);
		Params.MobilityType = EQueryMobilityType::Static;		// whoever happens to be standing there doesn't count
		for (const FVector& Spot : Yard->Hotspots)
		{
			// Not from inside something, such as a parked helicopter.
			if (InPlayer.GetWorld()->OverlapBlockingTestByChannel(Spot + FVector(0.0, 0.0, 165.0), FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(30.f), Params)) { continue; }
			double Nearest = 1.0e12;
			for (const FVector& Other : Places) { Nearest = FMath::Min(Nearest, FVector::Dist(Spot, Other)); }
			if (Nearest > Best)
			{
				Best = Nearest;
				Far = Spot;
			}
		}
		if (Best > 0.0) { Places.Add(Far); }
	}
	if (!Places.Num()) { Places.Add(FVector::ZeroVector); }

	// Yours first, then the presets that aren't the same thing. Ultra is left out: it wants more memory than most cards have, and running out tells you nothing.
	static const TCHAR* Names[] = { TEXT("LOW"), TEXT("MEDIUM"), TEXT("HIGH"), TEXT("ULTRA") };
	const bool bPreset = Own.Preset < EBWPreset::Custom;
	Levels.Add({ bPreset ? FString::Printf(TEXT("YOURS (%s)"), Names[(int32)Own.Preset]) : FString(TEXT("YOURS")), EBWPreset::Custom });
	for (EBWPreset Each : { EBWPreset::Low, EBWPreset::Medium, EBWPreset::High })
	{
		if (Each != Own.Preset) { Levels.Add({ Names[(int32)Each], Each }); }
	}
	Use(0);
}

FBWSpeedTest::~FBWSpeedTest()
{
	if (UBWSettings* S = UBWSettings::Get()) { Give(*S, Own); }
}

void FBWSpeedTest::Use(int32 Index)
{
	Now = Index;
	Step = EStep::Settle;
	StepAt = LevelAt = LastAt = FPlatformTime::Seconds();
	Frames.Reset();
	Card = Render = Game = 0.0;
	UBWSettings* S = UBWSettings::Get();
	if (!S) { return; }
	if (Levels[Index].Preset < EBWPreset::Custom) { S->UsePreset(Levels[Index].Preset); }
	// Nothing may hold it back or help it along.
	S->TargetRate = 0;
	S->RateCap = 0;
	S->bSync = false;
	S->ApplyLook();
	S->ApplyDisplay();
}

bool FBWSpeedTest::Tick()
{
	const double Time = FPlatformTime::Seconds();
	const float Frame = (float)((Time - LastAt) * 1000.0);
	LastAt = Time;
	if (!Player.IsValid()) { return false; }
	if (Step == EStep::Settle)
	{
		bCompiling = false;
#if WITH_EDITOR
		bCompiling = GShaderCompilingManager && GShaderCompilingManager->IsCompiling() && Time - LevelAt < LongestWait;
#endif
		if (bCompiling && Time - StepAt > SettleTime * 0.5) { StepAt = Time - SettleTime * 0.5; }		// hold it half way
		if (Time - StepAt >= SettleTime)
		{
			Step = EStep::Measure;
			StepAt = Time;
		}
		return true;
	}
	Frames.Add(Frame);
	Card += FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles());
	Render += FPlatformTime::ToMilliseconds(GRenderThreadTime);
	Game += FPlatformTime::ToMilliseconds(GGameThreadTime);
	if (Time - StepAt < ViewTime * Places.Num()) { return true; }

	double Sum = 0.0;
	for (float Each : Frames) { Sum += Each; }
	Frames.Sort([](float A, float B) { return A > B; });
	const int32 Slow = FMath::Max(1, Frames.Num() / 100);
	double SlowSum = 0.0;
	for (int32 i = 0; i < Slow; ++i) { SlowSum += Frames[i]; }
	FRow& Row = Rows.AddDefaulted_GetRef();
	Row.Name = Levels[Now].Name;
	Row.Setup = Describe(*UBWSettings::Get());
	Row.Average = (float)(1000.0 * Frames.Num() / FMath::Max(Sum, 1.0));
	Row.Low = (float)(1000.0 * Slow / FMath::Max(SlowSum, 1.0));
	Row.Worst = Frames[0];
	Row.Card = (float)(Card / Frames.Num());
	Row.Render = (float)(Render / Frames.Num());
	Row.Game = (float)(Game / Frames.Num());
	if (Now + 1 < Levels.Num())
	{
		Use(Now + 1);
		return true;
	}
	Finish();
	return false;
}

void FBWSpeedTest::GetView(FVector& OutLocation, FRotator& OutRotation) const
{
	const double Since = FPlatformTime::Seconds() - StepAt;
	const double Each = Step == EStep::Settle ? SettleTime / Places.Num() : ViewTime;		// a quick look at everything first, so it is all in memory
	const double Along = FMath::Clamp(Since / Each, 0.0, Places.Num() - 0.0001);
	const int32 Place = FMath::FloorToInt32(Along);
	OutLocation = Places[Place] + FVector(0.0, 0.0, 165.0);
	OutRotation = FRotator(-2.0, FMath::Frac(Along) * 360.0 + Place * 90.0, 0.0);
}

FString FBWSpeedTest::GetLine() const
{
	const double Each = SettleTime + ViewTime * Places.Num();
	const double Since = FPlatformTime::Seconds() - StepAt + (Step == EStep::Measure ? SettleTime : 0.0);
	const int32 Left = FMath::Max(0, FMath::CeilToInt32(Each * (Levels.Num() - Now) - Since));
	return FString::Printf(TEXT("%d OF %d   %s   %s"), Now + 1, Levels.Num(), *Levels[Now].Name, bCompiling ? TEXT("PREPARING SHADERS, WHICH ONLY HAPPENS ONCE") : *FString::Printf(TEXT("%d SECONDS LEFT"), Left));
}

void FBWSpeedTest::Finish()
{
	FReport& R = LastReport();
	R = FReport();
	R.Rows = Rows;
	const UBWSettings* S = UBWSettings::Get();
	const ABWGameState* Match = ABWGameState::Get(Player.Get());
	const FPlatformMemoryConstants& Memory = FPlatformMemory::GetConstants();
	FTextureMemoryStats Video;
	RHIGetTextureMemoryStats(Video);
	R.About.Add(FString::Printf(TEXT("%s, driver %s, %.1f GB of video memory"), *GRHIAdapterName, *GRHIAdapterUserDriverVersion, (float)Video.DedicatedVideoMemory / (1024.f * 1024.f * 1024.f)));
	R.About.Add(FString::Printf(TEXT("%s, %u GB of memory"), *FPlatformMisc::GetCPUBrand().TrimStartAndEnd(), Memory.TotalPhysicalGB));
	R.About.Add(FString::Printf(TEXT("%s on %s, %d bots, %s"), *UBWSettings::DescribeSize(S->GetScreenResolution()), FBWData::Map(FMath::Max(0, Player->GetCurrentMap())).Name, Match ? Match->GetOptions().BotCount : 0, FBWData::SkyName(Match ? Match->GetOptions().Sky : EBWSky::Usual)));

	const FRow* Best = nullptr;		// the most demanding preset that stays smooth
	for (const FRow& Row : Rows) { Best = Row.Average >= 60.f && (!Best || Row.Card > Best->Card) ? &Row : Best; }
	if (Best) { R.Advice = FString::Printf(TEXT("%s is the best looking of these that averages 60 or more."), *Best->Name); }
	else { R.Advice = TEXT("None of these averages 60. Turning Render resolution down, or Lighting off, helps most."); }

	FString Text = TEXT("Breakwater frame rate test, ") + FDateTime::Now().ToString(TEXT("%d/%m/%Y %H:%M")) + LINE_TERMINATOR;
#if WITH_EDITOR
	Text += TEXT("Played from the project, not from a finished build") LINE_TERMINATOR;
#endif
	for (const FString& Line : R.About) { Text += Line + LINE_TERMINATOR; }
	Text += LINE_TERMINATOR;
	Text += TEXT("                  average   1% low   slowest    card  render    game   held back by") LINE_TERMINATOR;
	for (const FRow& Row : Rows) { Text += FString::Printf(TEXT("%-16s %6.0f fps %4.0f fps %6.1f ms %4.1f ms %4.1f ms %4.1f ms   %s"), *Row.Name, Row.Average, Row.Low, Row.Worst, Row.Card, Row.Render, Row.Game, Row.HeldBack()) + LINE_TERMINATOR; }
	Text += LINE_TERMINATOR;
	for (const FRow& Row : Rows) { Text += Row.Name + TEXT(": ") + Row.Setup + LINE_TERMINATOR; }
	Text += FString(LINE_TERMINATOR) + R.Advice + LINE_TERMINATOR;

	R.File = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("FrameRates.txt"));
	FString Before;
	FFileHelper::LoadFileToString(Before, *R.File);		// newest first, with the earlier ones kept underneath
	if (!FFileHelper::SaveStringToFile(Before.IsEmpty() ? Text : Text + LINE_TERMINATOR + TEXT("----------------------------------------") + LINE_TERMINATOR + LINE_TERMINATOR + Before, *R.File)) { R.File.Reset(); }
	FPlatformApplicationMisc::ClipboardCopy(*Text);
	UE_LOG(LogBreakwater, Display, TEXT("%s"), *Text);
}
