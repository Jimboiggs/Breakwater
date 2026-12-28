#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "BWTypes.h"
#include "BWPlayerController.generated.h"

class ABWCharacter;
class ABWPlayerCharacter;
class ABWPlayerState;
class ABWQuad;
class SBWHud;
class SBWMenu;
class UInputAction;
class UInputMappingContext;
struct FInputActionValue;

struct FBWKillEntry
{
	FString Killer;
	FString Victim;
	EBWWeapon Weapon = EBWWeapon::Carbine;
	bool bHeadshot = false;
	bool bPlayerKiller = false;
	bool bPlayerVictim = false;
	int32 KillerTeam = BWTeam::None;
	int32 VictimTeam = BWTeam::None;
	EBWCause Cause = EBWCause::Bullet;
	double Time = 0.0;
};

struct FBWDamageMark
{
	FVector From = FVector::ZeroVector;
	double Time = 0.0;
};

struct FBWRadarBlip
{
	TWeakObjectPtr<ABWCharacter> Who;
	double Time = 0.0;
};

/** One line of news under the top of the screen. */
struct FBWNotice
{
	FString Line;
	FString Sub;
	EBWTone Tone = EBWTone::Plain;
	double Time = 0.0;
};

/** What the HUD reads every frame. */
struct FBWHudFeed
{
	TArray<FBWKillEntry> Kills;
	TArray<FBWDamageMark> Hurts;
	TArray<FBWRadarBlip> Blips;
	double LastHit = -10.0;
	double LastKill = -10.0;
	bool bLastHitHead = false;
	FString LastVictim;
	FString KilledBy;
	EBWWeapon KilledWith = EBWWeapon::Carbine;
	bool bKilledByHead = false;
	bool bKilledBySelf = false;
	EBWCause KilledCause = EBWCause::Bullet;
	EBWCause LastKillCause = EBWCause::Bullet;
	bool bDead = false;
	bool bScoreboard = false;
	bool bMap = false;				// the full-screen map is up
	int32 MapZoom = 0;				// 0 all of it, then 2x and 4x
	bool bPointing = false;			// picking a place on the map for an airstrike
	FVector2D Pointer = FVector2D::ZeroVector;		// where, in the world
	TArray<FBWNotice> Notices;
	// The firing range.
	float PlateDamage = 0.f;
	float PlateRange = 0.f;
	bool bPlateHead = false;
	double PlateTime = -10.0;
	int32 PlateHits = 0;
	int32 PlatesDown = 0;
	int32 Shots = 0;
	int32 TuneRow = 0;				// which sensitivity the controller is changing
};

UCLASS()
class BREAKWATER_API ABWPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ABWPlayerController();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void SetupInputComponent() override;
	virtual void PlayerTick(float DeltaTime) override;
	virtual bool InputKey(const FInputKeyEventArgs& Params) override;

	// ---- Called by the game mode and the character
	void OnPhaseChanged(EBWMatchPhase Phase);
	void OnLandedHit(bool bKilled, bool bHeadshot);
	void OnKillReported(const ABWPlayerState* Killer, const ABWPlayerState* Victim, EBWWeapon Weapon, bool bHeadshot, EBWCause Cause);
	void OnKilledBy(ABWCharacter* Killer, ABWCharacter* Body);
	void OnGunfire(ABWCharacter* Source, bool bSuppressed);
	void OnHurt(const FVector& From);
	void OnBlast(const FVector& At, float Scale);
	void Notify(const FString& Line, const FString& Sub, EBWTone Tone);
	void OnRewardEarned(EBWReward Reward);
	/** A UAV has just gone round: everyone shows up for a moment. */
	void OnSweep();
	void OnGunUp(int32 Rung);
	void OnPlateHit(float Damage, float Range, bool bHead, bool bDown);
	void OnShot() { ++Feed.Shots; }
	void Rumble(float Strength, float Seconds);

	// ---- Menu actions
	void StartMatch();
	void Resume();
	void QuitToMenu();
	/** Story: back to the last checkpoint, or on to the next mission. */
	void RetryStory();
	void NextMission();
	void OpenPause();
	bool IsMenuOpen() const { return bMenuOpen; }
	bool IsUsingGamepad() const { return bGamepad; }

	ABWPlayerCharacter* GetFighter() const;
	const FBWHudFeed& GetFeed() const { return Feed; }
	/** The quad bike you could get on right now, if any. */
	ABWQuad* GetQuadInReach() const { return QuadInReach.Get(); }
	/** Which entry in FBWData::Maps we are standing in, or -1. */
	int32 GetCurrentMap() const;
	static bool IsMapBuilt(int32 Index);

private:
	void BuildInput();
	void OnMove(const FInputActionValue& Value);
	void OnLookMouse(const FInputActionValue& Value);
	void OnLookPad(const FInputActionValue& Value);
	void OnFire(const FInputActionValue& Value);
	void OnAim(const FInputActionValue& Value);
	void OnSprint(const FInputActionValue& Value);
	void OnSprintToggle();
	void OnJump();
	void OnCrouch();
	void OnReload();
	void OnMelee();
	void OnReward(int32 Which);
	void OnTune(int32 Which);
	void StopPointing(bool bCall);
	void MovePointer(float X, float Y);
	bool IsPlayingRange() const;
	void OnGear(const FInputActionValue& Value, int32 Slot);
	void OnInteract();
	void DriveQuad(float DeltaTime);
	void OnNextWeapon();
	void OnPickWeapon(int32 Slot);
	void OnScoreboard(const FInputActionValue& Value);
	void OnMap();
	void OnView(const FInputActionValue& Value);
	void SwitchWeapon(EBWWeapon Weapon);
	void ApplyLoadout();
	void ApplyLook(float Yaw, float Pitch);
	float AimAssistScale(FVector2D& OutPull, float DeltaTime);
	void ShowMenu(int32 Page);
	void HideMenu();
	void UpdateDeathCamera(float DeltaTime);
	void UpdateMenuCamera(float DeltaTime);
	void SetFreeCamera(const FVector& Location, const FRotator& Rotation, float FOV);

	UPROPERTY() TObjectPtr<UInputMappingContext> Context;
	UPROPERTY() TArray<TObjectPtr<UInputAction>> Actions;
	UPROPERTY() TObjectPtr<UInputAction> MoveAction;
	UPROPERTY() TObjectPtr<UInputAction> MouseAction;
	UPROPERTY() TObjectPtr<UInputAction> PadLookAction;
	UPROPERTY() TObjectPtr<UInputAction> FireAction;
	UPROPERTY() TObjectPtr<UInputAction> AimAction;
	UPROPERTY() TObjectPtr<UInputAction> SprintAction;
	UPROPERTY() TObjectPtr<UInputAction> SprintToggleAction;
	UPROPERTY() TObjectPtr<UInputAction> JumpAction;
	UPROPERTY() TObjectPtr<UInputAction> CrouchAction;
	UPROPERTY() TObjectPtr<UInputAction> ReloadAction;
	UPROPERTY() TObjectPtr<UInputAction> MeleeAction;
	UPROPERTY() TArray<TObjectPtr<UInputAction>> RewardActions;
	UPROPERTY() TArray<TObjectPtr<UInputAction>> TuneActions;
	UPROPERTY() TObjectPtr<UInputAction> InteractAction;
	UPROPERTY() TObjectPtr<UInputAction> GrenadeAction;
	UPROPERTY() TObjectPtr<UInputAction> TacticalAction;
	UPROPERTY() TObjectPtr<UInputAction> NextAction;
	UPROPERTY() TArray<TObjectPtr<UInputAction>> PickActions;
	UPROPERTY() TObjectPtr<UInputAction> ScoreAction;
	UPROPERTY() TObjectPtr<UInputAction> MapAction;
	UPROPERTY() TObjectPtr<UInputAction> ViewAction;
	UPROPERTY() TObjectPtr<UInputAction> PauseAction;
	UPROPERTY() TObjectPtr<ACameraActor> FreeCamera;

	TSharedPtr<SBWHud> Hud;
	TSharedPtr<SBWMenu> Menu;
	FBWHudFeed Feed;
	TWeakObjectPtr<ABWCharacter> KillerPawn;
	TWeakObjectPtr<ABWCharacter> DeadBody;
	TWeakObjectPtr<ABWQuad> QuadInReach;
	float LastLookTime = -10.f;
	int32 TravelIn = 0;				// frames left before we open another map, so the loading page gets drawn
	bool bAutoStart = false;

	FVector2D PadLook = FVector2D::ZeroVector;
	float PadRamp = 0.f;
	bool bGamepad = false;
	bool bMenuOpen = false;
	bool bAimHeld = false;
	double ViewPressed = -1.0;		// when the controller's View button went down, or -1
	FVector DeathView = FVector::ZeroVector;
	float DeathTime = 0.f;
};
