import { BrowserRouter, Link, Navigate, NavLink, Route, Routes } from 'react-router-dom'
import { useAuth } from './auth'
import AuthProvider from './components/AuthProvider'
import AccountsPage from './pages/AccountsPage'
import GradeSessionPage from './pages/GradeSessionPage'
import GradingPage from './pages/GradingPage'
import LoginPage from './pages/LoginPage'
import ModelPage from './pages/ModelPage'
import PlayPage from './pages/PlayPage'
import SessionDetailPage from './pages/SessionDetailPage'
import SessionsPage from './pages/SessionsPage'

/** Students get Play and nothing else. The backend enforces the same rules (SecurityConfig). */
function Site() {
  const { user, logout } = useAuth()
  const instructor = user?.role === 'INSTRUCTOR'
  return (
    <>
      <header className="topbar">
        <Link to="/" className="brand">SiteSense</Link>
        <span className="muted">{instructor ? 'Hazard inspection dashboard' : 'Hazard inspection'}</span>
        {user && (
          <nav>
            {instructor && (
              <>
                <NavLink to="/" end>Sessions</NavLink>
                <NavLink to="/grading">Grading</NavLink>
                <NavLink to="/model">Model</NavLink>
                <NavLink to="/play">Play</NavLink>
                <NavLink to="/accounts">Accounts</NavLink>
              </>
            )}
            <span className="who">{user.username}</span>
            <button type="button" className="link" onClick={logout}>Log out</button>
          </nav>
        )}
      </header>
      <main>
        {!user && <LoginPage />}
        {user && !instructor && (
          <Routes>
            <Route path="/play" element={<PlayPage />} />
            <Route path="*" element={<Navigate to="/play" replace />} />
          </Routes>
        )}
        {instructor && (
          <Routes>
            <Route path="/" element={<SessionsPage />} />
            <Route path="/sessions/:id" element={<SessionDetailPage />} />
            <Route path="/grading" element={<GradingPage />} />
            <Route path="/grading/:id" element={<GradeSessionPage />} />
            <Route path="/model" element={<ModelPage />} />
            <Route path="/play" element={<PlayPage />} />
            <Route path="/accounts" element={<AccountsPage />} />
            <Route path="*" element={<p>Page not found. <Link to="/">Back to sessions</Link></p>} />
          </Routes>
        )}
      </main>
    </>
  )
}

export default function App() {
  return (
    <BrowserRouter>
      <AuthProvider>
        <Site />
      </AuthProvider>
    </BrowserRouter>
  )
}
