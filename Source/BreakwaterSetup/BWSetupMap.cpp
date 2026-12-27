#include "BWSetup.h"
#include "BWYard.h"
#include "Components/AudioComponent.h"
#include "Components/DecalComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/LocalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "Engine/DecalActor.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/SpotLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/TextureCube.h"
#include "Engine/World.h"
#include "Factories/WorldFactory.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/WorldSettings.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Physics/Experimental/PhysScene_Chaos.h"
#include "RHIFeatureLevel.h"
#include "Sound/AmbientSound.h"
#include "Sound/SoundWave.h"
#include "UObject/Package.h"

void FBWSetup::BuildMap()
{
	Head(TEXT("Map"));

	UPackage* Package = CreatePackage(TEXT("/Game/Maps/Breakwater"));
	Package->FullyLoad();
	Package->ThisContainsMap();
	if (FindObject<UWorld>(Package, TEXT("Breakwater")))
	{
		Check(false, TEXT("The old map is still there. Delete Content\\Maps and run this again."));
		return;
	}

	UWorldFactory* Factory = NewObject<UWorldFactory>();
	Factory->WorldType = EWorldType::Editor;
	Factory->bInformEngineOfWorld = true;
	Factory->bCreateWorldPartition = false;
	Factory->FeatureLevel = GMaxRHIFeatureLevel;
	UWorld* World = CastChecked<UWorld>(Factory->FactoryCreateNew(UWorld::StaticClass(), Package, TEXT("Breakwater"), RF_Public | RF_Standalone, nullptr, GWarn));
	World->AddToRoot();
	GEditor->GetEditorWorldContext(true).SetCurrentWorld(World);
	GWorld = World;
	World->UpdateWorldComponents(true, false);

	const FJson Level = Manifest->GetObjectField(TEXT("level"));
	TSet<FString> Metal;
	for (const TSharedPtr<FJsonValue>& V : List(TEXT("metal"))) { Metal.Add(V->AsString()); }

	int32 Placed = 0;
	int32 Unknown = 0;
	auto MeshOf = [this](const FString& Name) { return Find<UStaticMesh>(TEXT("Environment"), Name); };
	auto Place = [&](UStaticMesh* Mesh, const FVector& At, float Yaw, const FString& Label, const TCHAR* Folder)
	{
		AStaticMeshActor* Actor = World->SpawnActor<AStaticMeshActor>(At, FRotator(0.f, Yaw, 0.f));
		Actor->SetActorLabel(Label);
		Actor->SetFolderPath(Folder);
		UStaticMeshComponent* C = Actor->GetStaticMeshComponent();
		C->SetMobility(EComponentMobility::Static);
		C->SetStaticMesh(Mesh);
		++Placed;
		return C;
	};

	// Everything in the yard, and the stacks beyond it.
	const TArray<TSharedPtr<FJsonValue>>& Props = Level->GetArrayField(TEXT("props"));
	TMap<int32, TArray<FTransform>> Far;
	for (const TSharedPtr<FJsonValue>& Value : Props)
	{
		const FJson P = Value->AsObject();
		const FString Name = P->GetStringField(TEXT("mesh"));
		const FVector At(P->GetNumberField(TEXT("x")), P->GetNumberField(TEXT("y")), P->GetNumberField(TEXT("z")));
		const float Yaw = P->GetNumberField(TEXT("yaw"));
		const int32 Tint = P->GetIntegerField(TEXT("tint"));
		if (P->GetBoolField(TEXT("far"))) { Far.FindOrAdd(Tint).Add(FTransform(FRotator(0.f, Yaw, 0.f), At)); continue; }

		UStaticMesh* Mesh = MeshOf(Name);
		if (!Mesh) { ++Unknown; continue; }
		UStaticMeshComponent* C = Place(Mesh, At, Yaw, FString::Printf(TEXT("%s_%03d"), *Name.Mid(3), Placed), TEXT("Yard"));
		C->SetCollisionProfileName(P->GetBoolField(TEXT("solid")) ? TEXT("BlockAll") : TEXT("NoCollision"));
		if (Metal.Contains(Name)) { C->ComponentTags.Add(TEXT("Metal")); }
		if (Tint >= 0)
		{
			UMaterialInterface* Paint = Material(FString::Printf(TEXT("MI_Paint_%d"), Tint));
			for (int32 i = 0; Paint && i < C->GetNumMaterials(); ++i)
			{
				if (C->GetMaterial(i) && C->GetMaterial(i)->GetName() == TEXT("MI_Paint")) { C->SetMaterial(i, Paint); }
			}
		}
	}
	int32 Stacked = 0;
	if (UStaticMesh* Mesh = MeshOf(TEXT("SM_ContainerFar")))
	{
		for (const auto& Group : Far)
		{
			AActor* Actor = World->SpawnActor<AActor>();
			Actor->SetActorLabel(FString::Printf(TEXT("FarStacks_%d"), Group.Key));
			Actor->SetFolderPath(TEXT("Backdrop"));
			UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(Actor, TEXT("Stacks"), RF_Transactional);
			C->SetMobility(EComponentMobility::Static);
			C->SetStaticMesh(Mesh);
			C->SetMaterial(0, Material(FString::Printf(TEXT("MI_PaintFar_%d"), Group.Key)));
			C->SetCollisionProfileName(TEXT("NoCollision"));
			Actor->SetRootComponent(C);
			Actor->AddInstanceComponent(C);
			C->RegisterComponent();
			C->AddInstances(Group.Value, false);
			Stacked += Group.Value.Num();
		}
	}
	else { ++Unknown; }
	Check(Unknown == 0, FString::Printf(TEXT("%d props placed, %d distant containers, %d unknown"), Placed, Stacked, Unknown));

	// Water and sky.
	if (UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane")))
	{
		UStaticMeshComponent* Water = Place(Plane, FVector(0.f, 32000.f, -160.f), 0.f, TEXT("Water"), TEXT("Backdrop"));
		Water->SetWorldScale3D(FVector(1100.f, 599.f, 1.f));
		Water->SetMaterial(0, Material(TEXT("M_Water")));
		Water->SetCollisionProfileName(TEXT("NoCollision"));
		Water->SetCastShadow(false);
	}
	if (UStaticMesh* Dome = MeshOf(TEXT("SM_SkyDome")))
	{
		UStaticMeshComponent* Sky = Place(Dome, FVector::ZeroVector, 0.f, TEXT("Sky"), TEXT("Backdrop"));
		Sky->SetWorldScale3D(FVector(900.f));
		Sky->SetCollisionProfileName(TEXT("NoCollision"));
		Sky->SetCastShadow(false);
		Sky->bAffectDynamicIndirectLighting = false;
		Sky->bAffectDistanceFieldLighting = false;
		Sky->bVisibleInRayTracing = false;
		Sky->bReceivesDecals = false;
	}

	// Painted lines, stencils and container lettering.
	const TArray<TSharedPtr<FJsonValue>>& Decals = Level->GetArrayField(TEXT("decals"));
	int32 Painted = 0;
	for (const TSharedPtr<FJsonValue>& Value : Decals)
	{
		const FJson D = Value->AsObject();
		const FString Shape = D->GetStringField(TEXT("tex"));
		const FVector Tint = ReadVector(D, TEXT("tint"));
		const FString Look = FString::Printf(TEXT("MI_%s_%d"), *Shape, FMath::RoundToInt32(Tint.X * 100.0));
		UMaterialInterface* Paint = Material(Look);
		if (!Paint) { Paint = Instance(Look, TEXT("M_Stencil"), {}, { { TEXT("Tint"), FLinearColor(Tint) } }, { { TEXT("Shape"), Shape } }); }

		// Decals project along +X. Local Z runs across the picture and local Y runs down it.
		const double A = FMath::DegreesToRadians(D->GetNumberField(TEXT("yaw")));
		const bool bFloor = D->GetBoolField(TEXT("floor"));
		const FVector Normal = bFloor ? FVector::UpVector : FVector(FMath::Cos(A), FMath::Sin(A), 0.0);
		const FVector Top = bFloor ? FVector(FMath::Sin(A), -FMath::Cos(A), 0.0) : FVector::UpVector;
		const FVector At(D->GetNumberField(TEXT("x")), D->GetNumberField(TEXT("y")), D->GetNumberField(TEXT("z")));
		const FRotator Turn = FMatrix(-Normal, -Top, FVector::CrossProduct(Normal, Top), FVector::ZeroVector).Rotator();
		ADecalActor* Actor = World->SpawnActor<ADecalActor>(At, Turn);
		Actor->SetActorLabel(FString::Printf(TEXT("%s_%03d"), *Shape.Mid(2), Painted));
		Actor->SetFolderPath(TEXT("Decals"));
		UDecalComponent* C = Actor->GetDecal();
		C->SetWorldRotation(Turn);
		C->DecalSize = FVector(bFloor ? 12.0 : 9.0, D->GetNumberField(TEXT("h")) * 0.5, D->GetNumberField(TEXT("w")) * 0.5);
		C->FadeScreenSize = 0.006f;
		C->SetDecalMaterial(Paint);
		C->MarkRenderStateDirty();
		++Painted;
	}
	Check(Painted == Decals.Num(), FString::Printf(TEXT("%d painted markings"), Painted));

	// Morning sun over the water, with ray-traced shadows.
	const FVector ToSun = ReadVector(Level, TEXT("sun")).GetSafeNormal();
	{
		ADirectionalLight* Sun = World->SpawnActor<ADirectionalLight>(FVector(0.f, 0.f, 3000.f), (-ToSun).Rotation());
		Sun->SetActorLabel(TEXT("Sun"));
		Sun->SetActorRotation((-ToSun).Rotation());		// again, because lights are born with a tilt that spawning adds to
		UDirectionalLightComponent* L = CastChecked<UDirectionalLightComponent>(Sun->GetLightComponent());
		L->SetMobility(EComponentMobility::Movable);
		L->SetIntensity(7.5f);
		L->SetLightColor(FLinearColor(1.f, 0.80f, 0.58f));
		L->LightSourceAngle = 1.2f;
		L->DynamicShadowDistanceMovableLight = 7000.f;
		L->DynamicShadowCascades = 3;
		L->CascadeDistributionExponent = 2.2f;
		L->ShadowBias = 0.4f;
		L->SamplesPerPixel = 1;
	}
	UTextureCube* SkyMap = Find<UTextureCube>(TEXT("Textures"), TEXT("T_Sky"));
	{
		ASkyLight* Sky = World->SpawnActor<ASkyLight>(FVector(0.f, 0.f, 2600.f), FRotator::ZeroRotator);
		Sky->SetActorLabel(TEXT("SkyLight"));
		USkyLightComponent* L = Sky->GetLightComponent();
		L->SetMobility(EComponentMobility::Movable);
		L->SourceType = SLS_SpecifiedCubemap;
		L->Cubemap = SkyMap;
		L->CubemapResolution = 256;
		L->SetIntensity(0.9f);
		L->SetLightColor(FLinearColor(1.f, 0.93f, 0.83f));
		L->bLowerHemisphereIsBlack = true;
		L->LowerHemisphereColor = FLinearColor(0.05f, 0.05f, 0.045f);
	}
	{
		AExponentialHeightFog* Fog = World->SpawnActor<AExponentialHeightFog>(FVector(0.f, 0.f, -160.f), FRotator::ZeroRotator);
		UExponentialHeightFogComponent* F = Fog->GetComponent();
		F->SetFogDensity(0.012f);
		F->SetFogHeightFalloff(0.08f);
		F->SetFogInscatteringColor(FLinearColor(0.40f, 0.41f, 0.42f));
		F->SetDirectionalInscatteringColor(FLinearColor(0.80f, 0.55f, 0.32f));
		F->SetDirectionalInscatteringExponent(6.f);
		F->SetDirectionalInscatteringStartDistance(1500.f);
		F->SetStartDistance(600.f);
		F->SetFogMaxOpacity(0.8f);
		F->SetFogCutoffDistance(70000.f);		// leaves the sky photograph alone
	}
	for (const float X : { 2100.f, 900.f, -300.f, -1500.f })		// lamps over the warehouse doors
	{
		ASpotLight* Lamp = World->SpawnActor<ASpotLight>(FVector(X, -2030.f, 575.f), FRotator(-90.f, 0.f, 0.f));
		Lamp->SetActorLabel(TEXT("DoorLamp"));
		Lamp->SetActorRotation(FRotator(-90.f, 0.f, 0.f));
		Lamp->SetFolderPath(TEXT("Lights"));
		USpotLightComponent* L = CastChecked<USpotLightComponent>(Lamp->GetLightComponent());
		L->SetMobility(EComponentMobility::Movable);
		L->SetIntensityUnits(ELightUnits::Candelas);
		L->SetIntensity(45.f);
		L->SetLightColor(FLinearColor(1.f, 0.78f, 0.52f));
		L->SetAttenuationRadius(900.f);
		L->SetOuterConeAngle(68.f);
		L->SetInnerConeAngle(30.f);
		L->SetCastShadows(false);
	}

	// Camera look.
	{
		APostProcessVolume* Volume = World->SpawnActor<APostProcessVolume>();
		Volume->SetActorLabel(TEXT("Look"));
		Volume->bUnbound = true;
		FPostProcessSettings& S = Volume->Settings;
#define BW_SET(Name, Value) S.bOverride_##Name = true; S.Name = Value
		BW_SET(DynamicGlobalIlluminationMethod, EDynamicGlobalIlluminationMethod::Lumen);
		BW_SET(ReflectionMethod, EReflectionMethod::Lumen);
		BW_SET(AutoExposureMethod, AEM_Histogram);
		BW_SET(AutoExposureMinBrightness, -0.6f);
		BW_SET(AutoExposureMaxBrightness, 1.0f);
		BW_SET(AutoExposureBias, 0.7f);
		BW_SET(AutoExposureSpeedUp, 3.f);
		BW_SET(AutoExposureSpeedDown, 1.4f);
		BW_SET(BloomIntensity, 0.45f);
		BW_SET(VignetteIntensity, 0.36f);
		BW_SET(FilmGrainIntensity, 0.10f);
		BW_SET(SceneFringeIntensity, 0.f);
		BW_SET(LensFlareIntensity, 0.f);
		BW_SET(MotionBlurAmount, 0.22f);
		BW_SET(MotionBlurMax, 3.f);
		BW_SET(ColorSaturation, FVector4(0.93, 0.93, 0.93, 1.0));
		BW_SET(ColorContrast, FVector4(1.06, 1.06, 1.06, 1.0));
		BW_SET(ColorGainHighlights, FVector4(1.03, 1.0, 0.95, 1.0));
		BW_SET(ColorGainShadows, FVector4(0.96, 1.0, 1.04, 1.0));
		BW_SET(LumenSceneLightingQuality, 0.75f);
		BW_SET(LumenFinalGatherQuality, 0.75f);
		BW_SET(LumenReflectionQuality, 0.75f);
		BW_SET(LumenMaxTraceDistance, 12000.f);
#undef BW_SET
	}

	if (USoundWave* Harbour = Find<USoundWave>(TEXT("Audio"), TEXT("S_HarbourLoop")))
	{
		AAmbientSound* Bed = World->SpawnActor<AAmbientSound>();
		Bed->SetActorLabel(TEXT("Harbour"));
		UAudioComponent* C = Bed->GetAudioComponent();
		C->SetSound(Harbour);
		C->bAllowSpatialization = false;
		C->VolumeMultiplier = 0.4f;
		C->bAutoActivate = true;
	}

	// What the game needs to know about the place.
	ABWYard* Yard = World->SpawnActor<ABWYard>();
	Yard->SetActorLabel(TEXT("Yard"));
	const TArray<TSharedPtr<FJsonValue>>& Half = Level->GetArrayField(TEXT("half"));
	Yard->HalfExtent = FVector2D(Half[0]->AsNumber(), Half[1]->AsNumber());
	for (const TSharedPtr<FJsonValue>& V : Level->GetArrayField(TEXT("hotspots")))
	{
		Yard->Hotspots.Add(FVector(V->AsArray()[0]->AsNumber(), V->AsArray()[1]->AsNumber(), 0.0));
	}
	for (const TSharedPtr<FJsonValue>& V : Level->GetArrayField(TEXT("spawns")))
	{
		const FJson S = V->AsObject();
		Yard->Spawns.Add(FTransform(FRotator(0.0, S->GetNumberField(TEXT("yaw")), 0.0), FVector(S->GetNumberField(TEXT("x")), S->GetNumberField(TEXT("y")), 0.0)));
	}
	for (const TSharedPtr<FJsonValue>& V : Level->GetArrayField(TEXT("blocks")))
	{
		const FJson B = V->AsObject();
		FBWMapBlock& Block = Yard->Blocks.AddDefaulted_GetRef();
		Block.Centre = FVector2D(B->GetNumberField(TEXT("x")), B->GetNumberField(TEXT("y")));
		Block.HalfSize = FVector2D(B->GetNumberField(TEXT("hx")), B->GetNumberField(TEXT("hy")));
		Block.Yaw = B->GetNumberField(TEXT("yaw"));
		Block.bTall = B->GetBoolField(TEXT("tall"));
	}
	const FVector Eye(-1900.0, 650.0, 175.0);
	Yard->MenuCamera = FTransform((FVector(400.0, -250.0, 120.0) - Eye).Rotation(), Eye);
	Yard->RerunConstructionScripts();
	Check(Yard->Spawns.Num() >= 12 && Yard->Hotspots.Num() >= 8, FString::Printf(TEXT("Yard: %d spawn points, %d hotspots, %d minimap blocks"), Yard->Spawns.Num(), Yard->Hotspots.Num(), Yard->Blocks.Num()));
	if (Yard->Spawns.Num())
	{
		World->SpawnActor<APlayerStart>(Yard->Spawns[0].GetLocation() + FVector(0.f, 0.f, 95.f), Yard->Spawns[0].Rotator());
	}

	AWorldSettings* Rules = World->GetWorldSettings();
	Rules->bForceNoPrecomputedLighting = true;
	Rules->KillZ = -1200.f;

	World->UpdateWorldComponents(true, false);

	// A last look with real collision queries: spawn points must have floor under them and room to stand.
	int32 Blocked = 0;
	if (FPhysScene* Physics = World->GetPhysicsScene()) { Physics->Flush(); }
	for (const FTransform& S : Yard->Spawns)
	{
		FHitResult Floor;
		const FVector P = S.GetLocation();
		const FCollisionObjectQueryParams Solid(ECC_WorldStatic);
		const bool bFloor = World->LineTraceSingleByObjectType(Floor, P + FVector(0.f, 0.f, 150.f), P - FVector(0.f, 0.f, 50.f), Solid);
		const bool bClear = !World->OverlapAnyTestByObjectType(P + FVector(0.f, 0.f, 96.f), FQuat::Identity, Solid, FCollisionShape::MakeCapsule(34.f, 88.f));
		if (!bFloor || !bClear || FMath::Abs(Floor.ImpactPoint.Z) > 5.0) { ++Blocked; }
	}
	Check(FVector::DotProduct(ToSun, FVector::UpVector) > 0.2, TEXT("Sun is above the horizon"));
	Check(Blocked == 0, FString::Printf(TEXT("%d of %d spawn points are clear"), Yard->Spawns.Num() - Blocked, Yard->Spawns.Num()));

	Check(Save(World), TEXT("Map saved"));
	Flush();
}
