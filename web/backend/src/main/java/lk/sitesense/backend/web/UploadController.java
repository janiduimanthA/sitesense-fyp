package lk.sitesense.backend.web;

import lk.sitesense.backend.service.SessionUploadService;
import lk.sitesense.backend.service.SessionUploadService.UploadResult;
import org.springframework.http.HttpStatus;
import org.springframework.http.MediaType;
import org.springframework.web.bind.annotation.PostMapping;
import org.springframework.web.bind.annotation.RequestMapping;
import org.springframework.web.bind.annotation.RequestPart;
import org.springframework.web.bind.annotation.RestController;
import org.springframework.web.multipart.MultipartFile;
import org.springframework.web.server.ResponseStatusException;

import java.io.IOException;

/** The game posts each session here when it is started with -Backend=. No login, but only from this PC (SecurityConfig). */
@RestController
@RequestMapping("/api/sessions")
public class UploadController {

    private final SessionUploadService uploads;

    public UploadController(SessionUploadService uploads) {
        this.uploads = uploads;
    }

    /**
     * Stores, grades (after a submit) and imports one session. The X-SiteSense-Client header is required because a
     * browser won't let another website send it, so a page the user happens to visit can't post fake sessions here.
     */
    @PostMapping(path = "/upload", consumes = MediaType.MULTIPART_FORM_DATA_VALUE, headers = "X-SiteSense-Client")
    public UploadResult upload(@RequestPart("session") MultipartFile session,
                               @RequestPart("samples") MultipartFile samples,
                               @RequestPart("events") MultipartFile events) throws IOException {
        try {
            return uploads.upload(session.getBytes(), samples.getBytes(), events.getBytes());
        } catch (IllegalArgumentException e) {
            throw new ResponseStatusException(HttpStatus.BAD_REQUEST, e.getMessage());
        }
    }
}
