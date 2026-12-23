"""LightGBM grader: grouped cross-validation, quadratic weighted kappa, final training and prediction."""

from __future__ import annotations

import json
import logging
from pathlib import Path

import lightgbm as lgb
import numpy as np
import pandas as pd
from sklearn.metrics import cohen_kappa_score, confusion_matrix
from sklearn.model_selection import StratifiedGroupKFold

from . import GRADES
from .features import CATEGORICAL_FEATURES, LABEL_COLUMN, feature_columns

log = logging.getLogger(__name__)

# Small-data defaults: shallow trees and a low minimum leaf size, since early datasets will have tens to a few
# hundred rows. Revisit once there is more data (tune inside the CV, never on the whole set).
DEFAULT_PARAMS = dict(
    objective="multiclass",
    n_estimators=200,
    learning_rate=0.05,
    num_leaves=15,
    max_depth=-1,
    min_child_samples=10,
    subsample=0.8,
    subsample_freq=1,
    colsample_bytree=0.8,
    reg_lambda=1.0,
    class_weight="balanced",
    verbose=-1,
)

# A naive "the rules decide the grade" mapping, used only as a baseline the model must beat.
# Edit it to match how your instructors would translate the built-in outcomes.
RULE_BASELINE = {
    "VerifiedHit": 4,
    "CorrectRejection": 4,
    "MisclassifiedHit": 3,
    "UnsupportedHit": 2,
    "SeenNotFlagged": 2,
    "FalseAlarm": 1,
    "NeverSeen": 1,
    "NotInspected": 1,
}


def qwk(y_true, y_pred) -> float:
    """Quadratic weighted kappa over the fixed grade scale 1-4 (so a fold missing a grade is still scored on 1-4)."""
    return float(cohen_kappa_score(y_true, y_pred, labels=list(GRADES), weights="quadratic"))


def grades_from_proba(proba: np.ndarray) -> tuple[np.ndarray, np.ndarray]:
    """Two readings of the class probabilities: the most likely grade, and the expected grade rounded.
    The second respects the order of the grades and often scores better on QWK."""
    grades = np.asarray(GRADES)
    argmax = grades[proba.argmax(axis=1)]
    expected = np.clip(np.rint(proba @ grades), grades.min(), grades.max()).astype(int)
    return argmax, expected


def _full_proba(model: lgb.LGBMClassifier, X: pd.DataFrame) -> np.ndarray:
    """predict_proba padded to all four grades, for training folds that lacked a grade."""
    out = np.zeros((len(X), len(GRADES)))
    proba = model.predict_proba(X)
    for column, cls in enumerate(model.classes_):
        out[:, GRADES.index(int(cls))] = proba[:, column]
    return out


def prepare_training_frame(df: pd.DataFrame) -> pd.DataFrame:
    """Keeps rows that have a grade and a participant; logs what was dropped."""
    labelled = df[df[LABEL_COLUMN].notna()]
    if len(labelled) < len(df):
        log.warning("dropped %d row(s) without an instructor grade", len(df) - len(labelled))
    with_participant = labelled[labelled["ParticipantId"].fillna("") != ""]
    if len(with_participant) < len(labelled):
        log.warning("dropped %d labelled row(s) without a ParticipantId (cannot be grouped safely)",
                    len(labelled) - len(with_participant))
    out = with_participant.reset_index(drop=True)
    out[LABEL_COLUMN] = out[LABEL_COLUMN].astype(int)
    return out


def cross_validate(df: pd.DataFrame, params: dict | None = None, n_splits: int = 5, seed: int = 42) -> dict:
    """Stratified k-fold grouped by ParticipantId: no participant appears in both training and validation.

    Returns a report dict plus the out-of-fold predictions under key "oof" (a DataFrame).
    """
    params = {**DEFAULT_PARAMS, **(params or {}), "random_state": seed}
    features = feature_columns(df)
    X, y, groups = df[features], df[LABEL_COLUMN].to_numpy(), df["ParticipantId"].to_numpy()

    n_groups = len(np.unique(groups))
    if n_groups < 2:
        raise ValueError(f"need at least 2 participants for grouped CV, found {n_groups}")
    if n_groups < n_splits:
        log.warning("only %d participants: using %d folds instead of %d", n_groups, n_groups, n_splits)
        n_splits = n_groups

    splitter = StratifiedGroupKFold(n_splits=n_splits, shuffle=True, random_state=seed)
    oof_proba = np.full((len(df), len(GRADES)), np.nan)
    fold_of = np.full(len(df), -1)
    folds, importances = [], []

    for fold, (train_idx, valid_idx) in enumerate(splitter.split(X, y, groups)):
        model = lgb.LGBMClassifier(**params)
        model.fit(X.iloc[train_idx], y[train_idx])
        proba = _full_proba(model, X.iloc[valid_idx])
        oof_proba[valid_idx] = proba
        fold_of[valid_idx] = fold

        argmax, expected = grades_from_proba(proba)
        folds.append({
            "fold": fold,
            "n_train": int(len(train_idx)),
            "n_valid": int(len(valid_idx)),
            "participants_valid": int(len(np.unique(groups[valid_idx]))),
            "qwk_argmax": qwk(y[valid_idx], argmax),
            "qwk_expected": qwk(y[valid_idx], expected),
        })
        importances.append(pd.Series(model.booster_.feature_importance("gain"), index=features))
        log.info("fold %d: QWK %.3f (argmax) %.3f (expected), %d rows", fold,
                 folds[-1]["qwk_argmax"], folds[-1]["qwk_expected"], len(valid_idx))

    argmax, expected = grades_from_proba(oof_proba)
    fold_frame = pd.DataFrame(folds)
    report = {
        "n_rows": int(len(df)),
        "n_participants": int(n_groups),
        "n_sessions": int(df["SessionId"].nunique()),
        "n_folds": int(n_splits),
        "seed": seed,
        "grade_counts": {str(g): int((y == g).sum()) for g in GRADES},
        "oof_qwk_argmax": qwk(y, argmax),
        "oof_qwk_expected": qwk(y, expected),
        "fold_qwk_argmax_mean": float(fold_frame["qwk_argmax"].mean()),
        "fold_qwk_argmax_std": float(fold_frame["qwk_argmax"].std(ddof=0)),
        "fold_qwk_expected_mean": float(fold_frame["qwk_expected"].mean()),
        "fold_qwk_expected_std": float(fold_frame["qwk_expected"].std(ddof=0)),
        "oof_accuracy_argmax": float((argmax == y).mean()),
        "confusion_matrix_argmax": {
            "labels": list(GRADES),
            "rows_true_cols_pred": confusion_matrix(y, argmax, labels=list(GRADES)).tolist(),
        },
        "baselines": baselines(df),
        "folds": folds,
        "params": {k: v for k, v in params.items()},
        "features": features,
    }

    oof = df[["SessionId", "ParticipantId", "RoomId", "StationId", LABEL_COLUMN]].copy()
    oof["fold"] = fold_of
    for i, grade in enumerate(GRADES):
        oof[f"p_grade_{grade}"] = oof_proba[:, i]
    oof["pred_argmax"] = argmax
    oof["pred_expected"] = expected

    importance = pd.concat(importances, axis=1).mean(axis=1).sort_values(ascending=False)
    importance = importance.rename_axis("feature").rename("gain_mean").reset_index()
    return {"report": report, "oof": oof, "importance": importance}


def baselines(df: pd.DataFrame) -> dict:
    """Scores the model must beat. A constant prediction always has QWK 0."""
    y = df[LABEL_COLUMN].to_numpy()
    majority = int(pd.Series(y).mode().iloc[0])
    out = {"majority_grade": majority, "majority_qwk": qwk(y, np.full_like(y, majority))}
    if "rule_station_outcome" in df:
        mapped = df["rule_station_outcome"].astype(object).map(RULE_BASELINE).fillna(majority).astype(int)
        out["rule_mapping_qwk"] = qwk(y, mapped.to_numpy())
    return out


def train_final(df: pd.DataFrame, out_dir: Path, params: dict | None = None, seed: int = 42,
                include_rule_features: bool = True, extra_meta: dict | None = None) -> Path:
    """Fits on every labelled row and saves model.txt plus model_meta.json (what predict needs)."""
    params = {**DEFAULT_PARAMS, **(params or {}), "random_state": seed}
    features = feature_columns(df)
    model = lgb.LGBMClassifier(**params)
    model.fit(df[features], df[LABEL_COLUMN].to_numpy())

    out_dir.mkdir(parents=True, exist_ok=True)
    model_path = out_dir / "model.txt"
    model.booster_.save_model(str(model_path))
    meta = {
        "features": features,
        "classes": [int(c) for c in model.classes_],
        "categories": {c: [str(v) for v in df[c].cat.categories] for c in CATEGORICAL_FEATURES if c in features},
        "include_rule_features": include_rule_features,
        "params": params,
        "n_rows": int(len(df)),
        "n_participants": int(df["ParticipantId"].nunique()),
        **(extra_meta or {}),
    }
    (out_dir / "model_meta.json").write_text(json.dumps(meta, indent=2), encoding="utf-8")
    return model_path


def predict(df: pd.DataFrame, model_dir: Path) -> pd.DataFrame:
    """Grades new rows with a saved model. Columns the model never saw are ignored; missing ones become NaN."""
    meta = json.loads((model_dir / "model_meta.json").read_text(encoding="utf-8"))
    booster = lgb.Booster(model_file=str(model_dir / "model.txt"))

    X = df.reindex(columns=meta["features"])
    for column, categories in meta["categories"].items():
        # Same category codes as in training; unseen values become NaN.
        X[column] = pd.Categorical(X[column].astype(object).astype("string"), categories=categories)

    raw = booster.predict(X)
    proba = np.zeros((len(df), len(GRADES)))
    for column, cls in enumerate(meta["classes"]):
        proba[:, GRADES.index(cls)] = raw[:, column]

    argmax, expected = grades_from_proba(proba)
    out = df[["SessionId", "ParticipantId", "RoomId", "StationId"]].copy()
    for i, grade in enumerate(GRADES):
        out[f"p_grade_{grade}"] = proba[:, i]
    out["pred_argmax"] = argmax
    out["pred_expected"] = expected
    return out
