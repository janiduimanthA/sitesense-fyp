import { useEffect, useState } from 'react'
import { Link, useNavigate, useParams } from 'react-router-dom'
import { deleteGrade, errorText, getGradingQueue, getGradingSession, saveGrade } from '../api'
import { fmtDate, fmtSec, words } from '../format'
import { useInstructor } from '../instructor'

function FlagList({ flags }) {
  if (!flags.length) return <p className="muted small">No flags on this station.</p>
  return (
    <ul className="flag-list">
      {flags.map((f) => (
        <li key={f.number} className={f.deleted ? 'deleted' : ''}>
          Flag {f.number} at {fmtSec(f.timeSec)}: {words(f.chosenType)} / {words(f.chosenConsequence)}
          <span className="muted"> ({f.zoomFactor}x zoom{f.deleted ? ', deleted by the player' : ''})</span>
        </li>
      ))}
    </ul>
  )
}

function StationCard({ sessionId, station, instructor, onSaved }) {
  const [grade, setGrade] = useState(station.yourGrade)
  const [notes, setNotes] = useState(station.yourNotes ?? '')
  const [state, setState] = useState(station.yourGrade ? 'saved' : 'empty')
  const [error, setError] = useState(null)

  const dirty = grade !== station.yourGrade || (notes || '') !== (station.yourNotes ?? '')

  async function save() {
    setState('saving')
    setError(null)
    try {
      const r = await saveGrade(sessionId, station.stationId, { instructorId: instructor, grade, notes })
      onSaved(station.stationId, r.grade, r.notes)
      setState('saved')
    } catch (e) {
      setError(errorText(e))
      setState('error')
    }
  }

  async function clear() {
    setState('saving')
    setError(null)
    try {
      await deleteGrade(sessionId, station.stationId, instructor)
      setGrade(null)
      setNotes('')
      onSaved(station.stationId, null, null)
      setState('empty')
    } catch (e) {
      setError(errorText(e))
      setState('error')
    }
  }

  return (
    <div className="card station-card">
      <div className="station-head">
        <h2>Station {station.stationId}</h2>
        <span className={`tag ${station.variant === 'Hazardous' ? 'warn' : ''}`}>{station.variant}</span>
        {station.otherGrades > 0 && <span className="muted small">also graded by {station.otherGrades} other instructor(s)</span>}
      </div>
      <dl>
        <dt>Hazard</dt>
        <dd>{station.variant === 'Hazardous' ? `${words(station.trueType)} / ${words(station.trueConsequence)}` : 'none (safe twin)'}</dd>
        <dt>Looked at</dt>
        <dd>{fmtSec(station.attendedSec)} in {station.episodeCount} look(s), {station.glanceCount} glance(s)</dd>
      </dl>
      <h3 className="spaced">What the player filed</h3>
      <FlagList flags={station.flags} />

      <h3 className="spaced">Your grade</h3>
      <div className="grade-buttons" role="radiogroup" aria-label={`Grade for station ${station.stationId}`}>
        {[1, 2, 3, 4].map((g) => (
          <button
            key={g}
            type="button"
            role="radio"
            aria-checked={grade === g}
            className={grade === g ? 'chosen' : 'secondary'}
            onClick={() => setGrade(g)}
          >
            {g}
          </button>
        ))}
        <span className="muted small">1 lowest, 4 highest</span>
      </div>
      <textarea
        value={notes}
        onChange={(e) => setNotes(e.target.value)}
        placeholder="Notes (optional): why this grade"
        maxLength={1000}
        rows={2}
      />
      <div className="actions">
        <button onClick={save} disabled={!grade || !dirty || state === 'saving'}>
          {state === 'saving' ? 'Saving...' : 'Save grade'}
        </button>
        {station.yourGrade && (
          <button className="secondary" onClick={clear} disabled={state === 'saving'}>Remove my grade</button>
        )}
        {state === 'saved' && !dirty && <span className="saved">Saved</span>}
        {dirty && station.yourGrade && <span className="muted small">Unsaved change</span>}
      </div>
      {error && <p className="note error small">{error}</p>}
    </div>
  )
}

export default function GradeSessionPage() {
  const { id } = useParams()
  const navigate = useNavigate()
  const [instructor] = useInstructor()
  const me = instructor.trim()
  const [session, setSession] = useState(null)
  const [error, setError] = useState(null)

  useEffect(() => {
    if (!me) return
    getGradingSession(id, me).then(setSession).catch((e) => setError(errorText(e)))
  }, [id, me])

  function onSaved(stationId, grade, notes) {
    setSession((s) => ({
      ...s,
      stations: s.stations.map((st) => (st.stationId === stationId ? { ...st, yourGrade: grade, yourNotes: notes } : st)),
    }))
  }

  async function nextSession() {
    try {
      const queue = await getGradingQueue(me)
      const next = queue.find((s) => s.id !== id && s.participantId !== 'AUTOTEST' && s.gradedByYou < s.stationCount)
      navigate(next ? `/grading/${encodeURIComponent(next.id)}` : '/grading')
    } catch (e) {
      setError(errorText(e))
    }
  }

  if (!me) return <p className="note warn">Set your instructor ID on the <Link to="/grading">grading page</Link> first.</p>
  if (error && !session) return <p className="note error">{error}</p>
  if (!session) return <p className="muted">Loading...</p>

  const graded = session.stations.filter((st) => st.yourGrade).length
  return (
    <section>
      <p><Link to="/grading">&larr; Grading list</Link></p>
      <div className="page-head">
        <h1>Grade session {session.id}</h1>
        <span className="muted">Grading as <b>{me}</b></span>
      </div>
      {error && <p className="note error">{error}</p>}

      <div className="card">
        <dl>
          <dt>Participant</dt><dd>{session.participantId ?? '-'}{session.practice && <span className="tag">practice</span>}</dd>
          <dt>Room</dt><dd>{session.roomId ?? '-'}</dd>
          <dt>Started</dt><dd>{fmtDate(session.startedUtc)}</dd>
          <dt>Length</dt><dd>{fmtSec(session.durationSec)}</dd>
          <dt>Flags used</dt><dd>{session.flagsUsed} of {session.flagBudget}</dd>
        </dl>
        {session.flagsWithoutStation.length > 0 && (
          <>
            <h3 className="spaced">Flags not aimed at any station</h3>
            <FlagList flags={session.flagsWithoutStation} />
          </>
        )}
      </div>

      <div className="station-grid">
        {session.stations.map((st) => (
          <StationCard key={`${session.id}-${st.stationId}`} sessionId={session.id} station={st} instructor={me} onSaved={onSaved} />
        ))}
      </div>

      <div className="page-foot">
        <span className="muted">You have graded {graded} of {session.stations.length} station(s).</span>
        <button onClick={nextSession}>Next ungraded session &rarr;</button>
      </div>
    </section>
  )
}
