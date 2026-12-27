#include "BWAssets.h"
#include "Animation/AnimSequence.h"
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
		FBWWeaponAssets& W = Weapons.AddDefaulted_GetRef();
		W.Body = Load<UStaticMesh>(AssetPath(TEXT("Weapons"), TEXT("SM_") + Name));
		W.Magazine = Load<UStaticMesh>(AssetPath(TEXT("Weapons"), TEXT("SM_") + Name + TEXT("Mag")));
		W.Lens = Load<UStaticMesh>(AssetPath(TEXT("Weapons"), TEXT("SM_") + Name + TEXT("Lens")));
		W.ArmsIdle = Load<UAnimSequence>(AssetPath(TEXT("Animation"), TEXT("A_FP_") + Name + TEXT("_Idle")));
		W.ArmsReload = Load<UAnimSequence>(AssetPath(TEXT("Animation"), TEXT("A_FP_") + Name + TEXT("_Reload")));
		W.ArmsReloadEmpty = Load<UAnimSequence>(AssetPath(TEXT("Animation"), TEXT("A_FP_") + Name + TEXT("_ReloadEmpty")));
		W.Idle = Load<UAnimSequence>(AssetPath(TEXT("Animation"), TEXT("A_TP_") + Name + TEXT("_Idle")));
		W.Walk = Load<UAnimSequence>(AssetPath(TEXT("Animation"), TEXT("A_TP_") + Name + TEXT("_Walk")));
		W.Run = Load<UAnimSequence>(AssetPath(TEXT("Animation"), TEXT("A_TP_") + Name + TEXT("_Run")));
		W.Sprint = Load<UAnimSequence>(AssetPath(TEXT("Animation"), TEXT("A_TP_") + Name + TEXT("_Sprint")));
		W.Crouch = Load<UAnimSequence>(AssetPath(TEXT("Animation"), TEXT("A_TP_") + Name + TEXT("_Crouch")));
		W.Reload = Load<UAnimSequence>(AssetPath(TEXT("Animation"), TEXT("A_TP_") + Name + TEXT("_Reload")));
		LoadSet(W.Fire, *(TEXT("S_Fire_") + Name), 3);
		W.FireDistant = Load<USoundWave>(AssetPath(TEXT("Audio"), TEXT("S_FireFar_") + Name));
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

	QuadBody = Load<UStaticMesh>(AssetPath(TEXT("Vehicles"), TEXT("SM_QuadBody")));
	QuadBars = Load<UStaticMesh>(AssetPath(TEXT("Vehicles"), TEXT("SM_QuadBars")));
	QuadWheelFront = Load<UStaticMesh>(AssetPath(TEXT("Vehicles"), TEXT("SM_QuadWheelF")));
	QuadWheelBack = Load<UStaticMesh>(AssetPath(TEXT("Vehicles"), TEXT("SM_QuadWheelR")));
	for (int32 i = 0; i < 4; ++i)
	{
		if (UMaterialInterface* Paint = Load<UMaterialInterface>(AssetPath(TEXT("Materials"), FString::Printf(TEXT("MI_QuadPaint_%d"), i)))) { QuadPaints.Add(Paint); }
	}
	Ride = Load<UAnimSequence>(AssetPath(TEXT("Animation"), TEXT("A_TP_Ride")));
	QuadEngine = Sound(TEXT("S_QuadEngine"));
	QuadSkid = Sound(TEXT("S_QuadSkid"));
	QuadStart = Sound(TEXT("S_QuadStart"));
	QuadHit = Sound(TEXT("S_QuadHit"));

	FxQuad = Load<UStaticMesh>(AssetPath(TEXT("Effects"), TEXT("SM_FxQuad")));
	FxTracer = Load<UStaticMesh>(AssetPath(TEXT("Effects"), TEXT("SM_FxTracer")));
	FxCasing = Load<UStaticMesh>(AssetPath(TEXT("Effects"), TEXT("SM_Casing")));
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
