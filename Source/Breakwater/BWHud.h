#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"

class ABWGameState;
class ABWPlayerController;
class ABWRing;
struct FBWDraw;

/** The in-game HUD, painted directly: crosshair, hit markers, ammo, radar, kill feed, scoreboard and scope. */
class SBWHud : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SBWHud) {}
		SLATE_ARGUMENT(TWeakObjectPtr<ABWPlayerController>, Owner)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1920.0, 1080.0); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

	/** Shared with the results screen. */
	/** The side you are on. Alone that is always the first; with friends it can be either. */
	static int32 MySide(const ABWPlayerController& Player);
	static void PaintStandings(FBWDraw& D, const ABWPlayerController& Player, float X, float Y, float W, float MaxHeight);
	/** 1ST, 22ND, 13TH. */
	static FString Ordinal(int32 Number);

private:
	void PaintVitals(FBWDraw& D, const ABWPlayerController& Player) const;
	void PaintCrosshair(FBWDraw& D, const ABWPlayerController& Player) const;
	void PaintScope(FBWDraw& D) const;
	void PaintAmmo(FBWDraw& D, const ABWPlayerController& Player) const;
	void PaintScore(FBWDraw& D, const ABWPlayerController& Player) const;
	void PaintRadar(FBWDraw& D, const ABWPlayerController& Player) const;
	void PaintMap(FBWDraw& D, const ABWPlayerController& Player) const;
	void PaintFeed(FBWDraw& D, const ABWPlayerController& Player) const;
	void PaintNames(FBWDraw& D, const ABWPlayerController& Player) const;
	void PaintGrenades(FBWDraw& D, const ABWPlayerController& Player) const;
	void PaintSenses(FBWDraw& D, const ABWPlayerController& Player) const;
	void PaintRiding(FBWDraw& D, const ABWPlayerController& Player) const;
	void PaintDeath(FBWDraw& D, const ABWPlayerController& Player) const;
	void PaintStory(FBWDraw& D, const ABWPlayerController& Player) const;
	void PaintPoints(FBWDraw& D, const ABWPlayerController& Player) const;
	static FString Brief(const ABWGameState& Mode, int32 Us);
	// ---- In BWHudMore.cpp
	/** Something in the world, on the screen. False if it is behind you, in which case Out is at the edge. */
	static bool Place(const FBWDraw& D, const ABWPlayerController& Player, const FVector& Where, FVector2D& Out, float& OutMetres);
	void PaintBomb(FBWDraw& D, const ABWPlayerController& Player) const;
	void PaintRound(FBWDraw& D, const ABWPlayerController& Player) const;
	void PaintPings(FBWDraw& D, const ABWPlayerController& Player) const;
	void PaintUse(FBWDraw& D, const ABWPlayerController& Player) const;
	void PaintWatching(FBWDraw& D, const ABWPlayerController& Player) const;
	void PaintReplay(FBWDraw& D, const ABWPlayerController& Player) const;
	// ---- In BWHudRoyale.cpp
	/** How many are left, what the ring is doing and what you are wearing. */
	void PaintRoyale(FBWDraw& D, const ABWPlayerController& Player) const;
	/** Names over what is lying about, and the gun you could pick up. */
	void PaintLoot(FBWDraw& D, const ABWPlayerController& Player) const;
	/** The ring as it is and where it will stop, on a map. At turns a place in the world into one on the screen, and only what is within Reach of Near is drawn. */
	static void PaintRing(FBWDraw& D, const ABWRing& Ring, TFunctionRef<FVector2D(const FVector2D&)> At, const FVector2D& Near, double Reach, float Thick);
	void PaintRewards(FBWDraw& D, const ABWPlayerController& Player) const;
	void PaintNotices(FBWDraw& D, const ABWPlayerController& Player) const;
	void PaintRange(FBWDraw& D, const ABWPlayerController& Player) const;

	TWeakObjectPtr<ABWPlayerController> Owner;
	mutable float SmoothedFrame = 0.016f;
	TSharedPtr<FSlateBrush> Overhead;		// this level from above, for the full-screen map
};
