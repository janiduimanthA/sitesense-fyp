# SiteSense dashboard (React + Spring Boot + MySQL)

Shows the game's exported sessions with the rule grade and the ML grade.
Local use only: it reads participant data.

```
UE5 game -> Saved/HazardDemo/Sessions/<id>/ (session.json, ml_grade.json)
         -> Spring Boot (web/backend, port 8080) -> MySQL database "fyp"
         -> React (web/frontend, port 5173)
```

## One-time setup

1. In MySQL Workbench:
   ```sql
   CREATE DATABASE IF NOT EXISTS fyp;
   CREATE USER IF NOT EXISTS 'sitesense'@'localhost' IDENTIFIED BY 'your-password';
   GRANT ALL PRIVILEGES ON fyp.* TO 'sitesense'@'localhost';
   ```
2. In PowerShell, store the password (then open a new terminal):
   ```powershell
   setx SITESENSE_DB_PASSWORD "your-password"
   ```
3. Install the React packages:
   ```powershell
   cd web\frontend
   npm install
   ```

The tables are created automatically when the backend starts.

## Run it (two terminals)

Backend:
```powershell
cd "D:\detection demo\HazardDemo\web\backend"
.\mvnw.cmd spring-boot:run
```

Frontend:
```powershell
cd "D:\detection demo\HazardDemo\web\frontend"
npm run dev
```

Open http://localhost:5173 and click **Import sessions**.
**Import and ML-grade missing** also runs the Python grader (`ml_pipeline`) for sessions with no `ml_grade.json`.

## Instructor grading

**Grading** (top right) lists submitted sessions. Type your instructor ID once (the browser remembers it),
open a session and give each station a grade from 1 (lowest) to 4 (highest), with optional notes.

- The rule verdicts, rule grade and ML grade are hidden on this page on purpose, so the grades are the
  instructor's own judgement. If instructors copied the rule, the model would only learn the rule back.
- Each instructor has one grade per station; saving again changes it. Several instructors may grade the
  same station: the pipeline averages them.
- Grades are kept when sessions are imported again.
- **Download labels.csv** exports every grade with the same columns as `labels-template`, ready for:
  ```powershell
  cd "D:\detection demo\HazardDemo\ml_pipeline"
  .venv\Scripts\python -m sitesense_ml train --sessions ..\Saved\HazardDemo\Sessions --labels C:\path\to\labels.csv --out out\model
  ```
  Rows without a ParticipantId are left out of training, so start sessions with `-Participant=`.

## Model results

**Model** (top right) shows how well the ML model agrees with instructors, measured with QWK (1 perfect, 0 chance):

- From the last training run (`ml_pipeline/out/model/cv_report.json`): cross-validated QWK grouped by participant,
  the rule baseline it has to beat, the confusion matrix, QWK per fold, and which feature groups and features the
  model uses. If `out/model_norules` exists (trained with `--no-rule-features`), its QWK is shown for comparison.
- Live from MySQL: ML grade vs instructors, rule vs instructors, and instructor vs instructor, on the stations
  graded on the Grading page.

Retrain after grading to update the first part. The page warns while the model is trained on synthetic data.

## API

| Method | Path | What |
|---|---|---|
| GET | `/api/sessions?participant=&room=&submitted=` | Session list, newest first |
| GET | `/api/sessions/{id}` | One session: grades, stations, flags |
| POST | `/api/import?gradeMissing=false` | Read the session exports into MySQL (safe to repeat) |
| POST | `/api/sessions/{id}/ml-grade` | Run the ML grader for one session now |
| GET | `/api/filters` | Participants and rooms, for the filters |
| GET | `/api/status` | Session count and whether ML grading is available |
| GET | `/api/grading/sessions?instructor=` | Submitted sessions with grading progress (no verdicts) |
| GET | `/api/grading/sessions/{id}?instructor=` | One session for grading (no verdicts), with your grades |
| PUT | `/api/grading/sessions/{id}/stations/{station}` | Save a grade: `{"instructorId", "grade": 1-4, "notes"}` |
| DELETE | `/api/grading/sessions/{id}/stations/{station}?instructor=` | Remove your grade |
| GET | `/api/grading/stats` | Grade, instructor and fully graded session counts |
| GET | `/api/grading/labels.csv` | All grades as labels.csv |
| GET | `/api/model` | Training results (and ablation) plus live agreement |

## Notes

- `.mvn/jvm.config` makes Maven trust the Windows certificate store. Needed on this PC because Avast scans HTTPS.
- While the model is trained on synthetic data, ML grades carry a "demo model" tag and mean nothing yet.
