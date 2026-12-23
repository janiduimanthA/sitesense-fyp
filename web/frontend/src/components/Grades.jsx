import { fmtNum } from '../format'

/** Rule grade, e.g. "0.5 / 1.0". */
export function RuleGrade({ grade, max }) {
  if (grade === null || grade === undefined) return <span className="muted">not submitted</span>
  const share = max ? grade / max : 0
  const tone = share >= 0.75 ? 'good' : share >= 0.4 ? 'mixed' : 'bad'
  return <span className={`pill ${tone}`}>{fmtNum(grade)} / {fmtNum(max)}</span>
}

/** ML grade 1-4, with the synthetic-model warning and errors. */
export function MlGrade({ grade, expected, synthetic, error }) {
  if (error) return <span className="pill bad" title={error}>error</span>
  if (grade === null || grade === undefined) return <span className="muted">not graded</span>
  const tone = grade >= 3 ? 'good' : grade === 2 ? 'mixed' : 'bad'
  return (
    <span className="ml">
      <span className={`pill ${tone}`}>{grade} / 4</span>
      {expected !== null && expected !== undefined && <span className="muted"> ({fmtNum(expected)})</span>}
      {synthetic && <span className="tag warn" title="The model was trained on synthetic data, so this grade means nothing yet">demo model</span>}
    </span>
  )
}

/** Probability of each grade 1-4 as a small bar chart. */
export function ProbabilityBars({ probabilities }) {
  if (!probabilities?.length) return <span className="muted">-</span>
  return (
    <div className="bars" aria-label="Probability of each grade">
      {probabilities.map((p, i) => (
        <div key={i} className="bar" title={`Grade ${i + 1}: ${Math.round(p * 100)}%`}>
          <div className="fill" style={{ height: `${Math.max(2, p * 100)}%` }} />
          <span>{i + 1}</span>
        </div>
      ))}
    </div>
  )
}
