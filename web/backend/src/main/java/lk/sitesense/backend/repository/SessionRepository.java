package lk.sitesense.backend.repository;

import lk.sitesense.backend.model.SessionRecord;
import org.springframework.data.jpa.repository.JpaRepository;

public interface SessionRepository extends JpaRepository<SessionRecord, String> {
}
