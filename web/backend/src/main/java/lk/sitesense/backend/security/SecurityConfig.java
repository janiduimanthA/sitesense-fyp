package lk.sitesense.backend.security;

import jakarta.servlet.DispatcherType;
import lk.sitesense.backend.repository.UserAccountRepository;
import org.springframework.context.annotation.Bean;
import org.springframework.context.annotation.Configuration;
import org.springframework.http.HttpStatus;
import org.springframework.security.authorization.AuthorizationDecision;
import org.springframework.security.config.annotation.web.builders.HttpSecurity;
import org.springframework.security.core.session.SessionRegistry;
import org.springframework.security.core.session.SessionRegistryImpl;
import org.springframework.security.core.userdetails.User;
import org.springframework.security.core.userdetails.UserDetailsService;
import org.springframework.security.core.userdetails.UsernameNotFoundException;
import org.springframework.security.crypto.factory.PasswordEncoderFactories;
import org.springframework.security.crypto.password.PasswordEncoder;
import org.springframework.security.web.SecurityFilterChain;
import org.springframework.security.web.authentication.HttpStatusEntryPoint;
import org.springframework.security.web.session.HttpSessionEventPublisher;

/** Who may call what: students only browser play, instructors everything. Login is a session cookie. */
@Configuration
public class SecurityConfig {

    @Bean
    SecurityFilterChain api(HttpSecurity http, SessionRegistry sessions) throws Exception {
        return http
                .authorizeHttpRequests(a -> a
                        .dispatcherTypeMatchers(DispatcherType.ERROR).permitAll()
                        .requestMatchers("/api/auth/**").permitAll()
                        // The game has no login: it posts its sessions from this same PC.
                        .requestMatchers("/api/sessions/upload").access((user, ctx) ->
                                new AuthorizationDecision(LocalRequests.isLocal(ctx.getRequest())))
                        .requestMatchers("/api/play/**").authenticated()
                        .requestMatchers("/api/**").hasRole("INSTRUCTOR")
                        .anyRequest().denyAll())
                // The token cookie is read by axios and sent back as a header, so other websites can't post here.
                .csrf(c -> c.spa().ignoringRequestMatchers("/api/sessions/upload"))
                .formLogin(f -> f
                        .loginProcessingUrl("/api/auth/login")
                        .successHandler((req, res, auth) -> res.setStatus(204))
                        .failureHandler((req, res, e) -> res.setStatus(401)))
                .logout(l -> l
                        .logoutUrl("/api/auth/logout")
                        .logoutSuccessHandler((req, res, auth) -> res.setStatus(204)))
                .exceptionHandling(e -> e.authenticationEntryPoint(new HttpStatusEntryPoint(HttpStatus.UNAUTHORIZED)))
                .requestCache(c -> c.disable())
                // Registered so a deleted account or a changed password ends that account's open logins.
                .sessionManagement(s -> s.maximumSessions(-1).sessionRegistry(sessions)
                        .expiredSessionStrategy(e -> e.getResponse().setStatus(401)))
                .build();
    }

    @Bean
    UserDetailsService accountLogins(UserAccountRepository accounts) {
        return name -> accounts.findByUsernameIgnoreCase(name)
                .map(a -> User.withUsername(a.getUsername()).password(a.getPasswordHash()).roles(a.getRole().name()).build())
                .orElseThrow(() -> new UsernameNotFoundException("No such account"));
    }

    @Bean
    PasswordEncoder passwordEncoder() {
        return PasswordEncoderFactories.createDelegatingPasswordEncoder();
    }

    @Bean
    SessionRegistry sessionRegistry() {
        return new SessionRegistryImpl();
    }

    @Bean
    static HttpSessionEventPublisher httpSessionEventPublisher() {
        return new HttpSessionEventPublisher();
    }
}
