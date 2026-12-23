package lk.sitesense.backend.service;

import org.slf4j.Logger;
import org.slf4j.LoggerFactory;
import org.springframework.stereotype.Service;

import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.List;
import java.util.concurrent.TimeUnit;

/**
 * Runs the Python pipeline's predict-session for one export folder, which writes ml_grade.json into it
 * (the same thing the game does after a submit). The website then imports that file.
 */
@Service
public class MlGradeService {

    public static final String RESULT_FILE = "ml_grade.json";
    private static final Logger log = LoggerFactory.getLogger(MlGradeService.class);

    private final Path pipelineDir;
    private final Path python;
    private final Path modelDir;
    private final int timeoutSeconds;

    public MlGradeService(SiteSenseProperties props) {
        this.pipelineDir = Path.of(props.ml().pipelineDir()).toAbsolutePath().normalize();
        this.python = Path.of(props.ml().python()).toAbsolutePath().normalize();
        this.modelDir = Path.of(props.ml().modelDir()).toAbsolutePath().normalize();
        this.timeoutSeconds = props.ml().timeoutSeconds();
    }

    /** Why grading can't run, or null when it can. */
    public String unavailableReason() {
        if (!Files.exists(python)) return "no Python at " + python + " (see ml_pipeline/README.md)";
        if (!Files.exists(modelDir.resolve("model_meta.json"))) return "no trained model in " + modelDir;
        return null;
    }

    /** Grades one folder. Returns true when ml_grade.json was written (with a grade or an error). */
    public boolean gradeFolder(Path folder) {
        String reason = unavailableReason();
        if (reason != null) {
            log.info("ML grading skipped: {}", reason);
            return false;
        }
        List<String> command = List.of(python.toString(), "-m", "sitesense_ml", "predict-session",
                "--session", folder.toAbsolutePath().toString(), "--model-dir", modelDir.toString(),
                "--out", folder.resolve(RESULT_FILE).toAbsolutePath().toString());
        try {
            Process process = new ProcessBuilder(command)
                    .directory(pipelineDir.toFile())
                    .redirectErrorStream(true)
                    .redirectOutput(ProcessBuilder.Redirect.DISCARD)
                    .start();
            if (!process.waitFor(timeoutSeconds, TimeUnit.SECONDS)) {
                process.destroyForcibly();
                log.warn("ML grading of {} timed out after {} s", folder.getFileName(), timeoutSeconds);
                return false;
            }
            return Files.exists(folder.resolve(RESULT_FILE));
        } catch (IOException e) {
            log.warn("Could not run Python for {}", folder.getFileName(), e);
            return false;
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
            return false;
        }
    }
}
