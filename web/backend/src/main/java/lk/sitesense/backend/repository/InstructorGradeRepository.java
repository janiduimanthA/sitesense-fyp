package lk.sitesense.backend.repository;

import lk.sitesense.backend.model.InstructorGrade;
import org.springframework.data.jpa.repository.JpaRepository;
import org.springframework.data.jpa.repository.Query;

import java.util.List;
import java.util.Optional;

public interface InstructorGradeRepository extends JpaRepository<InstructorGrade, Long> {

    List<InstructorGrade> findBySession_Id(String sessionId);

    Optional<InstructorGrade> findBySession_IdAndStationIdAndInstructorId(String sessionId, String stationId, String instructorId);

    @Query("select g from InstructorGrade g join fetch g.session s order by s.startedUtc, g.stationId, g.instructorId")
    List<InstructorGrade> findAllForExport();
}
