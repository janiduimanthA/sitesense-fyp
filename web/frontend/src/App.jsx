import { BrowserRouter, Link, Route, Routes } from 'react-router-dom'
import SessionDetailPage from './pages/SessionDetailPage'
import SessionsPage from './pages/SessionsPage'

export default function App() {
  return (
    <BrowserRouter>
      <header className="topbar">
        <Link to="/" className="brand">SiteSense</Link>
        <span className="muted">Hazard inspection dashboard</span>
      </header>
      <main>
        <Routes>
          <Route path="/" element={<SessionsPage />} />
          <Route path="/sessions/:id" element={<SessionDetailPage />} />
          <Route path="*" element={<p>Page not found. <Link to="/">Back to sessions</Link></p>} />
        </Routes>
      </main>
    </BrowserRouter>
  )
}
