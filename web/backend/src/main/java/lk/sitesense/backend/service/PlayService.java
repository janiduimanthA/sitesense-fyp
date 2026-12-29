package lk.sitesense.backend.service;

import jakarta.annotation.PreDestroy;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;
import org.springframework.beans.factory.annotation.Value;
import org.springframework.stereotype.Service;

import java.io.IOException;
import java.net.URI;
import java.net.http.HttpClient;
import java.net.http.HttpRequest;
import java.net.http.HttpResponse;
import java.nio.file.Files;
import java.nio.file.Path;
import java.time.Duration;
import java.time.Instant;
import java.util.ArrayList;
import java.util.List;
import java.util.regex.Pattern;

/**
 * Starts the game for browser play: the Pixel Streaming signalling server (Node) and the game itself,
 * off-screen, streaming to it. One game at a time, because the game runs on this PC.
 */
@Service
public class PlayService {

    private static final Logger log = LoggerFactory.getLogger(PlayService.class);

    /** Participant and room IDs go onto the game's command line, so only plain IDs are allowed. */
    public static final Pattern ID = Pattern.compile("[A-Za-z0-9_-]{1,32}");

    public enum State { IDLE, STARTING, RUNNING }

    public record PlayStatus(boolean available, String reason, State state, String participantId, String roomId,
                             Instant startedAt, int playerPort) {
    }

    public static class BusyException extends RuntimeException {
        public BusyException(String message) { super(message); }
    }

    private final SiteSenseProperties.Play cfg;
    private final SessionImportService importer;
    private final int serverPort;
    // HTTP/1.1: the streaming server answers Java's default HTTP/2 upgrade request with 400.
    private final HttpClient http = HttpClient.newBuilder()
            .version(HttpClient.Version.HTTP_1_1)
            .connectTimeout(Duration.ofSeconds(1))
            .build();

    private Process signalling;
    private Process game;
    private String participantId;
    private String roomId;
    private Instant startedAt;

    public PlayService(SiteSenseProperties props, SessionImportService importer,
                       @Value("${server.port:8080}") int serverPort) {
        this.serverPort = serverPort;
        // Per port, so a second backend (tests) leaves this one's game alone.
        this.gamePidFile = Path.of(System.getProperty("java.io.tmpdir"), "sitesense-play-game-" + serverPort + ".pid");
        this.cfg = props.play();
        this.importer = importer;
        closeLeftoverGame();
    }

    /**
     * The PID of the game we started, kept in a file so a later backend can close it. When the backend is stopped
     * hard (no @PreDestroy), its game keeps running and keeps streaming; the player then shows that old game.
     */
    private final Path gamePidFile;

    /** Closes a game left running by an earlier backend, if the PID file still points at an Unreal process. */
    private void closeLeftoverGame() {
        try {
            if (!Files.exists(gamePidFile)) return;
            long pid = Long.parseLong(Files.readString(gamePidFile).trim());
            ProcessHandle.of(pid)
                    .filter(ProcessHandle::isAlive)
                    .filter(h -> h.info().command().map(c -> c.toLowerCase().endsWith("unrealeditor.exe")).orElse(false))
                    .ifPresent(h -> {
                        log.info("Closing a game left running by an earlier backend (pid {})", pid);
                        h.descendants().forEach(ProcessHandle::destroyForcibly);
                        h.destroyForcibly();
                        h.onExit().completeOnTimeout(h, 10, java.util.concurrent.TimeUnit.SECONDS).join();
                    });
            Files.deleteIfExists(gamePidFile);
        } catch (IOException | NumberFormatException e) {
            log.warn("Could not check for a leftover game: {}", e.toString());
        }
    }

    private void rememberGame(Process p) {
        try {
            Files.writeString(gamePidFile, Long.toString(p.pid()));
        } catch (IOException e) {
            log.warn("Could not save the game's PID: {}", e.toString());
        }
    }

    private void forgetGame() {
        try {
            Files.deleteIfExists(gamePidFile);
        } catch (IOException ignored) {
            // nothing to clean up
        }
    }

    /** Why browser play cannot start on this PC, or null when it can. */
    public String unavailableReason() {
        if (cfg == null) return "sitesense.play settings are missing from application.properties";
        if (!Files.isRegularFile(Path.of(cfg.editorExe()))) return "Unreal Editor not found at " + cfg.editorExe();
        if (!Files.isRegularFile(Path.of(cfg.project()))) return "game project not found at " + Path.of(cfg.project()).toAbsolutePath().normalize();
        if (!Files.isRegularFile(signallingDir().resolve("dist/index.js")))
            return "streaming server not built in " + signallingDir() + " (see web/README.md, Browser play)";
        return null;
    }

    public synchronized PlayStatus status() {
        String reason = unavailableReason();
        State state = State.IDLE;
        if (gameAlive()) state = streamerConnected() ? State.RUNNING : State.STARTING;
        boolean active = state != State.IDLE;
        return new PlayStatus(reason == null, reason, state,
                active ? participantId : null, active ? roomId : null, active ? startedAt : null,
                cfg == null ? 0 : cfg.playerPort());
    }

    public synchronized PlayStatus start(String participant, String room) throws IOException {
        String reason = unavailableReason();
        if (reason != null) throw new IllegalStateException("Browser play unavailable: " + reason);
        if (gameAlive()) throw new BusyException("A game is already running for " + participantId + ". Stop it first.");

        closeLeftoverGame();
        ensureSignalling();

        List<String> cmd = new ArrayList<>(List.of(
                Path.of(cfg.editorExe()).toString(),
                Path.of(cfg.project()).toAbsolutePath().normalize().toString(),
                "-game", "-RenderOffScreen", "-ForceRes", "-NoSplash", "-Unattended",
                "-ResX=" + cfg.resX(), "-ResY=" + cfg.resY(),
                "-PixelStreamingConnectionURL=ws://127.0.0.1:" + cfg.streamerPort(),
                "-PixelStreamingEncoderCodec=" + cfg.codec(),
                "-PixelStreamingWebRTCFps=" + cfg.fps(),
                "-StudentView",
                "-Backend=http://127.0.0.1:" + serverPort, // the game sends its sessions here and gets the ML grade back
                "-Participant=" + participant));
        if (room != null && !room.isBlank()) cmd.add("-Room=" + room);

        game = new ProcessBuilder(cmd)
                .redirectErrorStream(true)
                .redirectOutput(ProcessBuilder.Redirect.DISCARD)
                .start();
        rememberGame(game);
        participantId = participant;
        roomId = room == null || room.isBlank() ? null : room;
        startedAt = Instant.now();
        log.info("Browser play started for {} (pid {})", participant, game.pid());
        return status();
    }

    /**
     * Closes the game and imports whatever session it saved. With onlyFor set, a game running for anyone else is
     * left alone (BusyException).
     */
    public synchronized SessionImportService.ImportResult stop(String onlyFor) {
        if (gameAlive() && onlyFor != null && !onlyFor.equalsIgnoreCase(participantId)) {
            throw new BusyException("The running game is not yours.");
        }
        if (gameAlive()) {
            log.info("Stopping browser play for {}", participantId);
            kill(game);
        }
        game = null;
        forgetGame();
        return importer.importAll(false);
    }

    @PreDestroy
    public synchronized void shutdown() {
        kill(game);
        forgetGame();
        kill(signalling);
    }

    private boolean gameAlive() {
        return game != null && game.isAlive();
    }

    private Path signallingDir() {
        return Path.of(cfg.signallingDir()).toAbsolutePath().normalize();
    }

    private String playerBase() {
        return "http://127.0.0.1:" + cfg.playerPort();
    }

    private boolean serverUp() {
        return get("/") != null;
    }

    /** The signalling server lists the game once it has connected and can stream. */
    private boolean streamerConnected() {
        String body = get("/api/streamers");
        return body != null && body.trim().startsWith("[") && !body.trim().equals("[]");
    }

    private String get(String path) {
        try {
            HttpResponse<String> r = http.send(
                    HttpRequest.newBuilder(URI.create(playerBase() + path)).timeout(Duration.ofSeconds(2)).build(),
                    HttpResponse.BodyHandlers.ofString());
            return r.statusCode() == 200 ? r.body() : null;
        } catch (IOException e) {
            return null;
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
            return null;
        }
    }

    private void ensureSignalling() throws IOException {
        if ((signalling != null && signalling.isAlive()) || serverUp()) return;
        Path dir = signallingDir();
        signalling = new ProcessBuilder(cfg.node(), "dist/index.js",
                "--serve", "--rest_api",
                "--http_root", dir.resolve("www").toString(),
                "--homepage", "player.html",
                "--player_port", String.valueOf(cfg.playerPort()),
                "--streamer_port", String.valueOf(cfg.streamerPort()),
                "--log_folder", dir.resolve("logs").toString())
                .directory(dir.toFile())
                .redirectErrorStream(true)
                .redirectOutput(ProcessBuilder.Redirect.DISCARD)
                .start();
        log.info("Started the Pixel Streaming server (pid {})", signalling.pid());
        for (int i = 0; i < 40 && !serverUp(); i++) {
            if (!signalling.isAlive()) throw new IOException("The streaming server exited at start (exit " + signalling.exitValue() + ")");
            try {
                Thread.sleep(250);
            } catch (InterruptedException e) {
                Thread.currentThread().interrupt();
                throw new IOException("Interrupted while starting the streaming server");
            }
        }
        if (!serverUp()) throw new IOException("The streaming server did not answer on port " + cfg.playerPort());
    }

    private static void kill(Process p) {
        if (p == null || !p.isAlive()) return;
        p.descendants().forEach(ProcessHandle::destroyForcibly);
        p.destroyForcibly();
        try {
            p.waitFor(10, java.util.concurrent.TimeUnit.SECONDS);
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
        }
    }
}
