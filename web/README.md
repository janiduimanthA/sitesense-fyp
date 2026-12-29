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

## Sessions sent by the game

Started with `-Backend=http://127.0.0.1:8080`, the game posts each session to the backend when the student submits,
when the session is reset and when the game is closed normally. The backend stores the files, runs the ML grader after
a submit, imports the session and answers with the ML grade, which the game shows in its result panel. No
**Import sessions** click is needed. The Play page passes this option itself.

The game still writes its files to `Saved/HazardDemo/Sessions`. If the backend can't be reached, the game grades with
the local Python as before, and **Import sessions** adds the session later. Without `-Backend=` nothing is sent.

## Browser play

**Play** lets a student play the game inside the website. The game runs on the PC that runs the backend, off-screen,
and streams its picture into the page with Unreal's Pixel Streaming 2 plugin (enabled in `HazardDemo.uproject`).
One game at a time.

One-time setup (downloads Epic's streaming server, about 1 MB, plus about 1300 npm packages, into `web/pixelstreaming`,
which git ignores):

```powershell
powershell -ExecutionPolicy Bypass -File "D:\detection demo\HazardDemo\web\setup-pixelstreaming.ps1"
```

The game must be built after pulling (see the main guide), and the Unreal Editor must not be open on this project.

How it works:

1. Type a participant ID (letters, digits, `-`, `_`) and press **Start the game**. The backend starts the streaming
   server (`node`, ports 8090 and 8888) if it isn't running, then the game with `-RenderOffScreen -StudentView`.
2. After about a minute the picture appears. Move the mouse over it to look around, and click menu buttons directly.
   Keys such as Tab, F1-F12 and Enter go to the game, not the browser.
3. When the student has submitted (Enter) and the ML grade is shown, press **Finish and save**. The game closes, the sessions are imported and
   the page links to the new session.

The streaming server keeps running until the backend stops. Settings are under `sitesense.play.*` in
`application.properties` (Unreal path, ports, 1280x720 at 30 fps, VP8). This PC has no NVIDIA/AMD video encoder, so
the video is encoded on the CPU: expect some lag. For real data collection, prefer the normal game window, since lag
can change where a student looks.

Other PCs on the same network can play too: open the site from this PC's IP address (start Vite with
`npm run dev -- --host`) and allow ports 5173 and 8090 through Windows Firewall.

## API

| Method | Path | What |
|---|---|---|
| GET | `/api/sessions?participant=&room=&submitted=` | Session list, newest first |
| GET | `/api/sessions/{id}` | One session: grades, stations, flags |
| POST | `/api/import?gradeMissing=false` | Read the session exports into MySQL (safe to repeat) |
| POST | `/api/sessions/{id}/ml-grade` | Run the ML grader for one session now |
| POST | `/api/sessions/upload` | From the game: `session`, `samples`, `events` files (multipart, needs the `X-SiteSense-Client` header). Answers with the ML grade |
| GET | `/api/filters` | Participants and rooms, for the filters |
| GET | `/api/status` | Session count and whether ML grading is available |
| GET | `/api/grading/sessions?instructor=` | Submitted sessions with grading progress (no verdicts) |
| GET | `/api/grading/sessions/{id}?instructor=` | One session for grading (no verdicts), with your grades |
| PUT | `/api/grading/sessions/{id}/stations/{station}` | Save a grade: `{"instructorId", "grade": 1-4, "notes"}` |
| DELETE | `/api/grading/sessions/{id}/stations/{station}?instructor=` | Remove your grade |
| GET | `/api/grading/stats` | Grade, instructor and fully graded session counts |
| GET | `/api/grading/labels.csv` | All grades as labels.csv |
| GET | `/api/model` | Training results (and ablation) plus live agreement |
| GET | `/api/play/status` | Browser play: `IDLE`, `STARTING` or `RUNNING`, and for whom |
| POST | `/api/play/start` | Start the game for `{"participantId", "roomId"}` (409 if one is running) |
| POST | `/api/play/stop` | Close the game and import sessions |

## Notes

- `.mvn/jvm.config` makes Maven trust the Windows certificate store. Needed on this PC because Avast scans HTTPS.
- While the model is trained on synthetic data, ML grades carry a "demo model" tag and mean nothing yet.
