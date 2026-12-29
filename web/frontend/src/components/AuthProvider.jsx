import { useCallback, useEffect, useMemo, useState } from 'react'
import { errorText, getMe, login, logout, onLoggedOut, setupFirstAccount } from '../api'
import { AuthContext } from '../auth'

/** Knows who is logged in. The login itself is a cookie the page's code can't read, so it asks the backend. */
export default function AuthProvider({ children }) {
  const [me, setMe] = useState(null)
  const [error, setError] = useState(null)

  const refresh = useCallback(async () => {
    try {
      setMe(await getMe())
      setError(null)
    } catch (e) {
      setError(errorText(e))
    }
  }, [])

  useEffect(() => {
    getMe().then(setMe).catch((e) => setError(errorText(e)))
    // The login ran out, or an instructor changed or deleted this account.
    return onLoggedOut(() => setMe((m) => (m?.username ? { username: null, role: null, setupNeeded: false } : m)))
  }, [])

  const value = useMemo(
    () => ({
      user: me?.username ? { username: me.username, role: me.role } : null,
      setupNeeded: Boolean(me?.setupNeeded),
      login: async (username, password) => {
        await login(username, password)
        await refresh()
      },
      setup: async (username, password) => {
        await setupFirstAccount(username, password)
        await login(username, password)
        await refresh()
      },
      logout: async () => {
        await logout()
        await refresh()
      },
    }),
    [me, refresh],
  )

  if (!me) {
    return (
      <main>
        {error ? (
          <>
            <p className="note error">{error}</p>
            <button type="button" onClick={refresh}>Try again</button>
          </>
        ) : (
          <p className="muted">Loading...</p>
        )}
      </main>
    )
  }
  return <AuthContext value={value}>{children}</AuthContext>
}
