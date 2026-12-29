package lk.sitesense.backend.model;

import jakarta.persistence.*;

/** One flag (tablet capture) the player filed, with the rule's verdict on it. */
@Entity
@Table(name = "flags")
public class FlagRecord {

    @Id
    @GeneratedValue(strategy = GenerationType.IDENTITY)
    private Long id;

    @ManyToOne(fetch = FetchType.LAZY, optional = false)
    @JoinColumn(name = "session_id")
    private SessionRecord session;

    private int number;
    private double timeSec;
    private String targetStation;
    private String chosenType;
    private String chosenConsequence;
    private boolean deleted;
    private double zoomFactor;
    private Double framingScore;
    private Double evidenceSec;

    /** Rule verdict, e.g. VerifiedHit, MisclassifiedHit, FalseAlarm, Unframed. */
    private String outcome;
    @Column(length = 500)
    private String summary;

    public Long getId() { return id; }
    public SessionRecord getSession() { return session; }
    void setSession(SessionRecord session) { this.session = session; }
    public int getNumber() { return number; }
    public void setNumber(int number) { this.number = number; }
    public double getTimeSec() { return timeSec; }
    public void setTimeSec(double timeSec) { this.timeSec = timeSec; }
    public String getTargetStation() { return targetStation; }
    public void setTargetStation(String targetStation) { this.targetStation = targetStation; }
    public String getChosenType() { return chosenType; }
    public void setChosenType(String chosenType) { this.chosenType = chosenType; }
    public String getChosenConsequence() { return chosenConsequence; }
    public void setChosenConsequence(String chosenConsequence) { this.chosenConsequence = chosenConsequence; }
    public boolean isDeleted() { return deleted; }
    public void setDeleted(boolean deleted) { this.deleted = deleted; }
    public double getZoomFactor() { return zoomFactor; }
    public void setZoomFactor(double zoomFactor) { this.zoomFactor = zoomFactor; }
    public Double getFramingScore() { return framingScore; }
    public void setFramingScore(Double framingScore) { this.framingScore = framingScore; }
    public Double getEvidenceSec() { return evidenceSec; }
    public void setEvidenceSec(Double evidenceSec) { this.evidenceSec = evidenceSec; }
    public String getOutcome() { return outcome; }
    public void setOutcome(String outcome) { this.outcome = outcome; }
    public String getSummary() { return summary; }
    public void setSummary(String summary) { this.summary = summary; }
}
