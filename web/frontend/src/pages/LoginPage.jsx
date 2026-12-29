import { useState } from 'react'
import { errorText } from '../api'
import { useAuth } from '../auth'

/** Login, or creating the first instructor when the website has no instructor account yet. */
export default function LoginPage() {
  const { setupNeeded, login, setup } = useAuth()
  const [username, setUsername] = useState('')
  const [password, setPassword] = useState('')
  const [repeat, setRepeat] = useState('')
  const [busy, setBusy] = useState(false)
  const [error, setError] = useState(null)

  const submit = async (e) => {
    e.preventDefault()
    if (setupNeeded && password !== repeat) {
      setError('The two passwords are not the same.')
      return
    }
    setBusy(true)
    setError(null)
    try {
      await (setupNeeded ? setup : login)(username.trim(), password)
    } catch (err) {
      setError(err?.response?.status === 401 ? 'Wrong username or password.' : errorText(err))
      setBusy(false)
    }
  }

  return (
    <section className="card login">
      <h1>{setupNeeded ? 'Create the first instructor account' : 'Log in'}</h1>
      <p className="muted">
        {setupNeeded
          ? 'There is no instructor account yet. Your grades are saved under this username. If you have already graded, use the same instructor ID.'
          : 'Ask your instructor if you have no username or have forgotten your password.'}
      </p>
      {error && <p className="note error">{error}</p>}
      <form onSubmit={submit}>
        <label>
          Username
          <input value={username} onChange={(e) => setUsername(e.target.value)} autoComplete="username"
            placeholder={setupNeeded ? 'INS01' : 'P01'} maxLength={32} required autoFocus />
        </label>
        <label>
          Password
          <input type="password" value={password} onChange={(e) => setPassword(e.target.value)}
            autoComplete={setupNeeded ? 'new-password' : 'current-password'} minLength={setupNeeded ? 8 : undefined} required />
        </label>
        {setupNeeded && (
          <label>
            Password again
            <input type="password" value={repeat} onChange={(e) => setRepeat(e.target.value)} autoComplete="new-password" required />
          </label>
        )}
        <button type="submit" disabled={busy}>{setupNeeded ? 'Create account' : 'Log in'}</button>
      </form>
    </section>
  )
}
