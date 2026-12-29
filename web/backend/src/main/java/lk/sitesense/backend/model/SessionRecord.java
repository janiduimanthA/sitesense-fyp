package lk.sitesense.backend.model;

import jakarta.persistence.*;

import java.time.Instant;
import java.util.ArrayList;
import java.util.List;

/** One exported session (Saved/HazardDemo/Sessions/&lt;SessionId&gt;/session.json). */
@Entity
@Table(name = "sessions")
public class SessionRecord {

    @Id
    @Column(length = 64)
    private String id;

    private String participantId;
    private String roomId;
    private String mapName;
    private Instant startedUtc;
    private Instant exportedUtc;
    private String exportReason;
    private boolean submitted;
    private boolean practice;
    private boolean editor;
    private double durationSec;

    private String ruleVersion;
    private String settingsLabel;
    private int flagsUsed;
    private int flagBudget;

    /** Rule grade (e.g. 0.5 of MaxGrade 1.0); null when the session was not evaluated. */
    private Double ruleGrade;
    private Double ruleMaxGrade;
    private Double hitRate;
    private Double falseAlarmRate;
    private Double dPrime;
    private Double searchCoverage;
    private Double classificationAccuracy;
    private boolean patternRaised;
    private String patternDescription;

    /** ML grade 1-4 from ml_grade.json; null when not graded yet. */
    private Integer mlGrade;
    private Double mlExpected;
    private Boolean mlModelSynthetic;
    @Column(length = 400)
    private String mlError;

    private Instant importedAt;
    @Column(length = 500)
    private String folder;

    @OneToMany(mappedBy = "session", cascade = CascadeType.ALL, orphanRemoval = true)
    @OrderBy("stationId")
    private List<StationResult> stations = new ArrayList<>();

    @OneToMany(mappedBy = "session", cascade = CascadeType.ALL, orphanRemoval = true)
    @OrderBy("number")
    private List<FlagRecord> flags = new ArrayList<>();

    protected SessionRecord() {
    }

    public SessionRecord(String id) {
        this.id = id;
    }

    public void addStation(StationResult station) {
        station.setSession(this);
        stations.add(station);
    }

    public void addFlag(FlagRecord flag) {
        flag.setSession(this);
        flags.add(flag);
    }

    public String getId() { return id; }
    public String getParticipantId() { return participantId; }
    public void setParticipantId(String participantId) { this.participantId = participantId; }
    public String getRoomId() { return roomId; }
    public void setRoomId(String roomId) { this.roomId = roomId; }
    public String getMapName() { return mapName; }
    public void setMapName(String mapName) { this.mapName = mapName; }
    public Instant getStartedUtc() { return startedUtc; }
    public void setStartedUtc(Instant startedUtc) { this.startedUtc = startedUtc; }
    public Instant getExportedUtc() { return exportedUtc; }
    public void setExportedUtc(Instant exportedUtc) { this.exportedUtc = exportedUtc; }
    public String getExportReason() { return exportReason; }
    public void setExportReason(String exportReason) { this.exportReason = exportReason; }
    public boolean isSubmitted() { return submitted; }
    public void setSubmitted(boolean submitted) { this.submitted = submitted; }
    public boolean isPractice() { return practice; }
    public void setPractice(boolean practice) { this.practice = practice; }
    public boolean isEditor() { return editor; }
    public void setEditor(boolean editor) { this.editor = editor; }
    public double getDurationSec() { return durationSec; }
    public void setDurationSec(double durationSec) { this.durationSec = durationSec; }
    public String getRuleVersion() { return ruleVersion; }
    public void setRuleVersion(String ruleVersion) { this.ruleVersion = ruleVersion; }
    public String getSettingsLabel() { return settingsLabel; }
    public void setSettingsLabel(String settingsLabel) { this.settingsLabel = settingsLabel; }
    public int getFlagsUsed() { return flagsUsed; }
    public void setFlagsUsed(int flagsUsed) { this.flagsUsed = flagsUsed; }
    public int getFlagBudget() { return flagBudget; }
    public void setFlagBudget(int flagBudget) { this.flagBudget = flagBudget; }
    public Double getRuleGrade() { return ruleGrade; }
    public void setRuleGrade(Double ruleGrade) { this.ruleGrade = ruleGrade; }
    public Double getRuleMaxGrade() { return ruleMaxGrade; }
    public void setRuleMaxGrade(Double ruleMaxGrade) { this.ruleMaxGrade = ruleMaxGrade; }
    public Double getHitRate() { return hitRate; }
    public void setHitRate(Double hitRate) { this.hitRate = hitRate; }
    public Double getFalseAlarmRate() { return falseAlarmRate; }
    public void setFalseAlarmRate(Double falseAlarmRate) { this.falseAlarmRate = falseAlarmRate; }
    public Double getDPrime() { return dPrime; }
    public void setDPrime(Double dPrime) { this.dPrime = dPrime; }
    public Double getSearchCoverage() { return searchCoverage; }
    public void setSearchCoverage(Double searchCoverage) { this.searchCoverage = searchCoverage; }
    public Double getClassificationAccuracy() { return classificationAccuracy; }
    public void setClassificationAccuracy(Double classificationAccuracy) { this.classificationAccuracy = classificationAccuracy; }
    public boolean isPatternRaised() { return patternRaised; }
    public void setPatternRaised(boolean patternRaised) { this.patternRaised = patternRaised; }
    public String getPatternDescription() { return patternDescription; }
    public void setPatternDescription(String patternDescription) { this.patternDescription = patternDescription; }
    public Integer getMlGrade() { return mlGrade; }
    public void setMlGrade(Integer mlGrade) { this.mlGrade = mlGrade; }
    public Double getMlExpected() { return mlExpected; }
    public void setMlExpected(Double mlExpected) { this.mlExpected = mlExpected; }
    public Boolean getMlModelSynthetic() { return mlModelSynthetic; }
    public void setMlModelSynthetic(Boolean mlModelSynthetic) { this.mlModelSynthetic = mlModelSynthetic; }
    public String getMlError() { return mlError; }
    public void setMlError(String mlError) { this.mlError = mlError; }
    public Instant getImportedAt() { return importedAt; }
    public void setImportedAt(Instant importedAt) { this.importedAt = importedAt; }
    public String getFolder() { return folder; }
    public void setFolder(String folder) { this.folder = folder; }
    public List<StationResult> getStations() { return stations; }
    public List<FlagRecord> getFlags() { return flags; }
}
