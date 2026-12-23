"""Command line: python -m sitesense_ml <command> ...

    features  build the feature table from session exports
    train     grouped cross-validation (QWK), then fit and save the final model
    predict   grade new sessions with a saved model
    synth     write SYNTHETIC session exports and labels, for testing the pipeline only
    labels-template  write or extend labels.csv for instructors: one row per station per session, grade empty
    predict-session  grade one export folder and write ml_grade.json (the game runs this after submit)
"""

from __future__ import annotations

import argparse
import json
import logging
import os
from datetime import datetime, timezone
from pathlib import Path

from . import features as feat
from . import labels_template, load, model


def _build(sessions_dir: Path, include_rule_features: bool):
    sessions = load.load_sessions(sessions_dir)
    if not sessions:
        raise SystemExit(f"no complete session exports in {sessions_dir}")
    return feat.build_features(sessions, include_rule_features)


def cmd_features(args) -> None:
    df = _build(args.sessions, not args.no_rule_features)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    df.to_csv(args.out, index=False)
    print(f"{len(df)} rows x {len(feat.feature_columns(df))} features -> {args.out}")


def cmd_train(args) -> None:
    include_rules = not args.no_rule_features
    sessions = load.load_sessions(args.sessions)
    if not sessions:
        raise SystemExit(f"no complete session exports in {args.sessions}")
    df = feat.build_features(sessions, include_rules)
    labels = load.load_labels(args.labels)
    df = model.prepare_training_frame(load.attach_labels(df, labels))
    if df.empty:
        raise SystemExit("no labelled rows: check that labels.csv SessionIds match the export folders")

    out: Path = args.out
    out.mkdir(parents=True, exist_ok=True)
    df.to_csv(out / "features_labelled.csv", index=False)

    result = model.cross_validate(df, n_splits=args.folds, seed=args.seed)
    report = result["report"]
    report["include_rule_features"] = include_rules
    (out / "cv_report.json").write_text(json.dumps(report, indent=2), encoding="utf-8")
    result["oof"].to_csv(out / "oof_predictions.csv", index=False)
    result["importance"].to_csv(out / "feature_importance.csv", index=False)
    trained_ids = set(df["SessionId"])
    model.train_final(df, out, seed=args.seed, include_rule_features=include_rules, extra_meta={
        # The game shows a warning next to the ML grade when this is true.
        "synthetic": any(s.meta.get("Synthetic") for s in sessions if s.session_id in trained_ids),
        "trained_utc": datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
    })

    b = report["baselines"]
    print(f"rows {report['n_rows']}  sessions {report['n_sessions']}  participants {report['n_participants']}  "
          f"folds {report['n_folds']}  grades {report['grade_counts']}")
    print(f"OOF QWK   argmax {report['oof_qwk_argmax']:.3f}   expected-grade {report['oof_qwk_expected']:.3f}")
    print(f"fold QWK  argmax {report['fold_qwk_argmax_mean']:.3f} +/- {report['fold_qwk_argmax_std']:.3f}   "
          f"expected-grade {report['fold_qwk_expected_mean']:.3f} +/- {report['fold_qwk_expected_std']:.3f}")
    line = f"baselines majority {b['majority_qwk']:.3f}"
    if "rule_mapping_qwk" in b:
        line += f"   rule mapping {b['rule_mapping_qwk']:.3f}"
    print(line)
    print("top features: " + ", ".join(result["importance"]["feature"].head(8)))
    print(f"outputs -> {out}")


def cmd_predict(args) -> None:
    meta = json.loads((args.model_dir / "model_meta.json").read_text(encoding="utf-8"))
    df = _build(args.sessions, meta["include_rule_features"])
    preds = model.predict(df, args.model_dir)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    preds.to_csv(args.out, index=False)
    print(f"{len(preds)} predictions -> {args.out}")


def cmd_synth(args) -> None:
    from . import synthetic
    n = synthetic.write_dataset(args.out, args.participants, args.sessions_per_participant, args.seed)
    print(f"SYNTHETIC: {n} sessions and labels.csv -> {args.out}")


def _write_json_atomic(path: Path, data: dict) -> None:
    """The game polls for this file, so it must never see it half written."""
    tmp = path.with_suffix(path.suffix + ".tmp")
    tmp.write_text(json.dumps(data, indent=2), encoding="utf-8")
    os.replace(tmp, path)


def predict_session(session_dir: Path, model_dir: Path) -> dict:
    meta = json.loads((model_dir / "model_meta.json").read_text(encoding="utf-8"))
    session = load.load_session(session_dir)
    if session is None:
        raise ValueError(f"{session_dir.name}: incomplete or unsupported export")

    df = feat.build_features([session], meta["include_rule_features"])
    preds = model.predict(df, model_dir)
    stations = [{
        "StationId": str(row["StationId"]),
        "Grade": int(row["pred_argmax"]),
        "Expected": round(float(row["pred_expected"]), 2),
        "Proba": [round(float(row[f"p_grade_{g}"]), 3) for g in model.GRADES],
    } for _, row in preds.iterrows()]

    expected = sum(s["Expected"] for s in stations) / len(stations) if stations else float("nan")
    return {
        "SessionId": session.session_id,
        "Stations": stations,
        # Session grade: mean expected grade over stations, rounded half up.
        "SessionGrade": int(expected + 0.5) if stations else None,
        "SessionExpected": round(expected, 2) if stations else None,
        "ModelSynthetic": meta.get("synthetic"),
        "ModelRows": meta.get("n_rows"),
        "ModelParticipants": meta.get("n_participants"),
        "ModelTrainedUtc": meta.get("trained_utc"),
    }


def cmd_predict_session(args) -> None:
    out = args.out or (args.session / "ml_grade.json")
    try:
        result = predict_session(args.session, args.model_dir)
    except Exception as error:  # the game shows this text, so keep it short
        _write_json_atomic(out, {"Error": f"{type(error).__name__}: {error}"[:300]})
        raise SystemExit(1)
    _write_json_atomic(out, result)
    print(f"{result['SessionId']}: ML grade {result['SessionGrade']} -> {out}")


def cmd_labels_template(args) -> None:
    sessions = load.load_sessions(args.sessions)
    added, kept = labels_template.write_template(sessions, args.out, set(args.skip_participant))
    print(f"{args.out}: {added} row(s) added, {kept} kept. Fill in InstructorGrade (1-4) and InstructorId.")


def main(argv=None) -> None:
    parser = argparse.ArgumentParser(prog="sitesense_ml", description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("-v", "--verbose", action="store_true")
    sub = parser.add_subparsers(dest="command", required=True)

    p = sub.add_parser("features", help="build the feature table")
    p.add_argument("--sessions", type=Path, required=True, help="folder of <SessionId>/ export folders")
    p.add_argument("--out", type=Path, default=Path("out/features.csv"))
    p.add_argument("--no-rule-features", action="store_true", help="leave out rule_* features")
    p.set_defaults(func=cmd_features)

    p = sub.add_parser("train", help="grouped CV and final model")
    p.add_argument("--sessions", type=Path, required=True)
    p.add_argument("--labels", type=Path, required=True, help="CSV: SessionId, [StationId], InstructorGrade (1-4)")
    p.add_argument("--out", type=Path, default=Path("out/model"))
    p.add_argument("--folds", type=int, default=5)
    p.add_argument("--seed", type=int, default=42)
    p.add_argument("--no-rule-features", action="store_true", help="leave out rule_* features (ablation)")
    p.set_defaults(func=cmd_train)

    p = sub.add_parser("predict", help="grade sessions with a saved model")
    p.add_argument("--sessions", type=Path, required=True)
    p.add_argument("--model-dir", type=Path, default=Path("out/model"))
    p.add_argument("--out", type=Path, default=Path("out/predictions.csv"))
    p.set_defaults(func=cmd_predict)

    p = sub.add_parser("synth", help="write SYNTHETIC test data")
    p.add_argument("--out", type=Path, default=Path("synthetic_data"))
    p.add_argument("--participants", type=int, default=30)
    p.add_argument("--sessions-per-participant", type=int, default=3)
    p.add_argument("--seed", type=int, default=0)
    p.set_defaults(func=cmd_synth)

    p = sub.add_parser("predict-session", help="grade one export folder; writes ml_grade.json into it")
    p.add_argument("--session", type=Path, required=True, help="one <SessionId>/ export folder")
    p.add_argument("--model-dir", type=Path, default=Path("out/model"))
    p.add_argument("--out", type=Path, default=None, help="default: <session>/ml_grade.json")
    p.set_defaults(func=cmd_predict_session)

    p = sub.add_parser("labels-template", help="write or extend labels.csv for instructors to fill in")
    p.add_argument("--sessions", type=Path, required=True)
    p.add_argument("--out", type=Path, default=Path("labels.csv"))
    p.add_argument("--skip-participant", action="append", default=["AUTOTEST"],
                   help="participant id to leave out (repeatable); AUTOTEST is always left out")
    p.set_defaults(func=cmd_labels_template)

    args = parser.parse_args(argv)
    logging.basicConfig(level=logging.INFO if args.verbose else logging.WARNING, format="%(levelname)s %(message)s")
    args.func(args)


if __name__ == "__main__":
    main()
