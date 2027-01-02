#include "BWAssets.h"
#include "Animation/AnimSequence.h"
#include "BWQuad.h"
#include "Breakwater.h"
#include "Engine/GameInstance.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundWave.h"

template <typename T>
T* UBWAssets::Load(const FString& Path)
{
	T* Asset = LoadObject<T>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Asset)
	{
		++Missing;
		UE_LOG(LogBreakwater, Warning, TEXT("Missing content: %s"), *Path);
	}
	return Asset;
}

static FString AssetPath(const TCHAR* Folder, const FString& Name)
{
	return FString::Printf(TEXT("/Game/%s/%s.%s"), Folder, *Name, *Name);
}

void UBWAssets::LoadSet(TArray<TObjectPtr<USoundWave>>& Out, const TCHAR* Prefix, int32 Count)
{
	for (int32 i = 1; i <= Count; ++i)
	{
		if (USoundWave* Wave = Load<USoundWave>(AssetPath(TEXT("Audio"), FString::Printf(TEXT("%s_%02d"), Prefix, i)))) { Out.Add(Wave); }
	}
}

void UBWAssets::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	for (int32 i = 0; i < (int32)EBWWeapon::Count; ++i)
	{
		const FString Name = FBWData::Weapon((EBWWeapon)i).AssetName;
		const bool bGun = !FBWData::Weapon((EBWWeapon)i).bBlade;		// a knife has nothing to load and nothing to look through
		FBWWeaponAssets& W = Weapons.AddDefaulted_GetRef();
		W.Body = Load<UStaticMesh>(AssetPath(TEXT("Weapons"), TEXT("SM_") + Name));
		if (bGun)
		{
			W.Magazine = Load<UStaticMesh>(AssetPath(TEXT("Weapons"), TEXT("SM_") + Name + TEXT("Mag")));
			W.Lens = Load<UStaticMesh>(AssetPath(TEXT("Weapons"), TEXT("SM_") + Name + TEXT("Lens")));
			W.ArmsReload = Load<UAnimSequence>(AssetPath(TEXT("Animation"), TEXT("A_FP_") + Name + TEXT("_Reload")));
			W.ArmsReloadEmpty = Load<UAnimSequence>(AssetPath(TEXT("Animation"), TEXT("A_FP_") + Name + TEXT("_ReloadEmpty")));
			W.Reload = Load<UAnimSequence>(AssetPath(TEXT("Animation"), TEXT("A_TP_") + Name + TEXT("_Reload")));
			LoadSet(W.Fire, *(TEXT("S_Fire_") + Name), 3);
			W.FireDistant = Load<USoundWave>(AssetPath(TEXT("Audio"), TEXT("S_FireFar_") + Name));
		}
		W.ArmsIdle = Load<UAnimSequence>(AssetPath(TEXT("Animation"), TEXT("A_FP_") + Name + TEXT("_Idle")));
		W.ArmsThrow = Load<UAnimSequence>(AssetPath(TEXT("Animation"), TEXT("A_FP_") + Name + TEXT("_Throw")));
		W.Throw = Load<UAnimSequence>(AssetPath(TEXT("Animation"), TEXT("A_TP_") + Name + TEXT("_Throw")));
		if (FBWData::Weapon((EBWWeapon)i).Action != EBWAction::None) { W.Action = Load<UStaticMesh>(AssetPath(TEXT("Weapons"), TEXT("SM_") + Name + TEXT("Slide"))); }
		if (FBWData::Weapon((EBWWeapon)i).CycleTime > 0.f) { W.ArmsCycle = Load<UAnimSequence>(AssetPath(TEXT("Animation"), TEXT("A_FP_") + Name + TEXT("_Cycle"))); }
		W.Idle = Load<UAnimSequence>(AssetPath(TEXT("Animation"), TEXT("A_TP_") + Name + TEXT("_Idle")));
		W.Walk = Load<UAnimSequence>(AssetPath(TEXT("Animation"), TEXT("A_TP_") + Name + TEXT("_Walk")));
		W.Run = Load<UAnimSequence>(AssetPath(TEXT("Animation"), TEXT("A_TP_") + Name + TEXT("_Run")));
		W.Sprint = Load<UAnimSequence>(AssetPath(TEXT("Animation"), TEXT("A_TP_") + Name + TEXT("_Sprint")));
		W.Crouch = Load<UAnimSequence>(AssetPath(TEXT("Animation"), TEXT("A_TP_") + Name + TEXT("_Crouch")));
		if (W.Body)
		{
			if (const UStaticMeshSocket* Socket = W.Body->FindSocket(TEXT("Muzzle"))) { W.Muzzle = Socket->RelativeLocation; }
			if (const UStaticMeshSocket* Socket = W.Body->FindSocket(TEXT("Eject"))) { W.Eject = Socket->RelativeLocation; }
		}
	}

	for (const TCHAR* Name : { TEXT("SK_SoldierA"), TEXT("SK_SoldierB"), TEXT("SK_SoldierC") })
	{
		if (USkeletalMesh* Mesh = Load<USkeletalMesh>(AssetPath(TEXT("Characters"), Name))) { Soldiers.Add(Mesh); }
	}
	Arms = Load<USkeletalMesh>(AssetPath(TEXT("Characters"), TEXT("SK_Arms")));

	LoadSet(Footsteps, TEXT("S_Step"), 6);
	LoadSet(ImpactMetal, TEXT("S_HitMetal"), 4);
	LoadSet(ImpactConcrete, TEXT("S_HitConcrete"), 4);
	LoadSet(ImpactFlesh, TEXT("S_HitFlesh"), 3);
	LoadSet(Whiz, TEXT("S_Whiz"), 3);

	auto Sound = [this](const TCHAR* Name) { return Load<USoundWave>(AssetPath(TEXT("Audio"), Name)); };
	MagOut = Sound(TEXT("S_MagOut"));
	MagIn = Sound(TEXT("S_MagIn"));
	BoltCatch = Sound(TEXT("S_Bolt"));
	DryFire = Sound(TEXT("S_DryFire"));
	AimIn = Sound(TEXT("S_AimIn"));
	HitMarker = Sound(TEXT("S_HitMarker"));
	KillMarker = Sound(TEXT("S_KillMarker"));
	Hurt = Sound(TEXT("S_Hurt"));
	Land = Sound(TEXT("S_Land"));
	Slide = Sound(TEXT("S_Slide"));
	MenuMove = Sound(TEXT("S_MenuMove"));
	MenuSelect = Sound(TEXT("S_MenuSelect"));
	CountdownBeep = Sound(TEXT("S_Beep"));
	MatchEnd = Sound(TEXT("S_MatchEnd"));

	for (int32 Kind = 0; Kind < (int32)EBWRide::Count; ++Kind)
	{
		const FBWRideSpec& Spec = ABWQuad::SpecOf((EBWRide)Kind);
		const FString Name = Spec.Model;
		FBWRideAssets& R = Rides.AddDefaulted_GetRef();
		R.Body = Load<UStaticMesh>(AssetPath(TEXT("Vehicles"), TEXT("SM_") + Name + TEXT("Body")));
		R.Bars = Load<UStaticMesh>(AssetPath(TEXT("Vehicles"), TEXT("SM_") + Name + TEXT("Bars")));
		R.WheelFront = Load<UStaticMesh>(AssetPath(TEXT("Vehicles"), TEXT("SM_") + Name + TEXT("WheelF")));
		R.WheelBack = Load<UStaticMesh>(AssetPath(TEXT("Vehicles"), TEXT("SM_") + Name + TEXT("WheelR")));
		R.Pose = Load<UAnimSequence>(AssetPath(TEXT("Animation"), Spec.bAstride ? TEXT("A_TP_Ride") : TEXT("A_TP_Drive")));
		for (int32 i = 0; i < Spec.Paints; ++i)
		{
			if (UMaterialInterface* Paint = Load<UMaterialInterface>(AssetPath(TEXT("Materials"), FString::Printf(TEXT("MI_%sPaint_%d"), *Name, i)))) { R.Paints.Add(Paint); }
		}
	}
	QuadEngine = Sound(TEXT("S_QuadEngine"));
	QuadSkid = Sound(TEXT("S_QuadSkid"));
	QuadStart = Sound(TEXT("S_QuadStart"));
	QuadHit = Sound(TEXT("S_QuadHit"));

	for (int32 i = 0; i < (int32)EBWGear::Count; ++i) { Gear.Add(Load<UStaticMesh>(AssetPath(TEXT("Weapons"), FString(TEXT("SM_")) + FBWData::Gear((EBWGear)i).AssetName))); }
	FlashBang = Sound(TEXT("S_FlashBang"));
	StunBang = Sound(TEXT("S_StunBang"));
	Ringing = Sound(TEXT("S_Ringing"));
	MolotovBreak = Sound(TEXT("S_MolotovBreak"));
	SemtexStick = Sound(TEXT("S_SemtexStick"));
	ChargeBeep = Sound(TEXT("S_Beep_Charge"));
	MineArm = Sound(TEXT("S_MineArm"));
	MineTrip = Sound(TEXT("S_MineTrip"));
	Stim = Sound(TEXT("S_Stim"));
	SmokePop = Sound(TEXT("S_SmokePop"));
	Swing = Sound(TEXT("S_Swing"));
	LoadSet(Thud, TEXT("S_Thud"), 2);
	JetPass = Sound(TEXT("S_JetPass"));
	DroneLoop = Sound(TEXT("S_DroneLoop"));
	UavPing = Sound(TEXT("S_UavPing"));
	Earned = Sound(TEXT("S_Earned"));
	PointTaken = Sound(TEXT("S_PointTaken"));
	PointLost = Sound(TEXT("S_PointLost"));
	TargetRing = Sound(TEXT("S_TargetRing"));
	FlagPole = Load<UStaticMesh>(AssetPath(TEXT("Weapons"), TEXT("SM_FlagPole")));
	FlagCloth = Load<UStaticMesh>(AssetPath(TEXT("Weapons"), TEXT("SM_FlagCloth")));
	for (const TCHAR* Name : { TEXT("MI_FlagNobody"), TEXT("MI_FlagHome"), TEXT("MI_FlagAway") }) { FlagPaints.Add(Load<UMaterialInterface>(AssetPath(TEXT("Materials"), Name))); }
	Bomb = Load<UStaticMesh>(AssetPath(TEXT("Weapons"), TEXT("SM_Bomb")));
	DropPlane = Load<UStaticMesh>(AssetPath(TEXT("Weapons"), TEXT("SM_DropPlane")));
	Canopy = Load<UStaticMesh>(AssetPath(TEXT("Weapons"), TEXT("SM_Canopy")));
	RingWall = Load<UStaticMesh>(AssetPath(TEXT("Weapons"), TEXT("SM_RingWall")));
	LootAmmo = Load<UStaticMesh>(AssetPath(TEXT("Weapons"), TEXT("SM_LootAmmo")));
	LootPlate = Load<UStaticMesh>(AssetPath(TEXT("Weapons"), TEXT("SM_LootPlate")));
	LootRing = Load<UStaticMesh>(AssetPath(TEXT("Weapons"), TEXT("SM_LootRing")));
	for (const TCHAR* Name : { TEXT("MI_LootGun"), TEXT("MI_LootArmour"), TEXT("MI_LootRest") }) { LootLooks.Add(Load<UMaterialInterface>(AssetPath(TEXT("Materials"), Name))); }
	PlaneLoop = Sound(TEXT("S_PlaneLoop"));
	WindLoop = Sound(TEXT("S_WindLoop"));
	ChuteOpen = Sound(TEXT("S_ChuteOpen"));
	PickUp = Sound(TEXT("S_PickUp"));
	PlateOn = Sound(TEXT("S_PlateOn"));
	Rocket = Load<UStaticMesh>(AssetPath(TEXT("Weapons"), TEXT("SM_Rocket")));
	RocketLoop = Sound(TEXT("S_RocketLoop"));
	KnifeStick = Sound(TEXT("S_KnifeStick"));
	Ping = Sound(TEXT("S_Ping"));
	Jet = Load<UStaticMesh>(AssetPath(TEXT("Weapons"), TEXT("SM_Jet")));
	Drone = Load<UStaticMesh>(AssetPath(TEXT("Weapons"), TEXT("SM_Drone")));
	for (const TCHAR* Name : { TEXT("SM_TargetPlate"), TEXT("SM_TargetStand") }) { Targets.Add(Load<UStaticMesh>(AssetPath(TEXT("Weapons"), Name))); }
	LoadSet(Splashes, TEXT("S_Splash"), 2);
	LoadSet(Radio, TEXT("S_Radio"), 3);
	LoadSet(Explosions, TEXT("S_Explosion"), 3);
	LoadSet(GrenadeBounce, TEXT("S_GrenadeBounce"), 3);
	ExplosionFar = Sound(TEXT("S_ExplosionFar"));
	GrenadePin = Sound(TEXT("S_GrenadePin"));
	GrenadeThrow = Sound(TEXT("S_GrenadeThrow"));
	FireLoop = Sound(TEXT("S_FireLoop"));
	BoltBack = Sound(TEXT("S_BoltBack"));
	BoltForward = Sound(TEXT("S_BoltForward"));
	BurntMaterial = Load<UMaterialInterface>(AssetPath(TEXT("Materials"), TEXT("MI_Burnt")));

	FxQuad = Load<UStaticMesh>(AssetPath(TEXT("Effects"), TEXT("SM_FxQuad")));
	FxTracer = Load<UStaticMesh>(AssetPath(TEXT("Effects"), TEXT("SM_FxTracer")));
	FxCasing = Load<UStaticMesh>(AssetPath(TEXT("Effects"), TEXT("SM_Casing")));
	FxChunk = Load<UStaticMesh>(AssetPath(TEXT("Effects"), TEXT("SM_FxChunk")));
	BoomMaterial = Load<UMaterialInterface>(AssetPath(TEXT("Materials"), TEXT("MI_FxBoom")));
	FlameMaterial = Load<UMaterialInterface>(AssetPath(TEXT("Materials"), TEXT("MI_FxFire")));
	ScorchMaterial = Load<UMaterialInterface>(AssetPath(TEXT("Materials"), TEXT("M_Scorch")));
	FlashMaterial = Load<UMaterialInterface>(AssetPath(TEXT("Materials"), TEXT("M_FxFlash")));
	SmokeMaterial = Load<UMaterialInterface>(AssetPath(TEXT("Materials"), TEXT("M_FxSmoke")));
	TracerMaterial = Load<UMaterialInterface>(AssetPath(TEXT("Materials"), TEXT("M_FxTracer")));
	BulletHoleMaterial = Load<UMaterialInterface>(AssetPath(TEXT("Materials"), TEXT("M_BulletHole")));

	auto MakeFalloff = [this](float Inner, float Distance)
	{
		USoundAttenuation* A = NewObject<USoundAttenuation>(this);
		A->Attenuation.bAttenuate = true;
		A->Attenuation.bSpatialize = true;
		A->Attenuation.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
		A->Attenuation.dBAttenuationAtMax = -48.f;
		A->Attenuation.AttenuationShapeExtents = FVector(Inner);
		A->Attenuation.FalloffDistance = Distance;
		A->Attenuation.bAttenuateWithLPF = true;
		A->Attenuation.LPFRadiusMin = Inner * 3.f;
		A->Attenuation.LPFRadiusMax = Distance;
		A->Attenuation.LPFFrequencyAtMax = 2500.f;
		return A;
	};
	NearFalloff = MakeFalloff(200.f, 2600.f);
	GunFalloff = MakeFalloff(600.f, 12000.f);
	VehicleFalloff = MakeFalloff(450.f, 6500.f);

	if (Missing > 0)
	{
		UE_LOG(LogBreakwater, Error, TEXT("%d content files are missing. Run 2_BuildContent.bat, then start the game again."), Missing);
	}
}

UBWAssets* UBWAssets::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	UGameInstance* Instance = World ? World->GetGameInstance() : nullptr;
	return Instance ? Instance->GetSubsystem<UBWAssets>() : nullptr;
}

void UBWAssets::PlayAt(const UObject* WorldContext, USoundWave* Sound, const FVector& Location, float Volume, float Pitch, bool bLoud) const
{
	if (Sound)
	{
		UGameplayStatics::PlaySoundAtLocation(WorldContext, Sound, Location, FRotator::ZeroRotator, Volume, Pitch * FMath::FRandRange(0.95f, 1.05f), 0.f, bLoud ? GunFalloff : NearFalloff);
	}
}

void UBWAssets::Play2D(const UObject* WorldContext, USoundWave* Sound, float Volume, float Pitch) const
{
	if (Sound) { UGameplayStatics::PlaySound2D(WorldContext, Sound, Volume, Pitch); }
}

USoundWave* UBWAssets::RandomOf(const TArray<TObjectPtr<USoundWave>>& Sounds) const
{
	return Sounds.Num() ? Sounds[FMath::RandHelper(Sounds.Num())].Get() : nullptr;
}
