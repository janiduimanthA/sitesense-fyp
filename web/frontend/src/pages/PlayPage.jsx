import { useCallback, useEffect, useRef, useState } from 'react'
import { Link } from 'react-router-dom'
import { useAuth } from '../auth'
import { errorText, getPlayStatus, getSessions, startPlay, stopPlay } from '../api'

const ID = /^[A-Za-z0-9_-]{1,32}$/

/**
 * The Pixel Streaming player, served by the streaming server on this same PC (or the PC this site is opened from).
 * HoveringMouse: the browser shows its own cursor and sends where it is. The default (locked) mode clicks at an
 * invisible virtual cursor, so the classify menu's buttons could not be hit (UE 5.8 draws no cursor into the stream).
 */
function playerUrl(port) {
  const params = 'AutoConnect=true&AutoPlayVideo=true&StartVideoMuted=true&HoveringMouse=true'
  return `${window.location.protocol}//${window.location.hostname}:${port}/?${params}`
}

export default function PlayPage() {
  const { user } = useAuth()
  const instructor = user.role === 'INSTRUCTOR'
  const [status, setStatus] = useState(null)
  const [participant, setParticipant] = useState('')
  const [room, setRoom] = useState('')
  const [busy, setBusy] = useState(false)
  const [error, setError] = useState(null) // from Start/Finish; stays until the next click
  const [pollError, setPollError] = useState(null) // backend unreachable while polling
  const [finished, setFinished] = useState(null)
  const playerRef = useRef(null)

  // In hovering mode the player cancels mouse-down, so clicking the picture does not give it keyboard focus and
  // W/A/S/D would stay in this page. Focus the stream when it loads and whenever the mouse enters it.
  const focusPlayer = () => playerRef.current?.focus()

  const refresh = useCallback(
    () =>
      getPlayStatus()
        .then((s) => {
          setStatus(s)
          setPollError(null)
        })
        .catch((e) => setPollError(errorText(e))),
    [],
  )

  // Poll while the page is open: the game takes about a minute to load, and may close on its own.
  useEffect(() => {
    let cancelled = false
    const tick = () => !cancelled && refresh()
    tick()
    const timer = setInterval(tick, 2000)
    return () => {
      cancelled = true
      clearInterval(timer)
    }
  }, [refresh])

  const start = async (e) => {
    e.preventDefault()
    const who = instructor ? participant.trim() : user.username
    if (!ID.test(who) || (room.trim() && !ID.test(room.trim()))) {
      setError('IDs may use letters, digits, - and _ only (up to 32 characters), e.g. P01.')
      return
    }
    setBusy(true)
    setFinished(null)
    try {
      setStatus(await startPlay(who, room.trim()))
      setError(null)
    } catch (err) {
      setError(errorText(err))
    } finally {
      setBusy(false)
    }
  }

  const stop = async () => {
    const who = status?.participantId
    setBusy(true)
    setError(null)
    try {
      const result = await stopPlay()
      const list = instructor && who ? await getSessions({ participant: who }) : []
      setFinished({ who, result, latest: list[0] ?? null })
      await refresh()
    } catch (err) {
      setError(errorText(err))
    } finally {
      setBusy(false)
    }
  }

  const state = status?.state ?? 'IDLE'
  const taken = state !== 'IDLE' && !status.yours // someone else's game: a student may not watch or stop it
  const active = state !== 'IDLE' && !taken

  return (
    <section>
      <div className="page-head">
        <h1>Play in the browser</h1>
        {active && (
          <span>
            <span className={`pill ${state === 'RUNNING' ? 'good' : 'mixed'}`}>
              {state === 'RUNNING' ? 'Playing' : 'Loading'}
            </span>{' '}
            {status.participantId}
            {status.roomId ? ` · ${status.roomId}` : ''}
          </span>
        )}
      </div>

      {error && <p className="note error">{error}</p>}
      {pollError && !error && <p className="note error">{pollError}</p>}
      {status && !status.available && (
        <p className="note warn">Browser play is not set up on this PC: {status.reason}</p>
      )}

      {taken && (
        <p className="note warn">Someone else is playing now. Only one student can play at a time; you can start when they have finished.</p>
      )}

      {!active && !taken && (
        <>
          <p className="muted">
            {instructor
              ? 'The game runs on the PC that runs the backend and streams into this page. One student at a time. It starts in student view (no measurement shown).'
              : `Inspect the site and report the hazards you find. Your session is saved as ${user.username}.`}
          </p>
          <form className="filters" onSubmit={start}>
            {instructor && (
              <label>
                Participant ID
                <input value={participant} onChange={(e) => setParticipant(e.target.value)} placeholder="P01" required />
              </label>
            )}
            <label>
              Room (optional)
              <input value={room} onChange={(e) => setRoom(e.target.value)} placeholder="Lab1" />
            </label>
            <button type="submit" disabled={busy || !status?.available}>
              {busy ? 'Starting…' : 'Start the game'}
            </button>
          </form>
        </>
      )}

      {finished && !instructor && <p className="note ok">Your session is saved. Thank you!</p>}
      {finished && instructor && (
        <p className="note ok">
          Game closed for {finished.who}.{' '}
          {finished.latest ? (
            <>
              Latest session: <Link to={`/sessions/${encodeURIComponent(finished.latest.id)}`}>open it</Link>
              {finished.latest.submitted === false ? ' (not submitted)' : ''}.
            </>
          ) : (
            'No saved session was found for this participant.'
          )}{' '}
          <span className="muted">
            Import: {finished.result.imported} new, {finished.result.updated} updated
            {finished.result.errors?.length ? `, ${finished.result.errors.length} error(s)` : ''}.
          </span>
        </p>
      )}

      {active && state === 'STARTING' && (
        <p className="note warn">Loading the game… this takes about a minute. The picture appears here when it is ready.</p>
      )}

      {active && state === 'RUNNING' && (
        <>
          <div className="player">
            <iframe
              ref={playerRef}
              title="SiteSense game"
              src={playerUrl(status.playerPort)}
              allow="autoplay; fullscreen"
              allowFullScreen
              onLoad={focusPlayer}
              onMouseEnter={focusPlayer}
            />
          </div>
          <p className="muted">
            Click the picture to start. Move the mouse over the picture to look around, and click the menu buttons
            directly. When the report is submitted (Enter) and the ML grade appears, press Finish and save.
          </p>
        </>
      )}

      {active && (
        <p>
          <button type="button" onClick={stop} disabled={busy}>
            {busy ? 'Closing…' : 'Finish and save'}
          </button>
        </p>
      )}
    </section>
  )
}
