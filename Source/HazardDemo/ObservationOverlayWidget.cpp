// ObservationOverlayWidget.cpp

#include "ObservationOverlayWidget.h"
#include "DemoSettingsSubsystem.h"
#include "HazardEvidenceComponent.h"
#include "HazardSightLibrary.h"
#include "InspectionTabletComponent.h"
#include "ObservationComponent.h"
#include "ScoringComponent.h"
#include "DemoPainter.h"
#include "PresenterComponent.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Styling/CoreStyle.h"

namespace
{
    /** The painter now lives in DemoPainter.h (step 7), shared with the rescore panel. */
    using FOverlayPainter = FDemoPainter;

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

    // Purely visual: never takes clicks away from the game, the settings panel or the report.
    SetVisibility(ESlateVisibility::HitTestInvisible);
}

const UObservationComponent* UObservationOverlayWidget::FindObservation() const
{
    const APawn* Pawn = GetOwningPlayerPawn();
    return Pawn ? Pawn->FindComponentByClass<UObservationComponent>() : nullptr;
}

const UInspectionTabletComponent* UObservationOverlayWidget::FindTablet() const
{
    const APawn* Pawn = GetOwningPlayerPawn();
    return Pawn ? Pawn->FindComponentByClass<UInspectionTabletComponent>() : nullptr;
}

const UScoringComponent* UObservationOverlayWidget::FindScoring() const
{
    const APawn* Pawn = GetOwningPlayerPawn();
    return Pawn ? Pawn->FindComponentByClass<UScoringComponent>() : nullptr;
}

const UPresenterComponent* UObservationOverlayWidget::FindPresenter() const
{
    const APawn* Pawn = GetOwningPlayerPawn();
    return Pawn ? Pawn->FindComponentByClass<UPresenterComponent>() : nullptr;
}

int32 UObservationOverlayWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
    FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
    LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);

    const UWorld* World = GetWorld();
    const UDemoSettingsSubsystem* Demo = World ? World->GetSubsystem<UDemoSettingsSubsystem>() : nullptr;
    const UObservationComponent* Obs = FindObservation();
    if (!World || !Demo || !Obs || !Obs->Camera)
    {
        return LayerId;
    }

    const FVector2D Size(AllottedGeometry.GetLocalSize());
    if (Size.X < 2.0 || Size.Y < 2.0)
    {
        return LayerId;
    }

    // LayerId + 1: the observer inset image (step 7). LayerId + 2: everything else, so it always lands on top of the image.
    const int32 InsetLayer = LayerId + 1;
    const int32 Layer = LayerId + 2;
    const FOverlayPainter P{ OutDrawElements, AllottedGeometry, Layer, FCoreStyle::GetDefaultFontStyle(TEXT("Mono"), FontSize) };
    const FDetectionSettings S = Demo->GetSettings();
    const TArray<UHazardEvidenceComponent*> Stations = Demo->GetStations();
    const double Now = World->GetTimeSeconds();
    const TCHAR* Deg = TEXT("°");

    // Demo visuals (presenter) versus the tablet UI (what the student uses): the first can be hidden, the second cannot.
    const bool bDemo = Demo->GetShowVisuals();
    const UInspectionTabletComponent* Tablet = FindTablet();
    const bool bTabletUp = Tablet && Tablet->IsRaised();
    const UScoringComponent* Scoring = FindScoring();
    const UPresenterComponent* Presenter = FindPresenter();
    UTextureRenderTarget2D* Inset = Presenter ? Presenter->GetInsetTexture() : nullptr;
    const bool bObserver = Presenter && Presenter->IsObserverView();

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
    // While the tablet is up the camera's field of view is the zoomed one, so everything below follows the zoom.
    const FVector ViewLoc = Obs->Camera->GetComponentLocation();
    const FQuat ViewRot = Obs->Camera->GetComponentQuat();
    const double TanH = FMath::Tan(FMath::DegreesToRadians(static_cast<double>(Obs->Camera->FieldOfView) * 0.5));
    const double Aspect = Size.X / Size.Y;

    // Step 7: where the player's view is drawn. Normally the whole screen; in observer view, the inset in the
    // bottom-right corner. The inset has the screen's aspect ratio, so the same projection holds inside it.
    FVector2D ViewOrigin = FVector2D::ZeroVector;
    FVector2D ViewSize = Size;
    if (bObserver)
    {
        const double InsetW = FMath::Clamp(static_cast<double>(InsetWidthShare), 0.1, 0.8) * Size.X;
        ViewSize = FVector2D(InsetW, InsetW / Aspect);
        ViewOrigin = Size - ViewSize - FVector2D(InsetMargin, InsetMargin);

        const FOverlayPainter Under{ OutDrawElements, AllottedGeometry, InsetLayer, P.Font };
        Under.Fill(ViewOrigin - FVector2D(3.0, 3.0), ViewSize + FVector2D(6.0, 6.0), FLinearColor(0.f, 0.f, 0.f, 0.85f));
        if (Inset)
        {
            InsetBrush.SetResourceObject(Inset);
            InsetBrush.ImageSize = FVector2D(Inset->SizeX, Inset->SizeY);
            InsetBrush.DrawAs = ESlateBrushDrawType::Image;
            Under.Image(ViewOrigin, ViewSize, &InsetBrush);
        }
    }
    const FVector2D ViewMax = ViewOrigin + ViewSize;
    const FVector2D Mid = ViewOrigin + ViewSize * 0.5;
    const FVector2D ScreenMid = Size * 0.5;

    // A direction at angle A from the view axis lands tan(A) * PixelsPerTan pixels from the view's centre.
    // Pixels are square, so this holds in every direction: the centre circle is the cone exactly.
    const double PixelsPerTan = ViewSize.X * 0.5 / TanH;
    auto ToPixels = [&ViewOrigin, &ViewSize](const FVector2D& UV) { return ViewOrigin + FVector2D(UV.X * ViewSize.X, UV.Y * ViewSize.Y); };

    // Step 7: lamps show the latest sample judged against the limits on screen now, with the same comparisons
    // the checks make. While the settings panel pauses sampling, a moved slider still turns the lamps at once.
    struct FVerdicts
    {
        bool bInRange = false;
        bool bCentred = false;
        bool bBigEnough = false;
        bool bVisible = false;
        bool bSteady = false;
        float RangeLimitCm = 0.f;
    };
    auto Judge = [&S](const FObsSample& Sample)
    {
        FVerdicts V;
        V.RangeLimitCm = Sample.RangeOverrideCm > 0.f ? Sample.RangeOverrideCm : S.MaxDistanceCm;
        V.bInRange = Sample.DistanceCm <= V.RangeLimitCm;
        V.bCentred = Sample.ThetaDeg <= S.CentreConeDeg;
        V.bBigEnough = Sample.AlphaDeg >= S.MinSizeDeg;
        V.bVisible = Sample.VisibleShare >= S.MinVisibleShare;
        V.bSteady = Sample.TurnRateDegPerSec <= S.MaxTurnRateDegPerSec;
        return V;
    };

    // ---- Centre circle: the near-centre cone ----
    if (bDemo && bShowCentreCircle)
    {
        if (S.CentreConeDeg < 89.f)
        {
            const double Radius = FMath::Tan(FMath::DegreesToRadians(static_cast<double>(S.CentreConeDeg))) * PixelsPerTan;
            P.Circle(Mid, Radius, NeutralColor, 1.5f, false);
        }
        P.Line(Mid - FVector2D(7.0, 0.0), Mid + FVector2D(7.0, 0.0), NeutralColor, 1.f);
        P.Line(Mid - FVector2D(0.0, 7.0), Mid + FVector2D(0.0, 7.0), NeutralColor, 1.f);
    }

    // ---- Station markers, framing cards and edge arrows ----
    if (bDemo)
    {
        for (const UHazardEvidenceComponent* Station : Stations)
        {
            FObsSample Sample;
            const bool bHas = Obs->GetLatestSample(Station->StationId, Sample);
            const FVerdicts V = Judge(Sample);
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
                const FVector2D ClampedMin(FMath::Clamp(RectMin.X, ViewOrigin.X, ViewMax.X), FMath::Clamp(RectMin.Y, ViewOrigin.Y, ViewMax.Y));
                const FVector2D ClampedMax(FMath::Clamp(RectMax.X, ViewOrigin.X, ViewMax.X), FMath::Clamp(RectMax.Y, ViewOrigin.Y, ViewMax.Y));

                // Box outline: red, amber or green.
                P.Rect(ClampedMin, ClampedMax, Overall, 1.5f);

                // Line from the screen centre to the box centre: the near-centre check.
                const FLinearColor CentredColour = !bHas ? NeutralColor : (V.bCentred ? PassColor : FailColor);
                P.Line(Mid, C, CentredColour, 1.f);
                P.Circle(C, 3.0, CentredColour, 2.f, false, 12);

                // Apparent size (solid) against the minimum size (dashed ghost): the big-enough check.
                const double Distance = FVector::Dist(ViewLoc, Centre);
                const double BoundingRadius = Station->GetBoundingRadius();
                const double HalfAlpha = Distance > BoundingRadius ? FMath::Atan(BoundingRadius / Distance) : UE_DOUBLE_HALF_PI * 0.95;
                const FLinearColor SizeColour = !bHas ? NeutralColor : (V.bBigEnough ? PassColor : FailColor);
                P.Circle(C, FMath::Tan(HalfAlpha) * PixelsPerTan, SizeColour, 1.f, false);
                if (S.MinSizeDeg > 0.01f && S.MinSizeDeg < 170.f)
                {
                    const double GhostRadius = FMath::Tan(FMath::DegreesToRadians(static_cast<double>(S.MinSizeDeg) * 0.5)) * PixelsPerTan;
                    P.Circle(C, GhostRadius, NeutralColor, 1.f, true);
                }

                // Label above the outline: ID, distance and attended time.
                const float Attended = State ? State->AttendedSec : 0.f;
                P.Text(FVector2D(ClampedMin.X, ClampedMin.Y - FontSize * 2.0),
                    FString::Printf(TEXT("%s%s  %.1f m  %.1f s%s"), *Id,
                        bShowVariant ? *FString::Printf(TEXT(" (%s)"), *UEnum::GetDisplayValueAsText(Station->Variant).ToString()) : TEXT(""),
                        Distance / 100.0, Attended,
                        (State && State->bObserved) ? TEXT("  OBSERVED") : TEXT("")),
                    Overall);

                // Framing card (step 5): what a capture would score right now, and the evidence behind it.
                // Not in observer view: the inset is too small for the cards.
                if (bTabletUp && bShowFramingCards && !bObserver)
                {
                    const FFramingTerms Terms = UInspectionTabletComponent::ComputeFraming(this, Station, ViewLoc, ViewRot, TanH, Aspect,
                        S.TargetFrameShare, Obs->GetOwner());
                    const bool bCandidate = Terms.Score >= S.FramingMin;

                    // Evidence counts only before the hold began; before any hold, it is the attended time so far.
                    float Evidence = State ? State->AttendedSec : 0.f;
                    if (Tablet->IsHolding() && Tracker)
                    {
                        Evidence = Tracker->GetAttendedSecBefore(Tablet->GetHoldStartTime(), S.EpisodeMinSec);
                    }
                    const bool bEvidence = Evidence >= S.AttendedMinSec - 1e-3f;

                    const double LineHeight = FontSize * 1.7;
                    // Step 8 tuning: 21 -> 25 font sizes wide, to hold "size 0.82  ctr 0.98  (A 12.3%)" at the real glyph width.
                    const FVector2D CardSize(FontSize * 25.0, LineHeight * 4.0 + 8.0);
                    const FVector2D CardPos(FMath::Min(ClampedMax.X + 10.0, Size.X - CardSize.X - 8.0), FMath::Max(ClampedMin.Y, 8.0));

                    P.Fill(CardPos, CardSize, PanelColor);
                    P.Text(CardPos + FVector2D(6.0, 4.0),
                        FString::Printf(TEXT("F %.2f %s %.2f"), Terms.Score, bCandidate ? TEXT(">=") : TEXT("<"), S.FramingMin),
                        bCandidate ? PassColor : FailColor);
                    P.Text(CardPos + FVector2D(6.0, 4.0 + LineHeight),
                        FString::Printf(TEXT("in %.2f   vis %.2f"), Terms.InFrame, Terms.Visible), NeutralColor);
                    P.Text(CardPos + FVector2D(6.0, 4.0 + LineHeight * 2.0),
                        FString::Printf(TEXT("size %.2f  ctr %.2f  (A %.1f%%)"), Terms.SizeTerm, Terms.Centring, Terms.AreaShare * 100.f), NeutralColor);
                    P.Text(CardPos + FVector2D(6.0, 4.0 + LineHeight * 3.0),
                        FString::Printf(TEXT("evidence %.1f s %s %.1f s"), Evidence, bEvidence ? TEXT(">=") : TEXT("<"), S.AttendedMinSec),
                        bEvidence ? PassColor : AmberColor);
                }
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

                const double Margin = FMath::Min(48.0, ViewSize.Y * 0.15);
                const double Tx = FMath::Abs(Dir.X) > 1e-6 ? (ViewSize.X * 0.5 - Margin) / FMath::Abs(Dir.X) : TNumericLimits<double>::Max();
                const double Ty = FMath::Abs(Dir.Y) > 1e-6 ? (ViewSize.Y * 0.5 - Margin) / FMath::Abs(Dir.Y) : TNumericLimits<double>::Max();
                const FVector2D Tip = Mid + Dir * FMath::Min(Tx, Ty);
                const FVector2D Base = Tip - Dir * 18.0;
                const FVector2D Side(-Dir.Y * 10.0, Dir.X * 10.0);

                const FLinearColor ArrowColour = !bHas ? NeutralColor : (Sample.bOnScreen ? PassColor : FailColor);
                P.Lines({ FOverlayPainter::F(Tip), FOverlayPainter::F(Base + Side), FOverlayPainter::F(Base - Side), FOverlayPainter::F(Tip) },
                    ArrowColour, 2.f);
                P.Text(Base - Dir * 22.0 - FVector2D(FontSize * 0.4, FontSize * 0.8), Id, ArrowColour);
            }
        }
    }

    // ---- Station panels: lamps, values, limits, bars, attended time and the timeline ----
    if (bDemo && bShowStationPanels)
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
            const FVerdicts V = Judge(Sample);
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
                // Step 8 tuning: right-aligned by its real width (was PanelWidth - FontSize * 17), so it no longer
                // runs into a long title such as "Station A  (Hazardous)   episode 12.3 s".
                const FString Badge = FString::Printf(TEXT("OBSERVED %s"), *UDemoSettingsSubsystem::FormatClock(State->ObservedTime));
                P.Text(FVector2D(X + PanelWidth - P.TextWidth(Badge) - 8.0, Y + 6.0), Badge, PassColor);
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
                      FString::Printf(TEXT("<= %.1f m"), V.RangeLimitCm / 100.f),
                      V.bInRange ? PassColor : FailColor, true,
                      Sample.DistanceCm / FMath::Max(2.0 * V.RangeLimitCm, 1.0), 0.5 },
                    { TEXT("On screen"),
                      Sample.bOnScreen ? TEXT("yes") : TEXT("no"), TEXT(""),
                      Sample.bOnScreen ? PassColor : FailColor, false, 0.0, 0.0 },
                    { TEXT("Near centre"),
                      FString::Printf(TEXT("%.1f%s"), Sample.ThetaDeg, Deg),
                      FString::Printf(TEXT("<= %.1f%s"), S.CentreConeDeg, Deg),
                      V.bCentred ? PassColor : FailColor, true,
                      Sample.ThetaDeg / FMath::Max(2.0 * S.CentreConeDeg, 0.1), 0.5 },
                    { TEXT("Big enough"),
                      FString::Printf(TEXT("%.1f%s"), Sample.AlphaDeg, Deg),
                      FString::Printf(TEXT(">= %.1f%s"), S.MinSizeDeg, Deg),
                      V.bBigEnough ? PassColor : FailColor, true,
                      Sample.AlphaDeg / FMath::Max(2.0 * S.MinSizeDeg, 0.1), 0.5 },
                    { TEXT("Not blocked"),
                      FString::Printf(TEXT("%.2f"), Sample.VisibleShare),
                      FString::Printf(TEXT(">= %.2f"), S.MinVisibleShare),
                      V.bVisible ? PassColor : FailColor, true,
                      Sample.VisibleShare, S.MinVisibleShare },
                    { TEXT("Steady"),
                      FString::Printf(TEXT("%.0f%s/s"), Sample.TurnRateDegPerSec, Deg),
                      FString::Printf(TEXT("<= %.0f%s/s"), S.MaxTurnRateDegPerSec, Deg),
                      V.bSteady ? PassColor : FailColor, true,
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
                    // Step 8 tuning: value column 8.5 -> 9.5 font sizes; "Near centre" and "Not blocked" are 8.8 wide.
                    P.Text(FVector2D(X + 28.0 + FontSize * 9.5, RowY), Row.Value, Row.Colour);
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
            // Counted episodes are solid, glances hollow, the open episode amber or green; a white line marks OBSERVED.
            // Step 5: a flag tick at each capture resolved to this station, with a bar back to where its hold began
            // (evidence counts only before that point). Unresolved or unframed flags show as short neutral ticks on every strip.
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
                        if (Episode.EndTime < WindowStart && !Episode.bOpen)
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

                if (Tablet)
                {
                    for (const FFlagRecord& Flag : Tablet->GetFlagsRef())
                    {
                        if (Flag.Time < WindowStart)
                        {
                            continue;
                        }

                        const bool bOnThis = Flag.bClassified && Flag.TargetStation == Station->StationId;
                        const bool bUnresolved = !Flag.bClassified || Flag.TargetStation.IsNone();
                        if (!bOnThis && !bUnresolved)
                        {
                            continue;
                        }

                        const double FlagX = TimeToX(Flag.Time);
                        FLinearColor Colour = Flag.bDeleted ? FLinearColor(0.45f, 0.45f, 0.45f) : (bOnThis ? FlagColor : NeutralColor);

                        // Step 6: once judged (live in presenter view), the tick takes its outcome's colour.
                        FFlagResult Judged;
                        if (Scoring && !Flag.bDeleted && Scoring->GetFlagResult(Flag.Number - 1, Judged) && Judged.Outcome != EFlagOutcome::Pending)
                        {
                            Colour = UScoringComponent::OutcomeColour(Judged.Outcome);
                        }

                        if (bOnThis)
                        {
                            P.Line(FVector2D(FlagX, StripY - 5.0), FVector2D(FlagX, StripY + TimelineHeight + 5.0), Colour, 2.f);
                            // The hold: evidence counts only to the left of where this bar starts.
                            const double HoldX = TimeToX(Flag.HoldStartTime);
                            P.Line(FVector2D(HoldX, StripY + TimelineHeight - 1.0), FVector2D(FlagX, StripY + TimelineHeight - 1.0), Colour, 2.f);
                            P.Text(FVector2D(FlagX + 2.0, StripY - FontSize * 1.6), FString::Printf(TEXT("#%d"), Flag.Number), Colour);
                        }
                        else
                        {
                            P.Line(FVector2D(FlagX, StripY + TimelineHeight * 0.5), FVector2D(FlagX, StripY + TimelineHeight + 3.0), Colour, 1.f);
                        }
                    }
                }
            }

            Y += PanelHeight + 10.0;
        }
    }

    // ---- Steadiness gauge: sampled turn rate over the last few seconds ----
    if (bDemo && bShowTurnGauge)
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
    if (bDemo && bShowEventLog && GaugeBottomMargin > FontSize * 3.0)
    {
        const double LineHeight = FontSize * 1.7;
        const FVector2D L0(PanelOrigin.X, Size.Y - GaugeBottomMargin + 8.0);
        const double LogHeight = GaugeBottomMargin - 16.0;
        const int32 Fit = FMath::Max(1, FMath::Min(LogLines, FMath::FloorToInt((LogHeight - 8.0) / LineHeight)));

        const double LogBoxWidth = FMath::Min(static_cast<double>(LogWidth), Size.X - 2.0 * PanelOrigin.X);
        P.Fill(L0, FVector2D(LogBoxWidth, LogHeight), PanelColor);

        // Step 8 tuning: long lines (rescore, evaluation) are cut to the box instead of running across the view.
        const int32 LogChars = FMath::Max(10, FMath::FloorToInt((LogBoxWidth - 16.0) / P.TextWidth(TEXT("0"))));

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
            P.Text(L0 + FVector2D(8.0, 4.0 + Line * LineHeight), FOverlayPainter::Fit(Text, LogChars), CategoryColour(Entry.Category));
        }
    }

    // ---- Tablet UI (step 5): drawn in student view too, because the student uses it ----
    if (Tablet)
    {
        const FLinearColor Ink(0.95f, 0.95f, 0.95f, 0.9f);

        if (bTabletUp)
        {
            // Corner brackets of the tablet frame.
            // Step 7: inside the view rectangle, so in observer view the frame sits on the inset.
            const double M = ViewSize.Y * 0.06;
            const double L = FMath::Min(46.0, ViewSize.Y * 0.1);
            const FVector2D TL = ViewOrigin + FVector2D(M, M);
            const FVector2D TR = ViewOrigin + FVector2D(ViewSize.X - M, M);
            const FVector2D BL = ViewOrigin + FVector2D(M, ViewSize.Y - M);
            const FVector2D BR = ViewOrigin + FVector2D(ViewSize.X - M, ViewSize.Y - M);
            P.Lines({ FOverlayPainter::F(TL + FVector2D(0.0, L)), FOverlayPainter::F(TL), FOverlayPainter::F(TL + FVector2D(L, 0.0)) }, Ink, 3.f);
            P.Lines({ FOverlayPainter::F(TR + FVector2D(-L, 0.0)), FOverlayPainter::F(TR), FOverlayPainter::F(TR + FVector2D(0.0, L)) }, Ink, 3.f);
            P.Lines({ FOverlayPainter::F(BL + FVector2D(0.0, -L)), FOverlayPainter::F(BL), FOverlayPainter::F(BL + FVector2D(L, 0.0)) }, Ink, 3.f);
            P.Lines({ FOverlayPainter::F(BR + FVector2D(-L, 0.0)), FOverlayPainter::F(BR), FOverlayPainter::F(BR + FVector2D(0.0, -L)) }, Ink, 3.f);

            // Zoom and flag counter, inside the top corners.
            P.Text(TL + FVector2D(10.0, 8.0), FString::Printf(TEXT("TABLET  %.0fx"), Tablet->GetZoomFactor()), Ink);
            const bool bBudgetUsed = Tablet->GetFlagsUsed() >= Tablet->GetBudget();
            P.Text(TR + FVector2D(-FontSize * 13.0, 8.0),
                FString::Printf(TEXT("FLAGS %d / %d"), Tablet->GetFlagsUsed(), Tablet->GetBudget()), bBudgetUsed ? FailColor : Ink);

            // Crosshair, when the presenter's centre circle is not already drawing one.
            if (!(bDemo && bShowCentreCircle))
            {
                P.Line(Mid - FVector2D(7.0, 0.0), Mid + FVector2D(7.0, 0.0), Ink, 1.f);
                P.Line(Mid - FVector2D(0.0, 7.0), Mid + FVector2D(0.0, 7.0), Ink, 1.f);
            }

            // Hold ring: fills clockwise from the top over the capture hold.
            const double HoldRadius = 24.0;
            P.Circle(Mid, HoldRadius, FLinearColor(1.f, 1.f, 1.f, 0.25f), 2.f, false, 48);
            if (Tablet->IsHolding())
            {
                P.Arc(Mid, HoldRadius, -UE_DOUBLE_HALF_PI, 2.0 * UE_DOUBLE_PI * Tablet->GetHoldProgress(), AmberColor, 4.f);
            }

            // Cooldown ring: empties as the cooldown runs out.
            const float Cooldown = Tablet->GetCooldownRemaining();
            if (Cooldown > 0.f && S.CooldownSec > 0.f)
            {
                P.Arc(Mid, HoldRadius + 8.0, -UE_DOUBLE_HALF_PI, 2.0 * UE_DOUBLE_PI * (Cooldown / S.CooldownSec), NeutralColor, 2.f);
                P.TextCentred(Mid + FVector2D(0.0, HoldRadius + 14.0), FString::Printf(TEXT("%.1f s"), Cooldown), NeutralColor);
            }
        }

        // A short white flash on capture.
        const double SinceCapture = Now - Tablet->GetLastCaptureTime();
        if (SinceCapture >= 0.0 && SinceCapture < 0.2)
        {
            P.Fill(ViewOrigin, ViewSize, FLinearColor(1.f, 1.f, 1.f, static_cast<float>(0.6 * (1.0 - SinceCapture / 0.2))));
        }

        // Why the last capture was refused, for 1.5 s.
        float RefusalTime = -1000.f;
        const FString Refusal = Tablet->GetLastRefusal(RefusalTime);
        if (!Refusal.IsEmpty() && Now - RefusalTime < 1.5)
        {
            P.TextCentred(Mid + FVector2D(0.0, 62.0), FString::Printf(TEXT("Can't capture: %s"), *Refusal), FailColor);
        }

        // Status lines at the top centre.
        if (Tablet->GetPendingSlot() >= 0)
        {
            P.TextCentred(FVector2D(ScreenMid.X, Size.Y * 0.06 + 8.0),
                FString::Printf(TEXT("Classify photo #%d"), Tablet->GetPendingSlot() + 1), AmberColor);
        }
        else if (Tablet->IsSubmitted())
        {
            P.TextCentred(FVector2D(ScreenMid.X, Size.Y * 0.06 + 8.0), TEXT("REPORT SUBMITTED"), PassColor);
        }
    }

    // ---- Step 7: observer view: frame and label on the inset, labels in the orbit camera's view, and a hint ----
    if (bObserver)
    {
        const FLinearColor Ink(0.95f, 0.95f, 0.95f);
        P.Rect(ViewOrigin - FVector2D(1.0, 1.0), ViewMax + FVector2D(1.0, 1.0), FLinearColor(1.f, 1.f, 1.f, 0.6f), 1.f);
        P.Text(ViewOrigin + FVector2D(4.0, -FontSize * 2.0), TEXT("PLAYER VIEW (what is measured)"), Ink);
        P.TextCentred(FVector2D(ScreenMid.X, 8.0),
            TEXT("OBSERVER VIEW   mouse orbits   Alt + mouse turns the player   wheel zooms   F2 returns"), Ink);

        const APlayerController* PC = GetOwningPlayer();
        const APlayerCameraManager* Cam = PC ? PC->PlayerCameraManager.Get() : nullptr;
        if (bDemo && Cam)
        {
            // Projected through the orbit camera this time: these labels sit on the main view, not the inset.
            const FVector OrbitLoc = Cam->GetCameraLocation();
            const FQuat OrbitRot = Cam->GetCameraRotation().Quaternion();
            const double OrbitTanH = FMath::Tan(FMath::DegreesToRadians(static_cast<double>(Cam->GetFOVAngle()) * 0.5));

            auto WorldLabel = [&](const FVector& WorldPoint, const FString& Text, const FLinearColor& Colour)
            {
                FVector2D UV;
                if (UHazardSightLibrary::ProjectToViewport01(OrbitLoc, OrbitRot, OrbitTanH, Aspect, WorldPoint, UV)
                    && UV.X > 0.0 && UV.X < 1.0 && UV.Y > 0.0 && UV.Y < 1.0)
                {
                    const FVector2D Px(UV.X * Size.X, UV.Y * Size.Y);
                    const double W = P.TextWidth(Text);
                    P.Fill(Px - FVector2D(W * 0.5 + 4.0, FontSize * 2.0), FVector2D(W + 8.0, FontSize * 1.9), PanelColor);
                    P.TextCentred(Px - FVector2D(0.0, FontSize * 1.9), Text, Colour);
                }
            };

            for (const UHazardEvidenceComponent* Station : Stations)
            {
                const FVector Top = Station->GetComponentLocation() + FVector(0.0, 0.0, Station->GetScaledBoxExtent().Z + 25.0);
                const bool bHazard = Station->Variant == EHazardVariant::Hazardous;
                const FString Text = bShowVariant
                    ? FString::Printf(TEXT("%s  %s"), *Station->StationId.ToString(), bHazard ? TEXT("HAZARDOUS") : TEXT("SAFE"))
                    : Station->StationId.ToString();
                WorldLabel(Top, Text, bShowVariant ? (bHazard ? FailColor : PassColor) : NeutralColor);
            }
            WorldLabel(ViewLoc + FVector(0.0, 0.0, 30.0), TEXT("PLAYER"), Ink);
        }
    }

    // ---- Step 6: practice label (student and presenter) and the live pattern banner (presenter) ----
    if (Scoring)
    {
        const double LineY = Size.Y * 0.06 + 8.0 + FontSize * 2.2;
        if (Scoring->bPracticeMode)
        {
            P.TextCentred(FVector2D(ScreenMid.X, LineY), TEXT("PRACTICE MODE: verdicts shown at once"), AmberColor);
        }
        if (bDemo && Scoring->IsPatternRaised())
        {
            if (const FEvaluationResult* Latest = Scoring->GetLatestResult())
            {
                P.TextCentred(FVector2D(ScreenMid.X, LineY + FontSize * 2.0),
                    FString::Printf(TEXT("PATTERN: %s"), *Latest->Pattern.Description), FLinearColor(1.f, 0.55f, 0.2f));
            }
        }
    }

    return Layer + 1;
}
