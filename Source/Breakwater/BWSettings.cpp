#include "BWSettings.h"
#include "AudioDevice.h"
#include "Breakwater.h"
#include "DynamicRHI.h"
#include "Engine/Engine.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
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
	bWindowed = false;
	bSync = false;
	RateCap = 0;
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
	BigBotCount = 17;
	BigTeamSize = 9;
	Mission = 0;
	MissionsOpen = 1;
}

void UBWSettings::UsePreset(EBWPreset Which)
{
	struct FRow { EBWRayTracing Traced; EBWRayTracing Plain; int32 Scale, Smooth, Textures, Shadows, Distance, Foliage, Effects, Post; };
	static const FRow Rows[] = {
		{ EBWRayTracing::Off,		EBWRayTracing::Off,			50, 1, 1, 1, 1, 0, 0, 1 },
		{ EBWRayTracing::Balanced,	EBWRayTracing::Off,			58, 2, 2, 2, 2, 1, 2, 2 },
		{ EBWRayTracing::High,		EBWRayTracing::Software,	67, 2, 3, 2, 3, 2, 3, 3 },
		{ EBWRayTracing::Ultra,		EBWRayTracing::Software,	85, 3, 3, 3, 3, 3, 3, 3 },
	};
	Preset = Which;
	if ((int32)Which >= (int32)UE_ARRAY_COUNT(Rows)) { return; }
	const FRow& R = Rows[(int32)Which];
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
	if (GEngine) { GEngine->DisplayGamma = 2.2f * FMath::Clamp(Brightness, 0.6f, 1.4f); }
}

void UBWSettings::ApplyDisplay()
{
	SetVSyncEnabled(bSync);
	SetFrameRateLimit((float)RateCap);
	const EWindowMode::Type Wanted = bWindowed ? EWindowMode::Windowed : EWindowMode::WindowedFullscreen;
	if (GetFullscreenMode() != Wanted)
	{
		const FIntPoint Desk = GetDesktopResolution();
		if (Desk.X > 0) { SetScreenResolution(bWindowed ? FIntPoint(Desk.X * 3 / 4, Desk.Y * 3 / 4) : Desk); }
		SetFullscreenMode(Wanted);
		ApplyResolutionSettings(false);
	}
	ApplyNonResolutionSettings();
}

void UBWSettings::ApplyVolume(const UObject* WorldContext) const
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (World)
	{
		if (FAudioDeviceHandle Device = World->GetAudioDevice()) { Device->SetTransientPrimaryVolume(MasterVolume); }
	}
}
