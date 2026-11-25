// ObservationTimeline.h
// Turns a station's observation samples into episodes, attended time and the observed state.
//
// The same FEpisodeTracker runs live (fed each new sample as it is taken) and in replay
// (fed the stored history), so the live display and any later rescoring follow exactly
// the same rule. Plain C++: no UObject, no world access, so it is easy to test and to port.

#pragma once

#include "CoreMinimal.h"
#include "HazardDemoTypes.h"

/** Something the tracker noticed while consuming a sample; the live component turns these into log lines. */
struct FTimelineEvent
{
    enum class EKind : uint8
    {
        EpisodeStarted,  // first attended sample after a non-attended one
        EpisodeCounted,  // the open episode reached the episode minimum
        EpisodeEnded,    // a counted episode closed
        GlanceEnded,     // an episode closed before reaching the minimum
        Observed         // attended time reached the limit
    };

    EKind Kind = EKind::EpisodeStarted;
    float Time = 0.f;       // when it happened (world seconds)
    float DurationSec = 0.f; // episode duration where relevant
    float AttendedSec = 0.f; // attended time after the event
    int32 EpisodeCount = 0;  // counted episodes after the event
};

class HAZARDDEMO_API FEpisodeTracker
{
public:
    explicit FEpisodeTracker(FName InStationId = NAME_None);

    /**
     * Consumes one sample of this station.
     * bAttended is the sample's verdict: the stored one when running live, or one recomputed
     * under other thresholds when rescoring. Events, if wanted, are appended to OutEvents.
     */
    void AddSample(const FObsSample& Sample, bool bAttended, const FDetectionSettings& Settings,
        TArray<FTimelineEvent>* OutEvents = nullptr);

    /** Closes any open episode, e.g. when sampling pauses. */
    void Break(TArray<FTimelineEvent>* OutEvents = nullptr);

    const FStationObsState& GetState() const { return State; }
    const TArray<FEpisode>& GetEpisodes() const { return Episodes; }

    /** Attended time as it stood at Time, under the same rule as live (for judging a flag made at Time, from step 5). */
    float GetAttendedSecBefore(float Time, float EpisodeMinSec) const;

private:
    void CloseEpisode(TArray<FTimelineEvent>* OutEvents);
    void RefreshAttended();

    FStationObsState State;
    TArray<FEpisode> Episodes;   // oldest first; the open one, if any, is last
    bool bOpen = false;
    float ClosedAttendedSec = 0.f;
    float LastSampleTime = -1.f;
};

namespace HazardTimeline
{
    /** Re-applies the six thresholds in Settings to a sample's raw measures. On screen has no threshold, so it is reused. */
    HAZARDDEMO_API bool IsAttendedUnder(const FObsSample& Sample, const FDetectionSettings& Settings);

    /**
     * Rebuilds every station's tracker from stored samples, oldest first.
     * With bRecomputeChecks false, each sample's stored verdict is used (should match the live result exactly).
     * With bRecomputeChecks true, the verdicts are recomputed under Settings (rescoring).
     */
    HAZARDDEMO_API TMap<FName, FEpisodeTracker> Replay(const TArray<FObsSample>& History,
        const FDetectionSettings& Settings, bool bRecomputeChecks);
}
