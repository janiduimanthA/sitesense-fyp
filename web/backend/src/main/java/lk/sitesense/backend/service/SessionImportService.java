package lk.sitesense.backend.service;

import lk.sitesense.backend.model.FlagRecord;
import lk.sitesense.backend.model.SessionRecord;
import lk.sitesense.backend.model.StationResult;
import lk.sitesense.backend.repository.SessionRepository;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;
import org.springframework.stereotype.Service;
import org.springframework.transaction.support.TransactionTemplate;
import tools.jackson.databind.JsonNode;
import tools.jackson.databind.json.JsonMapper;

import java.io.IOException;
import java.io.UncheckedIOException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.time.Instant;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.util.concurrent.locks.ReentrantLock;
import java.util.stream.Stream;

/**
 * Reads the game's session exports into MySQL.
 * Each folder under sitesense.sessions-dir with a session.json is one session; ml_grade.json, when present, adds the ML grade.
 * Importing again replaces a session's rows, so it is safe to run as often as you like.
 */
@Service
public class SessionImportService {

    private static final Logger log = LoggerFactory.getLogger(SessionImportService.class);
    static final int SUPPORTED_SCHEMA = 1;

    private final SessionRepository sessions;
    private final MlGradeService mlGrades;
    private final Path sessionsDir;
    private final TransactionTemplate tx;
    /** One import at a time: an upload and "Import sessions" may reach the same session together. Held until the commit. */
    private final ReentrantLock lock = new ReentrantLock();
    private final JsonMapper json = JsonMapper.builder().build();

    public SessionImportService(SessionRepository sessions, MlGradeService mlGrades, SiteSenseProperties props,
                                TransactionTemplate tx) {
        this.sessions = sessions;
        this.mlGrades = mlGrades;
        this.tx = tx;
        this.sessionsDir = Path.of(props.sessionsDir()).toAbsolutePath().normalize();
    }

    public record ImportResult(String sessionsDir, int imported, int updated, int skipped, int mlGraded, List<String> errors) {
    }

    /** Imports every session folder. With gradeMissing, also runs the Python grader for sessions that have no ml_grade.json. */
    public ImportResult importAll(boolean gradeMissing) {
        lock.lock();
        try {
            return tx.execute(status -> readAll(gradeMissing));
        } finally {
            lock.unlock();
        }
    }

    private ImportResult readAll(boolean gradeMissing) {
        int imported = 0, updated = 0, skipped = 0, graded = 0;
        List<String> errors = new ArrayList<>();
        if (!Files.isDirectory(sessionsDir)) {
            errors.add("Sessions folder not found: " + sessionsDir);
            return new ImportResult(sessionsDir.toString(), 0, 0, 0, 0, errors);
        }

        List<Path> folders;
        try (Stream<Path> list = Files.list(sessionsDir)) {
            folders = list.filter(Files::isDirectory).sorted().toList();
        } catch (IOException e) {
            errors.add("Could not list " + sessionsDir + ": " + e.getMessage());
            return new ImportResult(sessionsDir.toString(), 0, 0, 0, 0, errors);
        }

        for (Path folder : folders) {
            if (!Files.exists(folder.resolve("session.json"))) {
                skipped++; // incomplete export: session.json is written last
                continue;
            }
            try {
                if (gradeMissing && !Files.exists(folder.resolve(MlGradeService.RESULT_FILE))) {
                    if (mlGrades.gradeFolder(folder)) {
                        graded++;
                    }
                }
                boolean existed = readFolder(folder);
                if (existed) updated++; else imported++;
            } catch (Exception e) {
                log.warn("Import of {} failed", folder, e);
                errors.add(folder.getFileName() + ": " + e.getMessage());
            }
        }
        return new ImportResult(sessionsDir.toString(), imported, updated, skipped, graded, errors);
    }

    /** Imports one folder; returns true if the session was already in the database. */
    public boolean importFolder(Path folder) throws IOException {
        lock.lock();
        try {
            return Boolean.TRUE.equals(tx.execute(status -> {
                try {
                    return readFolder(folder);
                } catch (IOException e) {
                    throw new UncheckedIOException(e);
                }
            }));
        } catch (UncheckedIOException e) {
            throw e.getCause();
        } finally {
            lock.unlock();
        }
    }

    private boolean readFolder(Path folder) throws IOException {
        JsonNode meta = json.readTree(folder.resolve("session.json").toFile());
        int schema = meta.path("SchemaVersion").asInt(-1);
        if (schema != SUPPORTED_SCHEMA) {
            throw new IOException("SchemaVersion " + schema + " not supported");
        }

        String id = text(meta, "SessionId");
        SessionRecord existing = sessions.findById(id).orElse(null);
        SessionRecord s = existing != null ? existing : new SessionRecord(id);
        if (existing != null) {
            // Delete the old station and flag rows first: otherwise Hibernate inserts the new ones
            // before removing the old, and the (session, station) unique key rejects them.
            s.getStations().clear();
            s.getFlags().clear();
            sessions.saveAndFlush(s);
        }

        s.setParticipantId(blankToNull(text(meta, "ParticipantId")));
        s.setRoomId(blankToNull(text(meta, "RoomId")));
        s.setMapName(text(meta, "Map"));
        s.setStartedUtc(instant(meta, "StartedUtc"));
        s.setExportedUtc(instant(meta, "ExportedUtc"));
        s.setExportReason(text(meta, "ExportReason"));
        s.setSubmitted(meta.path("bSubmitted").asBoolean(false));
        s.setPractice(meta.path("bPracticeMode").asBoolean(false));
        s.setEditor(meta.path("bEditor").asBoolean(false));
        s.setDurationSec(meta.path("WorldTimeEnd").asDouble(0) - meta.path("WorldTimeStart").asDouble(0));
        s.setRuleVersion(text(meta, "RuleVersion"));
        s.setSettingsLabel(text(meta, "SettingsLabel"));
        s.setFlagsUsed(meta.path("FlagsUsed").asInt(0));
        s.setFlagBudget(meta.path("SettingsFinal").path("FlagBudget").asInt(0));
        s.setFolder(folder.toAbsolutePath().toString());
        s.setImportedAt(Instant.now());

        // Rule evaluation (only after a submit).
        JsonNode ev = meta.path("Evaluation");
        boolean evaluated = ev.isObject() && ev.has("Grade");
        s.setRuleGrade(evaluated ? ev.path("Grade").asDouble() : null);
        s.setRuleMaxGrade(evaluated ? ev.path("MaxGrade").asDouble() : null);
        s.setHitRate(evaluated ? ev.path("HitRate").asDouble() : null);
        s.setFalseAlarmRate(evaluated ? ev.path("FalseAlarmRate").asDouble() : null);
        s.setDPrime(evaluated ? ev.path("DPrime").asDouble() : null);
        s.setSearchCoverage(evaluated ? ev.path("SearchCoverage").asDouble() : null);
        s.setClassificationAccuracy(evaluated ? ev.path("ClassificationAccuracy").asDouble() : null);
        s.setPatternRaised(ev.path("Pattern").path("bRaised").asBoolean(false));
        s.setPatternDescription(blankToNull(text(ev.path("Pattern"), "Description")));

        Map<String, JsonNode> verdicts = new HashMap<>();
        for (JsonNode v : ev.path("Stations")) {
            verdicts.put(text(v, "StationId"), v);
        }
        Map<Integer, JsonNode> flagVerdicts = new HashMap<>();
        for (JsonNode v : ev.path("Flags")) {
            flagVerdicts.put(v.path("Number").asInt(), v);
        }

        for (JsonNode st : meta.path("Stations")) {
            StationResult r = new StationResult();
            String sid = text(st, "StationId");
            r.setStationId(sid);
            r.setVariant(text(st, "Variant"));
            r.setTrueType(text(st, "TrueType"));
            r.setTrueConsequence(text(st, "TrueConsequence"));
            JsonNode obs = st.path("ObsState");
            r.setAttendedSec(obs.path("AttendedSec").asDouble(0));
            r.setObserved(obs.path("bObserved").asBoolean(false));
            r.setEpisodeCount(obs.path("EpisodeCount").asInt(0));
            r.setGlanceCount(obs.path("GlanceCount").asInt(0));
            JsonNode v = verdicts.get(sid);
            if (v != null) {
                r.setOutcome(text(v, "Outcome"));
                r.setReason(truncate(text(v, "Reason"), 500));
                r.setFlagCount(v.path("FlagCount").asInt(0));
            }
            s.addStation(r);
        }

        for (JsonNode f : meta.path("Flags")) {
            FlagRecord r = new FlagRecord();
            int number = f.path("Number").asInt();
            r.setNumber(number);
            r.setTimeSec(f.path("Time").asDouble(0));
            r.setTargetStation(blankToNull(text(f, "TargetStation")));
            r.setChosenType(text(f, "ChosenType"));
            r.setChosenConsequence(text(f, "ChosenConsequence"));
            r.setDeleted(f.path("bDeleted").asBoolean(false));
            r.setZoomFactor(f.path("ZoomFactor").asDouble(1));
            JsonNode v = flagVerdicts.get(number);
            if (v != null) {
                r.setOutcome(text(v, "Outcome"));
                r.setSummary(truncate(text(v, "Summary"), 500));
                r.setFramingScore(v.path("Score").asDouble());
                r.setEvidenceSec(v.path("EvidenceSec").asDouble());
            }
            s.addFlag(r);
        }

        applyMlGrade(s, folder.resolve(MlGradeService.RESULT_FILE));
        sessions.save(s);
        return existing != null;
    }

    private void applyMlGrade(SessionRecord s, Path file) throws IOException {
        s.setMlGrade(null);
        s.setMlExpected(null);
        s.setMlModelSynthetic(null);
        s.setMlError(null);
        if (!Files.exists(file)) {
            return;
        }
        JsonNode ml = json.readTree(file.toFile());
        if (ml.has("Error")) {
            s.setMlError(truncate(text(ml, "Error"), 400));
            return;
        }
        s.setMlGrade(ml.path("SessionGrade").isNumber() ? ml.path("SessionGrade").asInt() : null);
        s.setMlExpected(ml.path("SessionExpected").isNumber() ? ml.path("SessionExpected").asDouble() : null);
        s.setMlModelSynthetic(ml.path("ModelSynthetic").isBoolean() ? ml.path("ModelSynthetic").asBoolean() : null);

        Map<String, JsonNode> byStation = new HashMap<>();
        for (JsonNode st : ml.path("Stations")) {
            byStation.put(text(st, "StationId"), st);
        }
        for (StationResult r : s.getStations()) {
            JsonNode st = byStation.get(r.getStationId());
            if (st == null) continue;
            r.setMlGrade(st.path("Grade").asInt());
            r.setMlExpected(st.path("Expected").asDouble());
            JsonNode p = st.path("Proba");
            r.setMlProbabilities(p.path(0).asDouble(), p.path(1).asDouble(), p.path(2).asDouble(), p.path(3).asDouble());
        }
    }

    private static String text(JsonNode node, String field) {
        JsonNode v = node.path(field);
        return v.isMissingNode() || v.isNull() ? null : v.asString();
    }

    private static String blankToNull(String s) {
        return s == null || s.isBlank() ? null : s;
    }

    private static String truncate(String s, int max) {
        return s == null || s.length() <= max ? s : s.substring(0, max);
    }

    private static Instant instant(JsonNode node, String field) {
        String s = text(node, field);
        try {
            return s == null ? null : Instant.parse(s);
        } catch (Exception e) {
            return null;
        }
    }
}
