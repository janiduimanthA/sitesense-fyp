"""Feature engineering: one row per (session, station).

Feature groups, by column prefix:
    ctx_    session context (room, variant, modes, settings)
    obs_    from the raw samples (samples.csv), time-weighted by IntervalSec
    ep_     from the station's ObsState and Episodes in session.json
    flag_   from the flags the student aimed at this station
    sess_   session-wide behaviour (all flags, budget)
    rule_   from the built-in rule-based evaluation (outcomes, grade, d'). Drop with include_rule_features=False
            to test whether the model learns anything beyond the rules.

Identity columns (never features): SessionId, ParticipantId, RoomId, StationId, StartedUtc.
Missing values stay NaN; LightGBM handles them.
"""

from __future__ import annotations

import numpy as np
import pandas as pd

from .load import Session

ID_COLUMNS = ["SessionId", "ParticipantId", "RoomId", "StationId", "StartedUtc"]
LABEL_COLUMN = "InstructorGrade"
CATEGORICAL_FEATURES = ["ctx_room", "rule_station_outcome"]

CHECKS = {
    "in_range": "bInRange",
    "on_screen": "bOnScreen",
    "centred": "bCentred",
    "big_enough": "bBigEnough",
    "visible": "bVisible",
    "steady": "bSteady",
    "attended": "bAttended",
}

STATION_OUTCOMES = ["VerifiedHit", "MisclassifiedHit", "UnsupportedHit", "SeenNotFlagged", "NeverSeen",
                    "FalseAlarm", "CorrectRejection", "NotInspected"]
FLAG_OUTCOMES = ["VerifiedHit", "MisclassifiedHit", "UnsupportedHit", "FalseAlarm"]


def _no_target(name) -> bool:
    return name in (None, "", "None")


def _rel(t, start) -> float:
    """World time to session time; NaN for the -1 'never' marker."""
    if t is None or t < 0:
        return np.nan
    return float(t) - start


def _rising_edges(flags: pd.Series) -> int:
    values = flags.to_numpy(dtype=bool)
    if values.size == 0:
        return 0
    return int(values[0]) + int(np.count_nonzero(values[1:] & ~values[:-1]))


def _sample_features(rows: pd.DataFrame) -> dict:
    f: dict = {}
    if rows.empty:
        f["obs_total_s"] = 0.0
        return f

    rows = rows.sort_values("Time")
    w = rows["IntervalSec"].to_numpy(dtype=float)
    total = w.sum()
    f["obs_total_s"] = total
    f["obs_samples"] = len(rows)

    for name, column in CHECKS.items():
        passed = rows[column].to_numpy(dtype=bool)
        f[f"obs_{name}_s"] = float(w[passed].sum())
        f[f"obs_{name}_share"] = float(w[passed].sum() / total) if total > 0 else np.nan

    on = rows[rows["bOnScreen"]]
    f["obs_dist_min_m"] = rows["DistanceCm"].min() / 100.0
    f["obs_dist_mean_onscreen_m"] = on["DistanceCm"].mean() / 100.0 if not on.empty else np.nan
    f["obs_theta_min_deg"] = rows["ThetaDeg"].min()
    f["obs_theta_median_onscreen_deg"] = on["ThetaDeg"].median() if not on.empty else np.nan
    f["obs_alpha_max_deg"] = rows["AlphaDeg"].max()
    f["obs_visible_mean_onscreen"] = on["VisibleShare"].mean() if not on.empty else np.nan
    f["obs_turn_rate_median"] = rows["TurnRateDegPerSec"].median()
    f["obs_turn_rate_p90"] = rows["TurnRateDegPerSec"].quantile(0.9)
    f["obs_turn_rate_median_onscreen"] = on["TurnRateDegPerSec"].median() if not on.empty else np.nan
    f["obs_tablet_up_share"] = float(w[rows["bTabletUp"].to_numpy(dtype=bool)].sum() / total) if total > 0 else np.nan

    first_on = rows.loc[rows["bOnScreen"], "SessionTime"]
    first_att = rows.loc[rows["bAttended"], "SessionTime"]
    f["obs_t_first_onscreen_s"] = first_on.iloc[0] if not first_on.empty else np.nan
    f["obs_t_first_attended_s"] = first_att.iloc[0] if not first_att.empty else np.nan
    f["obs_onscreen_entries"] = _rising_edges(rows["bOnScreen"])
    f["obs_attended_runs"] = _rising_edges(rows["bAttended"])
    f["obs_pauses"] = int(rows["bFirstAfterPause"].sum())
    return f


def _episode_features(station: dict, start: float) -> dict:
    f: dict = {}
    state = station.get("ObsState")
    if state:
        f["ep_attended_s"] = state.get("AttendedSec", np.nan)
        f["ep_count"] = state.get("EpisodeCount", np.nan)
        f["ep_returns"] = state.get("Returns", np.nan)
        f["ep_glances"] = state.get("GlanceCount", np.nan)
        f["ep_longest_s"] = state.get("LongestEpisodeSec", np.nan)
        f["ep_first_t_s"] = _rel(state.get("FirstEpisodeTime"), start)
        f["ep_observed"] = int(bool(state.get("bObserved")))
        f["ep_observed_t_s"] = _rel(state.get("ObservedTime"), start)
    else:
        f["ep_observed"] = 0

    episodes = station.get("Episodes") or []
    counted = [e["DurationSec"] for e in episodes if e.get("bCounted")]
    f["ep_counted_mean_s"] = float(np.mean(counted)) if counted else np.nan
    f["ep_glance_share"] = (sum(1 for e in episodes if not e.get("bCounted")) / len(episodes)) if episodes else np.nan
    return f


def _flag_features(meta: dict, station: dict, start: float, observed_t: float) -> dict:
    sid = station["StationId"]
    flags = meta.get("Flags") or []
    live = [fl for fl in flags if not fl.get("bDeleted")]
    aimed = sorted((fl for fl in live if fl.get("TargetStation") == sid), key=lambda fl: fl["Time"])
    deleted = [fl for fl in flags if fl.get("bDeleted") and fl.get("TargetStation") == sid]

    def framing(fl):
        return next((t for t in fl.get("Framing") or [] if t.get("StationId") == sid), None)

    scores = [t["Score"] for t in (framing(fl) for fl in live) if t is not None]

    f: dict = {
        "flag_count": len(aimed),
        "flag_deleted_count": len(deleted),
        "flag_best_framing_any": max(scores) if scores else np.nan,  # best shot of this station in any photo
        "flag_type_correct_any": np.nan,
        "flag_consequence_correct_any": np.nan,
    }
    if aimed:
        first = aimed[0]
        first_terms = framing(first) or {}
        f["flag_first_t_s"] = _rel(first["Time"], start)
        f["flag_first_evidence_s"] = first_terms.get("EvidenceSec", np.nan)
        f["flag_first_framing"] = first_terms.get("Score", np.nan)
        f["flag_first_centring"] = first_terms.get("Centring", np.nan)
        f["flag_first_size_term"] = first_terms.get("SizeTerm", np.nan)
        f["flag_before_observed"] = int(np.isnan(observed_t) or f["flag_first_t_s"] < observed_t)
        f["flag_mean_hold_s"] = float(np.mean([fl["Time"] - fl["HoldStartTime"] for fl in aimed]))
        f["flag_mean_zoom"] = float(np.mean([fl.get("ZoomFactor", 1.0) for fl in aimed]))
        f["flag_ambiguous_count"] = sum(1 for fl in aimed if fl.get("bAmbiguous"))
        classified = [fl for fl in aimed if fl.get("bClassified")]
        if classified:
            f["flag_type_correct_any"] = int(any(fl.get("ChosenType") == station.get("TrueType") for fl in classified))
            f["flag_consequence_correct_any"] = int(
                any(fl.get("ChosenConsequence") == station.get("TrueConsequence") for fl in classified))
    return f


def _session_features(meta: dict) -> dict:
    flags = meta.get("Flags") or []
    live = [fl for fl in flags if not fl.get("bDeleted")]
    budget = (meta.get("SettingsFinal") or {}).get("FlagBudget") or np.nan
    times = sorted(fl["Time"] for fl in live)
    gaps = np.diff(times) if len(times) > 1 else np.array([])
    return {
        "sess_flags": len(live),
        "sess_flags_deleted": len(flags) - len(live),
        "sess_flags_unframed": sum(1 for fl in live if _no_target(fl.get("TargetStation"))),
        "sess_budget_used_share": meta.get("FlagsUsed", 0) / budget if budget else np.nan,
        "sess_flag_gap_cv": float(gaps.std() / gaps.mean()) if gaps.size >= 2 and gaps.mean() > 0 else np.nan,
        "sess_duration_s": meta.get("WorldTimeEnd", 0.0) - meta.get("WorldTimeStart", 0.0),
    }


def _rule_features(meta: dict, sid: str) -> dict:
    ev = meta.get("Evaluation") or {}
    station = next((s for s in ev.get("Stations") or [] if s.get("StationId") == sid), {})
    flag_results = [r for r in ev.get("Flags") or [] if r.get("TargetStation") == sid]
    f: dict = {"rule_station_outcome": station.get("Outcome")}
    for outcome in FLAG_OUTCOMES:
        f[f"rule_flags_{outcome}"] = sum(1 for r in flag_results if r.get("Outcome") == outcome)
    f["rule_session_grade_share"] = (ev["Grade"] / ev["MaxGrade"]) if ev.get("MaxGrade") else np.nan
    f["rule_session_dprime"] = ev.get("DPrime", np.nan)
    f["rule_session_coverage"] = ev.get("SearchCoverage", np.nan)
    f["rule_pattern_raised"] = int(bool((ev.get("Pattern") or {}).get("bRaised")))
    return f


def session_rows(session: Session, include_rule_features: bool = True) -> list[dict]:
    meta = session.meta
    start = float(meta.get("WorldTimeStart", 0.0))
    history = meta.get("SettingsHistory") or []
    context = {
        "ctx_room": meta.get("RoomId") or "unknown",
        "ctx_practice_mode": int(bool(meta.get("bPracticeMode"))),
        "ctx_submitted": int(bool(meta.get("bSubmitted"))),
        "ctx_default_settings": int(meta.get("SettingsLabel") == "Demo defaults"),
        "ctx_settings_changes": max(len(history) - 1, 0),
        "ctx_station_count": len(meta.get("Stations") or []),
    }
    session_wide = _session_features(meta)
    samples = session.samples

    rows = []
    for station in meta.get("Stations") or []:
        sid = station["StationId"]
        row = {
            "SessionId": session.session_id,
            "ParticipantId": session.participant_id,
            "RoomId": meta.get("RoomId") or "",
            "StationId": sid,
            "StartedUtc": meta.get("StartedUtc"),
            **context,
            "ctx_hazardous": int(station.get("Variant") == "Hazardous"),
        }
        station_samples = samples[samples["StationId"] == sid] if "StationId" in samples else samples.iloc[0:0]
        row.update(_sample_features(station_samples))
        row.update(_episode_features(station, start))
        row.update(_flag_features(meta, station, start, row.get("ep_observed_t_s", np.nan)))
        row.update(session_wide)
        if include_rule_features:
            row.update(_rule_features(meta, sid))
        rows.append(row)
    return rows


def build_features(sessions: list[Session], include_rule_features: bool = True) -> pd.DataFrame:
    rows = [row for s in sessions for row in session_rows(s, include_rule_features)]
    df = pd.DataFrame(rows)
    if df.empty:
        return df
    for column in CATEGORICAL_FEATURES:
        if column in df:
            df[column] = df[column].astype("category")
    return df


def feature_columns(df: pd.DataFrame) -> list[str]:
    return [c for c in df.columns if c not in ID_COLUMNS and c != LABEL_COLUMN]
