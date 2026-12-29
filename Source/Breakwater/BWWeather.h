#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BWTypes.h"
#include "BWWeather.generated.h"

class APostProcessVolume;
class UAudioComponent;
class UDecalComponent;
class UDirectionalLightComponent;
class UExponentialHeightFogComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class USkyLightComponent;
class USoundWave;
class UStaticMeshComponent;
class UTexture2D;
class UTextureCube;

/**
 * Night and rain. The maps are built for one time of day, and this changes the sun, sky, air and camera while a match is on, then puts them back.
 * Everybody runs their own, going by the match options, so nothing here travels over the network.
 *
 * Rain has to know where the roofs are. When a wet match starts, a grid of lines is dropped on the map from above, and where each one lands goes into a small texture.
 * The falling drops, the wet ground and the sound all read that.
 */
UCLASS()
class BREAKWATER_API ABWWeather : public AActor
{
	GENERATED_BODY()

public:
	ABWWeather();
	virtual void Tick(float DeltaSeconds) override;

private:
	/** How the map was before we touched it. */
	struct FAsMade
	{
		FRotator SunWay = FRotator::ZeroRotator;
		FLinearColor SunColour = FLinearColor::White;
		float SunPower = 0.f;
		float SunWidth = 0.5f;
		float SkyPower = 1.f;
		FLinearColor SkyColour = FLinearColor::White;
		FLinearColor Lower = FLinearColor::Black;
		float FogDensity = 0.f;
		float FogStart = 0.f;
		FLinearColor FogColour = FLinearColor::Black;
		FLinearColor FogGlow = FLinearColor::Black;
		float Darkest = 0.f;
		float Brightest = 0.f;
		float Bias = 0.f;
		float Background = 1.f;
		/** Some maps are set at night to begin with. */
		bool IsDark() const { return SunPower < 1.f; }
	};

	void FindLights();
	void Apply(EBWSky Want);
	void PutBack();
	void PutLamps();
	void TakeLamps();
	void StartRain();
	void StopRain();
	void ReadRoofs();
	void FinishRoofs();
	void UpdateRain(float DeltaSeconds);
	void UpdateThunder(float DeltaSeconds);
	/** The highest thing at a place, as far as the grid knows. */
	float RoofAt(double X, double Y) const;
	UMaterialInstanceDynamic* MakeWet(const TCHAR* Name);

	UPROPERTY() TObjectPtr<UDirectionalLightComponent> Sun;
	UPROPERTY() TObjectPtr<USkyLightComponent> SkyLight;
	UPROPERTY() TObjectPtr<UExponentialHeightFogComponent> Fog;
	UPROPERTY() TObjectPtr<APostProcessVolume> Look;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Dome;
	UPROPERTY() TObjectPtr<UAudioComponent> Background;
	UPROPERTY() TObjectPtr<UMaterialInterface> DomeAsMade;
	UPROPERTY() TObjectPtr<UTextureCube> CubeAsMade;
	UPROPERTY() TArray<TObjectPtr<AActor>> Lamps;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Falling;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Rings;
	UPROPERTY() TArray<TObjectPtr<UDecalComponent>> Wet;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> FallLook;
	UPROPERTY() TObjectPtr<UTexture2D> Roof;
	UPROPERTY() TObjectPtr<UAudioComponent> OpenSound;
	UPROPERTY() TObjectPtr<UAudioComponent> RoofSound;
	UPROPERTY() TArray<TObjectPtr<USoundWave>> Thunder;

	FAsMade AsMade;
	bool bFound = false;
	EBWSky Now = EBWSky::Usual;

	// The grid of roof heights.
	FIntPoint Cells = FIntPoint::ZeroValue;
	FVector2D Corner = FVector2D::ZeroVector;
	FVector2D Cell = FVector2D(40.0, 40.0);
	TArray<float> Heights;
	int32 NextCell = INDEX_NONE;		// the one to look at next, or none when it is finished
	int32 NextRing = 0;
	float Cover = 0.f;					// 0 out in it, 1 well inside
	float ThunderIn = 20.f;
	float Flash = 0.f;
};
