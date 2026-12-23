import { BrowserRouter, Link, NavLink, Route, Routes } from 'react-router-dom'
import GradeSessionPage from './pages/GradeSessionPage'
import GradingPage from './pages/GradingPage'
import ModelPage from './pages/ModelPage'
import PlayPage from './pages/PlayPage'
import SessionDetailPage from './pages/SessionDetailPage'
import SessionsPage from './pages/SessionsPage'

export default function App() {
  return (
    <BrowserRouter>
      <header className="topbar">
        <Link to="/" className="brand">SiteSense</Link>
        <span className="muted">Hazard inspection dashboard</span>
        <nav>
          <NavLink to="/" end>Sessions</NavLink>
          <NavLink to="/grading">Grading</NavLink>
          <NavLink to="/model">Model</NavLink>
          <NavLink to="/play">Play</NavLink>
        </nav>
      </header>
      <main>
        <Routes>
          <Route path="/" element={<SessionsPage />} />
          <Route path="/sessions/:id" element={<SessionDetailPage />} />
          <Route path="/grading" element={<GradingPage />} />
          <Route path="/grading/:id" element={<GradeSessionPage />} />
          <Route path="/model" element={<ModelPage />} />
          <Route path="/play" element={<PlayPage />} />
          <Route path="*" element={<p>Page not found. <Link to="/">Back to sessions</Link></p>} />
        </Routes>
      </main>
    </BrowserRouter>
  )
}
