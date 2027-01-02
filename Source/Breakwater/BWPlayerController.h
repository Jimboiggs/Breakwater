#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "GameFramework/PlayerController.h"
#include "BWTypes.h"
#include "BWPlayerController.generated.h"

class ABWCharacter;
class ABWLoot;
class ABWPlayerCharacter;
class ABWPlayerState;
class ABWQuad;
class ABWReplay;
class ABWWeather;
class FBWSpeedTest;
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

/** Something a team mate, or you, has pointed out. */
struct FBWPing
{
	FVector At = FVector::ZeroVector;
	TWeakObjectPtr<ABWCharacter> Who;		// an enemy, if it is one. The mark goes where they go
	bool bEnemy = false;
	FString By;
	double Time = 0.0;
	static constexpr double PlaceLasts = 8.0;
	static constexpr double EnemyLasts = 4.5;
	double Lasts() const { return bEnemy ? EnemyLasts : PlaceLasts; }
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
	double BackAt = 0.0;			// when you come back, in world time
	bool bOut = false;				// not until the round or the wave is over
	bool bScoreboard = false;
	bool bMap = false;				// the full-screen map is up
	int32 MapZoom = 0;				// 0 all of it, then 2x and 4x
	bool bPointing = false;			// picking a place on the map for an airstrike
	FVector2D Pointer = FVector2D::ZeroVector;		// where, in the world
	TArray<FBWNotice> Notices;
	TArray<FBWPing> Pings;
	EBWUse Use = EBWUse::None;		// what holding the button would do here
	TWeakObjectPtr<ABWCharacter> UseWhom;
	// Battle royale.
	TWeakObjectPtr<ABWLoot> Loot;	// the gun on the ground you would pick up
	FString Found;					// the last thing you picked up
	double FoundTime = -10.0;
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
	virtual void PreClientTravel(const FString& PendingURL, ETravelType TravelType, bool bIsSeamlessTravel) override;

	// ---- Called by the game mode and the character. For somebody playing on another PC, each of these sends itself there.
	void OnLandedHit(bool bKilled, bool bHeadshot);
	void OnKillReported(const ABWPlayerState* Killer, const ABWPlayerState* Victim, EBWWeapon Weapon, bool bHeadshot, EBWCause Cause);
	void OnKilledBy(ABWCharacter* Killer, ABWCharacter* Body, float Wait);
	/** 1 you won, 0 a draw, -1 you lost. */
	void OnFinished(int32 InResult);
	void OnCapture();
	void OnGunfire(ABWCharacter* Source, bool bSuppressed);
	void OnBulletPath(ABWCharacter* Shooter, const FVector& From, const FVector& To);
	void OnHurt(const FVector& From);
	void OnBlast(const FVector& At, float Scale);
	void Notify(const FString& Line, const FString& Sub, EBWTone Tone, EBWCue Cue = EBWCue::None);
	void OnRewardEarned(EBWReward Reward);
	/** A UAV has just gone round: everyone shows up for a moment. */
	void OnSweep();
	void OnGunUp(int32 Rung);
	/** Somebody on your side has pointed at something. */
	void OnPing(const FVector& At, ABWCharacter* Who, const FString& By);
	/** You are at the wheel of something. */
	void OnMounted(ABWQuad* Quad);
	void OnPlateHit(float Damage, float Range, bool bHead, bool bDown);
	void OnShot() { ++Feed.Shots; }
	/** You have just picked this up. */
	void OnFound(const FString& Name);
	void Rumble(float Strength, float Seconds);

	// ---- Menu actions
	void StartMatch();
	void Resume();
	void QuitToMenu();
	/** Story: back to the last checkpoint, or on to the next mission. */
	void RetryStory();
	void NextMission();
	void OpenPause();
	/** Times frames at several quality levels while bots fight on the map that is picked. */
	void StartTest(bool bDetailed);
	const FBWSpeedTest* GetTest() const { return Test.Get(); }
	bool IsMenuOpen() const { return bMenuOpen; }

	// ---- Playing with friends
	/** Starts the match picked in the menu with the door open. */
	void HostMatch();
	/** Shuts the door, which sends everybody home. */
	void StopHosting();
	void JoinMatch();
	void StopJoining(const FString& Why);
	/** Out of somebody else's match. */
	void LeaveMatch();
	/** Playing in a match on somebody else's PC. */
	bool IsGuest() const { return !HasAuthority(); }
	/** With friends, wherever it is running. */
	bool IsOnline() const { return IsGuest() || GetNetMode() != NM_Standalone; }
	/** On the host: this is somebody on another PC. */
	bool IsAway() const { return HasAuthority() && !IsLocalController(); }
	/** On the host: true once they have told us their name. */
	bool HasArrived() const { return bArrived; }
	/** Seconds spent trying to join. */
	float GetJoinTime() const { return (float)(FPlatformTime::Seconds() - JoinStarted); }
	int32 GetResult() const { return Result; }
	/** Seconds until you are back, or 0. */
	float GetRespawnRemaining() const;
	bool IsUsingGamepad() const { return bGamepad; }

	ABWPlayerCharacter* GetFighter() const;
	const FBWHudFeed& GetFeed() const { return Feed; }
	/** How the last few seconds looked from here. Only on the PC you are playing on. */
	ABWReplay* GetReplay() const { return Replay; }
	bool IsWatchingReplay() const;
	/** The team mate you are looking over the shoulder of, once you are out. */
	const ABWCharacter* GetWatched() const { return Watched.Get(); }
	/** The quad bike you could get on right now, if any. */
	ABWQuad* GetQuadInReach() const { return QuadInReach.Get(); }
	/** Which entry in FBWData::Maps we are standing in, or -1. */
	int32 GetCurrentMap() const;
	static bool IsMapBuilt(int32 Index);

private:
	void OnPhaseChanged(EBWMatchPhase Phase);
	/** Takes the match out of our hands without stopping the clock for everybody else. */
	void LetGoOfEverything();
	void KeepCareer();
	void Travel();

	UFUNCTION(Server, Reliable) void ServerArrive(const FString& Name);
	virtual void ServerArrive_Implementation(const FString& Name);
	UFUNCTION(Client, Reliable) void ClientLandedHit(bool bKilled, bool bHeadshot);
	virtual void ClientLandedHit_Implementation(bool bKilled, bool bHeadshot);
	UFUNCTION(Client, Reliable) void ClientKillReported(const ABWPlayerState* Killer, const ABWPlayerState* Victim, EBWWeapon Weapon, bool bHeadshot, EBWCause Cause);
	virtual void ClientKillReported_Implementation(const ABWPlayerState* Killer, const ABWPlayerState* Victim, EBWWeapon Weapon, bool bHeadshot, EBWCause Cause);
	UFUNCTION(Client, Reliable) void ClientKilledBy(ABWCharacter* Killer, ABWCharacter* Body, float Wait);
	virtual void ClientKilledBy_Implementation(ABWCharacter* Killer, ABWCharacter* Body, float Wait);
	UFUNCTION(Client, Reliable) void ClientFinished(int32 InResult);
	virtual void ClientFinished_Implementation(int32 InResult);
	UFUNCTION(Client, Reliable) void ClientNotice(const FString& Line, const FString& Sub, EBWTone Tone, EBWCue Cue);
	virtual void ClientNotice_Implementation(const FString& Line, const FString& Sub, EBWTone Tone, EBWCue Cue);
	UFUNCTION(Client, Reliable) void ClientRewardEarned(EBWReward Reward);
	virtual void ClientRewardEarned_Implementation(EBWReward Reward);
	UFUNCTION(Client, Reliable) void ClientSweep();
	virtual void ClientSweep_Implementation();
	UFUNCTION(Client, Reliable) void ClientGunUp(int32 Rung);
	virtual void ClientGunUp_Implementation(int32 Rung);
	UFUNCTION(Client, Reliable) void ClientCapture();
	virtual void ClientCapture_Implementation();
	UFUNCTION(Client, Reliable) void ClientPing(FVector_NetQuantize At, ABWCharacter* Who, const FString& By);
	virtual void ClientPing_Implementation(FVector_NetQuantize At, ABWCharacter* Who, const FString& By);
	UFUNCTION(Server, Reliable) void ServerPing(FVector_NetQuantize At, ABWCharacter* Who);
	virtual void ServerPing_Implementation(FVector_NetQuantize At, ABWCharacter* Who);
	/** Seen enough of how it happened. */
	UFUNCTION(Server, Reliable) void ServerReady();
	virtual void ServerReady_Implementation();
	/** Uses a killstreak reward, on the host. */
	void CallReward(EBWReward Reward, const FVector& Target);
	UFUNCTION(Server, Reliable) void ServerCallReward(EBWReward Reward, FVector_NetQuantize Target);
	virtual void ServerCallReward_Implementation(EBWReward Reward, FVector_NetQuantize Target);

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
	void OnInteract(const FInputActionValue& Value);
	void OnPingPressed();
	/** What there is to do here with the button held. */
	void FindUse();
	/** Battle royale: picks up what you walk over, and finds the gun you would take. */
	void FindLoot();
	/** The guns you can change between: the two you picked, or whatever you have found. */
	void StepWeapon(int32 Way);
	void StopReplay(bool bTell);
	/** The next living team mate, or the one before. */
	void Watch(int32 Way);
	void UpdateWatching(float DeltaTime);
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
	UPROPERTY() TObjectPtr<UInputAction> PingAction;
	UPROPERTY() TObjectPtr<ABWReplay> Replay;
	UPROPERTY() TObjectPtr<ABWWeather> Weather;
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
	TSharedPtr<FBWSpeedTest> Test;
	FBWHudFeed Feed;
	TWeakObjectPtr<ABWCharacter> KillerPawn;
	TWeakObjectPtr<ABWCharacter> DeadBody;
	TWeakObjectPtr<ABWCharacter> Watched;
	bool bReplayDue = false;
	bool bWasShowing = false;
	bool bUseHeld = false;
	float NextPing = 0.f;
	float NextGrab = 0.f;
	int32 PingsLeft = 3;
	float WatchDistance = 260.f;
	TWeakObjectPtr<ABWQuad> QuadInReach;
	float LastLookTime = -10.f;
	int32 TravelIn = 0;				// frames left before we open another map, so the loading page gets drawn
	bool bAutoStart = false;
	bool bOpenDoor = false;			// the next map we open is for friends too
	bool bArrived = false;
	EBWMatchPhase SeenPhase = EBWMatchPhase::Menu;
	int32 Result = 0;
	int32 MyStreak = 0;
	float PlayedFrom = 0.f;
	double JoinStarted = 0.0;

	FVector2D PadLook = FVector2D::ZeroVector;
	float PadRamp = 0.f;
	bool bGamepad = false;
	bool bMenuOpen = false;
	bool bAimHeld = false;
	double ViewPressed = -1.0;		// when the controller's View button went down, or -1
	FVector DeathView = FVector::ZeroVector;
	float DeathTime = 0.f;
};
