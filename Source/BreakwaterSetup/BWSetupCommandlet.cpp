#include "BWSetupCommandlet.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "BWSetup.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Misc/EngineVersion.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RHI.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/SavePackage.h"

DEFINE_LOG_CATEGORY(LogBWSetup);

UBWSetupCommandlet::UBWSetupCommandlet()
{
	IsClient = false;
	IsServer = false;
	IsEditor = true;
	LogToConsole = true;
	ShowErrorCount = false;
}

int32 UBWSetupCommandlet::Main(const FString& Params)
{
	// Older, synchronous importers. They do not need a running editor window.
	for (const TCHAR* Name : { TEXT("Interchange.FeatureFlags.Import.FBX"), TEXT("Interchange.FeatureFlags.Import.Enable") })
	{
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name)) { Var->Set(false, ECVF_SetByCode); }
	}

	FBWSetup Setup;
	if (!Setup.Load()) { Setup.Flush(); return 1; }

	const bool bMapOnly = FParse::Param(*Params, TEXT("MapOnly"));
	if (!bMapOnly)
	{
		Setup.ImportTextures();
		Setup.BuildMaterials();
		Setup.ImportMeshes();
		Setup.ImportCharacters();
		Setup.ImportSounds();
	}
	Setup.BuildMaps();
	Setup.CheckShaders();

	Setup.Head(TEXT("Result"));
	Setup.Note(FString::Printf(TEXT("%d checks passed, %d failed"), Setup.Passes, Setup.Failures));
	Setup.Flush();
	return Setup.Failures == 0 ? 0 : 2;
}

bool FBWSetup::Load()
{
	Lines.Add(TEXT("Breakwater setup report"));
	Lines.Add(FString::Printf(TEXT("Engine %s, graphics %s, %s"), *FEngineVersion::Current().ToString(), *GRHIAdapterName, FApp::CanEverRender() ? TEXT("rendering on") : TEXT("rendering off")));
	Source = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("SourceArt"));

	FString Text;
	if (!Check(FFileHelper::LoadFileToString(Text, *(Source / TEXT("manifest.json"))), TEXT("SourceArt/manifest.json found"))) { return false; }
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
	return Check(FJsonSerializer::Deserialize(Reader, Manifest) && Manifest.IsValid(), TEXT("Manifest reads"));
}

const TArray<TSharedPtr<FJsonValue>>& FBWSetup::List(const TCHAR* Name) const
{
	return Manifest->GetArrayField(Name);
}

bool FBWSetup::Save(UObject* Asset)
{
	if (!Asset) { return false; }
	UPackage* Package = Asset->GetPackage();
	Package->MarkPackageDirty();
	FAssetRegistryModule::AssetCreated(Asset);

	const FString Extension = Asset->IsA<UWorld>() ? FPackageName::GetMapPackageExtension() : FPackageName::GetAssetPackageExtension();
	const FString File = FPackageName::LongPackageNameToFilename(Package->GetName(), Extension);
	FSavePackageArgs Args;
	Args.TopLevelFlags = RF_Public | RF_Standalone;
	Args.SaveFlags = SAVE_NoError;
	Args.Error = GWarn;
	const bool bOk = UPackage::SavePackage(Package, Asset, *File, Args);
	if (!bOk) { UE_LOG(LogBWSetup, Error, TEXT("Could not save %s"), *File); }
	return bOk;
}

void FBWSetup::Head(const FString& Text)
{
	Lines.Add(FString());
	Lines.Add(TEXT("== ") + Text);
	UE_LOG(LogBWSetup, Display, TEXT("== %s"), *Text);
}

void FBWSetup::Note(const FString& Text)
{
	Lines.Add(TEXT("       ") + Text);
	UE_LOG(LogBWSetup, Display, TEXT("%s"), *Text);
}

bool FBWSetup::Check(bool bOk, const FString& Text)
{
	Lines.Add((bOk ? TEXT("PASS   ") : TEXT("FAIL   ")) + Text);
	if (bOk) { ++Passes; UE_LOG(LogBWSetup, Display, TEXT("PASS %s"), *Text); }
	else { ++Failures; UE_LOG(LogBWSetup, Warning, TEXT("FAIL %s"), *Text); }
	return bOk;
}

void FBWSetup::Flush() const
{
	FFileHelper::SaveStringArrayToFile(Lines, *(FPaths::ProjectDir() / TEXT("SetupReport.txt")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}
