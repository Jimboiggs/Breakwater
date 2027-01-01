#include "BWWeather.h"
#include "Breakwater.h"
#include "BWGameState.h"
#include "BWSettings.h"
#include "BWYard.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Components/DecalComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/SpotLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureCube.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/Float16.h"
#include "Sound/AmbientSound.h"
#include "Sound/SoundWave.h"
#include "TextureResource.h"
#include "TimerManager.h"

static constexpr float Tile = 1600.f;			// how wide the model of falling rain is
static constexpr float FallHeight = 1000.f;		// and how tall
static constexpr int32 RingCount = 220;
static constexpr float RingReach = 1300.f;
static constexpr float SkyAbove = 9000.f;
static constexpr float Nothing = -5000.f;		// where a line landed on nothing at all
static constexpr int32 LinesPerFrame = 2600;

template <typename T>
static T* Fetch(const TCHAR* Folder, const TCHAR* Name)
{
	T* Found = LoadObject<T>(nullptr, *FString::Printf(TEXT("/Game/%s/%s.%s"), Folder, Name, Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Found) { UE_LOG(LogBreakwater, Warning, TEXT("Missing content: /Game/%s/%s"), Folder, Name); }
	return Found;
}

ABWWeather::ABWWeather()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void ABWWeather::Tick(float DeltaSeconds)
{
	BW_TIME(WeatherTick);
	Super::Tick(DeltaSeconds);
	const ABWGameState* Match = ABWGameState::Get(this);
	if (!Match) { return; }
	const EBWSky Want = Match->GetPhase() == EBWMatchPhase::Menu ? EBWSky::Usual : Match->GetOptions().Sky;
	if (Want != Now) { Apply(Want); }
	if (Now == EBWSky::Rain || Now == EBWSky::Storm)
	{
		if (NextCell != INDEX_NONE) { ReadRoofs(); }
		else { UpdateRain(DeltaSeconds); }
	}
	if (Now == EBWSky::Storm) { UpdateThunder(DeltaSeconds); }
}

// ---------------------------------------------------------------- light

void ABWWeather::FindLights()
{
	bFound = true;
	UWorld* World = GetWorld();
	for (TActorIterator<ADirectionalLight> It(World); It; ++It) { Sun = Cast<UDirectionalLightComponent>(It->GetLightComponent()); }
	for (TActorIterator<ASkyLight> It(World); It; ++It) { SkyLight = It->GetLightComponent(); }
	for (TActorIterator<AExponentialHeightFog> It(World); It; ++It) { Fog = It->GetComponent(); }
	for (TActorIterator<APostProcessVolume> It(World); It; ++It) { Look = It->bUnbound ? *It : Look.Get(); }
	for (TActorIterator<AAmbientSound> It(World); It; ++It) { Background = It->GetAudioComponent(); }
	for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
	{
		UStaticMeshComponent* Mesh = It->GetStaticMeshComponent();
		if (Mesh && Mesh->GetStaticMesh() && Mesh->GetStaticMesh()->GetFName() == TEXT("SM_SkyDome")) { Dome = Mesh; }
	}
	if (Sun)
	{
		AsMade.SunWay = Sun->GetComponentRotation();
		AsMade.SunColour = Sun->GetLightColor();
		AsMade.SunPower = Sun->Intensity;
		AsMade.SunWidth = Sun->LightSourceAngle;
	}
	if (SkyLight)
	{
		AsMade.SkyPower = SkyLight->Intensity;
		AsMade.SkyColour = SkyLight->GetLightColor();
		AsMade.Lower = SkyLight->LowerHemisphereColor;
		CubeAsMade = SkyLight->Cubemap;
	}
	if (Fog)
	{
		AsMade.FogDensity = Fog->FogDensity;
		AsMade.FogStart = Fog->StartDistance;
		AsMade.FogColour = Fog->FogInscatteringLuminance;
		AsMade.FogGlow = Fog->DirectionalInscatteringLuminance;
	}
	if (Look)
	{
		AsMade.Darkest = Look->Settings.AutoExposureMinBrightness;
		AsMade.Brightest = Look->Settings.AutoExposureMaxBrightness;
		AsMade.Bias = Look->Settings.AutoExposureBias;
	}
	if (Dome) { DomeAsMade = Dome->GetMaterial(0); }
	if (Background) { AsMade.Background = Background->VolumeMultiplier; }
}

void ABWWeather::PutBack()
{
	TakeLamps();
	StopRain();
	if (Sun)
	{
		Sun->SetWorldRotation(AsMade.SunWay);
		Sun->SetLightColor(AsMade.SunColour);
		Sun->SetIntensity(AsMade.SunPower);
		Sun->SetLightSourceAngle(AsMade.SunWidth);
	}
	if (SkyLight)
	{
		SkyLight->SetCubemap(CubeAsMade);
		SkyLight->SetIntensity(AsMade.SkyPower);
		SkyLight->SetLightColor(AsMade.SkyColour);
		SkyLight->SetLowerHemisphereColor(AsMade.Lower);
	}
	if (Fog)
	{
		Fog->SetFogDensity(AsMade.FogDensity);
		Fog->SetStartDistance(AsMade.FogStart);
		Fog->SetFogInscatteringColor(AsMade.FogColour);
		Fog->SetDirectionalInscatteringColor(AsMade.FogGlow);
	}
	if (Look)
	{
		Look->Settings.AutoExposureMinBrightness = AsMade.Darkest;
		Look->Settings.AutoExposureMaxBrightness = AsMade.Brightest;
		Look->Settings.AutoExposureBias = AsMade.Bias;
	}
	if (Dome) { Dome->SetMaterial(0, DomeAsMade); }
	if (Background) { Background->SetVolumeMultiplier(AsMade.Background); }
}

void ABWWeather::Apply(EBWSky Want)
{
	if (!bFound) { FindLights(); }
	if (Now != EBWSky::Usual) { PutBack(); }
	Now = Want;
	if (Want == EBWSky::Usual) { return; }
	const bool bWet = Want == EBWSky::Rain || Want == EBWSky::Storm;
	const bool bNight = Want == EBWSky::Night || Want == EBWSky::Storm;

	// The same photographs of the sky that the maps with this sort of weather are lit by.
	UTextureCube* Cube = nullptr;
	UMaterialInterface* Sky = nullptr;
	if (bNight && !AsMade.IsDark())
	{
		Cube = Fetch<UTextureCube>(TEXT("Textures"), bWet ? TEXT("T_SkyStorm") : TEXT("T_SkyNight"));
		Sky = Fetch<UMaterialInterface>(TEXT("Materials"), bWet ? TEXT("MI_SkyStorm") : TEXT("MI_SkyNight"));
		const float Moon = bWet ? 0.09f : 0.2f;
		const float Glow = bWet ? 0.024f : 1.3f;		// clouds by day, turned right down
		if (Sun)
		{
			Sun->SetWorldRotation((-FVector(-0.45, 0.62, 0.64)).Rotation());		// where the moon is in that photograph
			Sun->SetLightColor(FLinearColor(0.62f, 0.74f, 1.f));
			Sun->SetIntensity(Moon);
			Sun->SetLightSourceAngle(bWet ? 4.f : 0.6f);
		}
		if (SkyLight)
		{
			if (Cube) { SkyLight->SetCubemap(Cube); }
			SkyLight->SetIntensity(Glow);
			SkyLight->SetLightColor(bWet ? FLinearColor(0.74f, 0.84f, 1.f) : FLinearColor::White);
			SkyLight->SetLowerHemisphereColor(FLinearColor(0.004f, 0.004f, 0.005f));
		}
		if (Dome && Sky)
		{
			UMaterialInstanceDynamic* Night = UMaterialInstanceDynamic::Create(Sky, this);
			Night->SetScalarParameterValue(TEXT("Brightness"), bWet ? 0.02f : 1.f);
			Dome->SetMaterial(0, Night);
		}
		if (Fog)
		{
			Fog->SetFogDensity(FMath::Clamp(AsMade.FogDensity * (bWet ? 2.f : 1.4f), 0.006f, 0.024f));
			Fog->SetFogInscatteringColor(bWet ? FLinearColor(0.012f, 0.014f, 0.019f) : FLinearColor(0.016f, 0.018f, 0.024f));
			Fog->SetDirectionalInscatteringColor(FLinearColor(0.012f, 0.014f, 0.02f));
		}
		if (Look)
		{
			Look->Settings.AutoExposureMinBrightness = -3.2f;
			Look->Settings.AutoExposureMaxBrightness = 0.2f;
			Look->Settings.AutoExposureBias = -0.1f;
		}
		PutLamps();
	}
	else if (bWet && !AsMade.IsDark())
	{
		Cube = Fetch<UTextureCube>(TEXT("Textures"), TEXT("T_SkyStorm"));
		Sky = Fetch<UMaterialInterface>(TEXT("Materials"), TEXT("MI_SkyStorm"));
		if (Sun)
		{
			Sun->SetLightColor(FLinearColor(0.88f, 0.94f, 1.f));
			Sun->SetIntensity(FMath::Min(AsMade.SunPower, 1.5f));
			Sun->SetLightSourceAngle(5.f);
		}
		if (SkyLight)
		{
			if (Cube) { SkyLight->SetCubemap(Cube); }
			SkyLight->SetIntensity(1.1f);
			SkyLight->SetLightColor(FLinearColor::White);
			SkyLight->SetLowerHemisphereColor(FLinearColor(0.10f, 0.105f, 0.11f));
		}
		if (Dome && Sky) { Dome->SetMaterial(0, Sky); }
		if (Fog)
		{
			Fog->SetFogDensity(FMath::Clamp(AsMade.FogDensity * 2.f, 0.012f, 0.026f));
			Fog->SetFogInscatteringColor(FLinearColor(0.36f, 0.39f, 0.42f));
			Fog->SetDirectionalInscatteringColor(FLinearColor(0.10f, 0.11f, 0.12f));
			// Rooms with a window are clearer than the street, so only bring it closer where it is outdoors anyway.
			if (AsMade.FogStart < 2500.f) { Fog->SetStartDistance(FMath::Min(AsMade.FogStart, 900.f)); }
		}
		if (Look) { Look->Settings.AutoExposureMinBrightness = FMath::Min(AsMade.Darkest, -1.2f); }
	}
	else if (bWet && Fog) { Fog->SetFogDensity(AsMade.FogDensity * 1.5f); }
	if (Background) { Background->SetVolumeMultiplier(AsMade.Background * (bNight && bWet ? 0.2f : 0.4f)); }		// fewer birds
	if (bWet) { StartRain(); }
}

// ---------------------------------------------------------------- floodlights

void ABWWeather::PutLamps()
{
	const ABWYard* Yard = ABWYard::Get(this);
	UStaticMesh* Stand = Fetch<UStaticMesh>(TEXT("Effects"), TEXT("SM_WorkLight"));
	if (!Yard || !Stand) { return; }
	TArray<FVector> Taken;
	for (TActorIterator<ASpotLight> It(GetWorld()); It; ++It) { Taken.Add(It->GetActorLocation()); }

	TArray<FVector> Places = Yard->Points;
	Places.Append(Yard->Hotspots);
	const int32 Most = Yard->HalfExtent.X > 9000.0 ? 12 : 7;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BWLamp), false);
	Params.MobilityType = EQueryMobilityType::Static;
	for (const FVector& Place : Places)
	{
		if (Lamps.Num() >= Most * 2) { break; }
		// Not where somebody has put a light already, and not two of ours together.
		if (Taken.ContainsByPredicate([&Place](const FVector& T) { return FVector::Dist(T, Place) < 950.0; })) { continue; }
		const FVector Chest = Place + FVector(0.0, 0.0, 120.0);
		FVector Best = FVector::ZeroVector;
		double Score = -1.0;
		for (int32 i = 0; i < 20; ++i)
		{
			// Against something, a few strides away, looking back at the middle. The same on every PC.
			const FVector Way = FRotator(0.0, i * 18.0 + 5.0, 0.0).Vector();
			FHitResult Wall;
			const bool bHit = GetWorld()->LineTraceSingleByChannel(Wall, Chest, Chest + Way * 900.0, ECC_Visibility, Params);
			const double Far = bHit ? Wall.Distance - 70.0 : 640.0;
			if (Far < 230.0) { continue; }
			const FVector Spot = Chest + Way * Far;
			FHitResult Floor;
			if (!GetWorld()->LineTraceSingleByChannel(Floor, Spot, Spot - FVector(0.0, 0.0, 190.0), ECC_Visibility, Params) || Floor.ImpactNormal.Z < 0.97) { continue; }
			if (FMath::Abs(Floor.ImpactPoint.Z - Place.Z) > 30.0) { continue; }
			FHitResult Above;
			if (GetWorld()->LineTraceSingleByChannel(Above, Spot, Spot + FVector(0.0, 0.0, 130.0), ECC_Visibility, Params)) { continue; }
			const double Mark = (bHit ? 1000.0 : 0.0) - FMath::Abs(Far - 520.0);
			if (Mark > Score)
			{
				Score = Mark;
				Best = Floor.ImpactPoint;
			}
		}
		if (Score < 0.0) { continue; }
		const FRotator Facing(0.0, (Place - Best).Rotation().Yaw, 0.0);
		AStaticMeshActor* Tripod = GetWorld()->SpawnActor<AStaticMeshActor>(Best, Facing);
		ASpotLight* Lamp = GetWorld()->SpawnActor<ASpotLight>(Best + Facing.Vector() * 16.0 + FVector(0.0, 0.0, 206.0), Facing);
		if (!Tripod || !Lamp) { continue; }
		Tripod->SetMobility(EComponentMobility::Movable);
		Tripod->GetStaticMeshComponent()->SetStaticMesh(Stand);
		Tripod->GetStaticMeshComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Lamp->SetMobility(EComponentMobility::Movable);
		Lamp->SetActorRotation(FRotator(-13.0, Facing.Yaw, 0.0));
		USpotLightComponent* L = CastChecked<USpotLightComponent>(Lamp->GetLightComponent());
		L->SetIntensityUnits(ELightUnits::Candelas);
		L->SetIntensity(300.f);
		L->SetLightColor(FLinearColor(1.f, 0.87f, 0.70f));
		L->SetAttenuationRadius(2600.f);
		L->SetOuterConeAngle(62.f);
		L->SetInnerConeAngle(26.f);
		L->SetSourceRadius(12.f);
		L->SetCastShadows(true);
		L->MaxDrawDistance = 7000.f;
		L->MaxDistanceFadeRange = 1200.f;
		L->MarkRenderStateDirty();
		Lamps.Add(Tripod);
		Lamps.Add(Lamp);
		Taken.Add(Lamp->GetActorLocation());
	}
}

void ABWWeather::TakeLamps()
{
	for (AActor* Lamp : Lamps) { if (Lamp) { Lamp->Destroy(); } }
	Lamps.Reset();
}

// ---------------------------------------------------------------- rain

void ABWWeather::StartRain()
{
	const ABWYard* Yard = ABWYard::Get(this);
	if (!Yard) { return; }
	const FVector2D Half = Yard->HalfExtent + FVector2D(1500.0, 1500.0);
	auto Many = [](double Whole) { return FMath::Clamp(FMath::CeilToInt32(Whole / 40.0), 64, 512); };
	Cells = FIntPoint(Many(Half.X * 2.0), Many(Half.Y * 2.0));
	Corner = FVector2D(Yard->GetActorLocation()) - Half;
	Cell = FVector2D(Half.X * 2.0 / Cells.X, Half.Y * 2.0 / Cells.Y);
	Heights.Init(Nothing, Cells.X * Cells.Y);
	NextCell = 0;
	Cover = 1.f;
	ThunderIn = FMath::FRandRange(12.f, 30.f);
	if (USoundWave* Open = Fetch<USoundWave>(TEXT("Audio"), TEXT("S_RainOpenLoop"))) { OpenSound = UGameplayStatics::SpawnSound2D(this, Open, 0.01f, 1.f, 0.f, nullptr, false, false); }
	if (USoundWave* Under = Fetch<USoundWave>(TEXT("Audio"), TEXT("S_RainRoofLoop"))) { RoofSound = UGameplayStatics::SpawnSound2D(this, Under, 0.01f, 1.f, 0.f, nullptr, false, false); }
	if (Now == EBWSky::Storm && !Thunder.Num())
	{
		for (const TCHAR* Name : { TEXT("S_Thunder_01"), TEXT("S_Thunder_02"), TEXT("S_Thunder_03") }) { if (USoundWave* Wave = Fetch<USoundWave>(TEXT("Audio"), Name)) { Thunder.Add(Wave); } }
	}
}

void ABWWeather::StopRain()
{
	NextCell = INDEX_NONE;
	Heights.Reset();
	if (Falling) { Falling->DestroyComponent(); }
	if (Rings) { Rings->DestroyComponent(); }
	for (UDecalComponent* D : Wet) { if (D) { D->DestroyComponent(); } }
	if (OpenSound) { OpenSound->DestroyComponent(); }
	if (RoofSound) { RoofSound->DestroyComponent(); }
	Falling = nullptr;
	Rings = nullptr;
	Wet.Reset();
	FallLook = nullptr;
	Roof = nullptr;
	OpenSound = nullptr;
	RoofSound = nullptr;
	Flash = 0.f;
}

void ABWWeather::ReadRoofs()
{
	// A share of the lines each frame, so nothing hitches. It is over before the countdown is.
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BWRoof), false);
	Params.MobilityType = EQueryMobilityType::Static;
	const int32 Last = FMath::Min(NextCell + LinesPerFrame, Heights.Num());
	for (; NextCell < Last; ++NextCell)
	{
		const FVector2D At = Corner + FVector2D((NextCell % Cells.X + 0.5) * Cell.X, (NextCell / Cells.X + 0.5) * Cell.Y);
		FHitResult Hit;
		if (GetWorld()->LineTraceSingleByChannel(Hit, FVector(At, SkyAbove), FVector(At, Nothing), ECC_Visibility, Params)) { Heights[NextCell] = (float)Hit.ImpactPoint.Z; }
	}
	if (NextCell >= Heights.Num())
	{
		NextCell = INDEX_NONE;
		FinishRoofs();
	}
}

void ABWWeather::FinishRoofs()
{
	// Red is the height itself, for what gets wet. Green is the highest of it and its neighbours, for what may fall there, so no drops come through the edge of a roof.
	Roof = UTexture2D::CreateTransient(Cells.X, Cells.Y, PF_G16R16F);
	if (!Roof) { return; }
	Roof->SRGB = false;
	Roof->Filter = TF_Nearest;
	Roof->AddressX = TA_Clamp;
	Roof->AddressY = TA_Clamp;
	Roof->NeverStream = true;
	FTexture2DMipMap& Mip = Roof->GetPlatformData()->Mips[0];
	FFloat16* Texels = static_cast<FFloat16*>(Mip.BulkData.Lock(LOCK_READ_WRITE));
	for (int32 Y = 0; Y < Cells.Y; ++Y)
	{
		for (int32 X = 0; X < Cells.X; ++X)
		{
			float High = Nothing;
			for (int32 DY = -1; DY <= 1; ++DY)
			{
				for (int32 DX = -1; DX <= 1; ++DX) { High = FMath::Max(High, Heights[FMath::Clamp(Y + DY, 0, Cells.Y - 1) * Cells.X + FMath::Clamp(X + DX, 0, Cells.X - 1)]); }
			}
			*Texels++ = FFloat16(Heights[Y * Cells.X + X]);
			*Texels++ = FFloat16(High);
		}
	}
	Mip.BulkData.Unlock();
	Roof->UpdateResource();

	const bool bNight = Now == EBWSky::Storm || AsMade.IsDark();
	UStaticMesh* Drops = Fetch<UStaticMesh>(TEXT("Effects"), TEXT("SM_FxRain"));
	UStaticMesh* Quad = Fetch<UStaticMesh>(TEXT("Effects"), TEXT("SM_FxQuad"));
	auto MakeMany = [this](UStaticMesh* Mesh, UMaterialInterface* Material)
	{
		UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this);
		C->SetMobility(EComponentMobility::Movable);
		C->SetStaticMesh(Mesh);
		C->SetMaterial(0, Material);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->bVisibleInRayTracing = false;
		C->bAffectDynamicIndirectLighting = false;
		C->bAffectDistanceFieldLighting = false;
		C->SetupAttachment(RootComponent);
		C->RegisterComponent();
		return C;
	};
	FallLook = MakeWet(TEXT("M_RainFall"));
	if (FallLook && Drops)
	{
		FallLook->SetScalarParameterValue(TEXT("Glow"), bNight ? 0.011f : 0.13f);
		Falling = MakeMany(Drops, FallLook);
		Falling->SetBoundsScale(1.3f);
		for (int32 i = 0; i < 8; ++i) { Falling->AddInstance(FTransform::Identity, true); }
	}
	UMaterialInstanceDynamic* RingLook = MakeWet(TEXT("M_RainRing"));
	if (RingLook && Quad)
	{
		RingLook->SetScalarParameterValue(TEXT("Glow"), bNight ? 0.010f : 0.12f);
		Rings = MakeMany(Quad, RingLook);
		for (int32 i = 0; i < RingCount; ++i) { Rings->AddInstance(FTransform(FRotator(90.0, 0.0, 0.0), FVector(0.0, 0.0, -20000.0), FVector(12.0)), true); }
	}
	// Two very large decals looking straight down: one darkens what is wet and the other makes it shine.
	const FVector2D Half = FVector2D(Cells.X * Cell.X, Cells.Y * Cell.Y) * 0.5;
	for (const TCHAR* Name : { TEXT("M_RainDamp"), TEXT("M_RainShine") })
	{
		UMaterialInstanceDynamic* Paint = MakeWet(Name);
		if (!Paint) { continue; }
		UDecalComponent* D = NewObject<UDecalComponent>(this);
		D->SetMobility(EComponentMobility::Movable);
		D->DecalSize = FVector(4500.0, Half.Y, Half.X);
		D->SetDecalMaterial(Paint);
		D->FadeScreenSize = 0.f;
		D->SortOrder = -10;		// under everything that is painted or shot into the ground
		D->SetupAttachment(RootComponent);
		D->SetWorldLocationAndRotation(FVector(Corner + Half, 1500.0), FRotator(-90.0, 0.0, 0.0));
		D->RegisterComponent();
		Wet.Add(D);
	}
}

UMaterialInstanceDynamic* ABWWeather::MakeWet(const TCHAR* Name)
{
	UMaterialInterface* Parent = Fetch<UMaterialInterface>(TEXT("Materials"), Name);
	if (!Parent) { return nullptr; }
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Parent, this);
	M->SetTextureParameterValue(TEXT("Roof"), Roof);
	M->SetVectorParameterValue(TEXT("Area"), FLinearColor((float)Corner.X, (float)Corner.Y, (float)(1.0 / (Cells.X * Cell.X)), 0.f));
	M->SetScalarParameterValue(TEXT("AreaY"), (float)(1.0 / (Cells.Y * Cell.Y)));
	return M;
}

float ABWWeather::RoofAt(double X, double Y) const
{
	const int32 CX = FMath::Clamp(FMath::FloorToInt32((X - Corner.X) / Cell.X), 0, Cells.X - 1);
	const int32 CY = FMath::Clamp(FMath::FloorToInt32((Y - Corner.Y) / Cell.Y), 0, Cells.Y - 1);
	return Heights[CY * Cells.X + CX];
}

void ABWWeather::UpdateRain(float DeltaSeconds)
{
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	if (!Player || !Player->PlayerCameraManager || !Heights.Num()) { return; }
	const FVector Eye = Player->PlayerCameraManager->GetCameraLocation();

	if (Falling)
	{
		// Four boxes of it side by side, always with us somewhere in the middle, and four more turned and shifted so that it is thicker. Moving one by its own width changes nothing you can see.
		const float Base = (float)Eye.Z - FallHeight * 0.45f;
		FallLook->SetScalarParameterValue(TEXT("Base"), Base);
		for (int32 i = 0; i < 8; ++i)
		{
			const double Shift = i < 4 ? 0.0 : 0.5;
			const double X = FMath::FloorToDouble(Eye.X / Tile - Shift) + Shift + i % 2;
			const double Y = FMath::FloorToDouble(Eye.Y / Tile - Shift) + Shift + i / 2 % 2;
			Falling->UpdateInstanceTransform(i, FTransform(FRotator(0.0, i < 4 ? 0.0 : 90.0, 0.0), FVector(X * Tile, Y * Tile, Base)), true, i == 7, true);
		}
	}
	if (Rings)
	{
		for (int32 i = 0; i < 14; ++i)
		{
			NextRing = (NextRing + 1) % RingCount;
			const float Away = RingReach * FMath::Sqrt(FMath::FRand());
			const FVector2D At = FVector2D(Eye) + FVector2D(FRotator(0.0, FMath::FRandRange(0.f, 360.f), 0.0).Vector()) * Away;
			const float Z = RoofAt(At.X, At.Y);
			const bool bSeen = Z > Nothing + 1.f && Z < Eye.Z;
			Rings->UpdateInstanceTransform(NextRing, FTransform(FRotator(90.0, 0.0, 0.0), bSeen ? FVector(At, Z + 1.2) : FVector(0.0, 0.0, -20000.0), FVector(FMath::FRandRange(8.f, 16.f))), true, i == 13, true);
		}
	}

	// How far inside we are: what is overhead here, and a few strides away in each direction.
	float Under = 0.f;
	for (int32 i = 0; i < 9; ++i)
	{
		const FVector Off = i == 0 ? FVector::ZeroVector : FRotator(0.0, i * 45.0, 0.0).Vector() * (i % 2 ? 260.0 : 620.0);
		Under += RoofAt(Eye.X + Off.X, Eye.Y + Off.Y) > Eye.Z + 30.0 ? (i == 0 ? 0.36f : 0.08f) : 0.f;
	}
	Cover = FMath::FInterpTo(Cover, Under, DeltaSeconds, 3.5f);
	if (OpenSound) { OpenSound->SetVolumeMultiplier(FMath::Max(0.01f, 0.62f * FMath::Square(1.f - Cover * 0.9f))); }
	if (RoofSound) { RoofSound->SetVolumeMultiplier(FMath::Max(0.01f, 0.5f * Cover)); }
}

void ABWWeather::UpdateThunder(float DeltaSeconds)
{
	// The sky lights up, softly and once, and the sound follows from some way off.
	ThunderIn -= DeltaSeconds;
	if (ThunderIn <= 0.f)
	{
		ThunderIn = FMath::FRandRange(28.f, 70.f);
		Flash = 1.f;
		if (Thunder.Num())
		{
			USoundWave* Wave = Thunder[FMath::RandRange(0, Thunder.Num() - 1)];
			FTimerHandle Later;
			GetWorldTimerManager().SetTimer(Later, FTimerDelegate::CreateWeakLambda(this, [this, Wave]
			{
				if (Now == EBWSky::Storm) { UGameplayStatics::PlaySound2D(this, Wave, 0.75f * (1.f - Cover * 0.45f), FMath::FRandRange(0.9f, 1.05f)); }
			}), FMath::FRandRange(0.8f, 2.6f), false);
		}
	}
	if (Flash > 0.f && SkyLight && !AsMade.IsDark())
	{
		Flash = FMath::Max(0.f, Flash - DeltaSeconds * 1.6f);
		SkyLight->SetIntensity(0.024f + 0.10f * FMath::Square(Flash));
	}
}
