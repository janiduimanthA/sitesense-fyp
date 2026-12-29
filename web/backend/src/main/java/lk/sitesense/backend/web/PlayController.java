package lk.sitesense.backend.web;

import jakarta.validation.Valid;
import jakarta.validation.constraints.Pattern;
import lk.sitesense.backend.service.PlayService;
import lk.sitesense.backend.service.PlayService.PlayStatus;
import lk.sitesense.backend.service.SessionImportService.ImportResult;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;
import org.springframework.http.HttpStatus;
import org.springframework.http.ResponseEntity;
import org.springframework.security.core.Authentication;
import org.springframework.web.bind.annotation.GetMapping;
import org.springframework.web.bind.annotation.PostMapping;
import org.springframework.web.bind.annotation.RequestBody;
import org.springframework.web.bind.annotation.RequestMapping;
import org.springframework.web.bind.annotation.RestController;
import org.springframework.web.server.ResponseStatusException;

import java.io.IOException;
import java.time.Instant;

/**
 * Browser play: start the game streamed to the browser, check on it, stop it. A student plays only under their own
 * username and is not told who else is playing; an instructor can start and stop the game for anyone.
 */
@RestController
@RequestMapping("/api/play")
public class PlayController {

    /** participantId is ignored for students. */
    public record StartRequest(
            @Pattern(regexp = "[A-Za-z0-9_-]{0,32}", message = "letters, digits, - and _ only (max 32)") String participantId,
            @Pattern(regexp = "[A-Za-z0-9_-]{0,32}", message = "letters, digits, - and _ only (max 32)") String roomId) {
    }

    /** yours: the running game may be watched and stopped by this login. The other details are null when it may not. */
    public record PlayView(boolean available, String reason, PlayService.State state, boolean yours,
                           String participantId, String roomId, Instant startedAt, int playerPort) {
    }

    private static final Logger log = LoggerFactory.getLogger(PlayController.class);

    private final PlayService play;

    public PlayController(PlayService play) {
        this.play = play;
    }

    @GetMapping("/status")
    public PlayView status(Authentication user) {
        return view(play.status(), user);
    }

    @PostMapping("/start")
    public PlayView start(@Valid @RequestBody StartRequest req, Authentication user) {
        boolean instructor = AuthController.isInstructor(user);
        String participant = instructor ? req.participantId() : user.getName();
        if (participant == null || participant.isBlank()) {
            throw new ResponseStatusException(HttpStatus.BAD_REQUEST, "Enter a participant ID.");
        }
        try {
            return view(play.start(participant, req.roomId()), user);
        } catch (PlayService.BusyException e) {
            throw new ResponseStatusException(HttpStatus.CONFLICT,
                    instructor ? e.getMessage() : "Someone else is playing now. Try again when they have finished.");
        } catch (IllegalStateException e) {
            log.warn("Game not started for {}: {}", participant, e.getMessage());
            throw new ResponseStatusException(HttpStatus.SERVICE_UNAVAILABLE,
                    instructor ? e.getMessage() : "The game is not available. Ask your instructor.");
        } catch (IOException e) {
            log.warn("Game not started for {}: {}", participant, e.toString());
            throw new ResponseStatusException(HttpStatus.INTERNAL_SERVER_ERROR,
                    instructor ? "Could not start the game: " + e.getMessage() : "Could not start the game. Ask your instructor.");
        }
    }

    /** Closes the game and imports the session it saved. Only instructors get the import details. */
    @PostMapping("/stop")
    public ResponseEntity<ImportResult> stop(Authentication user) {
        boolean instructor = AuthController.isInstructor(user);
        try {
            ImportResult result = play.stop(instructor ? null : user.getName());
            return instructor ? ResponseEntity.ok(result) : ResponseEntity.noContent().build();
        } catch (PlayService.BusyException e) {
            throw new ResponseStatusException(HttpStatus.FORBIDDEN, e.getMessage());
        }
    }

    private static PlayView view(PlayStatus s, Authentication user) {
        boolean instructor = AuthController.isInstructor(user);
        boolean yours = s.participantId() != null && (instructor || s.participantId().equalsIgnoreCase(user.getName()));
        String reason = s.reason() == null || instructor ? s.reason() : "ask your instructor";
        return yours
                ? new PlayView(s.available(), reason, s.state(), true, s.participantId(), s.roomId(), s.startedAt(), s.playerPort())
                : new PlayView(s.available(), reason, s.state(), false, null, null, null, 0);
    }
}
