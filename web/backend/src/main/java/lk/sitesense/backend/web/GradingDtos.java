package lk.sitesense.backend.web;

import jakarta.validation.constraints.Max;
import jakarta.validation.constraints.Min;
import jakarta.validation.constraints.NotBlank;
import jakarta.validation.constraints.Size;

import java.time.Instant;
import java.util.List;

/**
 * JSON for the grading pages. These shapes leave out the rule verdicts, the rule grade and the ML grade on purpose:
 * an instructor who sees them tends to copy them, and the model would then learn the rule back instead of the instructor.
 */
public final class GradingDtos {

    private GradingDtos() {
    }

    public record QueueItem(String id, String participantId, String roomId, Instant startedUtc, double durationSec,
                            boolean practice, int stationCount, int gradedByYou, int gradedByAnyone) {
    }

    public record BlindFlag(int number, double timeSec, String chosenType, String chosenConsequence,
                            boolean deleted, double zoomFactor) {
    }

    public record BlindStation(String stationId, String variant, String trueType, String trueConsequence,
                               double attendedSec, int episodeCount, int glanceCount, List<BlindFlag> flags,
                               Integer yourGrade, String yourNotes, int otherGrades) {
    }

    public record BlindSession(String id, String participantId, String roomId, Instant startedUtc, double durationSec,
                               boolean practice, int flagsUsed, int flagBudget, List<BlindStation> stations,
                               List<BlindFlag> flagsWithoutStation) {
    }

    public record GradeRequest(@NotBlank @Size(max = 64) String instructorId,
                               @Min(1) @Max(4) int grade,
                               @Size(max = 1000) String notes) {
    }

    public record GradeResponse(String sessionId, String stationId, String instructorId, int grade, String notes,
                                Instant gradedAt) {
    }

    public record GradingStats(long grades, long gradedStations, long instructors, long sessionsFullyGraded) {
    }
}
