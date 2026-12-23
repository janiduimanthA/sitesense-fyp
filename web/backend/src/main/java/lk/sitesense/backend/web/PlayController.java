package lk.sitesense.backend.web;

import jakarta.validation.Valid;
import jakarta.validation.constraints.NotBlank;
import jakarta.validation.constraints.Pattern;
import lk.sitesense.backend.service.PlayService;
import lk.sitesense.backend.service.PlayService.PlayStatus;
import lk.sitesense.backend.service.SessionImportService.ImportResult;
import org.springframework.http.HttpStatus;
import org.springframework.web.bind.annotation.GetMapping;
import org.springframework.web.bind.annotation.PostMapping;
import org.springframework.web.bind.annotation.RequestBody;
import org.springframework.web.bind.annotation.RequestMapping;
import org.springframework.web.bind.annotation.RestController;
import org.springframework.web.server.ResponseStatusException;

import java.io.IOException;

/** Browser play: start the game streamed to the browser, check on it, stop it. */
@RestController
@RequestMapping("/api/play")
public class PlayController {

    public record StartRequest(
            @NotBlank @Pattern(regexp = "[A-Za-z0-9_-]{1,32}", message = "letters, digits, - and _ only (max 32)") String participantId,
            @Pattern(regexp = "[A-Za-z0-9_-]{0,32}", message = "letters, digits, - and _ only (max 32)") String roomId) {
    }

    private final PlayService play;

    public PlayController(PlayService play) {
        this.play = play;
    }

    @GetMapping("/status")
    public PlayStatus status() {
        return play.status();
    }

    @PostMapping("/start")
    public PlayStatus start(@Valid @RequestBody StartRequest req) {
        try {
            return play.start(req.participantId(), req.roomId());
        } catch (PlayService.BusyException e) {
            throw new ResponseStatusException(HttpStatus.CONFLICT, e.getMessage());
        } catch (IllegalStateException e) {
            throw new ResponseStatusException(HttpStatus.SERVICE_UNAVAILABLE, e.getMessage());
        } catch (IOException e) {
            throw new ResponseStatusException(HttpStatus.INTERNAL_SERVER_ERROR, "Could not start the game: " + e.getMessage());
        }
    }

    /** Closes the game and imports the session it saved (if the student submitted). */
    @PostMapping("/stop")
    public ImportResult stop() {
        return play.stop();
    }
}
