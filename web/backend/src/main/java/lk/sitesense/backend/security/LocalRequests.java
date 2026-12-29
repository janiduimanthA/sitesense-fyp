package lk.sitesense.backend.security;

import jakarta.servlet.http.HttpServletRequest;

import java.net.InetAddress;
import java.net.UnknownHostException;

/** Tells whether a request comes from this PC itself, also through the Vite proxy (which adds X-Forwarded-For). */
public final class LocalRequests {

    private LocalRequests() {
    }

    public static boolean isLocal(HttpServletRequest request) {
        if (!isLoopback(request.getRemoteAddr())) return false;
        var forwarded = request.getHeaders("X-Forwarded-For");
        while (forwarded.hasMoreElements()) {
            for (String address : forwarded.nextElement().split(",")) {
                if (!isLoopback(address.trim())) return false;
            }
        }
        return true;
    }

    private static boolean isLoopback(String address) {
        if (address == null || !address.matches("[0-9a-fA-F:.]+")) return false; // an IP, so no DNS lookup below
        try {
            return InetAddress.getByName(address).isLoopbackAddress();
        } catch (UnknownHostException e) {
            return false;
        }
    }
}
