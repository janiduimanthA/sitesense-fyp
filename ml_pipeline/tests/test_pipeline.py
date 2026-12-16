import numpy as np
import pandas as pd
import pytest

from sitesense_ml import features as feat
from sitesense_ml import load, model, synthetic


def manual_qwk(a, b, k=4):
    """Textbook quadratic weighted kappa, independent of sklearn."""
    a, b = np.asarray(a) - 1, np.asarray(b) - 1
    observed = np.zeros((k, k))
    for i, j in zip(a, b):
        observed[i, j] += 1
    expected = np.outer(np.bincount(a, minlength=k), np.bincount(b, minlength=k)) / len(a)
    weights = np.array([[(i - j) ** 2 for j in range(k)] for i in range(k)]) / (k - 1) ** 2
    return 1 - (weights * observed).sum() / (weights * expected).sum()


def test_qwk_matches_textbook_formula():
    y_true = [1, 2, 3, 4, 4, 3, 2, 1, 2, 3]
    y_pred = [1, 2, 4, 4, 3, 3, 1, 1, 2, 2]
    assert model.qwk(y_true, y_pred) == pytest.approx(manual_qwk(y_true, y_pred))
    assert model.qwk([1, 2, 3, 4], [1, 2, 3, 4]) == pytest.approx(1.0)


def test_grades_from_proba():
    proba = np.array([[0.1, 0.2, 0.3, 0.4], [0.4, 0.3, 0.2, 0.1], [0.0, 0.5, 0.5, 0.0]])
    argmax, expected = model.grades_from_proba(proba)
    assert argmax.tolist() == [4, 1, 2]
    assert expected.tolist() == [3, 2, 2]  # 3.0, 2.0, 2.5 -> banker's rounding to 2


def test_attach_labels_station_grade_wins_and_averages_round():
    features = pd.DataFrame({"SessionId": ["s1", "s1", "s2", "s2"], "StationId": ["A", "B", "A", "B"]})
    labels = pd.DataFrame({
        "SessionId": ["s1", "s1", "s1", "s2", "s2"],
        "StationId": ["A", "A", pd.NA, "B", pd.NA],
        "InstructorGrade": [2, 3, 1, 4, 2],
    })
    out = load.attach_labels(features, labels).set_index(["SessionId", "StationId"])["InstructorGrade"]
    assert out[("s1", "A")] == 3   # mean 2.5 rounds half up
    assert out[("s1", "B")] == 1   # session-wide grade
    assert out[("s2", "A")] == 2   # session-wide grade
    assert out[("s2", "B")] == 4   # station grade wins


@pytest.fixture(scope="module")
def dataset(tmp_path_factory):
    out = tmp_path_factory.mktemp("synthetic")
    synthetic.write_dataset(out, participants=12, sessions_per_participant=2, seed=1)
    return out


def test_loader_skips_incomplete_export(dataset):
    sessions = load.load_sessions(dataset / "Sessions")
    assert len(sessions) == 24
    assert all(s.meta["SchemaVersion"] == 1 for s in sessions)


def test_features_one_row_per_station(dataset):
    sessions = load.load_sessions(dataset / "Sessions")
    df = feat.build_features(sessions)
    assert len(df) == 2 * len(sessions)
    assert not df.duplicated(["SessionId", "StationId"]).any()
    assert df["obs_total_s"].gt(0).all()
    assert df["obs_attended_share"].between(0, 1).all()
    assert any(c.startswith("rule_") for c in df.columns)

    without = feat.build_features(sessions, include_rule_features=False)
    assert not any(c.startswith("rule_") for c in without.columns)


def test_cross_validation_keeps_participants_apart(dataset):
    df = feat.build_features(load.load_sessions(dataset / "Sessions"))
    df = model.prepare_training_frame(load.attach_labels(df, load.load_labels(dataset / "labels.csv")))
    result = model.cross_validate(df, n_splits=4, seed=0)

    oof = result["oof"]
    assert (oof["fold"] >= 0).all()
    assert oof.groupby("ParticipantId")["fold"].nunique().eq(1).all()
    probs = oof[[f"p_grade_{g}" for g in (1, 2, 3, 4)]].sum(axis=1)
    assert np.allclose(probs, 1.0)
    report = result["report"]
    assert -1.0 <= report["oof_qwk_argmax"] <= 1.0
    assert report["baselines"]["majority_qwk"] == pytest.approx(0.0)


def test_train_and_predict_round_trip(dataset, tmp_path):
    df = feat.build_features(load.load_sessions(dataset / "Sessions"))
    labelled = model.prepare_training_frame(load.attach_labels(df, load.load_labels(dataset / "labels.csv")))
    model.train_final(labelled, tmp_path, seed=0)

    preds = model.predict(df, tmp_path)
    assert len(preds) == len(df)
    assert preds["pred_argmax"].isin([1, 2, 3, 4]).all()
    assert np.allclose(preds[[f"p_grade_{g}" for g in (1, 2, 3, 4)]].sum(axis=1), 1.0)
