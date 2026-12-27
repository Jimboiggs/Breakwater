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
		T.Add(Smg);

		FBWWeaponSpec Dmr;
		Dmr.AssetName = TEXT("DMR");
		Dmr.DisplayName = TEXT("M-20 MARKSMAN");
		Dmr.Description = TEXT("Scoped and single-shot. Two hits, or one to the head.");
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
		T.Add(Dmr);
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
	};
	return Table[FMath::Clamp<int32>((int32)Mode, 0, UE_ARRAY_COUNT(Table) - 1)];
}

const TArray<FBWMapInfo>& FBWData::Maps()
{
	static const TArray<FBWMapInfo> Table = {
		{ TEXT("Breakwater"), TEXT("TERMINAL 4"), TEXT("Container yard on the docks. Tight lanes, hard corners and long sight lines down the middle.") },
		{ TEXT("Saltwell"), TEXT("SALTWELL"), TEXT("Small desert town. Open streets, houses to clear, and quad bikes to ride.") },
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
		TEXT("Gantry"), TEXT("Ironside"), TEXT("Lookout"), TEXT("Slipway")
	};
	return Names;
}
