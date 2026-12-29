package lk.sitesense.backend.web;

import lk.sitesense.backend.model.UserAccount;
import lk.sitesense.backend.model.UserAccount.Role;
import lk.sitesense.backend.service.AccountService;
import org.springframework.http.HttpStatus;
import org.springframework.security.core.Authentication;
import org.springframework.web.bind.annotation.*;

import java.time.Instant;
import java.util.List;

/** Instructors manage the logins here. */
@RestController
@RequestMapping("/api/accounts")
public class AccountController {

    public record AccountDto(String username, Role role, Instant createdAt) {
        static AccountDto of(UserAccount a) {
            return new AccountDto(a.getUsername(), a.getRole(), a.getCreatedAt());
        }
    }

    public record NewAccount(String username, String password, Role role) {
    }

    public record NewPassword(String password) {
    }

    private final AccountService accounts;

    public AccountController(AccountService accounts) {
        this.accounts = accounts;
    }

    @GetMapping
    public List<AccountDto> list() {
        return accounts.list().stream().map(AccountDto::of).toList();
    }

    @PostMapping
    @ResponseStatus(HttpStatus.CREATED)
    public AccountDto create(@RequestBody NewAccount body) {
        return AccountDto.of(accounts.create(body.username(), body.password(), body.role()));
    }

    /** Sets a new password and ends the account's open logins. */
    @PutMapping("/{username}/password")
    @ResponseStatus(HttpStatus.NO_CONTENT)
    public void setPassword(@PathVariable String username, @RequestBody NewPassword body) {
        accounts.setPassword(username, body.password());
    }

    /** Removes the login. The sessions and grades saved under it stay. */
    @DeleteMapping("/{username}")
    @ResponseStatus(HttpStatus.NO_CONTENT)
    public void delete(@PathVariable String username, Authentication user) {
        accounts.delete(username, user.getName());
    }
}
