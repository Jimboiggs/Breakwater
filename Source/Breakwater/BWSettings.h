#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameUserSettings.h"
#include "BWTypes.h"
#include "BWSettings.generated.h"

/** 0: off, 1: tuned for a 4 GB laptop RTX card, 2: for something stronger. */
UENUM()
enum class EBWRayTracing : uint8
{
	Off,
	Balanced,
	High,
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
	void ApplyVolume(const UObject* WorldContext) const;

	UPROPERTY(Config) EBWRayTracing RayTracing;
	UPROPERTY(Config) int32 ResolutionScale;		// percent of the screen, TSR rebuilds the rest
	UPROPERTY(Config) float Brightness;				// 1 is neutral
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
	UPROPERTY(Config) EBWMode Mode;
	UPROPERTY(Config) int32 Map;
	UPROPERTY(Config) int32 BotCount;
	UPROPERTY(Config) int32 ScoreLimit;
	UPROPERTY(Config) int32 TeamSize;
	UPROPERTY(Config) int32 TeamScoreLimit;

	/** Set while a different map loads, so the match starts by itself once we get there. */
	bool bStartOnLoad = false;
};
