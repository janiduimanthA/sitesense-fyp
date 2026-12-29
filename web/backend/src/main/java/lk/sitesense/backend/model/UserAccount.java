package lk.sitesense.backend.model;

import jakarta.persistence.*;

import java.time.Instant;

/**
 * A login. The username doubles as the ID in the data: a student's sessions are saved under it as the participant ID,
 * an instructor's grades as the instructor ID. Deleting an account keeps both.
 */
@Entity
@Table(name = "user_accounts")
public class UserAccount {

    public enum Role { STUDENT, INSTRUCTOR }

    @Id
    @GeneratedValue(strategy = GenerationType.IDENTITY)
    private Long id;

    @Column(nullable = false, unique = true, length = 32)
    private String username;

    @Column(nullable = false, length = 200)
    private String passwordHash;

    @Enumerated(EnumType.STRING)
    @Column(name = "account_role", nullable = false, length = 16)
    private Role role;

    private Instant createdAt;

    protected UserAccount() {
    }

    public UserAccount(String username, String passwordHash, Role role) {
        this.username = username;
        this.passwordHash = passwordHash;
        this.role = role;
        this.createdAt = Instant.now();
    }

    public Long getId() { return id; }
    public String getUsername() { return username; }
    public String getPasswordHash() { return passwordHash; }
    public void setPasswordHash(String passwordHash) { this.passwordHash = passwordHash; }
    public Role getRole() { return role; }
    public Instant getCreatedAt() { return createdAt; }
}
