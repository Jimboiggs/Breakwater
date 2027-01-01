#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "GameFramework/Actor.h"
#include "BWBomb.generated.h"

class ABWCharacter;
class ABWPoint;
class UPointLightComponent;
class UStaticMeshComponent;

UENUM()
enum class EBWBombStage : uint8
{
	Carried,
	Dropped,
	Planted,
	Defused,
	Blown
};

/** Where it is and what has become of it, as everybody needs to know it. */
USTRUCT()
struct FBWBombState
{
	GENERATED_BODY()

	UPROPERTY() EBWBombStage Stage = EBWBombStage::Dropped;
	UPROPERTY() TObjectPtr<ABWCharacter> Carrier = nullptr;
	UPROPERTY() FVector_NetQuantize10 At = FVector::ZeroVector;
	UPROPERTY() float Yaw = 0.f;
	UPROPERTY() int32 Site = -1;
	UPROPERTY() float Boom = 0.f;			// when it goes off, by the host's clock
};

/** The bomb in search and destroy. One attacker carries it, on their back; anyone else on that side can pick it up if they fall. */
UCLASS()
class BREAKWATER_API ABWBomb : public AActor
{
	GENERATED_BODY()

public:
	ABWBomb();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	EBWBombStage GetStage() const { return State.Stage; }
	bool IsPlanted() const { return State.Stage == EBWBombStage::Planted; }
	ABWCharacter* GetCarrier() const { return State.Stage == EBWBombStage::Carried ? State.Carrier.Get() : nullptr; }
	/** Which site it is planted at, or -1. */
	int32 GetSite() const { return State.Site; }
	/** Where to go to find it. */
	FVector GetPlace() const;
	/** Seconds before it goes off, once it is planted. */
	float GetTimeLeft() const;

	bool CanPlant(const ABWCharacter* Who) const;
	bool CanDefuse(const ABWCharacter* Who) const;

	// ---- On the host
	void GiveTo(ABWCharacter* Who);
	void Plant(ABWCharacter* Who);
	void Defuse(ABWCharacter* Who);
	/** Everybody goes home. */
	void Retire() { bRetired = true; }

	static constexpr float FuseTime = 40.f;

private:
	void Drop(const FVector& From, float Yaw);
	void Show();
	const ABWPoint* SiteUnder(const ABWCharacter* Who) const;
	UFUNCTION() void OnRep_State() { Show(); }

	UPROPERTY(VisibleAnywhere, Category = "Breakwater") TObjectPtr<UStaticMeshComponent> Shell;
	UPROPERTY(VisibleAnywhere, Category = "Breakwater") TObjectPtr<UPointLightComponent> Lamp;
	UPROPERTY(ReplicatedUsing = OnRep_State) FBWBombState State;
	float NextBeep = 0.f;
	float LampUntil = 0.f;
	bool bRetired = false;
};
