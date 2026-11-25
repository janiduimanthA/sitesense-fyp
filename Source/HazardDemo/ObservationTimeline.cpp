// ObservationTimeline.cpp

#include "ObservationTimeline.h"

namespace
{
    // Sums of 0.1 s intervals land a hair either side of round numbers; compare with a little slack.
    constexpr float TimeSlack = 1e-3f;

    // A gap longer than this many intervals between two samples ends any open episode.
    constexpr float GapIntervals = 2.5f;
}

FEpisodeTracker::FEpisodeTracker(FName InStationId)
{
    State.StationId = InStationId;
}

void FEpisodeTracker::AddSample(const FObsSample& Sample, bool bAttended, const FDetectionSettings& Settings,
    TArray<FTimelineEvent>* OutEvents)
{
    // A pause, or any gap in sampling longer than 2.5 intervals (a long hitch), breaks an open episode.
    const bool bGap = LastSampleTime >= 0.f && Sample.Time - LastSampleTime > GapIntervals * FMath::Max(Sample.IntervalSec, 0.01f);
    if (Sample.bFirstAfterPause || bGap)
    {
        CloseEpisode(OutEvents);
    }
    LastSampleTime = Sample.Time;

    State.LargestAlphaDeg = FMath::Max(State.LargestAlphaDeg, Sample.AlphaDeg);
    State.SmallestThetaDeg = FMath::Min(State.SmallestThetaDeg, Sample.ThetaDeg);

    if (bAttended)
    {
        if (!bOpen)
        {
            bOpen = true;

            FEpisode Episode;
            Episode.StationId = State.StationId;
            Episode.StartTime = Sample.Time - Sample.IntervalSec;
            Episode.EndTime = Sample.Time;
            Episode.bOpen = true;
            Episodes.Add(Episode);

            if (OutEvents)
            {
                FTimelineEvent Event;
                Event.Kind = FTimelineEvent::EKind::EpisodeStarted;
                Event.Time = Episode.StartTime;
                Event.AttendedSec = State.AttendedSec;
                Event.EpisodeCount = State.EpisodeCount;
                OutEvents->Add(Event);
            }
        }

        FEpisode& Episode = Episodes.Last();
        Episode.DurationSec += Sample.IntervalSec;
        Episode.EndTime = Sample.Time;

        if (!Episode.bCounted && Episode.DurationSec >= Settings.EpisodeMinSec - TimeSlack)
        {
            Episode.bCounted = true;
            ++State.EpisodeCount;
            if (State.EpisodeCount == 1)
            {
                State.FirstEpisodeTime = Episode.StartTime;
            }
            else
            {
                ++State.Returns;
            }

            RefreshAttended();
            if (OutEvents)
            {
                FTimelineEvent Event;
                Event.Kind = FTimelineEvent::EKind::EpisodeCounted;
                Event.Time = Sample.Time;
                Event.DurationSec = Episode.DurationSec;
                Event.AttendedSec = State.AttendedSec;
                Event.EpisodeCount = State.EpisodeCount;
                OutEvents->Add(Event);
            }
        }

        State.OpenEpisodeSec = Episode.DurationSec;
        State.CurrentState = Episode.bCounted ? EAttendState::Counting : EAttendState::Building;
    }
    else
    {
        CloseEpisode(OutEvents);
    }

    RefreshAttended();

    // Observed: the first moment attended time reaches the limit. Never revoked during play.
    if (!State.bObserved && State.AttendedSec >= Settings.AttendedMinSec - TimeSlack)
    {
        State.bObserved = true;
        State.ObservedTime = Sample.Time;

        if (OutEvents)
        {
            FTimelineEvent Event;
            Event.Kind = FTimelineEvent::EKind::Observed;
            Event.Time = Sample.Time;
            Event.AttendedSec = State.AttendedSec;
            Event.EpisodeCount = State.EpisodeCount;
            OutEvents->Add(Event);
        }
    }
}

void FEpisodeTracker::Break(TArray<FTimelineEvent>* OutEvents)
{
    CloseEpisode(OutEvents);
    RefreshAttended();
}

void FEpisodeTracker::CloseEpisode(TArray<FTimelineEvent>* OutEvents)
{
    if (!bOpen)
    {
        State.CurrentState = EAttendState::NotAttended;
        return;
    }

    bOpen = false;
    FEpisode& Episode = Episodes.Last();
    Episode.bOpen = false;
    State.LongestEpisodeSec = FMath::Max(State.LongestEpisodeSec, Episode.DurationSec);

    if (Episode.bCounted)
    {
        ClosedAttendedSec += Episode.DurationSec;
    }
    else
    {
        ++State.GlanceCount;
    }

    State.OpenEpisodeSec = 0.f;
    State.CurrentState = EAttendState::NotAttended;
    RefreshAttended();

    if (OutEvents)
    {
        FTimelineEvent Event;
        Event.Kind = Episode.bCounted ? FTimelineEvent::EKind::EpisodeEnded : FTimelineEvent::EKind::GlanceEnded;
        Event.Time = Episode.EndTime;
        Event.DurationSec = Episode.DurationSec;
        Event.AttendedSec = State.AttendedSec;
        Event.EpisodeCount = State.EpisodeCount;
        OutEvents->Add(Event);
    }
}

void FEpisodeTracker::RefreshAttended()
{
    const bool bOpenCounted = bOpen && Episodes.Num() > 0 && Episodes.Last().bCounted;
    State.AttendedSec = ClosedAttendedSec + (bOpenCounted ? Episodes.Last().DurationSec : 0.f);
}

float FEpisodeTracker::GetAttendedSecBefore(float Time, float EpisodeMinSec) const
{
    // What attended time was at Time, under the same rule as live:
    // an episode that had ended by Time counts in full if it was counted;
    // an episode running across Time counts its part before Time only if that part had reached the minimum.
    float Total = 0.f;
    for (const FEpisode& Episode : Episodes)
    {
        if (Episode.StartTime >= Time)
        {
            continue;
        }

        if (Episode.EndTime <= Time)
        {
            if (Episode.bCounted)
            {
                Total += Episode.DurationSec;
            }
        }
        else
        {
            const float Part = Time - Episode.StartTime;
            if (Part >= EpisodeMinSec - TimeSlack)
            {
                Total += Part;
            }
        }
    }
    return Total;
}

namespace HazardTimeline
{
    bool IsAttendedUnder(const FObsSample& Sample, const FDetectionSettings& Settings)
    {
        const float RangeLimit = Sample.RangeOverrideCm > 0.f ? Sample.RangeOverrideCm : Settings.MaxDistanceCm;

        return Sample.DistanceCm <= RangeLimit
            && Sample.bOnScreen
            && Sample.ThetaDeg <= Settings.CentreConeDeg
            && Sample.AlphaDeg >= Settings.MinSizeDeg
            && Sample.VisibleShare >= Settings.MinVisibleShare
            && Sample.TurnRateDegPerSec <= Settings.MaxTurnRateDegPerSec;
    }

    TMap<FName, FEpisodeTracker> Replay(const TArray<FObsSample>& History, const FDetectionSettings& Settings, bool bRecomputeChecks)
    {
        TMap<FName, FEpisodeTracker> Trackers;

        for (const FObsSample& Sample : History)
        {
            FEpisodeTracker* Tracker = Trackers.Find(Sample.StationId);
            if (!Tracker)
            {
                Tracker = &Trackers.Add(Sample.StationId, FEpisodeTracker(Sample.StationId));
            }

            const bool bAttended = bRecomputeChecks ? IsAttendedUnder(Sample, Settings) : Sample.bAttended;
            Tracker->AddSample(Sample, bAttended, Settings);
        }

        return Trackers;
    }
}
