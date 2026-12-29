package lk.sitesense.backend.service;

import org.springframework.boot.context.properties.ConfigurationProperties;

/** sitesense.* settings from application.properties. */
@ConfigurationProperties(prefix = "sitesense")
public record SiteSenseProperties(String sessionsDir, Ml ml) {

    public record Ml(String pipelineDir, String python, String modelDir, int timeoutSeconds) {
    }
}
