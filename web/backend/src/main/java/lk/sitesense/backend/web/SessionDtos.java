package lk.sitesense.backend.web;

import lk.sitesense.backend.model.FlagRecord;
import lk.sitesense.backend.model.SessionRecord;
import lk.sitesense.backend.model.StationResult;

import java.time.Instant;
import java.util.List;

/** JSON shapes the React app reads. */
public final class SessionDtos {

    private SessionDtos() {
    }

    public record SessionSummary(String id, String participantId, String roomId, Instant startedUtc, double durationSec,
                                 boolean submitted, boolean practice, String exportReason,
                                 Double ruleGrade, Double ruleMaxGrade, Integer mlGrade, Double mlExpected,
                                 Boolean mlModelSynthetic, String mlError, int stationCount, int flagsUsed) {

        static SessionSummary of(SessionRecord s) {
            return new SessionSummary(s.getId(), s.getParticipantId(), s.getRoomId(), s.getStartedUtc(), s.getDurationSec(),
                    s.isSubmitted(), s.isPractice(), s.getExportReason(), s.getRuleGrade(), s.getRuleMaxGrade(),
                    s.getMlGrade(), s.getMlExpected(), s.getMlModelSynthetic(), s.getMlError(),
                    s.getStations().size(), s.getFlagsUsed());
        }
    }

    public record StationDto(String stationId, String variant, String trueType, String trueConsequence,
                             String outcome, String reason, double attendedSec, boolean observed,
                             int episodeCount, int glanceCount, int flagCount,
                             Integer mlGrade, Double mlExpected, List<Double> mlProbabilities) {

        static StationDto of(StationResult r) {
            List<Double> p = r.getMlP1() == null ? List.of()
                    : List.of(r.getMlP1(), r.getMlP2(), r.getMlP3(), r.getMlP4());
            return new StationDto(r.getStationId(), r.getVariant(), r.getTrueType(), r.getTrueConsequence(),
                    r.getOutcome(), r.getReason(), r.getAttendedSec(), r.isObserved(), r.getEpisodeCount(),
                    r.getGlanceCount(), r.getFlagCount(), r.getMlGrade(), r.getMlExpected(), p);
        }
    }

    public record FlagDto(int number, double timeSec, String targetStation, String chosenType, String chosenConsequence,
                          boolean deleted, double zoomFactor, Double framingScore, Double evidenceSec,
                          String outcome, String summary) {

        static FlagDto of(FlagRecord f) {
            return new FlagDto(f.getNumber(), f.getTimeSec(), f.getTargetStation(), f.getChosenType(),
                    f.getChosenConsequence(), f.isDeleted(), f.getZoomFactor(), f.getFramingScore(),
                    f.getEvidenceSec(), f.getOutcome(), f.getSummary());
        }
    }

    public record SessionDetail(SessionSummary summary, String mapName, Instant exportedUtc, String ruleVersion,
                                String settingsLabel, int flagBudget, Double hitRate, Double falseAlarmRate,
                                Double dPrime, Double searchCoverage, Double classificationAccuracy,
                                boolean patternRaised, String patternDescription, Instant importedAt,
                                List<StationDto> stations, List<FlagDto> flags) {

        static SessionDetail of(SessionRecord s) {
            return new SessionDetail(SessionSummary.of(s), s.getMapName(), s.getExportedUtc(), s.getRuleVersion(),
                    s.getSettingsLabel(), s.getFlagBudget(), s.getHitRate(), s.getFalseAlarmRate(), s.getDPrime(),
                    s.getSearchCoverage(), s.getClassificationAccuracy(), s.isPatternRaised(),
                    s.getPatternDescription(), s.getImportedAt(),
                    s.getStations().stream().map(StationDto::of).toList(),
                    s.getFlags().stream().map(FlagDto::of).toList());
        }
    }
}
