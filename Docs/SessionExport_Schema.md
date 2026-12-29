# Session export schema (SchemaVersion 1)

Written by `USessionExportComponent` (`Source/HazardDemo/SessionExportComponent.*`) for offline analysis.
The older `Log_*.csv` and `Evaluation_*.txt` files are still written; they are for people, these are for code.

## Layout

```
Saved/HazardDemo/Sessions/<SessionId>/
    session.json   metadata, settings, station truth, episodes, flags, evaluation
    samples.csv    one row per raw observation sample (FObsSample), every station, ~10 Hz
    events.csv     the event log (same lines as Log_*.csv)
```

- `SessionId` is `<UTC start yyyymmddThhmmssZ>_<8 hex>`, e.g. `20261217T101502Z_3fa9c1d2`. It is unique and sorts by time.
- `session.json` is written last. **A folder without it is an incomplete export; skip it.**
- A session is exported on **submit**, on **reset** (F5, shuffle; before anything is cleared) and on **end of play** (quit or stop PIE). Each export overwrites the same folder, so the last one has the most data. `ExportReason` says which one it was.
- Sessions with no samples and no flags are not exported, except by `hd.Export`.

## Setting participant and room

Use any of these. The command line wins over the Details panel.

| Way | Example |
|---|---|
| Command line (packaged build) | `HazardDemo.exe -Participant=P012 -Room=Helmet` |
| Console during play | `hd.Participant P012`, `hd.Room Helmet` |
| Details panel | Add a **Session Export** component to the pawn Blueprint and set its defaults |

The presenter adds the component at run time if the pawn has none. `hd.Export` writes the current session now.

## Times

- `Time` is world time in seconds since the level loaded. It keeps running across session resets.
- `SessionTime` = `Time` − `WorldTimeStart`, so it starts at about 0 in each session. A few setup events at a reset can be slightly negative.
- `StartedUtc` and `ExportedUtc` are wall-clock times (ISO 8601, UTC).

## samples.csv

One row per station per sampling round. Booleans are `0` or `1`. Field names match `FObsSample` in `HazardDemoTypes.h`.

| Column | Unit | Meaning |
|---|---|---|
| SessionId | | Join key |
| Time, SessionTime | s | See *Times* |
| StationId | | e.g. `A` |
| DistanceCm | cm | Camera to the closest point on the evidence box |
| RangeLimitCm | cm | Range limit in force for this station when sampled |
| RangeOverrideCm | cm | Station's own limit; 0 = global setting |
| IntervalSec | s | Time this sample stands for (capped at 2× nominal). Sum these for durations |
| bFirstAfterPause | | First sample after a pause (menus, reset); episodes break here |
| ThetaDeg | ° | Angle between camera forward and box centre |
| AlphaDeg | ° | Apparent size, 2·atan(r/d) |
| VisibleShare | 0–1 | Share of sample points with clear line of sight |
| TurnRateDegPerSec | °/s | Peak camera turn rate since the previous sample |
| bTabletUp | | Inspection tablet raised |
| ScreenCentreX/Y | 0–1 | Box centre in the viewport; −1 when behind the camera |
| ScreenRectMin/MaxX/Y | 0–1 | Bounds of the projected box corners |
| bInRange … bSteady | | The six checks under the settings in force when sampled |
| bAttended | | All six passed |

The raw measures are stored, so every check can be recomputed under other thresholds. Only the sample rate cannot change after the fact.

## events.csv

`SessionId, Time, SessionTime, Category, Message`. `Category` is one of SESSION, SETTINGS, CHECK, OBS, TABLET, FLAG, EVAL or PATTERN. `Message` is free text, always quoted. Prefer `session.json` for anything structured. Use events for timing (e.g. TABLET "Hold started") and as an audit trail.

## session.json

Keys are the C++ field names. Enums are their names, e.g. `"Hazardous"`, `"FallingObject"`, `"VerifiedHit"`. Vectors are `{"X":…, "Y":…, "Z":…}`.

| Key | Type | Notes |
|---|---|---|
| SchemaVersion | int | Check this first |
| SessionId, SessionIndex, PresenterSessionNumber | | Index counts sessions since play began; the presenter number matches "Session N started" in the log |
| ParticipantId, RoomId | string | Empty if not set |
| Map, EngineVersion, BuildConfiguration, bEditor | | Provenance |
| StartedUtc, ExportedUtc, ExportReason | string | `submit`, `reset`, `end_play` or `manual` |
| WorldTimeStart, WorldTimeEnd | s | Session span in world time |
| RuleVersion | string | Scoring rules (`R1`) |
| bPracticeMode | bool | Verdicts were shown during play |
| SettingsLabel | string | e.g. `Demo defaults` |
| SettingsFinal | FDetectionSettings | Settings at export |
| SettingsHistory | [{Time, Settings}] | First entry is the session start; each later entry is in force from its Time. Slider drags are folded into one entry |
| Stations | [station] | See below. **Truth as at session start**, so a shuffle cannot change it |
| Flags | [FFlagRecord] | Every capture, including deleted ones (`bDeleted`). Photos are not exported |
| FlagsUsed | int | Against `FlagBudget` |
| bSubmitted | bool | Whether the student submitted the report |
| Evaluation | FEvaluationResult | The submitted result if `bSubmitted`; otherwise judged at export time under `SettingsFinal` |
| Counts | {Samples, Events, Flags, Stations} | For integrity checks against the CSVs |
| Files | {Samples, Events} | Companion file names |

**Station object:** `StationId`, `Variant`, `TrueType`, `TrueConsequence`, `MaxDistanceOverrideCm`, `BoundingRadiusCm`, `BoxCentre`, `BoxExtent`, `BoxRotation`, plus:
- `ObsState` (`FStationObsState`): attended time, episode, return and glance counts, first episode, longest episode, largest α, smallest θ, observed and when. It is absent if the station was never sampled.
- `Episodes` (`[FEpisode]`): every run, with `bCounted` false for glances.

**Flag object (`FFlagRecord`):** `Number`, `Time`, `HoldStartTime`, `CameraLocation`, `CameraRotation`, `FieldOfView`, `ZoomFactor`, `Framing` (one `FFramingTerms` per station: `InFrame`, `Visible`, `AreaShare`, `SizeTerm`, `Centring`, `Score`, `bCandidate`, `EvidenceSec`), `TargetStation`, `bAmbiguous`, `bClassified`, `ChosenType`, `ChosenConsequence`, `bDeleted`, `DeletedTime`.

**Evaluation (`FEvaluationResult`):**
- `Flags[]` (`FFlagResult`): `Outcome`, `EvidenceSec`, `bSupported`, `bTypeCorrect`, `Reasons[]` and more.
- `Stations[]` (`FStationResult`)
- `HitRate`, `FalseAlarmRate`, `DPrime`, `Criterion`, `SearchCoverage`, `ClassificationAccuracy`, `Grade`, `MaxGrade`
- `Pattern` (guessing check)

## Loading in Python

```python
import json
from pathlib import Path
import pandas as pd

root = Path("Saved/HazardDemo/Sessions")
sessions, samples = [], []
for folder in sorted(root.iterdir()):
    meta_path = folder / "session.json"
    if not meta_path.exists():
        continue                      # incomplete export
    meta = json.loads(meta_path.read_text(encoding="utf-8"))
    assert meta["SchemaVersion"] == 1
    sessions.append(meta)
    samples.append(pd.read_csv(folder / "samples.csv"))

samples = pd.concat(samples, ignore_index=True)
stations = pd.json_normalize(sessions, record_path="Stations",
                             meta=["SessionId", "ParticipantId", "RoomId", "bSubmitted"])
flags = pd.json_normalize(sessions, record_path="Flags", meta=["SessionId", "ParticipantId"])
```

## Caveats for modelling

- `Evaluation` comes from the fixed rule set. Training a model to predict it only relearns the rules. Use an independent label, and keep `RuleVersion` and `SettingsHistory` as context.
- Split train and test by `ParticipantId`, not by row or session.
- Thresholds can change mid-session (presenter tools). Filter to `SettingsLabel == "Demo defaults"`, or recompute the checks from the raw columns.
