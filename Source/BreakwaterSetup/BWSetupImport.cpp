#include "BWSetup.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "AssetImportTask.h"
#include "AssetToolsModule.h"
#include "BWAssets.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkinnedAssetCommon.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureCube.h"
#include "Factories/FbxAnimSequenceImportData.h"
#include "Factories/FbxFactory.h"
#include "Factories/FbxImportUI.h"
#include "Factories/FbxSkeletalMeshImportData.h"
#include "Factories/FbxStaticMeshImportData.h"
#include "Factories/SoundFactory.h"
#include "HAL/FileManager.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Materials/MaterialInterface.h"
#include "Misc/EngineVersion.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/SecureHash.h"
#include "PhysicsAssetUtils.h"
#include "PhysicsEngine/BodySetup.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/PhysicsConstraintTemplate.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "ReferenceSkeleton.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Sound/SoundWave.h"

UObject* FBWSetup::ImportFile(const FString& File, const FString& Folder, const FString& Name, UFactory* Factory, UObject* Options)
{
	if (!FPaths::FileExists(File)) { return nullptr; }

	UAssetImportTask* Task = NewObject<UAssetImportTask>();
	Task->AddToRoot();
	Factory->AddToRoot();
	if (Options) { Options->AddToRoot(); }
	Task->Filename = File;
	Task->DestinationPath = TEXT("/Game/") + Folder;
	Task->DestinationName = Name;
	Task->bAutomated = true;
	Task->bReplaceExisting = true;
	Task->bSave = false;
	Task->bAsync = false;
	Task->Factory = Factory;		// naming the factory keeps the import on the classic, synchronous path
	Task->Options = Options;

	FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools").Get().ImportAssetTasks({ Task });

	if (Options) { Options->RemoveFromRoot(); }
	Factory->RemoveFromRoot();
	Task->RemoveFromRoot();
	return LoadObject<UObject>(nullptr, *FString::Printf(TEXT("/Game/%s/%s.%s"), *Folder, *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
}

// Textures ---------------------------------------------------------------------------------------------------------

static FLinearColor AverageColour(const FImage& Image)
{
	FImage Small;
	FImageCore::ResizeTo(Image, Small, 32, 32, ERawImageFormat::RGBA32F, EGammaSpace::Linear);
	FLinearColor Sum(0.f, 0.f, 0.f, 0.f);
	const TArrayView64<FLinearColor> Pixels = Small.AsRGBA32F();
	for (const FLinearColor& P : Pixels) { Sum += P; }
	return Sum / FMath::Max<float>(1.f, (float)Pixels.Num());
}

void FBWSetup::ImportTextures()
{
	Head(TEXT("Textures"));
	int32 Made = 0;
	int32 Scans = 0;
	const TArray<TSharedPtr<FJsonValue>>& All = List(TEXT("textures"));
	for (const TSharedPtr<FJsonValue>& Value : All)
	{
		const FJson T = Value->AsObject();
		const FString Name = T->GetStringField(TEXT("name"));
		const FString Kind = T->GetStringField(TEXT("kind"));

		FString Bundled = Source / TEXT("Textures") / Name + TEXT(".png");
		if (!FPaths::FileExists(Bundled)) { Bundled = FPaths::ChangeExtension(Bundled, TEXT("jpg")); }
		const FString Scan = Source / TEXT("Scans") / Name + TEXT(".jpg");
		FImage Image;
		if (FPaths::FileExists(Scan) && FImageUtils::LoadImage(*Scan, Image))
		{
			++Scans;
			FImage Old;
			if (Name.EndsWith(TEXT("_BC")) && FImageUtils::LoadImage(*Bundled, Old))
			{
				// Scans come in all brightnesses. Nudge them towards the tone the lighting was set up for.
				const float Want = AverageColour(Old).GetLuminance();
				const float Have = AverageColour(Image).GetLuminance();
				ScanGain.Add(Name.Mid(2, Name.Len() - 5), FMath::Clamp(Want / FMath::Max(Have, 0.01f), 0.5f, 1.6f));
			}
		}
		else if (!FImageUtils::LoadImage(*Bundled, Image))
		{
			Check(false, FString::Printf(TEXT("%s could not be read"), *Name));
			continue;
		}
		if (Image.Format != ERawImageFormat::BGRA8 && Image.Format != ERawImageFormat::G8)
		{
			Image.ChangeFormat(ERawImageFormat::BGRA8, EGammaSpace::sRGB);
		}

		UTexture2D* Texture = Create<UTexture2D>(TEXT("Textures"), Name);
		Texture->PreEditChange(nullptr);
		Texture->Source.Init(Image);
		Texture->SRGB = Kind == TEXT("colour");
		Texture->MaxTextureSize = T->GetIntegerField(TEXT("max"));
		if (Kind == TEXT("normal"))
		{
			Texture->CompressionSettings = TC_Normalmap;
			Texture->LODGroup = TEXTUREGROUP_WorldNormalMap;
		}
		else if (Kind == TEXT("film"))
		{
			Texture->CompressionSettings = TC_BC7;		// fire bands badly in anything coarser
			Texture->LODGroup = TEXTUREGROUP_Effects;
		}
		else if (Kind == TEXT("mask"))
		{
			Texture->CompressionSettings = TC_Masks;
			Texture->LODGroup = TEXTUREGROUP_World;
		}
		else
		{
			Texture->CompressionSettings = TC_Default;
			Texture->LODGroup = TEXTUREGROUP_World;
		}
		if (Name.StartsWith(TEXT("D_")) || Name.StartsWith(TEXT("T_BulletHole")) || Name.StartsWith(TEXT("T_Fx")))
		{
			Texture->AddressX = TA_Clamp;
			Texture->AddressY = TA_Clamp;
		}
		Texture->PostEditChange();
		Made += Save(Texture) ? 1 : 0;
	}
	Check(Made == All.Num(), FString::Printf(TEXT("%d of %d textures"), Made, All.Num()));
	Note(Scans > 0 ? FString::Printf(TEXT("%d downloaded Poly Haven scans are in use"), Scans) : FString(TEXT("Using the bundled surfaces (no downloaded scans found)")));

	for (const TSharedPtr<FJsonValue>& Value : List(TEXT("skies")))
	{
		const FString Name = Value->AsString();
		FImage Sky;
		if (!Check(FImageUtils::LoadImage(*(Source / TEXT("Sky") / Name + TEXT(".hdr")), Sky), Name + TEXT(": photograph loads"))) { continue; }
		if (Sky.Format != ERawImageFormat::RGBA16F) { Sky.ChangeFormat(ERawImageFormat::RGBA16F, EGammaSpace::Linear); }
		UTextureCube* Cube = Create<UTextureCube>(TEXT("Textures"), Name);
		Cube->PreEditChange(nullptr);
		Cube->Source.Init(Sky);			// one wide slice in a cube texture is read as latitude/longitude
		Cube->SRGB = false;
		Cube->CompressionSettings = TC_HDR;
		Cube->LODGroup = TEXTUREGROUP_Skybox;
		Cube->MipGenSettings = TMGS_NoMipmaps;
		Cube->MaxTextureSize = 1024;
		Cube->PostEditChange();
		Check(Save(Cube), Name + TEXT(": cube map"));
	}
	Flush();
}

// Static meshes ----------------------------------------------------------------------------------------------------

static UFbxImportUI* FbxOptions(EFBXImportType Type)
{
	UFbxImportUI* UI = NewObject<UFbxImportUI>();
	UI->bAutomatedImportShouldDetectType = false;
	UI->MeshTypeToImport = Type;
	UI->OriginalImportType = Type;
	UI->bImportAsSkeletal = Type != FBXIT_StaticMesh;
	UI->bImportMesh = Type != FBXIT_Animation;
	UI->bImportAnimations = Type == FBXIT_Animation;
	UI->bImportMaterials = false;
	UI->bImportTextures = false;
	UI->bCreatePhysicsAsset = false;
	// Spelled out, because these otherwise come from whatever the user last ticked in the import window.
	for (UFbxAssetImportData* Data : { (UFbxAssetImportData*)UI->StaticMeshImportData.Get(), (UFbxAssetImportData*)UI->SkeletalMeshImportData.Get(), (UFbxAssetImportData*)UI->AnimSequenceImportData.Get() })
	{
		Data->ImportTranslation = FVector::ZeroVector;
		Data->ImportRotation = FRotator::ZeroRotator;
		Data->ImportUniformScale = 1.f;
		Data->CoordinateSystemPolicy = ECoordinateSystemPolicy::MatchUpAxis;
		Data->bConvertScene = true;
		Data->bForceFrontXAxis = false;
		Data->bConvertSceneUnit = false;
	}
	for (UFbxMeshImportData* Data : { (UFbxMeshImportData*)UI->StaticMeshImportData.Get(), (UFbxMeshImportData*)UI->SkeletalMeshImportData.Get() })
	{
		Data->bTransformVertexToAbsolute = true;
		Data->bBakePivotInVertex = false;
	}
	return UI;
}

static bool BoundsMatch(const FBox& Have, const FJson& Want, FString& Detail)
{
	const FVector Min = ReadVector(Want, TEXT("min"));
	const FVector Max = ReadVector(Want, TEXT("max"));
	const double Slack = 1.0 + 0.002 * (Max - Min).GetMax();
	Detail = FString::Printf(TEXT("[%s to %s], expected [%s to %s]"), *Have.Min.ToCompactString(), *Have.Max.ToCompactString(), *Min.ToCompactString(), *Max.ToCompactString());
	return (Have.Min - Min).GetAbsMax() < Slack && (Have.Max - Max).GetAbsMax() < Slack;
}

/** Everything a model is made from, boiled down to a few letters. If they are the same as last time, so is the model. */
static FString ModelKey(const FString& File, const FJson& Entry)
{
	FString Text;
	const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Text);
	FJsonSerializer::Serialize(Entry.ToSharedRef(), Writer);
	Text += FEngineVersion::Current().ToString();
	Text += TEXT(" import 1");		// put this up when the code below changes what it makes
	return LexToString(FMD5Hash::HashFile(*File)) + FMD5::HashAnsiString(*Text);
}

/** That, and when the finished asset was written: one saved by hand or by another version of the project does not count. */
static FString ModelStamp(const FString& Recipe, const FString& Asset)
{
	return Recipe + FString::Printf(TEXT(" %lld"), IFileManager::Get().GetTimeStamp(*Asset).GetTicks());
}

void FBWSetup::ImportMeshes()
{
	Head(TEXT("Meshes"));

	// Importing is most of the wait, so a model that has not changed since last time is left as it is.
	const FString Notebook = FPaths::ProjectSavedDir() / TEXT("BWModels.txt");
	TMap<FString, FString> Known;
	TArray<FString> Rows;
	FFileHelper::LoadFileToStringArray(Rows, *Notebook);
	for (const FString& Row : Rows)
	{
		FString Who, What;
		if (Row.Split(TEXT(" "), &Who, &What)) { Known.Add(Who, What); }
	}
	auto WriteNotebook = [&Known, &Notebook]()
	{
		TArray<FString> Out;
		for (const TPair<FString, FString>& Pair : Known) { Out.Add(Pair.Key + TEXT(" ") + Pair.Value); }
		FFileHelper::SaveStringArrayToFile(Out, *Notebook);
	};
	TSet<FString> Wanted;
	int32 Kept = 0;
	int32 Fresh = 0;

	for (const TSharedPtr<FJsonValue>& Value : List(TEXT("meshes")))
	{
		const FJson M = Value->AsObject();
		const FString Name = M->GetStringField(TEXT("name"));
		const FString Folder = M->GetStringField(TEXT("folder"));

		const FString Model = Source / TEXT("Meshes") / Name + TEXT(".fbx");
		const FString Asset = FPaths::ProjectContentDir() / Folder / Name + TEXT(".uasset");
		const FString Recipe = ModelKey(Model, M);
		Wanted.Add(Folder + TEXT("/") + Name);
		if (FPaths::FileExists(Asset) && Known.FindRef(Name) == ModelStamp(Recipe, Asset))
		{
			++Kept;
			continue;
		}
		Known.Remove(Name);
		IFileManager::Get().Delete(*Asset, false, true, true);

		UFbxImportUI* UI = FbxOptions(FBXIT_StaticMesh);
		UFbxStaticMeshImportData* Data = UI->StaticMeshImportData;
		Data->bCombineMeshes = true;
		Data->bAutoGenerateCollision = false;
		Data->bGenerateLightmapUVs = false;
		Data->bBuildNanite = false;
		Data->bRemoveDegenerates = true;
		Data->VertexColorImportOption = EVertexColorImportOption::Replace;
		Data->NormalImportMethod = FBXNIM_ImportNormals;
		Data->NormalGenerationMethod = EFBXNormalGenerationMethod::MikkTSpace;
		Data->bImportMeshLODs = false;

		UStaticMesh* Mesh = Cast<UStaticMesh>(ImportFile(Model, Folder, Name, NewObject<UFbxFactory>(), UI));
		if (!Mesh)
		{
			Check(false, Name + TEXT(" imports"));
			continue;
		}
		Mesh->Modify();

		// Materials, matched by the slot names in the model.
		TArray<FString> Lost;
		TArray<FStaticMaterial>& Slots = Mesh->GetStaticMaterials();
		for (FStaticMaterial& Slot : Slots)
		{
			const FString Key = (Slot.ImportedMaterialSlotName.IsNone() ? Slot.MaterialSlotName : Slot.ImportedMaterialSlotName).ToString();
			FString Want = Key;
			if (Name == TEXT("SM_Ground")) { Want = TEXT("MI_Ground"); }
			else if (Name == TEXT("SM_SkyDome")) { Want = TEXT("M_Sky"); }
			else if (Name == TEXT("SM_ContainerFar")) { Want = TEXT("MI_PaintFar"); }
			else if (Name == TEXT("SM_Casing")) { Want = TEXT("MI_Brass"); }
			else if (Name == TEXT("SM_FxTracer")) { Want = TEXT("M_FxTracer"); }
			else if (Name == TEXT("SM_FxQuad")) { Want = TEXT("M_FxSmoke"); }
			else if (Name == TEXT("SM_FxRain")) { Want = TEXT("M_RainFall"); }
			else if (Name.EndsWith(TEXT("Lens"))) { Want = TEXT("MI_Lens") + Name.Mid(3).LeftChop(4); }
			UMaterialInterface* Look = Material(Want);
			if (Look) { Slot.MaterialInterface = Look; }
			else { Lost.Add(Key); }
		}

		// Levels of detail.
		const TArray<TSharedPtr<FJsonValue>>& Lods = M->GetArrayField(TEXT("lods"));
		if (Lods.Num() > 0)
		{
			Mesh->SetNumSourceModels(Lods.Num() + 1);
			Mesh->SetAutoComputeLODScreenSize(false);
			Mesh->GetSourceModel(0).ScreenSize.Default = 1.f;
			for (int32 i = 0; i < Lods.Num(); ++i)
			{
				FStaticMeshSourceModel& Lod = Mesh->GetSourceModel(i + 1);
				Lod.ReductionSettings.TerminationCriterion = EStaticMeshReductionTerimationCriterion::Triangles;
				Lod.ReductionSettings.PercentTriangles = (float)Lods[i]->AsNumber();
				Lod.ReductionSettings.MaxDeviation = 0.f;
				Lod.ScreenSize.Default = i == 0 ? 0.34f : 0.12f;
			}
		}

		// Simple shapes to walk on and into. Bullets test the real triangles.
		Mesh->CreateBodySetup();
		UBodySetup* Body = Mesh->GetBodySetup();
		Body->Modify();
		Body->RemoveSimpleCollision();
		const bool bExact = M->GetBoolField(TEXT("exact"));		// open ground: the shape you see is the shape you walk on
		Body->CollisionTraceFlag = bExact ? CTF_UseComplexAsSimple : CTF_UseSimpleAndComplex;
		for (const TSharedPtr<FJsonValue>& B : M->GetArrayField(TEXT("boxes")))
		{
			const TArray<TSharedPtr<FJsonValue>>& V = B->AsArray();
			FKBoxElem Box(V[3]->AsNumber() * 2.f, V[4]->AsNumber() * 2.f, V[5]->AsNumber() * 2.f);
			Box.Center = FVector(V[0]->AsNumber(), V[1]->AsNumber(), V[2]->AsNumber());
			Box.Rotation = FRotator(0.0, V[6]->AsNumber(), 0.0);
			Body->AggGeom.BoxElems.Add(Box);
		}
		Body->InvalidatePhysicsData();
		Body->CreatePhysicsMeshes();

		const TSharedPtr<FJsonObject>* Sockets = nullptr;
		if (M->TryGetObjectField(TEXT("sockets"), Sockets))
		{
			for (const TCHAR* S : { TEXT("Muzzle"), TEXT("Eject") })
			{
				UStaticMeshSocket* Socket = NewObject<UStaticMeshSocket>(Mesh);
				Socket->SocketName = S;
				Socket->RelativeLocation = ReadVector(*Sockets, S);
				Mesh->AddSocket(Socket);
			}
		}

		Mesh->Build(true);
		Mesh->PostEditChange();
		const bool bSaved = Save(Mesh);

		FString Detail;
		const bool bFits = BoundsMatch(Mesh->GetBoundingBox(), M, Detail);
		const bool bOk = Check(bSaved && bFits && Lost.Num() == 0, FString::Printf(TEXT("%s: %d triangles, %d LODs, %d collision boxes"), *Name, Mesh->GetNumTriangles(0), Mesh->GetNumLODs(), Body->AggGeom.BoxElems.Num()));
		if (!bOk)
		{
			if (!bFits) { Note(TEXT("      size ") + Detail); }
			if (Lost.Num()) { Note(TEXT("      no material for ") + FString::Join(Lost, TEXT(", "))); }
			continue;
		}
		Known.Add(Name, ModelStamp(Recipe, Asset));
		if (++Fresh % 25 == 0) { WriteNotebook(); }		// so that stopping halfway does not waste the first half
	}

	// Models that are no longer part of the game.
	int32 Gone = 0;
	for (const TCHAR* Where : { TEXT("Environment"), TEXT("Vehicles"), TEXT("Glevum"), TEXT("Mont") })
	{
		TArray<FString> Files;
		IFileManager::Get().FindFiles(Files, *(FPaths::ProjectContentDir() / Where / TEXT("SM_*.uasset")), true, false);
		for (const FString& File : Files)
		{
			const FString Name = FPaths::GetBaseFilename(File);
			if (Wanted.Contains(FString(Where) + TEXT("/") + Name)) { continue; }
			Known.Remove(Name);
			Gone += IFileManager::Get().Delete(*(FPaths::ProjectContentDir() / Where / File), false, true, true) ? 1 : 0;
		}
	}
	WriteNotebook();
	if (Kept > 0) { Check(true, FString::Printf(TEXT("%d models are the same as last time and were left alone"), Kept)); }
	if (Gone > 0) { Note(FString::Printf(TEXT("%d old models that nothing uses were removed"), Gone)); }
	Flush();
}

// Characters -------------------------------------------------------------------------------------------------------

FTransform FBWSetup::BoneInModel(const USkeletalMesh* Mesh, FName Bone, const UAnimSequence* Animation) const
{
	const FReferenceSkeleton& Ref = Animation ? Animation->GetSkeleton()->GetReferenceSkeleton() : Mesh->GetRefSkeleton();
	FTransform Out = FTransform::Identity;
	for (int32 i = Ref.FindBoneIndex(Bone); i != INDEX_NONE; i = Ref.GetParentIndex(i))
	{
		FTransform Local = Ref.GetRefBonePose()[i];
		if (Animation) { Animation->GetBoneTransform(Local, FSkeletonPoseBoneIndex(i), FAnimExtractContext(0.0), true); }
		Out = Out * Local;
	}
	return Out;
}

void FBWSetup::MakePhysics(USkeletalMesh* Mesh)
{
	struct FPart { const TCHAR* Bone; const TCHAR* Tip; const TCHAR* Parent; float Radius; float Grow; float Swing; float Twist; };
	// Capsules from each bone to the next. These are also the hit boxes, so the head and body sizes matter.
	static const FPart Parts[] = {
		{ TEXT("pelvis"),     TEXT("spine_01"),   nullptr,            14.5f, 6.f,  0.f,  0.f },
		{ TEXT("spine_01"),   TEXT("spine_02"),   TEXT("pelvis"),     14.f,  4.f,  18.f, 14.f },
		{ TEXT("spine_02"),   TEXT("spine_03"),   TEXT("spine_01"),   15.f,  4.f,  16.f, 12.f },
		{ TEXT("spine_03"),   TEXT("neck"),       TEXT("spine_02"),   16.f,  2.f,  14.f, 10.f },
		{ TEXT("head"),       nullptr,            TEXT("spine_03"),   11.f,  0.f,  34.f, 34.f },
		{ TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("spine_03"),   5.8f,  0.f,  72.f, 40.f },
		{ TEXT("lowerarm_l"), TEXT("hand_l"),     TEXT("upperarm_l"), 4.8f,  4.f,  58.f, 24.f },
		{ TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("spine_03"),   5.8f,  0.f,  72.f, 40.f },
		{ TEXT("lowerarm_r"), TEXT("hand_r"),     TEXT("upperarm_r"), 4.8f,  4.f,  58.f, 24.f },
		{ TEXT("thigh_l"),    TEXT("calf_l"),     TEXT("pelvis"),     8.6f,  0.f,  52.f, 18.f },
		{ TEXT("calf_l"),     TEXT("foot_l"),     TEXT("thigh_l"),    6.6f,  0.f,  48.f, 8.f },
		{ TEXT("foot_l"),     TEXT("toe_l"),      TEXT("calf_l"),     5.f,   5.f,  22.f, 10.f },
		{ TEXT("thigh_r"),    TEXT("calf_r"),     TEXT("pelvis"),     8.6f,  0.f,  52.f, 18.f },
		{ TEXT("calf_r"),     TEXT("foot_r"),     TEXT("thigh_r"),    6.6f,  0.f,  48.f, 8.f },
		{ TEXT("foot_r"),     TEXT("toe_r"),      TEXT("calf_r"),     5.f,   5.f,  22.f, 10.f },
	};

	const FString Name = Mesh->GetName() + TEXT("_Physics");
	UPhysicsAsset* Asset = Create<UPhysicsAsset>(TEXT("Characters"), Name);
	Asset->SetPreviewMesh(Mesh);
	const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
	FString Wrong;

	for (const FPart& P : Parts)
	{
		if (Ref.FindBoneIndex(P.Bone) == INDEX_NONE) { Wrong += FString(P.Bone) + TEXT(" "); continue; }
		const int32 Index = FPhysicsAssetUtils::CreateNewBody(Asset, P.Bone, FPhysAssetCreateParams());
		USkeletalBodySetup* Body = Asset->SkeletalBodySetups[Index];
		Body->Modify();
		Body->AggGeom.EmptyElements();
		Body->CollisionTraceFlag = CTF_UseSimpleAsComplex;
		Body->PhysicsType = PhysType_Default;

		const FTransform Bone = BoneInModel(Mesh, P.Bone, nullptr);
		const FVector From = Bone.GetLocation();
		const FVector To = P.Tip ? BoneInModel(Mesh, P.Tip, nullptr).GetLocation() : From + FVector(0.0, 2.0, 15.0);
		const FVector Along = To - From;

		FKSphylElem Capsule;
		Capsule.Radius = P.Radius;
		Capsule.Length = FMath::Max(1.f, (float)Along.Size() + P.Grow - (P.Tip ? P.Radius * 0.6f : 0.f));
		const FTransform InModel(FQuat::FindBetweenVectors(FVector::UpVector, Along.GetSafeNormal()), (From + To) * 0.5);
		const FTransform InBone = InModel.GetRelativeTransform(Bone);
		Capsule.Center = InBone.GetLocation();
		Capsule.Rotation = InBone.Rotator();
		Body->AggGeom.SphylElems.Add(Capsule);
		Body->DefaultInstance.LinearDamping = 0.15f;
		Body->DefaultInstance.AngularDamping = 1.2f;
		Body->InvalidatePhysicsData();
		Body->CreatePhysicsMeshes();
	}
	Asset->UpdateBodySetupIndexMap();
	Asset->UpdateBoundsBodiesArray();

	for (const FPart& P : Parts)
	{
		if (!P.Parent) { continue; }
		const int32 Index = FPhysicsAssetUtils::CreateNewConstraint(Asset, P.Bone);
		if (!Asset->ConstraintSetup.IsValidIndex(Index)) { Wrong += TEXT("joint "); continue; }
		FConstraintInstance& Joint = Asset->ConstraintSetup[Index]->DefaultInstance;
		Joint.ConstraintBone1 = P.Bone;
		Joint.ConstraintBone2 = P.Parent;

		// Twist happens about X, so X follows the limb.
		const FTransform Child = BoneInModel(Mesh, P.Bone, nullptr);
		const FTransform Parent = BoneInModel(Mesh, P.Parent, nullptr);
		const FVector Along = P.Tip ? (BoneInModel(Mesh, P.Tip, nullptr).GetLocation() - Child.GetLocation()).GetSafeNormal() : FVector::UpVector;
		const FTransform Frame(FRotationMatrix::MakeFromX(Along).ToQuat(), Child.GetLocation());
		Joint.SetRefFrame(EConstraintFrame::Frame1, Frame.GetRelativeTransform(Child));
		Joint.SetRefFrame(EConstraintFrame::Frame2, Frame.GetRelativeTransform(Parent));
		Joint.SetAngularSwing1Limit(ACM_Limited, P.Swing);
		Joint.SetAngularSwing2Limit(ACM_Limited, P.Swing);
		Joint.SetAngularTwistLimit(ACM_Limited, P.Twist);
		Joint.SetDisableCollision(true);
		Asset->ConstraintSetup[Index]->SetDefaultProfile(Joint);
	}
	// Capsules overlap at the joints; without this the body would shake itself apart.
	for (int32 A = 0; A < Asset->SkeletalBodySetups.Num(); ++A)
	{
		for (int32 B = A + 1; B < Asset->SkeletalBodySetups.Num(); ++B) { Asset->DisableCollision(A, B); }
	}

	Mesh->SetPhysicsAsset(Asset);
	Asset->MarkPackageDirty();
	const bool bSaved = Save(Asset);
	Check(bSaved && Wrong.IsEmpty() && Asset->SkeletalBodySetups.Num() == UE_ARRAY_COUNT(Parts), FString::Printf(TEXT("%s: %d hit boxes, %d joints %s"), *Name, Asset->SkeletalBodySetups.Num(), Asset->ConstraintSetup.Num(), *Wrong));
}

void FBWSetup::ImportCharacters()
{
	Head(TEXT("Characters"));
	for (const TSharedPtr<FJsonValue>& Value : List(TEXT("characters")))
	{
		const FJson C = Value->AsObject();
		const FString Name = C->GetStringField(TEXT("name"));
		const FString SkeletonOwner = C->GetStringField(TEXT("skeleton"));

		UFbxImportUI* UI = FbxOptions(FBXIT_SkeletalMesh);
		if (SkeletonOwner != Name)
		{
			const USkeletalMesh* First = Find<USkeletalMesh>(TEXT("Characters"), SkeletonOwner);
			UI->Skeleton = First ? const_cast<USkeleton*>(First->GetSkeleton()) : nullptr;
		}
		UFbxSkeletalMeshImportData* Data = UI->SkeletalMeshImportData;
		Data->bImportMorphTargets = false;
		Data->bUseT0AsRefPose = false;
		Data->bPreserveSmoothingGroups = true;
		Data->bImportMeshLODs = false;
		Data->NormalImportMethod = FBXNIM_ImportNormals;
		Data->NormalGenerationMethod = EFBXNormalGenerationMethod::MikkTSpace;

		USkeletalMesh* Mesh = Cast<USkeletalMesh>(ImportFile(Source / TEXT("Characters") / Name + TEXT(".fbx"), TEXT("Characters"), Name, NewObject<UFbxFactory>(), UI));
		if (!Check(Mesh != nullptr, Name + TEXT(" imports"))) { continue; }

		TArray<FString> Lost;
		TArray<FSkeletalMaterial> Slots = Mesh->GetMaterials();
		for (FSkeletalMaterial& Slot : Slots)
		{
			FString Key = (Slot.ImportedMaterialSlotName.IsNone() ? Slot.MaterialSlotName : Slot.ImportedMaterialSlotName).ToString();
			if (UMaterialInterface* Look = Material(Key)) { Slot.MaterialInterface = Look; }
			else { Lost.Add(Key); }
		}
		Mesh->SetMaterials(Slots);

		if (Name != TEXT("SK_Arms")) { MakePhysics(Mesh); }
		Mesh->PostEditChange();
		USkeleton* Skeleton = Mesh->GetSkeleton();
		const bool bSaved = Save(Mesh) && Skeleton && Save(Skeleton);

		FString Detail;
		const bool bFits = BoundsMatch(Mesh->GetImportedBounds().GetBox(), C, Detail);
		if (!Check(bSaved && bFits && Lost.Num() == 0, FString::Printf(TEXT("%s: %d bones, %d materials"), *Name, Mesh->GetRefSkeleton().GetNum(), Slots.Num())))
		{
			Note(TEXT("      size ") + Detail);
			if (Lost.Num()) { Note(TEXT("      no material for ") + FString::Join(Lost, TEXT(", "))); }
		}
	}
	Flush();

	Head(TEXT("Animation"));
	double Worst = 0.0;
	FString WorstName;
	int32 Good = 0;
	const TArray<TSharedPtr<FJsonValue>>& All = List(TEXT("animations"));
	for (const TSharedPtr<FJsonValue>& Value : All)
	{
		const FJson A = Value->AsObject();
		const FString Name = A->GetStringField(TEXT("name"));
		const USkeletalMesh* Owner = Find<USkeletalMesh>(TEXT("Characters"), A->GetStringField(TEXT("skeleton")));
		if (!Owner || !Owner->GetSkeleton()) { Check(false, Name + TEXT(" has no skeleton to use")); continue; }

		UFbxImportUI* UI = FbxOptions(FBXIT_Animation);
		UI->Skeleton = const_cast<USkeleton*>(Owner->GetSkeleton());
		UFbxAnimSequenceImportData* Data = UI->AnimSequenceImportData;
		Data->AnimationLength = FBXALIT_ExportedTime;
		Data->bUseDefaultSampleRate = false;
		Data->CustomSampleRate = 30;
		Data->bImportBoneTracks = true;
		Data->bImportCustomAttribute = false;
		Data->bRemoveRedundantKeys = false;

		UAnimSequence* Clip = Cast<UAnimSequence>(ImportFile(Source / TEXT("Animation") / Name + TEXT(".fbx"), TEXT("Animation"), Name, NewObject<UFbxFactory>(), UI));
		if (!Clip) { Check(false, Name + TEXT(" imports")); continue; }
		Clip->bEnableRootMotion = false;
		Clip->PostEditChange();
		if (!Save(Clip)) { Check(false, Name + TEXT(" saves")); continue; }

		// The gun is a bone in every clip. If it lands where it was authored, the whole chain came through correctly.
		const FVector Gun = BoneInModel(Owner, TEXT("weapon"), Clip).GetLocation();
		const double Off = FVector::Dist(Gun, ReadVector(A, TEXT("weapon")));
		const double Late = FMath::Abs(Clip->GetPlayLength() - A->GetNumberField(TEXT("length")));
		if (Off > Worst) { Worst = Off; WorstName = Name; }
		if (Off < 1.0 && Late < 0.05) { ++Good; }
		else { Check(false, FString::Printf(TEXT("%s: gun is %.2f cm out (at %s), length %.2f s instead of %.2f s"), *Name, Off, *Gun.ToCompactString(), Clip->GetPlayLength(), A->GetNumberField(TEXT("length")))); }
	}
	Check(Good == All.Num(), FString::Printf(TEXT("%d of %d clips, gun placement within %.2f cm %s"), Good, All.Num(), Worst, *WorstName));
	Flush();
}

// Sound ------------------------------------------------------------------------------------------------------------

void FBWSetup::ImportSounds()
{
	Head(TEXT("Sound"));
	int32 Good = 0;
	const TArray<TSharedPtr<FJsonValue>>& All = List(TEXT("sounds"));
	for (const TSharedPtr<FJsonValue>& Value : All)
	{
		const FJson S = Value->AsObject();
		const FString Name = S->GetStringField(TEXT("name"));
		USoundFactory* Factory = NewObject<USoundFactory>();
		Factory->bAutoCreateCue = false;
		Factory->SuppressImportDialogs();
		USoundWave* Wave = Cast<USoundWave>(ImportFile(Source / TEXT("Audio") / Name + TEXT(".wav"), TEXT("Audio"), Name, Factory, nullptr));
		if (!Wave) { Check(false, Name + TEXT(" imports")); continue; }
		Wave->bLooping = S->GetBoolField(TEXT("loop"));
		Good += Save(Wave) ? 1 : 0;
	}
	Check(Good == All.Num(), FString::Printf(TEXT("%d of %d sounds"), Good, All.Num()));
	Flush();
}
