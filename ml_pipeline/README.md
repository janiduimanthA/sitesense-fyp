# SiteSense ML grader

This pipeline reads hazard-detection session exports and builds one feature row per station per session. It then trains a LightGBM classifier to predict instructor grades from 1 to 4. Cross-validation is grouped by participant and scored with quadratic weighted kappa (QWK).

The input format is set out in [`../Docs/SessionExport_Schema.md`](../Docs/SessionExport_Schema.md). The game writes these files from `USessionExportComponent` to `Saved/HazardDemo/Sessions/`.

## Setup

```powershell
cd ml_pipeline
py -3.13 -m venv .venv
.venv\Scripts\python -m pip install -r requirements.txt
.venv\Scripts\python -m pytest
```

## Labels

Make the sheet from the exported sessions, then instructors fill in `InstructorGrade` (and `InstructorId`):

```
.venv\Scripts\python -m sitesense_ml labels-template --sessions ..\Saved\HazardDemo\Sessions --out labels.csv
```

- One row per station per session. Rows left without a grade are ignored by `train`.
- Run it again after more sessions: existing rows and grades are kept; only new sessions are added.
- Sessions from participant `AUTOTEST` (scripted test runs) are left out. Add more with `--skip-participant ID`.
- The game's own rule verdict is not shown on purpose, so instructors grade what they saw instead of copying it.
- It opens in Excel. Save it as **CSV UTF-8** (or plain CSV); both load.

Columns:

| Column | Required | Notes |
|---|---|---|
| SessionId | yes | The export folder name |
| StationId | no | e.g. `A`. Leave it empty to give one grade to every station in the session |
| InstructorGrade | yes | 1, 2, 3 or 4 |
| InstructorId, Notes | no | Kept for your records; not used in training |

- A station-specific grade takes priority over a session-wide one.
- If several instructors grade the same station, their grades are averaged and rounded half up.
- Rows without a grade or a `ParticipantId` are left out of training.

## Commands

```powershell
# Feature table only (inspect it in pandas or Excel)
.venv\Scripts\python -m sitesense_ml features --sessions ..\Saved\HazardDemo\Sessions --out out\features.csv

# Cross-validate, then train and save the final model
.venv\Scripts\python -m sitesense_ml train --sessions ..\Saved\HazardDemo\Sessions --labels labels.csv --out out\model

# The same without the rule-based features (ablation: does the model add anything beyond the rules?)
.venv\Scripts\python -m sitesense_ml train --sessions ..\Saved\HazardDemo\Sessions --labels labels.csv --out out\model_norules --no-rule-features

# Grade new sessions
.venv\Scripts\python -m sitesense_ml predict --sessions <folder> --model-dir out\model --out out\predictions.csv

# SYNTHETIC data, for testing the pipeline only
.venv\Scripts\python -m sitesense_ml synth --out synthetic_data --participants 40
```

`train` writes the following to `--out`:

| File | Contents |
|---|---|
| `cv_report.json` | Out-of-fold (OOF) and per-fold QWK, confusion matrix, baselines, parameters and feature list |
| `oof_predictions.csv` | The probability of each grade for every row, predicted while that row's participant was held out |
| `feature_importance.csv` | Mean gain across folds |
| `features_labelled.csv` | The exact table that was trained on |
| `model.txt`, `model_meta.json` | The final model, trained on all rows, plus what `predict` needs (features, categories, classes) |

## How it works

**Rows.** One row per (session, station). A station's grade depends on the station: flagging the hazard and leaving the safe twin alone are different skills.

**Features**, by column prefix (see `sitesense_ml/features.py`):

| Prefix | Source | Examples |
|---|---|---|
| `ctx_` | session.json | Room, hazardous or safe, practice mode, submitted, default settings |
| `obs_` | samples.csv, weighted by `IntervalSec` | Time passing each of the 6 checks, attended share, minimum distance, turn-rate median and p90, time to first attended, times it came on screen |
| `ep_` | Station `ObsState` and `Episodes` | Attended seconds, episode count, returns, glance share, observed and when |
| `flag_` | Flags aimed at the station | Count, evidence before the first flag, framing, flag before observed, type and consequence correct |
| `sess_` | All flags | Total, deleted, unframed, budget used, regularity of the gaps between flags |
| `rule_` | The built-in evaluation | Station outcome, flag outcomes, session grade, d′, pattern raised |

**Cross-validation.** `StratifiedGroupKFold` grouped by `ParticipantId`, so no participant appears in both training and validation. With fewer participants than folds, the number of folds drops to match. The report gives two QWK figures:

- `qwk_argmax`: the most likely grade.
- `qwk_expected`: the expected grade, rounded. It respects the order of the grades and is often higher.

Both are reported per fold (mean ± std) and pooled over all out-of-fold predictions.

**Baselines.** A constant grade always scores QWK 0. `rule_mapping_qwk` turns the built-in station outcome straight into a grade (`RULE_BASELINE` in `model.py`; edit it to match your rubric). This is the number to beat. If the model can't beat it, the rules already capture what instructors grade.

## Before trusting a result

- **The synthetic data is invented.** `synth` writes data with a made-up behaviour model and made-up grades, to test that the pipeline runs. Its QWK figures mean nothing about real trainees.
- **Defaults are tuned for small data**: shallow trees, `min_child_samples=10`, balanced class weights. Tune hyperparameters only inside the cross-validation (nested CV); never tune on the pooled OOF score you report.
- **Check that your instructors agree with each other.** Have two instructors grade a subset and compute QWK between them. The model can't be expected to agree with an instructor more than another instructor does.
- **Room enums are placeholders.** The engine's hazard types don't yet cover the hi-vis and fall rooms. `ctx_room` is a feature, so retrain once those hazard types exist.
- **Settings can change mid-session.** Sessions where the presenter changed thresholds have `ctx_default_settings = 0`. Consider leaving them out of training.
