package lk.sitesense.backend.service;

import lk.sitesense.backend.model.InstructorGrade;
import lk.sitesense.backend.model.StationResult;
import lk.sitesense.backend.repository.InstructorGradeRepository;
import lk.sitesense.backend.repository.SessionRepository;
import org.springframework.stereotype.Service;
import org.springframework.transaction.annotation.Transactional;
import tools.jackson.databind.JsonNode;
import tools.jackson.databind.json.JsonMapper;

import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.*;
import java.util.stream.Collectors;

/**
 * The model results page: the pipeline's cross-validation report for the trained model (and the no-rules ablation,
 * if trained), plus agreement measured live on the graded sessions in MySQL.
 */
@Service
public class ModelReportService {

    /** Same mapping as RULE_BASELINE in ml_pipeline/sitesense_ml/model.py. */
    static final Map<String, Integer> RULE_BASELINE = Map.of(
            "VerifiedHit", 4, "CorrectRejection", 4, "MisclassifiedHit", 3, "UnsupportedHit", 2,
            "SeenNotFlagged", 2, "FalseAlarm", 1, "NeverSeen", 1, "NotInspected", 1);

    /** Feature name prefixes written by the pipeline's features.py. */
    static final Map<String, String> GROUPS = new LinkedHashMap<>();

    static {
        GROUPS.put("ctx", "Context (room, settings)");
        GROUPS.put("obs", "Looking behaviour (gaze samples)");
        GROUPS.put("ep", "Look episodes");
        GROUPS.put("flag", "Flags filed");
        GROUPS.put("sess", "Whole session");
        GROUPS.put("rule", "Rule evaluation");
    }

    private final Path modelDir;
    private final Path ablationDir;
    private final SessionRepository sessions;
    private final InstructorGradeRepository grades;
    private final JsonMapper json = JsonMapper.builder().build();

    public ModelReportService(SiteSenseProperties props, SessionRepository sessions, InstructorGradeRepository grades) {
        this.modelDir = Path.of(props.ml().modelDir()).toAbsolutePath().normalize();
        this.ablationDir = modelDir.resolveSibling(modelDir.getFileName() + "_norules");
        this.sessions = sessions;
        this.grades = grades;
    }

    public record Feature(String name, double gain) {
    }

    public record FeatureGroup(String prefix, String label, int count, double gain, double share) {
    }

    public record Fold(int fold, int nTrain, int nValid, int participantsValid, Double qwkArgmax, Double qwkExpected) {
    }

    public record CvReport(String folder, String trainedUtc, Boolean synthetic, boolean includeRuleFeatures,
                           int nRows, int nParticipants, int nSessions, int nFolds, Map<String, Integer> gradeCounts,
                           Double qwkArgmax, Double qwkExpected, Double foldQwkExpectedMean, Double foldQwkExpectedStd,
                           Double accuracyArgmax, int[][] confusion, Double ruleMappingQwk, Double majorityQwk,
                           List<Fold> folds, List<Feature> topFeatures, List<FeatureGroup> featureGroups) {
    }

    public record InstructorPair(String a, String b, int n, Double qwk) {
    }

    public record LiveAgreement(int gradedStations, int withMlGrade, Double mlQwk, int[][] mlConfusion,
                                int withRuleOutcome, Double ruleQwk, int[][] ruleConfusion,
                                List<InstructorPair> instructorPairs) {
    }

    public record ModelReport(CvReport model, CvReport ablation, String missingReason, LiveAgreement live) {
    }

    @Transactional(readOnly = true)
    public ModelReport report() {
        CvReport model = null;
        String missing = null;
        try {
            model = readCv(modelDir);
            if (model == null) missing = "No cv_report.json in " + modelDir + ". Train a model with: python -m sitesense_ml train";
        } catch (IOException e) {
            missing = "Could not read " + modelDir + ": " + e.getMessage();
        }
        CvReport ablation = null;
        try {
            ablation = readCv(ablationDir);
        } catch (IOException ignored) {
            // the ablation is optional
        }
        return new ModelReport(model, ablation, missing, live());
    }

    private CvReport readCv(Path dir) throws IOException {
        Path cv = dir.resolve("cv_report.json");
        if (!Files.exists(cv)) return null;
        JsonNode r = json.readTree(cv.toFile());
        Path metaFile = dir.resolve("model_meta.json");
        JsonNode meta = Files.exists(metaFile) ? json.readTree(metaFile.toFile()) : json.createObjectNode();

        Map<String, Integer> counts = new TreeMap<>();
        for (Map.Entry<String, JsonNode> e : r.path("grade_counts").properties()) counts.put(e.getKey(), e.getValue().asInt());

        int[][] confusion = new int[Qwk.K][Qwk.K];
        JsonNode rows = r.path("confusion_matrix_argmax").path("rows_true_cols_pred");
        for (int i = 0; i < Qwk.K; i++) for (int j = 0; j < Qwk.K; j++) confusion[i][j] = rows.path(i).path(j).asInt(0);

        List<Fold> folds = new ArrayList<>();
        for (JsonNode f : r.path("folds")) {
            folds.add(new Fold(f.path("fold").asInt(), f.path("n_train").asInt(), f.path("n_valid").asInt(),
                    f.path("participants_valid").asInt(), num(f, "qwk_argmax"), num(f, "qwk_expected")));
        }

        List<Feature> features = readImportance(dir.resolve("feature_importance.csv"));
        double total = features.stream().mapToDouble(Feature::gain).sum();
        List<FeatureGroup> groups = new ArrayList<>();
        for (Map.Entry<String, String> g : GROUPS.entrySet()) {
            List<Feature> in = features.stream().filter(f -> f.name().startsWith(g.getKey() + "_")).toList();
            if (in.isEmpty()) continue;
            double gain = in.stream().mapToDouble(Feature::gain).sum();
            groups.add(new FeatureGroup(g.getKey(), g.getValue(), in.size(), gain, total == 0 ? 0 : gain / total));
        }

        JsonNode baselines = r.path("baselines");
        return new CvReport(dir.getFileName().toString(), text(meta, "trained_utc"),
                meta.path("synthetic").isBoolean() ? meta.path("synthetic").asBoolean() : null,
                r.path("include_rule_features").asBoolean(true),
                r.path("n_rows").asInt(), r.path("n_participants").asInt(), r.path("n_sessions").asInt(),
                r.path("n_folds").asInt(), counts, num(r, "oof_qwk_argmax"), num(r, "oof_qwk_expected"),
                num(r, "fold_qwk_expected_mean"), num(r, "fold_qwk_expected_std"), num(r, "oof_accuracy_argmax"),
                confusion, num(baselines, "rule_mapping_qwk"), num(baselines, "majority_qwk"), folds,
                features.stream().limit(15).toList(), groups);
    }

    private static List<Feature> readImportance(Path csv) throws IOException {
        if (!Files.exists(csv)) return List.of();
        List<Feature> out = new ArrayList<>();
        List<String> lines = Files.readAllLines(csv, StandardCharsets.UTF_8);
        for (String line : lines.subList(Math.min(1, lines.size()), lines.size())) {
            String[] parts = line.split(",");
            if (parts.length < 2) continue;
            try {
                out.add(new Feature(parts[0].trim(), Double.parseDouble(parts[1].trim())));
            } catch (NumberFormatException ignored) {
                // skip malformed rows
            }
        }
        out.sort(Comparator.comparingDouble(Feature::gain).reversed());
        return out;
    }

    /** Agreement on the real graded stations in MySQL. Several instructors are averaged and rounded half up, as in training. */
    private LiveAgreement live() {
        List<InstructorGrade> all = grades.findAll();
        Map<String, List<InstructorGrade>> byStation = all.stream()
                .collect(Collectors.groupingBy(g -> g.getSession().getId() + "|" + g.getStationId()));

        Map<String, StationResult> stations = new HashMap<>();
        Set<String> sessionIds = all.stream().map(g -> g.getSession().getId()).collect(Collectors.toSet());
        for (String id : sessionIds) {
            sessions.findById(id).ifPresent(s -> s.getStations()
                    .forEach(st -> stations.put(id + "|" + st.getStationId(), st)));
        }

        List<int[]> ml = new ArrayList<>();
        List<int[]> rule = new ArrayList<>();
        for (Map.Entry<String, List<InstructorGrade>> e : byStation.entrySet()) {
            double mean = e.getValue().stream().mapToInt(InstructorGrade::getGrade).average().orElse(0);
            int instructor = (int) Math.floor(mean + 0.5);
            StationResult st = stations.get(e.getKey());
            if (st == null) continue;
            if (st.getMlGrade() != null) ml.add(new int[]{instructor, st.getMlGrade()});
            Integer mapped = st.getOutcome() == null ? null : RULE_BASELINE.get(st.getOutcome());
            if (mapped != null) rule.add(new int[]{instructor, mapped});
        }

        // Each pair of instructors on the stations both graded.
        Map<String, Map<String, Integer>> byInstructor = new TreeMap<>(String.CASE_INSENSITIVE_ORDER);
        for (InstructorGrade g : all) {
            byInstructor.computeIfAbsent(g.getInstructorId(), k -> new HashMap<>())
                    .put(g.getSession().getId() + "|" + g.getStationId(), g.getGrade());
        }
        List<String> names = new ArrayList<>(byInstructor.keySet());
        List<InstructorPair> pairs = new ArrayList<>();
        for (int i = 0; i < names.size(); i++) {
            for (int j = i + 1; j < names.size(); j++) {
                Map<String, Integer> a = byInstructor.get(names.get(i));
                Map<String, Integer> b = byInstructor.get(names.get(j));
                List<int[]> both = a.entrySet().stream().filter(x -> b.containsKey(x.getKey()))
                        .map(x -> new int[]{x.getValue(), b.get(x.getKey())}).toList();
                if (!both.isEmpty()) pairs.add(new InstructorPair(names.get(i), names.get(j), both.size(), Qwk.of(both)));
            }
        }

        return new LiveAgreement(byStation.size(), ml.size(), Qwk.of(ml), Qwk.confusion(ml),
                rule.size(), Qwk.of(rule), Qwk.confusion(rule), pairs);
    }

    private static Double num(JsonNode node, String field) {
        JsonNode v = node.path(field);
        return v.isNumber() ? v.asDouble() : null;
    }

    private static String text(JsonNode node, String field) {
        JsonNode v = node.path(field);
        return v.isString() ? v.asString() : null;
    }
}
