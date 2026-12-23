"""Writes labels.csv for instructors to fill in: one row per station per session, grade left empty.

Run it again after more sessions are recorded: rows already in the file (and any grades in them) are kept,
and only new (SessionId, StationId) pairs are added at the end.

The game's own rule verdict is deliberately not shown, so instructors grade what they saw rather than
copying the rule (which would make the model learn the rule back).
"""

from __future__ import annotations

from pathlib import Path

import pandas as pd

from .load import Session

COLUMNS = ["SessionId", "StationId", "ParticipantId", "RoomId", "StartedUtc", "Submitted", "Practice",
           "InstructorId", "InstructorGrade", "Notes"]


def template_rows(sessions: list[Session], skip_participants: set[str]) -> pd.DataFrame:
    rows = []
    for session in sessions:
        meta = session.meta
        participant = meta.get("ParticipantId") or ""
        if participant in skip_participants:
            continue
        for station in meta.get("Stations", []):
            rows.append({
                "SessionId": meta["SessionId"],
                "StationId": station.get("StationId", ""),
                "ParticipantId": participant,
                "RoomId": meta.get("RoomId") or "",
                "StartedUtc": meta.get("StartedUtc", ""),
                "Submitted": "yes" if meta.get("bSubmitted") else "no",
                "Practice": "yes" if meta.get("bPracticeMode") else "no",
                "InstructorId": "",
                "InstructorGrade": "",
                "Notes": "",
            })
    return pd.DataFrame(rows, columns=COLUMNS)


def write_template(sessions: list[Session], out: Path, skip_participants: set[str]) -> tuple[int, int]:
    """Writes or extends out. Returns (rows added, rows kept from an existing file)."""
    new = template_rows(sessions, skip_participants)
    kept = 0
    if out.exists():
        existing = pd.read_csv(out, dtype=str, keep_default_na=False, encoding="utf-8-sig")
        kept = len(existing)
        have = set(zip(existing.get("SessionId", []), existing.get("StationId", [])))
        new = new[[(s, st) not in have for s, st in zip(new["SessionId"], new["StationId"])]]
        new = pd.concat([existing, new], ignore_index=True)
        added = len(new) - kept
    else:
        added = len(new)

    out.parent.mkdir(parents=True, exist_ok=True)
    # utf-8-sig so Excel opens it cleanly; load_labels reads it the same way.
    new.to_csv(out, index=False, encoding="utf-8-sig")
    return added, kept
