"""SYNTHETIC session exports and instructor grades, in the SchemaVersion 1 layout.

For testing the pipeline only. The behaviour model and the grades are invented: nothing trained or scored on this
data says anything about real trainees. Every generated session has "Synthetic": true in session.json.

Each participant has a hidden skill. Skill drives how long and how steadily stations are looked at, whether the
hazard is flagged after it was observed, and whether the type is right. The instructor grade mixes skill, the
station outcome and steadiness, plus noise, so a model can learn something but not everything.
"""

from __future__ import annotations

import csv
import json
from pathlib import Path

import numpy as np

SAMPLE_RATE_HZ = 10.0
EPISODE_MIN = 0.3
ATTENDED_MIN = 1.0
ROOMS = ["Helmet", "HiVis", "Fall"]
ROOM_TRUTH = {
    "Helmet": ("FallingObject", "HeadStrike"),
    "HiVis": ("LowHeadroom", "HeadStrike"),  # placeholders until the enums gain vehicle / fall types
    "Fall": ("FallingObject", "HeadStrike"),
}
OTHER_TYPES = ["FlyingParticles", "SparksHotMetal", "Dust", "Noise"]

SETTINGS = {
    "SampleRateHz": 10.0, "MaxDistanceCm": 1000.0, "CentreConeDeg": 8.0, "MinSizeDeg": 8.0,
    "MinVisibleShare": 0.5, "MaxTurnRateDegPerSec": 30.0, "EpisodeMinSec": 0.3, "AttendedMinSec": 1.0,
    "CaptureHoldSec": 0.5, "CooldownSec": 2.0, "FlagBudget": 4, "FramingMin": 0.35, "TargetFrameShare": 0.05,
}

SAMPLE_COLUMNS = [
    "SessionId", "Time", "SessionTime", "StationId", "DistanceCm", "RangeLimitCm", "RangeOverrideCm", "IntervalSec",
    "bFirstAfterPause", "ThetaDeg", "AlphaDeg", "VisibleShare", "TurnRateDegPerSec", "bTabletUp",
    "ScreenCentreX", "ScreenCentreY", "ScreenRectMinX", "ScreenRectMinY", "ScreenRectMaxX", "ScreenRectMaxY",
    "bInRange", "bOnScreen", "bCentred", "bBigEnough", "bVisible", "bSteady", "bAttended",
]


def _json_default(value):
    """numpy scalars to plain Python, for json.dumps."""
    if isinstance(value, np.generic):
        return value.item()
    raise TypeError(f"not JSON serializable: {type(value).__name__}")


def _sigmoid(x):
    return 1.0 / (1.0 + np.exp(-x))


def _episodes(times: np.ndarray, attended: np.ndarray, dt: float, sid: str):
    episodes, start, length = [], None, 0.0
    for t, a in zip(times, attended):
        if a:
            if start is None:
                start, length = t - dt, 0.0
            length += dt
            last = t
        elif start is not None:
            episodes.append({"StationId": sid, "StartTime": start, "EndTime": last, "DurationSec": length,
                             "bCounted": length >= EPISODE_MIN - 1e-6, "bOpen": False})
            start = None
    if start is not None:
        episodes.append({"StationId": sid, "StartTime": start, "EndTime": last, "DurationSec": length,
                         "bCounted": length >= EPISODE_MIN - 1e-6, "bOpen": True})
    return episodes


def _attended_before(episodes, t: float) -> float:
    total = 0.0
    for e in episodes:
        if e["bCounted"] and e["StartTime"] < t:
            total += min(e["EndTime"], t) - e["StartTime"]
    return max(total, 0.0)


def _simulate_session(rng, session_id, participant, skill, room, world_start):
    duration = float(rng.uniform(60, 150))
    dt = 1.0 / SAMPLE_RATE_HZ
    times = world_start + np.arange(dt, duration, dt)
    n = len(times)
    hazardous_id = str(rng.choice(["A", "B"]))
    true_type, true_cons = ROOM_TRUTH[room]
    steadiness = _sigmoid(skill + rng.normal(0, 0.5))
    turn = np.abs(rng.normal(8 + 40 * (1 - steadiness), 10 + 20 * (1 - steadiness), n))
    tablet = np.zeros(n, dtype=bool)

    stations, rows, episodes_by = [], [], {}
    for sid in ("A", "B"):
        hazardous = sid == hazardous_id
        looks = rng.poisson(1 + 3 * _sigmoid(skill) + (1 if hazardous else 0))
        looking = np.zeros(n, dtype=bool)
        for _ in range(looks):
            begin = rng.integers(0, n)
            length = int(rng.exponential(5 + 20 * _sigmoid(skill)))
            looking[begin:begin + length] = True

        distance = np.where(looking, rng.normal(350, 80, n), rng.normal(800, 250, n)).clip(50, 2000)
        on_screen = looking | (rng.random(n) < 0.15)
        theta = np.where(looking, np.abs(rng.normal(3, 3, n)), rng.uniform(10, 170, n))
        alpha = np.degrees(2 * np.arctan(35.0 / distance))
        visible = np.where(rng.random(n) < 0.1, rng.uniform(0, 0.5, n), rng.uniform(0.6, 1.0, n))
        checks = {
            "bInRange": distance <= SETTINGS["MaxDistanceCm"],
            "bOnScreen": on_screen,
            "bCentred": on_screen & (theta <= SETTINGS["CentreConeDeg"]),
            "bBigEnough": alpha >= SETTINGS["MinSizeDeg"],
            "bVisible": visible >= SETTINGS["MinVisibleShare"],
            "bSteady": turn <= SETTINGS["MaxTurnRateDegPerSec"],
        }
        attended = np.logical_and.reduce(list(checks.values()))
        episodes = _episodes(times, attended, dt, sid)
        episodes_by[sid] = episodes

        counted = [e for e in episodes if e["bCounted"]]
        attended_s = sum(e["DurationSec"] for e in counted)
        observed_t, running = -1.0, 0.0
        for e in counted:
            if running + e["DurationSec"] >= ATTENDED_MIN:
                observed_t = e["StartTime"] + (ATTENDED_MIN - running)
                break
            running += e["DurationSec"]

        stations.append({
            "StationId": sid, "Variant": "Hazardous" if hazardous else "Safe",
            "TrueType": true_type, "TrueConsequence": true_cons,
            "MaxDistanceOverrideCm": 0.0, "BoundingRadiusCm": 35.0,
            "BoxCentre": {"X": 0.0 if sid == "A" else 300.0, "Y": 0.0, "Z": 90.0},
            "BoxExtent": {"X": 20.0, "Y": 20.0, "Z": 20.0}, "BoxRotation": {"Pitch": 0.0, "Yaw": 0.0, "Roll": 0.0},
            "ObsState": {
                "StationId": sid, "CurrentState": "NotAttended", "AttendedSec": attended_s, "OpenEpisodeSec": 0.0,
                "EpisodeCount": len(counted), "Returns": max(len(counted) - 1, 0),
                "GlanceCount": len(episodes) - len(counted),
                "FirstEpisodeTime": counted[0]["StartTime"] if counted else -1.0,
                "LongestEpisodeSec": max((e["DurationSec"] for e in episodes), default=0.0),
                "LargestAlphaDeg": float(alpha.max()), "SmallestThetaDeg": float(theta.min()),
                "bObserved": observed_t >= 0, "ObservedTime": observed_t,
            },
            "Episodes": episodes,
        })

        for i in range(n):
            rows.append([
                session_id, f"{times[i]:.4f}", f"{times[i] - world_start:.4f}", sid, f"{distance[i]:.2f}",
                "1000.00", "0.00", f"{dt:.4f}", "0", f"{theta[i]:.4f}", f"{alpha[i]:.4f}", f"{visible[i]:.4f}",
                f"{turn[i]:.3f}", "0", "0.5", "0.5", "0.45", "0.45", "0.55", "0.55",
                *(str(int(checks[c][i])) for c in
                  ("bInRange", "bOnScreen", "bCentred", "bBigEnough", "bVisible", "bSteady")),
                str(int(attended[i])),
            ])

    # ---- Flags ----
    flags = []

    def add_flag(target, t, type_correct):
        number = len(flags) + 1
        evidence = {s["StationId"]: _attended_before(episodes_by[s["StationId"]], t - 0.5) for s in stations}
        framing = []
        for s in stations:
            aimed = s["StationId"] == target
            score = float(rng.uniform(0.4, 0.9)) if aimed else float(rng.uniform(0.0, 0.1))
            framing.append({"StationId": s["StationId"], "InFrame": 1.0 if aimed else 0.0, "Visible": 1.0,
                            "AreaShare": 0.06 if aimed else 0.0, "SizeTerm": min(1.0, score + 0.1),
                            "Centring": float(rng.uniform(0.6, 1.0)) if aimed else 0.0, "Score": score,
                            "bCandidate": score >= 0.35, "EvidenceSec": evidence[s["StationId"]]})
        flags.append({
            "Number": number, "Time": t, "HoldStartTime": t - 0.5,
            "CameraLocation": {"X": 0.0, "Y": -400.0, "Z": 160.0}, "CameraRotation": {"Pitch": 0.0, "Yaw": 90.0, "Roll": 0.0},
            "FieldOfView": 45.0, "ZoomFactor": 2.0, "Framing": framing, "TargetStation": target, "bAmbiguous": False,
            "bClassified": True, "ChosenType": true_type if type_correct else str(rng.choice(OTHER_TYPES)),
            "ChosenConsequence": true_cons if type_correct else "EyeInjury",
            "bDeleted": False, "DeletedTime": -1.0,
        })

    haz = next(s for s in stations if s["StationId"] == hazardous_id)
    observed_t = haz["ObsState"]["ObservedTime"]
    if rng.random() < _sigmoid(1.5 * skill + 0.5):
        patient = rng.random() < _sigmoid(1.5 * skill)
        t = (observed_t + rng.uniform(1, 5)) if (patient and observed_t >= 0) else world_start + rng.uniform(2, 15)
        add_flag(hazardous_id, min(t, world_start + duration - 1), rng.random() < _sigmoid(skill + 1))
    safe_id = "B" if hazardous_id == "A" else "A"
    if rng.random() < _sigmoid(-1.5 * skill - 1):
        add_flag(safe_id, world_start + rng.uniform(5, duration - 1), True)
    flags.sort(key=lambda f: f["Time"])
    for i, f in enumerate(flags):
        f["Number"] = i + 1

    # ---- A simplified version of the built-in evaluation ----
    station_results, flag_results = [], []
    for s in stations:
        sid, hazardous = s["StationId"], s["Variant"] == "Hazardous"
        aimed = [f for f in flags if f["TargetStation"] == sid]
        observed = s["ObsState"]["bObserved"]
        if hazardous:
            if aimed:
                f0 = aimed[0]
                ev = next(t["EvidenceSec"] for t in f0["Framing"] if t["StationId"] == sid)
                if ev < ATTENDED_MIN:
                    outcome = "UnsupportedHit"
                elif f0["ChosenType"] == s["TrueType"]:
                    outcome = "VerifiedHit"
                else:
                    outcome = "MisclassifiedHit"
            else:
                outcome = "SeenNotFlagged" if observed else "NeverSeen"
        else:
            outcome = "FalseAlarm" if aimed else ("CorrectRejection" if observed else "NotInspected")
        station_results.append({"StationId": sid, "Variant": s["Variant"], "Outcome": outcome,
                                "AttendedSec": s["ObsState"]["AttendedSec"], "bObserved": observed,
                                "ObservedTime": s["ObsState"]["ObservedTime"], "FlagCount": len(aimed), "Reason": ""})
        for f in aimed:
            flag_results.append({"Number": f["Number"], "Time": f["Time"], "TargetStation": sid,
                                 "Outcome": outcome if hazardous else "FalseAlarm"})

    hit = any(r["Outcome"] in ("VerifiedHit", "MisclassifiedHit") for r in station_results)
    false_alarms = sum(1 for r in flag_results if r["Outcome"] == "FalseAlarm")
    grade = (1.0 if any(r["Outcome"] == "VerifiedHit" for r in station_results) else
             0.5 if hit else 0.0) - 0.5 * false_alarms
    evaluation = {
        "RuleVersion": "R1", "SettingsLabel": "Demo defaults", "Settings": SETTINGS,
        "EvaluatedAt": world_start + duration, "bPractice": False, "Flags": flag_results, "Stations": station_results,
        "HazardousCount": 1, "SafeCount": 1, "HitCount": int(hit), "FalseAlarmStations": int(false_alarms > 0),
        "FalseAlarmFlags": false_alarms, "Grade": grade, "MaxGrade": 1.0,
        "DPrime": 1.35 if hit and not false_alarms else 0.0, "Criterion": 0.0, "SearchCoverage":
            sum(r["bObserved"] for r in station_results) / 2, "Pattern": {"bRaised": False},
    }

    meta = {
        "SchemaVersion": 1, "Synthetic": True, "SessionId": session_id, "SessionIndex": 1,
        "PresenterSessionNumber": 1, "ParticipantId": participant, "RoomId": room, "Map": "L_HazardDemo",
        "EngineVersion": "synthetic", "BuildConfiguration": "synthetic", "bEditor": False,
        "StartedUtc": "2026-12-01T00:00:00.000Z", "ExportedUtc": "2026-12-01T00:00:00.000Z", "ExportReason": "submit",
        "WorldTimeStart": world_start, "WorldTimeEnd": world_start + duration, "RuleVersion": "R1",
        "bPracticeMode": False, "SettingsLabel": "Demo defaults", "SettingsFinal": SETTINGS,
        "SettingsHistory": [{"Time": world_start, "Settings": SETTINGS}], "Stations": stations, "Flags": flags,
        "FlagsUsed": len(flags), "bSubmitted": True, "Evaluation": evaluation,
        "Counts": {"Samples": len(rows), "Events": 0, "Flags": len(flags), "Stations": len(stations)},
        "Files": {"Samples": "samples.csv", "Events": "events.csv"},
    }

    # ---- The invented instructor: skill, outcome and steadiness, plus noise ----
    outcome_points = {"VerifiedHit": 1.5, "CorrectRejection": 1.0, "MisclassifiedHit": 0.5, "SeenNotFlagged": 0.0,
                      "UnsupportedHit": -0.5, "NotInspected": -0.5, "NeverSeen": -1.0, "FalseAlarm": -1.5}
    grades = {}
    for r in station_results:
        score = 0.8 * skill + outcome_points[r["Outcome"]] + 0.8 * (steadiness - 0.5) + rng.normal(0, 0.6)
        grades[r["StationId"]] = int(np.digitize(score, [-1.0, 0.0, 1.0]) + 1)
    return meta, rows, grades


def write_dataset(out: Path, participants: int = 30, sessions_per_participant: int = 3, seed: int = 0) -> int:
    rng = np.random.default_rng(seed)
    sessions_dir = Path(out) / "Sessions"
    sessions_dir.mkdir(parents=True, exist_ok=True)
    labels = []
    count = 0
    world_time = 0.0
    for p in range(participants):
        participant = f"SYN{p:03d}"
        skill = float(rng.normal())
        for k in range(sessions_per_participant):
            session_id = f"20261201T{p:02d}{k:02d}00Z_{rng.integers(0, 16 ** 8):08x}"
            room = ROOMS[(p + k) % len(ROOMS)]
            meta, rows, grades = _simulate_session(rng, session_id, participant, skill, room, world_time)
            world_time = meta["WorldTimeEnd"] + 5.0

            folder = sessions_dir / session_id
            folder.mkdir(exist_ok=True)
            with open(folder / "samples.csv", "w", newline="", encoding="utf-8") as fh:
                writer = csv.writer(fh)
                writer.writerow(SAMPLE_COLUMNS)
                writer.writerows(rows)
            (folder / "events.csv").write_text("SessionId,Time,SessionTime,Category,Message\n", encoding="utf-8")
            (folder / "session.json").write_text(json.dumps(meta, indent=1, default=_json_default), encoding="utf-8")
            count += 1

            if rng.random() < 0.1:
                # Some instructors grade the whole session: one row without a StationId.
                labels.append({"SessionId": session_id, "StationId": "",
                               "InstructorGrade": int(round(np.mean(list(grades.values())))), "InstructorId": "SYN-I1"})
            elif rng.random() < 0.95:  # a few sessions stay ungraded
                for sid, grade in grades.items():
                    labels.append({"SessionId": session_id, "StationId": sid, "InstructorGrade": grade,
                                   "InstructorId": "SYN-I1"})

    # One interrupted export (no session.json), which the loader must skip.
    broken = sessions_dir / "20261201T999999Z_incomplete"
    broken.mkdir(exist_ok=True)
    (broken / "samples.csv").write_text(",".join(SAMPLE_COLUMNS) + "\n", encoding="utf-8")

    with open(Path(out) / "labels.csv", "w", newline="", encoding="utf-8") as fh:
        writer = csv.DictWriter(fh, fieldnames=["SessionId", "StationId", "InstructorGrade", "InstructorId"])
        writer.writeheader()
        writer.writerows(labels)
    return count
