import { useEffect, useState } from 'react'
import { createAccount, deleteAccount, errorText, getAccounts, setAccountPassword } from '../api'
import { useAuth } from '../auth'
import { fmtDate } from '../format'

const ROLE = { STUDENT: 'Student', INSTRUCTOR: 'Instructor' }

export default function AccountsPage() {
  const { user } = useAuth()
  const [accounts, setAccounts] = useState(null)
  const [form, setForm] = useState({ username: '', password: '', role: 'STUDENT' })
  const [reset, setReset] = useState(null) // { username, password } while setting a new password
  const [message, setMessage] = useState(null)
  const [error, setError] = useState(null)
  const [busy, setBusy] = useState(false)

  useEffect(() => {
    getAccounts().then(setAccounts).catch((e) => setError(errorText(e)))
  }, [])

  const run = async (action, done) => {
    setBusy(true)
    setError(null)
    setMessage(null)
    try {
      await action()
      setAccounts(await getAccounts())
      setMessage(done)
      return true
    } catch (e) {
      setError(errorText(e))
      return false
    } finally {
      setBusy(false)
    }
  }

  const create = async (e) => {
    e.preventDefault()
    const username = form.username.trim()
    const ok = await run(() => createAccount({ ...form, username }), `Account ${username} created.`)
    if (ok) setForm({ ...form, username: '', password: '' })
  }

  const savePassword = async (e) => {
    e.preventDefault()
    const ok = await run(
      () => setAccountPassword(reset.username, reset.password),
      `New password saved for ${reset.username}. They have to log in again.`,
    )
    if (ok) setReset(null)
  }

  const remove = (username) => {
    if (window.confirm(`Delete the login ${username}? Their saved sessions and grades are kept.`)) {
      run(() => deleteAccount(username), `Account ${username} deleted.`)
    }
  }

  return (
    <section>
      <h1>Accounts</h1>
      <p className="muted">
        A student's username is also their participant ID: their sessions are saved under it. Use an ID such as P01,
        not a name. An instructor's grades are saved under their username.
      </p>

      <form className="filters" onSubmit={create}>
        <label>
          Role
          <select value={form.role} onChange={(e) => setForm({ ...form, role: e.target.value })}>
            <option value="STUDENT">Student</option>
            <option value="INSTRUCTOR">Instructor</option>
          </select>
        </label>
        <label>
          Username
          <input value={form.username} onChange={(e) => setForm({ ...form, username: e.target.value })}
            placeholder={form.role === 'STUDENT' ? 'P01' : 'INS01'} maxLength={32} autoComplete="off" required />
        </label>
        <label>
          Password (8 or more characters)
          <input type="password" value={form.password} onChange={(e) => setForm({ ...form, password: e.target.value })}
            minLength={8} autoComplete="new-password" required />
        </label>
        <button type="submit" disabled={busy}>Create account</button>
      </form>

      {error && <p className="note error">{error}</p>}
      {message && <p className="note ok">{message}</p>}

      {accounts && (
        <table>
          <thead>
            <tr><th>Username</th><th>Role</th><th>Created</th><th></th></tr>
          </thead>
          <tbody>
            {accounts.map((a) => (
              <tr key={a.username}>
                <td>{a.username}{a.username === user.username && <span className="tag">you</span>}</td>
                <td>{ROLE[a.role]}</td>
                <td>{fmtDate(a.createdAt)}</td>
                <td>
                  {reset?.username === a.username ? (
                    <form className="inline-form" onSubmit={savePassword}>
                      <input type="password" aria-label={`New password for ${a.username}`} placeholder="New password"
                        value={reset.password} onChange={(e) => setReset({ ...reset, password: e.target.value })}
                        minLength={8} autoComplete="new-password" required autoFocus />
                      <button type="submit" disabled={busy}>Save</button>
                      <button type="button" className="secondary" onClick={() => setReset(null)}>Cancel</button>
                    </form>
                  ) : (
                    <div className="actions">
                      <button type="button" className="secondary" disabled={busy}
                        onClick={() => setReset({ username: a.username, password: '' })}>New password</button>
                      {a.username !== user.username && (
                        <button type="button" className="secondary" disabled={busy} onClick={() => remove(a.username)}>Delete</button>
                      )}
                    </div>
                  )}
                </td>
              </tr>
            ))}
          </tbody>
        </table>
      )}
    </section>
  )
}
