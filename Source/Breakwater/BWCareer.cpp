#include "BWCareer.h"
#include "Breakwater.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/StrongObjectPtr.h"

static const TCHAR* const CareerSlot = TEXT("Career");

static TStrongObjectPtr<UBWCareer>& TheCareer()
{
	static TStrongObjectPtr<UBWCareer> Only;
	return Only;
}

UBWCareer& UBWCareer::Get()
{
	TStrongObjectPtr<UBWCareer>& Only = TheCareer();
	if (!Only.IsValid())
	{
		if (UGameplayStatics::DoesSaveGameExist(CareerSlot, 0)) { Only.Reset(Cast<UBWCareer>(UGameplayStatics::LoadGameFromSlot(CareerSlot, 0))); }
		if (!Only.IsValid()) { Only.Reset(NewObject<UBWCareer>()); }
	}
	return *Only;
}

void UBWCareer::Save()
{
	if (!bChanged) { return; }
	bChanged = false;
	if (!UGameplayStatics::SaveGameToSlot(this, CareerSlot, 0)) { UE_LOG(LogBreakwater, Warning, TEXT("Your career numbers could not be saved.")); }
}

void UBWCareer::Forget()
{
	Kills = Deaths = Headshots = BestStreak = Matches = Wins = Captures = BestWave = MeleeKills = VehicleKills = ExplosiveKills = RewardKills = 0;
	SecondsPlayed = 0.f;
	Maps.Reset();
	Guns.Reset();
	bChanged = true;
	Save();
}

FBWCareerRow& UBWCareer::RowFor(TArray<FBWCareerRow>& Rows, FName Name)
{
	if (FBWCareerRow* Found = Rows.FindByPredicate([Name](const FBWCareerRow& R) { return R.Name == Name; })) { return *Found; }
	FBWCareerRow& New = Rows.AddDefaulted_GetRef();
	New.Name = Name;
	return New;
}

void UBWCareer::AddKill(FName Map, EBWWeapon Weapon, EBWCause Cause, bool bHeadshot, int32 Streak)
{
	bChanged = true;
	++Kills;
	Headshots += bHeadshot ? 1 : 0;
	BestStreak = FMath::Max(BestStreak, Streak);
	FBWCareerRow& Here = RowFor(Maps, Map);
	++Here.Kills;
	Here.Headshots += bHeadshot ? 1 : 0;
	switch (Cause)
	{
	case EBWCause::Rocket:		// has a row of its own, like the guns
	case EBWCause::Bullet:
	{
		FBWCareerRow& Gun = RowFor(Guns, FBWData::Weapon(Cause == EBWCause::Rocket ? EBWWeapon::Launcher : Weapon).AssetName);		// they may have swapped guns while it flew
		++Gun.Kills;
		Gun.Headshots += bHeadshot ? 1 : 0;
		break;
	}
	case EBWCause::Knife:
	case EBWCause::Melee: ++MeleeKills; break;
	case EBWCause::Quad: ++VehicleKills; break;
	case EBWCause::Airstrike:
	case EBWCause::Drone: ++RewardKills; break;
	case EBWCause::Fall: break;
	default: ++ExplosiveKills; break;
	}
}

void UBWCareer::AddDeath(FName Map)
{
	bChanged = true;
	++Deaths;
	++RowFor(Maps, Map).Deaths;
}

void UBWCareer::AddMatch(FName Map, int32 Result)
{
	bChanged = true;
	++Matches;
	FBWCareerRow& Here = RowFor(Maps, Map);
	++Here.Matches;
	if (Result > 0)
	{
		++Wins;
		++Here.Wins;
	}
}
