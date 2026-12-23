import { useEffect, useState } from 'react'
import { errorText, getModelReport } from '../api'
import { fmtDate, fmtNum, fmtPct } from '../format'

const GRADES = [1, 2, 3, 4]

/** How to read a QWK value (Landis and Koch's kappa bands, commonly used for this). */
function qwkWord(q) {
  if (q === null || q === undefined) return 'not enough data'
  if (q < 0.2) return 'slight'
  if (q < 0.4) return 'fair'
  if (q < 0.6) return 'moderate'
  if (q < 0.8) return 'substantial'
  return 'almost perfect'
}

function Qwk({ value }) {
  if (value === null || value === undefined) return <span className="muted">-</span>
  const tone = value >= 0.6 ? 'good' : value >= 0.4 ? 'mixed' : 'bad'
  return (
    <span>
      <span className={`pill ${tone}`}>{fmtNum(value, 2)}</span> <span className="muted small">{qwkWord(value)}</span>
    </span>
  )
}

/** Rows = instructor grade, columns = predicted grade; the diagonal is agreement. */
function Confusion({ matrix, rowLabel, colLabel }) {
  const max = Math.max(1, ...matrix.flat())
  return (
    <table className="confusion">
      <thead>
        <tr>
          <th>{rowLabel} &darr; / {colLabel} &rarr;</th>
          {GRADES.map((g) => <th key={g}>{g}</th>)}
        </tr>
      </thead>
      <tbody>
        {matrix.map((row, i) => (
          <tr key={i}>
            <th>{i + 1}</th>
            {row.map((n, j) => (
              <td
                key={j}
                className={i === j ? 'diag' : ''}
                style={{ background: n ? `rgba(31, 111, 235, ${0.08 + 0.5 * (n / max)})` : undefined }}
              >
                {n || ''}
              </td>
            ))}
          </tr>
        ))}
      </tbody>
    </table>
  )
}

function Bars({ items, valueOf, labelOf, format }) {
  const max = Math.max(...items.map(valueOf), 1e-9)
  return (
    <div className="hbars">
      {items.map((it) => (
        <div key={labelOf(it)} className="hbar">
          <span className="hbar-label" title={labelOf(it)}>{labelOf(it)}</span>
          <span className="hbar-track"><span className="hbar-fill" style={{ width: `${(100 * valueOf(it)) / max}%` }} /></span>
          <span className="hbar-value">{format(valueOf(it))}</span>
        </div>
      ))}
    </div>
  )
}

function CvSection({ m, ablation }) {
  const beatsRule = m.qwkExpected !== null && m.ruleMappingQwk !== null ? m.qwkExpected - m.ruleMappingQwk : null
  return (
    <>
      {m.synthetic && (
        <p className="note warn">
          This model was trained on <b>synthetic</b> data, so these numbers only show that the pipeline works. They
          say nothing about real instructors yet. Retrain with real grades (Download labels.csv on the Grading page).
        </p>
      )}

      <div className="cards">
        <div className="card">
          <h3>Model agreement with instructors</h3>
          <div className="big"><Qwk value={m.qwkExpected} /></div>
          <p className="muted small">
            QWK of the expected grade, each row predicted while its participant was held out
            ({m.nFolds}-fold, grouped by participant). Most likely grade: {fmtNum(m.qwkArgmax, 2)}; exact match {fmtPct(m.accuracyArgmax)}.
          </p>
        </div>
        <div className="card">
          <h3>Rule baseline (number to beat)</h3>
          <div className="big"><Qwk value={m.ruleMappingQwk} /></div>
          <p className="muted small">
            The game's station verdict turned straight into a grade.{' '}
            {beatsRule !== null && (Math.abs(beatsRule) < 0.02
              ? <>The model scores <b>about the same</b> ({beatsRule >= 0 ? '+' : ''}{fmtNum(beatsRule, 3)}): it adds little beyond the rules.</>
              : beatsRule > 0
                ? <>The model is <b>{fmtNum(beatsRule, 2)} higher</b>.</>
                : <>The model is <b>not better</b> ({fmtNum(beatsRule, 2)}): the rules already capture what instructors grade.</>)}
          </p>
        </div>
        <div className="card">
          <h3>Without rule features</h3>
          <div className="big">{ablation ? <Qwk value={ablation.qwkExpected} /> : <span className="muted">not trained</span>}</div>
          <p className="muted small">
            {ablation
              ? 'The same model using only behaviour (looking, flags), not the rule verdicts.'
              : 'Train it with --no-rule-features --out out\\model_norules to compare.'}
          </p>
        </div>
        <div className="card">
          <h3>Training data</h3>
          <dl>
            <dt>Rows</dt><dd>{m.nRows} stations</dd>
            <dt>Sessions</dt><dd>{m.nSessions}</dd>
            <dt>Participants</dt><dd>{m.nParticipants}</dd>
            <dt>Grades</dt><dd>{GRADES.map((g) => `${g}: ${m.gradeCounts[g] ?? 0}`).join(', ')}</dd>
            <dt>Trained</dt><dd>{fmtDate(m.trainedUtc)}</dd>
          </dl>
        </div>
      </div>

      <div className="two-col">
        <div>
          <h2>Where the model is right and wrong</h2>
          <p className="muted small">Instructor grade (rows) against the model's most likely grade (columns). The diagonal is agreement.</p>
          <Confusion matrix={m.confusion} rowLabel="Instructor" colLabel="Model" />
        </div>
        <div>
          <h2>Per fold</h2>
          <p className="muted small">Each fold holds out different participants. A wide spread means the score depends on who is tested.</p>
          <table>
            <thead><tr><th>Fold</th><th>Train rows</th><th>Test rows</th><th>Test participants</th><th>QWK</th></tr></thead>
            <tbody>
              {m.folds.map((f) => (
                <tr key={f.fold}>
                  <td>{f.fold + 1}</td><td>{f.nTrain}</td><td>{f.nValid}</td><td>{f.participantsValid}</td>
                  <td>{fmtNum(f.qwkExpected, 2)}</td>
                </tr>
              ))}
            </tbody>
          </table>
          <p className="muted small">Mean {fmtNum(m.foldQwkExpectedMean, 2)} &plusmn; {fmtNum(m.foldQwkExpectedStd, 2)}</p>
        </div>
      </div>

      <div className="two-col">
        <div>
          <h2>What the model uses</h2>
          <p className="muted small">Share of the model's total gain by feature group.</p>
          <Bars items={m.featureGroups} valueOf={(g) => g.share} labelOf={(g) => `${g.label} (${g.count})`} format={fmtPct} />
        </div>
        <div>
          <h2>Top features</h2>
          <p className="muted small">Mean gain over the trees. Higher means the model splits on it more usefully.</p>
          <Bars items={m.topFeatures} valueOf={(f) => f.gain} labelOf={(f) => f.name} format={(v) => fmtNum(v, 0)} />
        </div>
      </div>
    </>
  )
}

function LiveSection({ live }) {
  return (
    <>
      <h2>On your graded sessions</h2>
      <p className="muted small">
        Measured now from the grades saved on the Grading page ({live.gradedStations} graded station(s)). Several
        instructors on one station are averaged, as in training. These sessions may also be in the model's training
        data, so treat this as a check, not a test score.
      </p>
      {live.gradedStations === 0 ? (
        <p className="empty">No instructor grades yet. Grade sessions on the Grading page and they show up here.</p>
      ) : (
        <>
          <div className="cards">
            <div className="card">
              <h3>ML grade vs instructors</h3>
              <div className="big"><Qwk value={live.mlQwk} /></div>
              <p className="muted small">{live.withMlGrade} station(s) with an ML grade</p>
            </div>
            <div className="card">
              <h3>Rule vs instructors</h3>
              <div className="big"><Qwk value={live.ruleQwk} /></div>
              <p className="muted small">{live.withRuleOutcome} station(s) with a rule verdict</p>
            </div>
            <div className="card">
              <h3>Instructor vs instructor</h3>
              {live.instructorPairs.length === 0 ? (
                <p className="muted small">Needs two instructors grading the same stations. The model can't be expected to agree with an instructor more than another instructor does.</p>
              ) : (
                <dl>
                  {live.instructorPairs.map((p) => (
                    <div key={`${p.a}-${p.b}`} className="pair">
                      <dt>{p.a} &amp; {p.b}</dt>
                      <dd><Qwk value={p.qwk} /> <span className="muted small">({p.n})</span></dd>
                    </div>
                  ))}
                </dl>
              )}
            </div>
          </div>
          {live.withMlGrade > 0 && (
            <div className="two-col">
              <div>
                <h3 className="spaced">ML grade</h3>
                <Confusion matrix={live.mlConfusion} rowLabel="Instructor" colLabel="ML" />
              </div>
              <div>
                <h3 className="spaced">Rule</h3>
                <Confusion matrix={live.ruleConfusion} rowLabel="Instructor" colLabel="Rule" />
              </div>
            </div>
          )}
        </>
      )}
    </>
  )
}

export default function ModelPage() {
  const [report, setReport] = useState(null)
  const [error, setError] = useState(null)

  useEffect(() => {
    getModelReport().then(setReport).catch((e) => setError(errorText(e)))
  }, [])

  if (error) return <p className="note error">{error}</p>
  if (!report) return <p className="muted">Loading...</p>

  return (
    <section>
      <div className="page-head">
        <h1>Model results</h1>
      </div>
      <p className="muted">
        QWK (quadratic weighted kappa) measures agreement on the 1-4 scale: 1 is perfect, 0 is chance, and a near miss
        (3 vs 4) counts less than a big miss (1 vs 4).
      </p>
      {report.model ? <CvSection m={report.model} ablation={report.ablation} /> : <p className="note warn">{report.missingReason}</p>}
      <LiveSection live={report.live} />
    </section>
  )
}
