// HazardDemoTypes.h
// Shared enums, the trace channel, settings and records for the hazard detection demo.
// Step 2 adds FDetectionSettings and FObsSample.
// Step 3 moves the trace channel into HazardSightChannel.h and adds per-point results to FSightTestResult.
// Step 4 adds the sample interval, episodes, per-station state and the event log types.
// Step 5 adds the framing terms and the flag record.

#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"
#include "HazardSightChannel.h"
#include "HazardDemoTypes.generated.h"

class UTextureRenderTarget2D;

UENUM(BlueprintType)
enum class EHazardVariant : uint8
{
    Hazardous UMETA(DisplayName = "Hazardous"),
    Safe      UMETA(DisplayName = "Safe")
};

UENUM(BlueprintType)
enum class EHazardType : uint8
{
    FallingObject   UMETA(DisplayName = "Falling object"),
    FlyingParticles UMETA(DisplayName = "Flying particles"),
    SparksHotMetal  UMETA(DisplayName = "Sparks or hot metal"),
    Dust            UMETA(DisplayName = "Dust"),
    Noise           UMETA(DisplayName = "Noise"),
    LowHeadroom     UMETA(DisplayName = "Low headroom")
};

UENUM(BlueprintType)
enum class EHazardConsequence : uint8
{
    HeadStrike    UMETA(DisplayName = "Head strike"),
    EyeInjury     UMETA(DisplayName = "Eye injury"),
    HearingDamage UMETA(DisplayName = "Hearing damage"),
    LungDisease   UMETA(DisplayName = "Lung disease"),
    Burn          UMETA(DisplayName = "Burn")
};

/** Result of tracing from an eye position to every sample point of one station. */
USTRUCT(BlueprintType)
struct FSightTestResult
{
    GENERATED_BODY()

    /** Sample points with a clear line of sight from the eye. */
    UPROPERTY(BlueprintReadOnly, Category = "Hazard Demo")
    int32 Clear = 0;

    /** Sample points tested. */
    UPROPERTY(BlueprintReadOnly, Category = "Hazard Demo")
    int32 Total = 0;

    /** Clear / Total: the visible share "v" from the design. */
    UPROPERTY(BlueprintReadOnly, Category = "Hazard Demo")
    float VisibleShare = 0.f;

    /** Distance from the eye to the closest point on the evidence box, in cm. */
    UPROPERTY(BlueprintReadOnly, Category = "Hazard Demo")
    float DistanceCm = 0.f;

    /** The sample points tested, in world space (step 3: drawn as spheres). */
    UPROPERTY(BlueprintReadOnly, Category = "Hazard Demo")
    TArray<FVector> Points;

    /** For each entry in Points: true if its line of sight was clear. */
    UPROPERTY(BlueprintReadOnly, Category = "Hazard Demo")
    TArray<bool> PointClear;
};

/**
 * Every threshold the demo uses, in one place.
 * Field names double as the names for the hd.Set console command.
 * Step 2 uses the sampling rate and the six check limits; later steps use the rest.
 */
USTRUCT(BlueprintType)
struct FDetectionSettings
{
    GENERATED_BODY()

    // ---- Sampling (step 2) ----

    /** Observation samples per second. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sampling", meta = (ClampMin = "1", ClampMax = "60"))
    float SampleRateHz = 10.f;

    // ---- The six checks (step 2) ----

    /** 1. In range: camera to the closest point on the evidence box, in cm. A station's own override wins. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Checks", meta = (ClampMin = "0"))
    float MaxDistanceCm = 1000.f;

    /** 3. Near centre: largest angle between the camera's forward direction and the box centre, in degrees. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Checks", meta = (ClampMin = "0", ClampMax = "180"))
    float CentreConeDeg = 8.f;

    /**
     * 4. Big enough: smallest apparent size, in degrees.
     * 8 degrees puts the size limit near 5 m for the step 1 evidence box (half-diagonal about 35 cm).
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Checks", meta = (ClampMin = "0", ClampMax = "180"))
    float MinSizeDeg = 8.f;

    /** 5. Not blocked: smallest share of sample points with a clear line of sight, 0 to 1. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Checks", meta = (ClampMin = "0", ClampMax = "1"))
    float MinVisibleShare = 0.5f;

    /** 6. Steady: largest camera turn rate, in degrees per second (peak since the previous sample). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Checks", meta = (ClampMin = "0"))
    float MaxTurnRateDegPerSec = 30.f;

    // ---- Episodes and attended time (step 4) ----

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Episodes", meta = (ClampMin = "0"))
    float EpisodeMinSec = 0.3f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Episodes", meta = (ClampMin = "0"))
    float AttendedMinSec = 1.0f;

    // ---- Tablet and flags (step 5) ----

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tablet", meta = (ClampMin = "0"))
    float CaptureHoldSec = 0.5f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tablet", meta = (ClampMin = "0"))
    float CooldownSec = 2.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tablet", meta = (ClampMin = "1"))
    int32 FlagBudget = 4;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tablet", meta = (ClampMin = "0", ClampMax = "1"))
    float FramingMin = 0.35f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tablet", meta = (ClampMin = "0", ClampMax = "1"))
    float TargetFrameShare = 0.05f;
};

/**
 * One observation sample of one station. Holds the raw measures as well as the pass results,
 * so every check can be recomputed later under different thresholds.
 */
USTRUCT(BlueprintType)
struct FObsSample
{
    GENERATED_BODY()

    /** World time in seconds when the sample was taken. */
    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    float Time = 0.f;

    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    FName StationId;

    // ---- Raw measures ----

    /** Camera to the closest point on the evidence box, cm. */
    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    float DistanceCm = 0.f;

    /** The range limit in force for this station when sampled, cm. */
    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    float RangeLimitCm = 0.f;

    /** The station's own range override when sampled, cm; 0 when the global setting applied. Used when rescoring. */
    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    float RangeOverrideCm = 0.f;

    /** The time this sample stands for: since the previous round, capped at twice the nominal interval. */
    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    float IntervalSec = 0.1f;

    /** First sample after sampling was paused; replay ends any open episode here, exactly as live did. */
    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    bool bFirstAfterPause = false;

    /** Angle between the camera's forward direction and the box centre, degrees. */
    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    float ThetaDeg = 0.f;

    /** Apparent size, 2 * atan(r / d), degrees. */
    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    float AlphaDeg = 0.f;

    /** Share of sample points with a clear line of sight, 0 to 1. */
    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    float VisibleShare = 0.f;

    /** Peak camera turn rate since the previous sample, degrees per second. */
    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    float TurnRateDegPerSec = 0.f;

    /** Whether the inspection tablet was raised (set from step 5). */
    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    bool bTabletUp = false;

    // ---- Screen position, for the step 3 visuals (0..1 viewport coordinates) ----

    /** Box centre on screen; (-1, -1) when it is behind the camera. */
    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    FVector2D ScreenCentre = FVector2D(-1.0, -1.0);

    /** Bounds of the projected box corners that are in front of the camera. */
    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    FVector2D ScreenRectMin = FVector2D::ZeroVector;

    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    FVector2D ScreenRectMax = FVector2D::ZeroVector;

    // ---- Pass results under the settings in force when sampled ----

    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    bool bInRange = false;

    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    bool bOnScreen = false;

    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    bool bCentred = false;

    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    bool bBigEnough = false;

    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    bool bVisible = false;

    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    bool bSteady = false;

    /** All six checks passed: an attended sample. */
    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    bool bAttended = false;
};

// ---------------------------------------------------------------------------
// Step 4: episodes, attended time and the observed state
// ---------------------------------------------------------------------------

/** What a station's latest sample means over time; drives the red / amber / green colours. */
UENUM(BlueprintType)
enum class EAttendState : uint8
{
    NotAttended UMETA(DisplayName = "Not attended"),
    Building    UMETA(DisplayName = "Attended, episode still under the minimum"),
    Counting    UMETA(DisplayName = "Attended, episode counted")
};

/** One unbroken run of attended samples for one station. */
USTRUCT(BlueprintType)
struct FEpisode
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    FName StationId;

    /** Start of the first attended sample's interval, seconds of world time. */
    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    float StartTime = 0.f;

    /** Time of the last attended sample. */
    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    float EndTime = 0.f;

    /** Sum of the attended samples' intervals. */
    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    float DurationSec = 0.f;

    /** Reached the episode minimum, so it adds to attended time. False for a glance. */
    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    bool bCounted = false;

    /** Still running. */
    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    bool bOpen = false;
};

/** Everything known about how one station has been looked at so far. */
USTRUCT(BlueprintType)
struct FStationObsState
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    FName StationId;

    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    EAttendState CurrentState = EAttendState::NotAttended;

    /** Total duration of counted episodes, including an open one once counted. */
    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    float AttendedSec = 0.f;

    /** Duration of the open episode so far; 0 when none is open. */
    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    float OpenEpisodeSec = 0.f;

    /** Counted episodes (a proxy for fixation count). */
    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    int32 EpisodeCount = 0;

    /** Counted episodes after the first (a proxy for run count). */
    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    int32 Returns = 0;

    /** Episodes that ended under the minimum. */
    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    int32 GlanceCount = 0;

    /** Start of the first counted episode; -1 if none yet. */
    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    float FirstEpisodeTime = -1.f;

    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    float LongestEpisodeSec = 0.f;

    /** Largest apparent size and smallest angle from centre reached in any sample. */
    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    float LargestAlphaDeg = 0.f;

    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    float SmallestThetaDeg = 180.f;

    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    bool bObserved = false;

    /** When attended time first reached the limit; -1 if not yet. */
    UPROPERTY(BlueprintReadOnly, Category = "Observation")
    float ObservedTime = -1.f;
};

// ---------------------------------------------------------------------------
// Step 4: the event log
// ---------------------------------------------------------------------------

UENUM(BlueprintType)
enum class EDemoLogCategory : uint8
{
    Session,
    Settings,
    Check,
    Obs,
    Tablet,
    Flag,
    Eval,
    Pattern
};

USTRUCT(BlueprintType)
struct FDemoLogEntry
{
    GENERATED_BODY()

    /** World time in seconds. */
    UPROPERTY(BlueprintReadOnly, Category = "Log")
    float Time = 0.f;

    UPROPERTY(BlueprintReadOnly, Category = "Log")
    EDemoLogCategory Category = EDemoLogCategory::Session;

    UPROPERTY(BlueprintReadOnly, Category = "Log")
    FString Message;
};

// ---------------------------------------------------------------------------
// Step 5: framing and flags
// ---------------------------------------------------------------------------

/** How well one photo frames one station: F = i * v * min(1, A / A*) * centring. */
USTRUCT(BlueprintType)
struct FFramingTerms
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category = "Flag")
    FName StationId;

    /** i: share of the sample points that project inside the photo. */
    UPROPERTY(BlueprintReadOnly, Category = "Flag")
    float InFrame = 0.f;

    /** v: share of the sample points with a clear line of sight. */
    UPROPERTY(BlueprintReadOnly, Category = "Flag")
    float Visible = 0.f;

    /** A: share of the photo covered by the box's projected rectangle, clipped to the frame. */
    UPROPERTY(BlueprintReadOnly, Category = "Flag")
    float AreaShare = 0.f;

    /** min(1, A / A*). */
    UPROPERTY(BlueprintReadOnly, Category = "Flag")
    float SizeTerm = 0.f;

    /** 1 - (distance from the box centre to the photo centre / half the photo diagonal). */
    UPROPERTY(BlueprintReadOnly, Category = "Flag")
    float Centring = 0.f;

    /** F, the product of the four terms. */
    UPROPERTY(BlueprintReadOnly, Category = "Flag")
    float Score = 0.f;

    /** F reached the framing minimum. */
    UPROPERTY(BlueprintReadOnly, Category = "Flag")
    bool bCandidate = false;

    /** Attended time this station had before the hold began: the evidence behind the flag. */
    UPROPERTY(BlueprintReadOnly, Category = "Flag")
    float EvidenceSec = 0.f;
};

/** One flag: the capture, its framing of every station, the student's answers and what happened to it. */
USTRUCT(BlueprintType)
struct FFlagRecord
{
    GENERATED_BODY()

    /** 1-based number shown to the student. */
    UPROPERTY(BlueprintReadOnly, Category = "Flag")
    int32 Number = 0;

    /** When the capture was taken (world seconds). */
    UPROPERTY(BlueprintReadOnly, Category = "Flag")
    float Time = 0.f;

    /** When the steady hold that led to the capture began. Evidence counts only before this. */
    UPROPERTY(BlueprintReadOnly, Category = "Flag")
    float HoldStartTime = 0.f;

    UPROPERTY(BlueprintReadOnly, Category = "Flag")
    FVector CameraLocation = FVector::ZeroVector;

    UPROPERTY(BlueprintReadOnly, Category = "Flag")
    FRotator CameraRotation = FRotator::ZeroRotator;

    UPROPERTY(BlueprintReadOnly, Category = "Flag")
    float FieldOfView = 90.f;

    UPROPERTY(BlueprintReadOnly, Category = "Flag")
    float ZoomFactor = 1.f;

    /** Framing of every station at capture, in station order. */
    UPROPERTY(BlueprintReadOnly, Category = "Flag")
    TArray<FFramingTerms> Framing;

    /** The station the flag was resolved to; None for an unframed flag. Set at classification. */
    UPROPERTY(BlueprintReadOnly, Category = "Flag")
    FName TargetStation;

    /** More than one station reached the framing minimum. */
    UPROPERTY(BlueprintReadOnly, Category = "Flag")
    bool bAmbiguous = false;

    UPROPERTY(BlueprintReadOnly, Category = "Flag")
    bool bClassified = false;

    UPROPERTY(BlueprintReadOnly, Category = "Flag")
    EHazardType ChosenType = EHazardType::FallingObject;

    UPROPERTY(BlueprintReadOnly, Category = "Flag")
    EHazardConsequence ChosenConsequence = EHazardConsequence::HeadStrike;

    UPROPERTY(BlueprintReadOnly, Category = "Flag")
    bool bDeleted = false;

    UPROPERTY(BlueprintReadOnly, Category = "Flag")
    float DeletedTime = -1.f;

    /** The photo, 640 x 360 by default. Kept in memory only. */
    UPROPERTY(BlueprintReadOnly, Transient, Category = "Flag")
    TObjectPtr<UTextureRenderTarget2D> Photo;
};

// ---------------------------------------------------------------------------
// Step 6: evaluation
// ---------------------------------------------------------------------------

UENUM(BlueprintType)
enum class EFlagOutcome : uint8
{
    Pending          UMETA(DisplayName = "Pending"),
    Deleted          UMETA(DisplayName = "Deleted"),
    Unframed         UMETA(DisplayName = "Unframed flag"),
    VerifiedHit      UMETA(DisplayName = "Verified hit"),
    MisclassifiedHit UMETA(DisplayName = "Misclassified hit"),
    UnsupportedHit   UMETA(DisplayName = "Unsupported hit"),
    FalseAlarm       UMETA(DisplayName = "False alarm")
};

UENUM(BlueprintType)
enum class EStationOutcome : uint8
{
    VerifiedHit      UMETA(DisplayName = "Verified hit"),
    MisclassifiedHit UMETA(DisplayName = "Misclassified hit"),
    UnsupportedHit   UMETA(DisplayName = "Unsupported hit"),
    SeenNotFlagged   UMETA(DisplayName = "Seen, not flagged"),
    NeverSeen        UMETA(DisplayName = "Never seen"),
    FalseAlarm       UMETA(DisplayName = "False alarm"),
    CorrectRejection UMETA(DisplayName = "Correct rejection"),
    NotInspected     UMETA(DisplayName = "Not inspected")
};

/** Whether a reason line passed, failed, or just informs. */
UENUM(BlueprintType)
enum class EReasonMark : uint8
{
    Info,
    Pass,
    Fail
};

/** One line of an explanation, e.g. Label "Evidence", Text "1.6 s attended before the hold >= 1.0 s". */
USTRUCT(BlueprintType)
struct FReasonLine
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    FString Label;

    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    FString Text;

    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    EReasonMark Mark = EReasonMark::Info;
};

/** The answer key for one station: what the evaluator compares flags against. */
USTRUCT(BlueprintType)
struct FStationTruth
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    FName StationId;

    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    EHazardVariant Variant = EHazardVariant::Hazardous;

    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    EHazardType TrueType = EHazardType::FallingObject;

    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    EHazardConsequence TrueConsequence = EHazardConsequence::HeadStrike;
};

USTRUCT(BlueprintType)
struct FFlagResult
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    int32 Number = 0;

    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    float Time = 0.f;

    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    EFlagOutcome Outcome = EFlagOutcome::Pending;

    /** Target under the evaluation's settings; None when unframed. */
    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    FName TargetStation;

    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    bool bAmbiguous = false;

    /** The target had already been reported by an earlier flag. */
    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    bool bDuplicate = false;

    /** The target's framing score F. */
    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    float Score = 0.f;

    /** Attended time on the target before the hold began, recomputed from the raw samples. */
    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    float EvidenceSec = 0.f;

    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    bool bSupported = false;

    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    bool bTypeCorrect = false;

    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    bool bConsequenceCorrect = false;

    /** One line, e.g. "Verified hit: saw it and knew what it was". */
    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    FString Summary;

    /** The full chain: framing, target, evidence, variant, type, consequence, outcome. */
    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    TArray<FReasonLine> Reasons;
};

USTRUCT(BlueprintType)
struct FStationResult
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    FName StationId;

    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    EHazardVariant Variant = EHazardVariant::Hazardous;

    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    EStationOutcome Outcome = EStationOutcome::NeverSeen;

    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    float AttendedSec = 0.f;

    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    bool bObserved = false;

    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    float ObservedTime = -1.f;

    /** Judged (not deleted) flags that resolved to this station. */
    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    int32 FlagCount = 0;

    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    FString Reason;
};

USTRUCT(BlueprintType)
struct FPatternResult
{
    GENERATED_BODY()

    /** 4 consecutive captures with all 3 gaps within 20% of their mean. */
    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    bool bRegularSpacing = false;

    /** First capture number of the tightest regular run, 0 if none. */
    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    int32 RegularRunStart = 0;

    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    float MeanGapSec = 0.f;

    /** Largest gap deviation in that run, as a share of its mean gap. */
    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    float MaxDeviationShare = 0.f;

    /** 3 or more captures without evidence on their target. */
    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    bool bWithoutEvidence = false;

    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    int32 WithoutEvidenceCount = 0;

    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    bool bRaised = false;

    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    FString Description;
};

USTRUCT(BlueprintType)
struct FEvaluationResult
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    FString RuleVersion;

    /** "Demo defaults", or "Custom: ..." listing every setting that differs from the defaults. */
    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    FString SettingsLabel;

    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    FDetectionSettings Settings;

    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    float EvaluatedAt = 0.f;

    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    bool bPractice = false;

    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    TArray<FFlagResult> Flags;

    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    TArray<FStationResult> Stations;

    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    int32 HazardousCount = 0;

    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    int32 SafeCount = 0;

    /** Hazardous stations with a verified or misclassified hit. */
    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    int32 HitCount = 0;

    /** Safe stations with at least one flag. */
    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    int32 FalseAlarmStations = 0;

    /** Every false-alarm flag, duplicates included. */
    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    int32 FalseAlarmFlags = 0;

    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    int32 VerifiedCount = 0;

    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    int32 MisclassifiedCount = 0;

    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    float HitRate = 0.f;

    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    float FalseAlarmRate = 0.f;

    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    float DPrime = 0.f;

    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    float Criterion = 0.f;

    /** d' over observed stations only. */
    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    float RecognitionDPrime = 0.f;

    /** Observed stations / all stations. */
    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    float SearchCoverage = 0.f;

    /** Verified / (verified + misclassified) stations; -1 when there are none. */
    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    float ClassificationAccuracy = -1.f;

    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    float Grade = 0.f;

    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    float MaxGrade = 0.f;

    UPROPERTY(BlueprintReadOnly, Category = "Evaluation")
    FPatternResult Pattern;
};
