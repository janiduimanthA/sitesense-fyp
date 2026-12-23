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

## API

| Method | Path | What |
|---|---|---|
| GET | `/api/sessions?participant=&room=&submitted=` | Session list, newest first |
| GET | `/api/sessions/{id}` | One session: grades, stations, flags |
| POST | `/api/import?gradeMissing=false` | Read the session exports into MySQL (safe to repeat) |
| POST | `/api/sessions/{id}/ml-grade` | Run the ML grader for one session now |
| GET | `/api/filters` | Participants and rooms, for the filters |
| GET | `/api/status` | Session count and whether ML grading is available |

## Notes

- `.mvn/jvm.config` makes Maven trust the Windows certificate store. Needed on this PC because Avast scans HTTPS.
- While the model is trained on synthetic data, ML grades carry a "demo model" tag and mean nothing yet.
