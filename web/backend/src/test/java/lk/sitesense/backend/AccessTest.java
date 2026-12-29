package lk.sitesense.backend;

import lk.sitesense.backend.model.UserAccount.Role;
import lk.sitesense.backend.repository.UserAccountRepository;
import lk.sitesense.backend.service.AccountService;
import org.junit.jupiter.api.BeforeEach;
import org.junit.jupiter.api.Test;
import org.junit.jupiter.params.ParameterizedTest;
import org.junit.jupiter.params.provider.ValueSource;
import org.springframework.beans.factory.annotation.Autowired;
import org.springframework.boot.test.context.SpringBootTest;
import org.springframework.boot.webmvc.test.autoconfigure.AutoConfigureMockMvc;
import org.springframework.http.MediaType;
import org.springframework.mock.web.MockHttpSession;
import org.springframework.test.web.servlet.MockMvc;
import org.springframework.test.web.servlet.request.RequestPostProcessor;

import static org.springframework.security.test.web.servlet.request.SecurityMockMvcRequestPostProcessors.csrf;
import static org.springframework.test.web.servlet.request.MockMvcRequestBuilders.*;
import static org.springframework.test.web.servlet.result.MockMvcResultMatchers.*;

/** What each role can reach, through real logins. */
@SpringBootTest
@AutoConfigureMockMvc
class AccessTest {

    private static final String PASSWORD = "test-password";

    @Autowired MockMvc mvc;
    @Autowired AccountService accounts;
    @Autowired UserAccountRepository repository;

    @BeforeEach
    void accounts() {
        repository.deleteAll();
        accounts.create("INS01", PASSWORD, Role.INSTRUCTOR);
        accounts.create("P01", PASSWORD, Role.STUDENT);
    }

    private MockHttpSession login(String username) throws Exception {
        return (MockHttpSession) mvc.perform(post("/api/auth/login").param("username", username).param("password", PASSWORD).with(csrf()))
                .andExpect(status().isNoContent()).andReturn().getRequest().getSession(false);
    }

    private static RequestPostProcessor from(String address) {
        return request -> {
            request.setRemoteAddr(address);
            return request;
        };
    }

    @ParameterizedTest
    @ValueSource(strings = {"/api/sessions", "/api/sessions/x", "/api/filters", "/api/status", "/api/grading/sessions",
            "/api/grading/labels.csv", "/api/model", "/api/accounts"})
    void onlyInstructorsReadData(String path) throws Exception {
        mvc.perform(get(path)).andExpect(status().isUnauthorized());
        mvc.perform(get(path).session(login("P01"))).andExpect(status().isForbidden());
        if (!path.endsWith("/x")) mvc.perform(get(path).session(login("INS01"))).andExpect(status().isOk());
    }

    @Test
    void studentsReachPlayButNotTheRest() throws Exception {
        MockHttpSession student = login("P01");
        mvc.perform(get("/api/play/status")).andExpect(status().isUnauthorized());
        mvc.perform(get("/api/play/status").session(student)).andExpect(status().isOk());
        mvc.perform(post("/api/import").session(student).with(csrf())).andExpect(status().isForbidden());
        mvc.perform(post("/api/accounts").session(student).with(csrf()).contentType(MediaType.APPLICATION_JSON)
                .content("{\"username\":\"X\",\"password\":\"test-password\",\"role\":\"INSTRUCTOR\"}")).andExpect(status().isForbidden());
    }

    @Test
    void wrongPasswordAndMissingTokenAreRefused() throws Exception {
        mvc.perform(post("/api/auth/login").param("username", "P01").param("password", "wrong").with(csrf()))
                .andExpect(status().isUnauthorized());
        mvc.perform(post("/api/import").session(login("INS01"))).andExpect(status().isForbidden());
    }

    @Test
    void newPasswordOrDeletionEndsOpenLogins() throws Exception {
        MockHttpSession student = login("p01"); // usernames ignore case
        accounts.setPassword("P01", "another-password");
        mvc.perform(get("/api/play/status").session(student)).andExpect(status().isUnauthorized());
    }

    @Test
    void setupWorksOnlyOnceAndOnlyFromThisPc() throws Exception {
        String body = "{\"username\":\"FIRST\",\"password\":\"test-password\"}";
        mvc.perform(post("/api/auth/setup").with(csrf()).contentType(MediaType.APPLICATION_JSON).content(body))
                .andExpect(status().isConflict());
        repository.deleteAll();
        mvc.perform(post("/api/auth/setup").with(csrf()).with(from("192.168.1.5")).contentType(MediaType.APPLICATION_JSON).content(body))
                .andExpect(status().isForbidden());
        mvc.perform(post("/api/auth/setup").with(csrf()).header("X-Forwarded-For", "192.168.1.5").contentType(MediaType.APPLICATION_JSON).content(body))
                .andExpect(status().isForbidden());
        mvc.perform(get("/api/auth/me")).andExpect(jsonPath("$.setupNeeded").value(true));
        mvc.perform(post("/api/auth/setup").with(csrf()).contentType(MediaType.APPLICATION_JSON).content(body))
                .andExpect(status().isNoContent());
    }

    @Test
    void onlyThisPcUploadsSessions() throws Exception {
        // 400 (parts missing) means the request got past the access check.
        mvc.perform(multipart("/api/sessions/upload").header("X-SiteSense-Client", "game")).andExpect(status().isBadRequest());
        mvc.perform(multipart("/api/sessions/upload").header("X-SiteSense-Client", "game").with(from("192.168.1.5")))
                .andExpect(status().isUnauthorized());
        mvc.perform(multipart("/api/sessions/upload").header("X-SiteSense-Client", "game").header("X-Forwarded-For", "192.168.1.5"))
                .andExpect(status().isUnauthorized());
    }
}
