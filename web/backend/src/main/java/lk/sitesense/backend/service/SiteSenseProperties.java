package lk.sitesense.backend.service;

import org.springframework.boot.context.properties.ConfigurationProperties;

/** sitesense.* settings from application.properties. */
@ConfigurationProperties(prefix = "sitesense")
public record SiteSenseProperties(String sessionsDir, Ml ml, Play play) {

    public record Ml(String pipelineDir, String python, String modelDir, int timeoutSeconds) {
    }

    /** Browser play: the game streamed with Pixel Streaming, started from the website. */
    public record Play(String editorExe, String project, String signallingDir, String node,
                       int playerPort, int streamerPort, int resX, int resY, int fps, String codec) {
    }
}
