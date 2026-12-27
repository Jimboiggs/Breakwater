#include "BWSettings.h"
#include "AudioDevice.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"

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
	ResolutionScale = 58;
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
	Mode = EBWMode::FreeForAll;
	Map = 0;
	BotCount = 7;
	ScoreLimit = 30;
	TeamSize = 4;
	TeamScoreLimit = 50;
}

static void SetCVar(const TCHAR* Name, float Value)
{
	if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name)) { Var->Set(Value, ECVF_SetByGameSetting); }
}

void UBWSettings::ApplyLook()
{
	const bool bTraced = RayTracing != EBWRayTracing::Off;
	const bool bHigh = RayTracing == EBWRayTracing::High;

	SetOverallScalabilityLevel(2);
	SetGlobalIlluminationQuality(bHigh ? 2 : bTraced ? 1 : 0);
	SetReflectionQuality(bTraced ? 2 : 1);
	SetShadowQuality(bTraced ? 2 : 1);
	SetFoliageQuality(1);
	SetTextureQuality(2);
	SetResolutionScaleValueEx((float)ResolutionScale);
	ApplyNonResolutionSettings();

	// After the groups above, so these win.
	SetCVar(TEXT("r.RayTracing.Enable"), bTraced ? 1.f : 0.f);
	SetCVar(TEXT("r.Lumen.HardwareRayTracing"), bTraced ? 1.f : 0.f);
	SetCVar(TEXT("r.RayTracing.Shadows"), bTraced ? 1.f : 0.f);
	SetCVar(TEXT("r.ScreenPercentage"), (float)ResolutionScale);
	if (GEngine) { GEngine->DisplayGamma = 2.2f * FMath::Clamp(Brightness, 0.6f, 1.4f); }
}

void UBWSettings::ApplyVolume(const UObject* WorldContext) const
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (World)
	{
		if (FAudioDeviceHandle Device = World->GetAudioDevice()) { Device->SetTransientPrimaryVolume(MasterVolume); }
	}
}
