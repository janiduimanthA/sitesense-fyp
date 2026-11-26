// DemoPainter.h
// Step 7: the small drawing helper the overlay has used since step 3, moved into its own header so the
// rescore panel can draw with it too. Wraps FSlateDrawElement for one paint pass; coordinates are widget-local.

#pragma once

#include "CoreMinimal.h"
#include "Brushes/SlateColorBrush.h"
#include "Layout/Geometry.h"
#include "Rendering/DrawElements.h"
#include "Styling/SlateBrush.h"

struct FDemoPainter
{
    FSlateWindowElementList& Out;
    const FGeometry& Geometry;
    int32 Layer;
    FSlateFontInfo Font;

    static FVector2f F(const FVector2D& V) { return FVector2f(static_cast<float>(V.X), static_cast<float>(V.Y)); }

    /** Approximate width of a string in the (monospaced) font. */
    // Changed from the guide's 0.6: Slate font sizes are points (96/72 px per point), so a mono glyph's 0.6 em
    // advance is 0.6 * 4/3 = 0.8 units per point of size. With 0.6, centred text sat off-centre and boxes were short.
    double TextWidth(const FString& String) const { return String.Len() * static_cast<double>(Font.Size) * 0.8; }

    void Lines(const TArray<FVector2f>& Points, const FLinearColor& Colour, float Thickness) const
    {
        if (Points.Num() >= 2)
        {
            FSlateDrawElement::MakeLines(Out, Layer, Geometry.ToPaintGeometry(), Points,
                ESlateDrawEffect::None, Colour, /*bAntialias=*/ true, Thickness);
        }
    }

    void Line(const FVector2D& A, const FVector2D& B, const FLinearColor& Colour, float Thickness = 1.5f) const
    {
        Lines({ F(A), F(B) }, Colour, Thickness);
    }

    void Rect(const FVector2D& Min, const FVector2D& Max, const FLinearColor& Colour, float Thickness = 1.5f) const
    {
        Lines({ F(Min), F(FVector2D(Max.X, Min.Y)), F(Max), F(FVector2D(Min.X, Max.Y)), F(Min) }, Colour, Thickness);
    }

    /** An arc from StartAngle sweeping by Sweep radians (clockwise on screen for positive Sweep). */
    void Arc(const FVector2D& Centre, double Radius, double StartAngle, double Sweep, const FLinearColor& Colour,
        float Thickness, int32 Segments = 64) const
    {
        if (Radius < 1.0 || FMath::Abs(Sweep) < 1e-4)
        {
            return;
        }
        const int32 Steps = FMath::Max(2, FMath::CeilToInt(Segments * FMath::Abs(Sweep) / (2.0 * UE_DOUBLE_PI)));
        TArray<FVector2f> Points;
        Points.Reserve(Steps + 1);
        for (int32 Index = 0; Index <= Steps; ++Index)
        {
            const double Angle = StartAngle + Sweep * Index / Steps;
            Points.Add(F(Centre + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius));
        }
        Lines(Points, Colour, Thickness);
    }

    void Circle(const FVector2D& Centre, double Radius, const FLinearColor& Colour, float Thickness, bool bDashed,
        int32 Segments = 72) const
    {
        if (Radius < 1.0)
        {
            return;
        }

        TArray<FVector2f> Points;
        Points.Reserve(Segments + 1);
        for (int32 Index = 0; Index <= Segments; ++Index)
        {
            const double Angle = 2.0 * UE_DOUBLE_PI * Index / Segments;
            Points.Add(F(Centre + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius));
        }

        if (!bDashed)
        {
            Lines(Points, Colour, Thickness);
            return;
        }
        for (int32 Index = 0; Index + 1 < Points.Num(); Index += 2)
        {
            Lines({ Points[Index], Points[Index + 1] }, Colour, Thickness);
        }
    }

    void Fill(const FVector2D& Pos, const FVector2D& Size, const FLinearColor& Colour) const
    {
        static const FSlateColorBrush WhiteBrush(FLinearColor::White);
        FSlateDrawElement::MakeBox(Out, Layer, Geometry.ToPaintGeometry(F(Size), FSlateLayoutTransform(F(Pos))),
            &WhiteBrush, ESlateDrawEffect::None, Colour);
    }

    /** Draws a brush (e.g. one holding a render target) stretched over a rectangle. The brush must outlive the paint. */
    void Image(const FVector2D& Pos, const FVector2D& Size, const FSlateBrush* Brush) const
    {
        // Deviation from the guide: IgnoreTextureAlpha instead of None. The only image drawn is the observer inset, a
        // scene capture whose alpha is 0 (as with the step 5 photos), so with None it was invisible.
        FSlateDrawElement::MakeBox(Out, Layer, Geometry.ToPaintGeometry(F(Size), FSlateLayoutTransform(F(Pos))),
            Brush, ESlateDrawEffect::IgnoreTextureAlpha, FLinearColor::White);
    }

    void Text(const FVector2D& Pos, const FString& String, const FLinearColor& Colour) const
    {
        const float Height = static_cast<float>(Font.Size) * 2.f;
        FSlateDrawElement::MakeText(Out, Layer, Geometry.ToPaintGeometry(FVector2f(4000.f, Height), FSlateLayoutTransform(F(Pos))),
            String, Font, ESlateDrawEffect::None, Colour);
    }

    /** Text roughly centred on X; the mono font makes the width predictable. */
    void TextCentred(const FVector2D& Pos, const FString& String, const FLinearColor& Colour) const
    {
        Text(FVector2D(Pos.X - TextWidth(String) * 0.5, Pos.Y), String, Colour);
    }

    /** Cuts a string to at most MaxChars, ending in "..." when cut. */
    static FString Fit(const FString& String, int32 MaxChars)
    {
        if (MaxChars <= 3 || String.Len() <= MaxChars)
        {
            return String.Left(FMath::Max(MaxChars, 0));
        }
        return String.Left(MaxChars - 3) + TEXT("...");
    }
};
