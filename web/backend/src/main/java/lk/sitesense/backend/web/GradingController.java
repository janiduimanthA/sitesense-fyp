package lk.sitesense.backend.web;

import jakarta.validation.Valid;
import lk.sitesense.backend.model.FlagRecord;
import lk.sitesense.backend.model.InstructorGrade;
import lk.sitesense.backend.model.SessionRecord;
import lk.sitesense.backend.model.StationResult;
import lk.sitesense.backend.repository.InstructorGradeRepository;
import lk.sitesense.backend.repository.SessionRepository;
import lk.sitesense.backend.web.GradingDtos.*;
import org.springframework.data.domain.Sort;
import org.springframework.http.HttpHeaders;
import org.springframework.http.HttpStatus;
import org.springframework.http.MediaType;
import org.springframework.http.ResponseEntity;
import org.springframework.security.core.Authentication;
import org.springframework.transaction.annotation.Transactional;
import org.springframework.web.bind.annotation.*;
import org.springframework.web.server.ResponseStatusException;

import java.nio.charset.StandardCharsets;
import java.time.Instant;
import java.util.*;
import java.util.stream.Collectors;

/** Instructor grading, under the username of the login: a blind view of submitted sessions, saving grades, and labels.csv for the ML pipeline. */
@RestController
@RequestMapping("/api/grading")
public class GradingController {

    /** Same columns as ml_pipeline's labels-template, so `python -m sitesense_ml train --labels` reads it as is. */
    static final List<String> CSV_COLUMNS = List.of("SessionId", "StationId", "ParticipantId", "RoomId", "StartedUtc",
            "Submitted", "Practice", "InstructorId", "InstructorGrade", "Notes");

    private final SessionRepository sessions;
    private final InstructorGradeRepository grades;

    public GradingController(SessionRepository sessions, InstructorGradeRepository grades) {
        this.sessions = sessions;
        this.grades = grades;
    }

    /** Submitted sessions to grade, newest first, with how many stations this instructor (and anyone) has graded. */
    @GetMapping("/sessions")
    @Transactional(readOnly = true)
    public List<QueueItem> queue(Authentication user) {
        Map<String, List<InstructorGrade>> bySession = grades.findAll().stream()
                .collect(Collectors.groupingBy(g -> g.getSession().getId()));
        String me = user.getName();
        return sessions.findAll(Sort.by(Sort.Direction.DESC, "startedUtc")).stream()
                .filter(SessionRecord::isSubmitted)
                .map(s -> {
                    List<InstructorGrade> gs = bySession.getOrDefault(s.getId(), List.of());
                    int mine = (int) gs.stream().filter(g -> g.getInstructorId().equalsIgnoreCase(me)).count();
                    int any = (int) gs.stream().map(InstructorGrade::getStationId).distinct().count();
                    return new QueueItem(s.getId(), s.getParticipantId(), s.getRoomId(), s.getStartedUtc(),
                            s.getDurationSec(), s.isPractice(), s.getStations().size(), mine, any);
                })
                .toList();
    }

    /** One session without any verdicts or grades, plus this instructor's own grades. */
    @GetMapping("/sessions/{id}")
    @Transactional(readOnly = true)
    public BlindSession session(@PathVariable String id, Authentication user) {
        SessionRecord s = find(id);
        String me = user.getName();
        List<InstructorGrade> gs = grades.findBySession_Id(id);

        Map<String, List<BlindFlag>> flagsByStation = new HashMap<>();
        List<BlindFlag> loose = new ArrayList<>();
        for (FlagRecord f : s.getFlags()) {
            BlindFlag bf = new BlindFlag(f.getNumber(), f.getTimeSec(), f.getChosenType(), f.getChosenConsequence(),
                    f.isDeleted(), f.getZoomFactor());
            if (f.getTargetStation() == null) loose.add(bf);
            else flagsByStation.computeIfAbsent(f.getTargetStation(), k -> new ArrayList<>()).add(bf);
        }

        List<BlindStation> stations = new ArrayList<>();
        for (StationResult st : s.getStations()) {
            InstructorGrade mine = gs.stream()
                    .filter(g -> g.getStationId().equals(st.getStationId()) && g.getInstructorId().equalsIgnoreCase(me))
                    .findFirst().orElse(null);
            int others = (int) gs.stream()
                    .filter(g -> g.getStationId().equals(st.getStationId()) && !g.getInstructorId().equalsIgnoreCase(me))
                    .count();
            stations.add(new BlindStation(st.getStationId(), st.getVariant(), st.getTrueType(), st.getTrueConsequence(),
                    st.getAttendedSec(), st.getEpisodeCount(), st.getGlanceCount(),
                    flagsByStation.getOrDefault(st.getStationId(), List.of()),
                    mine == null ? null : mine.getGrade(), mine == null ? null : mine.getNotes(), others));
        }
        return new BlindSession(s.getId(), s.getParticipantId(), s.getRoomId(), s.getStartedUtc(), s.getDurationSec(),
                s.isPractice(), s.getFlagsUsed(), s.getFlagBudget(), stations, loose);
    }

    /** Saves (or changes) this instructor's grade for one station. */
    @PutMapping("/sessions/{id}/stations/{stationId}")
    @Transactional
    public GradeResponse saveGrade(@PathVariable String id, @PathVariable String stationId,
                                   @Valid @RequestBody GradeRequest body, Authentication user) {
        SessionRecord s = find(id);
        if (s.getStations().stream().noneMatch(st -> st.getStationId().equals(stationId))) {
            throw new ResponseStatusException(HttpStatus.NOT_FOUND, "Session " + id + " has no station " + stationId);
        }
        String instructor = user.getName();
        InstructorGrade g = grades.findBySession_IdAndStationIdAndInstructorId(id, stationId, instructor)
                .orElseGet(() -> new InstructorGrade(s, stationId, instructor));
        g.setGrade(body.grade());
        String notes = body.notes() == null ? null : body.notes().trim();
        g.setNotes(notes == null || notes.isEmpty() ? null : notes);
        g.setGradedAt(Instant.now());
        grades.save(g);
        return new GradeResponse(id, stationId, instructor, g.getGrade(), g.getNotes(), g.getGradedAt());
    }

    /** Removes this instructor's grade for one station. */
    @DeleteMapping("/sessions/{id}/stations/{stationId}")
    @Transactional
    public ResponseEntity<Void> deleteGrade(@PathVariable String id, @PathVariable String stationId,
                                            Authentication user) {
        grades.findBySession_IdAndStationIdAndInstructorId(id, stationId, user.getName()).ifPresent(grades::delete);
        return ResponseEntity.noContent().build();
    }

    @GetMapping("/stats")
    @Transactional(readOnly = true)
    public GradingStats stats() {
        List<InstructorGrade> all = grades.findAll();
        Map<String, Set<String>> stationsBySession = all.stream().collect(Collectors.groupingBy(
                g -> g.getSession().getId(), Collectors.mapping(InstructorGrade::getStationId, Collectors.toSet())));
        long full = stationsBySession.entrySet().stream()
                .filter(e -> sessions.findById(e.getKey()).map(s -> s.getStations().size() <= e.getValue().size()).orElse(false))
                .count();
        long stations = stationsBySession.values().stream().mapToLong(Set::size).sum();
        long instructors = all.stream().map(g -> g.getInstructorId().toLowerCase(Locale.ROOT)).distinct().count();
        return new GradingStats(all.size(), stations, instructors, full);
    }

    /** Every saved grade as labels.csv (UTF-8 with BOM, so Excel opens it cleanly). */
    @GetMapping(value = "/labels.csv", produces = "text/csv")
    @Transactional(readOnly = true)
    public ResponseEntity<byte[]> labelsCsv() {
        StringBuilder out = new StringBuilder("\uFEFF");
        out.append(String.join(",", CSV_COLUMNS)).append("\r\n");
        for (InstructorGrade g : grades.findAllForExport()) {
            SessionRecord s = g.getSession();
            List<String> row = List.of(s.getId(), g.getStationId(), nz(s.getParticipantId()), nz(s.getRoomId()),
                    s.getStartedUtc() == null ? "" : s.getStartedUtc().toString(),
                    s.isSubmitted() ? "yes" : "no", s.isPractice() ? "yes" : "no",
                    g.getInstructorId(), Integer.toString(g.getGrade()), nz(g.getNotes()));
            out.append(row.stream().map(GradingController::csv).collect(Collectors.joining(","))).append("\r\n");
        }
        return ResponseEntity.ok()
                .header(HttpHeaders.CONTENT_DISPOSITION, "attachment; filename=\"labels.csv\"")
                .contentType(new MediaType("text", "csv", StandardCharsets.UTF_8))
                .body(out.toString().getBytes(StandardCharsets.UTF_8));
    }

    static String csv(String v) {
        if (v == null) return "";
        // Neutralise spreadsheet formulas in free text (notes), then quote when needed.
        String s = !v.isEmpty() && "=+-@".indexOf(v.charAt(0)) >= 0 && !v.matches("-?\\d+(\\.\\d+)?") ? "'" + v : v;
        if (s.contains(",") || s.contains("\"") || s.contains("\n") || s.contains("\r")) {
            return "\"" + s.replace("\"", "\"\"") + "\"";
        }
        return s;
    }

    private static String nz(String s) {
        return s == null ? "" : s;
    }

    private SessionRecord find(String id) {
        return sessions.findById(id)
                .orElseThrow(() -> new ResponseStatusException(HttpStatus.NOT_FOUND, "No session " + id));
    }
}
