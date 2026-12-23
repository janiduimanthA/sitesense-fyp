import { useEffect, useState } from 'react'
import { Link, useParams } from 'react-router-dom'
import { errorText, getSession, gradeSession } from '../api'
import { MlGrade, ProbabilityBars, RuleGrade } from '../components/Grades'
import { fmtDate, fmtNum, fmtPct, fmtSec, outcomeTone, words } from '../format'

export default function SessionDetailPage() {
  const { id } = useParams()
  const [session, setSession] = useState(null)
  const [error, setError] = useState(null)
  const [grading, setGrading] = useState(false)

  useEffect(() => {
    getSession(id).then(setSession).catch((e) => setError(errorText(e)))
  }, [id])

  async function regrade() {
    setGrading(true)
    setError(null)
    try {
      setSession(await gradeSession(id))
    } catch (e) {
      setError(errorText(e))
    } finally {
      setGrading(false)
    }
  }

  if (error && !session) return <p className="note error">{error}</p>
  if (!session) return <p className="muted">Loading...</p>

  const s = session.summary
  return (
    <section>
      <p><Link to="/">&larr; All sessions</Link></p>
      <div className="page-head">
        <h1>Session {s.id}</h1>
        <button className="secondary" onClick={regrade} disabled={grading}>
          {grading ? 'Grading...' : s.mlGrade ? 'Re-run ML grade' : 'Run ML grade'}
        </button>
      </div>
      {error && <p className="note error">{error}</p>}

      <div className="cards">
        <div className="card">
          <h3>Rule grade ({session.ruleVersion})</h3>
          <div className="big"><RuleGrade grade={s.ruleGrade} max={s.ruleMaxGrade} /></div>
          <p className="muted">{session.settingsLabel}</p>
        </div>
        <div className="card">
          <h3>ML grade</h3>
          <div className="big"><MlGrade grade={s.mlGrade} expected={s.mlExpected} synthetic={s.mlModelSynthetic} error={s.mlError} /></div>
          {s.mlError && <p className="note error small">{s.mlError}</p>}
        </div>
        <div className="card">
          <h3>Session</h3>
          <dl>
            <dt>Participant</dt><dd>{s.participantId ?? '-'}</dd>
            <dt>Room</dt><dd>{s.roomId ?? '-'}</dd>
            <dt>Started</dt><dd>{fmtDate(s.startedUtc)}</dd>
            <dt>Length</dt><dd>{fmtSec(s.durationSec)}</dd>
            <dt>Submitted</dt><dd>{s.submitted ? 'yes' : `no (${s.exportReason})`}</dd>
            <dt>Flags</dt><dd>{s.flagsUsed} of {session.flagBudget}</dd>
          </dl>
        </div>
        <div className="card">
          <h3>Measures</h3>
          <dl>
            <dt>Hit rate</dt><dd>{fmtNum(session.hitRate, 2)}</dd>
            <dt>False alarm rate</dt><dd>{fmtNum(session.falseAlarmRate, 2)}</dd>
            <dt>d&prime;</dt><dd>{fmtNum(session.dPrime, 2)}</dd>
            <dt>Search coverage</dt><dd>{fmtPct(session.searchCoverage)}</dd>
            <dt>Classification</dt><dd>{fmtPct(session.classificationAccuracy)}</dd>
            <dt>Pattern</dt><dd>{session.patternRaised ? session.patternDescription : 'none'}</dd>
          </dl>
        </div>
      </div>

      <h2>Stations</h2>
      <table>
        <thead>
          <tr>
            <th>Station</th>
            <th>Truth</th>
            <th>Observed</th>
            <th>Rule verdict</th>
            <th>ML grade</th>
            <th>Grade probabilities</th>
          </tr>
        </thead>
        <tbody>
          {session.stations.map((st) => (
            <tr key={st.stationId}>
              <td><b>{st.stationId}</b></td>
              <td>
                <span className={`tag ${st.variant === 'Hazardous' ? 'warn' : ''}`}>{st.variant}</span>
                {st.variant === 'Hazardous' && <div className="muted small">{words(st.trueType)} / {words(st.trueConsequence)}</div>}
              </td>
              <td>
                {fmtSec(st.attendedSec)} {st.observed ? '' : <span className="muted">(not observed)</span>}
                <div className="muted small">{st.episodeCount} looks, {st.glanceCount} glances</div>
              </td>
              <td>
                <span className={`pill ${outcomeTone(st.outcome)}`}>{words(st.outcome)}</span>
                {st.reason && <div className="muted small">{st.reason}</div>}
              </td>
              <td><MlGrade grade={st.mlGrade} expected={st.mlExpected} /></td>
              <td><ProbabilityBars probabilities={st.mlProbabilities} /></td>
            </tr>
          ))}
        </tbody>
      </table>

      <h2>Flags</h2>
      {session.flags.length === 0 ? (
        <p className="muted">No flags filed.</p>
      ) : (
        <table>
          <thead>
            <tr>
              <th>#</th>
              <th>Time</th>
              <th>Station</th>
              <th>Chosen hazard</th>
              <th>Framing</th>
              <th>Verdict</th>
            </tr>
          </thead>
          <tbody>
            {session.flags.map((f) => (
              <tr key={f.number} className={f.deleted ? 'deleted' : ''}>
                <td>{f.number}</td>
                <td>{fmtSec(f.timeSec)}</td>
                <td>{f.targetStation ?? <span className="muted">none</span>}</td>
                <td>{words(f.chosenType)} / {words(f.chosenConsequence)}</td>
                <td>{fmtNum(f.framingScore, 2)} at {f.zoomFactor}x</td>
                <td>
                  <span className={`pill ${outcomeTone(f.outcome)}`}>{f.deleted ? 'Deleted' : words(f.outcome)}</span>
                  {f.summary && <div className="muted small">{f.summary}</div>}
                </td>
              </tr>
            ))}
          </tbody>
        </table>
      )}
    </section>
  )
}
