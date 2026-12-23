package lk.sitesense.backend.web;

import lk.sitesense.backend.model.SessionRecord;
import lk.sitesense.backend.repository.SessionRepository;
import lk.sitesense.backend.service.MlGradeService;
import lk.sitesense.backend.service.SessionImportService;
import lk.sitesense.backend.service.SessionImportService.ImportResult;
import lk.sitesense.backend.web.SessionDtos.SessionDetail;
import lk.sitesense.backend.web.SessionDtos.SessionSummary;
import org.springframework.data.domain.Sort;
import org.springframework.http.HttpStatus;
import org.springframework.transaction.annotation.Transactional;
import org.springframework.web.bind.annotation.*;
import org.springframework.web.server.ResponseStatusException;

import java.io.IOException;
import java.nio.file.Path;
import java.util.Comparator;
import java.util.List;
import java.util.Map;
import java.util.Objects;
import java.util.TreeSet;

@RestController
@RequestMapping("/api")
public class SessionController {

    private final SessionRepository sessions;
    private final SessionImportService importer;
    private final MlGradeService mlGrades;

    public SessionController(SessionRepository sessions, SessionImportService importer, MlGradeService mlGrades) {
        this.sessions = sessions;
        this.importer = importer;
        this.mlGrades = mlGrades;
    }

    /** Sessions, newest first. Optional filters: participant, room, submitted. */
    @GetMapping("/sessions")
    @Transactional(readOnly = true)
    public List<SessionSummary> list(@RequestParam(required = false) String participant,
                                     @RequestParam(required = false) String room,
                                     @RequestParam(required = false) Boolean submitted) {
        return sessions.findAll(Sort.by(Sort.Direction.DESC, "startedUtc")).stream()
                .filter(s -> participant == null || participant.isBlank() || participant.equals(s.getParticipantId()))
                .filter(s -> room == null || room.isBlank() || room.equals(s.getRoomId()))
                .filter(s -> submitted == null || submitted == s.isSubmitted())
                .map(SessionSummary::of)
                .toList();
    }

    @GetMapping("/sessions/{id}")
    @Transactional(readOnly = true)
    public SessionDetail get(@PathVariable String id) {
        return SessionDetail.of(find(id));
    }

    /** Participants and rooms seen so far, for the filter boxes. */
    @GetMapping("/filters")
    @Transactional(readOnly = true)
    public Map<String, List<String>> filters() {
        List<SessionRecord> all = sessions.findAll();
        return Map.of(
                "participants", all.stream().map(SessionRecord::getParticipantId).filter(Objects::nonNull)
                        .collect(java.util.stream.Collectors.toCollection(TreeSet::new)).stream().toList(),
                "rooms", all.stream().map(SessionRecord::getRoomId).filter(Objects::nonNull)
                        .collect(java.util.stream.Collectors.toCollection(TreeSet::new)).stream().toList());
    }

    /** Reads Saved/HazardDemo/Sessions into the database. gradeMissing=true also runs the ML grader where needed. */
    @PostMapping("/import")
    public ImportResult importSessions(@RequestParam(defaultValue = "false") boolean gradeMissing) {
        return importer.importAll(gradeMissing);
    }

    /** Runs the ML grader for one session now and re-imports it. */
    @PostMapping("/sessions/{id}/ml-grade")
    @Transactional
    public SessionDetail gradeNow(@PathVariable String id) throws IOException {
        SessionRecord s = find(id);
        String reason = mlGrades.unavailableReason();
        if (reason != null) {
            throw new ResponseStatusException(HttpStatus.SERVICE_UNAVAILABLE, "ML grading unavailable: " + reason);
        }
        Path folder = Path.of(s.getFolder());
        mlGrades.gradeFolder(folder);
        importer.importFolder(folder);
        return get(id);
    }

    @GetMapping("/status")
    public Map<String, Object> status() {
        String reason = mlGrades.unavailableReason();
        return Map.of("sessions", sessions.count(), "mlAvailable", reason == null, "mlReason", reason == null ? "" : reason);
    }

    private SessionRecord find(String id) {
        return sessions.findById(id)
                .orElseThrow(() -> new ResponseStatusException(HttpStatus.NOT_FOUND, "No session " + id));
    }
}
