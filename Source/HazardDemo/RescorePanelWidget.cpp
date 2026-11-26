// RescorePanelWidget.cpp

#include "RescorePanelWidget.h"
#include "DemoPainter.h"
#include "DetectionEvaluator.h"
#include "DetectionPresets.h"
#include "ScoringComponent.h"
#include "Styling/CoreStyle.h"

namespace
{
    FString RescoreFlagName(EFlagOutcome Outcome, bool bDuplicate)
    {
        return FDetectionEvaluator::OutcomeName(Outcome).ToUpper() + (bDuplicate ? TEXT(" (dup)") : TEXT(""));
    }

    FString RescoreStationName(EStationOutcome Outcome)
    {
        return FDetectionEvaluator::StationOutcomeName(Outcome).ToUpper();
    }

    /** The reason line that explains why a flag's outcome changed between two evaluations. */
    FString RescoreWhyChanged(const FFlagResult& Before, const FFlagResult& After)
    {
        // First choice: a reason whose pass/fail mark flipped, e.g. Evidence went from pass to fail.
        for (const FReasonLine& Line : After.Reasons)
        {
            for (const FReasonLine& Old : Before.Reasons)
            {
                if (Old.Label == Line.Label && Old.Mark != Line.Mark && Line.Label != TEXT("Outcome"))
                {
                    return FString::Printf(TEXT("%s: %s"), *Line.Label, *Line.Text);
                }
            }
        }
        // Otherwise the first failing reason now, e.g. a different target was chosen.
        for (const FReasonLine& Line : After.Reasons)
        {
            if (Line.Mark == EReasonMark::Fail && Line.Label != TEXT("Outcome"))
            {
                return FString::Printf(TEXT("%s: %s"), *Line.Label, *Line.Text);
            }
        }
        return After.Summary;
    }
}

// ---------------------------------------------------------------------------
// The comparison
// ---------------------------------------------------------------------------

FString FRescoreComparison::LabelFor(const FEvaluationResult& Result)
{
    if (const FDetectionPreset* Preset = DetectionPresets::FindMatching(Result.Settings))
    {
        return Preset->Id == TEXT("Default") ? FString(TEXT("Demo defaults")) : FString::Printf(TEXT("Preset %s"), *Preset->DisplayName);
    }
    return Result.SettingsLabel;
}

FString FRescoreComparison::Footnote()
{
    return TEXT("Rescoring re-judges the stored samples and framing terms under the new limits. Capture hold, cooldown, "
        "budget and sample rate acted while playing and cannot change the past. The submitted result is not replaced.");
}

FRescoreComparison FRescoreComparison::Build(const FEvaluationResult* InBefore, bool bInBeforeSubmitted, const FEvaluationResult& InAfter)
{
    FRescoreComparison C;
    C.bHasBefore = InBefore != nullptr;
    C.bBeforeSubmitted = bInBeforeSubmitted && C.bHasBefore;
    C.After = InAfter;
    C.AfterLabel = LabelFor(InAfter);
    if (InBefore)
    {
        C.Before = *InBefore;
        C.BeforeLabel = LabelFor(*InBefore);
    }

    // Flags: the same records judged twice, matched by number.
    for (const FFlagResult& AfterFlag : C.After.Flags)
    {
        FRescoreFlagRow Row;
        Row.Number = AfterFlag.Number;
        Row.Time = AfterFlag.Time;
        Row.After = AfterFlag.Outcome;
        Row.bDuplicateAfter = AfterFlag.bDuplicate;

        const FFlagResult* BeforeFlag = nullptr;
        if (C.bHasBefore)
        {
            BeforeFlag = C.Before.Flags.FindByPredicate([&AfterFlag](const FFlagResult& F) { return F.Number == AfterFlag.Number; });
        }
        if (BeforeFlag)
        {
            Row.bHasBefore = true;
            Row.Before = BeforeFlag->Outcome;
            Row.bDuplicateBefore = BeforeFlag->bDuplicate;
            Row.bChanged = Row.Before != Row.After || Row.bDuplicateBefore != Row.bDuplicateAfter;
            if (Row.bChanged)
            {
                Row.Why = RescoreWhyChanged(*BeforeFlag, AfterFlag);
            }
        }
        C.ChangedFlags += Row.bChanged ? 1 : 0;
        C.Flags.Add(Row);
    }

    // Stations: matched by Id.
    for (const FStationResult& AfterStation : C.After.Stations)
    {
        FRescoreStationRow Row;
        Row.StationId = AfterStation.StationId;
        Row.Variant = AfterStation.Variant;
        Row.After = AfterStation.Outcome;

        const FStationResult* BeforeStation = nullptr;
        if (C.bHasBefore)
        {
            BeforeStation = C.Before.Stations.FindByPredicate([&AfterStation](const FStationResult& S) { return S.StationId == AfterStation.StationId; });
        }
        if (BeforeStation)
        {
            Row.bHasBefore = true;
            Row.Before = BeforeStation->Outcome;
            Row.bChanged = Row.Before != Row.After;
        }
        C.ChangedStations += Row.bChanged ? 1 : 0;
        C.Stations.Add(Row);
    }

    return C;
}

TArray<FRescoreMeasureRow> FRescoreComparison::MeasureRows() const
{
    auto Measures = [](const FEvaluationResult& R)
    {
        return TArray<FString>{
            FString::Printf(TEXT("%.1f of %.1f"), R.Grade, R.MaxGrade),
            FString::Printf(TEXT("%d of %d"), R.HitCount, R.HazardousCount),
            FString::Printf(TEXT("%d (%d flags)"), R.FalseAlarmStations, R.FalseAlarmFlags),
            FString::Printf(TEXT("%.2f, %.2f"), R.HitRate, R.FalseAlarmRate),
            FString::Printf(TEXT("%.2f, %.2f"), R.DPrime, R.Criterion),
            FString::Printf(TEXT("%.2f"), R.RecognitionDPrime),
            FString::Printf(TEXT("%.0f%%"), R.SearchCoverage * 100.f),
            R.ClassificationAccuracy < 0.f ? FString(TEXT("none")) : FString::Printf(TEXT("%.0f%%"), R.ClassificationAccuracy * 100.f),
            R.Pattern.bRaised ? FString(TEXT("raised")) : FString(TEXT("none")),
        };
    };

    static const TCHAR* Labels[] = {
        TEXT("Grade"), TEXT("Hits"), TEXT("False alarms"), TEXT("H, F"), TEXT("d', c"),
        TEXT("Recognition d'"), TEXT("Coverage"), TEXT("Classification"), TEXT("Pattern"),
    };

    const TArray<FString> AfterValues = Measures(After);
    const TArray<FString> BeforeValues = bHasBefore ? Measures(Before) : TArray<FString>();

    TArray<FRescoreMeasureRow> Rows;
    for (int32 Index = 0; Index < AfterValues.Num(); ++Index)
    {
        FRescoreMeasureRow Row;
        Row.Label = Labels[Index];
        Row.After = AfterValues[Index];
        Row.Before = bHasBefore ? BeforeValues[Index] : FString(TEXT("-"));
        Row.bChanged = bHasBefore && Row.Before != Row.After;
        Rows.Add(Row);
    }
    return Rows;
}

FString FRescoreComparison::ToText() const
{
    FString Out = FString::Printf(TEXT("RESCORE (rule %s)\n"), *After.RuleVersion);
    Out += bHasBefore
        ? FString::Printf(TEXT("Before  %s  (%s result, evaluated at %s)\n"), *BeforeLabel,
            bBeforeSubmitted ? TEXT("submitted") : TEXT("latest live"), *FDetectionEvaluator::Clock(Before.EvaluatedAt))
        : FString(TEXT("Before  none: nothing had been evaluated yet\n"));
    Out += FString::Printf(TEXT("After   %s  (evaluated at %s)\n\n"), *AfterLabel, *FDetectionEvaluator::Clock(After.EvaluatedAt));

    for (const FRescoreFlagRow& Row : Flags)
    {
        Out += FString::Printf(TEXT("Flag %d  %s  %-20s -> %-20s%s\n"), Row.Number, *FDetectionEvaluator::Clock(Row.Time),
            Row.bHasBefore ? *RescoreFlagName(Row.Before, Row.bDuplicateBefore) : TEXT("-"), *RescoreFlagName(Row.After, Row.bDuplicateAfter),
            Row.bChanged ? *FString::Printf(TEXT("  CHANGED: %s"), *Row.Why) : TEXT(""));
    }
    if (Flags.Num() == 0)
    {
        Out += TEXT("No flags in this session.\n");
    }

    Out += TEXT("\n");
    for (const FRescoreStationRow& Row : Stations)
    {
        Out += FString::Printf(TEXT("Station %s (%s)  %-20s -> %s%s\n"), *Row.StationId.ToString(),
            *UEnum::GetDisplayValueAsText(Row.Variant).ToString().ToLower(),
            Row.bHasBefore ? *RescoreStationName(Row.Before) : TEXT("-"), *RescoreStationName(Row.After), Row.bChanged ? TEXT("  CHANGED") : TEXT(""));
    }

    Out += TEXT("\n");
    for (const FRescoreMeasureRow& Row : MeasureRows())
    {
        Out += FString::Printf(TEXT("%-16s %-16s -> %s%s\n"), *Row.Label, *Row.Before, *Row.After, Row.bChanged ? TEXT("  CHANGED") : TEXT(""));
    }

    Out += TEXT("\n") + Footnote() + TEXT("\n");
    return Out;
}

// ---------------------------------------------------------------------------
// The panel
// ---------------------------------------------------------------------------

void URescorePanelWidget::NativeConstruct()
{
    Super::NativeConstruct();
    // Display only: clicks go through to the settings panel and the game.
    SetVisibility(ESlateVisibility::HitTestInvisible);
}

void URescorePanelWidget::SetComparison(const FRescoreComparison& InComparison)
{
    Comparison = InComparison;
    bHasComparison = true; // painted every frame, so the next frame shows it
}

FLinearColor URescorePanelWidget::StationOutcomeColour(EStationOutcome Outcome)
{
    switch (Outcome)
    {
    case EStationOutcome::VerifiedHit:      return UScoringComponent::OutcomeColour(EFlagOutcome::VerifiedHit);
    case EStationOutcome::MisclassifiedHit: return UScoringComponent::OutcomeColour(EFlagOutcome::MisclassifiedHit);
    case EStationOutcome::UnsupportedHit:   return UScoringComponent::OutcomeColour(EFlagOutcome::UnsupportedHit);
    case EStationOutcome::FalseAlarm:       return UScoringComponent::OutcomeColour(EFlagOutcome::FalseAlarm);
    case EStationOutcome::CorrectRejection: return FLinearColor(0.45f, 0.80f, 0.95f);
    case EStationOutcome::SeenNotFlagged:   return FLinearColor(0.80f, 0.80f, 0.55f);
    default:                                return FLinearColor(0.60f, 0.60f, 0.60f);
    }
}

int32 URescorePanelWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
    FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
    LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
    if (!bHasComparison)
    {
        return LayerId;
    }

    const FVector2D Size(AllottedGeometry.GetLocalSize());
    const int32 Layer = LayerId + 1;
    const FDemoPainter P{ OutDrawElements, AllottedGeometry, Layer, FCoreStyle::GetDefaultFontStyle(TEXT("Mono"), FontSize) };
    const FRescoreComparison& C = Comparison;

    const FLinearColor White(0.95f, 0.95f, 0.95f);
    const FLinearColor Grey(0.62f, 0.62f, 0.62f);
    const FLinearColor Amber(1.00f, 0.65f, 0.05f);
    const FLinearColor Highlight(1.00f, 0.65f, 0.05f, 0.14f);

    // Changed from the guide's 0.6: the mono font's real advance is 0.8 units per point (see FDemoPainter::TextWidth).
    // With 0.6, longer labels ran into the next column and the Why text ran past the panel's right edge.
    const double CharW = FontSize * 0.8;
    const double LineH = FontSize * 1.75;
    const double Pad = 14.0;

    // Placement: centred in the space left of the settings panel.
    const double Available = FMath::Max(Size.X - RightReserve - 16.0, 320.0);
    const double Width = FMath::Min(static_cast<double>(MaxWidth), Available - 16.0);
    const double X0 = FMath::Max(16.0, (Available - Width) * 0.5);
    const int32 Chars = FMath::Max(40, FMath::FloorToInt((Width - 2.0 * Pad) / CharW));

    // The footnote, wrapped on spaces to the panel width.
    TArray<FString> NoteLines;
    {
        TArray<FString> Words;
        FRescoreComparison::Footnote().ParseIntoArray(Words, TEXT(" "));
        FString Line;
        for (const FString& Word : Words)
        {
            if (!Line.IsEmpty() && Line.Len() + Word.Len() + 1 > Chars)
            {
                NoteLines.Add(Line);
                Line.Reset();
            }
            Line += Line.IsEmpty() ? Word : FString(TEXT(" ")) + Word;
        }
        if (!Line.IsEmpty())
        {
            NoteLines.Add(Line);
        }
    }

    const TArray<FRescoreMeasureRow> Measures = C.MeasureRows();
    const int32 FlagLines = FMath::Max(C.Flags.Num(), 1);
    const int32 Lines = 4 + 1 + FlagLines + 1 + 1 + C.Stations.Num() + 1 + 1 + Measures.Num() + 1 + NoteLines.Num();
    const double Height = Lines * LineH + 2.0 * Pad;
    const double Y0 = FMath::Clamp(static_cast<double>(TopMargin), 8.0, FMath::Max(8.0, Size.Y - Height - 8.0));

    P.Fill(FVector2D(X0, Y0), FVector2D(Width, Height), PanelColor);
    P.Rect(FVector2D(X0, Y0), FVector2D(X0 + Width, Y0 + Height), FLinearColor(1.f, 1.f, 1.f, 0.25f), 1.f);

    const double TextX = X0 + Pad;
    double Y = Y0 + Pad;
    auto Col = [&](int32 CharIndex) { return TextX + CharIndex * CharW; };

    // ---- Header ----
    P.Text(FVector2D(TextX, Y), FString::Printf(TEXT("RESCORE   rule %s"), *C.After.RuleVersion), White);
    const FString ChangedText = FString::Printf(TEXT("%d flag(s) and %d station(s) changed"), C.ChangedFlags, C.ChangedStations);
    P.Text(FVector2D(X0 + Width - Pad - P.TextWidth(ChangedText), Y), ChangedText, (C.ChangedFlags + C.ChangedStations) > 0 ? Amber : Grey);
    Y += LineH * 1.3;

    const FString BeforeLine = C.bHasBefore
        ? FString::Printf(TEXT("Before  %s  (%s result, %s)"), *C.BeforeLabel, C.bBeforeSubmitted ? TEXT("submitted") : TEXT("latest live"),
            *FDetectionEvaluator::Clock(C.Before.EvaluatedAt))
        : FString(TEXT("Before  none: nothing had been evaluated yet"));
    P.Text(FVector2D(TextX, Y), FDemoPainter::Fit(BeforeLine, Chars), Grey);
    Y += LineH;
    P.Text(FVector2D(TextX, Y), FDemoPainter::Fit(FString::Printf(TEXT("After   %s  (now, %s)"), *C.AfterLabel,
        *FDetectionEvaluator::Clock(C.After.EvaluatedAt)), Chars), White);
    Y += LineH * 1.4;

    // ---- Flags ----
    const int32 CTime = 6, CBefore = 16, CAfter = 37, CWhy = 58;
    P.Text(FVector2D(Col(0), Y), TEXT("Flag"), Grey);
    P.Text(FVector2D(Col(CTime), Y), TEXT("Time"), Grey);
    P.Text(FVector2D(Col(CBefore), Y), TEXT("Before"), Grey);
    P.Text(FVector2D(Col(CAfter), Y), TEXT("After"), Grey);
    P.Text(FVector2D(Col(CWhy), Y), TEXT("Why it changed"), Grey);
    Y += LineH;

    if (C.Flags.Num() == 0)
    {
        P.Text(FVector2D(TextX, Y), TEXT("No flags in this session."), Grey);
        Y += LineH;
    }
    for (const FRescoreFlagRow& Row : C.Flags)
    {
        if (Row.bChanged)
        {
            P.Fill(FVector2D(X0 + 4.0, Y - 2.0), FVector2D(Width - 8.0, LineH), Highlight);
        }
        P.Text(FVector2D(Col(0), Y), FString::Printf(TEXT("#%d"), Row.Number), White);
        P.Text(FVector2D(Col(CTime), Y), FDetectionEvaluator::Clock(Row.Time), Grey);
        P.Text(FVector2D(Col(CBefore), Y), Row.bHasBefore ? RescoreFlagName(Row.Before, Row.bDuplicateBefore) : FString(TEXT("-")),
            Row.bHasBefore ? UScoringComponent::OutcomeColour(Row.Before) : Grey);
        P.Text(FVector2D(Col(CAfter), Y), RescoreFlagName(Row.After, Row.bDuplicateAfter), UScoringComponent::OutcomeColour(Row.After));
        if (Row.bChanged)
        {
            P.Text(FVector2D(Col(CWhy), Y), FDemoPainter::Fit(Row.Why, Chars - CWhy), Amber);
        }
        Y += LineH;
    }
    Y += LineH * 0.5;

    // ---- Stations ----
    P.Text(FVector2D(Col(0), Y), TEXT("Station"), Grey);
    P.Text(FVector2D(Col(CBefore), Y), TEXT("Before"), Grey);
    P.Text(FVector2D(Col(CAfter), Y), TEXT("After"), Grey);
    Y += LineH;
    for (const FRescoreStationRow& Row : C.Stations)
    {
        if (Row.bChanged)
        {
            P.Fill(FVector2D(X0 + 4.0, Y - 2.0), FVector2D(Width - 8.0, LineH), Highlight);
        }
        P.Text(FVector2D(Col(0), Y), FString::Printf(TEXT("%s (%s)"), *Row.StationId.ToString(),
            *UEnum::GetDisplayValueAsText(Row.Variant).ToString().ToLower()), White);
        P.Text(FVector2D(Col(CBefore), Y), Row.bHasBefore ? RescoreStationName(Row.Before) : FString(TEXT("-")),
            Row.bHasBefore ? StationOutcomeColour(Row.Before) : Grey);
        P.Text(FVector2D(Col(CAfter), Y), RescoreStationName(Row.After), StationOutcomeColour(Row.After));
        Y += LineH;
    }
    Y += LineH * 0.5;

    // ---- Measures ----
    P.Text(FVector2D(Col(0), Y), TEXT("Measure"), Grey);
    P.Text(FVector2D(Col(CBefore), Y), TEXT("Before"), Grey);
    P.Text(FVector2D(Col(CAfter), Y), TEXT("After"), Grey);
    Y += LineH;
    for (const FRescoreMeasureRow& Row : Measures)
    {
        if (Row.bChanged)
        {
            P.Fill(FVector2D(X0 + 4.0, Y - 2.0), FVector2D(Width - 8.0, LineH), Highlight);
        }
        P.Text(FVector2D(Col(0), Y), Row.Label, White);
        P.Text(FVector2D(Col(CBefore), Y), Row.Before, Grey);
        P.Text(FVector2D(Col(CAfter), Y), Row.After, Row.bChanged ? Amber : White);
        Y += LineH;
    }
    Y += LineH * 0.5;

    // ---- Footnote ----
    for (const FString& NoteLine : NoteLines)
    {
        P.Text(FVector2D(TextX, Y), NoteLine, Grey);
        Y += LineH;
    }

    return Layer + 1;
}
