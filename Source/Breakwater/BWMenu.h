#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"

class ABWPlayerController;
struct FBWDraw;

enum class EBWMenuPage : uint8
{
	Main,
	Match,
	Settings,
	Graphics,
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

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1920.0, 1080.0); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply OnAnalogValueChanged(const FGeometry& MyGeometry, const FAnalogInputEvent& InAnalogInputEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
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
	};

	void Build();
	void Go(EBWMenuPage InPage);
	void Back();
	void Move(int32 Direction);
	void Activate();
	void Adjust(int32 Direction);
	void Click(bool bSelect) const;
	int32 ItemAt(const FGeometry& Geometry, const FVector2D& ScreenPosition) const;
	bool IsFront() const { return Page == EBWMenuPage::Main || Page == EBWMenuPage::Match; }
	float RowHeight() const { return Page == EBWMenuPage::Graphics ? 39.f : Page == EBWMenuPage::Settings ? 46.f : IsFront() ? 41.5f : 47.f; }
	float ListTop() const { return Page == EBWMenuPage::Results ? 800.f : Page == EBWMenuPage::Graphics ? 206.f : Page == EBWMenuPage::Settings ? 236.f : IsFront() ? 368.f : 380.f; }
	void PaintControls(FBWDraw& D) const;
	void PaintMapCard(FBWDraw& D, const ABWPlayerController& Player) const;
	void LoadPictures();

	TWeakObjectPtr<ABWPlayerController> Owner;
	TArray<FItem> Items;
	TArray<TSharedPtr<FSlateBrush>> Pictures;		// one per map, from Content/UI
	EBWMenuPage Page = EBWMenuPage::Main;
	EBWMenuPage Parent = EBWMenuPage::Main;
	int32 Selected = 0;
	bool bGamepad = false;
	double StickRepeat = 0.0;
	double OpenedAt = 0.0;
};
