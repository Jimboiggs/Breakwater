#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "UObject/Package.h"
#include "UObject/UObjectGlobals.h"

class UAnimSequence;
class UFactory;
class UMaterial;
class UMaterialInstanceConstant;
class UMaterialInterface;
class USkeletalMesh;
class UStaticMesh;
class UTexture;

DECLARE_LOG_CATEGORY_EXTERN(LogBWSetup, Log, All);

using FJson = TSharedPtr<FJsonObject>;

/** Shared state for one run of the content build. */
class FBWSetup
{
public:
	bool Load();

	void ImportTextures();
	void BuildMaterials();
	void ImportMeshes();
	void ImportCharacters();
	void ImportSounds();
	void BuildMaps();
	void CheckShaders();

	// Report -------------------------------------------------------------------------------------------------
	void Head(const FString& Text);
	void Note(const FString& Text);
	bool Check(bool bOk, const FString& Text);		// writes PASS or FAIL
	void Flush() const;
	int32 Failures = 0;
	int32 Passes = 0;

private:
	void BuildMap(const FJson& Level);

	// Helpers ------------------------------------------------------------------------------------------------
	const TArray<TSharedPtr<FJsonValue>>& List(const TCHAR* Name) const;
	bool Save(UObject* Asset);
	template <typename T> T* Find(const FString& Folder, const FString& Name) const { return LoadObject<T>(nullptr, *FString::Printf(TEXT("/Game/%s/%s.%s"), *Folder, *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet); }
	template <typename T> T* Create(const FString& Folder, const FString& Name) const
	{
		UPackage* Package = CreatePackage(*FString::Printf(TEXT("/Game/%s/%s"), *Folder, *Name));
		Package->FullyLoad();
		return NewObject<T>(Package, *Name, RF_Public | RF_Standalone);
	}
	UObject* ImportFile(const FString& File, const FString& Folder, const FString& Name, UFactory* Factory, UObject* Options);
	UTexture* Texture(const FString& Name) const;
	UMaterialInterface* Material(const FString& Name) const;
	UMaterialInstanceConstant* Instance(const FString& Name, const FString& Parent, const TMap<FString, float>& Scalars, const TMap<FString, FLinearColor>& Colours, const TMap<FString, FString>& Textures);
	void MakePhysics(USkeletalMesh* Mesh);
	FTransform BoneInModel(const USkeletalMesh* Mesh, FName Bone, const UAnimSequence* Animation) const;

	FString Source;
	FJson Manifest;
	TArray<FString> Lines;
	TArray<TWeakObjectPtr<UMaterial>> Masters;
	TMap<FString, float> ScanGain;					// keeps downloaded scans as bright as the textures they replace
	mutable int32 MissingTextures = 0;
};

inline FVector ReadVector(const FJson& Object, const TCHAR* Name)
{
	const TArray<TSharedPtr<FJsonValue>>& A = Object->GetArrayField(Name);
	return FVector(A[0]->AsNumber(), A[1]->AsNumber(), A[2]->AsNumber());
}

inline FLinearColor ReadColour(const FJson& Object, const TCHAR* Name) { return FLinearColor(ReadVector(Object, Name)); }
