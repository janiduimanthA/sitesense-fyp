# SiteSense hazard demo: what's new and how to use it

This guide is for the team. It explains what was added to the hazard detection demo and how to run each part on your own PC.

## What's new, in short

| Part | What it does | Where |
|---|---|---|
| **Session export** | The game saves every session to files (what the player looked at, the flags filed, the result) | `Source/HazardDemo/SessionExportComponent.*` |
| **ML pipeline** | Python code that learns to predict the instructor's grade (1–4) from those files | `ml_pipeline/` |
| **ML grade in the game** | After the player submits, the result panel also shows the ML grade | `Source/HazardDemo/MLGraderComponent.*` |
| **Website** | React + Spring Boot + MySQL: view sessions, let instructors grade them, check how good the model is | `web/` |
| **Browser play** | The website's Play page starts the game on this PC and streams it into the browser (Pixel Streaming) | `web/backend/.../PlayService.java`, `web/frontend/src/pages/PlayPage.jsx` |
| **Smaller fixes** | Presenter keys are ignored while the level is loading (stops an extra reset at start); console commands to script a whole session without the mouse | `PresenterComponent.cpp`, `HazardDemoDevCommands.cpp` |

How the parts fit together:

```
 Player plays the game (UE 5.8)
        |
        v  on submit / reset
 Saved/HazardDemo/Sessions/<SessionId>/      session.json, samples.csv, events.csv
        |                         \
        |                          \  game runs Python -> ml_grade.json -> ML grade in the result panel
        v
 Website: Import sessions  ->  MySQL  ->  Sessions page, Grading page, Model page
                                              |
                          instructors grade   |   Download labels.csv
                                              v
                     python -m sitesense_ml train   ->  new model (out/model)
```

---

## 1. Get the code

The repository is `https://github.com/janiduimanthA/sitesense-fyp` (private: ask Janidu for access).

```powershell
git lfs install
git clone https://github.com/janiduimanthA/sitesense-fyp.git
cd sitesense-fyp
```

Git LFS is required: the `.uasset` and `.umap` files are stored in LFS.

**Branches.** The new work is in three pull requests, not in `main` yet:

| Pull request | Branch | Contains |
|---|---|---|
| #1 | `session-export-ml-pipeline` | Session export, ML pipeline, ML grade in the game, dev commands |
| #2 | `web-dashboard` | Everything in #1, plus the website |
| #3 | `browser-play` | Everything in #2, plus browser play, sessions sent straight to the website, the click-to-toggle tablet, login with student and instructor roles, and this guide |

To try everything now: `git switch browser-play`. Merge #1 first, then #2, then #3.

---

## 2. Tools you need

| Tool | Version used | For |
|---|---|---|
| Unreal Engine | 5.8 | The game |
| Visual Studio with C++ (Game development with C++) | 2022 or newer | Building the game's C++ |
| Python | 3.13 | ML pipeline |
| Java (JDK) | 21 or newer | Website backend. Maven is **not** needed: the project has its own `mvnw.cmd` |
| Node.js | 20 or newer | Website frontend |
| MySQL Server + Workbench | 8.0 | Website database |

---

## 3. Build and run the game

### Build (once, and after pulling C++ changes)

Close the Unreal Editor first (the build fails while it is open). In a terminal at the repository root:

```powershell
& "C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\Build.bat" HazardDemoEditor Win64 Development "-Project=$PWD\HazardDemo.uproject" -WaitMutex
```

Or open `HazardDemo.uproject` and click **Yes** when it asks to rebuild modules.

### Run a session as a student

From the repository root, in **cmd**:

```
"C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "%CD%\HazardDemo.uproject" -game -windowed -ResX=1600 -ResY=900 -Participant=P01 -Room=Helmet
```

- `-Participant=` is the student's ID (P01, P02, ...). **Always set it.** Sessions without one are not used for training.
- `-Room=` is the room name, saved with the session.
- `-Backend=http://127.0.0.1:8080` (optional) sends the session to the website when the student submits, so you don't have to click **Import sessions**. The backend must be running.
- You can also just press Play in the editor. The session is still saved, but without a participant ID.

### Controls

**Player:**

| Action | How |
|---|---|
| Move / look | W A S D / mouse |
| Raise the inspection tablet | **Click right mouse** (click again to put it down) |
| Take a photo (flag a hazard) | With the tablet up, **hold left mouse for about half a second** with the station in the middle of the screen |
| Zoom the tablet (2x / 4x) | Mouse wheel while the tablet is up |
| Choose the hazard type and consequence | In the menu that opens after the photo |

**Presenter (instructor) keys:**

| Key | Does |
|---|---|
| Enter | Submit the report: shows the result panel and saves the session |
| F1 / F2 | Student view / observer view |
| F3 | Practice mode |
| F5 | Reset the session (the old one is saved first) |
| F6 | Shuffle which station is hazardous |
| Tab | Settings panel |
| Left Alt (hold, observer view) | The mouse turns the player instead of the camera; the wheel zooms the camera |

**How to get a good grade:** walk close (within 10 m), look at the station steadily for at least a second, keep it near the centre and big enough on screen, then take the photo. Flag only the hazardous station; flagging the safe one counts as a false alarm.

---

## 4. What gets saved

Every session is written to `Saved/HazardDemo/Sessions/<SessionId>/` (e.g. `20261223T153017Z_edec2df9`):

| File | Contents |
|---|---|
| `session.json` | Settings, stations (true hazard), flags with the player's choices, the rule result. Written last, so a folder without it is incomplete |
| `samples.csv` | 10 times per second: where the player is looking, distance, angle, whether each station is "attended" |
| `events.csv` | Timeline: tablet up/down, photos, flags, submit, reset |
| `ml_grade.json` | The ML grade, if the model ran (after a submit) |

The full format is in [`Docs/SessionExport_Schema.md`](Docs/SessionExport_Schema.md).

These files identify participants. **Do not commit them or share them publicly.** `Saved/` is already ignored by git.

---

## 5. The ML pipeline (`ml_pipeline/`)

It turns each station of each session into one row of numbers (how long the player looked, how steady, how close, what they flagged, the rule result...) and trains a LightGBM model to predict the instructor's grade 1–4. Results are scored with **QWK** (quadratic weighted kappa): 1 = perfect agreement with the instructor, 0 = no better than chance.

### Set up (once)

```powershell
cd ml_pipeline
py -3.13 -m venv .venv
.venv\Scripts\python -m pip install -r requirements.txt
.venv\Scripts\python -m pytest
```

### Make the demo model (once)

There is no real graded data yet, so the first model is trained on **synthetic** (made-up) sessions. It only proves the pipeline works; its grades mean nothing.

```powershell
.venv\Scripts\python -m sitesense_ml synth --out synthetic_data --participants 30
.venv\Scripts\python -m sitesense_ml train --sessions synthetic_data\Sessions --labels synthetic_data\labels.csv --out out\model
```

The game and the website mark grades from this model as **DEMO MODEL** / **demo model**.

### Main commands

```powershell
# Grade one session (writes ml_grade.json into the session folder)
.venv\Scripts\python -m sitesense_ml predict-session --session ..\Saved\HazardDemo\Sessions\<SessionId>

# Grade every session into one table
.venv\Scripts\python -m sitesense_ml predict --sessions ..\Saved\HazardDemo\Sessions --out out\predictions.csv

# Train on real instructor grades (labels.csv from the website's Grading page)
.venv\Scripts\python -m sitesense_ml train --sessions ..\Saved\HazardDemo\Sessions --labels labels.csv --out out\model

# The same without the rule features, to see whether the model adds anything beyond the rules
.venv\Scripts\python -m sitesense_ml train --sessions ..\Saved\HazardDemo\Sessions --labels labels.csv --out out\model_norules --no-rule-features
```

In **cmd** (not PowerShell), go to the folder with `cd /d "...\ml_pipeline"` first, and run each command on its own line.

More detail: [`ml_pipeline/README.md`](ml_pipeline/README.md).

---

## 6. ML grade in the game

When the player presses **Enter** (submit), the game runs `predict-session` in the background. About 3 seconds later the result panel gets an extra line:

```
ML grade (model)  4 of 4   (expected 4.0; A 4, B 4)   DEMO MODEL: trained on synthetic data
```

It needs `ml_pipeline\.venv` and a model in `ml_pipeline\out\model` (section 5). Without them the line says **unavailable** and the game works as before.

With `-Backend=` (section 3) or on the website's Play page, the backend works out the grade instead. If it can't be reached, the game uses the local Python.

---

## 7. The website (`web/`)

Runs on your own PC only (`localhost`), because it shows participant data.

### Set up (once)

1. **Database.** In MySQL Workbench, run (choose your own password):
    ```sql
    CREATE DATABASE IF NOT EXISTS fyp;
    CREATE USER IF NOT EXISTS 'sitesense'@'localhost' IDENTIFIED BY 'your-password';
    GRANT ALL PRIVILEGES ON fyp.* TO 'sitesense'@'localhost';
    FLUSH PRIVILEGES;
    ```
    The tables are created automatically when the backend starts.

2. **Password.** Save it in an environment variable, then **close and reopen** your terminal and VS Code:
    ```
    setx SITESENSE_DB_PASSWORD "your-password"
    ```
    The password is never written in the code.

3. **Frontend packages:**
    ```
    cd /d "<repo>\web\frontend"
    npm install
    ```

### Run it (two terminals, keep both open)

Terminal 1, backend (wait for `Started BackendApplication`):
```
cd /d "<repo>\web\backend"
mvnw.cmd spring-boot:run
```

Terminal 2, frontend:
```
cd /d "<repo>\web\frontend"
npm run dev
```

Open **http://localhost:5173**.

> **Don't use VS Code's ▷ Run button on `BackendApplication.java`.** It runs the file without Maven and fails with `SpringApplication cannot be resolved`. Use `mvnw.cmd spring-boot:run`, or open the `web\backend` folder itself in VS Code with the Extension Pack for Java installed.

### Log in

The first time, the website asks you to **create the first instructor account** (choose your own username, e.g. `INS01`, and password). After that, instructors add the others on the **Accounts** page.

| Role | Sees |
|---|---|
| **Student** | Only the Play page. The username is the participant ID (e.g. `P01`), so sessions are saved under it automatically |
| **Instructor** | All pages |

After pulling this version, restart the backend so it gets the login part.

### The pages

| Page | What you do there |
|---|---|
| **Sessions** | Click **Import sessions** to read new game sessions into MySQL (safe to click again). See each session's rule grade and ML grade. Open one to see every station, the flags and the ML grade probabilities. **Import and ML-grade missing** also runs the model on sessions without an ML grade |
| **Grading** | For instructors. Open a session, give each station a grade 1–4 and save. Grades are saved under your username. The rule result and ML grade are **hidden here on purpose**, so instructors grade on their own judgement and the model doesn't just learn the rules back. **Download labels.csv** gives all grades in the format `train` needs |
| **Play** | Play the game inside the browser: press **Start the game**, wait about a minute, click the picture. After the student submits (Enter), press **Finish and save**. Instructors type a participant ID first and get a link to the new session. Needs a one-time setup: `powershell -ExecutionPolicy Bypass -File web\setup-pixelstreaming.ps1`. It lags on this PC (no NVIDIA card), so use the normal game window for real data |
| **Accounts** | Create and delete student and instructor logins, set a new password |
| **Model** | How good the model is: QWK from the last training, the rule baseline it has to beat, the comparison without rule features, which kinds of data it relies on. The bottom part compares ML vs instructors, rule vs instructors and instructor vs instructor, using the grades saved on the Grading page |

Setup details and the REST API list: [`web/README.md`](web/README.md).

---

## 8. Collecting real data (the plan)

1. **Agree on a grading rubric** with the instructors: what a 1, 2, 3 and 4 mean for one station. Nobody has written one yet.
2. **Run sessions with participant IDs**: `-Participant=P01`, `P02`, ... (section 3), or give each student a login with that ID. Aim for many participants; the model is tested on participants it has never seen.
3. **Import** them on the website's Sessions page (not needed for sessions started with `-Backend=` or from the Play page).
4. **Instructors grade** on the Grading page. Have two instructors grade some of the same sessions: the Model page then shows how much they agree. The model can't be expected to beat that.
5. **Download labels.csv** and **train** (section 5).
6. Check the **Model** page. The model is only useful if its QWK is clearly above the rule baseline.

---

## 9. Testing without the mouse (for developers)

Console commands (press `` ` `` in the game, not in shipping builds):

| Command | Does |
|---|---|
| `Hazard.MoveTo A 3` | Teleport 3 m in front of station A and look at it |
| `Hazard.Aim A` | Look at station A |
| `Hazard.Tablet raise` / `lower` / `zoom 1` / `hold` / `release` | Control the tablet (`hold` then `release` takes the photo) |
| `Hazard.Tablet classify 0 0` | Choose hazard type 0 and consequence 0 (see below) |
| `Hazard.Tablet submit` | Submit |
| `Hazard.After 2 <command>` | Run a command after 2 seconds |
| `Hazard.Readout` | Print what the observation system sees right now |

Type numbers: 0 Falling object, 1 Flying particles, 2 Sparks/hot metal, 3 Dust, 4 Noise, 5 Low headroom.
Consequence numbers: 0 Head strike, 1 Eye injury, 2 Hearing damage, 3 Lung disease, 4 Burn.

Use `-Participant=AUTOTEST` for scripted runs: the website's grading list hides those sessions and `labels-template` skips them, so they don't end up in training.

---

## 10. Known issues and what's next

- **Station A's hazard type is wrong.** The miter saw shows sparks, but Station A is set to *Falling object / Head strike*, so choosing *Sparks / Eye injury* there is marked "misclassified". Fix in the editor: select Station A → **HazardEvidence** component → set **True Type** = Sparks or hot metal and **True Consequence** = Eye injury (or Burn), then save the level.
- **The ML model is a demo** until it is trained on real instructor grades (section 8).
- **Moving into the main SiteSense project** as a plugin is planned, not started.
- The website has no automated tests for its pages yet (the QWK calculation and the Python pipeline do have tests).
