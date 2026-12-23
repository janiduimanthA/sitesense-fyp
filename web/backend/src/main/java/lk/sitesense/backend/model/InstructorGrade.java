package lk.sitesense.backend.model;

import jakarta.persistence.*;

import java.time.Instant;

/**
 * An instructor's grade (1-4) for one station of one session: the label the ML model learns from.
 * Each instructor has at most one grade per station; several instructors are averaged by the pipeline.
 * Grades refer to the session, not to its station rows, so re-importing a session keeps them.
 */
@Entity
@Table(name = "instructor_grades",
        uniqueConstraints = @UniqueConstraint(columnNames = {"session_id", "stationId", "instructorId"}))
public class InstructorGrade {

    @Id
    @GeneratedValue(strategy = GenerationType.IDENTITY)
    private Long id;

    @ManyToOne(fetch = FetchType.LAZY, optional = false)
    @JoinColumn(name = "session_id")
    private SessionRecord session;

    @Column(nullable = false, length = 16)
    private String stationId;

    @Column(nullable = false, length = 64)
    private String instructorId;

    @Column(nullable = false)
    private int grade;

    @Column(length = 1000)
    private String notes;

    private Instant gradedAt;

    protected InstructorGrade() {
    }

    public InstructorGrade(SessionRecord session, String stationId, String instructorId) {
        this.session = session;
        this.stationId = stationId;
        this.instructorId = instructorId;
    }

    public Long getId() { return id; }
    public SessionRecord getSession() { return session; }
    public String getStationId() { return stationId; }
    public String getInstructorId() { return instructorId; }
    public int getGrade() { return grade; }
    public void setGrade(int grade) { this.grade = grade; }
    public String getNotes() { return notes; }
    public void setNotes(String notes) { this.notes = notes; }
    public Instant getGradedAt() { return gradedAt; }
    public void setGradedAt(Instant gradedAt) { this.gradedAt = gradedAt; }
}
