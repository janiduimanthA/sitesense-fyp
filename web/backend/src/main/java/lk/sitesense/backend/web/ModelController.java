package lk.sitesense.backend.web;

import lk.sitesense.backend.service.ModelReportService;
import lk.sitesense.backend.service.ModelReportService.ModelReport;
import org.springframework.web.bind.annotation.GetMapping;
import org.springframework.web.bind.annotation.RequestMapping;
import org.springframework.web.bind.annotation.RestController;

@RestController
@RequestMapping("/api/model")
public class ModelController {

    private final ModelReportService reports;

    public ModelController(ModelReportService reports) {
        this.reports = reports;
    }

    /** Cross-validation results of the trained model (and its no-rules ablation), plus live agreement in MySQL. */
    @GetMapping
    public ModelReport report() {
        return reports.report();
    }
}
