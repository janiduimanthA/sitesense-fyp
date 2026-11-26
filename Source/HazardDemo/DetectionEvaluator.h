// DetectionEvaluator.h
// Judges a report. Stateless and world-free: give it the settings, the raw observation samples,
// the flags and each station's true answers, and it returns outcomes, reasons, measures and the
// pattern check. The same inputs always give the same result, so it can be rerun under other
// settings (rescoring) and moved to a server later unchanged.
//
// It never reuses live values from the game: episodes and attended time are rebuilt from the raw
// samples under the settings passed in, and framing scores are recomputed from the stored raw terms.

#pragma once

#include "CoreMinimal.h"
#include "HazardDemoTypes.h"

class HAZARDDEMO_API FDetectionEvaluator
{
public:
    /** Printed on every result. Change it whenever the rules or weights change. */
    static constexpr const TCHAR* RuleVersion = TEXT("R1");

    /** Grade weights for rule R1. */
    static constexpr float VerifiedWeight = 1.0f;
    static constexpr float MisclassifiedWeight = 0.5f;
    static constexpr float FalseAlarmWeight = -0.5f;

    /** Pattern check limits. */
    static constexpr int32 RegularRunFlags = 4;
    static constexpr float RegularMaxDeviation = 0.2f;
    static constexpr int32 WithoutEvidenceLimit = 3;

    static FEvaluationResult Evaluate(const FDetectionSettings& Settings, const TArray<FObsSample>& History,
        const TArray<FFlagRecord>& Flags, const TArray<FStationTruth>& Stations, bool bPractice, float EvaluatedAt);

    /** Inverse of the standard normal distribution (Acklam's approximation, about 1e-9 accurate). */
    static double InverseNormal(double P);

    /** "Demo defaults", or "Custom: " followed by every setting that differs from the defaults. */
    static FString SettingsLabel(const FDetectionSettings& Settings);

    static FString OutcomeName(EFlagOutcome Outcome);
    static FString StationOutcomeName(EStationOutcome Outcome);

    /** World seconds as mm:ss.s. */
    static FString Clock(float Seconds);

    // ---- Text for the summary panel, the log and the saved file ----

    /** One flag's full reason chain, one labelled line per reason. */
    static FString FormatFlagChain(const FFlagResult& Result);

    /** One line per station. */
    static FString FormatStations(const FEvaluationResult& Result);

    /** Rates, d' and c, coverage, accuracy and the grade. */
    static FString FormatMeasures(const FEvaluationResult& Result);

    static FString FormatPattern(const FEvaluationResult& Result);

    /** Everything above, with a header naming the rule version and settings. */
    static FString FormatReport(const FEvaluationResult& Result);
};
