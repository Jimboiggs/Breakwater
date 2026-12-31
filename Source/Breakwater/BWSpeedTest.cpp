#include "BWSpeedTest.h"
#include "Breakwater.h"
#include "BWGameState.h"
#include "BWPlayerController.h"
#include "BWYard.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/LightComponent.h"
#include "DynamicRHI.h"
#include "Engine/StaticMesh.h"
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
#include "UObject/UObjectIterator.h"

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

FBWSpeedTest::FBWSpeedTest(ABWPlayerController& InPlayer, bool bDetailed) : Player(&InPlayer), Own(Take(*UBWSettings::Get()))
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
	if (bDetailed)
	{
		auto Try = [this](const TCHAR* Name, ELess Less) { Levels.Add({ Name, EBWPreset::Medium, Less, true }); };
		Try(TEXT("Medium, everything on"), ELess::Nothing);
		Try(TEXT("No traced sun shadows"), ELess::SunShadows);
		Try(TEXT("No bounced light"), ELess::Bounce);
		Try(TEXT("No reflections"), ELess::Mirrors);
		Try(TEXT("Neither of those"), ELess::Lumen);
		Try(TEXT("No ray tracing"), ELess::Tracing);
		Try(TEXT("Far trees out of the light"), ELess::FarTrees);
		Try(TEXT("Plants out of ray tracing"), ELess::TracedPlants);
		Try(TEXT("No trees or bushes"), ELess::Plants);
		Try(TEXT("No lamps"), ELess::Lamps);
		Try(TEXT("People out of ray tracing"), ELess::People);
		Try(TEXT("Fewer light updates"), ELess::Updates);
		Try(TEXT("Smallest textures"), ELess::Textures);
		Try(TEXT("A third of the pixels"), ELess::Pixels);
	}
	Use(0);
}

FBWSpeedTest::~FBWSpeedTest()
{
	Return();
	if (UBWSettings* S = UBWSettings::Get()) { Give(*S, Own); }
}

void FBWSpeedTest::Use(int32 Index)
{
	Now = Index;
	Step = EStep::Settle;
	StepAt = LevelAt = LastAt = FPlatformTime::Seconds();
	Frames.Reset();
	Card = Render = Game = 0.0;
	Worst = FRow();
	ViewSum.Init(0.0, Places.Num());
	ViewCount.Init(0, Places.Num());
	NextMemory = 0.0;
	Return();
	UBWSettings* S = UBWSettings::Get();
	if (!S) { return; }
	const ELess Less = Levels[Index].Less;
	if (Levels[Index].Preset < EBWPreset::Custom) { S->UsePreset(Levels[Index].Preset); }
	if (Less == ELess::Tracing) { S->RayTracing = EBWRayTracing::Off; }
	if (Less == ELess::Textures) { S->Textures = 0; }
	if (Less == ELess::Pixels) { S->ResolutionScale = FMath::RoundToInt32(S->ResolutionScale * 0.577f); }		// both ways, so a third as many
	// Nothing may hold it back or help it along.
	S->TargetRate = 0;
	S->RateCap = 0;
	S->bSync = false;
	S->ApplyLook();
	S->ApplyDisplay();
	Leave(Less);
}

void FBWSpeedTest::SetFor(const TCHAR* Name, float Value)
{
	IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name);
	if (!Var) { return; }
	Switches.Add({ Name, Var->GetFloat() });
	Var->Set(Value, ECVF_SetByScalability);		// no stronger than the quality settings that own it, so they can still change it afterwards
}

void FBWSpeedTest::Leave(ELess What)
{
	UWorld* World = Player.IsValid() ? Player->GetWorld() : nullptr;
	if (!World) { return; }
	switch (What)
	{
	case ELess::SunShadows:
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(TEXT("r.RayTracing.Shadows"))) { Var->Set(0.f, ECVF_SetByCode); }		// every quality level sets this one again
		break;
	case ELess::People:
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(TEXT("r.RayTracing.Geometry.SkeletalMeshes"))) { Var->Set(0.f, ECVF_SetByCode); }		// and this
		break;
	case ELess::Bounce: SetFor(TEXT("r.Lumen.DiffuseIndirect.Allow"), 0.f); break;
	case ELess::Mirrors: SetFor(TEXT("r.Lumen.Reflections.Allow"), 0.f); break;
	case ELess::Lumen:
		SetFor(TEXT("r.Lumen.DiffuseIndirect.Allow"), 0.f);
		SetFor(TEXT("r.Lumen.Reflections.Allow"), 0.f);
		break;
	case ELess::Updates: SetFor(TEXT("r.LumenScene.SurfaceCache.CardCapturesPerFrame"), 40.f); break;
	case ELess::Lamps:
		for (TObjectIterator<ULightComponent> It; It; ++It)
		{
			if (It->GetWorld() != World || It->GetLightType() == LightType_Directional || !It->IsVisible()) { continue; }
			Lamps.Add(*It);
			It->SetVisibility(false);
		}
		break;
	case ELess::FarTrees:
	case ELess::TracedPlants:
	case ELess::Plants:
		for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
		{
			if (It->GetWorld() != World || !It->GetStaticMesh()) { continue; }
			const FString Name = It->GetStaticMesh()->GetName();
			if (!Name.Contains(TEXT("Tree")) && !Name.StartsWith(TEXT("SM_Bush")) && !Name.StartsWith(TEXT("SM_Shrub"))) { continue; }
			if (What == ELess::FarTrees && !It->IsA<UInstancedStaticMeshComponent>()) { continue; }		// the ones nobody can walk up to are all in batches
			Parts.Add({ *It, (bool)It->bAffectDynamicIndirectLighting, (bool)It->bVisibleInRayTracing, It->IsVisible() });
			It->SetAffectDynamicIndirectLighting(false);
			if (What != ELess::FarTrees) { It->SetVisibleInRayTracing(false); }
			if (What == ELess::Plants) { It->SetVisibility(false); }
		}
		break;
	default: break;
	}
}

void FBWSpeedTest::Return()
{
	for (const TPair<FString, float>& Was : Switches)
	{
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(*Was.Key)) { Var->Set(Was.Value, ECVF_SetByScalability); }
	}
	for (const FKept& Was : Parts)
	{
		UPrimitiveComponent* Part = Was.Part.Get();
		if (!Part) { continue; }
		Part->SetAffectDynamicIndirectLighting(Was.bLight);
		Part->SetVisibleInRayTracing(Was.bTraced);
		Part->SetVisibility(Was.bSeen);
	}
	for (const TWeakObjectPtr<ULightComponent>& Lamp : Lamps) { if (Lamp.IsValid()) { Lamp->SetVisibility(true); } }
	Switches.Reset();
	Parts.Reset();
	Lamps.Reset();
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
		if (bCompiling && Time - StepAt > Settling() * 0.5) { StepAt = Time - Settling() * 0.5; }		// hold it half way
		if (Time - StepAt >= Settling())
		{
			Step = EStep::Measure;
			StepAt = Time;
		}
		return true;
	}
	Frames.Add(Frame);
	const float OnCard = FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles());
	const float OnRender = FPlatformTime::ToMilliseconds(GRenderThreadTime);
	const float OnGame = FPlatformTime::ToMilliseconds(GGameThreadTime);
	Card += OnCard;
	Render += OnRender;
	Game += OnGame;
	Worst.LongestCard = FMath::Max(Worst.LongestCard, OnCard);
	Worst.LongestRender = FMath::Max(Worst.LongestRender, OnRender);
	Worst.LongestGame = FMath::Max(Worst.LongestGame, OnGame);
	Worst.Freezes += Frame >= 50.f ? 1 : 0;
	const int32 View = FMath::Clamp(FMath::FloorToInt32((Time - StepAt) / Viewing()), 0, Places.Num() - 1);
	ViewSum[View] += Frame;
	++ViewCount[View];
	if (Time >= NextMemory)
	{
		NextMemory = Time + 0.25;
		FRHIMemoryStats Video;
		RHIGetMemoryStats(Video);
		Worst.Used = FMath::Max(Worst.Used, (float)(Video.UsedLocal / 1048576.0));
		Worst.Budget = (float)(Video.BudgetLocal / 1048576.0);
	}
	if (Time - StepAt < Viewing() * Places.Num()) { return true; }

	double Sum = 0.0;
	for (float Each : Frames) { Sum += Each; }
	Frames.Sort([](float A, float B) { return A > B; });
	const int32 Slow = FMath::Max(1, Frames.Num() / 100);
	double SlowSum = 0.0;
	for (int32 i = 0; i < Slow; ++i) { SlowSum += Frames[i]; }
	FRow& Row = (Levels[Now].bBrief ? Details : Rows).Add_GetRef(Worst);
	for (int32 i = 0; i < Places.Num(); ++i) { Row.Views.Add((float)(1000.0 * ViewCount[i] / FMath::Max(ViewSum[i], 1.0))); }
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
	const double Each = Step == EStep::Settle ? Settling() / Places.Num() : Viewing();		// a quick look at everything first, so it is all in memory
	const double Along = FMath::Clamp(Since / Each, 0.0, Places.Num() - 0.0001);
	const int32 Place = FMath::FloorToInt32(Along);
	OutLocation = Places[Place] + FVector(0.0, 0.0, 165.0);
	OutRotation = FRotator(-2.0, FMath::Frac(Along) * 360.0 + Place * 90.0, 0.0);
}

FString FBWSpeedTest::GetLine() const
{
	double Whole = 0.0;
	for (int32 i = Now; i < Levels.Num(); ++i) { Whole += Levels[i].bBrief ? 4.0 + 3.0 * Places.Num() : 6.0 + 6.0 * Places.Num(); }
	const double Since = FPlatformTime::Seconds() - StepAt + (Step == EStep::Measure ? Settling() : 0.0);
	const int32 Left = FMath::Max(0, FMath::CeilToInt32(Whole - Since));
	return FString::Printf(TEXT("%d OF %d   %s   %s"), Now + 1, Levels.Num(), *Levels[Now].Name, bCompiling ? TEXT("PREPARING SHADERS, WHICH ONLY HAPPENS ONCE") : *FString::Printf(TEXT("%d SECONDS LEFT"), Left));
}

void FBWSpeedTest::Finish()
{
	FReport& R = LastReport();
	R = FReport();
	R.Rows = Rows;
	R.Details = Details;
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
	Text += TEXT("                  freezes   longest: card    render      game   video memory        from each place") LINE_TERMINATOR;
	auto Views = [](const FRow& Row)
	{
		FString Out;
		for (float Each : Row.Views) { Out += FString::Printf(TEXT("%5.0f"), Each); }
		return Out;
	};
	for (const FRow& Row : Rows)
	{
		Text += FString::Printf(TEXT("%-16s %8d %12.0f ms %6.0f ms %6.0f ms   %4.0f of %4.0f MB "), *Row.Name, Row.Freezes, Row.LongestCard, Row.LongestRender, Row.LongestGame, Row.Used, Row.Budget) + Views(Row) + LINE_TERMINATOR;
	}
	Text += LINE_TERMINATOR;
	if (Details.Num())
	{
		Text += TEXT("                             average   1% low    card   saves   freezes   video memory   from each place") LINE_TERMINATOR;
		for (const FRow& Row : Details)
		{
			Text += FString::Printf(TEXT("%-26s %6.0f fps %4.0f fps %4.1f ms %4.1f ms %7d      %4.0f MB    "), *Row.Name, Row.Average, Row.Low, Row.Card, Details[0].Card - Row.Card, Row.Freezes, Row.Used) + Views(Row) + LINE_TERMINATOR;
		}
		Text += LINE_TERMINATOR;
	}
	for (const FRow& Row : Rows) { Text += Row.Name + TEXT(": ") + Row.Setup + LINE_TERMINATOR; }
	Text += FString(LINE_TERMINATOR) + R.Advice + LINE_TERMINATOR;

	R.File = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("FrameRates.txt"));
	FString Before;
	FFileHelper::LoadFileToString(Before, *R.File);		// newest first, with the earlier ones kept underneath
	if (!FFileHelper::SaveStringToFile(Before.IsEmpty() ? Text : Text + LINE_TERMINATOR + TEXT("----------------------------------------") + LINE_TERMINATOR + LINE_TERMINATOR + Before, *R.File)) { R.File.Reset(); }
	FPlatformApplicationMisc::ClipboardCopy(*Text);
	UE_LOG(LogBreakwater, Display, TEXT("%s"), *Text);
}
