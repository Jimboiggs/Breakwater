#pragma once

#include "CoreMinimal.h"
#include "GenericPlatform/GenericWindow.h"
#include "Widgets/SLeafWidget.h"

class ABWPlayerController;
struct FBWDraw;

enum class EBWMenuPage : uint8
{
	Main,
	Match,
	Options,
	Career,
	Settings,
	Graphics,
	Display,
	Keep,			// "is this readable?" after changing the screen
	Controls,
	Pause,
	Results,
	Loading
};

/** One menu for everything, driven the same way by mouse, keyboard or controller. */
class SBWMenu : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SBWMenu) {}
		SLATE_ARGUMENT(TWeakObjectPtr<ABWPlayerController>, Owner)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	void Open(EBWMenuPage InPage);
	void Close();
	/** Called every frame by the player controller, paused or not. */
	void Update();

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1920.0, 1080.0); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply OnAnalogValueChanged(const FGeometry& MyGeometry, const FAnalogInputEvent& InAnalogInputEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;

private:
	struct FItem
	{
		FString Label;
		FString Hint;
		TFunction<FString()> Value;
		TFunction<void()> Activate;
		TFunction<void(int32)> Adjust;
		TFunction<float()> Filled;			// sliders only: how full the bar is, 0 to 1
		TFunction<void(float)> Fill;
	};

	void Build();
	/** Going back up puts the highlight where it was. */
	void Go(EBWMenuPage InPage, bool bUp = false);
	void Back();
	void Move(int32 Direction);
	void Activate();
	void Adjust(int32 Direction);
	void Click(bool bSelect) const;
	int32 ItemAt(const FGeometry& Geometry, const FVector2D& ScreenPosition) const;
	/** Which arrow of a row the mouse is on: -1 down, 1 up, 0 neither. */
	int32 WayAt(const FGeometry& Geometry, const FVector2D& ScreenPosition, int32 Row) const;
	/** Where the mouse is along a slider's bar. False if this row has no bar, or the mouse is somewhere else on it. */
	bool BarAt(const FGeometry& Geometry, const FVector2D& ScreenPosition, int32 Row, bool bAnywhere, float& OutFraction) const;
	void TryScreen();
	void KeepScreen(bool bKeep);
	FIntPoint NearestSize() const;
	bool IsFront() const { return Page == EBWMenuPage::Main || Page == EBWMenuPage::Match; }
	float RowHeight() const { return IsFront() ? 38.8f : 46.f; }
	float ListTop() const { return Page == EBWMenuPage::Results ? 800.f : Page == EBWMenuPage::Career ? 852.f : Page == EBWMenuPage::Options ? 236.f : Page == EBWMenuPage::Graphics ? 206.f : Page == EBWMenuPage::Settings || Page == EBWMenuPage::Display ? 236.f : IsFront() ? 368.f : 380.f; }
	void PaintControls(FBWDraw& D) const;
	void PaintCareer(FBWDraw& D) const;
	void PaintMapCard(FBWDraw& D, const ABWPlayerController& Player) const;
	void LoadPictures();

	TWeakObjectPtr<ABWPlayerController> Owner;
	TArray<FItem> Items;
	TArray<TSharedPtr<FSlateBrush>> Pictures;		// one per map, from Content/UI
	EBWMenuPage Page = EBWMenuPage::Main;
	EBWMenuPage Parent = EBWMenuPage::Main;
	int32 Selected = 0;
	TMap<EBWMenuPage, int32> Kept;		// where the highlight was on each page
	bool bSure = false;					// one more press clears the career numbers
	int32 Dragging = INDEX_NONE;		// the slider the mouse has hold of
	bool bGamepad = false;
	// The display page collects a choice, and nothing happens until it is applied.
	EWindowMode::Type WantedWay = EWindowMode::WindowedFullscreen;
	FIntPoint WantedSize = FIntPoint::ZeroValue;
	EWindowMode::Type LastWay = EWindowMode::WindowedFullscreen;
	FIntPoint LastSize = FIntPoint::ZeroValue;
	TArray<FIntPoint> Sizes;
	double KeepUntil = 0.0;
	double StickRepeat = 0.0;
	double OpenedAt = 0.0;
};
