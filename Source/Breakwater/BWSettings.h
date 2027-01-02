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
	/** Vertical sync and the frame rate cap. Also notices when the game has been moved to a different monitor. */
	void ApplyDisplay();
	/** Changes window mode and resolution. Borderless always fills the screen, whatever size is asked for. */
	void ChangeScreen(EWindowMode::Type Way, FIntPoint Size);
	/** The full size of the monitor the game is on, even while it is running at a lower one. */
	FIntPoint GetNativeSize() const;
	/** What borderless covers: the desktop as Windows has it set, which is nearly always the same thing. */
	FIntPoint GetFillSize() const;
	/** What can be picked in each window mode, smallest first. */
	TArray<FIntPoint> GetSizes(EWindowMode::Type Way) const;
	/** A sensible window to start with: the monitor's own shape, with room round it. */
	FIntPoint GetWindowSize() const;
	/** "3440 x 1440  (21:9)" */
	static FString DescribeSize(FIntPoint Size);
	/** The cap in frames per second, 0 for none. */
	int32 GetRateCap() const;
	void ApplyVolume(const UObject* WorldContext) const;
	void ApplyBrightness() const;

	/** Sets every graphics option at once. */
	void UsePreset(EBWPreset Which);
	/** One preset down or up, stopping at Low and Ultra. */
	void StepPreset(int32 Way);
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
	UPROPERTY(Config) bool bSync;
	UPROPERTY(Config) int32 RateCap;				// 0 for none, -1 for whatever the monitor runs at
	UPROPERTY(Config) FIntPoint ChosenOn;			// the size of the monitor when the resolution was picked
	UPROPERTY(Config) int32 HudWidth;				// how far out the HUD may spread: 0 the whole screen, 1 as on 21:9, 2 as on 16:9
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
	UPROPERTY(Config) bool bKillCam;
	UPROPERTY(Config) int32 TeamColours;			// which pair of colours stands for us and them, see FBWInk
	UPROPERTY(Config) bool bSeenBasics;				// the page for people who have never played has been up once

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
	UPROPERTY(Config) int32 PointScoreLimit;		// domination
	UPROPERTY(Config) int32 ZoneScoreLimit;			// hardpoint
	UPROPERTY(Config) int32 RoundLimit;				// search and destroy: rounds to win
	UPROPERTY(Config) int32 SquadSize;				// survival: how many on your side, bots included
	UPROPERTY(Config) EBWSky Sky;
	UPROPERTY(Config) bool bRewards;				// killstreak rewards
	UPROPERTY(Config) int32 BigBotCount;			// the same two for maps marked as big
	UPROPERTY(Config) int32 BigTeamSize;
	UPROPERTY(Config) int32 RoyaleBots;				// battle royale: everybody you are up against
	UPROPERTY(Config) int32 RoyaleMap;				// and the map it was last played on
	UPROPERTY(Config) int32 Mission;				// the one picked in the menu
	UPROPERTY(Config) int32 MissionsOpen;			// how many can be played so far

	// ---- Playing with friends
	UPROPERTY(Config) FString PlayerName;
	UPROPERTY(Config) FString JoinAddress;			// the last one typed
	UPROPERTY(Config) bool bSplitFriends;			// team games: friends on both sides

	/** The map that was picked before trying a mode that has maps of its own. */
	int32 MapBefore = 0;
	/** Changes the mode, and the map with it if this one isn't for that. */
	void PickMode(EBWMode Wanted);
	/** The next map this mode can be played on. */
	void StepMap(int32 Way);

	/** Set while a different map loads, so the match starts by itself once we get there. */
	bool bStartOnLoad = false;

	/** The next match is only there to time frames. */
	bool bTestNext = false;
	/** And to find out what each part of the picture costs, which takes longer. */
	bool bTestDetail = false;
};
