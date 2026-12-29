package lk.sitesense.backend.service;

import org.springframework.stereotype.Service;
import tools.jackson.core.JacksonException;
import tools.jackson.databind.JsonNode;
import tools.jackson.databind.json.JsonMapper;

import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.StandardCopyOption;
import java.util.Arrays;
import java.util.regex.Pattern;

/**
 * Takes a session straight from the game: stores the same three files the game exports, runs the ML grader after a
 * submit, imports the session into MySQL and hands the grade back. The game then needs neither this PC's disk nor Python.
 */
@Service
public class SessionUploadService {

    /** As made by the game, e.g. 20261223T153017Z_edec2df9. It becomes a folder name, so nothing else is accepted. */
    private static final Pattern SESSION_ID = Pattern.compile("\\d{8}T\\d{6}Z_[0-9a-f]{8}");

    /** MlGrade is ml_grade.json as the pipeline wrote it, or null; MlReason then says why there is none. */
    public record UploadResult(String sessionId, JsonNode mlGrade, String mlReason) {
    }

    private final SessionImportService importer;
    private final MlGradeService mlGrades;
    private final Path sessionsDir;
    private final JsonMapper json = JsonMapper.builder().build();
    private final Object fileLock = new Object();

    public SessionUploadService(SessionImportService importer, MlGradeService mlGrades, SiteSenseProperties props) {
        this.importer = importer;
        this.mlGrades = mlGrades;
        this.sessionsDir = Path.of(props.sessionsDir()).toAbsolutePath().normalize();
    }

    /** Throws IllegalArgumentException when the files are not a session this backend can read. */
    public UploadResult upload(byte[] sessionJson, byte[] samplesCsv, byte[] eventsCsv) throws IOException {
        JsonNode meta;
        try {
            meta = json.readTree(sessionJson);
        } catch (JacksonException e) {
            throw new IllegalArgumentException("session is not valid JSON");
        }
        String id = meta.path("SessionId").asString("");
        if (!SESSION_ID.matcher(id).matches()) {
            throw new IllegalArgumentException("session has no valid SessionId");
        }
        if (meta.path("SchemaVersion").asInt(-1) != SessionImportService.SUPPORTED_SCHEMA) {
            throw new IllegalArgumentException("SchemaVersion not supported");
        }

        Path folder = sessionsDir.resolve(id);
        Path gradeFile = folder.resolve(MlGradeService.RESULT_FILE);
        boolean submitted = "submit".equals(meta.path("ExportReason").asString(""));
        synchronized (fileLock) {
            Files.createDirectories(folder);
            write(folder.resolve("samples.csv"), samplesCsv);
            write(folder.resolve("events.csv"), eventsCsv);
            write(folder.resolve("session.json"), sessionJson); // last: it marks a complete export
            if (submitted) Files.deleteIfExists(gradeFile);
        }

        // Only a submitted report is graded here, as in the game; a later export of the session keeps that grade.
        String reason = null;
        if (submitted) {
            reason = mlGrades.unavailableReason();
            if (reason == null && !mlGrades.gradeFolder(folder)) reason = "the grader did not finish";
        }
        importer.importFolder(folder);
        JsonNode grade = Files.exists(gradeFile) ? json.readTree(Files.readAllBytes(gradeFile)) : null;
        return new UploadResult(id, grade, grade == null ? reason : null);
    }

    /** A game on this same PC has already written identical files here: leave those alone. */
    private static void write(Path file, byte[] content) throws IOException {
        if (Files.exists(file) && Arrays.equals(Files.readAllBytes(file), content)) return;
        Path part = file.resolveSibling(file.getFileName() + ".part");
        Files.write(part, content);
        Files.move(part, file, StandardCopyOption.REPLACE_EXISTING);
    }
}
