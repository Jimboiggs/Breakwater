#include "BWTypes.h"

const FBWWeaponSpec& FBWData::Weapon(EBWWeapon Weapon)
{
	static const TArray<FBWWeaponSpec> Table = []
	{
		TArray<FBWWeaponSpec> T;

		FBWWeaponSpec Carbine;
		Carbine.AssetName = TEXT("Carbine");
		Carbine.DisplayName = TEXT("BR-4 CARBINE");
		Carbine.Description = TEXT("All-rounder. Four hits to stop someone up close, easy to control.");
		T.Add(Carbine);

		FBWWeaponSpec Smg;
		Smg.AssetName = TEXT("SMG");
		Smg.DisplayName = TEXT("VK-9 SMG");
		Smg.Description = TEXT("Suppressed and quick to handle. Brutal between containers, weak across the yard.");
		Smg.bSuppressed = true;
		Smg.RoundsPerMinute = 950.f;
		Smg.MagazineSize = 32;
		Smg.ReserveAmmo = 224;
		Smg.DamageNear = 26.f;
		Smg.DamageFar = 15.f;
		Smg.RangeNear = 1100.f;
		Smg.RangeFar = 2800.f;
		Smg.HeadMultiplier = 1.4f;
		Smg.ReloadTime = 1.9f;
		Smg.ReloadEmptyTime = 2.4f;
		Smg.AimTime = 0.18f;
		Smg.SprintToFireTime = 0.13f;
		Smg.AimFOV = 62.f;
		Smg.HipSpread = 1.9f;
		Smg.MoveSpread = 0.9f;
		Smg.SpreadPerShot = 0.22f;
		Smg.RecoilPitch = 0.33f;
		Smg.RecoilYaw = 0.24f;
		Smg.KickBack = 1.6f;
		Smg.MoveSpeedScale = 1.06f;
		Smg.NoiseRadius = 1900.f;
		Smg.BotRange = 700.f;
		T.Add(Smg);

		FBWWeaponSpec Dmr;
		Dmr.AssetName = TEXT("DMR");
		Dmr.DisplayName = TEXT("M-20 MARKSMAN");
		Dmr.Description = TEXT("Scoped, one round per pull. Two hits, or one to the head.");
		Dmr.bAutomatic = false;
		Dmr.bScoped = true;
		Dmr.RoundsPerMinute = 330.f;
		Dmr.MagazineSize = 15;
		Dmr.ReserveAmmo = 90;
		Dmr.DamageNear = 62.f;
		Dmr.DamageFar = 55.f;
		Dmr.RangeNear = 3500.f;
		Dmr.RangeFar = 7000.f;
		Dmr.HeadMultiplier = 1.9f;
		Dmr.ReloadTime = 2.3f;
		Dmr.ReloadEmptyTime = 2.8f;
		Dmr.AimTime = 0.32f;
		Dmr.SprintToFireTime = 0.26f;
		Dmr.AimFOV = 24.f;
		Dmr.AimViewmodelFOV = 50.f;
		Dmr.HipSpread = 3.6f;
		Dmr.AimSpread = 0.0f;
		Dmr.SpreadPerShot = 0.9f;
		Dmr.RecoilPitch = 0.95f;
		Dmr.RecoilYaw = 0.28f;
		Dmr.KickBack = 3.6f;
		Dmr.MoveSpeedScale = 0.95f;
		Dmr.HipOffset = FVector(9.f, 7.f, -5.8f);
		Dmr.BotRange = 2600.f;
		Dmr.BotShare = 0.7f;
		T.Add(Dmr);

		FBWWeaponSpec Rifle;
		Rifle.AssetName = TEXT("Rifle");
		Rifle.DisplayName = TEXT("KR-76 RIFLE");
		Rifle.Description = TEXT("Heavy rounds and a heavy kick. Three hits, if you can hold it down.");
		Rifle.RoundsPerMinute = 600.f;
		Rifle.DamageNear = 36.f;
		Rifle.DamageFar = 29.f;
		Rifle.RangeNear = 2600.f;
		Rifle.RangeFar = 5200.f;
		Rifle.HeadMultiplier = 1.55f;
		Rifle.ReloadTime = 2.35f;
		Rifle.ReloadEmptyTime = 2.95f;
		Rifle.AimTime = 0.27f;
		Rifle.SprintToFireTime = 0.22f;
		Rifle.HipSpread = 3.0f;
		Rifle.SpreadPerShot = 0.48f;
		Rifle.RecoilPitch = 0.62f;
		Rifle.RecoilYaw = 0.36f;
		Rifle.KickBack = 3.0f;
		Rifle.MoveSpeedScale = 0.97f;
		T.Add(Rifle);

		FBWWeaponSpec Lmg;
		Lmg.AssetName = TEXT("LMG");
		Lmg.DisplayName = TEXT("HX-60 MACHINE GUN");
		Lmg.Description = TEXT("A hundred rounds before you have to think about it. Slow to move, slow to aim, slow to reload.");
		Lmg.RoundsPerMinute = 700.f;
		Lmg.MagazineSize = 100;
		Lmg.ReserveAmmo = 200;
		Lmg.DamageNear = 32.f;
		Lmg.DamageFar = 27.f;
		Lmg.RangeNear = 3200.f;
		Lmg.RangeFar = 6500.f;
		Lmg.HeadMultiplier = 1.4f;
		Lmg.ReloadTime = 4.6f;
		Lmg.ReloadEmptyTime = 5.4f;
		Lmg.AimTime = 0.42f;
		Lmg.SprintToFireTime = 0.34f;
		Lmg.HipSpread = 4.2f;
		Lmg.MoveSpread = 2.4f;
		Lmg.SpreadPerShot = 0.24f;
		Lmg.RecoilPitch = 0.44f;
		Lmg.RecoilYaw = 0.30f;
		Lmg.KickBack = 2.6f;
		Lmg.MoveSpeedScale = 0.86f;
		Lmg.HipOffset = FVector(1.f, 7.4f, -6.6f);
		Lmg.BotRange = 1900.f;
		Lmg.BotShare = 0.5f;
		T.Add(Lmg);

		FBWWeaponSpec Shotgun;
		Shotgun.AssetName = TEXT("Shotgun");
		Shotgun.DisplayName = TEXT("SG-12 BREACHER");
		Shotgun.Description = TEXT("Eight pellets a shot. One hit across a room, a tickle across a street.");
		Shotgun.bAutomatic = false;
		Shotgun.RoundsPerMinute = 190.f;
		Shotgun.MagazineSize = 8;
		Shotgun.ReserveAmmo = 48;
		Shotgun.Pellets = 8;
		Shotgun.PelletSpread = 1.9f;
		Shotgun.DamageNear = 21.f;
		Shotgun.DamageFar = 5.f;
		Shotgun.RangeNear = 650.f;
		Shotgun.RangeFar = 1700.f;
		Shotgun.HeadMultiplier = 1.2f;
		Shotgun.LimbMultiplier = 0.85f;
		Shotgun.ReloadTime = 2.4f;
		Shotgun.ReloadEmptyTime = 2.9f;
		Shotgun.AimTime = 0.22f;
		Shotgun.SprintToFireTime = 0.17f;
		Shotgun.AimFOV = 66.f;
		Shotgun.HipSpread = 1.5f;
		Shotgun.MoveSpread = 0.6f;
		Shotgun.SpreadPerShot = 0.8f;
		Shotgun.RecoilPitch = 1.7f;
		Shotgun.RecoilYaw = 0.5f;
		Shotgun.KickBack = 5.2f;
		Shotgun.BotRange = 420.f;
		Shotgun.BotShare = 0.6f;
		T.Add(Shotgun);

		FBWWeaponSpec Sniper;
		Sniper.AssetName = TEXT("Sniper");
		Sniper.DisplayName = TEXT("LR-338 LONGBOW");
		Sniper.Description = TEXT("Bolt action. One hit anywhere above the belt, then a long second while you work the bolt.");
		Sniper.bAutomatic = false;
		Sniper.bScoped = true;
		Sniper.RoundsPerMinute = 46.f;
		Sniper.MagazineSize = 5;
		Sniper.ReserveAmmo = 35;
		Sniper.CycleTime = 1.15f;
		Sniper.Action = EBWAction::Bolt;
		Sniper.ActionAt = FVector(4.f, 0.f, 6.95f);
		Sniper.DamageNear = 115.f;
		Sniper.DamageFar = 105.f;
		Sniper.RangeNear = 5000.f;
		Sniper.RangeFar = 12000.f;
		Sniper.HeadMultiplier = 2.f;
		Sniper.LimbMultiplier = 0.72f;
		Sniper.ReloadTime = 2.7f;
		Sniper.ReloadEmptyTime = 3.5f;
		Sniper.AimTime = 0.44f;
		Sniper.SprintToFireTime = 0.36f;
		Sniper.AimFOV = 14.f;
		Sniper.AimViewmodelFOV = 50.f;
		Sniper.HipSpread = 5.5f;
		Sniper.AimSpread = 0.f;
		Sniper.SpreadPerShot = 1.5f;
		Sniper.RecoilPitch = 2.4f;
		Sniper.RecoilYaw = 0.5f;
		Sniper.KickBack = 6.f;
		Sniper.MoveSpeedScale = 0.9f;
		Sniper.HipOffset = FVector(9.f, 7.f, -6.2f);
		Sniper.NoiseRadius = 7500.f;
		Sniper.BotRange = 3600.f;
		Sniper.BotShare = 0.35f;
		T.Add(Sniper);

		FBWWeaponSpec Pistol;
		Pistol.AssetName = TEXT("Pistol");
		Pistol.DisplayName = TEXT("P-17 SIDEARM");
		Pistol.Description = TEXT("Quick to draw and light on your feet. For when the other gun runs dry.");
		Pistol.bAutomatic = false;
		Pistol.RoundsPerMinute = 420.f;
		Pistol.MagazineSize = 17;
		Pistol.ReserveAmmo = 85;
		Pistol.Action = EBWAction::Slide;
		Pistol.ActionAt = FVector(-3.f, 0.f, 3.1f);
		Pistol.DamageNear = 34.f;
		Pistol.DamageFar = 19.f;
		Pistol.RangeNear = 1000.f;
		Pistol.RangeFar = 2600.f;
		Pistol.HeadMultiplier = 1.6f;
		Pistol.ReloadTime = 1.45f;
		Pistol.ReloadEmptyTime = 1.75f;
		Pistol.AimTime = 0.13f;
		Pistol.SprintToFireTime = 0.1f;
		Pistol.AimFOV = 68.f;
		Pistol.AimViewmodelFOV = 56.f;
		Pistol.HipSpread = 1.8f;
		Pistol.MoveSpread = 0.8f;
		Pistol.SpreadPerShot = 0.55f;
		Pistol.RecoilPitch = 0.75f;
		Pistol.RecoilYaw = 0.3f;
		Pistol.KickBack = 2.4f;
		Pistol.MoveSpeedScale = 1.08f;
		Pistol.HipOffset = FVector(-4.f, 5.2f, -5.f);
		Pistol.NoiseRadius = 4000.f;
		Pistol.BotRange = 900.f;
		Pistol.BotShare = 0.12f;
		T.Add(Pistol);
		return T;
	}();
	return Table[FMath::Clamp<int32>((int32)Weapon, 0, Table.Num() - 1)];
}

const FBWBotSkill& FBWData::Skill(EBWDifficulty Difficulty)
{
	static const FBWBotSkill Table[] = {
		//  name            react  error settle floor turn   damage view    push
		{ TEXT("RECRUIT"),  0.65f, 7.5f, 1.60f, 1.70f, 190.f, 0.45f, 4500.f, 0.35f },
		{ TEXT("REGULAR"),  0.42f, 5.0f, 1.05f, 1.05f, 280.f, 0.65f, 5500.f, 0.50f },
		{ TEXT("HARDENED"), 0.28f, 3.4f, 0.70f, 0.65f, 380.f, 0.85f, 6500.f, 0.62f },
		{ TEXT("VETERAN"),  0.18f, 2.2f, 0.45f, 0.38f, 520.f, 1.00f, 8000.f, 0.75f },
	};
	return Table[FMath::Clamp<int32>((int32)Difficulty, 0, UE_ARRAY_COUNT(Table) - 1)];
}

const FBWModeInfo& FBWData::Mode(EBWMode Mode)
{
	static const FBWModeInfo Table[] = {
		{ TEXT("FREE-FOR-ALL"), TEXT("Everyone is an enemy. Most eliminations wins.") },
		{ TEXT("TEAM DEATHMATCH"), TEXT("Two sides, one shared score. You can't hurt your own team.") },
		{ TEXT("STORY"), TEXT("Eight missions with the Wardens, each on a different map.") },
		{ TEXT("DOMINATION"), TEXT("Take A, B and C by standing at them. Every point you hold earns for your side.") },
		{ TEXT("GUN GAME"), TEXT("A new gun after every elimination. First through all of them wins.") },
		{ TEXT("FIRING RANGE"), TEXT("Every gun, targets out to 100 metres, and nobody shooting back.") },
	};
	return Table[FMath::Clamp<int32>((int32)Mode, 0, UE_ARRAY_COUNT(Table) - 1)];
}

EBWMode FBWData::NextMode(EBWMode From, int32 Way)
{
	static const EBWMode Order[] = { EBWMode::FreeForAll, EBWMode::TeamDeathmatch, EBWMode::Domination, EBWMode::GunGame, EBWMode::Story, EBWMode::Range };
	constexpr int32 Count = UE_ARRAY_COUNT(Order);
	static_assert(Count == (int32)EBWMode::Count, "every mode has a place in the menu");
	int32 At = 0;
	for (int32 i = 0; i < Count; ++i) { At = Order[i] == From ? i : At; }
	return Order[(At + Way + Count) % Count];
}

const FBWRewardSpec& FBWData::Reward(EBWReward Reward)
{
	static const FBWRewardSpec Table[] = {
		{ TEXT("UAV"), TEXT("UAV"), TEXT("Every enemy on your map for 25 seconds"), 3 },
		{ TEXT("AIRSTRIKE"), TEXT("STRIKE"), TEXT("Six bombs in a line. Pick the place on the map"), 5 },
		{ TEXT("HUNTER DRONES"), TEXT("DRONES"), TEXT("Three drones that find people by themselves"), 7 },
	};
	static_assert(UE_ARRAY_COUNT(Table) == (int32)EBWReward::Count, "one row for each reward");
	return Table[FMath::Clamp<int32>((int32)Reward, 0, UE_ARRAY_COUNT(Table) - 1)];
}

const TArray<EBWWeapon>& FBWData::Ladder()
{
	static const TArray<EBWWeapon> Order = { EBWWeapon::SMG, EBWWeapon::Carbine, EBWWeapon::Shotgun, EBWWeapon::Rifle, EBWWeapon::LMG, EBWWeapon::Marksman, EBWWeapon::Sniper, EBWWeapon::Pistol };
	return Order;
}

const FBWGearSpec& FBWData::Gear(EBWGear Gear)
{
	static const TArray<FBWGearSpec> Table = []
	{
		TArray<FBWGearSpec> T;
		T.SetNum((int32)EBWGear::Count);
		auto Row = [&T](EBWGear Which, const TCHAR* Asset, const TCHAR* Name, const TCHAR* About, EBWGearStyle Style, int32 Slot) -> FBWGearSpec&
		{
			FBWGearSpec& G = T[(int32)Which];
			G.AssetName = Asset;
			G.DisplayName = Name;
			G.Description = About;
			G.Style = Style;
			G.Slot = Slot;
			return G;
		};
		FBWGearSpec& Frag = Row(EBWGear::Frag, TEXT("Grenade"), TEXT("FRAG GRENADE"), TEXT("Four second fuse. Hold it to cook it, but not for too long."), EBWGearStyle::Timed, BWSlot::Lethal);
		Frag.bCook = true;
		Frag.BotShare = 1.f;
		FBWGearSpec& Semtex = Row(EBWGear::Semtex, TEXT("Semtex"), TEXT("SEMTEX"), TEXT("Sticks to walls, vehicles and people, then goes off."), EBWGearStyle::Sticky, BWSlot::Lethal);
		Semtex.Fuse = 2.1f;
		Semtex.BotShare = 0.8f;
		FBWGearSpec& Molotov = Row(EBWGear::Molotov, TEXT("Molotov"), TEXT("MOLOTOV"), TEXT("Breaks on impact and burns for seven seconds. Good for doorways and stairs."), EBWGearStyle::Shatter, BWSlot::Lethal);
		Molotov.Fuse = 12.f;
		Molotov.Carried = 1;
		Molotov.ThrowSpeed = 1450.f;
		Molotov.BotShare = 0.6f;
		FBWGearSpec& Mine = Row(EBWGear::Mine, TEXT("Mine"), TEXT("PROXIMITY MINE"), TEXT("Drop it where they will walk. It waits for them. You can have two out at once."), EBWGearStyle::Planted, BWSlot::Lethal);
		Mine.ThrowSpeed = 430.f;
		Mine.Lift = 60.f;
		Mine.BotShare = 0.5f;
		FBWGearSpec& Flash = Row(EBWGear::Flash, TEXT("Flash"), TEXT("FLASH GRENADE"), TEXT("Blinds anyone looking towards it. That includes you."), EBWGearStyle::Timed, BWSlot::Tactical);
		Flash.Fuse = 1.5f;
		Flash.BotShare = 0.9f;
		FBWGearSpec& Stun = Row(EBWGear::Stun, TEXT("Stun"), TEXT("STUN GRENADE"), TEXT("Slows down everyone near it, feet and hands both."), EBWGearStyle::Timed, BWSlot::Tactical);
		Stun.Fuse = 1.5f;
		Stun.BotShare = 0.8f;
		FBWGearSpec& Stim = Row(EBWGear::Stim, TEXT("Stim"), TEXT("STIM"), TEXT("Heals you at once and quickens your step for five seconds."), EBWGearStyle::Self, BWSlot::Tactical);
		Stim.BotShare = 1.f;
		FBWGearSpec& Smoke = Row(EBWGear::Smoke, TEXT("Smoke"), TEXT("SMOKE GRENADE"), TEXT("Fifteen seconds of thick smoke. Nobody can see through it, bots included."), EBWGearStyle::Timed, BWSlot::Tactical);
		Smoke.Fuse = 1.3f;
		Smoke.BotShare = 0.5f;
		return T;
	}();
	return Table[FMath::Clamp((int32)Gear, 0, Table.Num() - 1)];
}

EBWGear FBWData::NextGear(EBWGear From, int32 Way)
{
	const int32 Count = (int32)EBWGear::Count;
	const int32 Slot = Gear(From).Slot;
	int32 At = (int32)From;
	do { At = (At + (Way < 0 ? -1 : 1) + Count) % Count; } while (Gear((EBWGear)At).Slot != Slot);
	return (EBWGear)At;
}

EBWGear FBWData::RandomGear(int32 Slot)
{
	float Total = 0.f;
	for (int32 i = 0; i < (int32)EBWGear::Count; ++i) { Total += Gear((EBWGear)i).Slot == Slot ? Gear((EBWGear)i).BotShare : 0.f; }
	float Roll = FMath::FRand() * Total;
	EBWGear Last = Slot == BWSlot::Lethal ? EBWGear::Frag : EBWGear::Flash;
	for (int32 i = 0; i < (int32)EBWGear::Count; ++i)
	{
		if (Gear((EBWGear)i).Slot != Slot) { continue; }
		Last = (EBWGear)i;
		Roll -= Gear(Last).BotShare;
		if (Roll <= 0.f) { break; }
	}
	return Last;
}

const TArray<FBWMapInfo>& FBWData::Maps()
{
	static const TArray<FBWMapInfo> Table = {
		{ TEXT("Breakwater"), TEXT("TERMINAL 4"), TEXT("Container yard on the docks. Tight lanes, hard corners and long sight lines down the middle.") },
		{ TEXT("Saltwell"), TEXT("SALTWELL"), TEXT("Small desert town. Open streets, houses to clear, and quad bikes to ride.") },
		{ TEXT("Fennick"), TEXT("UPPER FENNICK"), TEXT("Cotswold village. Honey stone, low walls and a stream. Quad bikes by the pub.") },
		{ TEXT("Airfield"), TEXT("HALDEN FIELD"), TEXT("Regional airport. Airliners, a runway and a lot of fuel. Mind the tankers.") },
		{ TEXT("Callow"), TEXT("CALLOW STREET"), TEXT("London terrace at night. Three floors, narrow stairs and a wet street. Close and loud.") },
		{ TEXT("Hazel"), TEXT("HAZEL AVENUE"), TEXT("Suburb on moving day. Six homes to clear, parked cars and removal trucks in the road.") },
		{ TEXT("Aldermoor"), TEXT("ALDERMOOR STADIUM"), TEXT("Football ground the evening before a concert. Three stands, a stage, and changing rooms below.") },
		{ TEXT("Corvane"), TEXT("THE CORVANE"), TEXT("Motor yacht at sunset. Four decks, open stairs and nowhere to run. Mind the edge.") },
		{ TEXT("Skerry"), TEXT("SKERRY DOCKYARD"), TEXT("Ship repair yard under a grey sky. Fight round, under and through a ship in dry dock.") },
		{ TEXT("Longacre"), TEXT("LONGACRE DEPOT"), TEXT("Distribution warehouse. Long racking aisles, a sorting line, a mezzanine and trailers on the docks."), false, true },
		{ TEXT("Sable"), TEXT("SABLE POINT"), TEXT("Two-storey penthouse at dusk, forty floors up. Glass walls, a pool terrace and a helipad.") },
		{ TEXT("Meridian"), TEXT("THE MERIDIAN"), TEXT("Eight double-deck coaches at full speed. Two decks, two open terraces and the roof. Mind the edge."), false, true },
		{ TEXT("Privolye"), TEXT("PRIVOLYE"), TEXT("A whole city, abandoned for forty years. More bots than usual, and quads, 4x4s and trucks to drive."), true },
		{ TEXT("Vanterre"), TEXT("THE SHOWROOM"), TEXT("Car showroom at dusk. A glass hall under a gallery, a workshop with cars on lifts, and a forecourt that burns.") },
		{ TEXT("Ashgrove"), TEXT("ASHGROVE WORKS"), TEXT("Car factory on a working day. Presses, robots, an assembly line and a catwalk over all of it."), false, true },
		{ TEXT("Range"), TEXT("FIRING RANGE"), TEXT("Lanes out to 100 metres, a house to clear and walls to climb. Take any gun and set your sensitivity."), false, false, true },
	};
	return Table;
}

const FBWMapInfo& FBWData::Map(int32 Index)
{
	return Maps()[FMath::Clamp(Index, 0, Maps().Num() - 1)];
}

const TCHAR* FBWData::TeamName(int32 Team)
{
	return Team == BWTeam::Home ? TEXT("WARDENS") : Team == BWTeam::Away ? TEXT("RAIDERS") : TEXT("");
}

const TArray<FString>& FBWData::Callsigns()
{
	static const TArray<FString> Names = {
		TEXT("Halyard"), TEXT("Bulkhead"), TEXT("Kestrel"), TEXT("Ferrous"), TEXT("Sable"), TEXT("Longshore"),
		TEXT("Mistral"), TEXT("Ratchet"), TEXT("Stevedore"), TEXT("Cinder"), TEXT("Bollard"), TEXT("Tarpaulin"),
		TEXT("Gantry"), TEXT("Ironside"), TEXT("Lookout"), TEXT("Slipway"),
		TEXT("Capstan"), TEXT("Windlass"), TEXT("Marline"), TEXT("Tinder"), TEXT("Copper"), TEXT("Lantern"),
		TEXT("Fulmar"), TEXT("Rivet"), TEXT("Trestle"), TEXT("Quarry")
	};
	return Names;
}
