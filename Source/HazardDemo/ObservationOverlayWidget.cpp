// ObservationOverlayWidget.cpp

#include "ObservationOverlayWidget.h"
#include "DemoSettingsSubsystem.h"
#include "HazardEvidenceComponent.h"
#include "HazardSightLibrary.h"
#include "ObservationComponent.h"
#include "Brushes/SlateColorBrush.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

namespace
{
    /** Thin wrapper around FSlateDrawElement for one paint pass. Coordinates are widget-local pixels. */
    struct FOverlayPainter
    {
        FSlateWindowElementList& Out;
        const FGeometry& Geometry;
        int32 Layer;
        FSlateFontInfo Font;

        static FVector2f F(const FVector2D& V) { return FVector2f(static_cast<float>(V.X), static_cast<float>(V.Y)); }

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

        void Text(const FVector2D& Pos, const FString& String, const FLinearColor& Colour) const
        {
            const float Height = static_cast<float>(Font.Size) * 2.f;
            FSlateDrawElement::MakeText(Out, Layer, Geometry.ToPaintGeometry(FVector2f(2000.f, Height), FSlateLayoutTransform(F(Pos))),
                String, Font, ESlateDrawEffect::None, Colour);
        }
    };

    /** One row of a station panel. */
    struct FPanelRow
    {
        FString Label;
        FString Value;
        FString Limit;
        FLinearColor Colour;
        bool bBar = false;
        double Fraction = 0.0;      // bar fill, 0..1
        double LimitFraction = 0.0; // tick position, 0..1
    };

    FLinearColor CategoryColour(EDemoLogCategory Category)
    {
        switch (Category)
        {
        case EDemoLogCategory::Session:  return FLinearColor(0.95f, 0.95f, 0.95f);
        case EDemoLogCategory::Settings: return FLinearColor(0.35f, 0.85f, 1.00f);
        case EDemoLogCategory::Check:    return FLinearColor(0.60f, 0.60f, 0.60f);
        case EDemoLogCategory::Obs:      return FLinearColor(0.45f, 0.95f, 0.55f);
        case EDemoLogCategory::Tablet:   return FLinearColor(0.55f, 0.65f, 1.00f);
        case EDemoLogCategory::Flag:     return FLinearColor(1.00f, 0.90f, 0.30f);
        case EDemoLogCategory::Eval:     return FLinearColor(1.00f, 0.50f, 0.95f);
        case EDemoLogCategory::Pattern:  return FLinearColor(1.00f, 0.55f, 0.20f);
        default:                         return FLinearColor::White;
        }
    }
}

void UObservationOverlayWidget::NativeConstruct()
{
    Super::NativeConstruct();

    // Purely visual: never takes clicks away from the game or the settings panel.
    SetVisibility(ESlateVisibility::HitTestInvisible);
}

const UObservationComponent* UObservationOverlayWidget::FindObservation() const
{
    const APawn* Pawn = GetOwningPlayerPawn();
    return Pawn ? Pawn->FindComponentByClass<UObservationComponent>() : nullptr;
}

int32 UObservationOverlayWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
    FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
    LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);

    const UWorld* World = GetWorld();
    const UDemoSettingsSubsystem* Demo = World ? World->GetSubsystem<UDemoSettingsSubsystem>() : nullptr;
    const UObservationComponent* Obs = FindObservation();
    if (!World || !Demo || !Demo->GetShowVisuals() || !Obs || !Obs->Camera)
    {
        return LayerId;
    }

    const FVector2D Size(AllottedGeometry.GetLocalSize());
    if (Size.X < 2.0 || Size.Y < 2.0)
    {
        return LayerId;
    }

    const int32 Layer = LayerId + 1;
    const FOverlayPainter P{ OutDrawElements, AllottedGeometry, Layer, FCoreStyle::GetDefaultFontStyle(TEXT("Mono"), FontSize) };
    const FDetectionSettings S = Demo->GetSettings();
    const TArray<UHazardEvidenceComponent*> Stations = Demo->GetStations();
    const double Now = World->GetTimeSeconds();
    const TCHAR* Deg = TEXT("°");

    // Red: not attended. Amber: attended, episode under the minimum. Green: attended, episode counted.
    auto StateColour = [this](const FStationObsState* State)
    {
        if (!State)
        {
            return NeutralColor;
        }
        switch (State->CurrentState)
        {
        case EAttendState::Counting: return PassColor;
        case EAttendState::Building: return AmberColor;
        default:                     return FailColor;
        }
    };

    // Live view of the player camera, through the same projection the checks use.
    const FVector ViewLoc = Obs->Camera->GetComponentLocation();
    const FQuat ViewRot = Obs->Camera->GetComponentQuat();
    const double TanH = FMath::Tan(FMath::DegreesToRadians(static_cast<double>(Obs->Camera->FieldOfView) * 0.5));
    const double Aspect = Size.X / Size.Y;
    const FVector2D Mid = Size * 0.5;

    // A direction at angle A from the view axis lands tan(A) * PixelsPerTan pixels from the screen centre.
    // Pixels are square, so this holds in every direction: the centre circle is the cone exactly.
    const double PixelsPerTan = Mid.X / TanH;
    auto ToPixels = [&Size](const FVector2D& UV) { return FVector2D(UV.X * Size.X, UV.Y * Size.Y); };

    // ---- Centre circle: the near-centre cone ----
    if (bShowCentreCircle)
    {
        if (S.CentreConeDeg < 89.f)
        {
            const double Radius = FMath::Tan(FMath::DegreesToRadians(static_cast<double>(S.CentreConeDeg))) * PixelsPerTan;
            P.Circle(Mid, Radius, NeutralColor, 1.5f, false);
        }
        P.Line(Mid - FVector2D(7.0, 0.0), Mid + FVector2D(7.0, 0.0), NeutralColor, 1.f);
        P.Line(Mid - FVector2D(0.0, 7.0), Mid + FVector2D(0.0, 7.0), NeutralColor, 1.f);
    }

    // ---- Station markers and edge arrows ----
    for (const UHazardEvidenceComponent* Station : Stations)
    {
        FObsSample Sample;
        const bool bHas = Obs->GetLatestSample(Station->StationId, Sample);
        const FEpisodeTracker* Tracker = Obs->FindTracker(Station->StationId);
        const FStationObsState* State = Tracker ? &Tracker->GetState() : nullptr;
        const FString Id = Station->StationId.ToString();

        // Screen outline from the projected corners in front of the camera.
        TArray<FVector> Corners;
        Station->GetCorners(Corners);
        FVector2D RectMin(TNumericLimits<double>::Max());
        FVector2D RectMax(-TNumericLimits<double>::Max());
        bool bAnyInside = false;
        for (const FVector& Corner : Corners)
        {
            FVector2D UV;
            if (UHazardSightLibrary::ProjectToViewport01(ViewLoc, ViewRot, TanH, Aspect, Corner, UV))
            {
                const FVector2D Px = ToPixels(UV);
                RectMin = RectMin.ComponentMin(Px);
                RectMax = RectMax.ComponentMax(Px);
                bAnyInside |= (UV.X >= 0.0 && UV.X <= 1.0 && UV.Y >= 0.0 && UV.Y <= 1.0);
            }
        }

        const FVector Centre = Station->GetComponentLocation();
        FVector2D CentreUV;
        FVector CameraSpace;
        const bool bCentreInFront = UHazardSightLibrary::ProjectToViewport01(ViewLoc, ViewRot, TanH, Aspect, Centre, CentreUV, &CameraSpace);

        const FLinearColor Overall = StateColour(State);

        if (bAnyInside && bCentreInFront)
        {
            if (!bShowStationMarkers)
            {
                continue;
            }

            const FVector2D C = ToPixels(CentreUV);
            const FVector2D ClampedMin(FMath::Clamp(RectMin.X, 0.0, Size.X), FMath::Clamp(RectMin.Y, 0.0, Size.Y));
            const FVector2D ClampedMax(FMath::Clamp(RectMax.X, 0.0, Size.X), FMath::Clamp(RectMax.Y, 0.0, Size.Y));

            // Box outline: red, amber or green.
            P.Rect(ClampedMin, ClampedMax, Overall, 1.5f);

            // Line from the screen centre to the box centre: the near-centre check.
            const FLinearColor CentredColour = !bHas ? NeutralColor : (Sample.bCentred ? PassColor : FailColor);
            P.Line(Mid, C, CentredColour, 1.f);
            P.Circle(C, 3.0, CentredColour, 2.f, false, 12);

            // Apparent size (solid) against the minimum size (dashed ghost): the big-enough check.
            const double Distance = FVector::Dist(ViewLoc, Centre);
            const double BoundingRadius = Station->GetBoundingRadius();
            const double HalfAlpha = Distance > BoundingRadius ? FMath::Atan(BoundingRadius / Distance) : UE_DOUBLE_HALF_PI * 0.95;
            const FLinearColor SizeColour = !bHas ? NeutralColor : (Sample.bBigEnough ? PassColor : FailColor);
            P.Circle(C, FMath::Tan(HalfAlpha) * PixelsPerTan, SizeColour, 1.f, false);
            if (S.MinSizeDeg > 0.01f && S.MinSizeDeg < 170.f)
            {
                const double GhostRadius = FMath::Tan(FMath::DegreesToRadians(static_cast<double>(S.MinSizeDeg) * 0.5)) * PixelsPerTan;
                P.Circle(C, GhostRadius, NeutralColor, 1.f, true);
            }

            // Label above the outline: ID, distance and attended time.
            const float Attended = State ? State->AttendedSec : 0.f;
            P.Text(FVector2D(ClampedMin.X, ClampedMin.Y - FontSize * 2.0),
                FString::Printf(TEXT("%s  %.1f m  %.1f s%s"), *Id, Distance / 100.0, Attended,
                    (State && State->bObserved) ? TEXT("  OBSERVED") : TEXT("")),
                Overall);
        }
        else if (bShowEdgeArrows)
        {
            // Direction to the station in screen terms (x right, y down), valid even when it is behind.
            FVector2D Dir(CameraSpace.Y, -CameraSpace.Z);
            if (Dir.SizeSquared() < 1e-6)
            {
                Dir = FVector2D(0.0, 1.0);
            }
            Dir.Normalize();

            const double Margin = 48.0;
            const double Tx = FMath::Abs(Dir.X) > 1e-6 ? (Mid.X - Margin) / FMath::Abs(Dir.X) : TNumericLimits<double>::Max();
            const double Ty = FMath::Abs(Dir.Y) > 1e-6 ? (Mid.Y - Margin) / FMath::Abs(Dir.Y) : TNumericLimits<double>::Max();
            const FVector2D Tip = Mid + Dir * FMath::Min(Tx, Ty);
            const FVector2D Base = Tip - Dir * 18.0;
            const FVector2D Side(-Dir.Y * 10.0, Dir.X * 10.0);

            const FLinearColor ArrowColour = !bHas ? NeutralColor : (Sample.bOnScreen ? PassColor : FailColor);
            P.Lines({ FOverlayPainter::F(Tip), FOverlayPainter::F(Base + Side), FOverlayPainter::F(Base - Side), FOverlayPainter::F(Tip) },
                ArrowColour, 2.f);
            P.Text(Base - Dir * 22.0 - FVector2D(FontSize * 0.4, FontSize * 0.8), Id, ArrowColour);
        }
    }

    // ---- Station panels: lamps, values, limits, bars, attended time and the timeline ----
    if (bShowStationPanels)
    {
        const double RowHeight = FontSize * 1.9;
        const int32 RowCount = 7;
        const double TimelineBlock = bShowTimelines ? TimelineHeight + FontSize * 1.8 + 6.0 : 0.0;
        const double PanelHeight = 6.0 + RowHeight * (RowCount + 1) + TimelineBlock + 6.0;
        double Y = PanelOrigin.Y;

        for (const UHazardEvidenceComponent* Station : Stations)
        {
            FObsSample Sample;
            const bool bHas = Obs->GetLatestSample(Station->StationId, Sample);
            const FEpisodeTracker* Tracker = Obs->FindTracker(Station->StationId);
            const FStationObsState* State = Tracker ? &Tracker->GetState() : nullptr;
            const double X = PanelOrigin.X;

            P.Fill(FVector2D(X, Y), FVector2D(PanelWidth, PanelHeight), PanelColor);

            // Title: ID, variant (presenter only), current episode and the OBSERVED badge.
            FString Title = FString::Printf(TEXT("Station %s"), *Station->StationId.ToString());
            if (bShowVariant)
            {
                Title += FString::Printf(TEXT("  (%s)"), *UEnum::GetDisplayValueAsText(Station->Variant).ToString());
            }
            if (State && State->CurrentState != EAttendState::NotAttended)
            {
                Title += FString::Printf(TEXT("   episode %.1f s"), State->OpenEpisodeSec);
            }
            P.Text(FVector2D(X + 8.0, Y + 6.0), Title, StateColour(State));
            if (State && State->bObserved)
            {
                P.Text(FVector2D(X + PanelWidth - FontSize * 17.0, Y + 6.0),
                    FString::Printf(TEXT("OBSERVED %s"), *UDemoSettingsSubsystem::FormatClock(State->ObservedTime)), PassColor);
            }

            if (bHas)
            {
                const float Attended = State ? State->AttendedSec : 0.f;
                const bool bObserved = State && State->bObserved;
                const FLinearColor AttendedColour = bObserved ? PassColor : (Attended > 0.f ? AmberColor : FailColor);

                // Bars run from 0 to twice the limit, so the tick sits in the middle; visibility uses its natural 0..1 scale.
                const TArray<FPanelRow> Rows = {
                    { TEXT("In range"),
                      FString::Printf(TEXT("%.1f m"), Sample.DistanceCm / 100.f),
                      FString::Printf(TEXT("<= %.1f m"), Sample.RangeLimitCm / 100.f),
                      Sample.bInRange ? PassColor : FailColor, true,
                      Sample.DistanceCm / FMath::Max(2.0 * Sample.RangeLimitCm, 1.0), 0.5 },
                    { TEXT("On screen"),
                      Sample.bOnScreen ? TEXT("yes") : TEXT("no"), TEXT(""),
                      Sample.bOnScreen ? PassColor : FailColor, false, 0.0, 0.0 },
                    { TEXT("Near centre"),
                      FString::Printf(TEXT("%.1f%s"), Sample.ThetaDeg, Deg),
                      FString::Printf(TEXT("<= %.1f%s"), S.CentreConeDeg, Deg),
                      Sample.bCentred ? PassColor : FailColor, true,
                      Sample.ThetaDeg / FMath::Max(2.0 * S.CentreConeDeg, 0.1), 0.5 },
                    { TEXT("Big enough"),
                      FString::Printf(TEXT("%.1f%s"), Sample.AlphaDeg, Deg),
                      FString::Printf(TEXT(">= %.1f%s"), S.MinSizeDeg, Deg),
                      Sample.bBigEnough ? PassColor : FailColor, true,
                      Sample.AlphaDeg / FMath::Max(2.0 * S.MinSizeDeg, 0.1), 0.5 },
                    { TEXT("Not blocked"),
                      FString::Printf(TEXT("%.2f"), Sample.VisibleShare),
                      FString::Printf(TEXT(">= %.2f"), S.MinVisibleShare),
                      Sample.bVisible ? PassColor : FailColor, true,
                      Sample.VisibleShare, S.MinVisibleShare },
                    { TEXT("Steady"),
                      FString::Printf(TEXT("%.0f%s/s"), Sample.TurnRateDegPerSec, Deg),
                      FString::Printf(TEXT("<= %.0f%s/s"), S.MaxTurnRateDegPerSec, Deg),
                      Sample.bSteady ? PassColor : FailColor, true,
                      Sample.TurnRateDegPerSec / FMath::Max(2.0 * S.MaxTurnRateDegPerSec, 0.1), 0.5 },
                    { TEXT("Attended"),
                      FString::Printf(TEXT("%.1f s"), Attended),
                      FString::Printf(TEXT(">= %.1f s"), S.AttendedMinSec),
                      AttendedColour, true,
                      Attended / FMath::Max(2.0 * S.AttendedMinSec, 0.1), 0.5 },
                };

                for (int32 Index = 0; Index < Rows.Num(); ++Index)
                {
                    const FPanelRow& Row = Rows[Index];
                    const double RowY = Y + 6.0 + RowHeight * (Index + 1);

                    P.Fill(FVector2D(X + 10.0, RowY + FontSize * 0.35), FVector2D(FontSize * 0.9, FontSize * 0.9), Row.Colour);
                    P.Text(FVector2D(X + 28.0, RowY), Row.Label, NeutralColor);
                    P.Text(FVector2D(X + 28.0 + FontSize * 8.5, RowY), Row.Value, Row.Colour);
                    P.Text(FVector2D(X + 28.0 + FontSize * 15.5, RowY), Row.Limit, NeutralColor);

                    if (Row.bBar)
                    {
                        const double BarW = 100.0;
                        const double BarX = X + PanelWidth - BarW - 10.0;
                        const double BarH = FontSize * 0.8;
                        const double BarY = RowY + FontSize * 0.4;
                        P.Fill(FVector2D(BarX, BarY), FVector2D(BarW, BarH), FLinearColor(1.f, 1.f, 1.f, 0.12f));
                        P.Fill(FVector2D(BarX, BarY), FVector2D(BarW * FMath::Clamp(Row.Fraction, 0.0, 1.0), BarH), Row.Colour);
                        const double TickX = BarX + BarW * FMath::Clamp(Row.LimitFraction, 0.0, 1.0);
                        P.Line(FVector2D(TickX, BarY - 3.0), FVector2D(TickX, BarY + BarH + 3.0), NeutralColor, 2.f);
                    }
                }
            }
            else
            {
                P.Text(FVector2D(X + 28.0, Y + 6.0 + RowHeight), TEXT("no sample yet"), NeutralColor);
            }

            // Timeline strip: the last TimelineSeconds, now at the right edge.
            // Counted episodes are solid, glances hollow, the open episode amber or green; a line marks OBSERVED.
            if (bShowTimelines)
            {
                const double StripX = X + 10.0;
                const double StripW = PanelWidth - 20.0;
                const double StripY = Y + 6.0 + RowHeight * (RowCount + 1) + 4.0;
                const double WindowStart = Now - TimelineSeconds;

                P.Fill(FVector2D(StripX, StripY), FVector2D(StripW, TimelineHeight), FLinearColor(1.f, 1.f, 1.f, 0.06f));

                auto TimeToX = [&](double T)
                {
                    return StripX + StripW * FMath::Clamp((T - WindowStart) / TimelineSeconds, 0.0, 1.0);
                };

                // Ticks every 5 s, counted back from now.
                for (double Back = 0.0; Back <= TimelineSeconds + 1e-3; Back += 5.0)
                {
                    const double TickX = TimeToX(Now - Back);
                    P.Line(FVector2D(TickX, StripY + TimelineHeight), FVector2D(TickX, StripY + TimelineHeight + 4.0), NeutralColor, 1.f);
                }
                P.Text(FVector2D(StripX, StripY + TimelineHeight + 4.0), FString::Printf(TEXT("-%.0f s"), TimelineSeconds), NeutralColor);
                P.Text(FVector2D(StripX + StripW - FontSize * 2.0, StripY + TimelineHeight + 4.0), TEXT("now"), NeutralColor);

                if (Tracker)
                {
                    for (const FEpisode& Episode : Tracker->GetEpisodes())
                    {
                        if (Episode.EndTime < WindowStart)
                        {
                            continue;
                        }

                        const double X0 = TimeToX(Episode.StartTime);
                        const double X1 = FMath::Max(TimeToX(Episode.bOpen ? Now : Episode.EndTime), X0 + 2.0);
                        const FVector2D BlockMin(X0, StripY + 3.0);
                        const FVector2D BlockSize(X1 - X0, TimelineHeight - 6.0);

                        if (Episode.bOpen)
                        {
                            P.Fill(BlockMin, BlockSize, Episode.bCounted ? PassColor : AmberColor);
                        }
                        else if (Episode.bCounted)
                        {
                            P.Fill(BlockMin, BlockSize, PassColor);
                        }
                        else
                        {
                            P.Rect(BlockMin, BlockMin + BlockSize, AmberColor, 1.f);
                        }
                    }

                    if (State && State->bObserved && State->ObservedTime >= WindowStart)
                    {
                        const double ObsX = TimeToX(State->ObservedTime);
                        P.Line(FVector2D(ObsX, StripY - 2.0), FVector2D(ObsX, StripY + TimelineHeight + 2.0), FLinearColor::White, 2.f);
                    }
                }
            }

            Y += PanelHeight + 10.0;
        }
    }

    // ---- Steadiness gauge: sampled turn rate over the last few seconds ----
    if (bShowTurnGauge)
    {
        const FVector2D G0(PanelOrigin.X, Size.Y - GaugeBottomMargin - GaugeSize.Y);
        P.Fill(G0, GaugeSize, PanelColor);

        const TArray<FVector2D>& History = Obs->GetTurnRateHistoryRef();
        const double Top = FMath::Max(2.0 * S.MaxTurnRateDegPerSec, 1.0); // limit sits at half height
        const double Latest = History.Num() > 0 ? History.Last().Y : 0.0;
        const bool bSteadyNow = Latest <= S.MaxTurnRateDegPerSec;

        P.Text(G0 + FVector2D(8.0, 6.0),
            FString::Printf(TEXT("Steady   %.0f%s/s   limit %.0f%s/s   last %.0f s"), Latest, Deg, S.MaxTurnRateDegPerSec, Deg, GaugeHistorySeconds),
            bSteadyNow ? PassColor : FailColor);

        const FVector2D PlotMin(G0.X + 8.0, G0.Y + FontSize * 2.4);
        const FVector2D PlotSize(GaugeSize.X - 16.0, GaugeSize.Y - FontSize * 2.4 - 8.0);
        auto PlotPoint = [&](double T, double Value)
        {
            const double U = FMath::Clamp((T - (Now - GaugeHistorySeconds)) / GaugeHistorySeconds, 0.0, 1.0);
            const double V = FMath::Clamp(Value / Top, 0.0, 1.0);
            return FVector2D(PlotMin.X + PlotSize.X * U, PlotMin.Y + PlotSize.Y * (1.0 - V));
        };

        // Dashed line at the limit.
        const double LimitY = PlotMin.Y + PlotSize.Y * 0.5;
        for (double LineX = PlotMin.X; LineX < PlotMin.X + PlotSize.X; LineX += 10.0)
        {
            P.Line(FVector2D(LineX, LimitY), FVector2D(FMath::Min(LineX + 5.0, PlotMin.X + PlotSize.X), LimitY), NeutralColor, 1.f);
        }

        TArray<FVector2f> Trace;
        for (const FVector2D& Entry : History)
        {
            if (Entry.X >= Now - GaugeHistorySeconds)
            {
                Trace.Add(FOverlayPainter::F(PlotPoint(Entry.X, Entry.Y)));
            }
        }
        P.Lines(Trace, bSteadyNow ? PassColor : FailColor, 1.5f);
    }

    // ---- Event log: the newest entries that pass the category filter ----
    if (bShowEventLog && GaugeBottomMargin > FontSize * 3.0)
    {
        const double LineHeight = FontSize * 1.7;
        const FVector2D L0(PanelOrigin.X, Size.Y - GaugeBottomMargin + 8.0);
        const double LogHeight = GaugeBottomMargin - 16.0;
        const int32 Fit = FMath::Max(1, FMath::Min(LogLines, FMath::FloorToInt((LogHeight - 8.0) / LineHeight)));

        P.Fill(L0, FVector2D(FMath::Min(static_cast<double>(LogWidth), Size.X - 2.0 * PanelOrigin.X), LogHeight), PanelColor);

        // Walk back from the newest entry, collecting up to Fit lines that are shown.
        const TArray<FDemoLogEntry>& Log = Demo->GetLogRef();
        TArray<const FDemoLogEntry*> Shown;
        for (int32 Index = Log.Num() - 1; Index >= 0 && Shown.Num() < Fit; --Index)
        {
            if (Demo->IsLogCategoryShown(Log[Index].Category))
            {
                Shown.Add(&Log[Index]);
            }
        }

        // Oldest of those at the top.
        for (int32 Line = 0; Line < Shown.Num(); ++Line)
        {
            const FDemoLogEntry& Entry = *Shown[Shown.Num() - 1 - Line];
            const FString Text = FString::Printf(TEXT("%s  %-8s %s"),
                *UDemoSettingsSubsystem::FormatClock(Entry.Time), *UDemoSettingsSubsystem::CategoryName(Entry.Category), *Entry.Message);
            P.Text(L0 + FVector2D(8.0, 4.0 + Line * LineHeight), Text, CategoryColour(Entry.Category));
        }
    }

    return Layer + 1;
}
