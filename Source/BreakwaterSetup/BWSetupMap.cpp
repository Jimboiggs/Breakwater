#include "BWSetup.h"
#include "BWExplosive.h"
#include "BWQuad.h"
#include "BWScenery.h"
#include "BWYard.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Components/AudioComponent.h"
#include "Components/DecalComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/LocalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "Engine/DecalActor.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/HitResult.h"
#include "Engine/OverlapResult.h"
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

void FBWSetup::BuildMaps()
{
	for (const TSharedPtr<FJsonValue>& Level : List(TEXT("levels"))) { BuildMap(Level->AsObject()); }
}

void FBWSetup::BuildMap(const FJson& Level)
{
	const FString LevelName = Level->GetStringField(TEXT("name"));
	const bool bDry = Level->GetBoolField(TEXT("dry"));
	auto Number = [&Level](const TCHAR* Name) { return (float)Level->GetNumberField(Name); };
	Head(TEXT("Map: ") + LevelName);

	UPackage* Package = CreatePackage(*(TEXT("/Game/Maps/") + LevelName));
	Package->FullyLoad();
	Package->ThisContainsMap();
	if (FindObject<UWorld>(Package, *LevelName))
	{
		Check(false, TEXT("The old map is still there. Delete Content\\Maps and run this again."));
		return;
	}

	UWorldFactory* Factory = NewObject<UWorldFactory>();
	Factory->WorldType = EWorldType::Editor;
	Factory->bInformEngineOfWorld = true;
	Factory->bCreateWorldPartition = false;
	Factory->FeatureLevel = GMaxRHIFeatureLevel;
	UWorld* World = CastChecked<UWorld>(Factory->FactoryCreateNew(UWorld::StaticClass(), Package, *LevelName, RF_Public | RF_Standalone, nullptr, GWarn));
	World->AddToRoot();
	GEditor->GetEditorWorldContext(true).SetCurrentWorld(World);
	GWorld = World;
	World->UpdateWorldComponents(true, false);

	TSet<FString> Metal;
	for (const TSharedPtr<FJsonValue>& V : List(TEXT("metal"))) { Metal.Add(V->AsString()); }

	// Vehicles with fuel in them, and how they go up.
	TMap<FString, FJson> Fuel;
	for (const auto& Entry : Manifest->GetObjectField(TEXT("vehicles"))->Values) { Fuel.Add(FString(Entry.Key), Entry.Value->AsObject()); }
	// Grass and other small stuff that is drawn by the thousand.
	TMap<FString, FJson> Small;
	for (const auto& Entry : Manifest->GetObjectField(TEXT("small"))->Values) { Small.Add(FString(Entry.Key), Entry.Value->AsObject()); }

	int32 Placed = 0;
	int32 Unknown = 0;
	int32 Fuelled = 0;
	// Each model went into the folder the manifest gave it. Most are scenery, but the range has the real guns on its wall.
	TMap<FString, FString> FolderOf;
	for (const TSharedPtr<FJsonValue>& V : List(TEXT("meshes")))
	{
		const FJson Entry = V->AsObject();
		FolderOf.Add(Entry->GetStringField(TEXT("name")), Entry->GetStringField(TEXT("folder")));
	}
	TArray<FString> Missing;
	auto MeshOf = [&](const FString& Name)
	{
		const FString* Folder = FolderOf.Find(Name);
		UStaticMesh* Mesh = Find<UStaticMesh>(Folder ? *Folder : FString(TEXT("Environment")), Name);
		if (!Mesh) { Missing.AddUnique(Name); }
		return Mesh;
	};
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

	// A shared model wears its dusty clothes in dry places, and its paint or plaster takes the colour the map asks for.
	auto Dress = [&](UStaticMeshComponent* C, int32 Tint)
	{
		for (int32 i = 0; i < C->GetNumMaterials(); ++i)
		{
			const UMaterialInterface* Now = C->GetMaterial(i);
			if (!Now) { continue; }
			FString Want = Now->GetName();
			if (Tint >= 0 && (Want == TEXT("MI_Paint") || Want == TEXT("MI_Plaster") || Want == TEXT("MI_CarPaint"))) { Want += FString::Printf(TEXT("_%d"), Tint); }
			UMaterialInterface* Look = bDry ? Material(Want + TEXT("_Dry")) : nullptr;
			if (!Look && Want != Now->GetName()) { Look = Material(Want); }
			if (Look) { C->SetMaterial(i, Look); }
		}
	};

	// Everything you can touch, and what stands beyond the edge.
	const TArray<TSharedPtr<FJsonValue>>& Props = Level->GetArrayField(TEXT("props"));
	struct FCrowd { FString Mesh; int32 Tint = -1; TArray<FTransform> At; };
	TMap<FString, FCrowd> Far;
	for (const TSharedPtr<FJsonValue>& Value : Props)
	{
		const FJson P = Value->AsObject();
		const FString Name = P->GetStringField(TEXT("mesh"));
		const FVector At(P->GetNumberField(TEXT("x")), P->GetNumberField(TEXT("y")), P->GetNumberField(TEXT("z")));
		const float Yaw = P->GetNumberField(TEXT("yaw"));
		const int32 Tint = P->GetIntegerField(TEXT("tint"));
		const FVector Size = P->HasField(TEXT("scale")) ? ReadVector(P, TEXT("scale")) : FVector::OneVector;
		if (P->GetBoolField(TEXT("far")))
		{
			FCrowd& Crowd = Far.FindOrAdd(FString::Printf(TEXT("%s_%d"), *Name.Mid(3), Tint));
			Crowd.Mesh = Name;
			Crowd.Tint = Tint;
			Crowd.At.Add(FTransform(FRotator(0.f, Yaw, 0.f), At, Size));
			continue;
		}

		UStaticMesh* Mesh = MeshOf(Name);
		if (!Mesh) { ++Unknown; continue; }
		const FString Label = FString::Printf(TEXT("%s_%03d"), *Name.Mid(3), Placed);
		if (const FJson* Tank = Fuel.Find(Name))
		{
			ABWParkedVehicle* Car = World->SpawnActor<ABWParkedVehicle>(At, FRotator(0.f, Yaw, 0.f));
			Car->SetActorLabel(Label);
			Car->SetFolderPath(TEXT("Vehicles"));
			Car->GetBody()->SetStaticMesh(Mesh);
			Car->Toughness = (*Tank)->GetNumberField(TEXT("tough"));
			Car->BlastScale = (*Tank)->GetNumberField(TEXT("blast"));
			Car->Heart = ReadVector(*Tank, TEXT("heart"));
			Dress(Car->GetBody(), Tint);
			++Placed;
			++Fuelled;
			continue;
		}
		UStaticMeshComponent* C = Place(Mesh, At, Yaw, Label, TEXT("Yard"));
		C->SetCollisionProfileName(P->GetBoolField(TEXT("solid")) ? TEXT("BlockAll") : TEXT("NoCollision"));
		if (Metal.Contains(Name)) { C->ComponentTags.Add(TEXT("Metal")); }
		if (P->HasField(TEXT("scale"))) { C->SetWorldScale3D(Size); }
		Dress(C, Tint);
	}
	int32 Crowded = 0;
	for (const auto& Entry : Far)		// things nobody can walk up to, or walks straight through, are drawn in batches
	{
		const FCrowd& Crowd = Entry.Value;
		UStaticMesh* Mesh = MeshOf(Crowd.Mesh);
		if (!Mesh) { ++Unknown; continue; }
		AActor* Actor = World->SpawnActor<AActor>();
		Actor->SetActorLabel(TEXT("Many_") + Entry.Key);
		Actor->SetFolderPath(TEXT("Backdrop"));
		const FJson* Tiny = Small.Find(Crowd.Mesh);
		UInstancedStaticMeshComponent* C = Tiny ? NewObject<UHierarchicalInstancedStaticMeshComponent>(Actor, TEXT("Many"), RF_Transactional) : NewObject<UInstancedStaticMeshComponent>(Actor, TEXT("Many"), RF_Transactional);
		C->SetMobility(EComponentMobility::Static);
		if (Tiny)
		{
			// Thinned out by the grass setting, gone in the distance, and kept out of ray tracing, which has better things to do.
			Cast<UHierarchicalInstancedStaticMeshComponent>(C)->bEnableDensityScaling = (*Tiny)->GetBoolField(TEXT("thin"));
			C->SetCullDistances((*Tiny)->GetIntegerField(TEXT("near")), (*Tiny)->GetIntegerField(TEXT("far")));
			C->SetCastShadow((*Tiny)->GetBoolField(TEXT("shadow")));
			C->SetVisibleInRayTracing((*Tiny)->GetBoolField(TEXT("trace")));
			C->bAffectDynamicIndirectLighting = false;
			C->bAffectDistanceFieldLighting = false;
			C->bReceivesDecals = false;
		}
		C->SetStaticMesh(Mesh);
		if (Crowd.Mesh == TEXT("SM_ContainerFar")) { C->SetMaterial(0, Material(FString::Printf(TEXT("MI_PaintFar_%d"), Crowd.Tint))); }
		else { Dress(C, Crowd.Tint); }
		C->SetCollisionProfileName(TEXT("NoCollision"));
		Actor->SetRootComponent(C);
		Actor->AddInstanceComponent(C);
		C->RegisterComponent();
		C->AddInstances(Crowd.At, false);
		Crowded += Crowd.At.Num();
	}
	Check(Unknown == 0, FString::Printf(TEXT("%d props placed, %d of them full of fuel, %d more in batches, %d unknown%s"), Placed, Fuelled, Crowded, Unknown, Missing.Num() ? *(TEXT(": ") + FString::Join(Missing, TEXT(", "))) : TEXT("")));

	// Edges you can see over but not walk over. They stop people and nothing else.
	const TArray<TSharedPtr<FJsonValue>>* Guards = nullptr;
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (Cube && Level->TryGetArrayField(TEXT("guards"), Guards))
	{
		for (const TSharedPtr<FJsonValue>& V : *Guards)
		{
			const TArray<TSharedPtr<FJsonValue>>& G = V->AsArray();		// middle, half size, heading
			UStaticMeshComponent* C = Place(Cube, FVector(G[0]->AsNumber(), G[1]->AsNumber(), G[2]->AsNumber()), G[6]->AsNumber(), TEXT("Guard"), TEXT("Guards"));
			C->SetWorldScale3D(FVector(G[3]->AsNumber(), G[4]->AsNumber(), G[5]->AsNumber()) / 50.0);
			C->SetCollisionObjectType(ECC_WorldStatic);
			C->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			C->SetCollisionResponseToAllChannels(ECR_Ignore);
			C->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
			C->SetVisibility(false);
			C->SetHiddenInGame(true);
			C->SetCastShadow(false);
			C->bAffectDistanceFieldLighting = false;
		}
	}

	// The country outside a moving train.
	const TArray<TSharedPtr<FJsonValue>>* Outside = nullptr;
	if (Level->TryGetArrayField(TEXT("scenery"), Outside))
	{
		ABWScenery* Scenery = World->SpawnActor<ABWScenery>();
		Scenery->SetActorLabel(TEXT("Scenery"));
		int32 Things = 0;
		for (const TSharedPtr<FJsonValue>& V : *Outside)
		{
			const FJson P = V->AsObject();
			UStaticMesh* Mesh = MeshOf(P->GetStringField(TEXT("mesh")));
			if (!Mesh) { Check(false, P->GetStringField(TEXT("mesh")) + TEXT(": missing scenery")); continue; }
			TArray<FTransform> At;
			for (const TSharedPtr<FJsonValue>& A : P->GetArrayField(TEXT("at")))
			{
				const TArray<TSharedPtr<FJsonValue>>& N = A->AsArray();		// place, heading, size
				At.Add(FTransform(FRotator(0.0, N[3]->AsNumber(), 0.0), FVector(N[0]->AsNumber(), N[1]->AsNumber(), N[2]->AsNumber()), FVector(N[4]->AsNumber())));
			}
			UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(Scenery, *FString::Printf(TEXT("Part%02d"), Scenery->Parts.Num()), RF_Transactional);
			C->SetMobility(EComponentMobility::Movable);
			C->SetStaticMesh(Mesh);
			C->SetCollisionProfileName(TEXT("NoCollision"));
			C->SetGenerateOverlapEvents(false);
			C->SetCanEverAffectNavigation(false);
			C->SetCastShadow(P->GetBoolField(TEXT("shadow")));
			C->bAffectDynamicIndirectLighting = false;		// too quick to be worth bouncing light off
			C->bAffectDistanceFieldLighting = false;
			C->bReceivesDecals = false;
			C->SetupAttachment(Scenery->GetRootComponent());
			C->SetRelativeLocation(FVector(P->GetNumberField(TEXT("x")), 0.0, 0.0));
			Scenery->AddInstanceComponent(C);
			C->RegisterComponent();
			C->AddInstances(At, false);
			Things += At.Num();

			FBWSceneryPart& Part = Scenery->Parts.AddDefaulted_GetRef();
			Part.Part = C;
			Part.Start = P->GetNumberField(TEXT("x"));
			Part.Speed = P->GetNumberField(TEXT("speed"));
			Part.Span = P->GetNumberField(TEXT("span"));

			// Whatever comes the other way can be heard coming.
			FString Noise;
			USoundWave* Roar = P->TryGetStringField(TEXT("sound"), Noise) ? Find<USoundWave>(TEXT("Audio"), Noise) : nullptr;
			if (Roar)
			{
				UAudioComponent* A = NewObject<UAudioComponent>(Scenery, *(C->GetName() + TEXT("Sound")), RF_Transactional);
				A->SetupAttachment(C);
				A->SetRelativeLocation(FVector(P->GetNumberField(TEXT("soundat")), At.Num() ? At[0].GetLocation().Y : 0.0, 150.0));
				A->SetSound(Roar);
				A->VolumeMultiplier = 2.2f;
				A->PitchMultiplier = 1.45f;
				A->bAutoActivate = true;
				A->bAllowSpatialization = true;
				A->bOverrideAttenuation = true;
				A->AttenuationOverrides.bAttenuate = true;
				A->AttenuationOverrides.bSpatialize = true;
				A->AttenuationOverrides.AttenuationShape = EAttenuationShape::Sphere;
				A->AttenuationOverrides.AttenuationShapeExtents = FVector(5000.f, 0.f, 0.f);
				A->AttenuationOverrides.FalloffDistance = 9000.f;
				Scenery->AddInstanceComponent(A);
				A->RegisterComponent();
			}
		}
		Check(Scenery->Parts.Num() > 0, FString::Printf(TEXT("%d pieces of moving scenery, %d things in them"), Scenery->Parts.Num(), Things));
	}

	// Water and sky.
	UStaticMesh* Plane = Level->GetBoolField(TEXT("water")) ? LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane")) : nullptr;
	if (Plane)
	{
		UStaticMeshComponent* Water = Place(Plane, Level->HasField(TEXT("sealevel")) ? FVector(0.f, 0.f, Number(TEXT("sealevel"))) : FVector(0.f, 32000.f, -160.f), 0.f, TEXT("Water"), TEXT("Backdrop"));
		Water->SetWorldScale3D(Level->HasField(TEXT("sealevel")) ? FVector(1400.f, 1400.f, 1.f) : FVector(1100.f, 599.f, 1.f));
		const TArray<TSharedPtr<FJsonValue>>* Sea = nullptr;
		if (Level->TryGetArrayField(TEXT("sea"), Sea) && Sea->Num() >= 4)
		{
			// Only on one side: middle, then size.
			Water->SetWorldLocation(FVector((*Sea)[0]->AsNumber(), (*Sea)[1]->AsNumber(), Number(TEXT("sealevel"))));
			Water->SetWorldScale3D(FVector((*Sea)[2]->AsNumber() / 100.0, (*Sea)[3]->AsNumber() / 100.0, 1.0));
		}
		Water->SetMaterial(0, Material(TEXT("M_Water")));
		Water->SetCollisionProfileName(TEXT("NoCollision"));
		Water->SetCastShadow(false);
	}
	if (UStaticMesh* Dome = MeshOf(TEXT("SM_SkyDome")))
	{
		UStaticMeshComponent* Sky = Place(Dome, FVector::ZeroVector, 0.f, TEXT("Sky"), TEXT("Backdrop"));
		Sky->SetWorldScale3D(FVector(Level->HasField(TEXT("dome")) ? Number(TEXT("dome")) : 900.f));		// hundreds of metres, wider where there is a view
		Sky->SetMaterial(0, Material(Level->GetStringField(TEXT("sky"))));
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
		const float Rough = Shape == TEXT("D_Tracks") ? 0.95f : Shape == TEXT("D_Oil") ? 0.3f : 0.6f;
		if (!Paint) { Paint = Instance(Look, TEXT("M_Stencil"), { { TEXT("Roughness"), Rough } }, { { TEXT("Tint"), FLinearColor(Tint) } }, { { TEXT("Shape"), Shape } }); }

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
		const double Deep = D->GetNumberField(TEXT("deep"));		// lettering on a curved hull reaches further in
		C->DecalSize = FVector(Deep > 0.0 ? Deep : bFloor ? (bDry ? 20.0 : 12.0) : 9.0, D->GetNumberField(TEXT("h")) * 0.5, D->GetNumberField(TEXT("w")) * 0.5);
		C->FadeScreenSize = 0.006f;
		C->SetDecalMaterial(Paint);
		C->MarkRenderStateDirty();
		++Painted;
	}
	Check(Painted == Decals.Num(), FString::Printf(TEXT("%d painted markings"), Painted));

	// Sun, with ray-traced shadows.
	const FVector ToSun = ReadVector(Level, TEXT("sun")).GetSafeNormal();
	{
		ADirectionalLight* Sun = World->SpawnActor<ADirectionalLight>(FVector(0.f, 0.f, 3000.f), (-ToSun).Rotation());
		Sun->SetActorLabel(TEXT("Sun"));
		Sun->SetActorRotation((-ToSun).Rotation());		// again, because lights are born with a tilt that spawning adds to
		UDirectionalLightComponent* L = CastChecked<UDirectionalLightComponent>(Sun->GetLightComponent());
		L->SetMobility(EComponentMobility::Movable);
		L->SetIntensity(Number(TEXT("sunpower")));
		L->SetLightColor(ReadColour(Level, TEXT("suncolour")));
		L->LightSourceAngle = Number(TEXT("sunwidth"));
		L->DynamicShadowDistanceMovableLight = 7000.f;
		L->DynamicShadowCascades = 3;
		L->CascadeDistributionExponent = 2.2f;
		L->ShadowBias = 0.4f;
		L->SamplesPerPixel = 1;
		L->ContactShadowLength = 0.02f;		// small creases, for when shadows are not traced
		L->VolumetricScatteringIntensity = 1.2f;
		L->bEnableLightShaftBloom = true;
		L->BloomScale = 0.035f;
		L->BloomThreshold = 1.2f;
		L->BloomMaxBrightness = 6.f;
	}
	UTextureCube* SkyMap = Find<UTextureCube>(TEXT("Textures"), Level->GetStringField(TEXT("skymap")));
	{
		ASkyLight* Sky = World->SpawnActor<ASkyLight>(FVector(0.f, 0.f, 2600.f), FRotator::ZeroRotator);
		Sky->SetActorLabel(TEXT("SkyLight"));
		USkyLightComponent* L = Sky->GetLightComponent();
		L->SetMobility(EComponentMobility::Movable);
		L->SourceType = SLS_SpecifiedCubemap;
		L->Cubemap = SkyMap;
		L->CubemapResolution = 256;
		L->SetIntensity(Number(TEXT("skypower")));
		L->SetLightColor(ReadColour(Level, TEXT("skycolour")));
		L->bLowerHemisphereIsBlack = true;
		L->LowerHemisphereColor = ReadColour(Level, TEXT("lower"));
	}
	{
		const FJson Air = Level->GetObjectField(TEXT("fog"));
		AExponentialHeightFog* Fog = World->SpawnActor<AExponentialHeightFog>(FVector(0.f, 0.f, Air->GetNumberField(TEXT("z"))), FRotator::ZeroRotator);
		UExponentialHeightFogComponent* F = Fog->GetComponent();
		F->SetFogDensity(Air->GetNumberField(TEXT("density")));
		F->SetFogHeightFalloff(Air->GetNumberField(TEXT("falloff")));
		F->SetFogInscatteringColor(ReadColour(Air, TEXT("colour")));
		F->SetDirectionalInscatteringColor(ReadColour(Air, TEXT("glow")));
		F->SetDirectionalInscatteringExponent(6.f);
		F->SetDirectionalInscatteringStartDistance(1500.f);
		F->SetStartDistance(Air->GetNumberField(TEXT("start")));
		F->SetFogMaxOpacity(Air->GetNumberField(TEXT("opacity")));
		// Mist that light shines through, on the top effects setting. Not where the haze only starts far away: indoors, every lamp would glow through the walls.
		F->SetVolumetricFog(Air->GetNumberField(TEXT("start")) < 2500.0);
		F->VolumetricFogScatteringDistribution = 0.55f;
		F->VolumetricFogDistance = 5000.f;
		F->SetFogCutoffDistance(Level->HasField(TEXT("dome")) ? Number(TEXT("dome")) * 90.f : 70000.f);		// leaves the sky photograph alone
	}
	for (const TSharedPtr<FJsonValue>& V : Level->GetArrayField(TEXT("lamps")))		// over doors and work benches, and in rooms: place, then strength and whether it is a cold tube
	{
		const TArray<TSharedPtr<FJsonValue>>& L3 = V->AsArray();
		ASpotLight* Lamp = World->SpawnActor<ASpotLight>(FVector(L3[0]->AsNumber(), L3[1]->AsNumber(), L3[2]->AsNumber()), FRotator(-90.f, 0.f, 0.f));
		Lamp->SetActorLabel(TEXT("DoorLamp"));
		Lamp->SetActorRotation(FRotator(-90.f, 0.f, 0.f));
		Lamp->SetFolderPath(TEXT("Lights"));
		USpotLightComponent* L = CastChecked<USpotLightComponent>(Lamp->GetLightComponent());
		auto Extra = [&L3](int32 i, float Usual) { return L3.Num() > i ? (float)L3[i]->AsNumber() : Usual; };
		L->SetMobility(EComponentMobility::Movable);
		L->SetIntensityUnits(ELightUnits::Candelas);
		L->SetIntensity(L3.Num() > 3 ? L3[3]->AsNumber() : 45.0);
		L->SetLightColor(L3.Num() > 4 && L3[4]->AsNumber() > 0.5 ? FLinearColor(0.88f, 0.94f, 1.f) : FLinearColor(1.f, 0.78f, 0.52f));
		L->SetAttenuationRadius(Extra(5, 900.f));
		L->SetOuterConeAngle(Extra(6, 68.f));
		L->SetInnerConeAngle(Extra(6, 68.f) * 0.45f);
		L->SetCastShadows(Extra(7, 0.f) > 0.5f);
		L->SetSourceRadius(6.f);
		if (Level->HasField(TEXT("lampmaps")))
		{
			// Dozens of shadowed lamps in view at once is too many to trace. These use shadow maps, which are kept from frame to frame because neither lamps nor walls move.
			L->CastRaytracedShadow = ECastRayTracedShadow::Disabled;
			L->ShadowResolutionScale = 0.5f;
		}
		if (L3.Num() > 5)
		{
			// Small lights in small rooms: no need to work on them from across the map.
			L->MaxDrawDistance = Extra(5, 900.f) * 9.f;
			L->MaxDistanceFadeRange = 500.f;
		}
		if (L3.Num() > 9) { Lamp->SetActorRotation(FRotator(Extra(8, -90.f), Extra(9, 0.f), 0.f)); }		// aimed somewhere other than the floor
	}

	// Camera look.
	{
		APostProcessVolume* Volume = World->SpawnActor<APostProcessVolume>();
		Volume->SetActorLabel(TEXT("Look"));
		Volume->bUnbound = true;
		FPostProcessSettings& S = Volume->Settings;
		const FVector Exposure = ReadVector(Level, TEXT("exposure"));		// darkest, brightest, bias
		const float Saturation = Number(TEXT("saturation"));
		const float Contrast = Number(TEXT("contrast"));
#define BW_SET(Name, Value) S.bOverride_##Name = true; S.Name = Value
		BW_SET(DynamicGlobalIlluminationMethod, EDynamicGlobalIlluminationMethod::Lumen);
		BW_SET(ReflectionMethod, EReflectionMethod::Lumen);
		BW_SET(AutoExposureMethod, AEM_Histogram);
		BW_SET(AutoExposureMinBrightness, (float)Exposure.X);
		BW_SET(AutoExposureMaxBrightness, (float)Exposure.Y);
		BW_SET(AutoExposureBias, (float)Exposure.Z);
		BW_SET(AutoExposureSpeedUp, 3.f);
		BW_SET(AutoExposureSpeedDown, 1.4f);
		BW_SET(LocalExposureHighlightContrastScale, 0.82f);		// keeps detail in bright sky and dark doorways at once
		BW_SET(LocalExposureShadowContrastScale, 0.86f);
		BW_SET(LocalExposureDetailStrength, 1.08f);
		BW_SET(BloomIntensity, 0.45f);
		BW_SET(VignetteIntensity, 0.36f);
		BW_SET(FilmGrainIntensity, 0.10f);
		BW_SET(SceneFringeIntensity, 0.f);
		BW_SET(LensFlareIntensity, 0.f);
		BW_SET(MotionBlurAmount, 0.22f);
		BW_SET(MotionBlurMax, 3.f);
		BW_SET(ColorSaturation, FVector4(Saturation, Saturation, Saturation, 1.0));
		BW_SET(ColorContrast, FVector4(Contrast, Contrast, Contrast, 1.0));
		BW_SET(ColorGainHighlights, FVector4(ReadVector(Level, TEXT("high")), 1.0));
		BW_SET(ColorGainShadows, FVector4(ReadVector(Level, TEXT("low")), 1.0));
		BW_SET(LumenSceneLightingQuality, 0.75f);
		BW_SET(LumenFinalGatherQuality, 0.75f);
		BW_SET(LumenReflectionQuality, 0.75f);
		BW_SET(LumenMaxTraceDistance, 12000.f);
#undef BW_SET
	}

	if (USoundWave* Background = Find<USoundWave>(TEXT("Audio"), Level->GetStringField(TEXT("sound"))))
	{
		AAmbientSound* Bed = World->SpawnActor<AAmbientSound>();
		Bed->SetActorLabel(TEXT("Background sound"));
		UAudioComponent* C = Bed->GetAudioComponent();
		C->SetSound(Background);
		C->bAllowSpatialization = false;
		C->VolumeMultiplier = Number(TEXT("volume"));
		C->bAutoActivate = true;
	}

	// What the game needs to know about the place.
	ABWYard* Yard = World->SpawnActor<ABWYard>();
	Yard->SetActorLabel(TEXT("Yard"));
	const TArray<TSharedPtr<FJsonValue>>& Half = Level->GetArrayField(TEXT("half"));
	Yard->HalfExtent = FVector2D(Half[0]->AsNumber(), Half[1]->AsNumber());
	if (Level->HasField(TEXT("ceiling"))) { Yard->Ceiling = Number(TEXT("ceiling")); }
	if (Level->HasField(TEXT("abyss"))) { Yard->Abyss = Number(TEXT("abyss")); }
	Yard->bSea = Level->GetBoolField(TEXT("water")) && Level->HasField(TEXT("abyss")) && Number(TEXT("sealevel")) > Number(TEXT("abyss")) - 1000.f;
	for (const TSharedPtr<FJsonValue>& V : Level->GetArrayField(TEXT("hotspots")))
	{
		Yard->Hotspots.Add(FVector(V->AsArray()[0]->AsNumber(), V->AsArray()[1]->AsNumber(), V->AsArray()[2]->AsNumber()));
	}
	auto ReadSpot = [](const TSharedPtr<FJsonValue>& V)
	{
		const FJson S = V->AsObject();
		return FTransform(FRotator(0.0, S->GetNumberField(TEXT("yaw")), 0.0), FVector(S->GetNumberField(TEXT("x")), S->GetNumberField(TEXT("y")), S->GetNumberField(TEXT("z"))));
	};
	for (const TSharedPtr<FJsonValue>& V : Level->GetArrayField(TEXT("spawns"))) { Yard->Spawns.Add(ReadSpot(V)); }
	for (const TSharedPtr<FJsonValue>& V : Level->GetArrayField(TEXT("quads")))
	{
		Yard->Quads.Add(ReadSpot(V));
		Yard->RideKinds.Add((EBWRide)V->AsObject()->GetIntegerField(TEXT("kind")));
	}
	for (const TSharedPtr<FJsonValue>& V : Level->GetArrayField(TEXT("blocks")))
	{
		const FJson B = V->AsObject();
		FBWMapBlock& Block = Yard->Blocks.AddDefaulted_GetRef();
		Block.Centre = FVector2D(B->GetNumberField(TEXT("x")), B->GetNumberField(TEXT("y")));
		Block.HalfSize = FVector2D(B->GetNumberField(TEXT("hx")), B->GetNumberField(TEXT("hy")));
		Block.Yaw = B->GetNumberField(TEXT("yaw"));
		Block.bTall = B->GetBoolField(TEXT("tall"));
		if (B->HasField(TEXT("low"))) { Block.Low = B->GetNumberField(TEXT("low")); }
		if (B->HasField(TEXT("high"))) { Block.High = B->GetNumberField(TEXT("high")); }
	}
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (Level->TryGetArrayField(TEXT("points"), List))
	{
		for (const TSharedPtr<FJsonValue>& V : *List) { Yard->Points.Add(FVector(V->AsArray()[0]->AsNumber(), V->AsArray()[1]->AsNumber(), V->AsArray()[2]->AsNumber())); }
	}
	if (Level->TryGetArrayField(TEXT("passes"), List))
	{
		for (const TSharedPtr<FJsonValue>& V : *List)
		{
			const TArray<TSharedPtr<FJsonValue>>& P = V->AsArray();		// from, to
			FBWPass& Pass = Yard->Passes.AddDefaulted_GetRef();
			Pass.From = FVector(P[0]->AsNumber(), P[1]->AsNumber(), P[2]->AsNumber());
			Pass.To = FVector(P[3]->AsNumber(), P[4]->AsNumber(), P[5]->AsNumber());
		}
	}
	if (Level->TryGetArrayField(TEXT("loot"), List))
	{
		for (const TSharedPtr<FJsonValue>& V : *List) { Yard->Loot.Add(FVector(V->AsArray()[0]->AsNumber(), V->AsArray()[1]->AsNumber(), V->AsArray()[2]->AsNumber())); }
	}
	if (Level->TryGetArrayField(TEXT("targets"), List))
	{
		for (const TSharedPtr<FJsonValue>& V : *List)
		{
			FBWRangeTarget& Target = Yard->Targets.AddDefaulted_GetRef();
			Target.Spot = ReadSpot(V);
			Target.Slide = V->AsObject()->GetNumberField(TEXT("slide"));
			Target.Speed = V->AsObject()->GetNumberField(TEXT("speed"));
		}
	}
	const FVector Eye = ReadVector(Level, TEXT("eye"));
	Yard->MenuCamera = FTransform((ReadVector(Level, TEXT("look")) - Eye).Rotation(), Eye);
	Yard->RerunConstructionScripts();
	const bool bRange = Yard->Targets.Num() > 0;		// the firing range needs no opponents, so no crowd of spawn points either
	Check(bRange ? Yard->Spawns.Num() > 0 : Yard->Spawns.Num() >= 12 && Yard->Hotspots.Num() >= 8 && Yard->Points.Num() == 3, FString::Printf(TEXT("Yard: %d spawn points, %d hotspots, %d points to hold, %d vehicles to drive, %d places to climb, %d targets, %d minimap blocks"), Yard->Spawns.Num(), Yard->Hotspots.Num(), Yard->Points.Num(), Yard->Quads.Num(), Yard->Passes.Num(), Yard->Targets.Num(), Yard->Blocks.Num()));
	if (Yard->Spawns.Num())
	{
		World->SpawnActor<APlayerStart>(Yard->Spawns[0].GetLocation() + FVector(0.f, 0.f, 95.f), Yard->Spawns[0].Rotator());
	}

	AWorldSettings* Rules = World->GetWorldSettings();
	Rules->bForceNoPrecomputedLighting = true;
	Rules->KillZ = -1200.f;

	World->UpdateWorldComponents(true, false);

	// A last look with real collision queries: spawn points must have floor under them and room to stand, vehicles room to park.
	// Anything too tight is moved to the nearest place that works, and the report says what was in the way.
	if (FPhysScene* Physics = World->GetPhysicsScene()) { Physics->Flush(); }
	const FCollisionObjectQueryParams Solid(ECC_WorldStatic);
	const FCollisionQueryParams Simple(SCENE_QUERY_STAT(BWSetupRoom), false);
	auto LabelOf = [](const AActor* Actor) { return Actor ? Actor->GetActorLabel() : FString(TEXT("something")); };
	auto Problem = [&](const FVector& P, const FQuat& Turn, const FCollisionShape& Shape, float Lift, float& OutFloor)
	{
		OutFloor = P.Z;
		FHitResult Floor;
		if (!World->LineTraceSingleByObjectType(Floor, P + FVector(0.f, 0.f, 150.f), P - FVector(0.f, 0.f, 50.f), Solid, Simple)) { return FString(TEXT("no floor")); }
		if (Floor.bStartPenetrating) { return TEXT("inside ") + LabelOf(Floor.GetActor()); }
		OutFloor = Floor.ImpactPoint.Z;
		if (FMath::Abs(OutFloor - P.Z) > 5.0) { return FString::Printf(TEXT("floor is %.0f cm off"), OutFloor - P.Z); }
		TArray<FOverlapResult> Touching;
		if (!World->OverlapMultiByObjectType(Touching, P + FVector(0.f, 0.f, Lift), Turn, Solid, Shape, Simple)) { return FString(); }
		return TEXT("touching ") + LabelOf(Touching.Num() ? Touching[0].GetActor() : nullptr);
	};
	auto Settle = [&](FTransform& Spot, const FCollisionShape& Shape, float Lift, const FString& Name)
	{
		float Floor = 0.f;
		const FVector P = Spot.GetLocation();
		const FString Why = Problem(P, Spot.GetRotation(), Shape, Lift, Floor);
		if (Why.IsEmpty()) { return true; }
		for (int32 Pass = 0; Pass < 34; ++Pass)		// outwards, a quarter of a metre at a time: first within sight of where it was, then anywhere
		{
			const int32 Ring = Pass % 17;
			for (int32 Way = 0; Way < (Ring ? 16 : 1); ++Way)
			{
				const float A = UE_TWO_PI * Way / 16.f;
				FVector Try = P + FVector(FMath::Cos(A), FMath::Sin(A), 0.f) * Ring * 25.f;
				if (FMath::Abs(Try.X) > Yard->HalfExtent.X - 60.0 || FMath::Abs(Try.Y) > Yard->HalfExtent.Y - 60.0) { continue; }
				Problem(Try, Spot.GetRotation(), Shape, Lift, Floor);		// to find how high the floor is there
				if (FMath::Abs(Floor - P.Z) > 60.0) { continue; }
				if (Pass < 17 && World->LineTraceTestByObjectType(P + FVector(0.f, 0.f, 100.f), Try + FVector(0.f, 0.f, 100.f), Solid, Simple)) { continue; }
				Try.Z = Floor;
				if (!Problem(Try, Spot.GetRotation(), Shape, Lift, Floor).IsEmpty()) { continue; }
				Note(FString::Printf(TEXT("%s at %.0f, %.0f, %.0f: %s. Moved %.0f cm."), *Name, P.X, P.Y, P.Z, *Why, FVector::Dist(P, Try)));
				Spot.SetLocation(Try);
				return true;
			}
		}
		Note(FString::Printf(TEXT("%s at %.0f, %.0f, %.0f: %s, and nowhere better close by."), *Name, P.X, P.Y, P.Z, *Why));
		return false;
	};
	int32 Blocked = 0;
	int32 Boxed = 0;
	for (int32 i = 0; i < Yard->Spawns.Num(); ++i)
	{
		if (!Settle(Yard->Spawns[i], FCollisionShape::MakeCapsule(34.f, 86.f), 96.f, FString::Printf(TEXT("Spawn point %d"), i))) { ++Blocked; }
	}
	for (int32 i = 0; i < Yard->Quads.Num(); ++i)
	{
		const FBWRideSpec& Ride = ABWQuad::SpecOf(Yard->RideKinds[i]);
		const FVector Room(Ride.HullHalf.X + 5.0, Ride.HullHalf.Y + 6.0, 40.0);
		if (!Settle(Yard->Quads[i], FCollisionShape::MakeBox(FVector3f(Room)), 72.f, FString::Printf(TEXT("Vehicle %d"), i))) { ++Boxed; }
	}
	Check(FVector::DotProduct(ToSun, FVector::UpVector) > 0.2, TEXT("Sun is above the horizon"));
	Check(Blocked == 0, FString::Printf(TEXT("%d of %d spawn points are clear"), Yard->Spawns.Num() - Blocked, Yard->Spawns.Num()));

	if (Yard->Quads.Num()) { Check(Boxed == 0, FString::Printf(TEXT("%d of %d vehicles have room"), Yard->Quads.Num() - Boxed, Yard->Quads.Num())); }

	Check(Save(World), LevelName + TEXT(" saved"));
	Flush();
}
