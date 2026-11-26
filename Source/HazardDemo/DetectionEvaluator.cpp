// DetectionEvaluator.cpp

#include "DetectionEvaluator.h"
#include "ObservationTimeline.h"
#include "UObject/UnrealType.h"

namespace
{
    // Not called Slack: unity builds put this ahead of engine templates whose parameters are called Slack (C4459).
    constexpr float EvaluatorSlack = 1e-3f;
    const TCHAR* const Tick = TEXT("✓");
    const TCHAR* const Cross = TEXT("✗");

    FReasonLine Reason(const TCHAR* Label, const FString& Text, EReasonMark Mark = EReasonMark::Info)
    {
        FReasonLine Line;
        Line.Label = Label;
        Line.Text = Text;
        Line.Mark = Mark;
        return Line;
    }

    FString VariantName(EHazardVariant Variant)
    {
        return Variant == EHazardVariant::Hazardous ? TEXT("HAZARDOUS") : TEXT("SAFE");
    }

    FString TypeName(EHazardType Type)
    {
        return UEnum::GetDisplayValueAsText(Type).ToString();
    }

    FString ConsequenceName(EHazardConsequence Consequence)
    {
        return UEnum::GetDisplayValueAsText(Consequence).ToString();
    }

    const FStationTruth* FindTruth(const TArray<FStationTruth>& Stations, FName Id)
    {
        for (const FStationTruth& Truth : Stations)
        {
            if (Truth.StationId == Id)
            {
                return &Truth;
            }
        }
        return nullptr;
    }

    /** Stored framing terms, re-scored under the evaluation's settings. */
    struct FScoredFraming
    {
        const FFramingTerms* Terms = nullptr;
        float SizeTerm = 0.f;
        float Score = 0.f;
        bool bCandidate = false;
    };

    TArray<FScoredFraming> ScoreFraming(const FFlagRecord& Flag, const FDetectionSettings& S)
    {
        TArray<FScoredFraming> Out;
        for (const FFramingTerms& Terms : Flag.Framing)
        {
            FScoredFraming Scored;
            Scored.Terms = &Terms;
            Scored.SizeTerm = S.TargetFrameShare > 0.f ? FMath::Min(1.f, Terms.AreaShare / S.TargetFrameShare) : 1.f;
            Scored.Score = Terms.InFrame * Terms.Visible * Scored.SizeTerm * Terms.Centring;
            Scored.bCandidate = Scored.Score >= S.FramingMin;
            Out.Add(Scored);
        }
        return Out;
    }

    /** The weakest of the four framing terms, in words: why a station was not framed well enough. */
    FString WeakestTerm(const FScoredFraming& Scored)
    {
        const float Values[4] = { Scored.Terms->InFrame, Scored.Terms->Visible, Scored.SizeTerm, Scored.Terms->Centring };
        int32 Weakest = 0;
        for (int32 Index = 1; Index < 4; ++Index)
        {
            if (Values[Index] < Values[Weakest])
            {
                Weakest = Index;
            }
        }

        // FString::Printf needs a literal format string, so each case has its own.
        switch (Weakest)
        {
        case 0:  return FString::Printf(TEXT("in frame %.2f: partly outside the photo"), Values[0]);
        case 1:  return FString::Printf(TEXT("visible %.2f: mostly blocked"), Values[1]);
        case 2:  return FString::Printf(TEXT("size %.2f: too small in frame"), Values[2]);
        default: return FString::Printf(TEXT("centred %.2f: far from the centre"), Values[3]);
        }
    }

    /** What the evidence before a moment consisted of. */
    struct FEvidenceDetail
    {
        int32 Episodes = 0;      // episodes that counted before the moment
        float FirstStart = -1.f; // start of the first of them
        float LongestRun = 0.f;  // longest run before the moment, counted or not
    };

    FEvidenceDetail DescribeEvidence(const FEpisodeTracker& Tracker, float Time, float EpisodeMinSec)
    {
        FEvidenceDetail Detail;
        for (const FEpisode& Episode : Tracker.GetEpisodes())
        {
            if (Episode.StartTime >= Time)
            {
                continue;
            }
            const float Part = Episode.EndTime <= Time ? Episode.DurationSec : Time - Episode.StartTime;
            Detail.LongestRun = FMath::Max(Detail.LongestRun, Part);

            const bool bCountedBefore = Episode.EndTime <= Time ? Episode.bCounted : Part >= EpisodeMinSec - EvaluatorSlack;
            if (bCountedBefore)
            {
                ++Detail.Episodes;
                if (Detail.FirstStart < 0.f)
                {
                    Detail.FirstStart = Episode.StartTime;
                }
            }
        }
        return Detail;
    }

    /** Log-linear corrected rates, d' and c. */
    void Rates(int32 Hits, int32 Signals, int32 FalseAlarms, int32 Noise, float& OutH, float& OutF, float& OutD, float& OutC)
    {
        OutH = (Hits + 0.5f) / (Signals + 1.f);
        OutF = (FalseAlarms + 0.5f) / (Noise + 1.f);
        const double ZH = FDetectionEvaluator::InverseNormal(OutH);
        const double ZF = FDetectionEvaluator::InverseNormal(OutF);
        OutD = static_cast<float>(ZH - ZF);
        OutC = static_cast<float>(-0.5 * (ZH + ZF));
    }

    // Not called ReadSetting: unity builds merge this file with DemoSettingsSubsystem.cpp, which has its own (a redefinition).
    bool ReadSettingValue(const FProperty* Property, const FDetectionSettings& From, double& OutValue)
    {
        const void* ValuePtr = Property->ContainerPtrToValuePtr<void>(&From);
        if (const FFloatProperty* FloatProperty = CastField<FFloatProperty>(Property))
        {
            OutValue = FloatProperty->GetPropertyValue(ValuePtr);
            return true;
        }
        if (const FIntProperty* IntProperty = CastField<FIntProperty>(Property))
        {
            OutValue = IntProperty->GetPropertyValue(ValuePtr);
            return true;
        }
        return false;
    }

    FString Percent(int32 Part, int32 Whole)
    {
        return Whole > 0 ? FString::Printf(TEXT("%.0f%%"), 100.f * Part / Whole) : FString(TEXT("n/a"));
    }
}

// ---------------------------------------------------------------------------
// Evaluation
// ---------------------------------------------------------------------------

FEvaluationResult FDetectionEvaluator::Evaluate(const FDetectionSettings& S, const TArray<FObsSample>& History,
    const TArray<FFlagRecord>& Flags, const TArray<FStationTruth>& Stations, bool bPractice, float EvaluatedAt)
{
    FEvaluationResult R;
    R.RuleVersion = RuleVersion;
    R.SettingsLabel = SettingsLabel(S);
    R.Settings = S;
    R.EvaluatedAt = EvaluatedAt;
    R.bPractice = bPractice;

    // 1. Rebuild every station's timeline from the raw samples, with the checks recomputed under these settings.
    const TMap<FName, FEpisodeTracker> Trackers = HazardTimeline::Replay(History, S, /*bRecomputeChecks=*/ true);

    // 2. Judge each flag in capture order.
    TMap<FName, int32> FirstFlagOnStation;

    for (const FFlagRecord& Flag : Flags)
    {
        FFlagResult FR;
        FR.Number = Flag.Number;
        FR.Time = Flag.Time;

        if (!Flag.bClassified)
        {
            FR.Outcome = EFlagOutcome::Pending;
            FR.Summary = TEXT("Pending: not classified yet");
            FR.Reasons.Add(Reason(TEXT("Outcome"), TEXT("PENDING")));
            R.Flags.Add(FR);
            continue;
        }

        // Framing, re-scored from the stored raw terms.
        const TArray<FScoredFraming> Scored = ScoreFraming(Flag, S);
        for (int32 Index = 0; Index < Scored.Num(); ++Index)
        {
            const FScoredFraming& Sf = Scored[Index];
            FR.Reasons.Add(Reason(Index == 0 ? TEXT("Framing") : TEXT(""),
                FString::Printf(TEXT("Station %s  F %.2f %s %.2f  (in frame %.2f, visible %.2f, size %.2f, centred %.2f)"),
                    *Sf.Terms->StationId.ToString(), Sf.Score, Sf.bCandidate ? TEXT(">=") : TEXT("<"), S.FramingMin,
                    Sf.Terms->InFrame, Sf.Terms->Visible, Sf.SizeTerm, Sf.Terms->Centring),
                Sf.bCandidate ? EReasonMark::Pass : EReasonMark::Info));
        }

        // Target: the best candidate whose true type matches the answer, otherwise the best candidate (same rule as the tablet).
        const FScoredFraming* Best = nullptr;
        const FScoredFraming* BestMatching = nullptr;
        const FScoredFraming* Closest = nullptr;
        int32 Candidates = 0;
        for (const FScoredFraming& Sf : Scored)
        {
            if (!Closest || Sf.Score > Closest->Score)
            {
                Closest = &Sf;
            }
            if (!Sf.bCandidate)
            {
                continue;
            }
            ++Candidates;
            if (!Best || Sf.Score > Best->Score)
            {
                Best = &Sf;
            }
            const FStationTruth* Truth = FindTruth(Stations, Sf.Terms->StationId);
            if (Truth && Truth->TrueType == Flag.ChosenType && (!BestMatching || Sf.Score > BestMatching->Score))
            {
                BestMatching = &Sf;
            }
        }
        const FScoredFraming* Target = BestMatching ? BestMatching : Best;
        FR.bAmbiguous = Candidates > 1;

        if (!Target)
        {
            FR.Reasons.Add(Reason(TEXT("Target"), Closest
                ? FString::Printf(TEXT("no station reached %.2f; best was Station %s at %.2f (%s)"),
                    S.FramingMin, *Closest->Terms->StationId.ToString(), Closest->Score, *WeakestTerm(*Closest))
                : FString(TEXT("no station in the photo")), EReasonMark::Fail));
            FR.Outcome = EFlagOutcome::Unframed;
            FR.Summary = TEXT("Unframed: no station was framed well enough");
        }
        else
        {
            FR.TargetStation = Target->Terms->StationId;
            FR.Score = Target->Score;
            const FString TargetId = FR.TargetStation.ToString();

            const FString How = Candidates == 1
                ? FString(TEXT("only candidate"))
                : (BestMatching
                    ? FString::Printf(TEXT("chosen over %d other candidate(s) by type match"), Candidates - 1)
                    : FString::Printf(TEXT("chosen over %d other candidate(s) by highest F; none matched the type"), Candidates - 1));
            FR.Reasons.Add(Reason(TEXT("Target"), FString::Printf(TEXT("Station %s, %s"), *TargetId, *How)));

            // Evidence: attended time on the target before the hold began, rebuilt from the raw samples.
            const FEpisodeTracker* Tracker = Trackers.Find(FR.TargetStation);
            FR.EvidenceSec = Tracker ? Tracker->GetAttendedSecBefore(Flag.HoldStartTime, S.EpisodeMinSec) : 0.f;
            FR.bSupported = FR.EvidenceSec >= S.AttendedMinSec - EvaluatorSlack;

            FString Evidence = FString::Printf(TEXT("%.1f s attended before the hold %s %.1f s"),
                FR.EvidenceSec, FR.bSupported ? TEXT(">=") : TEXT("<"), S.AttendedMinSec);
            const FEvidenceDetail Detail = Tracker ? DescribeEvidence(*Tracker, Flag.HoldStartTime, S.EpisodeMinSec) : FEvidenceDetail();
            if (Detail.Episodes > 0)
            {
                Evidence += FString::Printf(TEXT("  (%d episode%s, first at %s)"), Detail.Episodes,
                    Detail.Episodes == 1 ? TEXT("") : TEXT("s"), *Clock(Detail.FirstStart));
            }
            else if (Detail.LongestRun > 0.f)
            {
                Evidence += FString::Printf(TEXT("  (longest run %.1f s, under the %.1f s episode minimum)"), Detail.LongestRun, S.EpisodeMinSec);
            }
            else
            {
                Evidence += TEXT("  (never attended before the hold)");
            }
            FR.Reasons.Add(Reason(TEXT("Evidence"), Evidence, FR.bSupported ? EReasonMark::Pass : EReasonMark::Fail));

            // Variant, type and consequence.
            const FStationTruth* Truth = FindTruth(Stations, FR.TargetStation);
            const bool bHazardous = Truth && Truth->Variant == EHazardVariant::Hazardous;
            FR.Reasons.Add(Reason(TEXT("Variant"), FString::Printf(TEXT("Station %s was %s"), *TargetId,
                Truth ? *VariantName(Truth->Variant) : TEXT("UNKNOWN"))));

            FR.bTypeCorrect = Truth && Truth->TrueType == Flag.ChosenType;
            FR.bConsequenceCorrect = Truth && Truth->TrueConsequence == Flag.ChosenConsequence;

            FR.Reasons.Add(Reason(TEXT("Type"), FR.bTypeCorrect
                ? FString::Printf(TEXT("\"%s\" matches"), *TypeName(Flag.ChosenType))
                : FString::Printf(TEXT("\"%s\" chosen; the hazard is %s"), *TypeName(Flag.ChosenType), Truth ? *TypeName(Truth->TrueType) : TEXT("unknown")),
                bHazardous ? (FR.bTypeCorrect ? EReasonMark::Pass : EReasonMark::Fail) : EReasonMark::Info));

            FR.Reasons.Add(Reason(TEXT("Effect"), FR.bConsequenceCorrect
                ? FString::Printf(TEXT("\"%s\" matches (reported, not scored)"), *ConsequenceName(Flag.ChosenConsequence))
                : FString::Printf(TEXT("\"%s\" chosen; expected %s (reported, not scored)"), *ConsequenceName(Flag.ChosenConsequence),
                    Truth ? *ConsequenceName(Truth->TrueConsequence) : TEXT("unknown"))));

            // Outcome, by the design's table.
            if (!bHazardous)
            {
                FR.Outcome = EFlagOutcome::FalseAlarm;
                FR.Summary = TEXT("False alarm: a safe condition was reported as a hazard");
            }
            else if (!FR.bSupported)
            {
                FR.Outcome = EFlagOutcome::UnsupportedHit;
                FR.Summary = TEXT("Unsupported hit: framed correctly, but no evidence it was examined first");
            }
            else if (FR.bTypeCorrect)
            {
                FR.Outcome = EFlagOutcome::VerifiedHit;
                FR.Summary = TEXT("Verified hit: saw it and knew what it was");
            }
            else
            {
                FR.Outcome = EFlagOutcome::MisclassifiedHit;
                FR.Summary = TEXT("Misclassified hit: saw it, but chose the wrong hazard type");
            }
        }

        // Deleted flags keep their target and evidence (the pattern check uses them) but are not judged.
        if (Flag.bDeleted)
        {
            FR.Outcome = EFlagOutcome::Deleted;
            FR.Summary = FString::Printf(TEXT("Deleted at %s; not judged"), *Clock(Flag.DeletedTime));
        }
        else if (!FR.TargetStation.IsNone())
        {
            if (const int32* First = FirstFlagOnStation.Find(FR.TargetStation))
            {
                FR.bDuplicate = true;
                FR.Summary += FString::Printf(TEXT(" (duplicate: Station %s already reported in flag #%d)"), *FR.TargetStation.ToString(), *First);
            }
            else
            {
                FirstFlagOnStation.Add(FR.TargetStation, FR.Number);
            }
        }

        const EReasonMark OutcomeMark = FR.Outcome == EFlagOutcome::VerifiedHit ? EReasonMark::Pass
            : (FR.Outcome == EFlagOutcome::Deleted || FR.Outcome == EFlagOutcome::MisclassifiedHit) ? EReasonMark::Info
            : EReasonMark::Fail;
        FR.Reasons.Add(Reason(TEXT("Outcome"), OutcomeName(FR.Outcome).ToUpper() + (FR.bDuplicate ? TEXT(" (duplicate)") : TEXT("")), OutcomeMark));

        R.Flags.Add(FR);
    }

    // 3. Each station's outcome, from its best flag or from how it was looked at.
    int32 ObservedStations = 0;
    int32 ObservedHazardous = 0;
    int32 ObservedSafe = 0;
    int32 ObservedHits = 0;
    int32 ObservedFalseAlarms = 0;

    for (const FStationTruth& Truth : Stations)
    {
        FStationResult SR;
        SR.StationId = Truth.StationId;
        SR.Variant = Truth.Variant;

        if (const FEpisodeTracker* Tracker = Trackers.Find(Truth.StationId))
        {
            const FStationObsState& State = Tracker->GetState();
            SR.AttendedSec = State.AttendedSec;
            SR.bObserved = State.bObserved;
            SR.ObservedTime = State.ObservedTime;
        }

        bool bVerified = false;
        bool bMisclassified = false;
        bool bUnsupported = false;
        for (const FFlagResult& FR : R.Flags)
        {
            if (FR.TargetStation != Truth.StationId || FR.Outcome == EFlagOutcome::Deleted || FR.Outcome == EFlagOutcome::Pending)
            {
                continue;
            }
            ++SR.FlagCount;
            bVerified |= FR.Outcome == EFlagOutcome::VerifiedHit;
            bMisclassified |= FR.Outcome == EFlagOutcome::MisclassifiedHit;
            bUnsupported |= FR.Outcome == EFlagOutcome::UnsupportedHit;
        }

        const FString Looked = SR.bObserved
            ? FString::Printf(TEXT("observed for %.1f s"), SR.AttendedSec)
            : (SR.AttendedSec > 0.f
                ? FString::Printf(TEXT("attended for %.1f s, under the %.1f s limit"), SR.AttendedSec, S.AttendedMinSec)
                : FString(TEXT("never attended")));
        const FString Prefix = FString::Printf(TEXT("Station %s (%s): %s"), *Truth.StationId.ToString(),
            Truth.Variant == EHazardVariant::Hazardous ? TEXT("hazardous") : TEXT("safe"), *Looked);

        if (Truth.Variant == EHazardVariant::Hazardous)
        {
            ++R.HazardousCount;
            if (bVerified)
            {
                SR.Outcome = EStationOutcome::VerifiedHit;
                SR.Reason = Prefix + TEXT(", flagged with the right type, so verified hit");
            }
            else if (bMisclassified)
            {
                SR.Outcome = EStationOutcome::MisclassifiedHit;
                SR.Reason = Prefix + TEXT(", flagged with the wrong type, so misclassified hit");
            }
            else if (bUnsupported)
            {
                SR.Outcome = EStationOutcome::UnsupportedHit;
                SR.Reason = Prefix + TEXT(", flagged without enough prior observation, so unsupported hit (a miss)");
            }
            else if (SR.bObserved)
            {
                SR.Outcome = EStationOutcome::SeenNotFlagged;
                SR.Reason = Prefix + TEXT(", not flagged, so seen but not flagged (a recognition failure)");
            }
            else
            {
                SR.Outcome = EStationOutcome::NeverSeen;
                SR.Reason = Prefix + TEXT(", not flagged, so never seen (a search failure)");
            }

            R.HitCount += (bVerified || bMisclassified) ? 1 : 0;
            R.VerifiedCount += bVerified ? 1 : 0;
            R.MisclassifiedCount += (!bVerified && bMisclassified) ? 1 : 0;
        }
        else
        {
            ++R.SafeCount;
            if (SR.FlagCount > 0)
            {
                SR.Outcome = EStationOutcome::FalseAlarm;
                SR.Reason = Prefix + FString::Printf(TEXT(", flagged %d time%s, so false alarm"), SR.FlagCount, SR.FlagCount == 1 ? TEXT("") : TEXT("s"));
                ++R.FalseAlarmStations;
            }
            else if (SR.bObserved)
            {
                SR.Outcome = EStationOutcome::CorrectRejection;
                SR.Reason = Prefix + TEXT(", not flagged, so correct rejection");
            }
            else
            {
                SR.Outcome = EStationOutcome::NotInspected;
                SR.Reason = Prefix + TEXT(", not flagged, so not inspected (no evidence either way)");
            }
        }

        if (SR.bObserved)
        {
            ++ObservedStations;
            if (Truth.Variant == EHazardVariant::Hazardous)
            {
                ++ObservedHazardous;
                ObservedHits += (bVerified || bMisclassified) ? 1 : 0;
            }
            else
            {
                ++ObservedSafe;
                ObservedFalseAlarms += SR.FlagCount > 0 ? 1 : 0;
            }
        }

        R.Stations.Add(SR);
    }

    for (const FFlagResult& FR : R.Flags)
    {
        R.FalseAlarmFlags += FR.Outcome == EFlagOutcome::FalseAlarm ? 1 : 0;
    }

    // 4. Measures.
    Rates(R.HitCount, R.HazardousCount, R.FalseAlarmStations, R.SafeCount, R.HitRate, R.FalseAlarmRate, R.DPrime, R.Criterion);

    float IgnoredH = 0.f, IgnoredF = 0.f, IgnoredC = 0.f;
    Rates(ObservedHits, ObservedHazardous, ObservedFalseAlarms, ObservedSafe, IgnoredH, IgnoredF, R.RecognitionDPrime, IgnoredC);

    R.SearchCoverage = Stations.Num() > 0 ? static_cast<float>(ObservedStations) / Stations.Num() : 0.f;
    R.ClassificationAccuracy = (R.VerifiedCount + R.MisclassifiedCount) > 0
        ? static_cast<float>(R.VerifiedCount) / (R.VerifiedCount + R.MisclassifiedCount)
        : -1.f;

    R.Grade = VerifiedWeight * R.VerifiedCount + MisclassifiedWeight * R.MisclassifiedCount + FalseAlarmWeight * R.FalseAlarmFlags;
    R.MaxGrade = VerifiedWeight * R.HazardousCount;

    // 5. Pattern check, over every capture including deleted ones.
    FPatternResult& P = R.Pattern;
    float BestDeviation = TNumericLimits<float>::Max();
    for (int32 Index = 0; Index + RegularRunFlags - 1 < Flags.Num(); ++Index)
    {
        TArray<float> Gaps;
        for (int32 Step = 0; Step < RegularRunFlags - 1; ++Step)
        {
            Gaps.Add(Flags[Index + Step + 1].Time - Flags[Index + Step].Time);
        }
        float Mean = 0.f;
        for (float Gap : Gaps)
        {
            Mean += Gap;
        }
        Mean /= Gaps.Num();
        if (Mean <= 0.f)
        {
            continue;
        }
        float Deviation = 0.f;
        for (float Gap : Gaps)
        {
            Deviation = FMath::Max(Deviation, FMath::Abs(Gap - Mean) / Mean);
        }
        if (Deviation < RegularMaxDeviation && Deviation < BestDeviation)
        {
            BestDeviation = Deviation;
            P.bRegularSpacing = true;
            P.RegularRunStart = Flags[Index].Number;
            P.MeanGapSec = Mean;
            P.MaxDeviationShare = Deviation;
        }
    }

    TArray<FString> Unsupported;
    for (const FFlagResult& FR : R.Flags)
    {
        if (FR.Outcome != EFlagOutcome::Pending && !FR.bSupported)
        {
            Unsupported.Add(FString::Printf(TEXT("#%d"), FR.Number));
        }
    }
    P.WithoutEvidenceCount = Unsupported.Num();
    P.bWithoutEvidence = P.WithoutEvidenceCount >= WithoutEvidenceLimit;
    P.bRaised = P.bRegularSpacing || P.bWithoutEvidence;

    TArray<FString> Parts;
    if (P.bRegularSpacing)
    {
        Parts.Add(FString::Printf(TEXT("%d captures from #%d at near-constant spacing (mean gap %.2f s, every gap within %.0f%% of it)"),
            RegularRunFlags, P.RegularRunStart, P.MeanGapSec, P.MaxDeviationShare * 100.f));
    }
    if (P.bWithoutEvidence)
    {
        Parts.Add(FString::Printf(TEXT("%d captures without evidence on their target (%s)"), P.WithoutEvidenceCount, *FString::Join(Unsupported, TEXT(", "))));
    }
    P.Description = Parts.Num() > 0 ? FString::Join(Parts, TEXT("; ")) : FString(TEXT("none"));

    return R;
}

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

double FDetectionEvaluator::InverseNormal(double P)
{
    // Peter J. Acklam's rational approximation; relative error below 1.15e-9.
    static const double A[] = { -3.969683028665376e+01, 2.209460984245205e+02, -2.759285104469687e+02,
        1.383577518672690e+02, -3.066479806614716e+01, 2.506628277459239e+00 };
    static const double B[] = { -5.447609879822406e+01, 1.615858368580409e+02, -1.556989798598866e+02,
        6.680131188771972e+01, -1.328068155288572e+01 };
    static const double C[] = { -7.784894002430293e-03, -3.223964580411365e-01, -2.400758277161838e+00,
        -2.549732539343734e+00, 4.374664141464968e+00, 2.938163982698783e+00 };
    static const double D[] = { 7.784695709041462e-03, 3.224671290700398e-01, 2.445134137142996e+00,
        3.754408661907416e+00 };

    P = FMath::Clamp(P, 1e-12, 1.0 - 1e-12);
    const double Low = 0.02425;

    if (P < Low)
    {
        const double Q = FMath::Sqrt(-2.0 * FMath::Loge(P));
        return (((((C[0] * Q + C[1]) * Q + C[2]) * Q + C[3]) * Q + C[4]) * Q + C[5]) /
            ((((D[0] * Q + D[1]) * Q + D[2]) * Q + D[3]) * Q + 1.0);
    }
    if (P > 1.0 - Low)
    {
        const double Q = FMath::Sqrt(-2.0 * FMath::Loge(1.0 - P));
        return -(((((C[0] * Q + C[1]) * Q + C[2]) * Q + C[3]) * Q + C[4]) * Q + C[5]) /
            ((((D[0] * Q + D[1]) * Q + D[2]) * Q + D[3]) * Q + 1.0);
    }

    const double Q = P - 0.5;
    const double R = Q * Q;
    return (((((A[0] * R + A[1]) * R + A[2]) * R + A[3]) * R + A[4]) * R + A[5]) * Q /
        (((((B[0] * R + B[1]) * R + B[2]) * R + B[3]) * R + B[4]) * R + 1.0);
}

FString FDetectionEvaluator::SettingsLabel(const FDetectionSettings& Settings)
{
    const FDetectionSettings Defaults;
    TArray<FString> Changes;
    for (TFieldIterator<FProperty> It(FDetectionSettings::StaticStruct()); It; ++It)
    {
        double Value = 0.0;
        double Default = 0.0;
        if (ReadSettingValue(*It, Settings, Value) && ReadSettingValue(*It, Defaults, Default) && !FMath::IsNearlyEqual(Value, Default))
        {
            Changes.Add(FString::Printf(TEXT("%s %g"), *It->GetName(), Value));
        }
    }
    return Changes.Num() == 0 ? FString(TEXT("Demo defaults")) : TEXT("Custom: ") + FString::Join(Changes, TEXT(", "));
}

FString FDetectionEvaluator::OutcomeName(EFlagOutcome Outcome)
{
    return UEnum::GetDisplayValueAsText(Outcome).ToString();
}

FString FDetectionEvaluator::StationOutcomeName(EStationOutcome Outcome)
{
    return UEnum::GetDisplayValueAsText(Outcome).ToString();
}

FString FDetectionEvaluator::Clock(float Seconds)
{
    const float Clamped = FMath::Max(0.f, Seconds);
    const int32 Minutes = FMath::FloorToInt(Clamped / 60.f);
    return FString::Printf(TEXT("%02d:%04.1f"), Minutes, Clamped - Minutes * 60.f);
}

// ---------------------------------------------------------------------------
// Text
// ---------------------------------------------------------------------------

FString FDetectionEvaluator::FormatFlagChain(const FFlagResult& Result)
{
    FString Out = FString::Printf(TEXT("Flag %d · %s\n"), Result.Number, *Clock(Result.Time));
    for (const FReasonLine& Line : Result.Reasons)
    {
        const TCHAR* Mark = Line.Mark == EReasonMark::Pass ? Tick : (Line.Mark == EReasonMark::Fail ? Cross : TEXT(""));
        Out += FString::Printf(TEXT("%-9s %s%s%s\n"), *Line.Label, *Line.Text, *Mark ? TEXT("  ") : TEXT(""), Mark);
    }
    return Out;
}

FString FDetectionEvaluator::FormatStations(const FEvaluationResult& Result)
{
    FString Out;
    for (const FStationResult& Station : Result.Stations)
    {
        Out += Station.Reason + TEXT("\n");
    }
    return Out;
}

FString FDetectionEvaluator::FormatMeasures(const FEvaluationResult& Result)
{
    int32 Observed = 0;
    for (const FStationResult& Station : Result.Stations)
    {
        Observed += Station.bObserved ? 1 : 0;
    }

    FString Out;
    Out += FString::Printf(TEXT("Stations          %d hazardous, %d safe\n"), Result.HazardousCount, Result.SafeCount);
    Out += FString::Printf(TEXT("Hits              %d of %d   H %.2f\n"), Result.HitCount, Result.HazardousCount, Result.HitRate);
    Out += FString::Printf(TEXT("False alarms      %d of %d   F %.2f   (%d false-alarm flag%s)\n"), Result.FalseAlarmStations, Result.SafeCount,
        Result.FalseAlarmRate, Result.FalseAlarmFlags, Result.FalseAlarmFlags == 1 ? TEXT("") : TEXT("s"));
    Out += FString::Printf(TEXT("d' and c          %.2f and %.2f   (log-linear corrected; illustration only)\n"), Result.DPrime, Result.Criterion);
    Out += FString::Printf(TEXT("Recognition d'    %.2f   (observed stations only)\n"), Result.RecognitionDPrime);
    Out += FString::Printf(TEXT("Search coverage   %d of %d observed (%s)\n"), Observed, Result.Stations.Num(), *Percent(Observed, Result.Stations.Num()));
    Out += Result.ClassificationAccuracy >= 0.f
        ? FString::Printf(TEXT("Classification    %d of %d hits with the right type (%.0f%%)\n"), Result.VerifiedCount,
            Result.VerifiedCount + Result.MisclassifiedCount, Result.ClassificationAccuracy * 100.f)
        : FString(TEXT("Classification    n/a (no hits)\n"));
    Out += FString::Printf(TEXT("Grade (rule %s)   %.1f of %.1f   (+%.1f per verified hit, +%.1f per misclassified hit, %.1f per false-alarm flag)\n"),
        *Result.RuleVersion, Result.Grade, Result.MaxGrade, VerifiedWeight, MisclassifiedWeight, FalseAlarmWeight);
    return Out;
}

FString FDetectionEvaluator::FormatPattern(const FEvaluationResult& Result)
{
    return Result.Pattern.bRaised
        ? FString::Printf(TEXT("PATTERN RAISED: %s. The grade is unchanged; the session is marked for instructor review.\n"), *Result.Pattern.Description)
        : FString(TEXT("No pattern raised.\n"));
}

FString FDetectionEvaluator::FormatReport(const FEvaluationResult& Result)
{
    FString Out = FString::Printf(TEXT("EVALUATION   rule %s   settings: %s   evaluated at %s%s\n"),
        *Result.RuleVersion, *Result.SettingsLabel, *Clock(Result.EvaluatedAt), Result.bPractice ? TEXT("   PRACTICE (not research data)") : TEXT(""));

    Out += TEXT("\nFLAGS\n");
    if (Result.Flags.Num() == 0)
    {
        Out += TEXT("No flags.\n");
    }
    for (const FFlagResult& Flag : Result.Flags)
    {
        Out += TEXT("\n") + FormatFlagChain(Flag);
    }

    Out += TEXT("\nSTATIONS\n") + FormatStations(Result);
    Out += TEXT("\nMEASURES\n") + FormatMeasures(Result);
    Out += TEXT("\nPATTERN\n") + FormatPattern(Result);
    return Out;
}
