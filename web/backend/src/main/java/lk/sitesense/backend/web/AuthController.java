package lk.sitesense.backend.web;

import jakarta.servlet.http.HttpServletRequest;
import lk.sitesense.backend.model.UserAccount.Role;
import lk.sitesense.backend.security.LocalRequests;
import lk.sitesense.backend.service.AccountService;
import org.springframework.http.HttpStatus;
import org.springframework.security.core.Authentication;
import org.springframework.web.bind.annotation.*;
import org.springframework.web.server.ResponseStatusException;

/** Who is logged in, and the very first account. Login and logout themselves are in SecurityConfig. */
@RestController
@RequestMapping("/api/auth")
public class AuthController {

    public record Me(String username, Role role, boolean setupNeeded) {
    }

    public record SetupRequest(String username, String password) {
    }

    private final AccountService accounts;

    public AuthController(AccountService accounts) {
        this.accounts = accounts;
    }

    /** Username and role are null when nobody is logged in. */
    @GetMapping("/me")
    public Me me(Authentication user) {
        if (user == null) return new Me(null, null, accounts.setupNeeded());
        return new Me(user.getName(), isInstructor(user) ? Role.INSTRUCTOR : Role.STUDENT, false);
    }

    /** Creates the first instructor. Only from this PC, and only while there is no instructor yet. */
    @PostMapping("/setup")
    @ResponseStatus(HttpStatus.NO_CONTENT)
    public void setup(@RequestBody SetupRequest body, HttpServletRequest request) {
        if (!LocalRequests.isLocal(request)) {
            throw new ResponseStatusException(HttpStatus.FORBIDDEN, "Create the first account on the PC that runs the website.");
        }
        accounts.createFirstInstructor(body.username(), body.password());
    }

    static boolean isInstructor(Authentication user) {
        return user.getAuthorities().stream().anyMatch(a -> "ROLE_INSTRUCTOR".equals(a.getAuthority()));
    }
}
