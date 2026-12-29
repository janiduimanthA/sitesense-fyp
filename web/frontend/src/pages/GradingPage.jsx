import { useEffect, useState } from 'react'
import { Link } from 'react-router-dom'
import { errorText, getGradingQueue, getGradingStats, LABELS_CSV_URL } from '../api'
import { fmtDate, fmtSec } from '../format'
import { useInstructor } from '../instructor'

export default function GradingPage() {
  const [instructor, setInstructor] = useInstructor()
  const [queue, setQueue] = useState([])
  const [stats, setStats] = useState(null)
  const [error, setError] = useState(null)
  const [hideAutotest, setHideAutotest] = useState(true)
  const [hideDone, setHideDone] = useState(false)

  const me = instructor.trim()

  useEffect(() => {
    let cancelled = false
    Promise.all([getGradingQueue(me), getGradingStats()])
      .then(([q, st]) => {
        if (cancelled) return
        setQueue(q)
        setStats(st)
        setError(null)
      })
      .catch((e) => !cancelled && setError(errorText(e)))
    return () => {
      cancelled = true
    }
  }, [me])

  const shown = queue
    .filter((s) => !hideAutotest || s.participantId !== 'AUTOTEST')
    .filter((s) => !hideDone || s.gradedByYou < s.stationCount)
  const done = shown.filter((s) => s.gradedByYou >= s.stationCount).length

  return (
    <section>
      <div className="page-head">
        <h1>Instructor grading</h1>
        <a className="button secondary" href={LABELS_CSV_URL} download>Download labels.csv</a>
      </div>

      <p className="muted">
        Grade each station 1 (lowest) to 4 (highest) using your rubric. The game's rule verdicts and the ML grade
        are hidden here on purpose, so the grades are your own judgement: the model learns from them.
      </p>

      <div className="filters">
        <label>
          Your instructor ID
          <input
            value={instructor}
            onChange={(e) => setInstructor(e.target.value)}
            placeholder="e.g. INS01"
            maxLength={64}
          />
        </label>
        <label className="check">
          <input type="checkbox" checked={hideAutotest} onChange={(e) => setHideAutotest(e.target.checked)} />
          Hide AUTOTEST
        </label>
        <label className="check">
          <input type="checkbox" checked={hideDone} onChange={(e) => setHideDone(e.target.checked)} />
          Hide sessions I finished
        </label>
        {stats && (
          <span className="muted count">
            {stats.grades} grade(s) saved by {stats.instructors} instructor(s); {stats.sessionsFullyGraded} session(s) fully graded
          </span>
        )}
      </div>

      {!me && <p className="note warn">Type your instructor ID first. Grades are saved under it.</p>}
      {error && <p className="note error">{error}</p>}

      {shown.length === 0 ? (
        <p className="empty">No submitted sessions to grade. Import sessions on the Sessions page first.</p>
      ) : (
        <>
          <p className="muted">You have graded {done} of {shown.length} session(s) shown.</p>
          <table>
            <thead>
              <tr>
                <th>Started</th>
                <th>Participant</th>
                <th>Room</th>
                <th>Length</th>
                <th>Your grades</th>
                <th>Any instructor</th>
                <th></th>
              </tr>
            </thead>
            <tbody>
              {shown.map((s) => (
                <tr key={s.id}>
                  <td>{fmtDate(s.startedUtc)}</td>
                  <td>
                    {s.participantId ?? <span className="muted">none</span>}
                    {s.practice && <span className="tag">practice</span>}
                  </td>
                  <td>{s.roomId ?? <span className="muted">none</span>}</td>
                  <td>{fmtSec(s.durationSec)}</td>
                  <td>
                    <span className={`pill ${s.gradedByYou >= s.stationCount ? 'good' : s.gradedByYou ? 'mixed' : 'none'}`}>
                      {s.gradedByYou} / {s.stationCount}
                    </span>
                  </td>
                  <td>{s.gradedByAnyone} / {s.stationCount} stations</td>
                  <td>
                    {me ? (
                      <Link to={`/grading/${encodeURIComponent(s.id)}`}>
                        {s.gradedByYou >= s.stationCount ? 'Review' : 'Grade'}
                      </Link>
                    ) : (
                      <span className="muted">Grade</span>
                    )}
                  </td>
                </tr>
              ))}
            </tbody>
          </table>
        </>
      )}
    </section>
  )
}
