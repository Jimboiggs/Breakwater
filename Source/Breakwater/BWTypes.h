#pragma once

#include "CoreMinimal.h"
#include "BWTypes.generated.h"

UENUM(BlueprintType)
enum class EBWWeapon : uint8
{
	Carbine,
	SMG,
	Marksman,
	Rifle,
	LMG,
	Shotgun,
	Sniper,
	Pistol,
	Revolver,
	Launcher,
	Blade,			// a knife. Only the infected and some of a survival wave carry one
	Count UMETA(Hidden)
};

UENUM(BlueprintType)
enum class EBWDifficulty : uint8
{
	Recruit,
	Regular,
	Hardened,
	Veteran,
	Count UMETA(Hidden)
};

UENUM(BlueprintType)
enum class EBWMatchPhase : uint8
{
	Menu,
	Countdown,
	Playing,
	Finished
};

UENUM(BlueprintType)
enum class EBWMode : uint8
{
	FreeForAll,
	TeamDeathmatch,
	Story,
	Domination,
	GunGame,
	Range,			// nobody to fight, just targets
	Hardpoint,		// one place to hold, and it keeps moving
	Infected,		// whoever they kill joins them
	Search,			// one life a round, and a bomb
	Survival,		// your side against wave after wave
	Royale,			// down by parachute with one life, and the last one left wins
	Count UMETA(Hidden)
};

/** What the weather and the hour do to a map. */
UENUM(BlueprintType)
enum class EBWSky : uint8
{
	Usual,			// as the map was made
	Night,
	Rain,
	Storm,			// both
	Count UMETA(Hidden)
};

/** Things done by standing still and holding a button. */
UENUM()
enum class EBWUse : uint8
{
	None,
	Revive,
	Plant,
	Defuse
};

/** What did the damage. */
UENUM(BlueprintType)
enum class EBWCause : uint8
{
	Bullet,
	Quad,
	Grenade,
	Vehicle,
	Semtex,
	Mine,
	Fire,
	Fall,			// off the edge of the map
	Melee,
	Airstrike,
	Drone,
	Rocket,
	Knife,			// thrown
	Bomb,			// the one people plant
	Turned,			// joined the infected without anybody's help
	Ring			// left outside in a battle royale
};

/** What can be lying about in a battle royale. */
UENUM()
enum class EBWLoot : uint8
{
	Gun,
	Ammo,
	Plate,			// armour
	Gear
};

/** What a run of kills without dying earns you. */
UENUM(BlueprintType)
enum class EBWReward : uint8
{
	Uav,			// shows every enemy on the map for a while
	Airstrike,		// a line of bombs, wherever you point on the map
	Drones,			// three that go looking for people
	Count UMETA(Hidden)
};

/** Something everybody hears or sees at once, wherever it was decided. */
UENUM()
enum class EBWBang : uint8
{
	Blast,
	Flash,
	Stun,
	Pop,			// a drone shot out of the air
	Splash
};

/** The sound that goes with a line of news. */
UENUM()
enum class EBWCue : uint8
{
	None,
	Radio,
	Taken,
	Lost
};

/** Things you carry besides guns. */
UENUM(BlueprintType)
enum class EBWGear : uint8
{
	Frag,
	Semtex,
	Molotov,
	Mine,
	Flash,
	Stun,
	Stim,
	Smoke,
	Knife,
	Count UMETA(Hidden)
};

/** The two pockets it goes in. */
namespace BWSlot
{
	static constexpr int32 Lethal = 0;
	static constexpr int32 Tactical = 1;
	static constexpr int32 Count = 2;
}

/** What happens once it has left your hand. */
enum class EBWGearStyle : uint8
{
	Timed,		// bounces about until the fuse runs out
	Sticky,		// holds on to whatever it hits
	Shatter,	// breaks on the first thing it hits
	Planted,	// lies in wait
	Blade,		// flies straight and stays in what it hits
	Self		// for you, not for them
};

/** Moving part drawn separately from the gun's body. */
enum class EBWAction : uint8
{
	None,
	Slide,		// kicks back with each shot and stays back when empty
	Bolt,		// worked by hand after each shot
	Drum		// turns by one chamber with each shot
};

/** Vehicles you can drive. */
UENUM(BlueprintType)
enum class EBWRide : uint8
{
	Quad,
	Tug,
	Suv,
	Truck,
	Count UMETA(Hidden)
};

/** How a line of news should look: good for you, bad for you, or neither. */
UENUM()
enum class EBWTone : uint8
{
	Plain,
	Good,
	Bad
};

/** Team numbers. You are always on Home in a team game; in free-for-all nobody is on a team. */
namespace BWTeam
{
	static constexpr int32 None = -1;
	static constexpr int32 Home = 0;
	static constexpr int32 Away = 1;
}

/** How many of the guns can be picked. The rest are handed out. */
namespace BWGuns
{
	static constexpr int32 Choice = (int32)EBWWeapon::Blade;
}

struct BREAKWATER_API FBWModeInfo
{
	const TCHAR* Name;
	const TCHAR* Description;
};

/** A place to fight. Level is the file in Content/Maps. */
struct BREAKWATER_API FBWMapInfo
{
	const TCHAR* Level;
	const TCHAR* Name;
	const TCHAR* Description;
	bool bBig = false;		// room for more bots than usual
	bool bRoof = false;		// nothing can be dropped on it from above
	bool bRange = false;	// the firing range, which has a mode to itself
	const TCHAR* Credit = nullptr;	// whose map it was drawn from, if it is a real place
	bool bRoyale = false;	// made for a battle royale, and too big for anything else
};

struct BREAKWATER_API FBWRewardSpec
{
	const TCHAR* Name;
	const TCHAR* Short;
	const TCHAR* Description;
	int32 Kills;			// in one life
};

/** Everything that makes one gun feel different from another. Edit the table in BWTypes.cpp to rebalance. */
struct BREAKWATER_API FBWWeaponSpec
{
	const TCHAR* AssetName = TEXT("Carbine");
	const TCHAR* DisplayName = TEXT("");
	const TCHAR* Description = TEXT("");
	bool bAutomatic = true;
	bool bSuppressed = false;
	bool bScoped = false;
	bool bBlade = false;			// no rounds: the trigger swings it
	float RocketSpeed = 0.f;		// cm a second, if what comes out flies and blows up

	float RoundsPerMinute = 800.f;
	int32 MagazineSize = 30;
	int32 ReserveAmmo = 180;
	int32 Pellets = 1;
	float PelletSpread = 0.f;		// degrees the shot always opens up by, even when aiming
	float CycleTime = 0.f;			// seconds to work the bolt between shots
	EBWAction Action = EBWAction::None;
	FVector ActionAt = FVector::ZeroVector;

	float DamageNear = 28.f;
	float DamageFar = 21.f;
	float RangeNear = 2200.f;		// cm: full damage up to here
	float RangeFar = 4500.f;		// cm: DamageFar from here on
	float HeadMultiplier = 1.5f;
	float LimbMultiplier = 0.9f;

	float ReloadTime = 2.1f;
	float ReloadEmptyTime = 2.6f;
	float AimTime = 0.24f;
	float SprintToFireTime = 0.2f;

	float AimFOV = 58.f;
	float AimViewmodelFOV = 48.f;
	float HipSpread = 2.6f;			// degrees, half angle
	float AimSpread = 0.05f;
	float SpreadPerShot = 0.35f;
	float MoveSpread = 1.6f;

	float RecoilPitch = 0.42f;		// degrees per shot
	float RecoilYaw = 0.20f;
	float KickBack = 2.2f;			// viewmodel, cm
	float MoveSpeedScale = 1.f;
	float NoiseRadius = 5200.f;
	float BotRange = 1500.f;		// how far away bots like to stand with it
	float BotShare = 1.f;			// how often they turn up with it

	FVector HipOffset = FVector(2.f, 6.8f, -5.6f);

	float SecondsPerShot() const { return 60.f / RoundsPerMinute; }
	float DamageAt(float Distance) const
	{
		return FMath::GetMappedRangeValueClamped(FVector2D(RangeNear, RangeFar), FVector2D(DamageNear, DamageFar), Distance);
	}
};

/** Everything that makes one piece of equipment different from another. */
struct BREAKWATER_API FBWGearSpec
{
	const TCHAR* AssetName = TEXT("Grenade");
	const TCHAR* DisplayName = TEXT("");
	const TCHAR* Description = TEXT("");
	EBWGearStyle Style = EBWGearStyle::Timed;
	int32 Slot = BWSlot::Lethal;
	int32 Carried = 2;				// at the start of each life
	float Fuse = 4.f;				// seconds
	bool bCook = false;				// the fuse burns while you hold it
	float ThrowSpeed = 1650.f;
	float Lift = 210.f;				// added upwards, so a level throw still arcs
	float BotShare = 1.f;
};

/** How sharp the bots are. */
struct BREAKWATER_API FBWBotSkill
{
	const TCHAR* Name = TEXT("");
	float ReactionTime = 0.35f;		// seconds before a seen enemy is acted on
	float AimError = 4.f;			// degrees of error when first acquiring a target
	float AimSettleTime = 0.8f;		// seconds to walk the error down
	float AimFloor = 0.7f;			// degrees of error that never goes away
	float TurnRate = 300.f;			// degrees per second
	float DamageScale = 0.7f;
	float ViewDistance = 6000.f;
	float Aggression = 0.5f;		// 0 keeps to cover, 1 pushes
};

struct BREAKWATER_API FBWData
{
	static const FBWWeaponSpec& Weapon(EBWWeapon Weapon);
	static const FBWGearSpec& Gear(EBWGear Gear);
	/** Steps through the gear that fits one pocket. */
	static EBWGear NextGear(EBWGear From, int32 Way);
	/** Picks one at random for a bot. */
	static EBWGear RandomGear(int32 Slot);
	static const FBWBotSkill& Skill(EBWDifficulty Difficulty);
	static const TArray<FString>& Callsigns();
	static const FBWModeInfo& Mode(EBWMode Mode);
	/** Steps through the modes in the order the menu shows them. */
	static EBWMode NextMode(EBWMode From, int32 Way);
	static const FBWRewardSpec& Reward(EBWReward Reward);
	/** The guns of a gun game, first to last. One more kill after the last, with no gun at all, wins it. */
	static const TArray<EBWWeapon>& Ladder();
	static const TArray<FBWMapInfo>& Maps();
	static const FBWMapInfo& Map(int32 Index);
	/** Whether this mode can be played there. The firing range and the battle royale have maps to themselves. */
	static bool Fits(int32 Map, EBWMode Playing);
	static const TCHAR* TeamName(int32 Team, EBWMode Playing = EBWMode::TeamDeathmatch);
	static const TCHAR* SkyName(EBWSky Sky);
};

/** Match options picked in the menu. */
USTRUCT()
struct BREAKWATER_API FBWMatchOptions
{
	GENERATED_BODY()

	UPROPERTY() EBWMode Mode = EBWMode::FreeForAll;
	UPROPERTY() int32 BotCount = 7;			// free-for-all
	UPROPERTY() int32 TeamSize = 4;			// team games, counting you
	UPROPERTY() int32 ScoreLimit = 30;
	UPROPERTY() float TimeLimit = 600.f;
	UPROPERTY() float RespawnDelay = 3.f;
	UPROPERTY() EBWDifficulty Difficulty = EBWDifficulty::Regular;
	UPROPERTY() int32 Mission = 0;				// story only
	UPROPERTY() bool bRewards = true;			// killstreak rewards
	UPROPERTY() bool bRoof = false;				// indoors, so no airstrikes
	UPROPERTY() bool bSplit = false;			// friends on both sides, instead of all on one
	UPROPERTY() EBWSky Sky = EBWSky::Usual;
	UPROPERTY() bool bTest = false;				// the frame rate test: bots only, with nobody at the controls

	/** Two sides, in other words: true in the story as well. */
	bool IsTeamGame() const { return Mode != EBWMode::FreeForAll && Mode != EBWMode::GunGame && Mode != EBWMode::Range && Mode != EBWMode::Royale; }
	/** Everybody holds what the mode gives them. */
	bool HasFixedGun(int32 Team) const { return Mode == EBWMode::GunGame || (Mode == EBWMode::Infected && Team == BWTeam::Away); }
	/** Killstreak rewards make no sense in all of them. */
	bool HasRewards() const { return bRewards && Mode != EBWMode::Story && Mode != EBWMode::GunGame && Mode != EBWMode::Range && Mode != EBWMode::Infected && Mode != EBWMode::Search && Mode != EBWMode::Royale; }
	bool HasRides() const { return Mode != EBWMode::Infected; }
	bool IsWet() const { return Sky == EBWSky::Rain || Sky == EBWSky::Storm; }
	bool IsDark() const { return Sky == EBWSky::Night || Sky == EBWSky::Storm; }
};
