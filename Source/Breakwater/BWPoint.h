#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BWTypes.h"
#include "BWPoint.generated.h"

class ABWCharacter;
class UStaticMeshComponent;

/** One of the three places worth holding in Domination. Stand at it to take it. */
UCLASS()
class BREAKWATER_API ABWPoint : public AActor
{
	GENERATED_BODY()

public:
	ABWPoint();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	void SetLetter(int32 InLetter) { Letter = InLetter; }
	int32 GetLetter() const { return Letter; }
	const TCHAR* GetLabel() const { return Letter == 0 ? TEXT("A") : Letter == 1 ? TEXT("B") : TEXT("C"); }
	/** Whose it is, or BWTeam::None. */
	int32 GetHolder() const { return Holder; }
	/** 1 is entirely Home's, -1 entirely Away's. */
	float GetGrip() const { return Grip; }
	/** The side it is moving towards right now, or BWTeam::None. */
	int32 GetTaker() const { return Taker; }
	bool IsContested() const { return bContested; }
	int32 CountOf(int32 Team) const { return Team == BWTeam::Home ? There[0] : Team == BWTeam::Away ? There[1] : 0; }
	bool Covers(const ABWCharacter* Who) const;

	static constexpr float Radius = 340.f;
	static constexpr float SecondsPerHalf = 4.5f;		// for one person, from theirs to nobody's or from nobody's to yours

private:
	void Show();

	UPROPERTY(VisibleAnywhere, Category = "Breakwater") TObjectPtr<UStaticMeshComponent> Pole;
	UPROPERTY(VisibleAnywhere, Category = "Breakwater") TObjectPtr<UStaticMeshComponent> Cloth;
	int32 Letter = 0;
	int32 Holder = BWTeam::None;
	int32 Taker = BWTeam::None;
	float Grip = 0.f;
	int32 There[2] = {};
	bool bContested = false;
};
