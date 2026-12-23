package lk.sitesense.backend.model;

import jakarta.persistence.*;

/** One station in one session: its truth, what the player did there, the rule verdict and the ML grade. */
@Entity
@Table(name = "station_results", uniqueConstraints = @UniqueConstraint(columnNames = {"session_id", "stationId"}))
public class StationResult {

    @Id
    @GeneratedValue(strategy = GenerationType.IDENTITY)
    private Long id;

    @ManyToOne(fetch = FetchType.LAZY, optional = false)
    @JoinColumn(name = "session_id")
    private SessionRecord session;

    private String stationId;
    /** Hazardous or Safe. */
    private String variant;
    private String trueType;
    private String trueConsequence;

    /** Rule verdict, e.g. VerifiedHit, MisclassifiedHit, Miss, FalseAlarm, CorrectRejection. */
    private String outcome;
    @Column(length = 500)
    private String reason;
    private double attendedSec;
    private boolean observed;
    private int episodeCount;
    private int glanceCount;
    private int flagCount;

    private Integer mlGrade;
    private Double mlExpected;
    private Double mlP1;
    private Double mlP2;
    private Double mlP3;
    private Double mlP4;

    public Long getId() { return id; }
    public SessionRecord getSession() { return session; }
    void setSession(SessionRecord session) { this.session = session; }
    public String getStationId() { return stationId; }
    public void setStationId(String stationId) { this.stationId = stationId; }
    public String getVariant() { return variant; }
    public void setVariant(String variant) { this.variant = variant; }
    public String getTrueType() { return trueType; }
    public void setTrueType(String trueType) { this.trueType = trueType; }
    public String getTrueConsequence() { return trueConsequence; }
    public void setTrueConsequence(String trueConsequence) { this.trueConsequence = trueConsequence; }
    public String getOutcome() { return outcome; }
    public void setOutcome(String outcome) { this.outcome = outcome; }
    public String getReason() { return reason; }
    public void setReason(String reason) { this.reason = reason; }
    public double getAttendedSec() { return attendedSec; }
    public void setAttendedSec(double attendedSec) { this.attendedSec = attendedSec; }
    public boolean isObserved() { return observed; }
    public void setObserved(boolean observed) { this.observed = observed; }
    public int getEpisodeCount() { return episodeCount; }
    public void setEpisodeCount(int episodeCount) { this.episodeCount = episodeCount; }
    public int getGlanceCount() { return glanceCount; }
    public void setGlanceCount(int glanceCount) { this.glanceCount = glanceCount; }
    public int getFlagCount() { return flagCount; }
    public void setFlagCount(int flagCount) { this.flagCount = flagCount; }
    public Integer getMlGrade() { return mlGrade; }
    public void setMlGrade(Integer mlGrade) { this.mlGrade = mlGrade; }
    public Double getMlExpected() { return mlExpected; }
    public void setMlExpected(Double mlExpected) { this.mlExpected = mlExpected; }
    public Double getMlP1() { return mlP1; }
    public Double getMlP2() { return mlP2; }
    public Double getMlP3() { return mlP3; }
    public Double getMlP4() { return mlP4; }

    public void setMlProbabilities(Double p1, Double p2, Double p3, Double p4) {
        this.mlP1 = p1;
        this.mlP2 = p2;
        this.mlP3 = p3;
        this.mlP4 = p4;
    }
}
