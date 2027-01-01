#pragma once

#include "CoreMinimal.h"
#include "BWSettings.h"
#include "Brushes/SlateDynamicImageBrush.h"
#include "Fonts/CompositeFont.h"
#include "Fonts/FontMeasure.h"
#include "Fonts/SlateFontInfo.h"
#include "Framework/Application/SlateApplication.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Misc/Paths.h"
#include "Rendering/DrawElements.h"
#include "Rendering/RenderingCommon.h"
#include "Styling/CoreStyle.h"

/** Small painter shared by the HUD and the menus. Coordinates are on a 1080-high canvas whatever the screen size. */
struct FBWDraw
{
	const FGeometry& Geometry;
	FSlateWindowElementList& Out;
	int32& Layer;
	float Scale;
	float Width;
	float Left = 0.f;			// the part of the screen the HUD keeps to; the whole width unless Narrow says otherwise
	float Right;
	float Alpha = 1.f;

	FBWDraw(const FGeometry& InGeometry, FSlateWindowElementList& InOut, int32& InLayer)
		: Geometry(InGeometry), Out(InOut), Layer(InLayer)
		, Scale((float)InGeometry.GetLocalSize().Y / 1080.f)
		, Width(Scale > 0.f ? (float)InGeometry.GetLocalSize().X / Scale : 1920.f)
		, Right(Width)
	{
	}
	/** Brings the edges in on very wide screens, so the corners of the HUD stay where you can see them. */
	void Narrow(float Ratio)
	{
		const float Wide = FMath::Min(Width, 1080.f * Ratio);
		Left = (Width - Wide) * 0.5f;
		Right = Width - Left;
	}

	static FSlateFontInfo Font(bool bBold, float Size)
	{
		auto Load = [](const TCHAR* File) -> TSharedPtr<const FCompositeFont>
		{
			const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("UI") / File);
			return FPaths::FileExists(Path) ? MakeShared<FStandaloneCompositeFont>(FName(File), Path, EFontHinting::Default, EFontLoadingPolicy::LazyLoad) : TSharedPtr<FStandaloneCompositeFont>();
		};
		static const TSharedPtr<const FCompositeFont> Bold = Load(TEXT("BarlowCondensed-SemiBold.ttf"));
		static const TSharedPtr<const FCompositeFont> Regular = Load(TEXT("BarlowCondensed-Medium.ttf"));
		const TSharedPtr<const FCompositeFont>& Face = bBold ? Bold : Regular;
		const float Points = FMath::Max(1.f, Size);
		return Face ? FSlateFontInfo(Face, Points) : FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Points);
	}

	FLinearColor Tint(FLinearColor C) const
	{
		C.A *= Alpha;
		return C;
	}
	FPaintGeometry Box(float X, float Y, float W, float H) const
	{
		return Geometry.ToPaintGeometry(FVector2f(W * Scale, H * Scale), FSlateLayoutTransform(FVector2f(X * Scale, Y * Scale)));
	}
	void Rect(float X, float Y, float W, float H, const FLinearColor& C)
	{
		FSlateDrawElement::MakeBox(Out, Layer, Box(X, Y, W, H), FCoreStyle::Get().GetBrush("WhiteBrush"), ESlateDrawEffect::None, Tint(C));
	}
	void Image(const FSlateBrush* Brush, float X, float Y, float W, float H, float Opacity = 1.f)
	{
		if (Brush) { FSlateDrawElement::MakeBox(Out, Layer, Box(X, Y, W, H), Brush, ESlateDrawEffect::None, Tint(FLinearColor(1.f, 1.f, 1.f, Opacity))); }
	}
	void Gradient(float X, float Y, float W, float H, const FLinearColor& A, const FLinearColor& B, bool bHorizontal)
	{
		TArray<FSlateGradientStop> Stops;
		Stops.Add(FSlateGradientStop(FVector2f::ZeroVector, Tint(A)));
		Stops.Add(FSlateGradientStop(FVector2f(W * Scale, H * Scale), Tint(B)));
		// Slate names the axis the stripes run along, not the axis the colour changes along.
		FSlateDrawElement::MakeGradient(Out, Layer, Box(X, Y, W, H), Stops, bHorizontal ? Orient_Vertical : Orient_Horizontal);
	}
	void Line(const FVector2D& A, const FVector2D& B, const FLinearColor& C, float Thickness = 2.f)
	{
		TArray<FVector2f> Points = { FVector2f(A * Scale), FVector2f(B * Scale) };
		FSlateDrawElement::MakeLines(Out, Layer, Geometry.ToPaintGeometry(), Points, ESlateDrawEffect::None, Tint(C), true, FMath::Max(1.f, Thickness * Scale));
	}
	FVector2D Measure(const FString& Text, float Size, bool bBold = true) const
	{
		const TSharedRef<FSlateFontMeasure> Service = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
		return FVector2D(Service->Measure(Text, Font(bBold, Size * Scale))) / FMath::Max(Scale, 0.01f);
	}
	/** Align: 0 left, 0.5 centre, 1 right. */
	void Text(const FString& Text, float X, float Y, float Size, const FLinearColor& C, float Align = 0.f, bool bBold = true, bool bShadow = true)
	{
		if (Text.IsEmpty()) { return; }
		const FSlateFontInfo Info = Font(bBold, Size * Scale);
		const float W = Align > 0.f ? (float)Measure(Text, Size, bBold).X : 0.f;
		const float Start = X - W * Align;
		if (bShadow) { FSlateDrawElement::MakeText(Out, Layer, Box(Start + 1.5f, Y + 1.5f, 2000.f, Size * 2.f), Text, Info, ESlateDrawEffect::None, Tint(FLinearColor(0.f, 0.f, 0.f, C.A * 0.6f))); }
		FSlateDrawElement::MakeText(Out, Layer, Box(Start, Y, 2000.f, Size * 2.f), Text, Info, ESlateDrawEffect::None, Tint(C));
	}
	/** Breaks a sentence into lines that fit. */
	TArray<FString> Wrap(const FString& Text, float Size, float MaxWidth, bool bBold = true) const
	{
		TArray<FString> Words;
		TArray<FString> Lines;
		Text.ParseIntoArray(Words, TEXT(" "));
		FString Line;
		for (const FString& Word : Words)
		{
			const FString Longer = Line.IsEmpty() ? Word : Line + TEXT(" ") + Word;
			if (!Line.IsEmpty() && Measure(Longer, Size, bBold).X > MaxWidth)
			{
				Lines.Add(Line);
				Line = Word;
			}
			else { Line = Longer; }
		}
		if (!Line.IsEmpty()) { Lines.Add(Line); }
		return Lines;
	}
	/** Raw triangles, for shapes boxes can't make. Points are in canvas units, three per triangle. */
	void Triangles(const TArray<FVector2D>& Points, const TArray<FLinearColor>& Colours)
	{
		TArray<FSlateVertex> Vertices;
		TArray<SlateIndex> Indices;
		Vertices.Reserve(Points.Num());
		const FSlateRenderTransform& Transform = Geometry.GetAccumulatedRenderTransform();
		for (int32 i = 0; i < Points.Num(); ++i)
		{
			const FColor Colour = Tint(Colours.Num() == 1 ? Colours[0] : Colours[i]).ToFColor(true);
			Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Transform, FVector2f(Points[i] * Scale), FVector2f::ZeroVector, Colour));
			Indices.Add((SlateIndex)i);
		}
		const FSlateResourceHandle Handle = FSlateApplication::Get().GetRenderer()->GetResourceHandle(*FCoreStyle::Get().GetBrush("WhiteBrush"));
		FSlateDrawElement::MakeCustomVerts(Out, Layer, Handle, Vertices, Indices, nullptr, 0, 0);
	}
};

/** A picture from Content/UI, or null if it isn't there. */
inline TSharedPtr<FSlateBrush> BWLoadPicture(const FString& Name)
{
	const FString File = FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("UI") / (Name + TEXT(".jpg")));
	FImage Picture;
	if (!FPaths::FileExists(File) || !FImageUtils::LoadImage(*File, Picture)) { return nullptr; }
	Picture.ChangeFormat(ERawImageFormat::BGRA8, EGammaSpace::sRGB);
	// The brush's name has to be new each time, because a screen from the last map may still be letting go of its copy.
	static int32 Made = 0;
	return FSlateDynamicImageBrush::CreateWithImageData(FName(*FString::Printf(TEXT("BW_%s_%d"), *Name, ++Made)), FVector2D(Picture.SizeX, Picture.SizeY), TArray<uint8>(Picture.RawData));
}

namespace BWColour
{
	inline const FLinearColor White(0.92f, 0.93f, 0.92f, 1.f);
	inline const FLinearColor Dim(0.55f, 0.57f, 0.57f, 1.f);
	inline const FLinearColor Panel(0.008f, 0.010f, 0.012f, 0.62f);
	inline const FLinearColor Accent(0.95f, 0.46f, 0.07f, 1.f);		// safety orange, like the lashing gear
	inline const FLinearColor Danger(0.90f, 0.10f, 0.06f, 1.f);

	/** Us and them. Which pair is up to whoever is playing, because not everybody can tell the same two apart. */
	struct FPair
	{
		const TCHAR* Name;
		FLinearColor Ours;
		FLinearColor Theirs;
	};
	inline const FPair Pairs[] = {
		{ TEXT("BLUE AND RED"), FLinearColor(0.42f, 0.80f, 0.95f), FLinearColor(1.f, 0.20f, 0.13f) },
		{ TEXT("BLUE AND ORANGE"), FLinearColor(0.16f, 0.52f, 1.f), FLinearColor(1.f, 0.50f, 0.02f) },		// red-green colour blindness of either kind
		{ TEXT("TEAL AND PINK"), FLinearColor(0.05f, 0.85f, 0.66f), FLinearColor(1.f, 0.16f, 0.42f) },		// blue-yellow colour blindness
		{ TEXT("WHITE AND YELLOW"), FLinearColor(0.95f, 0.95f, 0.95f), FLinearColor(1.f, 0.74f, 0.f) },
	};
	inline const FPair& Pair()
	{
		const UBWSettings* Settings = UBWSettings::Get();
		return Pairs[Settings ? FMath::Clamp(Settings->TeamColours, 0, (int32)UE_ARRAY_COUNT(Pairs) - 1) : 0];
	}
	inline const FLinearColor& Ours() { return Pair().Ours; }
	inline const FLinearColor& Theirs() { return Pair().Theirs; }
}
