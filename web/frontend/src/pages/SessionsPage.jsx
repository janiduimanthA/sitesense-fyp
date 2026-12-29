import { useCallback, useEffect, useState } from 'react'
import { Link } from 'react-router-dom'
import { errorText, getFilters, getSessions, getStatus, importSessions } from '../api'
import { MlGrade, RuleGrade } from '../components/Grades'
import { fmtDate, fmtSec } from '../format'

export default function SessionsPage() {
  const [sessions, setSessions] = useState([])
  const [filters, setFilters] = useState({ participants: [], rooms: [] })
  const [status, setStatus] = useState(null)
  const [participant, setParticipant] = useState('')
  const [room, setRoom] = useState('')
  const [submittedOnly, setSubmittedOnly] = useState(false)
  const [hideAutotest, setHideAutotest] = useState(true)
  const [loading, setLoading] = useState(true)
  const [busy, setBusy] = useState(false)
  const [message, setMessage] = useState(null)
  const [error, setError] = useState(null)

  const load = useCallback(async () => {
    setLoading(true)
    setError(null)
    try {
      const [list, f, st] = await Promise.all([
        getSessions({ participant: participant || undefined, room: room || undefined, submitted: submittedOnly || undefined }),
        getFilters(),
        getStatus(),
      ])
      setSessions(list)
      setFilters(f)
      setStatus(st)
    } catch (e) {
      setError(errorText(e))
    } finally {
      setLoading(false)
    }
  }, [participant, room, submittedOnly])

  useEffect(() => {
    load()
  }, [load])

  async function runImport(gradeMissing) {
    setBusy(true)
    setMessage(null)
    setError(null)
    try {
      const r = await importSessions(gradeMissing)
      const parts = [`${r.imported} new`, `${r.updated} updated`]
      if (r.skipped) parts.push(`${r.skipped} incomplete skipped`)
      if (gradeMissing) parts.push(`${r.mlGraded} ML graded`)
      setMessage(`Import done: ${parts.join(', ')}.` + (r.errors.length ? ` ${r.errors.length} error(s): ${r.errors.join('; ')}` : ''))
      await load()
    } catch (e) {
      setError(errorText(e))
    } finally {
      setBusy(false)
    }
  }

  const shown = hideAutotest ? sessions.filter((s) => s.participantId !== 'AUTOTEST') : sessions

  return (
    <section>
      <div className="page-head">
        <h1>Sessions</h1>
        <div className="actions">
          <button onClick={() => runImport(false)} disabled={busy}>
            {busy ? 'Importing...' : 'Import sessions'}
          </button>
          <button
            className="secondary"
            onClick={() => runImport(true)}
            disabled={busy || (status && !status.mlAvailable)}
            title={status && !status.mlAvailable ? status.mlReason : 'Also run the ML grader for sessions without a grade'}
          >
            Import and ML-grade missing
          </button>
        </div>
      </div>

      {status && !status.mlAvailable && <p className="note warn">ML grading unavailable: {status.mlReason}</p>}
      {message && <p className="note ok">{message}</p>}
      {error && <p className="note error">{error}</p>}

      <div className="filters">
        <label>
          Participant
          <select value={participant} onChange={(e) => setParticipant(e.target.value)}>
            <option value="">All</option>
            {filters.participants.map((p) => <option key={p}>{p}</option>)}
          </select>
        </label>
        <label>
          Room
          <select value={room} onChange={(e) => setRoom(e.target.value)}>
            <option value="">All</option>
            {filters.rooms.map((r) => <option key={r}>{r}</option>)}
          </select>
        </label>
        <label className="check">
          <input type="checkbox" checked={submittedOnly} onChange={(e) => setSubmittedOnly(e.target.checked)} />
          Submitted only
        </label>
        <label className="check">
          <input type="checkbox" checked={hideAutotest} onChange={(e) => setHideAutotest(e.target.checked)} />
          Hide AUTOTEST
        </label>
        <span className="muted count">{shown.length} session(s)</span>
      </div>

      {loading ? (
        <p className="muted">Loading...</p>
      ) : shown.length === 0 ? (
        <p className="empty">No sessions yet. Click <b>Import sessions</b> to read the game's exports.</p>
      ) : (
        <table>
          <thead>
            <tr>
              <th>Started</th>
              <th>Participant</th>
              <th>Room</th>
              <th>Length</th>
              <th>Flags</th>
              <th>Rule grade</th>
              <th>ML grade</th>
              <th>Session</th>
            </tr>
          </thead>
          <tbody>
            {shown.map((s) => (
              <tr key={s.id}>
                <td>{fmtDate(s.startedUtc)}</td>
                <td>{s.participantId ?? <span className="muted">none</span>}</td>
                <td>{s.roomId ?? <span className="muted">none</span>}</td>
                <td>{fmtSec(s.durationSec)}</td>
                <td>{s.flagsUsed}</td>
                <td><RuleGrade grade={s.ruleGrade} max={s.ruleMaxGrade} /></td>
                <td><MlGrade grade={s.mlGrade} expected={s.mlExpected} synthetic={s.mlModelSynthetic} error={s.mlError} /></td>
                <td><Link to={`/sessions/${encodeURIComponent(s.id)}`}>{s.id}</Link></td>
              </tr>
            ))}
          </tbody>
        </table>
      )}
    </section>
  )
}
