#include "BWSettings.h"
#include "AudioDevice.h"
#include "Breakwater.h"
#include "DynamicRHI.h"
#include "Engine/Engine.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GenericPlatform/GenericApplication.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMisc.h"
#include "RHIGlobals.h"
#include "RHIStats.h"
#include "RenderUtils.h"
#include "UObject/UObjectIterator.h"

UBWSettings::UBWSettings()
{
	SetToDefaults();
}

UBWSettings* UBWSettings::Get()
{
	return GEngine ? Cast<UBWSettings>(GEngine->GetGameUserSettings()) : nullptr;
}

void UBWSettings::SetToDefaults()
{
	Super::SetToDefaults();
	RayTracing = EBWRayTracing::Balanced;
	UsePreset(EBWPreset::Medium);
	bMotionBlur = true;
	bSync = false;
	RateCap = 0;
	ChosenOn = FIntPoint::ZeroValue;
	HudWidth = 1;
	TargetRate = 0;
	bDetected = false;
	Brightness = 1.f;
	MouseSensitivity = 1.f;
	PadSensitivity = 1.f;
	AimSensitivity = 0.9f;
	FieldOfView = 90.f;
	MasterVolume = 0.8f;
	bInvertLook = false;
	bAimAssist = true;
	bVibration = true;
	bToggleAim = false;
	bShowFps = false;
	bKillCam = true;
	TeamColours = 0;
	bSeenBasics = false;
	ZoneScoreLimit = 150;
	RoundLimit = 4;
	SquadSize = 4;
	Sky = EBWSky::Usual;
	Difficulty = EBWDifficulty::Regular;
	Loadout = EBWWeapon::Carbine;
	Sidearm = EBWWeapon::Pistol;
	Lethal = EBWGear::Frag;
	Tactical = EBWGear::Flash;
	Mode = EBWMode::FreeForAll;
	Map = 0;
	BotCount = 7;
	ScoreLimit = 30;
	TeamSize = 4;
	TeamScoreLimit = 50;
	PointScoreLimit = 150;
	bRewards = true;
	BigBotCount = 17;
	BigTeamSize = 9;
	RoyaleBots = 29;
	RoyaleMap = 0;
	Mission = 0;
	MissionsOpen = 1;
	PlayerName = TEXT("Player");
	JoinAddress = FString();
	bSplitFriends = false;
}

void UBWSettings::PickMode(EBWMode Wanted)
{
	// Going back to a kind of game goes back to where it was last played.
	if (FBWData::Map(Map).bRoyale) { RoyaleMap = Map; }
	else if (!FBWData::Map(Map).bRange) { MapBefore = Map; }
	Mode = Wanted;
	if (FBWData::Fits(Map, Mode)) { return; }
	Map = Mode == EBWMode::Royale ? RoyaleMap : MapBefore;
	if (!FBWData::Fits(Map, Mode)) { StepMap(1); }
}

void UBWSettings::StepMap(int32 Way)
{
	const int32 Count = FBWData::Maps().Num();
	for (int32 Try = 0; Try < Count; ++Try)
	{
		Map = (Map + (Way < 0 ? -1 : 1) + Count) % Count;
		if (FBWData::Fits(Map, Mode)) { return; }
	}
}

/** What each preset sets. */
struct FBWPresetRow { EBWRayTracing Traced; EBWRayTracing Plain; int32 Scale, Smooth, Textures, Shadows, Distance, Foliage, Effects, Post; };
static const FBWPresetRow PresetRows[] = {
	{ EBWRayTracing::Off,		EBWRayTracing::Off,			50, 1, 1, 1, 1, 0, 0, 1 },
	{ EBWRayTracing::Balanced,	EBWRayTracing::Off,			58, 2, 2, 2, 2, 1, 2, 2 },
	{ EBWRayTracing::High,		EBWRayTracing::Software,	67, 2, 3, 2, 3, 2, 3, 3 },
	{ EBWRayTracing::Ultra,		EBWRayTracing::Software,	85, 3, 3, 3, 3, 3, 3, 3 },
};
static constexpr int32 PresetCount = (int32)UE_ARRAY_COUNT(PresetRows);

void UBWSettings::StepPreset(int32 Way)
{
	if (Preset != EBWPreset::Custom)
	{
		UsePreset((EBWPreset)FMath::Clamp((int32)Preset + Way, 0, PresetCount - 1));
		return;
	}
	// From a mix of your own, down is the best preset that asks less of the card and up is the first that asks more.
	const bool bRays = CanTraceRays();
	const float Mine = (int32)RayTracing + ResolutionScale / 12.f + AntiAliasing + Textures + Shadows + Distance + Foliage + Effects + PostProcess;
	int32 Best = Way < 0 ? 0 : PresetCount - 1;
	for (int32 i = 0; i < PresetCount; ++i)
	{
		const FBWPresetRow& R = PresetRows[i];
		const float Asks = (int32)(bRays ? R.Traced : R.Plain) + R.Scale / 12.f + R.Smooth + R.Textures + R.Shadows + R.Distance + R.Foliage + R.Effects + R.Post;
		if (Way < 0 && Asks < Mine) { Best = FMath::Max(Best, i); }
		if (Way > 0 && Asks > Mine) { Best = FMath::Min(Best, i); }
	}
	UsePreset((EBWPreset)Best);
}

void UBWSettings::UsePreset(EBWPreset Which)
{
	Preset = Which;
	if ((int32)Which >= PresetCount) { return; }
	const FBWPresetRow& R = PresetRows[(int32)Which];
	// While the engine is still starting up there is no card to ask, so the defaults assume the best.
	RayTracing = !GIsRHIInitialized || CanTraceRays() ? R.Traced : R.Plain;
	ResolutionScale = R.Scale;
	AntiAliasing = R.Smooth;
	Textures = R.Textures;
	Shadows = R.Shadows;
	Distance = R.Distance;
	Foliage = R.Foliage;
	Effects = R.Effects;
	PostProcess = R.Post;
}

bool UBWSettings::CanTraceRays()
{
	return GIsRHIInitialized && GRHISupportsRayTracing && GRHISupportsRayTracingShaders && IsRayTracingAllowed();
}

void UBWSettings::DetectPreset()
{
	bDetected = true;
	float Gigabytes = 0.f;
	if (GDynamicRHI)
	{
		FTextureMemoryStats Stats;
		RHIGetTextureMemoryStats(Stats);
		Gigabytes = Stats.DedicatedVideoMemory / (1024.f * 1024.f * 1024.f);
	}
	// Memory says what fits, the engine's own benchmark says how fast it is.
	RunHardwareBenchmark(10);
	const float Speed = GetLastGPUBenchmarkResult();
	EBWPreset Best = Gigabytes > 11.f ? EBWPreset::Ultra : Gigabytes > 7.f ? EBWPreset::High : Gigabytes > 3.2f ? EBWPreset::Medium : EBWPreset::Low;
	if (Speed > 0.f && Speed < 45.f) { Best = EBWPreset::Low; }
	else if (Speed > 0.f && Speed < 130.f && Best > EBWPreset::Medium) { Best = EBWPreset::Medium; }
	UsePreset(Best);
	UE_LOG(LogBreakwater, Log, TEXT("Graphics: %s, %.1f GB, speed %.0f, ray tracing %s, preset %d"), *GRHIAdapterName, Gigabytes, Speed, CanTraceRays() ? TEXT("yes") : TEXT("no"), (int32)Best);
}

float UBWSettings::GetEffectsDetail() const
{
	static const float Amount[] = { 0.45f, 0.7f, 1.f, 1.35f };
	return Amount[FMath::Clamp(Effects, 0, 3)];
}

/** The project's own ini outranks quality settings, so these are set from code to be sure they stick. */
static void SetCVar(const TCHAR* Name, float Value)
{
	if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name)) { Var->Set(Value, ECVF_SetByCode); }
}

void UBWSettings::ApplyLook()
{
	if (!CanTraceRays() && RayTracing > EBWRayTracing::Software) { RayTracing = EBWRayTracing::Software; }
	const bool bTraced = RayTracing >= EBWRayTracing::Balanced;
	static const int32 Bounce[] = { 0, 2, 1, 2, 3 };
	static const int32 Mirror[] = { 1, 2, 2, 2, 3 };
	const int32 Level = FMath::Clamp((int32)RayTracing, 0, 4);

	SetOverallScalabilityLevel(2);
	SetGlobalIlluminationQuality(Bounce[Level]);
	SetReflectionQuality(Mirror[Level]);
	SetShadowQuality(Shadows);
	SetTextureQuality(Textures);
	SetViewDistanceQuality(Distance);
	SetFoliageQuality(Foliage);
	SetVisualEffectQuality(Effects);
	SetPostProcessingQuality(PostProcess);
	SetAntiAliasingQuality(FMath::Clamp(AntiAliasing, 1, 3));
	SetResolutionScaleValueEx((float)ResolutionScale);
	ApplyNonResolutionSettings();

	// After the groups above, so these win.
	SetCVar(TEXT("r.RayTracing.Enable"), bTraced);
	SetCVar(TEXT("r.RayTracing.Shadows"), bTraced);
	SetCVar(TEXT("r.Lumen.HardwareRayTracing"), bTraced);
	SetCVar(TEXT("r.RayTracing.Geometry.SkeletalMeshes"), bTraced);		// the lower levels leave people out of shadows and reflections
	SetCVar(TEXT("r.RayTracing.DynamicGeometry.MaxUpdatePrimitivesPerFrame"), -1.f);
	SetCVar(TEXT("r.Lumen.HardwareRayTracing.LightingMode"), RayTracing == EBWRayTracing::Ultra ? 2.f : 0.f);
	SetCVar(TEXT("r.Lumen.TranslucencyReflections.FrontLayer.Enable"), RayTracing >= EBWRayTracing::High);
	SetCVar(TEXT("r.Lumen.TranslucencyReflections.FrontLayer.Allow"), RayTracing >= EBWRayTracing::High);
	if (RayTracing == EBWRayTracing::Off && Shadows >= 2)
	{
		// Without bounce light, distance fields keep rooms and alleys from glowing.
		SetCVar(TEXT("r.DistanceFieldAO"), 1.f);
		SetCVar(TEXT("r.AOQuality"), 1.f);
	}
	else { SetCVar(TEXT("r.DistanceFieldAO"), Level > 0); }

	// How finely light is gathered. The map carries these numbers, so they are written into whichever one is open.
	static const float Gather[] = { 0.75f, 0.75f, 0.75f, 1.f, 1.5f };
	for (TObjectIterator<APostProcessVolume> It; It; ++It)
	{
		if (It->IsTemplate() || !It->GetWorld() || !It->GetWorld()->IsGameWorld()) { continue; }
		It->Settings.LumenFinalGatherQuality = Gather[Level];
		It->Settings.LumenSceneLightingQuality = FMath::Min(Gather[Level], 1.f);
		It->Settings.LumenReflectionQuality = FMath::Min(Gather[Level], 1.f);
	}

	static const float Methods[] = { 1.f, 2.f, 4.f, 4.f };
	SetCVar(TEXT("r.AntiAliasingMethod"), Methods[FMath::Clamp(AntiAliasing, 0, 3)]);
	SetCVar(TEXT("r.ScreenPercentage"), (float)ResolutionScale);
	SetCVar(TEXT("r.Tonemapper.Sharpen"), ResolutionScale < 80 ? 0.45f : 0.25f);
	SetCVar(TEXT("r.VolumetricFog"), Effects >= 3);
	SetCVar(TEXT("r.MotionBlurQuality"), bMotionBlur ? (PostProcess >= 3 ? 4.f : 3.f) : 0.f);
	SetCVar(TEXT("r.ContactShadows"), Shadows >= 1);
	SetCVar(TEXT("r.DynamicRes.FrameTimeBudget"), TargetRate > 0 ? 1000.f / TargetRate : 33.3f);
	SetCVar(TEXT("r.DynamicRes.MaxScreenPercentage"), (float)ResolutionScale);
	SetCVar(TEXT("r.DynamicRes.MinScreenPercentage"), FMath::Max(33.f, ResolutionScale * 0.6f));
	SetCVar(TEXT("r.DynamicRes.OperationMode"), TargetRate > 0 ? 2.f : 0.f);
	ApplyBrightness();
}

void UBWSettings::ApplyBrightness() const
{
	if (GEngine) { GEngine->DisplayGamma = 2.2f * FMath::Clamp(Brightness, 0.6f, 1.4f); }
}

void UBWSettings::ApplyDisplay()
{
	SetVSyncEnabled(bSync);
	SetFrameRateLimit((float)GetRateCap());
	const EWindowMode::Type Way = GetFullscreenMode();
	const FIntPoint Native = GetNativeSize();
	if (Way != EWindowMode::Windowed && Native.X > 0)
	{
		// A different monitor from last time, such as a laptop plugged in at a desk? Start from its own size and shape.
		const bool bMoved = ChosenOn.X > 0 && ChosenOn != Native;
		if (Way == EWindowMode::WindowedFullscreen || bMoved) { ChangeScreen(Way, Native); }
		ChosenOn = Native;
		ConfirmVideoMode();
	}
	ApplyNonResolutionSettings();
}

void UBWSettings::ChangeScreen(EWindowMode::Type Way, FIntPoint Size)
{
	const FIntPoint Native = GetNativeSize();
	if (Native.X > 0)
	{
		if (Way == EWindowMode::WindowedFullscreen) { Size = GetFillSize(); }
		else if (Size.X <= 0 || Size.Y <= 0) { Size = Native; }
		ChosenOn = Native;
	}
	if (GetScreenResolution() == Size && GetFullscreenMode() == Way) { return; }
	SetScreenResolution(Size);
	SetFullscreenMode(Way);
	ApplyResolutionSettings(false);
}

/** The monitor the game is on, or null when there is nothing to ask. */
static const FMonitorInfo* FindMonitor(const FDisplayMetrics& Metrics, const FString& Id, int32 Index)
{
	const int32 Closest = Metrics.GetClosestMonitorFromIDAndIndex(Id, Index);
	if (Metrics.MonitorInfo.IsValidIndex(Closest)) { return &Metrics.MonitorInfo[Closest]; }
	const FMonitorInfo* Primary = Metrics.MonitorInfo.FindByPredicate([](const FMonitorInfo& M) { return M.bIsPrimary; });
	return Primary ? Primary : Metrics.MonitorInfo.Num() ? &Metrics.MonitorInfo[0] : nullptr;
}

FIntPoint UBWSettings::GetNativeSize() const
{
	if (FSlateApplication::IsInitialized())
	{
		FDisplayMetrics Metrics;
		FSlateApplication::Get().GetCachedDisplayMetrics(Metrics);
		if (const FMonitorInfo* Monitor = FindMonitor(Metrics, GetDisplayID(), GetDisplayIndex()))
		{
			// The panel's own answer, unless Windows is already showing more than that.
			const FIntPoint OwnSize(Monitor->NativeWidth, Monitor->NativeHeight);
			const FIntPoint Shown(Monitor->DisplayRect.Right - Monitor->DisplayRect.Left, Monitor->DisplayRect.Bottom - Monitor->DisplayRect.Top);
			const FIntPoint Best = Shown.X * Shown.Y > OwnSize.X * OwnSize.Y ? Shown : OwnSize;
			if (Best.X > 0 && Best.Y > 0) { return Best; }
		}
	}
	return GetDesktopResolution();
}

FIntPoint UBWSettings::GetFillSize() const
{
	// While the game holds the screen at a lower resolution, that is what the desktop claims to be.
	const FIntPoint Desk = GetDesktopResolution();
	return GetFullscreenMode() == EWindowMode::Fullscreen || Desk.X <= 0 || Desk.Y <= 0 ? GetNativeSize() : Desk;
}

TArray<FIntPoint> UBWSettings::GetSizes(EWindowMode::Type Way) const
{
	if (Way == EWindowMode::WindowedFullscreen) { return { GetFillSize() }; }
	const FIntPoint Native = GetNativeSize();
	TArray<FIntPoint> Sizes;
	auto Fits = [&Native](const FIntPoint& S) { return S.X >= 1024 && S.Y >= 720 && (Native.X <= 0 || (S.X <= Native.X && S.Y <= Native.Y)); };
	if (Way == EWindowMode::Fullscreen && GDynamicRHI && FSlateApplication::IsInitialized())
	{
		// Ask the monitor. Going through the monitor rather than the card also works on laptops where the two aren't wired together.
		FDisplayMetrics Metrics;
		FSlateApplication::Get().GetCachedDisplayMetrics(Metrics);
		const FMonitorInfo* Monitor = FindMonitor(Metrics, GetDisplayID(), GetDisplayIndex());
		FScreenResolutionArray Modes;
		if ((Monitor && RHIGetAvailableResolutionsForDisplay(Modes, true, Monitor->NativeHandle)) || RHIGetAvailableResolutions(Modes, true))
		{
			for (const FScreenResolutionRHI& Shown : Modes)
			{
				const FIntPoint Size((int32)Shown.Width, (int32)Shown.Height);
				if (Fits(Size)) { Sizes.AddUnique(Size); }
			}
		}
	}
	else if (Way == EWindowMode::Windowed)
	{
		// Every common shape: 5:4, 4:3, 3:2, 16:10, 16:9, 21:9 and 32:9.
		static const FIntPoint Common[] = {
			{ 1280, 720 }, { 1280, 800 }, { 1280, 960 }, { 1280, 1024 }, { 1366, 768 }, { 1440, 900 }, { 1600, 900 }, { 1600, 1200 }, { 1680, 1050 }, { 1680, 720 },
			{ 1920, 1080 }, { 1920, 1200 }, { 1920, 1280 }, { 2256, 1504 }, { 2560, 720 }, { 2560, 1080 }, { 2560, 1440 }, { 2560, 1600 }, { 2880, 1800 }, { 3000, 2000 },
			{ 3440, 1440 }, { 3840, 1080 }, { 3840, 1600 }, { 3840, 2160 }, { 5120, 1440 }, { 5120, 2160 } };
		for (const FIntPoint& Size : Common)
		{
			if (Fits(Size)) { Sizes.Add(Size); }
		}
	}
	if (Native.X > 0) { Sizes.AddUnique(Native); }
	if (!Sizes.Num()) { Sizes.Add(FIntPoint(1280, 720)); }
	Sizes.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.X != B.X ? A.X < B.X : A.Y < B.Y; });
	return Sizes;
}

FIntPoint UBWSettings::GetWindowSize() const
{
	const FIntPoint Native = GetNativeSize();
	FIntPoint Best(1280, 720);
	float BestScore = 0.f;
	for (const FIntPoint& Size : GetSizes(EWindowMode::Windowed))
	{
		if (Size.X > Native.X * 0.85f || Size.Y > Native.Y * 0.85f) { continue; }
		const bool bSameShape = FMath::Abs(((float)Size.X * Native.Y) / ((float)Size.Y * Native.X) - 1.f) < 0.03f;
		const float Score = (float)Size.X * Size.Y * (bSameShape ? 1.f : 0.5f);
		if (Score > BestScore)
		{
			BestScore = Score;
			Best = Size;
		}
	}
	return Best;
}

FString UBWSettings::DescribeSize(FIntPoint Size)
{
	struct FShape { const TCHAR* Name; float Ratio; };
	static const FShape Shapes[] = { { TEXT("5:4"), 1.25f }, { TEXT("4:3"), 1.3333f }, { TEXT("3:2"), 1.5f }, { TEXT("16:10"), 1.6f }, { TEXT("16:9"), 1.7778f }, { TEXT("21:9"), 2.37f }, { TEXT("32:9"), 3.5556f } };
	const float Ratio = Size.Y > 0 ? (float)Size.X / Size.Y : 0.f;
	for (const FShape& Shape : Shapes)
	{
		if (FMath::Abs(Ratio / Shape.Ratio - 1.f) < 0.024f) { return FString::Printf(TEXT("%d x %d  (%s)"), Size.X, Size.Y, Shape.Name); }
	}
	return FString::Printf(TEXT("%d x %d"), Size.X, Size.Y);
}

int32 UBWSettings::GetRateCap() const
{
	return RateCap < 0 ? FPlatformMisc::GetMaxRefreshRate() : RateCap;
}

void UBWSettings::ApplyVolume(const UObject* WorldContext) const
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (World)
	{
		if (FAudioDeviceHandle Device = World->GetAudioDevice()) { Device->SetTransientPrimaryVolume(MasterVolume); }
	}
}
