"""Reading session exports and instructor labels.

A session export is a folder Saved/HazardDemo/Sessions/<SessionId>/ holding session.json, samples.csv and events.csv.
A folder without session.json is an incomplete export and is skipped.
"""

from __future__ import annotations

import json
import logging
from dataclasses import dataclass
from pathlib import Path

import pandas as pd

from . import GRADES, SUPPORTED_SCHEMA_VERSIONS

log = logging.getLogger(__name__)

SAMPLE_BOOL_COLUMNS = [
    "bFirstAfterPause", "bTabletUp", "bInRange", "bOnScreen", "bCentred",
    "bBigEnough", "bVisible", "bSteady", "bAttended",
]


@dataclass
class Session:
    meta: dict
    samples: pd.DataFrame

    @property
    def session_id(self) -> str:
        return self.meta["SessionId"]

    @property
    def participant_id(self) -> str:
        return self.meta.get("ParticipantId") or ""


def load_session(folder: Path) -> Session | None:
    """Loads one export folder; returns None (with a warning) if it is incomplete or unsupported."""
    meta_path = folder / "session.json"
    if not meta_path.exists():
        log.warning("skip %s: no session.json (incomplete export)", folder.name)
        return None

    meta = json.loads(meta_path.read_text(encoding="utf-8"))
    version = meta.get("SchemaVersion")
    if version not in SUPPORTED_SCHEMA_VERSIONS:
        log.warning("skip %s: SchemaVersion %s not supported", folder.name, version)
        return None

    samples_name = meta.get("Files", {}).get("Samples", "samples.csv")
    samples_path = folder / samples_name
    if samples_path.exists():
        samples = pd.read_csv(samples_path, dtype={"SessionId": str, "StationId": str})
    else:
        log.warning("%s: %s missing; sample features will be empty", folder.name, samples_name)
        samples = pd.DataFrame(columns=["SessionId", "Time", "SessionTime", "StationId", "IntervalSec"])

    for column in SAMPLE_BOOL_COLUMNS:
        if column in samples:
            samples[column] = samples[column].astype(bool)

    expected = meta.get("Counts", {}).get("Samples")
    if expected is not None and expected != len(samples):
        log.warning("%s: session.json counts %d samples, samples.csv has %d", folder.name, expected, len(samples))

    return Session(meta=meta, samples=samples)


def load_sessions(root: Path) -> list[Session]:
    """Loads every export folder directly under root, sorted by SessionId (which sorts by start time)."""
    root = Path(root)
    if not root.is_dir():
        raise FileNotFoundError(f"sessions folder not found: {root}")
    sessions = [s for s in (load_session(f) for f in sorted(root.iterdir()) if f.is_dir()) if s is not None]
    log.info("loaded %d sessions from %s", len(sessions), root)
    return sessions


def load_labels(path: Path) -> pd.DataFrame:
    """Reads instructor grades.

    Required columns: SessionId, InstructorGrade (1-4).
    Optional: StationId. Leave it empty to give one grade to every station of that session.
    Optional: InstructorId, Notes (kept, not used for training).
    If a (SessionId, StationId) pair is graded more than once (several instructors), the grades are averaged and rounded.
    """
    # utf-8-sig: Excel's "CSV UTF-8" adds a byte-order mark that would otherwise end up in the first column name.
    labels = pd.read_csv(path, dtype={"SessionId": str, "StationId": str, "InstructorId": str}, encoding="utf-8-sig")
    missing = {"SessionId", "InstructorGrade"} - set(labels.columns)
    if missing:
        raise ValueError(f"{path}: missing column(s) {sorted(missing)}")
    if "StationId" not in labels:
        labels["StationId"] = pd.NA

    labels = labels.dropna(subset=["InstructorGrade"])
    bad = ~labels["InstructorGrade"].isin(GRADES)
    if bad.any():
        raise ValueError(f"{path}: grades must be one of {GRADES}; bad rows:\n{labels[bad]}")

    labels["StationId"] = labels["StationId"].replace("", pd.NA)
    return labels[["SessionId", "StationId", "InstructorGrade"]].reset_index(drop=True)


def attach_labels(features: pd.DataFrame, labels: pd.DataFrame) -> pd.DataFrame:
    """Joins grades onto the feature rows. Station-specific grades win over session-wide ones."""
    per_station = (labels.dropna(subset=["StationId"])
                   .groupby(["SessionId", "StationId"], as_index=False)["InstructorGrade"].mean())
    per_session = (labels[labels["StationId"].isna()]
                   .groupby("SessionId", as_index=False)["InstructorGrade"].mean()
                   .rename(columns={"InstructorGrade": "_SessionGrade"}))

    out = features.merge(per_station, on=["SessionId", "StationId"], how="left")
    out = out.merge(per_session, on="SessionId", how="left")
    out["InstructorGrade"] = out["InstructorGrade"].fillna(out["_SessionGrade"])
    out = out.drop(columns="_SessionGrade")
    # Averages of several instructors are rounded half up to the nearest whole grade.
    out["InstructorGrade"] = (out["InstructorGrade"] + 0.5).apply(lambda g: pd.NA if pd.isna(g) else int(g)).astype("Int64")
    return out
