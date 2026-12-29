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
	Gameplay,		// this and the next four are what is under Options
	Controls,
	Graphics,
	Display,
	Audio,
	Keep,			// "is this readable?" after changing the screen
	Buttons,		// every one of them, under Controls
	Pause,
	Results,
	Loading,
	Online,
	Joining,
	Waiting,		// in somebody else's match, before it starts
	Basics,			// how to play
	Speed			// what the frame rate test found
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
	/** Opens a page one level down from the one that is up. */
	void Jump(EBWMenuPage InPage) { Go(InPage); }
	/** Just filling in time, so it can go away by itself when a match starts. */
	bool IsHolding() const { return Parent == EBWMenuPage::Waiting || Parent == EBWMenuPage::Joining || Parent == EBWMenuPage::Results || Parent == EBWMenuPage::Loading; }
	/** Called every frame by the player controller, paused or not. */
	void Update();

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1920.0, 1080.0); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply OnKeyChar(const FGeometry& MyGeometry, const FCharacterEvent& InCharacterEvent) override;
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
		FString* Text = nullptr;			// rows you type in only
		int32 Longest = 0;
	};

	void Build();
	/** Builds the page again without losing the place, for when one row changes the others. */
	void Rebuild();
	FString* Typing() const { return Items.IsValidIndex(Selected) ? Items[Selected].Text : nullptr; }
	void Type(const FString& More);
	/** Going back up puts the highlight where it was. */
	void Go(EBWMenuPage InPage, bool bUp = false);
	void Back();
	/** The page that Back leads to. */
	EBWMenuPage Above() const;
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
	float RowHeight() const { return IsFront() ? FMath::Min(38.8f, 586.f / FMath::Max(1, Items.Num())) : 46.f; }
	float ListTop() const { return Page == EBWMenuPage::Results ? 800.f : Page == EBWMenuPage::Career ? 852.f : Page == EBWMenuPage::Basics ? 880.f : Page == EBWMenuPage::Speed ? 800.f : Page == EBWMenuPage::Options ? 236.f : Page == EBWMenuPage::Graphics ? 206.f : Page == EBWMenuPage::Gameplay || Page == EBWMenuPage::Controls || Page == EBWMenuPage::Audio || Page == EBWMenuPage::Display || Page == EBWMenuPage::Online ? 236.f : IsFront() ? 368.f : 380.f; }
	void PaintControls(FBWDraw& D) const;
	void PaintCareer(FBWDraw& D) const;
	void PaintBasics(FBWDraw& D, bool bPad) const;
	void PaintSpeed(FBWDraw& D) const;
	void PaintOnline(FBWDraw& D, const ABWPlayerController& Player) const;
	void PaintMapCard(FBWDraw& D, const ABWPlayerController& Player) const;
	void LoadPictures();

	TWeakObjectPtr<ABWPlayerController> Owner;
	TArray<FItem> Items;
	TArray<TSharedPtr<FSlateBrush>> Pictures;		// one per map, from Content/UI
	EBWMenuPage Page = EBWMenuPage::Main;
	EBWMenuPage Parent = EBWMenuPage::Main;
	int32 Selected = 0;
	TMap<EBWMenuPage, int32> Kept;		// where the highlight was on each page
	bool bFirst = false;				// how to play has come up by itself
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
	double MovedAt = 0.0;				// when the highlight last moved
	mutable TArray<FString> Doors;		// addresses friends can type, looked up now and then
	mutable double DoorsAt = -100.0;
};
