package lk.sitesense.backend.service;

import lk.sitesense.backend.model.UserAccount;
import lk.sitesense.backend.model.UserAccount.Role;
import lk.sitesense.backend.repository.UserAccountRepository;
import org.springframework.data.domain.Sort;
import org.springframework.http.HttpStatus;
import org.springframework.security.core.session.SessionInformation;
import org.springframework.security.core.session.SessionRegistry;
import org.springframework.security.core.userdetails.UserDetails;
import org.springframework.security.crypto.password.PasswordEncoder;
import org.springframework.stereotype.Service;
import org.springframework.web.server.ResponseStatusException;

import java.nio.charset.StandardCharsets;
import java.util.List;

/** Creates, lists and removes logins. */
@Service
public class AccountService {

    private static final int MIN_PASSWORD = 8;
    private static final int MAX_PASSWORD_BYTES = 72; // bcrypt's limit

    private final UserAccountRepository accounts;
    private final PasswordEncoder encoder;
    private final SessionRegistry sessions;

    public AccountService(UserAccountRepository accounts, PasswordEncoder encoder, SessionRegistry sessions) {
        this.accounts = accounts;
        this.encoder = encoder;
        this.sessions = sessions;
    }

    /** True until the first instructor account exists; nobody can log in to create accounts before that. */
    public boolean setupNeeded() {
        return !accounts.existsByRole(Role.INSTRUCTOR);
    }

    public synchronized UserAccount createFirstInstructor(String username, String password) {
        if (!setupNeeded()) throw new ResponseStatusException(HttpStatus.CONFLICT, "An instructor account already exists. Log in instead.");
        return create(username, password, Role.INSTRUCTOR);
    }

    public synchronized UserAccount create(String username, String password, Role role) {
        // The ID goes onto the game's command line and into file and CSV data, so only plain IDs are allowed.
        if (username == null || !PlayService.ID.matcher(username).matches()) {
            throw bad("The username may use letters, digits, - and _ only (up to 32 characters), e.g. P01.");
        }
        if (role == null) throw bad("Choose a role.");
        checkPassword(password);
        if (accounts.findByUsernameIgnoreCase(username).isPresent()) {
            throw new ResponseStatusException(HttpStatus.CONFLICT, "The username " + username + " is already taken.");
        }
        return accounts.save(new UserAccount(username, encoder.encode(password), role));
    }

    public List<UserAccount> list() {
        return accounts.findAll(Sort.by("role", "username"));
    }

    public synchronized void setPassword(String username, String password) {
        checkPassword(password);
        UserAccount a = find(username);
        a.setPasswordHash(encoder.encode(password));
        accounts.save(a);
        endLogins(a);
    }

    /** Not your own account, so there is always an instructor left. */
    public synchronized void delete(String username, String deletedBy) {
        UserAccount a = find(username);
        if (a.getUsername().equalsIgnoreCase(deletedBy)) throw bad("You can't delete the account you are logged in with.");
        accounts.delete(a);
        endLogins(a);
    }

    private void endLogins(UserAccount a) {
        for (Object principal : sessions.getAllPrincipals()) {
            if (principal instanceof UserDetails u && u.getUsername().equalsIgnoreCase(a.getUsername())) {
                sessions.getAllSessions(principal, false).forEach(SessionInformation::expireNow);
            }
        }
    }

    private UserAccount find(String username) {
        return accounts.findByUsernameIgnoreCase(username)
                .orElseThrow(() -> new ResponseStatusException(HttpStatus.NOT_FOUND, "No account " + username));
    }

    private static void checkPassword(String password) {
        if (password == null || password.length() < MIN_PASSWORD) {
            throw bad("The password needs at least " + MIN_PASSWORD + " characters.");
        }
        if (password.getBytes(StandardCharsets.UTF_8).length > MAX_PASSWORD_BYTES) throw bad("The password is too long.");
    }

    private static ResponseStatusException bad(String message) {
        return new ResponseStatusException(HttpStatus.BAD_REQUEST, message);
    }
}
