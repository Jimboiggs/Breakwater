#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameUserSettings.h"
#include "BWTypes.h"
#include "BWSettings.generated.h"

/** How light bounces and reflects. Only the last three need a card with ray tracing hardware. */
UENUM()
enum class EBWRayTracing : uint8
{
	Off,			// screen-space only, the fastest
	Software,		// Lumen without ray tracing hardware
	Balanced,		// traced sun shadows, reflections and bounce light, tuned for 4 GB laptop cards
	High,			// the same with more rays
	Ultra,			// full detail at every reflection hit, and traced reflections on glass
	Count UMETA(Hidden)
};

/** One-touch quality. Changing any single graphics option turns this into Custom. */
UENUM()
enum class EBWPreset : uint8
{
	Low,
	Medium,
	High,
	Ultra,
	Custom,
	Count UMETA(Hidden)
};

/** Saved between sessions in Saved/Config. */
UCLASS(Config = GameUserSettings, ConfigDoNotCheckDefaults)
class BREAKWATER_API UBWSettings : public UGameUserSettings
{
	GENERATED_BODY()

public:
	UBWSettings();
	static UBWSettings* Get();
	virtual void SetToDefaults() override;

	/** Pushes the graphics choices into the renderer. */
	void ApplyLook();
	/** Window mode, vertical sync and the frame rate cap. */
	void ApplyDisplay();
	void ApplyVolume(const UObject* WorldContext) const;

	/** Sets every graphics option at once. */
	void UsePreset(EBWPreset Which);
	/** Looks at the graphics card and picks a preset. Runs by itself the first time the game starts. */
	void DetectPreset();
	/** True when the card and driver can trace rays in hardware. */
	static bool CanTraceRays();
	/** How many sparks, puffs and bits an explosion throws. 1 is the full amount on a mid-range card. */
	float GetEffectsDetail() const;

	// ---- Graphics
	UPROPERTY(Config) EBWPreset Preset;
	UPROPERTY(Config) EBWRayTracing RayTracing;
	UPROPERTY(Config) int32 ResolutionScale;		// percent of the screen, rebuilt to full size afterwards
	UPROPERTY(Config) int32 TargetRate;				// 0, or the frame rate dynamic resolution tries to hold
	UPROPERTY(Config) int32 AntiAliasing;			// 0 FXAA, 1 TAA, 2 TSR, 3 TSR high
	UPROPERTY(Config) int32 Textures;				// the rest are 0 low to 3 ultra
	UPROPERTY(Config) int32 Shadows;
	UPROPERTY(Config) int32 Distance;
	UPROPERTY(Config) int32 Foliage;
	UPROPERTY(Config) int32 Effects;
	UPROPERTY(Config) int32 PostProcess;
	UPROPERTY(Config) bool bMotionBlur;
	UPROPERTY(Config) bool bWindowed;
	UPROPERTY(Config) bool bSync;
	UPROPERTY(Config) int32 RateCap;				// 0 for none
	UPROPERTY(Config) float Brightness;				// 1 is neutral
	UPROPERTY(Config) bool bDetected;

	// ---- Everything else
	UPROPERTY(Config) float MouseSensitivity;
	UPROPERTY(Config) float PadSensitivity;
	UPROPERTY(Config) float AimSensitivity;			// multiplier while aiming
	UPROPERTY(Config) float FieldOfView;
	UPROPERTY(Config) float MasterVolume;
	UPROPERTY(Config) bool bInvertLook;
	UPROPERTY(Config) bool bAimAssist;
	UPROPERTY(Config) bool bVibration;
	UPROPERTY(Config) bool bToggleAim;
	UPROPERTY(Config) bool bShowFps;

	UPROPERTY(Config) EBWDifficulty Difficulty;
	UPROPERTY(Config) EBWWeapon Loadout;
	UPROPERTY(Config) EBWWeapon Sidearm;
	UPROPERTY(Config) EBWGear Lethal;
	UPROPERTY(Config) EBWGear Tactical;
	UPROPERTY(Config) EBWMode Mode;
	UPROPERTY(Config) int32 Map;
	UPROPERTY(Config) int32 BotCount;
	UPROPERTY(Config) int32 ScoreLimit;
	UPROPERTY(Config) int32 TeamSize;
	UPROPERTY(Config) int32 TeamScoreLimit;
	UPROPERTY(Config) int32 BigBotCount;			// the same two for maps marked as big
	UPROPERTY(Config) int32 BigTeamSize;
	UPROPERTY(Config) int32 Mission;				// the one picked in the menu
	UPROPERTY(Config) int32 MissionsOpen;			// how many can be played so far

	/** Set while a different map loads, so the match starts by itself once we get there. */
	bool bStartOnLoad = false;
};
