"""SiteSense hazard-detection grader: features from session exports, LightGBM on instructor grades.

Input format: HazardDemo/Docs/SessionExport_Schema.md (SchemaVersion 1).
"""

SUPPORTED_SCHEMA_VERSIONS = {1}
GRADES = (1, 2, 3, 4)
